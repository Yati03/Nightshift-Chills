/*
 * safety.h - the safety layer: the small, critical check that raises the alarm.
 *
 * Rule used: qSOFA (quick Sepsis-related Organ Failure Assessment).
 * One point for each of:
 *   - breathing rate >= 22 per minute
 *   - systolic blood pressure <= 100 mmHg
 *   - altered mental state (here: Glasgow Coma Scale below 15)
 * 2 or more points = high risk of sepsis -> ALARM.
 *
 * Kept deliberately tiny, with no memory allocation and no outside
 * libraries, so that it could be fully tested (and one day certified).
 */
#ifndef SAFETY_H
#define SAFETY_H

#include "../common/vitals.h"

#define QSOFA_RESP_RATE_MIN   22   /* breaths/min, this or higher scores 1 */
#define QSOFA_SYSTOLIC_MAX   100   /* mmHg, this or lower scores 1 */
#define QSOFA_GCS_NORMAL      15   /* below this scores 1 */
#define QSOFA_ALARM_SCORE      2

typedef struct {
    alert_level_t level;
    int score;          /* points from readings we have (0-3) */
    int missing;        /* how many of the 3 qSOFA readings are missing */
    int rr_point;       /* 1 if breathing rate scored */
    int bp_point;       /* 1 if blood pressure scored */
    int gcs_point;      /* 1 if mental state scored */
} safety_result_t;

/* Evaluate one set of readings. Never fails: missing data gives
 * LEVEL_INCOMPLETE unless the readings we DO have already prove danger. */
safety_result_t safety_check(const vitals_msg_t *v);

/* Short label for a level, e.g. "ALARM". */
const char *safety_level_name(alert_level_t level);

#endif
