/* SPDX-License-Identifier: GPL-3.0-or-later
 * PS5 Control Hub — keyboard and mouse from a PC on the network (issue #8, v0.23).
 *
 * The PC opens http://PS5-IP:8099/play in a browser. That page locks the pointer and
 * the keyboard and sends what it sees over a WebSocket to port 8100:
 *   'K' + 8 bytes   boot keyboard report (modifiers, 0, six key usages)
 *   'M' + buttons + dx int16 LE + dy int16 LE + wheel int8   (7 bytes)
 *   'P'             keep-alive
 * Control Hub feeds them through the same path as a USB keyboard and mouse. One PC at
 * a time; only while the "Keyboard and mouse from a PC" setting is on (off by default:
 * anyone on the network could type into the PS5).
 *
 * The protocol parts are pure C and host-tested; the server uses BSD sockets (PS5 and
 * Linux host).
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define KBM_NETIN_PORT 8100

/* ---- pure helpers ---- */
void kbm_sha1(const uint8_t *data, size_t n, uint8_t out[20]);
/* Sec-WebSocket-Accept for a Sec-WebSocket-Key (RFC 6455). out: at least 29 bytes. */
void kbm_ws_accept(const char *key, char out[32]);
/* Finds the Sec-WebSocket-Key header in an HTTP request. 1 = found. */
int kbm_ws_find_key(const char *req, char *key, size_t n);

typedef struct {
    int opcode;            /* 1 text, 2 binary, 8 close, 9 ping, 10 pong */
    int fin;
    size_t header_len;     /* bytes before the payload */
    size_t payload_len;
} KbmWsFrame;
/* Parses one client frame at buf (len bytes available). Returns 1 when the whole
 * frame is there (payload unmasked in place), 0 = need more bytes, -1 = invalid
 * (unmasked client frame, or longer than max_payload). */
int kbm_ws_parse(uint8_t *buf, size_t len, size_t max_payload, KbmWsFrame *f);

#define KBM_NET_NONE  0
#define KBM_NET_KEYS  1    /* out: 8-byte boot keyboard report */
#define KBM_NET_MOUSE 2    /* out: 8 bytes [buttons, 0, 0, wheel, dx lo, dx hi, dy lo, dy hi] */
#define KBM_NET_PING  3
/* Decodes one message. Returns KBM_NET_*, or -1 for an unknown / short message. */
int kbm_net_decode(const uint8_t *p, size_t n, uint8_t out[8]);

/* ---- server ---- */
typedef struct {
    void *user;
    int  (*enabled)(void *user);                                   /* setting on? */
    void (*report)(void *user, int kind, const uint8_t *r, size_t n);  /* KBM_NET_KEYS / MOUSE */
    void (*connected)(void *user, int on, const char *peer);       /* a PC connected / left */
} KbmNetInCb;

int  kbm_netin_start(int port, const KbmNetInCb *cb);   /* 0 ok, -1 bind/listen failed */
void kbm_netin_stop(void);
