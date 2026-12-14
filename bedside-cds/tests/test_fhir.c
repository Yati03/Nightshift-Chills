/*
 * test_fhir.c - checks the FHIR request builder.
 * Run with:  make test
 *
 * These are quick text checks. For a full check that the JSON is valid,
 * see "Test D" in the README (send it to CQL Services, expect HTTP 200).
 */
#include <stdio.h>
#include <string.h>
#include "../cds/fhir.h"

static int failures = 0, total = 0;

static void check(const char *name, int cond)
{
    total++;
    if (!cond) failures++;
    printf("%s  %s\n", cond ? "PASS" : "FAIL", name);
}

static int count(const char *hay, const char *needle)
{
    int c = 0;
    for (const char *p = hay; (p = strstr(p, needle)); p += strlen(needle)) c++;
    return c;
}

int main(void)
{
    static char buf[64 * 1024];
    vitals_msg_t v = { .type = MSG_VITALS, .seq = 7,
                       .resp_rate = 24, .systolic_bp = 95, .gcs = 15,
                       .heart_rate = 118, .spo2 = 93, .temp_c_x10 = 386 };

    int n = fhir_build_request(&v, buf, sizeof buf);
    check("request builds", n > 0 && (size_t)n == strlen(buf));
    check("all six vital signs present", count(buf, "\"resourceType\":\"Observation\"") == 6);
    check("breathing uses LOINC 9279-1 with value 24",
          strstr(buf, "\"code\":\"9279-1\"") && strstr(buf, "\"value\":24,"));
    check("systolic uses LOINC 8480-6 and unit mm[Hg]",
          strstr(buf, "\"code\":\"8480-6\"") && strstr(buf, "\"code\":\"mm[Hg]\""));
    check("temperature written as 38.6, not 386", strstr(buf, "\"value\":38.6,") != NULL);
    check("patient id matches context", count(buf, SIM_PATIENT_ID) >= 2);
    check("all prefetch keys present",
          strstr(buf, "\"Patient\":") && strstr(buf, "\"Observation\":") &&
          strstr(buf, "\"Condition\":") && strstr(buf, "\"MedicationRequest\":") &&
          strstr(buf, "\"Procedure\":") && strstr(buf, "\"Encounter\":") &&
          strstr(buf, "\"MedicationStatement\":") && strstr(buf, "\"MedicationDispense\":"));
    check("time is UTC ISO format", strstr(buf, "Z\",\"valueQuantity\"") != NULL);
    check("braces balance", count(buf, "{") == count(buf, "}"));
    check("brackets balance", count(buf, "[") == count(buf, "]"));

    /* Missing reading: left out, never sent as -1 */
    v.gcs = VITAL_MISSING;
    n = fhir_build_request(&v, buf, sizeof buf);
    check("missing GCS: request still builds", n > 0);
    check("missing GCS: only five Observations", count(buf, "\"resourceType\":\"Observation\"") == 5);
    check("missing GCS: no GCS code in request", strstr(buf, "9269-2") == NULL);
    check("missing GCS: no -1 anywhere", strstr(buf, "-1,") == NULL && strstr(buf, ":-1") == NULL);

    /* All readings missing: still valid, empty list */
    vitals_msg_t none = { .type = MSG_VITALS, .seq = 8,
                          .resp_rate = VITAL_MISSING, .systolic_bp = VITAL_MISSING,
                          .gcs = VITAL_MISSING, .heart_rate = VITAL_MISSING,
                          .spo2 = VITAL_MISSING, .temp_c_x10 = VITAL_MISSING };
    n = fhir_build_request(&none, buf, sizeof buf);
    check("no readings at all: builds with empty Observation list",
          n > 0 && count(buf, "\"resourceType\":\"Observation\"") == 0);

    /* Too-small buffer: must refuse, never cut the request short */
    char tiny[200];
    check("buffer too small -> refused (-1)", fhir_build_request(&v, tiny, sizeof tiny) == -1);

    printf("\n%d of %d tests passed\n", total - failures, total);
    return failures ? 1 : 0;
}
