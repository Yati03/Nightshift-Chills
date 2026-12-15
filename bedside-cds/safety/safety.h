/*
 * safety.h - the safety layer: the small, critical check that raises the alarm.
 *
 * Rule used: NEWS2, the National Early Warning Score 2
 * (Royal College of Physicians, 2017). Each vital sign gets 0-3 points:
 *
 *   points        3        2        1        0          1         2         3
 *   breathing     <=8               9-11     12-20                21-24     >=25
 *   SpO2 (sc. 1)  <=91     92-93    94-95    >=96
 *   oxygen                 on O2             air
 *   systolic BP   <=90     91-100   101-110  111-219                        >=220
 *   pulse         <=40              41-50    51-90      91-110    111-130   >=131
 *   consciousness new confusion (here: GCS < 15) = 3, alert = 0
 *   temperature   <=35.0            35.1-36  36.1-38.0  38.1-39.0 >=39.1
 *
 * Levels: 0 = OK, 1-4 = LOW, a single 3 = LOW-MEDIUM, 5-6 = MEDIUM, 7+ = HIGH.
 *
 * Kept deliberately small: no memory allocation, no network, no outside
 * libraries, so it can be fully tested (and one day certified).
 * The monitor reports no oxygen data, so the patient is assumed to be on air.
 */
#ifndef SAFETY_H
#define SAFETY_H

#include "../common/vitals.h"

#define NEWS2_MEDIUM 5     /* 5-6: urgent response */
#define NEWS2_HIGH   7     /* 7+: emergency response */

typedef struct {
    alert_level_t level;
    int score;          /* NEWS2 from the readings present (a minimum if any are missing) */
    int missing;        /* how many of the 6 readings are missing */
    int any_red;        /* 1 if a single parameter scored 3 */
    /* points per parameter, -1 = reading missing */
    int rr_pts, spo2_pts, sbp_pts, hr_pts, cons_pts, temp_pts;
} safety_result_t;

/* Evaluate one set of readings. Never fails. Missing readings never make the
 * result look better: if the readings present don't already reach MEDIUM,
 * any missing reading gives LEVEL_INCOMPLETE. */
safety_result_t safety_check(const vitals_msg_t *v);

/* Short label for a level, e.g. "HIGH". */
const char *safety_level_name(alert_level_t level);

#endif
