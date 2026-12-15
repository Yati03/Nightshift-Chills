/*
 * vitals.h - the shared "language" between the monitor and the gateway.
 *
 * Both programs include this file, so they always agree on what a
 * message looks like. If you change a struct here, rebuild BOTH programs.
 */
#ifndef VITALS_H
#define VITALS_H

#include <stdint.h>

/* Name the gateway registers, and the monitor looks up. */
#define GATEWAY_NAME "cds_gateway"

/*
 * Message type numbers.
 * On QNX, types 0x100-0x1FF are reserved by the OS for its own I/O
 * messages, so we pick numbers far away from that range.
 */
#define MSG_VITALS 0x2002   /* 0x2002: version with patient_id (0x2001 had none) */

/* A value we use when a sensor reading is missing. */
#define VITAL_MISSING (-1)

/* Longest patient name (the folder name in patients/), plus the final '\0'. */
#define PATIENT_ID_MAX 32

/* One set of readings, sent by the monitor to the gateway. */
typedef struct {
    uint16_t type;          /* always MSG_VITALS */
    uint16_t reserved;      /* padding, keep 0 */
    uint32_t seq;           /* reading number: 1, 2, 3, ... */
    char     patient_id[PATIENT_ID_MAX]; /* folder in patients/, or "" for the built-in patient */
    int32_t  heart_rate;    /* beats per minute */
    int32_t  systolic_bp;   /* mmHg (the top number) */
    int32_t  resp_rate;     /* breaths per minute */
    int32_t  gcs;           /* Glasgow Coma Scale, 3-15 (15 = fully alert) */
    int32_t  spo2;          /* oxygen saturation, % */
    int32_t  temp_c_x10;    /* temperature in tenths of a degree C (386 = 38.6 C) */
} vitals_msg_t;

/*
 * What the safety check decided, using the NEWS2 trigger levels
 * (Royal College of Physicians 2017).
 */
typedef enum {
    LEVEL_OK         = 0,   /* NEWS2 0 */
    LEVEL_LOW        = 1,   /* NEWS2 1-4: ward-based response (nurse assessment) */
    LEVEL_LOW_MEDIUM = 2,   /* a single parameter scores 3, total under 5: urgent ward-based response */
    LEVEL_MEDIUM     = 3,   /* NEWS2 5-6: urgent response, clinician review */
    LEVEL_HIGH       = 4,   /* NEWS2 7 or more: emergency response */
    LEVEL_INCOMPLETE = 5    /* readings missing and the ones present don't reach 5: can't rule out danger */
} alert_level_t;

/* The gateway's answer, sent back to the monitor. */
typedef struct {
    uint32_t seq;           /* which reading this answers */
    int32_t  level;         /* an alert_level_t */
    int32_t  score;         /* NEWS2 (a minimum if readings are missing) */
    int32_t  missing;       /* how many of the 6 readings are missing */
    char     text[240];     /* one line for the screen */
    char     advice[2048];  /* detailed guidance from CQL Services ("" if none this time) */
} reply_msg_t;

#endif
