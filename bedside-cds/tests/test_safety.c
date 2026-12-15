/*
 * test_safety.c - checks every NEWS2 band and level in the safety layer.
 *
 * Run with:  make test
 * Each line prints PASS or FAIL. The program exits with an error if any fail,
 * so the output can be saved as test evidence for the write-up.
 * Expected scores are worked out by hand from the RCP NEWS2 chart.
 */
#include <stdio.h>
#include "../safety/safety.h"

static int failures = 0;
static int total = 0;

/* All-normal baseline: NEWS2 0. Each test changes what it needs. */
static vitals_msg_t base(void)
{
    vitals_msg_t v = {0};
    v.type = MSG_VITALS;
    v.resp_rate = 16; v.spo2 = 97; v.systolic_bp = 120;
    v.heart_rate = 75; v.gcs = 15; v.temp_c_x10 = 370;
    return v;
}

static void expect(const char *name, vitals_msg_t v, alert_level_t want_level, int want_score)
{
    safety_result_t r = safety_check(&v);
    int ok = (r.level == want_level && r.score == want_score);
    total++;
    if (!ok) failures++;
    printf("%s  %-46s level=%-15s NEWS2=%d (expected %s, %d)\n", ok ? "PASS" : "FAIL", name,
           safety_level_name(r.level), r.score, safety_level_name(want_level), want_score);
}

#define CASE(name, field, value, level, score) \
    do { vitals_msg_t v = base(); v.field = (value); expect(name, v, level, score); } while (0)

int main(void)
{
    const int M = VITAL_MISSING;

    expect("all normal", base(), LEVEL_OK, 0);

    /* Breathing bands: <=8:3, 9-11:1, 12-20:0, 21-24:2, >=25:3 */
    CASE("breathing 8 (3 points, red)",  resp_rate, 8,  LEVEL_LOW_MEDIUM, 3);
    CASE("breathing 9 (1 point)",        resp_rate, 9,  LEVEL_LOW, 1);
    CASE("breathing 11 (1 point)",       resp_rate, 11, LEVEL_LOW, 1);
    CASE("breathing 12 (0)",             resp_rate, 12, LEVEL_OK, 0);
    CASE("breathing 20 (0)",             resp_rate, 20, LEVEL_OK, 0);
    CASE("breathing 21 (2 points)",      resp_rate, 21, LEVEL_LOW, 2);
    CASE("breathing 24 (2 points)",      resp_rate, 24, LEVEL_LOW, 2);
    CASE("breathing 25 (3 points, red)", resp_rate, 25, LEVEL_LOW_MEDIUM, 3);

    /* SpO2 scale 1: <=91:3, 92-93:2, 94-95:1, >=96:0 */
    CASE("SpO2 96 (0)",                  spo2, 96, LEVEL_OK, 0);
    CASE("SpO2 95 (1 point)",            spo2, 95, LEVEL_LOW, 1);
    CASE("SpO2 94 (1 point)",            spo2, 94, LEVEL_LOW, 1);
    CASE("SpO2 93 (2 points)",           spo2, 93, LEVEL_LOW, 2);
    CASE("SpO2 92 (2 points)",           spo2, 92, LEVEL_LOW, 2);
    CASE("SpO2 91 (3 points, red)",      spo2, 91, LEVEL_LOW_MEDIUM, 3);

    /* Systolic: <=90:3, 91-100:2, 101-110:1, 111-219:0, >=220:3 */
    CASE("systolic 111 (0)",             systolic_bp, 111, LEVEL_OK, 0);
    CASE("systolic 110 (1 point)",       systolic_bp, 110, LEVEL_LOW, 1);
    CASE("systolic 101 (1 point)",       systolic_bp, 101, LEVEL_LOW, 1);
    CASE("systolic 100 (2 points)",      systolic_bp, 100, LEVEL_LOW, 2);
    CASE("systolic 91 (2 points)",       systolic_bp, 91,  LEVEL_LOW, 2);
    CASE("systolic 90 (3 points, red)",  systolic_bp, 90,  LEVEL_LOW_MEDIUM, 3);
    CASE("systolic 219 (0)",             systolic_bp, 219, LEVEL_OK, 0);
    CASE("systolic 220 (3 points, red)", systolic_bp, 220, LEVEL_LOW_MEDIUM, 3);

    /* Pulse: <=40:3, 41-50:1, 51-90:0, 91-110:1, 111-130:2, >=131:3 */
    CASE("pulse 40 (3 points, red)",     heart_rate, 40,  LEVEL_LOW_MEDIUM, 3);
    CASE("pulse 41 (1 point)",           heart_rate, 41,  LEVEL_LOW, 1);
    CASE("pulse 50 (1 point)",           heart_rate, 50,  LEVEL_LOW, 1);
    CASE("pulse 51 (0)",                 heart_rate, 51,  LEVEL_OK, 0);
    CASE("pulse 90 (0)",                 heart_rate, 90,  LEVEL_OK, 0);
    CASE("pulse 91 (1 point)",           heart_rate, 91,  LEVEL_LOW, 1);
    CASE("pulse 110 (1 point)",          heart_rate, 110, LEVEL_LOW, 1);
    CASE("pulse 111 (2 points)",         heart_rate, 111, LEVEL_LOW, 2);
    CASE("pulse 130 (2 points)",         heart_rate, 130, LEVEL_LOW, 2);
    CASE("pulse 131 (3 points, red)",    heart_rate, 131, LEVEL_LOW_MEDIUM, 3);

    /* Consciousness: GCS < 15 = new confusion = 3 */
    CASE("GCS 15 (alert, 0)",            gcs, 15, LEVEL_OK, 0);
    CASE("GCS 14 (new confusion, 3)",    gcs, 14, LEVEL_LOW_MEDIUM, 3);

    /* Temperature (tenths): <=35.0:3, 35.1-36.0:1, 36.1-38.0:0, 38.1-39.0:1, >=39.1:2 */
    CASE("temp 35.0 (3 points, red)",    temp_c_x10, 350, LEVEL_LOW_MEDIUM, 3);
    CASE("temp 35.1 (1 point)",          temp_c_x10, 351, LEVEL_LOW, 1);
    CASE("temp 36.0 (1 point)",          temp_c_x10, 360, LEVEL_LOW, 1);
    CASE("temp 36.1 (0)",                temp_c_x10, 361, LEVEL_OK, 0);
    CASE("temp 38.0 (0)",                temp_c_x10, 380, LEVEL_OK, 0);
    CASE("temp 38.1 (1 point)",          temp_c_x10, 381, LEVEL_LOW, 1);
    CASE("temp 39.0 (1 point)",          temp_c_x10, 390, LEVEL_LOW, 1);
    CASE("temp 39.1 (2 points)",         temp_c_x10, 391, LEVEL_LOW, 2);

    /* Whole patients (same numbers as the sepsis test patients) */
    { vitals_msg_t v = base(); v.resp_rate = 24; v.spo2 = 93; v.systolic_bp = 98; v.heart_rate = 96; v.temp_c_x10 = 387;
      expect("john: 2+2+2+1+1 = 8 -> HIGH", v, LEVEL_HIGH, 8); }
    { vitals_msg_t v = base(); v.resp_rate = 21; v.spo2 = 96; v.systolic_bp = 104; v.heart_rate = 100; v.temp_c_x10 = 386;
      expect("rosa: 2+1+1+1 = 5 -> MEDIUM", v, LEVEL_MEDIUM, 5); }
    { vitals_msg_t v = base(); v.resp_rate = 26; v.spo2 = 96; v.systolic_bp = 115; v.heart_rate = 95; v.temp_c_x10 = 384;
      expect("elena: 3+1+1 = 5 -> MEDIUM", v, LEVEL_MEDIUM, 5); }
    { vitals_msg_t v = base(); v.resp_rate = 26; v.spo2 = 95; v.systolic_bp = 85; v.heart_rate = 118; v.gcs = 13; v.temp_c_x10 = 358;
      expect("grace: 3+1+3+2+3+1 = 13 -> HIGH", v, LEVEL_HIGH, 13); }
    { vitals_msg_t v = base(); v.resp_rate = 18; v.spo2 = 97; v.systolic_bp = 126; v.heart_rate = 98; v.temp_c_x10 = 385;
      expect("sam: 1+1 = 2 -> LOW", v, LEVEL_LOW, 2); }

    /* Missing readings: never hide danger, never look normal */
    { vitals_msg_t v = base(); v.gcs = M;
      expect("GCS missing, others normal -> INCOMPLETE", v, LEVEL_INCOMPLETE, 0); }
    { vitals_msg_t v = base(); v.resp_rate = 22; v.spo2 = 95; v.systolic_bp = 105; v.heart_rate = 105; v.gcs = M; v.temp_c_x10 = 384;
      expect("ahmed: GCS missing, 2+1+1+1+1 = 6 -> MEDIUM", v, LEVEL_MEDIUM, 6); }
    { vitals_msg_t v = base(); v.resp_rate = 20; v.spo2 = M; v.systolic_bp = 112; v.heart_rate = 92; v.temp_c_x10 = 383;
      expect("nadia: SpO2 missing, 2 -> INCOMPLETE", v, LEVEL_INCOMPLETE, 2); }
    { vitals_msg_t v = base(); v.resp_rate = 26; v.temp_c_x10 = M;
      expect("red score + temp missing -> INCOMPLETE (not LOW-MEDIUM)", v, LEVEL_INCOMPLETE, 3); }
    { vitals_msg_t v = base(); v.resp_rate = 26; v.systolic_bp = 85; v.heart_rate = 118; v.temp_c_x10 = M;
      expect("8 with temp missing -> HIGH (proven danger first)", v, LEVEL_HIGH, 8); }
    { vitals_msg_t v = base(); v.resp_rate = M; v.spo2 = M; v.systolic_bp = M; v.heart_rate = M; v.gcs = M; v.temp_c_x10 = M;
      expect("everything missing -> INCOMPLETE", v, LEVEL_INCOMPLETE, 0); }

    printf("\n%d of %d tests passed\n", total - failures, total);
    return failures ? 1 : 0;
}
