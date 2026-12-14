/*
 * http.c - see http.h.
 *
 * Steps: connect -> write the request text -> read until the server
 * closes the connection ("Connection: close") -> split headers from body.
 */
#include "http.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static int write_all(int fd, const char *p, size_t len)
{
    while (len > 0) {
        ssize_t w = send(fd, p, len, 0);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        p += w;
        len -= (size_t)w;
    }
    return 0;
}

int http_post_json(const char *host, int port, const char *path,
                   const char *body, int timeout_ms,
                   char *buf, size_t buflen, http_response_t *resp,
                   char *err, size_t errlen)
{
    memset(resp, 0, sizeof *resp);
    if (buflen < 2) { snprintf(err, errlen, "buffer too small"); return -1; }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
        snprintf(err, errlen, "bad host address '%s' (use a numeric IP like 127.0.0.1)", host);
        return -1;
    }

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) { snprintf(err, errlen, "socket: %s", strerror(errno)); return -1; }

    /* Timeouts: a slow or stuck server must never freeze the gateway. */
    struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) == -1) {
        snprintf(err, errlen, "cannot connect to %s:%d (%s) - is CQL Services running?",
                 host, port, strerror(errno));
        close(fd);
        return -1;
    }

    /* The request is plain text: request line, headers, blank line, body. */
    size_t body_len = strlen(body);
    char head[512];
    int hn = snprintf(head, sizeof head,
                      "POST %s HTTP/1.1\r\n"
                      "Host: %s:%d\r\n"
                      "Content-Type: application/json\r\n"
                      "Accept: application/json\r\n"
                      "Content-Length: %zu\r\n"
                      "Connection: close\r\n"
                      "\r\n",
                      path, host, port, body_len);
    if (hn < 0 || (size_t)hn >= sizeof head) {
        snprintf(err, errlen, "request headers too long");
        close(fd);
        return -1;
    }
    if (write_all(fd, head, (size_t)hn) == -1 || write_all(fd, body, body_len) == -1) {
        snprintf(err, errlen, "sending failed: %s", strerror(errno));
        close(fd);
        return -1;
    }

    /* Read everything until the server closes the connection. */
    size_t used = 0;
    for (;;) {
        if (used >= buflen - 1) {
            snprintf(err, errlen, "answer bigger than %zu bytes", buflen - 1);
            close(fd);
            return -1;
        }
        ssize_t r = recv(fd, buf + used, buflen - 1 - used, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) {
            snprintf(err, errlen, (errno == EAGAIN || errno == EWOULDBLOCK)
                     ? "timed out waiting for CQL Services" : "receive failed");
            close(fd);
            return -1;
        }
        if (r == 0) break;           /* server closed: answer complete */
        used += (size_t)r;
    }
    close(fd);
    buf[used] = '\0';

    /* First line looks like: HTTP/1.1 200 OK */
    if (sscanf(buf, "HTTP/%*d.%*d %d", &resp->status) != 1) {
        snprintf(err, errlen, "not an HTTP answer");
        return -1;
    }

    /* Headers end at the first blank line. */
    char *sep = strstr(buf, "\r\n\r\n");
    if (!sep) {
        snprintf(err, errlen, "answer has no body");
        return -1;
    }
    resp->body = sep + 4;
    resp->body_len = used - (size_t)(resp->body - buf);

    /* CQL Services sends a Content-Length, never "chunked" pieces.
     * If that ever changes, refuse rather than misread the answer. */
    if (strstr(buf, "Transfer-Encoding: chunked") && strstr(buf, "Transfer-Encoding: chunked") < sep) {
        snprintf(err, errlen, "chunked answers are not supported");
        return -1;
    }
    return 0;
}
