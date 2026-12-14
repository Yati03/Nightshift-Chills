/*
 * safety.c - see safety.h for the rule.
 */
#include "safety.h"

static int is_missing(int32_t value)
{
    return value == VITAL_MISSING;
}

safety_result_t safety_check(const vitals_msg_t *v)
{
    safety_result_t r = {0};

    if (is_missing(v->resp_rate))
        r.missing++;
    else if (v->resp_rate >= QSOFA_RESP_RATE_MIN)
        r.rr_point = 1;

    if (is_missing(v->systolic_bp))
        r.missing++;
    else if (v->systolic_bp <= QSOFA_SYSTOLIC_MAX)
        r.bp_point = 1;

    if (is_missing(v->gcs))
        r.missing++;
    else if (v->gcs < QSOFA_GCS_NORMAL)
        r.gcs_point = 1;

    r.score = r.rr_point + r.bp_point + r.gcs_point;

    /* Decide the level. Order matters: danger we can prove comes first,
     * so a missing sensor can never hide an alarm. */
    if (r.score >= QSOFA_ALARM_SCORE)
        r.level = LEVEL_ALARM;
    else if (r.missing > 0 && r.score + r.missing >= QSOFA_ALARM_SCORE)
        r.level = LEVEL_INCOMPLETE;   /* the missing values COULD make it an alarm */
    else if (r.score == 1)
        r.level = LEVEL_WATCH;
    else
        r.level = LEVEL_OK;

    return r;
}

const char *safety_level_name(alert_level_t level)
{
    switch (level) {
    case LEVEL_OK:         return "OK";
    case LEVEL_WATCH:      return "WATCH";
    case LEVEL_ALARM:      return "ALARM";
    case LEVEL_INCOMPLETE: return "INCOMPLETE DATA";
    }
    return "UNKNOWN";
}
