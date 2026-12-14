/*
 * http.h - a very small HTTP client: just enough to POST JSON to
 * CQL Services running on the same machine and read the answer.
 *
 * Uses plain sockets only, so it builds on Mac and QNX with no extra
 * libraries (on QNX, link with -lsocket).
 */
#ifndef CDS_HTTP_H
#define CDS_HTTP_H

#include <stddef.h>

typedef struct {
    int    status;        /* HTTP status code, e.g. 200; 0 if no valid answer */
    char  *body;          /* points inside the caller's buffer, NUL-terminated */
    size_t body_len;
} http_response_t;

/*
 * POST `body` (JSON) to http://host:port/path.
 * `buf` / `buflen` is caller-owned space for the whole raw answer.
 * Gives up after `timeout_ms` if the server is slow.
 * Returns 0 if an answer arrived (check resp->status), -1 on failure
 * (server not running, timeout, answer too big...). `err` gets a reason.
 */
int http_post_json(const char *host, int port, const char *path,
                   const char *body, int timeout_ms,
                   char *buf, size_t buflen, http_response_t *resp,
                   char *err, size_t errlen);

#endif
