/*
 * advice.h - asks CQL Services for detailed guidance when the alarm starts.
 *
 * Ways to run it (chosen with gateway options, see gateway.c):
 *   - no service set            -> placeholder text, no network (default)
 *   - service + request file    -> sends that saved JSON file as-is
 *                                  (plumbing test with the bundled services)
 *   - service, patient record   -> the patient's records.json with the live
 *                                  readings in place of the stored ones
 *   - service, no record        -> the built-in demo patient with the live readings
 */
#ifndef ADVICE_H
#define ADVICE_H

#include <stddef.h>
#include "../common/vitals.h"
#include "../safety/safety.h"

typedef struct {
    const char *host;          /* "127.0.0.1" */
    int         port;          /* 3000 */
    const char *service;       /* CDS Hooks service id, e.g. "sepsis"; NULL = placeholder */
    const char *request_file;  /* optional: send this file instead of building one */
    int         timeout_ms;    /* give up after this long */
} advice_config_t;

/* Call once at startup. Returns 0, or -1 if the request file can't be read. */
int advice_init(const advice_config_t *cfg);

/* Fills `out` with guidance text. `record` is the patient's records.json text,
 * or NULL for the built-in demo patient. Returns 0 on success, -1 if guidance
 * is unavailable (then `out` holds the reason). The alarm stands either way. */
int advice_fetch(const vitals_msg_t *v, const safety_result_t *s, const char *record,
                 char *out, size_t outlen);

#endif
