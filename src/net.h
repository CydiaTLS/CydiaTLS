/* A small HTTP/HTTPS client for armv6 phones. TLS 1.2 comes from BearSSL, so the system's old TLS is never used. */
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
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "bearssl.h"
#include "cacerts.h"

typedef struct {
  int fd, tls, code, chunked, at, have, bad, err; long long left;   /* left: body bytes to come, -1 if unknown */
  char url[4096], loc[4096], host[256], buf[16384 + 1]; char *head;  /* head: response headers */
  br_ssl_client_context sc; br_x509_minimal_context xc; br_sslio_context io; unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
} Net;
typedef struct { const char *method, *headers, *body; int bodylen, *fd, gzip, wait; } Ask;   /* gzip: the caller can unpack it; wait: seconds without an answer, 30 if 0; headers: "Name: value\r\n" lines; fd: where to leave the socket, for cancelling */
enum { E_REACH = 1000, E_ANSWER, E_LOOPS, E_URL };

static const char *why(int e) {
  return e == E_REACH ? "Cannot reach the server" : e == E_ANSWER ? "The server did not answer properly" : e == E_LOOPS ? "Too many redirects" : e == E_URL ? "Bad address"
    : e == BR_ERR_X509_EXPIRED ? "The certificate dates do not match. Check the date in Settings" : e == BR_ERR_X509_NOT_TRUSTED ? "The certificate is not trusted"
    : e == BR_ERR_X509_BAD_SERVER_NAME ? "The certificate is for another site" : "The secure connection failed";
}
static void quiet(int fd) {
#ifdef SO_NOSIGPIPE
  int one = 1; setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}
static int dial(const char *host, const char *port, int wait) {
  struct addrinfo h, *res = 0, *a; struct timeval tv = {wait ? wait : 30, 0}, c = {wait ? wait : 10, 0}; fd_set w; int fd = -1, f, e; socklen_t l;
  memset(&h, 0, sizeof h); h.ai_family = AF_INET; h.ai_socktype = SOCK_STREAM; if (getaddrinfo(host, port, &h, &res)) return -1;
  for (a = res; a; a = a->ai_next) {
    if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) continue; quiet(fd); e = 0; l = sizeof e;
    f = fcntl(fd, F_GETFL, 0); fcntl(fd, F_SETFL, f | O_NONBLOCK); FD_ZERO(&w); if (fd < FD_SETSIZE) FD_SET(fd, &w); else { close(fd); fd = -1; continue; }
    if (!connect(fd, a->ai_addr, a->ai_addrlen) || (errno == EINPROGRESS && select(fd + 1, 0, &w, 0, &c) == 1 && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &l) && !e)) {
      fcntl(fd, F_SETFL, f); setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); break; }
    close(fd); fd = -1; c.tv_sec = wait ? wait : 10; c.tv_usec = 0;
  }
  freeaddrinfo(res); return fd;
}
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
static const char *header(const char *h, const char *name, char *out, int cap) {   /* case-insensitive; h starts with the status line */
  int l = strlen(name), i; const char *p = h;
  while ((p = strstr(p, "\r\n"))) {
    p += 2; for (i = 0; i < l && (p[i] | 32) == (name[i] | 32); i++) ;
    if (i == l && p[i] == ':') { p += l + 1; while (*p == ' ') p++; for (i = 0; p[i] && p[i] != '\r' && i < cap - 1; i++) out[i] = p[i]; out[i] = 0; return out; }
  }
  return 0;
}
/* A server that was visited before accepts a short handshake, which saves seconds on these phones. */
static struct { char host[64]; br_ssl_session_parameters p; } sess[8]; static int nsess; static pthread_mutex_t slock = PTHREAD_MUTEX_INITIALIZER;
static int recall_session(Net *n) { int i, r = 0; pthread_mutex_lock(&slock); for (i = 0; i < 8; i++) if (!strcmp(sess[i].host, n->host)) { br_ssl_engine_set_session_parameters(&n->sc.eng, &sess[i].p); r = 1; } pthread_mutex_unlock(&slock); return r; }
static void keep_session(Net *n) {
  int i, k; if (strlen(n->host) > 63) return; pthread_mutex_lock(&slock); for (i = 0; i < 8 && strcmp(sess[i].host, n->host); i++) ; k = i < 8 ? i : nsess++ % 8;
  strcpy(sess[k].host, n->host); br_ssl_engine_get_session_parameters(&n->sc.eng, &sess[k].p); if (!sess[k].p.session_id_len) sess[k].host[0] = 0; pthread_mutex_unlock(&slock);
}
static void net_close(Net *n) { if (n) { if (n->fd >= 0) close(n->fd); free(n->head); free(n); } }
static int name_ok(const char *h) { for (; *h; h++) if (!((*h | 32) >= 'a' && (*h | 32) <= 'z') && !(*h >= '0' && *h <= '9') && *h != '.' && *h != '-' && *h != '_') return 0; return 1; }

static int one_request(Net *n, const Ask *q) {               /* 0 or an error; the answer's headers are read */
  const char *h, *p, *m = q->method ? q->method : "GET"; char *e, v[64], port[8]; int k, r, hl = q->headers ? strlen(q->headers) : 0; char *o;
  n->at = n->have = n->chunked = n->bad = 0; n->left = -1; n->loc[0] = 0; free(n->head); n->head = 0; n->tls = !strncmp(n->url, "https://", 8); if (!n->tls && strncmp(n->url, "http://", 7)) return E_URL;
  h = n->url + (n->tls ? 8 : 7); for (p = h; *p && *p != '/' && *p != ':' && *p != '?'; p++) ; if (p - h > 254 || p == h) return E_URL;
  memcpy(n->host, h, p - h); n->host[p - h] = 0; if (!name_ok(n->host)) return E_URL; strcpy(port, n->tls ? "443" : "80");
  if (*p == ':') { for (k = 0, p++; *p >= '0' && *p <= '9' && k < 5; k++) port[k] = *p++; port[k] = 0; if (*p && *p != '/' && *p != '?') return E_URL; }
  for (h = p; *h; h++) if ((unsigned char)*h <= ' ' || *h == 127) return E_URL;
  if ((n->fd = dial(n->host, port, q->wait)) < 0) return E_REACH; if (q->fd) *q->fd = n->fd;
  if (n->tls) {
    br_ssl_client_init_full(&n->sc, &n->xc, TAs, TAs_NUM); br_ssl_engine_set_buffer(&n->sc.eng, n->iobuf, sizeof n->iobuf, 1);
    k = recall_session(n); br_ssl_client_reset(&n->sc, n->host, k); br_sslio_init(&n->io, &n->sc.eng, rd, &n->fd, wr, &n->fd);
  }
  if (!(o = malloc(strlen(p) + hl + q->bodylen + 700))) return E_ANSWER;
  k = sprintf(o, "%s %s%s HTTP/1.1\r\nHost: %s%s%s\r\nConnection: close\r\nAccept-Encoding: %s\r\n%s", m, *p == '/' ? "" : "/", p, n->host, strcmp(port, n->tls ? "443" : "80") ? ":" : "", strcmp(port, n->tls ? "443" : "80") ? port : "", q->gzip ? "gzip" : "identity", hl ? q->headers : "");
  if (q->bodylen) k += sprintf(o + k, "Content-Length: %d\r\n", q->bodylen); strcpy(o + k, "\r\n"); k += 2; if (q->bodylen) { memcpy(o + k, q->body, q->bodylen); k += q->bodylen; }
  if (n->tls) r = br_sslio_write_all(&n->io, o, k) || br_sslio_flush(&n->io);
  else { int w = 0; for (r = 0; r < k && (w = wr(&n->fd, (unsigned char *)o + r, k - r)) > 0; r += w) ; r = r < k; }
  free(o); if (r) goto tls;
  for (;;) {
    if (n->have >= 16384) return E_ANSWER; if ((r = net_raw(n, n->buf + n->have, 16384 - n->have)) <= 0) goto tls; n->have += r; n->buf[n->have] = 0;
    while ((e = strstr(n->buf, "\r\n\r\n")) && !strncmp(n->buf, "HTTP/1.", 7) && n->buf[9] == '1') { int l = e + 4 - n->buf; memmove(n->buf, e + 4, n->have - l + 1); n->have -= l; }   /* "100 Continue" */
    if (e) break;
  }
  if (n->tls) keep_session(n);
  if (n->have < 12 || strncmp(n->buf, "HTTP/1.", 7)) return E_ANSWER; e[2] = 0; n->at = e + 4 - n->buf; n->code = atoi(n->buf + 9); if (!(n->head = malloc(n->at))) return E_ANSWER; memcpy(n->head, n->buf, n->at - 1); n->head[n->at - 1] = 0;
  if (header(n->head, "Content-Length", v, sizeof v)) n->left = strtoll(v, 0, 10);
  if (header(n->head, "Transfer-Encoding", v, sizeof v) && strstr(v, "hunked")) { n->chunked = 1; n->left = 0; }
  if (!strcmp(m, "HEAD") || n->code == 204 || n->code == 304) n->left = n->chunked = 0;
  header(n->head, "Location", n->loc, sizeof n->loc); return 0;
tls: r = n->tls ? br_ssl_engine_last_error(&n->sc.eng) : 0; if (n->tls && r) { pthread_mutex_lock(&slock); for (k = 0; k < 8; k++) if (!strcmp(sess[k].host, n->host)) sess[k].host[0] = 0; pthread_mutex_unlock(&slock); } return r > 0 && r < 1000 && r != BR_ERR_IO ? r : E_ANSWER;
}
static int join(Net *n) {                                    /* url + Location -> url */
  char t[4096], *p; int k; if ((p = strchr(n->loc, '#'))) *p = 0;
  if (!strncmp(n->loc, "http://", 7) || !strncmp(n->loc, "https://", 8)) { strcpy(n->url, n->loc); return 0; }
  if ((p = strchr(n->url, '?'))) *p = 0; p = strchr(n->url + 8, '/');
  if (n->loc[0] == '/' && n->loc[1] == '/') k = snprintf(t, sizeof t, "%s:%s", n->tls ? "https" : "http", n->loc);
  else if (n->loc[0] == '/') k = snprintf(t, sizeof t, "%.*s%s", p ? (int)(p - n->url) : (int)strlen(n->url), n->url, n->loc);
  else { p = p ? strrchr(n->url, '/') : 0; k = snprintf(t, sizeof t, "%.*s%s%s", p ? (int)(p + 1 - n->url) : (int)strlen(n->url), n->url, p ? "" : "/", n->loc); }
  if (k >= (int)sizeof t) return -1; strcpy(n->url, t); return 0;
}
/* Follows redirects itself. On failure returns 0 and puts the reason into *err; n->url is the final address. */
static Net *net_open(const char *url, const Ask *ask, int *err) {
  Net *n = malloc(sizeof *n); Ask q = *ask; int hop; *err = E_ANSWER; if (!n) return 0; n->fd = -1; n->head = 0; if (strlen(url) >= sizeof n->url) { *err = E_URL; goto bad; } strcpy(n->url, url);
  for (hop = 0; hop < 8; hop++) {
    int was = !strncmp(n->url, "https://", 8); if ((*err = one_request(n, &q))) goto bad;
    if ((n->code == 301 || n->code == 302 || n->code == 303 || n->code == 307 || n->code == 308) && n->loc[0]) {
      if (q.fd) *q.fd = -1; close(n->fd); n->fd = -1; if (join(n) || (was && strncmp(n->url, "https://", 8))) { *err = E_URL; goto bad; }   /* never from a protected address to an open one */
      if (n->code < 307 && q.bodylen) { q.method = "GET"; q.bodylen = 0; } continue;
    }
    return n;
  }
  *err = E_LOOPS;
bad: if (ask->fd) *ask->fd = -1; net_close(n); return 0;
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
  else { k = net_raw(n, to, len); if (k <= 0) { n->bad = 1; return n->left < 0 && !n->chunked && (!n->tls || !br_ssl_engine_last_error(&n->sc.eng)) ? 0 : -1; } }
  if (n->left > 0) n->left -= k; return k;
}
