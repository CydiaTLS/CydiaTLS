/* The server inside the app. It listens on this device only and stops together with the app. */
#include "net.h"
#include "movie.h"
#include "lists.h"
static int hexrange(const char *r, u32 total, u32 *a, u32 *b) {
  char *e; if (strncmp(r, "bytes=", 6) || r[6] < '0' || r[6] > '9') return 0; *a = strtoul(r + 6, &e, 10); if (*e != '-') return 0; *b = e[1] >= '0' && e[1] <= '9' ? strtoul(e + 1, 0, 10) : total - 1; if (*b >= total) *b = total - 1; return *a <= *b ? 1 : -1;
}
static void answer(int fd, int code, const char *type, const char *b, int n) {
  char h[300]; int k = snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", code, code == 200 ? "OK" : "Not Found", type, n);
  const char *p[2] = {h, b}; int l[2] = {k, n}, i, r; for (i = 0; i < 2; i++) while (l[i] > 0) { r = wr(&fd, (const u8 *)p[i], l[i]); if (r <= 0) return; p[i] += r; l[i] -= r; }
}
static void release(Movie *m) { int n; pthread_mutex_lock(&mvlock); n = --m->users; pthread_mutex_unlock(&mvlock); if (!n) movie_free(m); }   /* mv itself counts as a user */
static Movie *movie_for(const char *id) {                    /* the open video, or this one once it is open */
  Movie *m = 0, *o = 0; int me = __sync_add_and_fetch(&ticket, 1), k; pthread_mutex_lock(&mvopen);
  pthread_mutex_lock(&mvlock); if (mv && !strcmp(mv->id, id)) { m = mv; m->users++; } else if (mv && me == ticket) { o = mv; mv = 0; o->old = 1; } pthread_mutex_unlock(&mvlock); if (o) release(o);
  for (k = 0; !m && k < 2 && me == ticket; k++) { if (k) sleep(1); if ((m = movie_open(id, SOURCE))) { m->users = 2; pthread_mutex_lock(&mvlock); mv = m; pthread_mutex_unlock(&mvlock); } }
  pthread_mutex_unlock(&mvopen); return m;
}
static void video(int fd, const char *id, const char *head) {
  char v[64], h[400]; u32 a = 0, b; int r = 0, k; Movie *m = movie_for(id); Reader *d = 0; if (!m) { answer(fd, 404, "text/plain", "", 0); return; }
  b = m->total - 1; if (header(head, "Range", v, sizeof v)) r = hexrange(v, m->total, &a, &b); say("play %s %u-%u of %u", id, a, b, m->total);
  k = r ? snprintf(h, sizeof h, "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes %u-%u/%u\r\n", a, b, m->total) : snprintf(h, sizeof h, "HTTP/1.1 200 OK\r\n");
  k += snprintf(h + k, sizeof h - k, "Content-Type: video/mp4\r\nAccept-Ranges: bytes\r\nContent-Length: %u\r\nConnection: close\r\n\r\n", b - a + 1);
  if (r < 0 || !(d = calloc(1, sizeof *d))) answer(fd, 404, "text/plain", "", 0);
  else {
    d->m = m; d->fd = fd; d->r.sps = m->r.sps; d->r.pps = m->r.pps;
    if (!feed(d, (u8 *)h, k) && strncmp(head, "HEAD", 4)) { r = movie_send(d, a, b); say("play %s %u-%u ended %d; seconds/100: network %ld, recoding %ld, to player %ld; source at %u", id, a, b, r, T[0] / 10000, T[1] / 10000, T[2] / 10000, d->pos); }
    net_close(d->net); free(d->in); free(d->out); free(d);
  }
  release(m);
}
#include <sched.h>
static void modest(void) {                                   /* sound and picture come first: they share the only processor with the recoding */
  struct sched_param p; int pol; if (pthread_getschedparam(pthread_self(), &pol, &p)) return; say("priority %d of %d..%d", p.sched_priority, sched_get_priority_min(pol), sched_get_priority_max(pol));
  p.sched_priority = sched_get_priority_min(pol); pthread_setschedparam(pthread_self(), pol, &p);
}
static void *serve(void *arg) {
  int fd = (int)(long)arg, n = 0, r, cap = 16384, len = 0; char *b = malloc(cap + 1), *e = 0, *p, *q, v[32]; Str s = {0, 0, 0}; struct timeval tv = {20, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); quiet(fd); if (!b) goto out;
  while (!e && n < cap) { if ((r = rd(&fd, (u8 *)b + n, cap - n)) <= 0) goto out; n += r; b[n] = 0; e = strstr(b, "\r\n\r\n"); } if (!e) goto out;
  if (header(b, "Content-Length", v, sizeof v)) len = atoi(v); if (len < 0 || len > 200000) goto out; e += 4;
  if (len > n - (e - b)) { int o = e - b; if (!(p = realloc(b, o + len + 1))) goto out; b = p; e = b + o; while (n < o + len) { if ((r = rd(&fd, (u8 *)b + n, o + len - n)) <= 0) goto out; n += r; } b[n] = 0; }
  if (!(p = strchr(b, ' '))) goto out; while (p[1] == ' ' || (p[1] == '/' && p[2] == '/')) p++; p++; { int l = strcspn(p, " \r\n"); if (l > 3000) goto out; if (!(q = malloc(l + 1))) goto out; memcpy(q, p, l); q[l] = 0; p = q; } say("%.4s %s", b, p);
  /* iOS 1 and 2 use older addresses: /feeds/videos and /feeds/standardfeeds instead of /feeds/api/... */
  if (!strncmp(p, "/feeds/", 7) && strncmp(p, "/feeds/api/", 11)) { if (!(q = malloc(strlen(p) + 5))) { free(p); goto out; } strcpy(q, "/feeds/api/"); strcpy(q + 11, p + 7); free(p); p = q; }
  if ((q = strchr(p, '?'))) *q++ = 0;
  if (!strncmp(p, "/v/", 3) && strlen(p) == 18 && okid(p + 3)) { char id[12]; memcpy(id, p + 3, 11); id[11] = 0; modest(); video(fd, id, b); }
  /* The app wants a device key before anything else. The service behind it is gone; any answer will do, nothing is signed in. */
  else if (strstr(p, "/youtube/accounts/applelogin1")) { static const char k[] = "r2=00000000000000000000000000000000\nhmackr2=00000000000000000000000000000000"; answer(fd, 200, "text/plain", k, sizeof k - 1); }
  else if (strstr(p, "/youtube/accounts/applelogin2")) { static const char k[] = "Auth=00000000000000000000000000000000"; answer(fd, 200, "text/plain", k, sizeof k - 1); }
  else if (!strncmp(p, "/feeds/api/", 11) && strlen(p) < 700 && (*b == 'P' ? strstr(p, "videos/batch") && batch(&s, e) : !strstr(p, "/default/") && lists(&s, p, q)) && s.p) answer(fd, 200, "application/atom+xml; charset=utf-8", s.p, s.n);
  else { say("not known: %s", p); answer(fd, 404, "text/plain", "", 0); }
  free(p);
out:
  free(s.p); free(b); close(fd); return 0;
}
static void *listener(void *arg) {
  int l = (int)(long)arg, c; pthread_attr_t at; pthread_t t; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED); pthread_attr_setstacksize(&at, 256 * 1024);
  for (;;) { if ((c = accept(l, 0, 0)) < 0) { if (errno != EINTR) sleep(1); continue; } if (pthread_create(&t, &at, serve, (void *)(long)c)) close(c); }
  return 0;
}
static int server_start(int want) {                          /* returns the port, 0 if it failed */
  struct sockaddr_in a; int l = socket(AF_INET, SOCK_STREAM, 0), one = 1, i; pthread_t t; if (l < 0) return 0; setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  for (i = 0; i < 20; i++) { memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(want + i); if (!bind(l, (struct sockaddr *)&a, sizeof a) && !listen(l, 16)) { port = want + i; if (pthread_create(&t, 0, listener, (void *)(long)l)) return 0; pthread_create(&t, 0, early, 0); return port; } }
  close(l); return 0;
}
