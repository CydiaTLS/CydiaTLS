/* A small HTTP/HTTPS client. TLS 1.2 comes from BearSSL, so the system's old TLS is never used. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "bearssl.h"
#include "cacerts.h"
#ifdef LOG
static void say(const char *f, ...);
#else
#define say(...) ((void)0)
#endif

typedef struct {
  int fd, tls, code, chunked, at, have, bad; long long left;   /* left: body bytes to come, -1 if unknown */
  char loc[4096], host[256], buf[16384 + 1];
  br_ssl_client_context sc; br_x509_minimal_context xc; br_sslio_context io; unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
} Net;
static pthread_mutex_t dns = PTHREAD_MUTEX_INITIALIZER;

static void quiet(int fd) {
#ifdef SO_NOSIGPIPE
  int one = 1; setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}
#ifdef TESTRELAY   /* test build: the internet comes through the cable, see relay.py */
static int dial(const char *host, const char *port) {
  struct sockaddr_in a; char l[300]; int fd = socket(AF_INET, SOCK_STREAM, 0), k = snprintf(l, sizeof l, "%s %s\n", host, port); struct timeval tv = {8, 0};
  memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(TESTRELAY); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); quiet(fd);
  if (connect(fd, (struct sockaddr *)&a, sizeof a) || send(fd, l, k, 0) != k) { close(fd); return -1; } return fd;
}
#else
/* On weak Wi-Fi a name lookup or a connection can hang for a minute, longer than the app waits. Addresses are remembered, connecting is cut short. */
static struct { char host[64]; struct in_addr ip; time_t when; } names[16];
static int lookup(const char *host, struct in_addr *ip, int fresh) {
  int i, r = 0; struct addrinfo h, *res = 0;
  pthread_mutex_lock(&dns); for (i = 0; i < 16; i++) if (!strcmp(names[i].host, host) && (!fresh || time(0) - names[i].when < 1200)) { *ip = names[i].ip; r = 1; } pthread_mutex_unlock(&dns); if (r) return 1;
  memset(&h, 0, sizeof h); h.ai_family = AF_INET; h.ai_socktype = SOCK_STREAM; if (getaddrinfo(host, 0, &h, &res) || !res) return 0;
  *ip = ((struct sockaddr_in *)res->ai_addr)->sin_addr; freeaddrinfo(res);
  if (strlen(host) < 64) { int k = 0; pthread_mutex_lock(&dns); for (i = 0; i < 16; i++) { if (!strcmp(names[i].host, host)) { k = i; break; } if (names[i].when < names[k].when) k = i; } strcpy(names[k].host, host); names[k].ip = *ip; names[k].when = time(0); pthread_mutex_unlock(&dns); }
  return 1;
}
static void forget(const char *host) { int i; pthread_mutex_lock(&dns); for (i = 0; i < 16; i++) if (!strcmp(names[i].host, host)) names[i].when = 0; pthread_mutex_unlock(&dns); }
static int dial(const char *host, const char *port) {
  struct sockaddr_in a; struct timeval tv = {8, 0}, c = {6, 0}; fd_set w; int fd, f, e = 0; socklen_t l = sizeof e; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(atoi(port));
  if (!lookup(host, &a.sin_addr, 1) && !lookup(host, &a.sin_addr, 0)) return -1; if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) return -1; quiet(fd);
  f = fcntl(fd, F_GETFL, 0); fcntl(fd, F_SETFL, f | O_NONBLOCK); FD_ZERO(&w); FD_SET(fd, &w);
  if (connect(fd, (struct sockaddr *)&a, sizeof a) && (errno != EINPROGRESS || select(fd + 1, 0, &w, 0, &c) != 1 || getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &l) || e)) { close(fd); forget(host); return -1; }
  fcntl(fd, F_SETFL, f); setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); return fd;
}
#endif
static int rd(void *c, unsigned char *b, size_t n) { ssize_t r; do r = recv(*(int *)c, b, n, 0); while (r < 0 && errno == EINTR); return r <= 0 ? -1 : (int)r; }
static int wr(void *c, const unsigned char *b, size_t n) {
  ssize_t r;
#ifdef MSG_NOSIGNAL
  do r = send(*(int *)c, b, n, MSG_NOSIGNAL); while (r < 0 && errno == EINTR);
#else
  do r = send(*(int *)c, b, n, 0); while (r < 0 && errno == EINTR);
#endif
  return r <= 0 ? -1 : (int)r;
}
static int net_raw(Net *n, char *p, int len) { return n->tls ? br_sslio_read(&n->io, p, len) : rd(&n->fd, (unsigned char *)p, len); }
static const char *header(const char *h, const char *name, char *out, int cap) {   /* case-insensitive */
  int l = strlen(name), i; const char *p = h;
  while ((p = strstr(p, "\r\n"))) {
    p += 2; for (i = 0; i < l && (p[i] | 32) == (name[i] | 32); i++) ;
    if (i == l && p[i] == ':') { p += l + 1; while (*p == ' ') p++; for (i = 0; p[i] && p[i] != '\r' && i < cap - 1; i++) out[i] = p[i]; out[i] = 0; return out; }
  }
  return 0;
}
static void net_close(Net *n) { if (n) { if (n->fd >= 0) close(n->fd); free(n); } }
/* Sends one GET and reads the response headers. from >= 0 asks for the rest of the file from that byte. */
static Net *net_get(const char *url, long long from) {
  Net *n = malloc(sizeof *n); const char *h, *p; char *e, v[64], port[8]; int k, r; if (!n) return 0;
  n->fd = -1; n->at = n->have = n->chunked = n->bad = 0; n->left = -1; n->loc[0] = 0; n->tls = !strncmp(url, "https://", 8);
  h = url + (n->tls ? 8 : 7); for (p = h; *p && *p != '/' && *p != ':'; p++) ; if (p - h > 254 || p == h) goto bad;
  memcpy(n->host, h, p - h); n->host[p - h] = 0; strcpy(port, n->tls ? "443" : "80");
  if (*p == ':') { for (k = 0, p++; *p >= '0' && *p <= '9' && k < 6; k++) port[k] = *p++; port[k] = 0; }
  if ((n->fd = dial(n->host, port)) < 0) { say("no connection to %s", n->host); goto bad; }
  if (n->tls) {
    br_ssl_client_init_full(&n->sc, &n->xc, TAs, TAs_NUM); br_ssl_engine_set_buffer(&n->sc.eng, n->iobuf, sizeof n->iobuf, 1);
    br_ssl_client_reset(&n->sc, n->host, 0); br_sslio_init(&n->io, &n->sc.eng, rd, &n->fd, wr, &n->fd);
  }
  k = snprintf(n->buf, sizeof n->buf, "GET %s HTTP/1.%d\r\nHost: %s\r\nUser-Agent: YouTubeFix\r\nAccept: */*\r\nConnection: close\r\n", *p ? p : "/", n->tls, n->host);
  if (from >= 0 && k < 16000) k += snprintf(n->buf + k, 100, "Range: bytes=%lld-\r\n", from); if (k > 16200) goto bad; strcpy(n->buf + k, "\r\n"); k += 2;
  if (n->tls) { if (br_sslio_write_all(&n->io, n->buf, k) || br_sslio_flush(&n->io)) { say("tls %s error %d", n->host, br_ssl_engine_last_error(&n->sc.eng)); goto bad; } }
  else for (r = 0; r < k; ) { int w = wr(&n->fd, (unsigned char *)n->buf + r, k - r); if (w < 0) goto bad; r += w; }
  for (;;) {
    if (n->have >= 16384) goto bad; r = net_raw(n, n->buf + n->have, 16384 - n->have); if (r <= 0) { say("no answer from %s", n->host); goto bad; } n->have += r; n->buf[n->have] = 0;
    if ((e = strstr(n->buf, "\r\n\r\n"))) break;
  }
  if (n->have < 12 || strncmp(n->buf, "HTTP/1.", 7)) goto bad; *e = 0; n->code = atoi(n->buf + 9); n->at = e + 4 - n->buf;
  if (header(n->buf, "Content-Length", v, sizeof v)) n->left = strtoll(v, 0, 10);
  if (header(n->buf, "Transfer-Encoding", v, sizeof v) && strstr(v, "hunked")) { n->chunked = 1; n->left = 0; }
  header(n->buf, "Location", n->loc, sizeof n->loc); return n;
bad: net_close(n); return 0;
}
static int net_byte(Net *n) { if (n->at >= n->have) { int r = net_raw(n, n->buf, 16384); if (r <= 0) return -1; n->at = 0; n->have = r; } return (unsigned char)n->buf[n->at++]; }
static int net_read(Net *n, void *to, int len) {     /* up to len bytes; 0 at the end, -1 on error */
  int k, c; if (n->bad) return -1;
  if (n->chunked && !n->left) {
    int d = 0, v; do { if ((c = net_byte(n)) < 0) return -1; } while (c == '\r' || c == '\n');
    for (;; c = net_byte(n)) { if (c < 0) return -1; v = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (v < 0) break; if (d > 0x7ffffff) return -1; d = d * 16 + v; }
    while (c != '\n') if ((c = net_byte(n)) < 0) return -1;
    if (!d) return 0; n->left = d;
  }
  if (!n->left) return 0; if (n->left > 0 && len > n->left) len = n->left;
  if (n->at < n->have) { k = n->have - n->at; if (k > len) k = len; memcpy(to, n->buf + n->at, k); n->at += k; }
  else { k = net_raw(n, to, len); if (k <= 0) { n->bad = 1; return n->left < 0 && !n->chunked ? 0 : -1; } }
  if (n->left > 0) n->left -= k; return k;
}
static int net_full(Net *n, void *to, int len) { int k, d = 0; while (d < len) { k = net_read(n, (char *)to + d, len - d); if (k <= 0) return -1; d += k; } return 0; }
/* The phone joins Wi-Fi only some seconds after the app has started, and may lose it for a while: wait instead of giving up. */
static void offline(void);                                   /* tells the user, see hook.c */
static Net *net_wait(const char *url) {
  Net *n; time_t t = time(0); do { if ((n = net_get(url, -1))) return n; sleep(1); } while (time(0) - t < 20); offline(); return 0;
}
/* A whole page as text; the caller frees it. */
static char *page(const char *url, int *code) {
  Net *n = net_get(url, -1); char *b = 0, *q; int len = 0, cap = 0, k; if (code) *code = n ? n->code : 0; if (!n) return 0;
  if (n->code == 200) for (;;) {
    if (len + 16384 > cap) { if (cap > 2000000 || !(q = realloc(b, cap = cap * 2 + 65536))) { free(b); b = 0; break; } b = q; }
    k = net_read(n, b + len, cap - len - 1); if (k < 0 && !len) { free(b); b = 0; break; } if (k <= 0) { b[len] = 0; break; } len += k;
  }
  net_close(n); return b;
}
