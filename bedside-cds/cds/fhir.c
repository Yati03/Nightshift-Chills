/*
 * fhir.c - see fhir.h.
 */
#include "fhir.h"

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
static void observation(out_t *o, int *first, uint32_t seq, const char *when,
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
    put(o, "\"subject\":{\"reference\":\"Patient/%s\"},", SIM_PATIENT_ID);
    put(o, "\"effectiveDateTime\":\"%s\",", when);
    if (tenths)
        put(o, "\"valueQuantity\":{\"value\":%d.%d,", (int)(value / 10), (int)(value % 10));
    else
        put(o, "\"valueQuantity\":{\"value\":%d,", (int)value);
    put(o, "\"unit\":\"%s\",\"system\":\"http://unitsofmeasure.org\",\"code\":\"%s\"}}",
        unit_text, ucum);
    *first = 0;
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
    observation(&o, &first, v->seq, when, LOINC_RESP_RATE,   "Respiratory rate",
                v->resp_rate, 0, "breaths/minute", "/min");
    observation(&o, &first, v->seq, when, LOINC_SYSTOLIC_BP, "Systolic blood pressure",
                v->systolic_bp, 0, "mmHg", "mm[Hg]");
    observation(&o, &first, v->seq, when, LOINC_GCS_TOTAL,   "Glasgow coma score total",
                v->gcs, 0, "score", "{score}");
    observation(&o, &first, v->seq, when, LOINC_HEART_RATE,  "Heart rate",
                v->heart_rate, 0, "beats/minute", "/min");
    observation(&o, &first, v->seq, when, LOINC_SPO2,        "Oxygen saturation",
                v->spo2, 0, "%", "%");
    observation(&o, &first, v->seq, when, LOINC_BODY_TEMP,   "Body temperature",
                v->temp_c_x10, 1, "C", "Cel");
    put(&o, "\n    ],\n");

    /* Keys other services ask for, sent empty so they never answer 412. */
    put(&o, "    \"Procedure\":[],\n    \"Encounter\":[],\n"
            "    \"MedicationStatement\":[],\n    \"MedicationDispense\":[]\n");
    put(&o, "  }\n}\n");

    return o.overflow ? -1 : (int)o.len;
}
