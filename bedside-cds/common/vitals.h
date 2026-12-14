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
#define MSG_VITALS 0x2001

/* A value we use when a sensor reading is missing. */
#define VITAL_MISSING (-1)

/* One set of readings, sent by the monitor to the gateway. */
typedef struct {
    uint16_t type;          /* always MSG_VITALS */
    uint16_t reserved;      /* padding, keep 0 */
    uint32_t seq;           /* reading number: 1, 2, 3, ... */
    int32_t  heart_rate;    /* beats per minute */
    int32_t  systolic_bp;   /* mmHg (the top number) */
    int32_t  resp_rate;     /* breaths per minute */
    int32_t  gcs;           /* Glasgow Coma Scale, 3-15 (15 = fully alert) */
    int32_t  spo2;          /* oxygen saturation, % */
    int32_t  temp_c_x10;    /* temperature in tenths of a degree C (386 = 38.6 C) */
} vitals_msg_t;

/* What the safety check decided. */
typedef enum {
    LEVEL_OK         = 0,   /* nothing worrying */
    LEVEL_WATCH      = 1,   /* one warning sign: keep an eye on it */
    LEVEL_ALARM      = 2,   /* two or more warning signs: possible sepsis */
    LEVEL_INCOMPLETE = 3    /* a reading is missing and we can't rule out danger */
} alert_level_t;

/* The gateway's answer, sent back to the monitor. */
typedef struct {
    uint32_t seq;           /* which reading this answers */
    int32_t  level;         /* an alert_level_t */
    int32_t  score;         /* qSOFA points found (0-3) */
    char     text[240];     /* one line for the screen */
    char     advice[1024];  /* detailed guidance from CQL Services */
} reply_msg_t;

#endif
