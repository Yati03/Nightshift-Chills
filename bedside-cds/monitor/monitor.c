/*
 * monitor.c - the fake bedside monitor.
 *
 * Plays a scripted patient story: stable at first, then slowly developing
 * sepsis. Every tick it sends one set of readings to the gateway, waits
 * for the answer, and prints one line for the screen.
 *
 * Each tick = 1 minute of "patient time". By default a tick happens every
 * 2 real seconds, so the whole 45-minute story takes 90 seconds.
 *
 * Usage:  ./monitor [--fast] [--missing-gcs] [--loop]
 *   --fast          0.2 s per tick instead of 2 s (quick testing)
 *   --missing-gcs   the alertness (GCS) reading drops out from minute 25 to 40
 *   --loop          start the story again when it ends
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../common/vitals.h"
#include "../common/transport.h"

/* ---- the patient story ---------------------------------------------- */

typedef struct {
    int minute;
    int hr, sbp, rr, gcs, spo2, temp_x10;
} keyframe_t;

/* Values at a few moments; minutes in between are blended smoothly. */
static const keyframe_t story[] = {
    /* min   HR  SBP  RR  GCS SpO2 Temp */
    {   0,   78, 124, 14,  15,  98, 369 },   /* stable */
    {  15,   82, 120, 15,  15,  97, 372 },   /* still fine */
    {  28,  102, 108, 21,  15,  95, 381 },   /* fever, faster heart and breathing */
    {  34,  110, 102, 23,  15,  94, 385 },   /* breathing reached 22 at ~09:30 -> WATCH */
    {  38,  116,  96, 24,  15,  93, 387 },   /* BP fell to 100 or below at ~09:36 -> ALARM */
    {  45,  124,  86, 27,  13,  91, 390 },   /* confusion: score 3 */
};
#define STORY_LEN  ((int)(sizeof story / sizeof story[0]))
#define STORY_END  45

static int blend(int a, int b, int minute, int m0, int m1)
{
    if (m1 == m0) return a;
    double t = (double)(minute - m0) / (double)(m1 - m0);
    double x = a + (b - a) * t;
    return (int)(x >= 0 ? x + 0.5 : x - 0.5);   /* round to nearest */
}

static vitals_msg_t vitals_at(int minute)
{
    int i = 0;
    while (i < STORY_LEN - 2 && minute > story[i + 1].minute)
        i++;
    const keyframe_t *a = &story[i], *b = &story[i + 1];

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
    case LEVEL_ALARM:      return "!!";
    case LEVEL_WATCH:      return " !";
    case LEVEL_INCOMPLETE: return " ?";
    default:               return "  ";
    }
}

/* ---- main ------------------------------------------------------------ */

int main(int argc, char **argv)
{
    long tick_ms = 2000;
    int missing_gcs = 0, loop = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--fast"))             tick_ms = 200;
        else if (!strcmp(argv[i], "--missing-gcs")) missing_gcs = 1;
        else if (!strcmp(argv[i], "--loop"))        loop = 1;
        else {
            fprintf(stderr, "usage: %s [--fast] [--missing-gcs] [--loop]\n", argv[0]);
            return 2;
        }
    }

    printf("Bedside monitor (SIMULATED PATIENT - prototype, not a medical device)\n");
    printf("time   #    HR  BP   RR  GCS SpO2 Temp   status\n");
    fflush(stdout);

    int conn = -1;
    uint32_t seq = 0;

    do {
        for (int minute = 0; minute <= STORY_END; minute++) {
            vitals_msg_t v = vitals_at(minute);
            v.seq = ++seq;
            if (missing_gcs && minute >= 25 && minute <= 40)
                v.gcs = VITAL_MISSING;

            /* Patient clock starts at 09:00. */
            int hh = 9 + minute / 60, mm = minute % 60;
            char gcs_txt[8];
            if (v.gcs == VITAL_MISSING) snprintf(gcs_txt, sizeof gcs_txt, " --");
            else                        snprintf(gcs_txt, sizeof gcs_txt, "%3d", (int)v.gcs);

            printf("%02d:%02d %3u  %3d %3d  %3d  %s  %3d%% %2d.%d  ",
                   hh, mm, (unsigned)v.seq, (int)v.heart_rate, (int)v.systolic_bp,
                   (int)v.resp_rate, gcs_txt, (int)v.spo2,
                   (int)(v.temp_c_x10 / 10), (int)(v.temp_c_x10 % 10));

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
                    printf("      Guidance: %s\n", reply.advice);
            }
            fflush(stdout);
            sleep_ms(tick_ms);
        }
    } while (loop);

    if (conn != -1)
        tp_client_close(conn);
    return 0;
}
