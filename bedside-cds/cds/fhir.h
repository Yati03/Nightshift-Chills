/*
 * fhir.h - turns monitor readings into a CDS Hooks request for CQL Services.
 *
 * The request carries:
 *   - hook / hookInstance / context   (who and what this is about)
 *   - prefetch.Patient                (the simulated patient: age, sex)
 *   - prefetch.Condition              (their record: type 2 diabetes)
 *   - prefetch.MedicationRequest      (their record: a beta-blocker)
 *   - prefetch.Observation            (the vital signs, one FHIR Observation each)
 *   - every other prefetch key CQL Services' bundled services ask for,
 *     as an empty list (a missing key makes CQL Services answer 412)
 *
 * A missing reading (VITAL_MISSING) is left out entirely, never sent as -1.
 *
 * fhir_build_request builds the built-in demo patient from scratch;
 * fhir_build_from_record uses a patient's own records.json instead.
 */
#ifndef CDS_FHIR_H
#define CDS_FHIR_H

#include <stddef.h>
#include "../common/vitals.h"

#define SIM_PATIENT_ID "sim-patient-1"

/* LOINC codes for each vital sign. Your CQL rule must use the same ones. */
#define LOINC_HEART_RATE   "8867-4"
#define LOINC_SYSTOLIC_BP  "8480-6"
#define LOINC_RESP_RATE    "9279-1"
#define LOINC_GCS_TOTAL    "9269-2"
#define LOINC_SPO2         "59408-5"
#define LOINC_SPO2_ARTERIAL "2708-6"
#define LOINC_BODY_TEMP    "8310-5"

/* Writes the full JSON request into buf. Returns its length, or -1 if
 * it did not fit (the request is never silently cut short). */
int fhir_build_request(const vitals_msg_t *v, char *buf, size_t buflen);

/* Same, for a patient from the patients/ folder: takes their records.json
 * (a CDS Hooks request), removes any stored vital signs from
 * prefetch.Observation, and adds the live readings instead. Labs, oxygen,
 * conditions and medications are kept as they are.
 * Returns the length, or -1 with a reason in err. */
int fhir_build_from_record(const char *record, const vitals_msg_t *v,
                           char *buf, size_t buflen, char *err, size_t errlen);

#endif
