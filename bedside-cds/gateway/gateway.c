/*
 * gateway.c - the messenger. Receives readings from one or more monitors,
 * runs the NEWS2 safety check, replies at once, and asks CQL Services for
 * guidance when a patient's alarm starts.
 *
 * Order of work for each reading:
 *   1. receive the readings (any connected monitor, any patient)
 *   2. run the safety check (fast, local, no network)
 *   3. REPLY IMMEDIATELY with the safety result, so the alarm never waits
 *   4. if that patient's alarm just started, or went up from MEDIUM to HIGH,
 *      ask CQL Services for guidance; it rides along with that patient's next reply
 *
 * Each patient has their own state (alarm active or not, guidance waiting).
 * An alarm stays "latched" until the patient has been below MEDIUM for 5
 * readings in a row, so a value hovering around a limit doesn't trigger a
 * new CQL request every minute (alarm latching, as in IEC 60601-1-8).
 *
 * Usage:
 *   ./gateway --service sepsis                  the real thing
 *   ./gateway                                   placeholder guidance, no network
 *   ./gateway --service statin-use --request-file <file>
 *                                               plumbing test: always send a saved file
 * More options: --patients <folder> (default: patients)
 *               --host 127.0.0.1  --port 3000  --timeout-ms 2000
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>

#include "../common/vitals.h"
#include "../common/transport.h"
#include "../safety/safety.h"
#include "advice.h"

#define MAX_PATIENTS   32
#define RECORD_MAX     (256 * 1024)
#define CALM_TO_CLEAR  5        /* readings below MEDIUM before an alarm clears */

typedef struct {
    int           used;
    char          id[PATIENT_ID_MAX];      /* "" = the built-in demo patient */
    char         *record;                  /* records.json text, NULL if none */
    char          record_problem[640];     /* why the record couldn't be loaded */
    int           active;                  /* alarm latched? */
    alert_level_t asked_level;             /* level when CQL was last asked */
    int           calm;                    /* readings in a row below MEDIUM */
    uint32_t      last_seq;
    int           pending;                 /* guidance waiting to be sent */
    char          advice[sizeof(((reply_msg_t *)0)->advice)];
} patient_t;

static patient_t g_patients[MAX_PATIENTS];
static const char *g_patients_dir = "patients";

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

/* Patient names become folder names, so only allow safe characters. */
static int valid_id(const char *id)
{
    for (const char *p = id; *p; p++)
        if (!(isalnum((unsigned char)*p) || *p == '-' || *p == '_')) return 0;
    return 1;
}

static void load_record(patient_t *pt)
{
    char path[512];
    if (!valid_id(pt->id)) {
        snprintf(pt->record_problem, sizeof pt->record_problem, "invalid patient name");
        return;
    }
    snprintf(path, sizeof path, "%s/%s/records.json", g_patients_dir, pt->id);
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(pt->record_problem, sizeof pt->record_problem, "cannot open %s", path);
        return;
    }
    char *buf = malloc(RECORD_MAX);
    if (!buf) {
        fclose(f);
        snprintf(pt->record_problem, sizeof pt->record_problem, "out of memory");
        return;
    }
    size_t n = fread(buf, 1, RECORD_MAX - 1, f);
    int too_big = !feof(f);
    fclose(f);
    if (too_big) {
        free(buf);
        snprintf(pt->record_problem, sizeof pt->record_problem, "%s is too big", path);
        return;
    }
    buf[n] = '\0';
    pt->record = buf;
}

/* Finds this patient's state, creating it (and loading the record) the first time. */
static patient_t *patient_for(const char *id)
{
    patient_t *free_slot = NULL;
    for (int i = 0; i < MAX_PATIENTS; i++) {
        if (g_patients[i].used && strcmp(g_patients[i].id, id) == 0) return &g_patients[i];
        if (!g_patients[i].used && !free_slot) free_slot = &g_patients[i];
    }
    if (!free_slot) return NULL;
    memset(free_slot, 0, sizeof *free_slot);
    free_slot->used = 1;
    snprintf(free_slot->id, sizeof free_slot->id, "%s", id);
    if (id[0]) {
        load_record(free_slot);
        if (free_slot->record)
            printf("gateway: [%s] new patient, record loaded from %s/%s/records.json\n",
                   id, g_patients_dir, id);
        else
            printf("gateway: [%s] new patient, NO record (%s)\n", id, free_slot->record_problem);
    } else {
        printf("gateway: [demo] new patient: the built-in demo patient\n");
    }
    return free_slot;
}

static int is_alarm(alert_level_t l)
{
    return l == LEVEL_MEDIUM || l == LEVEL_HIGH;
}

static void describe(const safety_result_t *s, const patient_t *pt, char *out, size_t len)
{
    char extra[96] = "";
    if (is_alarm(s->level) && s->missing)
        snprintf(extra, sizeof extra, " (%d missing: score is a minimum)", s->missing);
    if (pt->active && !is_alarm(s->level))
        snprintf(extra, sizeof extra, " | alarm latched, %d/%d calm readings", pt->calm, CALM_TO_CLEAR);

    switch (s->level) {
    case LEVEL_HIGH:
        snprintf(out, len, "HIGH: NEWS2 %d, emergency response%s", s->score, extra); break;
    case LEVEL_MEDIUM:
        snprintf(out, len, "MEDIUM: NEWS2 %d, urgent clinician review%s", s->score, extra); break;
    case LEVEL_LOW_MEDIUM:
        snprintf(out, len, "LOW-MEDIUM: NEWS2 %d, single red score, urgent ward review%s", s->score, extra); break;
    case LEVEL_LOW:
        snprintf(out, len, "LOW: NEWS2 %d, nurse to assess%s", s->score, extra); break;
    case LEVEL_INCOMPLETE:
        snprintf(out, len, "INCOMPLETE DATA: NEWS2 at least %d, %d reading(s) missing, measure now%s",
                 s->score, s->missing, extra); break;
    default:
        snprintf(out, len, "OK: NEWS2 0%s", extra); break;
    }
}

static void ask_cql(patient_t *pt, const vitals_msg_t *v, const safety_result_t *s, const char *why)
{
    const char *label = pt->id[0] ? pt->id : "demo";
    if (pt->id[0] && !pt->record) {
        snprintf(pt->advice, sizeof pt->advice,
                 "Detailed guidance unavailable: no record for patient '%s' (%s). The alarm stands.",
                 pt->id, pt->record_problem);
        pt->pending = 1;
        printf("gateway: [%s] %s, but no record to send: %s\n", label, why, pt->record_problem);
        return;
    }
    double t0 = now_ms();
    int rc = advice_fetch(v, s, pt->record, pt->advice, sizeof pt->advice);
    printf("gateway: [%s] %s -> asked CQL in %.1f ms: %.150s%s\n", label, why, now_ms() - t0,
           pt->advice, strlen(pt->advice) > 150 ? "..." : "");
    if (rc != 0) {
        /* Keep the reason in the log, show the nurse a clear message. */
        snprintf(pt->advice, sizeof pt->advice,
                 "Detailed guidance unavailable. The alarm stands: follow the escalation protocol.");
    }
    pt->asked_level = s->level;
    pt->pending = 1;
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "usage: %s [--service <id>] [--patients <folder>] [--request-file <file>]\n"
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
        else if (!strcmp(a, "--patients"))     g_patients_dir = val;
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
    printf("gateway: ready, registered as '%s' (several monitors can connect)\n", GATEWAY_NAME);
    if (cfg.service)
        printf("gateway: on a new alarm (NEWS2 5+), will ask http://%s:%d/cds-services/%s using %s\n",
               cfg.host, cfg.port, cfg.service,
               cfg.request_file ? cfg.request_file : "each patient's records.json + live readings");
    else
        printf("gateway: no --service given, guidance will be placeholder text\n");
    printf("gateway: patient records from ./%s/<name>/records.json\n", g_patients_dir);
    fflush(stdout);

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
            snprintf(reply.text, sizeof reply.text,
                     "bad message (%d bytes): rebuild monitor and gateway together", n);
            tp_reply(who, &reply, sizeof reply);
            continue;
        }
        v.patient_id[PATIENT_ID_MAX - 1] = '\0';

        patient_t *pt = patient_for(v.patient_id);
        if (!pt) {
            reply.level = LEVEL_INCOMPLETE;
            snprintf(reply.text, sizeof reply.text, "too many patients (max %d)", MAX_PATIENTS);
            tp_reply(who, &reply, sizeof reply);
            continue;
        }
        if (v.seq <= pt->last_seq) {
            /* That patient's monitor restarted: start fresh. */
            pt->active = 0; pt->calm = 0; pt->pending = 0; pt->asked_level = LEVEL_OK;
        }
        pt->last_seq = v.seq;

        /* 2. the safety check */
        safety_result_t s = safety_check(&v);

        /* Alarm latching: count calm readings before clearing an active alarm. */
        if (is_alarm(s.level)) pt->calm = 0;
        else if (pt->active) pt->calm++;

        reply.seq = v.seq;
        reply.level = s.level;
        reply.score = s.score;
        reply.missing = s.missing;
        describe(&s, pt, reply.text, sizeof reply.text);
        if (pt->pending) {
            snprintf(reply.advice, sizeof reply.advice, "%s", pt->advice);
            pt->pending = 0;
        }

        /* 3. reply right away */
        if (tp_reply(who, &reply, sizeof reply) == -1)
            perror("gateway: reply failed");

        const char *label = pt->id[0] ? pt->id : "demo";
        printf("gateway: [%s] #%u %s NEWS2 %d (missing %d)\n",
               label, (unsigned)v.seq, safety_level_name(s.level), s.score, s.missing);

        /* 4. the "situation" that triggers CQL */
        if (is_alarm(s.level)) {
            if (!pt->active) {
                pt->active = 1;
                ask_cql(pt, &v, &s, s.level == LEVEL_HIGH ? "HIGH alarm started" : "MEDIUM alarm started");
            } else if (s.level == LEVEL_HIGH && pt->asked_level == LEVEL_MEDIUM) {
                ask_cql(pt, &v, &s, "escalated from MEDIUM to HIGH");
            }
        } else if (pt->active && pt->calm >= CALM_TO_CLEAR) {
            pt->active = 0;
            pt->asked_level = LEVEL_OK;
            pt->calm = 0;
            printf("gateway: [%s] alarm cleared after %d calm readings\n", label, CALM_TO_CLEAR);
        }
        fflush(stdout);
    }
}
