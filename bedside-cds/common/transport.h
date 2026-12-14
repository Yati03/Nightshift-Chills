/*
 * transport.h - how two programs send each other messages.
 *
 * The pattern is the QNX one: the client SENDS a message and waits,
 * the server RECEIVES it, does its work, and REPLIES. The client wakes
 * up with the reply. (Send / Receive / Reply.)
 *
 * transport.c has two versions of these functions:
 *   - on QNX:  real QNX message passing (name_attach, MsgSend, MsgReceive, MsgReply)
 *   - elsewhere (your Mac): a stand-in using a local Unix socket in /tmp
 * The compiler picks the right one automatically. Everything else in the
 * project only calls the functions below, so it never needs to know which.
 */
#ifndef TRANSPORT_H
#define TRANSPORT_H

#include <stddef.h>

/* Biggest message either side may send, in bytes. */
#define TP_MAX_MSG 4096

/* Identifies "who sent this", so the server can reply to the right client. */
typedef int tp_client_t;

/* ---- server side (the gateway) ---- */

/* Register under a name so clients can find us. Returns 0 on success, -1 on error. */
int  tp_server_open(const char *name);

/* Wait for the next message. Copies up to `len` bytes into `buf`.
 * Returns the number of bytes received, or -1 on error. */
int  tp_receive(void *buf, size_t len, tp_client_t *who);

/* Answer the client that sent the message. Returns 0 on success, -1 on error. */
int  tp_reply(tp_client_t who, const void *buf, size_t len);

void tp_server_close(const char *name);

/* ---- client side (the monitor) ---- */

/* Find the server by name. Returns a connection handle >= 0, or -1 if not found. */
int  tp_client_open(const char *name);

/* Send a message and wait for the reply (copied into `reply`, up to `rlen` bytes).
 * Returns 0 on success, -1 on error (for example, the server died). */
int  tp_send(int conn, const void *msg, size_t mlen, void *reply, size_t rlen);

void tp_client_close(int conn);

#endif
