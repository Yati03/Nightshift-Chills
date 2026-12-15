/*
 * cards.c - see cards.h. Uses the small JSON scanner in json.c.
 */
#include "cards.h"
#include "json.h"

#include <string.h>

int cards_parse(const char *body, cards_result_t *out)
{
    memset(out, 0, sizeof *out);

    const char *cards = json_find_key(body, "cards");
    if (!cards || *cards != '[') return -1;

    /* Walk the list: count the cards, remember where the first one is. */
    const char *p = json_skip_ws(cards + 1);
    const char *first = NULL;
    while (*p && *p != ']') {
        const char *e = json_skip_value(p);
        if (!e) return -1;
        if (*p == '{') {
            if (!first) first = p;
            out->count++;
        }
        p = json_skip_ws(e);
        if (*p == ',') p = json_skip_ws(p + 1);
    }
    if (*p != ']') return -1;

    if (first) {
        const char *v;
        if ((v = json_find_key(first, "summary"))   && *v == '"')
            json_copy_string(v, out->summary, sizeof out->summary);
        if ((v = json_find_key(first, "indicator")) && *v == '"')
            json_copy_string(v, out->indicator, sizeof out->indicator);
        if ((v = json_find_key(first, "detail"))    && *v == '"')
            json_copy_string(v, out->detail, sizeof out->detail);
    }
    return 0;
}
