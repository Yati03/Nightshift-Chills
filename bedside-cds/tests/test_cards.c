/*
 * test_cards.c - checks the reader for CQL Services' answers.
 * Run with:  make test
 */
#include <stdio.h>
#include <string.h>
#include "../cds/cards.h"

static int failures = 0, total = 0;

static void check(const char *name, int cond)
{
    total++;
    if (!cond) failures++;
    printf("%s  %s\n", cond ? "PASS" : "FAIL", name);
}

int main(void)
{
    cards_result_t r;

    check("empty card list -> 0 cards",
          cards_parse("{\"cards\":[]}", &r) == 0 && r.count == 0);

    check("empty card list with spaces and newlines",
          cards_parse("{ \"cards\" : [ \n ] }", &r) == 0 && r.count == 0);

    check("one card: summary, indicator, detail copied",
          cards_parse("{\"cards\":[{\"uuid\":\"x\",\"summary\":\"Sepsis risk\","
                      "\"indicator\":\"warning\",\"detail\":\"Measure lactate\","
                      "\"source\":{\"label\":\"L\",\"url\":\"u\"}}]}", &r) == 0
          && r.count == 1 && !strcmp(r.summary, "Sepsis risk")
          && !strcmp(r.indicator, "warning") && !strcmp(r.detail, "Measure lactate"));

    check("two cards counted, first one's text kept",
          cards_parse("{\"cards\":[{\"summary\":\"A\"},{\"summary\":\"B\"}]}", &r) == 0
          && r.count == 2 && !strcmp(r.summary, "A"));

    check("escaped quotes and newline decoded",
          cards_parse("{\"cards\":[{\"detail\":\"say \\\"hi\\\"\\nnext\"}]}", &r) == 0
          && !strcmp(r.detail, "say \"hi\"\nnext"));

    check("\\u escape decoded (e with accent)",
          cards_parse("{\"cards\":[{\"detail\":\"caf\\u00e9\"}]}", &r) == 0
          && !strcmp(r.detail, "caf\xc3\xa9"));

    check("a 'summary' inside a nested object is not mistaken for the card's",
          cards_parse("{\"cards\":[{\"source\":{\"summary\":\"wrong\"},\"summary\":\"right\"}]}", &r) == 0
          && !strcmp(r.summary, "right"));

    check("brackets inside text don't confuse the counting",
          cards_parse("{\"cards\":[{\"detail\":\"a ] } [ { b\"}]}", &r) == 0
          && r.count == 1 && !strcmp(r.detail, "a ] } [ { b"));

    /* A detail of 3000 'x' characters: longer than the 1024-byte space. */
    static char big[4000];
    strcpy(big, "{\"cards\":[{\"detail\":\"");
    size_t n = strlen(big);
    memset(big + n, 'x', 3000);
    strcpy(big + n + 3000, "\"}]}");
    check("very long detail is cut safely, not overflowed",
          cards_parse(big, &r) == 0 && strlen(r.detail) == sizeof r.detail - 1);

    check("error answer (no cards key) is rejected",
          cards_parse("{\"error\":\"Insufficient data\"}", &r) == -1);

    check("broken JSON is rejected",
          cards_parse("{\"cards\":[{\"summary\":\"unterminated", &r) == -1);

    check("not JSON at all is rejected",
          cards_parse("Internal Server Error", &r) == -1);

    printf("\n%d of %d tests passed\n", total - failures, total);
    return failures ? 1 : 0;
}
