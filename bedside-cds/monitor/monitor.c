/*
 * monitor.c - the fake bedside monitor.
 *
 * Plays one patient's vital-sign story. Every tick (= 1 minute of patient
 * time) it sends one set of readings to the gateway, waits for the answer,
 * and prints one line. Several monitors can run at once, one per terminal,
 * each with its own patient: the gateway serves them all.
 *
 * Where the story comes from:
 *   --patient <name>   patients/<name>/vitals.csv (checkpoints; minutes in
 *                      between are blended; '-' = sensor not reporting)
 *   (no --patient)     the built-in demo story
 *
 * Randomness, so every run is a little different (like a real patient):
 *   - every reading gets small random variation (on by default; --no-noise to turn off)
 *   - --dropout P: each sensor fails a reading with probability P (e.g. 0.05)
 *   - --seed N: repeat exactly the same random run (the seed is printed at start)
 *
 * Usage:  ./monitor [--patient <name>] [--patients <folder>] [--fast] [--loop]
 *                   [--no-noise] [--dropout P] [--seed N] [--missing-gcs]
 *   --fast          0.2 s per minute instead of 2 s
 *   --loop          start the story again when it ends
 *   --missing-gcs   built-in story only: GCS drops out from minute 25 to 40
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../common/vitals.h"
#include "../common/transport.h"

/* ---- the patient story ---------------------------------------------- */

#define MAX_KEYFRAMES 64
#define HOLD_MINUTES  5   /* after the story ends, keep the last values this long, so
                             guidance asked for on the last minute still arrives */

typedef struct {
    int minute;
    int hr, sbp, rr, gcs, spo2, temp_x10;   /* VITAL_MISSING = sensor not reporting */
} keyframe_t;

/* Built-in demo story (used when no --patient is given). */
static const keyframe_t demo_story[] = {
    /* min   HR  SBP  RR  GCS SpO2 Temp */
    {   0,   78, 124, 14,  15,  98, 369 },
    {  15,   82, 120, 15,  15,  97, 372 },
    {  28,  102, 108, 21,  15,  95, 381 },
    {  34,  110, 102, 23,  15,  94, 385 },
    {  38,  116,  96, 24,  15,  93, 387 },
    {  45,  124,  86, 27,  13,  91, 390 },
};

static keyframe_t story[MAX_KEYFRAMES];
static int story_len = 0;

/* One field of vitals.csv: a number, or '-' for a sensor not reporting.
 * Temperature (tenths = 1) may have one decimal: 38.6 -> 386. */
static int parse_field(const char *s, int tenths, int *out)
{
    while (*s == ' ') s++;
    if (*s == '-' && (s[1] == '\0' || s[1] == ' ' || s[1] == '\r' || s[1] == '\n')) {
        *out = VITAL_MISSING;
        return 0;
    }
    char *end;
    double d = strtod(s, &end);
    if (end == s) return -1;
    *out = (int)(tenths ? d * 10.0 + (d >= 0 ? 0.5 : -0.5) : d + (d >= 0 ? 0.5 : -0.5));
    return 0;
}

/* Reads patients/<name>/vitals.csv. Returns 0, or -1 with a message printed. */
static int load_vitals_csv(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "monitor: cannot open %s\n", path);
        return -1;
    }
    char line[256];
    int lineno = 0;
    story_len = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == '\0') continue;   /* comment / blank */
        if (strncmp(p, "minute", 6) == 0) continue;                          /* header */
        if (story_len >= MAX_KEYFRAMES) {
            fprintf(stderr, "monitor: %s: more than %d rows\n", path, MAX_KEYFRAMES);
            fclose(f);
            return -1;
        }
        int vals[7];
        int nf = 0;
        for (char *tok = strtok(p, ","); tok && nf < 7; tok = strtok(NULL, ","), nf++) {
            if (parse_field(tok, nf == 6, &vals[nf]) == -1) {
                fprintf(stderr, "monitor: %s line %d: bad value '%s'\n", path, lineno, tok);
                fclose(f);
                return -1;
            }
        }
        if (nf != 7 || vals[0] == VITAL_MISSING) {
            fprintf(stderr, "monitor: %s line %d: need minute,heart_rate,systolic_bp,resp_rate,gcs,spo2,temp\n",
                    path, lineno);
            fclose(f);
            return -1;
        }
        keyframe_t k = { vals[0], vals[1], vals[2], vals[3], vals[4], vals[5], vals[6] };
        if (story_len > 0 && k.minute <= story[story_len - 1].minute) {
            fprintf(stderr, "monitor: %s line %d: minutes must go up\n", path, lineno);
            fclose(f);
            return -1;
        }
        story[story_len++] = k;
    }
    fclose(f);
    if (story_len < 1) {
        fprintf(stderr, "monitor: %s has no rows\n", path);
        return -1;
    }
    return 0;
}

/* Blend between two checkpoints. At a checkpoint, its own value is used.
 * Between two checkpoints, a missing value at either end means missing. */
static int blend(int a, int b, int minute, int m0, int m1)
{
    if (minute <= m0) return a;
    if (minute >= m1) return b;
    if (a == VITAL_MISSING || b == VITAL_MISSING) return VITAL_MISSING;
    double t = (double)(minute - m0) / (double)(m1 - m0);
    double x = a + (b - a) * t;
    return (int)(x >= 0 ? x + 0.5 : x - 0.5);
}

static vitals_msg_t vitals_at(int minute)
{
    int i = 0;
    while (i < story_len - 2 && minute > story[i + 1].minute)
        i++;
    const keyframe_t *a = &story[i];
    const keyframe_t *b = story_len > 1 ? &story[i + 1] : &story[i];

    vitals_msg_t v;
    memset(&v, 0, sizeof v);
    v.type        = MSG_VITALS;
    v.heart_rate  = blend(a->hr,       b->hr,       minute, a->minute, b->minute);
    v.systolic_bp = blend(a->sbp,      b->sbp,      minute, a->minute, b->minute);
    v.resp_rate   = blend(a->rr,       b->rr,       minute, a->minute, b->minute);
    v.gcs         = blend(a->gcs,      b->gcs,      minute, a->minute, b->minute);
    v.spo2        = blend(a->spo2,     b->spo2,     minute, a->minute, b->minute);
    v.temp_c_x10  = blend(a->temp_x10, b->temp_x10, minute, a->minute, b->minute);
    return v;
}

/* ---- randomness ------------------------------------------------------ */

/* A small random number generator of our own (xorshift), so a run can be
 * repeated exactly with --seed on any system. */
static uint32_t rng_state = 1;

static uint32_t rng_next(void)
{
    uint32_t x = rng_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return rng_state = x;
}

static int rnd_between(int lo, int hi)            /* inclusive */
{
    return lo + (int)(rng_next() % (uint32_t)(hi - lo + 1));
}

static double rnd_unit(void)                      /* 0 <= x < 1 */
{
    return (rng_next() >> 8) / 16777216.0;
}

static int clamp(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

/* Small, realistic beat-to-beat variation. */
static void add_noise(vitals_msg_t *v)
{
    if (v->heart_rate  != VITAL_MISSING) v->heart_rate  = clamp(v->heart_rate  + rnd_between(-3, 3), 20, 250);
    if (v->systolic_bp != VITAL_MISSING) v->systolic_bp = clamp(v->systolic_bp + rnd_between(-4, 4), 40, 280);
    if (v->resp_rate   != VITAL_MISSING) v->resp_rate   = clamp(v->resp_rate   + rnd_between(-1, 1), 4, 60);
    if (v->spo2        != VITAL_MISSING) v->spo2        = clamp(v->spo2        + rnd_between(-1, 1), 50, 100);
    if (v->temp_c_x10  != VITAL_MISSING) v->temp_c_x10  = clamp(v->temp_c_x10 + rnd_between(-1, 1), 300, 430);
    /* GCS is a clinical assessment, not a noisy signal: left as is. */
}

/* Each sensor can fail a reading with probability p. */
static void add_dropouts(vitals_msg_t *v, double p)
{
    int32_t *fields[6] = { &v->heart_rate, &v->systolic_bp, &v->resp_rate,
                           &v->gcs, &v->spo2, &v->temp_c_x10 };
    for (int i = 0; i < 6; i++)
        if (rnd_unit() < p) *fields[i] = VITAL_MISSING;
}

/* ---- helpers --------------------------------------------------------- */

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void sleep_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) == -1)
        ;   /* interrupted: keep sleeping the remaining time */
}

static const char *marker(int level)
{
    switch (level) {
    case LEVEL_HIGH:       return "!!!";
    case LEVEL_MEDIUM:     return " !!";
    case LEVEL_LOW_MEDIUM: return "  !";
    case LEVEL_INCOMPLETE: return "  ?";
    default:               return "   ";
    }
}

static void fmt_int(char *out, size_t len, int32_t v, const char *suffix)
{
    if (v == VITAL_MISSING) snprintf(out, len, "--");
    else snprintf(out, len, "%d%s", (int)v, suffix);
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "usage: %s [--patient <name>] [--patients <folder>] [--fast] [--loop]\n"
            "          [--no-noise] [--dropout P] [--seed N] [--missing-gcs]\n", prog);
}

/* ---- main ------------------------------------------------------------ */

int main(int argc, char **argv)
{
    long tick_ms = 2000;
    int missing_gcs = 0, loop = 0, noise = 1;
    double dropout = 0.0;
    const char *patient = NULL, *patients_dir = "patients";
    uint32_t seed = (uint32_t)time(NULL) ^ ((uint32_t)getpid() << 16);
    int seed_given = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *val = (i + 1 < argc) ? argv[i + 1] : NULL;
        if      (!strcmp(a, "--fast"))        tick_ms = 200;
        else if (!strcmp(a, "--loop"))        loop = 1;
        else if (!strcmp(a, "--no-noise"))    noise = 0;
        else if (!strcmp(a, "--missing-gcs")) missing_gcs = 1;
        else if (!strcmp(a, "--patient")  && val) { patient = val; i++; }
        else if (!strcmp(a, "--patients") && val) { patients_dir = val; i++; }
        else if (!strcmp(a, "--dropout")  && val) { dropout = atof(val); i++; }
        else if (!strcmp(a, "--seed")     && val) { seed = (uint32_t)strtoul(val, NULL, 10); seed_given = 1; i++; }
        else { usage(argv[0]); return 2; }
    }
    if (dropout < 0 || dropout > 1) {
        fprintf(stderr, "monitor: --dropout must be between 0 and 1\n");
        return 2;
    }
    if (patient && strlen(patient) >= PATIENT_ID_MAX) {
        fprintf(stderr, "monitor: patient name too long (max %d characters)\n", PATIENT_ID_MAX - 1);
        return 2;
    }
    if (seed == 0) seed = 1;          /* xorshift needs a non-zero start */
    rng_state = seed;

    if (patient) {
        char path[512];
        snprintf(path, sizeof path, "%s/%s/vitals.csv", patients_dir, patient);
        if (load_vitals_csv(path) == -1) return 1;
    } else {
        story_len = (int)(sizeof demo_story / sizeof demo_story[0]);
        memcpy(story, demo_story, sizeof demo_story);
    }
    const int story_end = story[story_len - 1].minute;
    const int run_end = story_end + HOLD_MINUTES;
    const char *label = patient ? patient : "demo";

    printf("Bedside monitor: patient '%s' (SIMULATED - prototype, not a medical device)\n", label);
    printf("Story: %d checkpoints, %d minutes (+%d holding the last values). Noise %s, dropout %.0f%%, seed %u%s\n",
           story_len, story_end, HOLD_MINUTES, noise ? "on" : "off", dropout * 100.0, (unsigned)seed,
           seed_given ? "" : " (use --seed to repeat this run)");
    printf("time   #    HR   BP   RR  GCS  SpO2 Temp   status\n");
    fflush(stdout);

    int conn = -1;
    uint32_t seq = 0;

    do {
        for (int minute = 0; minute <= run_end; minute++) {
            vitals_msg_t v = vitals_at(minute);
            v.seq = ++seq;
            snprintf(v.patient_id, sizeof v.patient_id, "%s", patient ? patient : "");
            if (missing_gcs && !patient && minute >= 25 && minute <= 40)
                v.gcs = VITAL_MISSING;
            if (noise) add_noise(&v);
            if (dropout > 0) add_dropouts(&v, dropout);

            /* Patient clock starts at 09:00. */
            int hh = 9 + minute / 60, mm = minute % 60;
            char hr[16], bp[16], rr[16], gcs[16], spo2[16], temp[24];
            fmt_int(hr, sizeof hr, v.heart_rate, "");
            fmt_int(bp, sizeof bp, v.systolic_bp, "");
            fmt_int(rr, sizeof rr, v.resp_rate, "");
            fmt_int(gcs, sizeof gcs, v.gcs, "");
            fmt_int(spo2, sizeof spo2, v.spo2, "%");
            if (v.temp_c_x10 == VITAL_MISSING) snprintf(temp, sizeof temp, "--");
            else snprintf(temp, sizeof temp, "%d.%d", (int)(v.temp_c_x10 / 10), (int)(v.temp_c_x10 % 10));

            printf("%02d:%02d %3u  %4s %4s %4s %4s %5s %4s  ",
                   hh, mm, (unsigned)v.seq, hr, bp, rr, gcs, spo2, temp);

            /* (Re)connect to the gateway if needed, e.g. after it restarted. */
            if (conn == -1)
                conn = tp_client_open(GATEWAY_NAME);

            reply_msg_t reply;
            memset(&reply, 0, sizeof reply);
            double t0 = now_ms();
            int ok = (conn != -1) &&
                     tp_send(conn, &v, sizeof v, &reply, sizeof reply) == 0;
            double rtt = now_ms() - t0;

            if (!ok) {
                /* No answer from the safety service is itself an alarm:
                 * real monitors raise a "technical alarm" in this case. */
                printf("XX NO CONNECTION TO SAFETY SERVICE - check patient manually\n");
                if (conn != -1) {
                    tp_client_close(conn);
                    conn = -1;
                }
            } else {
                printf("%s %s  [%.2f ms]\n", marker(reply.level), reply.text, rtt);
                if (reply.advice[0])
                    printf("      Guidance for %s: %s\n", label, reply.advice);
            }
            fflush(stdout);
            sleep_ms(tick_ms);
        }
    } while (loop);

    if (conn != -1)
        tp_client_close(conn);
    return 0;
}
