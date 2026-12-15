/*
 * json.h - a tiny, careful JSON scanner (not a full parser).
 *
 * Enough to find a key in an object, step over any value, and copy a
 * string out with its escapes decoded. Used to read CQL Services' cards
 * and to edit a patient's records.json. Never allocates memory.
 */
#ifndef CDS_JSON_H
#define CDS_JSON_H

#include <stddef.h>

/* Skips spaces, tabs and newlines. */
const char *json_skip_ws(const char *p);

/* Steps over the JSON value starting at p ({...}, [...], "..." or a plain
 * word like 12 or true). Returns a pointer just past it, or NULL if broken. */
const char *json_skip_value(const char *p);

/* Looks for "key" at the top level of the object starting at obj (which must
 * point at '{'), not inside nested objects. Returns a pointer to its value, or NULL. */
const char *json_find_key(const char *obj, const char *key);

/* Copies the JSON string at p (on its opening quote) into out, decoding
 * \" \n é and so on. Too-long text is cut safely. Returns 0, or -1 if broken. */
int json_copy_string(const char *p, char *out, size_t outlen);

#endif
