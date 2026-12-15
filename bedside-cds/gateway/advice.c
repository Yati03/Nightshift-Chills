/*
 * advice.c - see advice.h.
 */
#include "advice.h"

#include <stdio.h>
#include <string.h>

#include "../cds/http.h"
#include "../cds/fhir.h"
#include "../cds/cards.h"

#define REQ_MAX   (512 * 1024)
#define RESP_MAX  (256 * 1024)

static advice_config_t g_cfg;
static char g_request[REQ_MAX];     /* static: too big for the stack */
static char g_response[RESP_MAX];
static int  g_request_from_file = 0;

int advice_init(const advice_config_t *cfg)
{
    g_cfg = *cfg;
    if (g_cfg.service && g_cfg.request_file) {
        FILE *f = fopen(g_cfg.request_file, "rb");
        if (!f) {
            perror(g_cfg.request_file);
            return -1;
        }
        size_t n = fread(g_request, 1, sizeof g_request - 1, f);
        int too_big = !feof(f);
        fclose(f);
        if (too_big) {
            fprintf(stderr, "%s: file bigger than %d bytes\n", g_cfg.request_file, REQ_MAX);
            return -1;
        }
        g_request[n] = '\0';
        g_request_from_file = 1;
    }
    return 0;
}

int advice_fetch(const vitals_msg_t *v, const safety_result_t *s, const char *record,
                 char *out, size_t outlen)
{
    if (!g_cfg.service) {
        snprintf(out, outlen,
                 "[placeholder - no CQL service set] NEWS2 %d. "
                 "Start the gateway with --service <id> to ask CQL Services.",
                 s->score);
        return 0;
    }

    /* 1. the request: a saved file, the patient's record + live readings,
     *    or the built-in demo patient + live readings */
    char path[160], err[200];
    if (!g_request_from_file) {
        if (record) {
            if (fhir_build_from_record(record, v, g_request, sizeof g_request, err, sizeof err) < 0) {
                snprintf(out, outlen, "guidance unavailable: %s", err);
                return -1;
            }
        } else if (fhir_build_request(v, g_request, sizeof g_request) < 0) {
            snprintf(out, outlen, "request too big to build");
            return -1;
        }
    }

    /* 2. send it */
    snprintf(path, sizeof path, "/cds-services/%s", g_cfg.service);
    http_response_t resp;
    if (http_post_json(g_cfg.host, g_cfg.port, path, g_request, g_cfg.timeout_ms,
                       g_response, sizeof g_response, &resp, err, sizeof err) == -1) {
        snprintf(out, outlen, "guidance unavailable: %s", err);
        return -1;
    }
    if (resp.status != 200) {
        snprintf(out, outlen, "guidance unavailable: CQL Services answered HTTP %d "
                 "(see its terminal for details)", resp.status);
        return -1;
    }

    /* 3. read the cards */
    cards_result_t cards;
    if (cards_parse(resp.body, &cards) == -1) {
        snprintf(out, outlen, "guidance unavailable: answer was not a list of cards");
        return -1;
    }
    if (cards.count == 0) {
        snprintf(out, outlen, "CQL Services (%s): no recommendation for this patient",
                 g_cfg.service);
        return 0;
    }
    snprintf(out, outlen, "[%s] %s: %s", cards.indicator[0] ? cards.indicator : "info",
             cards.summary, cards.detail);
    return 0;
}
