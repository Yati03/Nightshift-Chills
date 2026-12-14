/*
 * cards.c - see cards.h.
 */
#include "cards.h"

#include <string.h>
#include <ctype.h>

static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

/* Finds the end of the JSON value starting at p ({...}, [...], "..." or a
 * plain word). Returns a pointer just past it, or NULL if it is broken. */
static const char *skip_value(const char *p)
{
    p = skip_ws(p);
    if (*p == '"') {
        for (p++; *p; p++) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == '"') return p + 1;
        }
        return NULL;
    }
    if (*p == '{' || *p == '[') {
        int depth = 0, in_str = 0;
        for (; *p; p++) {
            if (in_str) {
                if (*p == '\\' && p[1]) { p++; continue; }
                if (*p == '"') in_str = 0;
                continue;
            }
            if (*p == '"') in_str = 1;
            else if (*p == '{' || *p == '[') depth++;
            else if (*p == '}' || *p == ']') {
                if (--depth == 0) return p + 1;
            }
        }
        return NULL;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

/* Copies the JSON string starting at p (on the opening quote) into out,
 * turning escapes like \" \n é back into real characters. */
static int copy_string(const char *p, char *out, size_t outlen)
{
    size_t n = 0;
    if (*p != '"' || outlen == 0) return -1;
    for (p++; *p && *p != '"'; p++) {
        char c = *p;
        if (c == '\\') {
            p++;
            switch (*p) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'u': {
                unsigned cp = 0;
                for (int i = 1; i <= 4; i++) {
                    char h = p[i];
                    if (!isxdigit((unsigned char)h)) return -1;
                    cp = cp * 16 + (unsigned)(isdigit((unsigned char)h) ? h - '0'
                                              : (tolower((unsigned char)h) - 'a' + 10));
                }
                p += 4;
                /* Encode as UTF-8 (characters outside the basic range become '?'). */
                char tmp[3];
                size_t k = 0;
                if (cp < 0x80)        { tmp[k++] = (char)cp; }
                else if (cp < 0x800)  { tmp[k++] = (char)(0xC0 | (cp >> 6));
                                        tmp[k++] = (char)(0x80 | (cp & 0x3F)); }
                else if (cp < 0xD800 || cp > 0xDFFF) {
                                        tmp[k++] = (char)(0xE0 | (cp >> 12));
                                        tmp[k++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                                        tmp[k++] = (char)(0x80 | (cp & 0x3F)); }
                else                  { tmp[k++] = '?'; }
                for (size_t i = 0; i < k && n + 1 < outlen; i++) out[n++] = tmp[i];
                continue;
            }
            case '\0': return -1;
            default: c = *p; break;          /* \" \\ \/ */
            }
        }
        if (n + 1 < outlen) out[n++] = c;    /* too long: cut, but stay safe */
    }
    out[n] = '\0';
    return *p == '"' ? 0 : -1;
}

/* Looks for "key": inside the object [obj, end) at its top level only,
 * and returns a pointer to the value, or NULL. */
static const char *find_key(const char *obj, const char *end, const char *key)
{
    const char *p = skip_ws(obj);
    if (*p != '{') return NULL;
    p++;
    size_t klen = strlen(key);
    while (p < end) {
        p = skip_ws(p);
        if (*p == '}') return NULL;
        if (*p != '"') return NULL;
        const char *k = p + 1;
        const char *kend = skip_value(p);
        if (!kend) return NULL;
        p = skip_ws(kend);
        if (*p != ':') return NULL;
        const char *val = skip_ws(p + 1);
        if ((size_t)(kend - 1 - k) == klen && strncmp(k, key, klen) == 0)
            return val;
        p = skip_value(val);
        if (!p) return NULL;
        p = skip_ws(p);
        if (*p == ',') p++;
    }
    return NULL;
}

int cards_parse(const char *body, cards_result_t *out)
{
    memset(out, 0, sizeof *out);
    const char *end = body + strlen(body);

    const char *cards = find_key(body, end, "cards");
    if (!cards || *cards != '[') return -1;

    /* Walk the list: count the cards, remember where the first one is. */
    const char *p = skip_ws(cards + 1);
    const char *first = NULL, *first_end = NULL;
    while (*p && *p != ']') {
        const char *e = skip_value(p);
        if (!e) return -1;
        if (*p == '{') {
            if (!first) { first = p; first_end = e; }
            out->count++;
        }
        p = skip_ws(e);
        if (*p == ',') p = skip_ws(p + 1);
    }
    if (*p != ']') return -1;

    if (first) {
        const char *v;
        if ((v = find_key(first, first_end, "summary"))   && *v == '"')
            copy_string(v, out->summary, sizeof out->summary);
        if ((v = find_key(first, first_end, "indicator")) && *v == '"')
            copy_string(v, out->indicator, sizeof out->indicator);
        if ((v = find_key(first, first_end, "detail"))    && *v == '"')
            copy_string(v, out->detail, sizeof out->detail);
    }
    return 0;
}
