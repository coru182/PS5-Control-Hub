/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "kbm_http.h"
#include "kbm_webui_gen.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static int g_listen_fd = -1;
static volatile int g_http_run = 0;
static KbmApi *g_api;
static char g_body[48 * 1024];   /* only the server thread touches these */
static char g_req[4096];
static char g_post[32 * 1024 + 1];
static char g_diag[96 * 1024];
#define KBM_POST_MAX (sizeof(g_post) - 1)

static void send_all(int fd, const char *p, size_t n) {
    while (n > 0) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w < 0) { if (errno == EINTR) continue; return; }
        p += w; n -= (size_t)w;
    }
}

static void respond(int fd, int status, const char *ctype, const char *body, size_t len) {
    char hdr[384];
    const char *reason = status == 200 ? "OK" : status == 204 ? "No Content" :
                         status == 400 ? "Bad Request" : status == 404 ? "Not Found" : status == 413 ? "Payload Too Large" : "Error";
    int h = snprintf(hdr, sizeof(hdr),
        "HTTP/1.0 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
        status, reason, ctype, len);
    send_all(fd, hdr, (size_t)h);
    if (len) send_all(fd, body, len);
}

/* v0.27 GTA VI gear finder page (read only diagnostics). Bilingual, no JS needed. */
static void gearscan_page(int fd, const char *qs) {
    KbmQuery q;
    kbm_query_parse(qs, &q);
    const char *act = kbm_query_get(&q, "do");
    if (!g_api->gearscan) { respond(fd, 404, "text/plain", "not available", 13); return; }
    int a = act && !strcmp(act, "start") ? 1 : act && !strcmp(act, "stop") ? 0 : -1;
    char st[160] = {0};
    g_api->gearscan(g_api->user, a, st, sizeof(st));
    char on[8] = "off", gst[24] = "?", cls[16] = "";
    unsigned snaps = 0, kb = 0;
    int inveh = -1;
    sscanf(st, "%7[^|]|%u|%u|%23[^|]|%d|%15s", on, &snaps, &kb, gst, &inveh, cls);
    int running = !strcmp(on, "on");
    const char *veh = inveh == 1 ? "in a vehicle / en un vehículo" : inveh == 0 ? "on foot / a pie" : "game not detected / juego no detectado";
    int n = snprintf(g_body, sizeof(g_body),
        "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width'>"
        "<meta http-equiv=refresh content='%s'><title>GTA VI gear finder</title>"
        "<style>body{font:16px system-ui;background:#111;color:#eee;max-width:640px;margin:20px auto;padding:0 12px}"
        "a.b{display:inline-block;padding:10px 16px;margin:6px 6px 6px 0;border-radius:8px;background:#2a6;color:#fff;text-decoration:none}"
        "a.s{background:#a33}a.d{background:#36a}.k{color:#9ab}code{color:#fc6}</style></head><body>"
        "<h2>GTA VI gear finder <span class=k>(read only / solo lectura)</span></h2>"
        "<p>Recording / Grabando: <b>%s</b> &middot; snapshots: <b>%u</b> &middot; %u KB</p>"
        "<p class=k>GTA VI: %s &middot; %s%s%s</p>"
        "<p><a class=b href='/gearscan?do=start'>Start (new file) / Empezar</a>"
        "<a class='b s' href='/gearscan?do=stop'>Stop / Parar</a>"
        "<a class='b d' href='/gearscan.bin'>Download / Descargar gearscan.bin</a></p>"
        "<p class=k>Only records while you sit in a vehicle. Nothing is written into the game. "
        "Saved to <code>%s</code>.<br>Solo graba cuando estás en un vehículo. No escribe nada en el juego.</p>"
        "</body></html>",
        a >= 0 ? "0;url=/gearscan" : "2", running ? "ON" : "off", snaps, kb, gst, veh,
        inveh == 1 && cls[0] ? " &middot; class " : "", inveh == 1 ? cls : "",
        g_api->gearscan_file ? g_api->gearscan_file : "");
    respond(fd, 200, "text/html; charset=utf-8", g_body, n > 0 ? (size_t)n : 0);
}

static void gearscan_file(int fd) {
    int f = g_api->gearscan_file ? open(g_api->gearscan_file, O_RDONLY) : -1;
    struct stat sb;
    if (f < 0 || fstat(f, &sb)) { if (f >= 0) close(f); respond(fd, 404, "text/plain", "no recording yet", 16); return; }
    char hdr[256];
    int h = snprintf(hdr, sizeof(hdr), "HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %lld\r\n"
                     "Content-Disposition: attachment; filename=gearscan.bin\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                     (long long)sb.st_size);
    send_all(fd, hdr, (size_t)h);
    struct timeval tv = { 15, 0 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    long long left = sb.st_size;
    while (left > 0) {
        ssize_t r = read(f, g_body, sizeof(g_body));
        if (r <= 0) break;
        send_all(fd, g_body, (size_t)r);
        left -= r;
    }
    close(f);
}

static void handle(int fd) {
    struct timeval tv = { 2, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#ifdef SO_NOSIGPIPE
    int one = 1; setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    size_t got = 0;
    while (got + 1 < sizeof(g_req)) {
        ssize_t r = recv(fd, g_req + got, sizeof(g_req) - 1 - got, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        got += (size_t)r;
        g_req[got] = 0;
        if (strstr(g_req, "\r\n\r\n") || strstr(g_req, "\n\n")) break;
    }
    g_req[got] = 0;
    char method[8] = {0}, target[2048] = {0};
    if (sscanf(g_req, "%7s %2047s", method, target) != 2) { respond(fd, 400, "text/plain", "bad request", 11); return; }
    if (!strcmp(method, "OPTIONS")) { respond(fd, 204, "text/plain", "", 0); return; }
    char *qs = strchr(target, '?');
    if (qs) *qs++ = 0;
    if (!strcmp(method, "POST")) {
        if (strcmp(target, "/api/import")) { respond(fd, 404, "text/plain", "not found", 9); return; }
        char *hend = strstr(g_req, "\r\n\r\n");
        size_t hlen = hend ? (size_t)(hend - g_req) + 4 : 0;
        if (!hend) { hend = strstr(g_req, "\n\n"); hlen = hend ? (size_t)(hend - g_req) + 2 : 0; }
        if (!hend) { respond(fd, 400, "text/plain", "bad request", 11); return; }
        long clen = -1;
        for (char *l = strchr(g_req, '\n'); l && l < g_req + hlen; l = strchr(l, '\n')) {
            ++l;
            if (!strncasecmp(l, "Content-Length:", 15)) clen = strtol(l + 15, NULL, 10);
        }
        if (clen < 0) { respond(fd, 400, "text/plain", "Content-Length required", 23); return; }
        if ((size_t)clen > KBM_POST_MAX) { respond(fd, 413, "text/plain", "profile too large (max 32 KB)", 29); return; }
        size_t have = got > hlen ? got - hlen : 0;
        if (have > (size_t)clen) have = (size_t)clen;
        memcpy(g_post, g_req + hlen, have);
        while (have < (size_t)clen) {
            ssize_t r = recv(fd, g_post + have, (size_t)clen - have, 0);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) break;
            have += (size_t)r;
        }
        if (have < (size_t)clen) { respond(fd, 400, "text/plain", "incomplete body", 15); return; }
        g_post[have] = 0;
        int st = kbm_api_import(g_api, g_post, have, g_body, sizeof(g_body));
        respond(fd, st, "application/json", g_body, strlen(g_body));
        return;
    }
    if (strcmp(method, "GET")) { respond(fd, 400, "text/plain", "GET or POST only", 16); return; }
    if (!strcmp(target, "/") || !strcmp(target, "/index.html")) {
        respond(fd, 200, "text/html; charset=utf-8", KBM_WEBUI_HTML, sizeof(KBM_WEBUI_HTML) - 1);
    } else if (!strcmp(target, "/play") || !strcmp(target, "/play.html")) {
        respond(fd, 200, "text/html; charset=utf-8", KBM_PLAY_HTML, sizeof(KBM_PLAY_HTML) - 1);
    } else if (!strcmp(target, "/api/state")) {
        KbmQuery q;
        kbm_query_parse(qs, &q);
        int n = kbm_api_state_json(g_api, kbm_query_get(&q, "edit"), g_body, sizeof(g_body));
        if (n < 0) respond(fd, 500, "text/plain", "state too large", 15);
        else respond(fd, 200, "application/json", g_body, (size_t)n);
    } else if (!strcmp(target, "/gearscan")) {
        gearscan_page(fd, qs);
    } else if (!strcmp(target, "/gearscan.bin")) {
        gearscan_file(fd);
    } else if (!strcmp(target, "/api/diag")) {
        int n = kbm_api_diag(g_api, g_diag, sizeof(g_diag));
        respond(fd, 200, "text/plain; charset=utf-8", g_diag, n > 0 ? (size_t)n : 0);
    } else if (!strncmp(target, "/api/", 5)) {
        KbmQuery q;
        kbm_query_parse(qs, &q);
        int st = kbm_api_command(g_api, target, &q, g_body, sizeof(g_body));
        respond(fd, st, "application/json", g_body, strlen(g_body));
    } else {
        respond(fd, 404, "text/plain", "not found", 9);
    }
}

static void *server_thread(void *unused) {
    (void)unused;
    while (g_http_run) {
        struct pollfd p = { g_listen_fd, POLLIN, 0 };
        int r = poll(&p, 1, 500);
        if (r <= 0) continue;
        int fd = accept(g_listen_fd, NULL, NULL);
        if (fd < 0) continue;
        handle(fd);
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }
    close(g_listen_fd);
    g_listen_fd = -1;
    return NULL;
}

int kbm_http_start(int port, KbmApi *api) {
    g_api = api;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons((uint16_t)port);
    sin.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&sin, sizeof(sin)) != 0 || listen(fd, 8) != 0) { close(fd); return -1; }
    g_listen_fd = fd;
    g_http_run = 1;
    pthread_t t;
    if (pthread_create(&t, NULL, server_thread, NULL) != 0) { g_http_run = 0; close(fd); g_listen_fd = -1; return -1; }
    pthread_detach(t);
    return 0;
}

void kbm_http_stop(void) { g_http_run = 0; }
