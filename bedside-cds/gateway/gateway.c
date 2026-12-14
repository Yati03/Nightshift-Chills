/*
 * gateway.c - the messenger. Receives readings, runs the safety check,
 * replies at once, and asks CQL Services for guidance when the alarm starts.
 *
 * Order of work for each reading:
 *   1. receive the readings from the monitor
 *   2. run the safety check (fast, local, no network)
 *   3. REPLY IMMEDIATELY with the safety result, so the alarm never waits
 *   4. if the alarm just started (the "situation"), ask CQL Services for
 *      guidance; it rides along with the next reply
 *
 * Usage:
 *   ./gateway                                   placeholder guidance, no network
 *   ./gateway --service statin-use --request-file <file>
 *                                               plumbing test: send a saved file
 *   ./gateway --service cond-med-count-r4       send FHIR built from the readings
 *   ./gateway --service sepsis                  the real thing (your own rule)
 * More options: --host 127.0.0.1  --port 3000  --timeout-ms 2000
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>

#include "../common/vitals.h"
#include "../common/transport.h"
#include "../safety/safety.h"
#include "advice.h"

static void on_signal(int sig)
{
    (void)sig;
    tp_server_close(GATEWAY_NAME);
    _exit(0);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void describe(const safety_result_t *s, char *out, size_t len)
{
    switch (s->level) {
    case LEVEL_ALARM:
        snprintf(out, len, "ALARM: possible sepsis (qSOFA %d/3), notify nurse", s->score);
        break;
    case LEVEL_WATCH:
        snprintf(out, len, "WATCH: 1 warning sign (qSOFA 1/3)");
        break;
    case LEVEL_INCOMPLETE:
        snprintf(out, len, "INCOMPLETE DATA: %d reading(s) missing, sepsis not ruled out",
                 s->missing);
        break;
    default:
        if (s->missing)
            snprintf(out, len, "OK (%d reading(s) missing)", s->missing);
        else
            snprintf(out, len, "OK");
        break;
    }
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "usage: %s [--service <id>] [--request-file <file>]\n"
            "          [--host <ip>] [--port <n>] [--timeout-ms <n>]\n", prog);
}

int main(int argc, char **argv)
{
    advice_config_t cfg = { "127.0.0.1", 3000, NULL, NULL, 2000 };

    /* Every option comes as a pair: --name value */
    for (int i = 1; i < argc; i += 2) {
        const char *a = argv[i];
        const char *val = (i + 1 < argc) ? argv[i + 1] : NULL;
        if (!val) { usage(argv[0]); return 2; }
        if      (!strcmp(a, "--service"))      cfg.service = val;
        else if (!strcmp(a, "--request-file")) cfg.request_file = val;
        else if (!strcmp(a, "--host"))         cfg.host = val;
        else if (!strcmp(a, "--port"))         cfg.port = atoi(val);
        else if (!strcmp(a, "--timeout-ms"))   cfg.timeout_ms = atoi(val);
        else { usage(argv[0]); return 2; }
    }
    if (cfg.request_file && !cfg.service) {
        fprintf(stderr, "--request-file needs --service too\n");
        return 2;
    }
    if (advice_init(&cfg) == -1)
        return 1;

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    if (tp_server_open(GATEWAY_NAME) == -1) {
        perror("gateway: could not register name");
        return 1;
    }
    printf("gateway: ready, registered as '%s'\n", GATEWAY_NAME);
    if (cfg.service)
        printf("gateway: on a new alarm, will ask http://%s:%d/cds-services/%s (%s)\n",
               cfg.host, cfg.port, cfg.service,
               cfg.request_file ? cfg.request_file : "request built from readings");
    else
        printf("gateway: no --service given, guidance will be placeholder text\n");
    fflush(stdout);

    alert_level_t last_level = LEVEL_OK;
    char advice[sizeof(((reply_msg_t *)0)->advice)] = "";
    int  advice_pending = 0;   /* guidance fetched but not yet sent to the monitor */

    for (;;) {
        vitals_msg_t v;
        tp_client_t who;
        int n = tp_receive(&v, sizeof v, &who);
        if (n == -1) {
            perror("gateway: receive failed");
            return 1;
        }

        reply_msg_t reply;
        memset(&reply, 0, sizeof reply);

        if (n != (int)sizeof v || v.type != MSG_VITALS) {
            reply.level = LEVEL_INCOMPLETE;
            snprintf(reply.text, sizeof reply.text, "bad message (%d bytes)", n);
            tp_reply(who, &reply, sizeof reply);
            continue;
        }

        /* 2. the safety check */
        safety_result_t s = safety_check(&v);
        reply.seq = v.seq;
        reply.level = s.level;
        reply.score = s.score;
        describe(&s, reply.text, sizeof reply.text);

        if (advice_pending) {
            snprintf(reply.advice, sizeof reply.advice, "%s", advice);
            advice_pending = 0;
        }

        /* 3. reply right away */
        if (tp_reply(who, &reply, sizeof reply) == -1)
            perror("gateway: reply failed");

        printf("gateway: #%u %s (score %d, missing %d)\n",
               (unsigned)v.seq, safety_level_name(s.level), s.score, s.missing);

        /* 4. the alarm just started: this is the "situation" that triggers CQL */
        if (s.level == LEVEL_ALARM && last_level != LEVEL_ALARM) {
            double t0 = now_ms();
            int rc = advice_fetch(&v, &s, advice, sizeof advice);
            printf("gateway: asked for guidance in %.1f ms: %s\n", now_ms() - t0, advice);
            if (rc != 0) {
                /* Keep the reason in the log, show the nurse a clear message. */
                snprintf(advice, sizeof advice,
                         "Detailed guidance unavailable. The alarm stands: follow the sepsis protocol.");
            }
            advice_pending = 1;
        }
        if (s.level == LEVEL_OK)
            advice[0] = '\0';

        last_level = s.level;
        fflush(stdout);
    }
}
