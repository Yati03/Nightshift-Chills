/*
 * fhir.c - see fhir.h.
 */
#include "fhir.h"
#include "json.h"

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- a tiny "append to buffer" helper that remembers overflow ------- */

typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
    int    overflow;
} out_t;

static void put(out_t *o, const char *fmt, ...)
{
    if (o->overflow) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(o->buf + o->len, o->cap - o->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= o->cap - o->len) {
        o->overflow = 1;
        return;
    }
    o->len += (size_t)n;
}

/* ---- pieces ------------------------------------------------------------ */

static void now_iso(char *out, size_t len)
{
    time_t t = time(NULL);
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(out, len, "%Y-%m-%dT%H:%M:%SZ", &tm);
}

/* A random-looking ID in UUID shape, unique for each request. */
static void make_uuid(char *out, size_t len, uint32_t seq)
{
    static int seeded = 0;
    if (!seeded) { srand((unsigned)time(NULL)); seeded = 1; }
    snprintf(out, len, "%08x-%04x-4%03x-a%03x-%04x%08x",
             (unsigned)time(NULL), (unsigned)(seq & 0xffff),
             (unsigned)(rand() & 0xfff), (unsigned)(rand() & 0xfff),
             (unsigned)(rand() & 0xffff), (unsigned)rand());
}

/* One vital sign as a FHIR Observation. `tenths` = 1 means the value
 * is stored in tenths (used for temperature: 386 -> 38.6). */
static void observation(out_t *o, int *first, const char *pid, uint32_t seq, const char *when,
                        const char *loinc, const char *display,
                        int32_t value, int tenths,
                        const char *unit_text, const char *ucum)
{
    if (value == VITAL_MISSING)
        return;                                  /* missing: leave it out */

    put(o, "%s\n      {\"resourceType\":\"Observation\",\"id\":\"obs-%u-%s\",",
        *first ? "" : ",", (unsigned)seq, loinc);
    put(o, "\"status\":\"final\",");
    put(o, "\"category\":[{\"coding\":[{\"system\":\"http://terminology.hl7.org/CodeSystem/observation-category\",\"code\":\"vital-signs\"}]}],");
    put(o, "\"code\":{\"coding\":[{\"system\":\"http://loinc.org\",\"code\":\"%s\",\"display\":\"%s\"}]},",
        loinc, display);
    put(o, "\"subject\":{\"reference\":\"Patient/%s\"},", pid);
    put(o, "\"effectiveDateTime\":\"%s\",", when);
    if (tenths)
        put(o, "\"valueQuantity\":{\"value\":%d.%d,", (int)(value / 10), (int)(value % 10));
    else
        put(o, "\"valueQuantity\":{\"value\":%d,", (int)value);
    put(o, "\"unit\":\"%s\",\"system\":\"http://unitsofmeasure.org\",\"code\":\"%s\"}}",
        unit_text, ucum);
    *first = 0;
}

/* The six live vital signs. Missing ones are left out. */
static void live_observations(out_t *o, int *first, const vitals_msg_t *v,
                              const char *when, const char *pid)
{
    observation(o, first, pid, v->seq, when, LOINC_RESP_RATE,   "Respiratory rate",
                v->resp_rate, 0, "breaths/minute", "/min");
    observation(o, first, pid, v->seq, when, LOINC_SYSTOLIC_BP, "Systolic blood pressure",
                v->systolic_bp, 0, "mmHg", "mm[Hg]");
    observation(o, first, pid, v->seq, when, LOINC_GCS_TOTAL,   "Glasgow coma score total",
                v->gcs, 0, "score", "{score}");
    observation(o, first, pid, v->seq, when, LOINC_HEART_RATE,  "Heart rate",
                v->heart_rate, 0, "beats/minute", "/min");
    observation(o, first, pid, v->seq, when, LOINC_SPO2,        "Oxygen saturation",
                v->spo2, 0, "%", "%");
    observation(o, first, pid, v->seq, when, LOINC_BODY_TEMP,   "Body temperature",
                v->temp_c_x10, 1, "C", "Cel");
}

int fhir_build_request(const vitals_msg_t *v, char *buf, size_t buflen)
{
    out_t o = { buf, buflen, 0, 0 };
    char when[32], hook_id[48];
    now_iso(when, sizeof when);
    make_uuid(hook_id, sizeof hook_id, v->seq);

    put(&o, "{\n  \"hook\":\"patient-view\",\n");
    put(&o, "  \"hookInstance\":\"%s\",\n", hook_id);
    put(&o, "  \"context\":{\"userId\":\"Device/bedside-monitor-1\",\"patientId\":\"%s\"},\n",
        SIM_PATIENT_ID);
    put(&o, "  \"prefetch\":{\n");

    /* The simulated patient: 69-year-old man. */
    put(&o, "    \"Patient\":{\"resourceType\":\"Patient\",\"id\":\"%s\","
            "\"name\":[{\"family\":\"Simulated\",\"given\":[\"Test\"]}],"
            "\"gender\":\"male\",\"birthDate\":\"1957-04-12\"},\n", SIM_PATIENT_ID);

    /* Their record: type 2 diabetes ... */
    put(&o, "    \"Condition\":[\n      {\"resourceType\":\"Condition\",\"id\":\"cond-diabetes\","
            "\"clinicalStatus\":{\"coding\":[{\"system\":\"http://terminology.hl7.org/CodeSystem/condition-clinical\",\"code\":\"active\"}]},"
            "\"verificationStatus\":{\"coding\":[{\"system\":\"http://terminology.hl7.org/CodeSystem/condition-ver-status\",\"code\":\"confirmed\"}]},"
            "\"code\":{\"coding\":[{\"system\":\"http://snomed.info/sct\",\"code\":\"44054006\",\"display\":\"Diabetes mellitus type 2\"}]},"
            "\"subject\":{\"reference\":\"Patient/%s\"}}\n    ],\n", SIM_PATIENT_ID);

    /* ... and a beta-blocker, which keeps the heart rate artificially low. */
    put(&o, "    \"MedicationRequest\":[\n      {\"resourceType\":\"MedicationRequest\",\"id\":\"med-metoprolol\","
            "\"status\":\"active\",\"intent\":\"order\","
            "\"medicationCodeableConcept\":{\"coding\":[{\"system\":\"http://www.nlm.nih.gov/research/umls/rxnorm\",\"code\":\"866924\",\"display\":\"Metoprolol Tartrate 25 MG Oral Tablet\"}]},"
            "\"subject\":{\"reference\":\"Patient/%s\"}}\n    ],\n", SIM_PATIENT_ID);

    /* The vital signs. */
    put(&o, "    \"Observation\":[");
    int first = 1;
    live_observations(&o, &first, v, when, SIM_PATIENT_ID);
    put(&o, "\n    ],\n");

    /* Keys other services ask for, sent empty so they never answer 412. */
    put(&o, "    \"Procedure\":[],\n    \"Encounter\":[],\n"
            "    \"MedicationStatement\":[],\n    \"MedicationDispense\":[]\n");
    put(&o, "  }\n}\n");

    return o.overflow ? -1 : (int)o.len;
}

/* ---- building from a patient's records.json ----------------------------- */

/* Does the text between start and end contain needle? */
static int span_contains(const char *start, const char *end, const char *needle)
{
    size_t n = strlen(needle);
    for (const char *p = start; p + n <= end; p++)
        if (memcmp(p, needle, n) == 0) return 1;
    return 0;
}

/* Is this stored Observation one of the six vital signs the monitor sends live? */
static int is_live_vital(const char *start, const char *end)
{
    static const char *codes[] = {
        "\"" LOINC_RESP_RATE "\"", "\"" LOINC_SYSTOLIC_BP "\"", "\"" LOINC_GCS_TOTAL "\"",
        "\"" LOINC_HEART_RATE "\"", "\"" LOINC_SPO2 "\"", "\"" LOINC_SPO2_ARTERIAL "\"",
        "\"" LOINC_BODY_TEMP "\"",
    };
    for (size_t i = 0; i < sizeof codes / sizeof codes[0]; i++)
        if (span_contains(start, end, codes[i])) return 1;
    return 0;
}

int fhir_build_from_record(const char *record, const vitals_msg_t *v,
                           char *buf, size_t buflen, char *err, size_t errlen)
{
    out_t o = { buf, buflen, 0, 0 };

    /* Find prefetch.Observation, the list we are going to rewrite. */
    const char *prefetch = json_find_key(record, "prefetch");
    if (!prefetch || *prefetch != '{') {
        snprintf(err, errlen, "records.json has no \"prefetch\" object");
        return -1;
    }
    const char *list = json_find_key(prefetch, "Observation");
    if (!list || *list != '[') {
        snprintf(err, errlen, "records.json has no prefetch.Observation list");
        return -1;
    }

    /* The patient id the record uses, so the live readings point to the same patient. */
    char pid[PATIENT_ID_MAX + 32] = "";
    const char *ctx = json_find_key(record, "context");
    const char *idv = ctx && *ctx == '{' ? json_find_key(ctx, "patientId") : NULL;
    if (!idv || *idv != '"' || json_copy_string(idv, pid, sizeof pid) != 0 || !pid[0])
        snprintf(pid, sizeof pid, "%s", v->patient_id);

    char when[32];
    now_iso(when, sizeof when);

    /* 1. Everything before the list, including its '[' */
    put(&o, "%.*s", (int)(list + 1 - record), record);

    /* 2. The stored Observations we keep (labs, oxygen...). Stored vital signs
     *    are dropped: the live ones replace them, so a sensor that is missing
     *    now really counts as missing instead of falling back to an old value. */
    int first = 1;
    const char *p = json_skip_ws(list + 1);
    while (*p && *p != ']') {
        const char *e = json_skip_value(p);
        if (!e) {
            snprintf(err, errlen, "records.json: broken Observation list");
            return -1;
        }
        if (!is_live_vital(p, e)) {
            put(&o, "%s\n      %.*s", first ? "" : ",", (int)(e - p), p);
            first = 0;
        }
        p = json_skip_ws(e);
        if (*p == ',') p = json_skip_ws(p + 1);
    }
    if (*p != ']') {
        snprintf(err, errlen, "records.json: Observation list not closed");
        return -1;
    }

    /* 3. The live readings from the monitor */
    live_observations(&o, &first, v, when, pid);
    put(&o, "\n    ");

    /* 4. Everything from the list's ']' to the end */
    put(&o, "%s", p);

    if (o.overflow) {
        snprintf(err, errlen, "request bigger than %zu bytes", buflen);
        return -1;
    }
    return (int)o.len;
}
