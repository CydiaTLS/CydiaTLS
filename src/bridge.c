/* CydiaTLS bridge: http://127.0.0.1:8124/<host>/<path>  ->  https://<host>/<path>
 * TLS 1.2 comes from BearSSL, so the system's TLS 1.0 stack is never used. */
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "bearssl.h"
#include "cacerts.h"

#ifndef PORT
#define PORT 8124
#endif
#define STR2(x) #x
#define STR(x) STR2(x)
#define SELF "127.0.0.1:" STR(PORT)
#define MAXREQ 8192
#define MAXHDR 16384
#define MAXHOST 254
#define MAXPATH 4096
#define MAXHOPS 6

static br_ssl_client_context sc;
static br_x509_minimal_context xc;
static unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
static br_sslio_context ioc;
static char req[MAXREQ + 1], hdr[MAXHDR + 1], out[MAXHDR + 256];

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int alnum(int c) { c = lower(c); return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

static int ieq(const char *a, const char *b, size_t n) {
    while (n--) if (lower((unsigned char)*a++) != lower((unsigned char)*b++)) return 0;
    return 1;
}

static int put(int fd, const char *p, size_t n) {
    while (n) {
        ssize_t r = write(fd, p, n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return -1;
        p += r; n -= (size_t)r;
    }
    return 0;
}

/* Bounded append; returns -1 (and leaves the string intact) when it does not fit. */
static int cat(char *d, size_t cap, const char *s, size_t n) {
    size_t l = strlen(d);
    if (n >= cap - l) return -1;
    memcpy(d + l, s, n);
    d[l + n] = 0;
    return 0;
}
static int cats(char *d, size_t cap, const char *s) { return cat(d, cap, s, strlen(s)); }

static void num(char *d, unsigned v) {
    char t[12]; int i = 0;
    do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (i) *d++ = t[--i];
    *d = 0;
}

static void reply(int fd, const char *status, const char *type, const char *body, int head) {
    char n[12];
    num(n, (unsigned)strlen(body));
    out[0] = 0;
    cats(out, sizeof out, "HTTP/1.1 "); cats(out, sizeof out, status);
    cats(out, sizeof out, "\r\nContent-Type: "); cats(out, sizeof out, type);
    cats(out, sizeof out, "\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ");
    cats(out, sizeof out, n); cats(out, sizeof out, "\r\n\r\n");
    put(fd, out, strlen(out));
    if (!head) put(fd, body, strlen(body));
}

static void fail(int fd, const char *why, int code, int head) {
    char b[256], n[12];
    b[0] = 0;
    cats(b, sizeof b, "CydiaTLS: "); cats(b, sizeof b, why);
    if (code) { num(n, (unsigned)code); cats(b, sizeof b, " (BearSSL error "); cats(b, sizeof b, n); cats(b, sizeof b, ")"); }
    cats(b, sizeof b, "\n");
    reply(fd, "502 Bad Gateway", "text/plain", b, head);
}

/* Value of a header inside a CRLF-separated block, or NULL. */
static const char *find(const char *block, const char *name, size_t *len) {
    size_t nl = strlen(name);
    const char *p = strstr(block, "\r\n");
    while (p && p[2] && p[2] != '\r') {
        const char *e;
        p += 2;
        e = strstr(p, "\r\n");
        if (!e) return NULL;
        if ((size_t)(e - p) > nl && p[nl] == ':' && ieq(p, name, nl)) {
            p += nl + 1;
            while (p < e && (*p == ' ' || *p == '\t')) p++;
            *len = (size_t)(e - p);
            return p;
        }
        p = e;
    }
    return NULL;
}

/* DNS names only: a dot is required and the last label must start with a letter,
 * which keeps the bridge away from literal IPs and "localhost". */
static int goodhost(const char *h) {
    const char *dot = strrchr(h, '.'), *p;
    if (!dot || h[0] == '.' || h[0] == '-') return 0;
    for (p = h; *p; p++) if (!alnum((unsigned char)*p) && *p != '.' && *p != '-') return 0;
    return lower(dot[1]) >= 'a' && lower(dot[1]) <= 'z';
}

/* "host[:port][/path]" -> parts */
static int split(const char *s, size_t n, char *host, char *port, char *path) {
    size_t i = 0, j = 0;
    while (i < n && s[i] != '/' && s[i] != ':' && s[i] != '?') i++;
    if (!i || i >= MAXHOST) return -1;
    memcpy(host, s, i); host[i] = 0;
    strcpy(port, "443");
    if (i < n && s[i] == ':') {
        for (i++; i < n && s[i] >= '0' && s[i] <= '9' && j < 5; i++) port[j++] = s[i];
        port[j] = 0;
        if (!j) return -1;
    }
    if (i < n && s[i] != '/' && s[i] != '?') return -1;
    path[0] = 0;
    if (i == n || s[i] == '?') strcpy(path, "/");
    for (j = i; j < n; j++) if ((unsigned char)s[j] <= ' ' || s[j] == 127) return -1;
    if (cat(path, MAXPATH, s + i, n - i)) return -1;
    return goodhost(host) ? 0 : -1;
}

static int dial(const char *host, const char *port) {
    struct addrinfo hints, *res, *a;
    struct timeval tv;
    int fd = -1;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res)) return -1;
    for (a = res; a; a = a->ai_next) {
        unsigned ip = ntohl(((struct sockaddr_in *)a->ai_addr)->sin_addr.s_addr);
        if (ip >> 24 == 127 || ip >> 24 == 0) continue;
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) continue;
        tv.tv_sec = 40; tv.tv_usec = 0;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        if (!connect(fd, a->ai_addr, a->ai_addrlen)) break;
        close(fd); fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

static int rd(void *c, unsigned char *b, size_t n) {
    for (;;) {
        ssize_t r = read(*(int *)c, b, n);
        if (r < 0 && errno == EINTR) continue;
        return r <= 0 ? -1 : (int)r;
    }
}
static int wr(void *c, const unsigned char *b, size_t n) {
    for (;;) {
        ssize_t r = write(*(int *)c, b, n);
        if (r < 0 && errno == EINTR) continue;
        return r <= 0 ? -1 : (int)r;
    }
}

static const char *const pass[] = { "User-Agent", "Accept", "Range", "If-Range", "If-Modified-Since",
    "If-None-Match", "X-Machine", "X-Firmware", "X-Unique-ID", NULL };
static const char *const drop[] = { "Connection", "Keep-Alive", "Strict-Transport-Security", "Alt-Svc",
    "Set-Cookie", "Public-Key-Pins", NULL };

static int listed(const char *const *l, const char *p, size_t n) {
    for (; *l; l++) if (strlen(*l) < n && p[strlen(*l)] == ':' && ieq(p, *l, strlen(*l))) return 1;
    return 0;
}

static void fetch(int fd, char *host, char *port, char *path, int head) {
    static char loc[MAXPATH + MAXHOST + 16];
    int hop;
    for (hop = 0; hop < MAXHOPS; hop++) {
        int s, r, i, code;
        size_t have = 0, n;
        char *end = NULL, *p;
        const char *v;

        s = dial(host, port);
        if (s < 0) { fail(fd, "cannot reach the repository server", 0, head); return; }
        br_ssl_client_init_full(&sc, &xc, TAs, TAs_NUM);
        br_ssl_engine_set_buffer(&sc.eng, iobuf, sizeof iobuf, 1);
        br_ssl_client_reset(&sc, host, 0);
        br_sslio_init(&ioc, &sc.eng, rd, &s, wr, &s);

        out[0] = 0;
        r = cats(out, sizeof out, head ? "HEAD " : "GET ") | cats(out, sizeof out, path)
          | cats(out, sizeof out, " HTTP/1.1\r\nHost: ") | cats(out, sizeof out, host);
        if (strcmp(port, "443")) r |= cats(out, sizeof out, ":") | cats(out, sizeof out, port);
        r |= cats(out, sizeof out, "\r\nConnection: close\r\nAccept-Encoding: identity\r\n");
        for (i = 0; pass[i]; i++) if ((v = find(req, pass[i], &n)))
            r |= cats(out, sizeof out, pass[i]) | cats(out, sizeof out, ": ") | cat(out, sizeof out, v, n) | cats(out, sizeof out, "\r\n");
        r |= cats(out, sizeof out, "\r\n");
        if (r) { close(s); fail(fd, "request too long", 0, head); return; }

        if (br_sslio_write_all(&ioc, out, strlen(out)) || br_sslio_flush(&ioc)) goto tls;
        while (!end) {
            if (have == MAXHDR) { close(s); fail(fd, "response headers too long", 0, head); return; }
            r = br_sslio_read(&ioc, hdr + have, MAXHDR - have);
            if (r <= 0) goto tls;
            have += (size_t)r; hdr[have] = 0;
            end = strstr(hdr, "\r\n\r\n");
        }
        if (have < 12 || !ieq(hdr, "HTTP/1.", 7)) { close(s); fail(fd, "not an HTTP response", 0, head); return; }
        code = atoi(hdr + 9);

        if ((code == 301 || code == 302 || code == 303 || code == 307 || code == 308) && (v = find(hdr, "Location", &n))) {
            loc[0] = 0;
            if (n > 8 && ieq(v, "https://", 8)) r = cat(loc, sizeof loc, v + 8, n - 8);
            else if (n > 2 && v[0] == '/' && v[1] == '/') r = cat(loc, sizeof loc, v + 2, n - 2);
            else if (n > 7 && ieq(v, "http://", 7)) goto relay;   /* the phone can follow plain HTTP itself */
            else {
                r = cats(loc, sizeof loc, host) | cats(loc, sizeof loc, ":") | cats(loc, sizeof loc, port);
                if (v[0] != '/') {
                    char *q = strchr(path, '?');
                    if (q) *q = 0;
                    q = strrchr(path, '/');
                    r |= cat(loc, sizeof loc, path, (size_t)(q - path) + 1);
                }
                r |= cat(loc, sizeof loc, v, n);
            }
            close(s);
            if ((p = strchr(loc, '#'))) *p = 0;
            if (r || split(loc, strlen(loc), host, port, path)) { fail(fd, "bad redirect", 0, head); return; }
            continue;
        }
relay:
        out[0] = 0;
        p = strstr(hdr, "\r\n");
        cat(out, sizeof out, hdr, (size_t)(p - hdr) + 2);
        while (p < end) {
            char *e = strstr(p + 2, "\r\n");
            if (!listed(drop, p + 2, (size_t)(e - p - 2))) cat(out, sizeof out, p + 2, (size_t)(e - p));
            p = e;
        }
        cats(out, sizeof out, "Connection: close\r\n\r\n");
        if (put(fd, out, strlen(out))) { close(s); return; }
        if (!head) {
            size_t body = have - (size_t)(end + 4 - hdr);
            if (body && put(fd, end + 4, body)) { close(s); return; }
            while ((r = br_sslio_read(&ioc, hdr, MAXHDR)) > 0) if (put(fd, hdr, (size_t)r)) break;
        }
        close(s);
        return;
tls:
        i = br_ssl_engine_last_error(&sc.eng);
        close(s);
        fail(fd, i == BR_ERR_X509_EXPIRED ? "certificate dates do not match; check the date on this device"
               : i == BR_ERR_X509_NOT_TRUSTED ? "certificate is not trusted"
               : i == BR_ERR_X509_BAD_SERVER_NAME ? "certificate is for another site"
               : "secure connection failed", i, head);
        return;
    }
    fail(fd, "too many redirects", 0, head);
}

static const char page_a[] =
    "<html><head><title>CydiaTLS</title><meta name=\"viewport\" content=\"width=320\"></head>"
    "<body style=\"font-family:Helvetica;margin:16px\"><h2>CydiaTLS</h2><p>The bridge is running.</p>"
    "<form action=\"/\"><p>HTTPS repository:</p><input name=\"u\" value=\"https://\" size=\"28\" autocapitalize=\"off\" autocorrect=\"off\">"
    " <input type=\"submit\" value=\"Convert\"></form>";
static const char page_b[] = "</body></html>";

/* /?u=https%3A%2F%2Fhost%2F  ->  page with the address to paste into Cydia */
static void home(int fd, const char *q, size_t n, int head) {
    static char u[1024], b[4096], host[MAXHOST], port[8], path[MAXPATH];
    size_t i, j = 0;
    b[0] = 0; cats(b, sizeof b, page_a);
    if (n > 4 && !memcmp(q, "?u=", 3)) {
        for (i = 3; i < n && q[i] != '&' && j < sizeof u - 1; i++) {
            if (q[i] == '%' && i + 2 < n) { char h[3] = { q[i + 1], q[i + 2], 0 }; u[j++] = (char)strtol(h, NULL, 16); i += 2; }
            else if (q[i] != '+') u[j++] = q[i];
        }
        u[j] = 0;
        i = j > 8 && ieq(u, "https://", 8) ? 8 : 0;
        if (strpbrk(u, "<>\"'&") || strlen(u) != j || split(u + i, j - i, host, port, path)) cats(b, sizeof b, "<p>That address is not valid.</p>");
        else {
            cats(b, sizeof b, "<p>Add this source in Cydia:</p><p><b>http://" SELF "/"); cats(b, sizeof b, u + i);
            if (u[j - 1] != '/') cats(b, sizeof b, "/");
            cats(b, sizeof b, "</b></p>");
        }
    }
    cats(b, sizeof b, page_b);
    reply(fd, "200 OK", "text/html", b, head);
}

static void serve(int fd) {
    static char host[MAXHOST], port[8], path[MAXPATH];
    struct timeval tv;
    size_t have = 0, n;
    int head;
    char *p, *e;
    const char *v;
    tv.tv_sec = 60; tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    do {
        ssize_t r;
        if (have == MAXREQ) return;
        r = read(fd, req + have, MAXREQ - have);
        if (r <= 0) return;
        have += (size_t)r; req[have] = 0;
    } while (!strstr(req, "\r\n\r\n"));

    head = !memcmp(req, "HEAD ", 5);
    if (!head && memcmp(req, "GET ", 4)) { reply(fd, "405 Method Not Allowed", "text/plain", "GET and HEAD only\n", 0); return; }
    /* Reject other Host names, so a web page cannot reach the bridge by DNS rebinding. */
    v = find(req, "Host", &n);
    if (v && !(n == strlen(SELF) && ieq(v, SELF, n))) { reply(fd, "403 Forbidden", "text/plain", "Bad Host\n", head); return; }
    p = req + (head ? 5 : 4);
    if (ieq(p, "http://" SELF "/", strlen("http://" SELF "/"))) p += strlen("http://" SELF);
    for (e = p; *e && *e != ' ' && *e != '\r'; e++);
    if (*p != '/') { reply(fd, "400 Bad Request", "text/plain", "Bad request\n", head); return; }
    if (e == p + 1 || p[1] == '?') { home(fd, p + 1, (size_t)(e - p - 1), head); return; }
    if (split(p + 1, (size_t)(e - p - 1), host, port, path)) { reply(fd, "404 Not Found", "text/plain", "Use /host/path\n", head); return; }
    fetch(fd, host, port, path, head);
}

int main(void) {
    struct sockaddr_in a;
    int one = 1, s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 16)) return 1;
    if (!getuid() && (setgid(501) || setuid(501))) return 1;   /* no root needed after this */
    signal(SIGCHLD, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    for (;;) {
        int c = accept(s, NULL, NULL);
        pid_t k;
        if (c < 0) { if (errno != EINTR) sleep(1); continue; }
        k = fork();
        if (!k) { close(s); serve(c); shutdown(c, SHUT_WR); _exit(0); }
        close(c);
        if (k < 0) sleep(1);
    }
}
