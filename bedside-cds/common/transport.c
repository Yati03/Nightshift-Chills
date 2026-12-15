/*
 * transport.c - two implementations of transport.h.
 *
 * QNX's compiler (qcc) defines __QNX__, so on QNX the first half is used.
 * On your Mac (or Linux), the second half is used instead.
 */
#include "transport.h"

#include <stdint.h>
#include <string.h>
#include <errno.h>

#ifdef __QNX__
/* =====================================================================
 * QNX version: native message passing
 * ===================================================================== */
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>

static name_attach_t *g_att = NULL;

int tp_server_open(const char *name)
{
    /* Registers `name` so clients can find us with name_open().
     * It also creates the "channel" messages arrive on (g_att->chid). */
    g_att = name_attach(NULL, name, 0);
    return g_att ? 0 : -1;
}

int tp_receive(void *buf, size_t len, tp_client_t *who)
{
    /* Messages land here first, so we can filter out system messages. */
    union {
        struct _pulse pulse;
        uint16_t      type;
        char          data[TP_MAX_MSG];
    } u;
    struct _msg_info info;

    for (;;) {
        int rcvid = MsgReceive(g_att->chid, &u, sizeof u, &info);
        if (rcvid == -1)
            return -1;

        if (rcvid == 0) {
            /* A pulse: a tiny notification, not a real message.
             * When a client disconnects, QNX sends this one; we clean up. */
            if (u.pulse.code == _PULSE_CODE_DISCONNECT)
                ConnectDetach(u.pulse.scoid);
            continue;
        }

        if (u.type == _IO_CONNECT) {
            /* Sent by QNX when a client calls name_open(): just say "OK". */
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }

        if (u.type > _IO_BASE && u.type <= _IO_MAX) {
            /* Some other system I/O message we don't handle. */
            MsgError(rcvid, ENOSYS);
            continue;
        }

        size_t n = info.msglen < sizeof u ? info.msglen : sizeof u;
        if (n > len)
            n = len;
        memcpy(buf, &u, n);
        *who = rcvid;
        return (int)n;
    }
}

int tp_reply(tp_client_t who, const void *buf, size_t len)
{
    return MsgReply(who, EOK, buf, len) == -1 ? -1 : 0;
}

void tp_server_close(const char *name)
{
    (void)name;
    if (g_att) {
        name_detach(g_att, 0);
        g_att = NULL;
    }
}

int tp_client_open(const char *name)
{
    return name_open(name, 0);   /* -1 if nobody registered that name */
}

int tp_send(int conn, const void *msg, size_t mlen, void *reply, size_t rlen)
{
    /* Blocks until the server calls MsgReply (or dies). */
    return MsgSend(conn, msg, mlen, reply, rlen) == -1 ? -1 : 0;
}

void tp_client_close(int conn)
{
    name_close(conn);
}

#else
/* =====================================================================
 * Mac / Linux stand-in: a local Unix socket at /tmp/<name>.sock
 *
 * Each message is sent as a 4-byte length followed by the bytes,
 * so the other side knows where one message ends.
 *
 * Several monitors can be connected at once: the server watches all of
 * them with poll() and answers whichever sent a message, like QNX's
 * MsgReceive does natively.
 * ===================================================================== */
#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

#define TP_MAX_CLIENTS 32

static int g_listen = -1;                 /* socket the server waits on */
static int g_clients[TP_MAX_CLIENTS];     /* connected clients, -1 = free slot */
static int g_clients_ready = 0;           /* g_clients initialised? */
static int g_next = 0;                    /* where to start looking, for fairness */

static void sock_path(const char *name, struct sockaddr_un *addr)
{
    memset(addr, 0, sizeof *addr);
    addr->sun_family = AF_UNIX;
    snprintf(addr->sun_path, sizeof addr->sun_path, "/tmp/%s.sock", name);
}

/* read()/write() may move fewer bytes than asked; loop until all are done. */
static int read_full(int fd, void *buf, size_t len)
{
    char *p = buf;
    while (len > 0) {
        ssize_t r = read(fd, p, len);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return -1;          /* error, or the other side closed */
        p += r;
        len -= (size_t)r;
    }
    return 0;
}

static int write_full(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t w = write(fd, p, len);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        p += w;
        len -= (size_t)w;
    }
    return 0;
}

static int send_frame(int fd, const void *buf, size_t len)
{
    uint32_t n = (uint32_t)len;
    if (write_full(fd, &n, sizeof n) == -1) return -1;
    return write_full(fd, buf, len);
}

/* Reads one framed message. Returns its length, or -1. */
static int recv_frame(int fd, void *buf, size_t len)
{
    uint32_t n;
    char tmp[TP_MAX_MSG];
    if (read_full(fd, &n, sizeof n) == -1) return -1;
    if (n > sizeof tmp) return -1;      /* too big: treat as broken */
    if (read_full(fd, tmp, n) == -1) return -1;
    size_t c = n < len ? n : len;
    memcpy(buf, tmp, c);
    return (int)c;
}

int tp_server_open(const char *name)
{
    struct sockaddr_un addr;
    sock_path(name, &addr);
    signal(SIGPIPE, SIG_IGN);           /* don't die if a client vanishes */

    for (int i = 0; i < TP_MAX_CLIENTS; i++) g_clients[i] = -1;
    g_clients_ready = 1;

    g_listen = socket(AF_UNIX, SOCK_STREAM, 0);
    if (g_listen == -1) return -1;
    unlink(addr.sun_path);              /* remove a leftover from a crash */
    if (bind(g_listen, (struct sockaddr *)&addr, sizeof addr) == -1) return -1;
    if (listen(g_listen, 8) == -1) return -1;
    return 0;
}

int tp_receive(void *buf, size_t len, tp_client_t *who)
{
    struct pollfd fds[1 + TP_MAX_CLIENTS];
    int slot_of[1 + TP_MAX_CLIENTS];

    for (;;) {
        /* Watch the listening socket (new monitors) and every connected monitor. */
        int n = 0;
        fds[n].fd = g_listen; fds[n].events = POLLIN; slot_of[n] = -1; n++;
        for (int k = 0; k < TP_MAX_CLIENTS; k++) {
            int i = (g_next + k) % TP_MAX_CLIENTS;   /* rotate, so no monitor starves */
            if (g_clients[i] == -1) continue;
            fds[n].fd = g_clients[i]; fds[n].events = POLLIN; slot_of[n] = i; n++;
        }

        if (poll(fds, (nfds_t)n, -1) == -1) {
            if (errno == EINTR) continue;
            return -1;
        }

        /* A new monitor is connecting. */
        if (fds[0].revents & POLLIN) {
            int c = accept(g_listen, NULL, NULL);
            if (c != -1) {
                int placed = 0;
                for (int i = 0; i < TP_MAX_CLIENTS && !placed; i++)
                    if (g_clients[i] == -1) { g_clients[i] = c; placed = 1; }
                if (!placed) close(c);              /* too many monitors */
            }
        }

        /* A connected monitor sent something (or went away). */
        for (int j = 1; j < n; j++) {
            if (!(fds[j].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            int i = slot_of[j];
            int got = recv_frame(g_clients[i], buf, len);
            if (got >= 0) {
                *who = g_clients[i];
                g_next = (i + 1) % TP_MAX_CLIENTS;
                return got;
            }
            close(g_clients[i]);                    /* monitor closed or broke */
            g_clients[i] = -1;
        }
    }
}

int tp_reply(tp_client_t who, const void *buf, size_t len)
{
    return send_frame(who, buf, len);
}

void tp_server_close(const char *name)
{
    struct sockaddr_un addr;
    sock_path(name, &addr);
    if (g_clients_ready)
        for (int i = 0; i < TP_MAX_CLIENTS; i++)
            if (g_clients[i] != -1) { close(g_clients[i]); g_clients[i] = -1; }
    if (g_listen != -1) close(g_listen);
    g_listen = -1;
    unlink(addr.sun_path);
}

int tp_client_open(const char *name)
{
    struct sockaddr_un addr;
    sock_path(name, &addr);
    signal(SIGPIPE, SIG_IGN);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) return -1;
    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) == -1) {
        close(fd);
        return -1;
    }
    return fd;
}

int tp_send(int conn, const void *msg, size_t mlen, void *reply, size_t rlen)
{
    if (send_frame(conn, msg, mlen) == -1) return -1;
    return recv_frame(conn, reply, rlen) == -1 ? -1 : 0;
}

void tp_client_close(int conn)
{
    close(conn);
}

#endif
