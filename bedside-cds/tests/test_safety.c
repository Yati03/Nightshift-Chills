/*
 * test_safety.c - checks every rule in the safety layer.
 *
 * Run with:  make test
 * Each line prints PASS or FAIL. The program exits with an error if any fail,
 * so these results can be saved as test evidence for the write-up.
 */
#include <stdio.h>
#include "../safety/safety.h"

static int failures = 0;
static int total = 0;

static vitals_msg_t make(int rr, int sbp, int gcs)
{
    vitals_msg_t v = {0};
    v.type = MSG_VITALS;
    v.heart_rate = 80;
    v.spo2 = 98;
    v.temp_c_x10 = 370;
    v.resp_rate = rr;
    v.systolic_bp = sbp;
    v.gcs = gcs;
    return v;
}

static void expect(const char *name, int rr, int sbp, int gcs,
                   alert_level_t want_level, int want_score)
{
    vitals_msg_t v = make(rr, sbp, gcs);
    safety_result_t r = safety_check(&v);
    int ok = (r.level == want_level && r.score == want_score);
    total++;
    if (!ok) failures++;
    printf("%s  %-48s level=%-15s score=%d\n",
           ok ? "PASS" : "FAIL", name, safety_level_name(r.level), r.score);
}

int main(void)
{
    const int M = VITAL_MISSING;

    /* Normal and single signs */
    expect("healthy patient",                      14, 120, 15, LEVEL_OK,    0);
    expect("fast breathing only",                  24, 120, 15, LEVEL_WATCH, 1);
    expect("low blood pressure only",              14,  95, 15, LEVEL_WATCH, 1);
    expect("confusion only",                       14, 120, 14, LEVEL_WATCH, 1);

    /* Exact thresholds (the edges are where bugs hide) */
    expect("breathing 21 (just below limit)",      21, 120, 15, LEVEL_OK,    0);
    expect("breathing 22 (exactly at limit)",      22, 120, 15, LEVEL_WATCH, 1);
    expect("systolic 101 (just above limit)",      14, 101, 15, LEVEL_OK,    0);
    expect("systolic 100 (exactly at limit)",      14, 100, 15, LEVEL_WATCH, 1);

    /* Alarms */
    expect("breathing + low BP",                   24,  95, 15, LEVEL_ALARM, 2);
    expect("breathing + confusion",                24, 120, 13, LEVEL_ALARM, 2);
    expect("low BP + confusion",                   14,  90, 13, LEVEL_ALARM, 2);
    expect("all three signs",                      26,  85, 12, LEVEL_ALARM, 3);

    /* Missing data: must never hide danger */
    expect("GCS missing, others normal",           14, 120,  M, LEVEL_OK,         0);
    expect("GCS missing, one sign present",        24, 120,  M, LEVEL_INCOMPLETE, 1);
    expect("GCS missing, two signs present",       24,  95,  M, LEVEL_ALARM,      2);
    expect("two readings missing",                 14,   M,  M, LEVEL_INCOMPLETE, 0);
    expect("all readings missing",                  M,   M,  M, LEVEL_INCOMPLETE, 0);

    printf("\n%d of %d tests passed\n", total - failures, total);
    return failures ? 1 : 0;
}
