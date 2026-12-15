/*
 * safety.c - NEWS2 scoring. See safety.h for the table and the source.
 */
#include "safety.h"

static int is_missing(int32_t value)
{
    return value == VITAL_MISSING;
}

/* Each function returns the NEWS2 points for one reading, or -1 if missing. */

static int rr_points(int32_t rr)
{
    if (is_missing(rr)) return -1;
    if (rr <= 8)  return 3;
    if (rr <= 11) return 1;
    if (rr <= 20) return 0;
    if (rr <= 24) return 2;
    return 3;
}

static int spo2_points(int32_t spo2)          /* SpO2 scale 1 */
{
    if (is_missing(spo2)) return -1;
    if (spo2 <= 91) return 3;
    if (spo2 <= 93) return 2;
    if (spo2 <= 95) return 1;
    return 0;
}

static int sbp_points(int32_t sbp)
{
    if (is_missing(sbp)) return -1;
    if (sbp <= 90)  return 3;
    if (sbp <= 100) return 2;
    if (sbp <= 110) return 1;
    if (sbp <= 219) return 0;
    return 3;
}

static int hr_points(int32_t hr)
{
    if (is_missing(hr)) return -1;
    if (hr <= 40)  return 3;
    if (hr <= 50)  return 1;
    if (hr <= 90)  return 0;
    if (hr <= 110) return 1;
    if (hr <= 130) return 2;
    return 3;
}

/* NEWS2 uses ACVPU. An acute fall in GCS counts as new confusion (3 points). */
static int consciousness_points(int32_t gcs)
{
    if (is_missing(gcs)) return -1;
    return gcs < 15 ? 3 : 0;
}

static int temp_points(int32_t t10)           /* tenths of a degree C */
{
    if (is_missing(t10)) return -1;
    if (t10 <= 350) return 3;
    if (t10 <= 360) return 1;
    if (t10 <= 380) return 0;
    if (t10 <= 390) return 1;
    return 2;
}

safety_result_t safety_check(const vitals_msg_t *v)
{
    safety_result_t r = {0};
    r.rr_pts   = rr_points(v->resp_rate);
    r.spo2_pts = spo2_points(v->spo2);
    r.sbp_pts  = sbp_points(v->systolic_bp);
    r.hr_pts   = hr_points(v->heart_rate);
    r.cons_pts = consciousness_points(v->gcs);
    r.temp_pts = temp_points(v->temp_c_x10);

    const int pts[6] = { r.rr_pts, r.spo2_pts, r.sbp_pts, r.hr_pts, r.cons_pts, r.temp_pts };
    for (int i = 0; i < 6; i++) {
        if (pts[i] < 0) { r.missing++; continue; }
        r.score += pts[i];
        if (pts[i] == 3) r.any_red = 1;
    }
    /* Oxygen: the monitor has no oxygen sensor, so the patient counts as on air (0). */

    /* Danger we can already prove comes first, so a missing sensor can never hide it. */
    if (r.score >= NEWS2_HIGH)
        r.level = LEVEL_HIGH;
    else if (r.score >= NEWS2_MEDIUM)
        r.level = LEVEL_MEDIUM;
    else if (r.missing > 0)
        r.level = LEVEL_INCOMPLETE;      /* the missing readings could add up to 3 points each */
    else if (r.any_red)
        r.level = LEVEL_LOW_MEDIUM;
    else if (r.score > 0)
        r.level = LEVEL_LOW;
    else
        r.level = LEVEL_OK;

    return r;
}

const char *safety_level_name(alert_level_t level)
{
    switch (level) {
    case LEVEL_OK:         return "OK";
    case LEVEL_LOW:        return "LOW";
    case LEVEL_LOW_MEDIUM: return "LOW-MEDIUM";
    case LEVEL_MEDIUM:     return "MEDIUM";
    case LEVEL_HIGH:       return "HIGH";
    case LEVEL_INCOMPLETE: return "INCOMPLETE DATA";
    }
    return "UNKNOWN";
}
