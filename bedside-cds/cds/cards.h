/*
 * cards.h - reads the JSON answer from CQL Services.
 *
 * A CDS Hooks answer looks like:
 *   { "cards": [ { "summary": "...", "indicator": "warning", "detail": "...", ... } ] }
 * An empty list ("cards": []) means "no recommendation for this patient".
 *
 * This is a small, careful reader for exactly that shape (not a general
 * JSON library): it counts the cards and copies the first card's text.
 */
#ifndef CDS_CARDS_H
#define CDS_CARDS_H

typedef struct {
    int  count;             /* number of cards (0 = no recommendation) */
    char summary[200];      /* first card's summary ("" if none) */
    char indicator[16];     /* first card's indicator: info / warning / critical */
    char detail[1024];      /* first card's detail ("" if none) */
} cards_result_t;

/* Returns 0 on success, -1 if `body` is not a CDS Hooks cards answer. */
int cards_parse(const char *body, cards_result_t *out);

#endif
