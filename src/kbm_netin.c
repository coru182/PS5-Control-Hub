/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "kbm_netin.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>

/* ---------------------------------------------------------------- SHA-1 (FIPS 180-1) */
static uint32_t rol(uint32_t v, int s) { return (v << s) | (v >> (32 - s)); }

static void sha1_block(uint32_t h[5], const uint8_t *b) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = (uint32_t)b[4 * i] << 24 | (uint32_t)b[4 * i + 1] << 16 | (uint32_t)b[4 * i + 2] << 8 | b[4 * i + 3];
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20)      { f = (bb & c) | (~bb & d);           k = 0x5A827999; }
        else if (i < 40) { f = bb ^ c ^ d;                     k = 0x6ED9EBA1; }
        else if (i < 60) { f = (bb & c) | (bb & d) | (c & d);  k = 0x8F1BBCDC; }
        else             { f = bb ^ c ^ d;                     k = 0xCA62C1D6; }
        uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(bb, 30); bb = a; a = t;
    }
    h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e;
}

void kbm_sha1(const uint8_t *data, size_t n, uint8_t out[20]) {
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    size_t i = 0;
    for (; i + 64 <= n; i += 64) sha1_block(h, data + i);
    uint8_t last[128];
    size_t rest = n - i;
    memset(last, 0, sizeof(last));
    memcpy(last, data + i, rest);
    last[rest] = 0x80;
    size_t tot = rest + 9 <= 64 ? 64 : 128;
    uint64_t bits = (uint64_t)n * 8;
    for (int k = 0; k < 8; ++k) last[tot - 1 - k] = (uint8_t)(bits >> (8 * k));
    sha1_block(h, last);
    if (tot == 128) sha1_block(h, last + 64);
    for (int k = 0; k < 5; ++k) { out[4 * k] = (uint8_t)(h[k] >> 24); out[4 * k + 1] = (uint8_t)(h[k] >> 16); out[4 * k + 2] = (uint8_t)(h[k] >> 8); out[4 * k + 3] = (uint8_t)h[k]; }
}

static void b64(const uint8_t *in, size_t n, char *out) {
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = t[v >> 18 & 63];
        out[o++] = t[v >> 12 & 63];
        out[o++] = i + 1 < n ? t[v >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? t[v & 63] : '=';
    }
    out[o] = 0;
}

void kbm_ws_accept(const char *key, char out[32]) {
    char buf[128];
    snprintf(buf, sizeof(buf), "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key);
    uint8_t d[20];
    kbm_sha1((const uint8_t *)buf, strlen(buf), d);
    b64(d, 20, out);
}

int kbm_ws_find_key(const char *req, char *key, size_t n) {
    for (const char *l = req; l && *l; ) {
        if (!strncasecmp(l, "Sec-WebSocket-Key:", 18)) {
            l += 18;
            while (*l == ' ' || *l == '\t') ++l;
            size_t k = 0;
            while (l[k] && l[k] != '\r' && l[k] != '\n' && l[k] != ' ' && k + 1 < n) { key[k] = l[k]; ++k; }
            key[k] = 0;
            return k > 0;
        }
        l = strchr(l, '\n');
        if (l) ++l;
    }
    return 0;
}

int kbm_ws_parse(uint8_t *b, size_t len, size_t max_payload, KbmWsFrame *f) {
    if (len < 2) return 0;
    f->fin = b[0] >> 7 & 1;
    f->opcode = b[0] & 15;
    if (!(b[1] & 0x80)) return -1;             /* clients must mask */
    size_t pl = b[1] & 0x7f, h = 2;
    if (pl == 126) {
        if (len < 4) return 0;
        pl = (size_t)b[2] << 8 | b[3]; h = 4;
    } else if (pl == 127) {
        return -1;                             /* never needed here */
    }
    if (pl > max_payload) return -1;
    if (len < h + 4 + pl) return 0;
    const uint8_t *m = b + h;
    uint8_t *p = b + h + 4;
    for (size_t i = 0; i < pl; ++i) p[i] ^= m[i & 3];
    f->header_len = h + 4;
    f->payload_len = pl;
    return 1;
}

int kbm_net_decode(const uint8_t *p, size_t n, uint8_t out[8]) {
    if (!p || n < 1) return -1;
    memset(out, 0, 8);
    switch (p[0]) {
    case 'K':
        if (n < 9) return -1;
        memcpy(out, p + 1, 8);
        out[1] = 0;
        return KBM_NET_KEYS;
    case 'M':
        if (n < 7) return -1;
        out[0] = p[1];                         /* buttons */
        out[3] = p[6];                         /* wheel */
        out[4] = p[2]; out[5] = p[3];          /* dx */
        out[6] = p[4]; out[7] = p[5];          /* dy */
        return KBM_NET_MOUSE;
    case 'P':
        return KBM_NET_PING;
    default:
        return -1;
    }
}

/* ---------------------------------------------------------------- server */
static KbmNetInCb g_cb;
static int g_lfd = -1;
static volatile int g_run;

static int send_all(int fd, const void *p, size_t n) {
    const char *c = (const char *)p;
    while (n) {
        ssize_t w = send(fd, c, n, 0);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        c += w; n -= (size_t)w;
    }
    return 0;
}

static void client(int fd, const char *peer) {
    struct timeval tv = { 3, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    char req[2048];
    size_t got = 0;
    while (got + 1 < sizeof(req)) {
        ssize_t r = recv(fd, req + got, sizeof(req) - 1 - got, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return;
        got += (size_t)r; req[got] = 0;
        if (strstr(req, "\r\n\r\n")) break;
    }
    char key[64], acc[32];
    if (!kbm_ws_find_key(req, key, sizeof(key))) {
        static const char bad[] = "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(fd, bad, sizeof(bad) - 1);
        return;
    }
    if (!g_cb.enabled || !g_cb.enabled(g_cb.user)) {
        static const char off[] = "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(fd, off, sizeof(off) - 1);
        return;
    }
    kbm_ws_accept(key, acc);
    char resp[256];
    int rn = snprintf(resp, sizeof(resp), "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                      "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", acc);
    if (send_all(fd, resp, (size_t)rn)) return;
    if (g_cb.connected) g_cb.connected(g_cb.user, 1, peer);
    uint8_t buf[1024];
    size_t have = 0;
    while (g_run) {
        if (!g_cb.enabled(g_cb.user)) break;       /* setting turned off */
        ssize_t r = recv(fd, buf + have, sizeof(buf) - have, 0);
        if (r < 0 && (errno == EINTR)) continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;   /* 3 s silence: the page pings every second */
        if (r <= 0) break;
        have += (size_t)r;
        int stop = 0;
        for (;;) {
            KbmWsFrame f;
            int st = kbm_ws_parse(buf, have, 256, &f);
            if (st == 0) break;
            if (st < 0) { stop = 1; break; }
            uint8_t *p = buf + f.header_len;
            if (f.opcode == 8) { stop = 1; break; }
            if (f.opcode == 9) {                   /* ping -> pong */
                uint8_t pong[2 + 125];
                size_t pl = f.payload_len > 125 ? 125 : f.payload_len;
                pong[0] = 0x8A; pong[1] = (uint8_t)pl; memcpy(pong + 2, p, pl);
                send_all(fd, pong, 2 + pl);
            } else if (f.opcode == 2 || f.opcode == 1) {
                uint8_t out[8];
                int k = kbm_net_decode(p, f.payload_len, out);
                if ((k == KBM_NET_KEYS || k == KBM_NET_MOUSE) && g_cb.report) g_cb.report(g_cb.user, k, out, 8);
            }
            size_t used = f.header_len + f.payload_len;
            memmove(buf, buf + used, have - used);
            have -= used;
        }
        if (stop || have == sizeof(buf)) break;
    }
    static const uint8_t close_frame[2] = { 0x88, 0 };
    send_all(fd, close_frame, 2);
    if (g_cb.connected) g_cb.connected(g_cb.user, 0, peer);
}

static void *server(void *u) {
    (void)u;
    while (g_run) {
        struct sockaddr_in a;
        socklen_t al = sizeof(a);
        int fd = accept(g_lfd, (struct sockaddr *)&a, &al);
        if (fd < 0) { if (errno == EINTR) continue; if (!g_run) break; usleep(100000); continue; }
        char peer[32];
        snprintf(peer, sizeof(peer), "%s", inet_ntoa(a.sin_addr));
        client(fd, peer);                      /* one PC at a time */
        close(fd);
    }
    return NULL;
}

int kbm_netin_start(int port, const KbmNetInCb *cb) {
    if (g_run) return 0;
    g_cb = *cb;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(fd, 2) != 0) { close(fd); return -1; }
    g_lfd = fd;
    g_run = 1;
    pthread_t t;
    if (pthread_create(&t, NULL, server, NULL) != 0) { g_run = 0; close(fd); g_lfd = -1; return -1; }
    pthread_detach(t);
    return 0;
}

void kbm_netin_stop(void) {
    if (!g_run) return;
    g_run = 0;
    if (g_lfd >= 0) { shutdown(g_lfd, SHUT_RDWR); close(g_lfd); g_lfd = -1; }
}
