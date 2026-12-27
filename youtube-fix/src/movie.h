#define SOURCE "http://tuberepair.uptimetrackers.com"
/* Plays a YouTube MP4 on phones that only know Baseline video. The file is recoded while it is being played.
 * The sizes of the recoded pictures are not known in advance, but an MP4 index must come first. So every picture gets a slot of a
 * size computed from the original one, and the unused rest of the slot is filled with a filler unit, which decoders skip. */
#include "recode.h"
#define MAXTRK 4
typedef struct { u32 src, dst; int first, n, trk; } Chunk;
typedef struct { u8 *sz, *co, *sc; int n, uniform, nco, co64, nsc, video; } Track;    /* pointers into the index */
typedef struct {
  char id[12], url[4096]; u8 *head; u32 headlen, total; Track t[MAXTRK]; int nt, recode, lensize; Chunk *c; int nc;
  u32 *vsz; Net *net; u32 pos, pad; u8 *keep; u32 kept, kfrom; Recoder r;
  pthread_mutex_t lock; int users; volatile int old;       /* lock: net (the first download, waiting for a reader), url, keep */
} Movie;
/* The player reads the file over several connections at once. Each one has its own download and recoder. */
typedef struct { Movie *m; int fd; Net *net; u32 pos; char url[4096]; u8 *in, *out; int incap, outcap; Recoder r; } Reader;
#ifdef LOG
static long T[3]; static long now(void) { struct timeval t; gettimeofday(&t, 0); return t.tv_sec % 100000 * 1000000 + t.tv_usec; }
#define TIME(i, x) ({ long _a = now(); __typeof__(x) _r = (x); T[i] += now() - _a; _r; })
#else
#define TIME(i, x) (x)
#endif
static Movie *mv; static pthread_mutex_t mvlock = PTHREAD_MUTEX_INITIALIZER, mvopen = PTHREAD_MUTEX_INITIALIZER; static volatile int ticket;

static u32 r32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void w32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static u32 insize(Track *t, int i) { return t->uniform ? t->uniform : r32(t->sz + 4 * i); }   /* before the index is rewritten */
static u32 slot(Movie *m, u32 n) { return n + n / 4 + m->pad; }   /* measured on 27000 pictures: they grow by at most this much */

static int avcc(Movie *m, u8 *p, u8 *e) {                   /* decoder settings: relabel as Baseline */
  int k, n, i, prof = 0, cab = 0; u8 *q; if (e - p < 8) return -1; m->lensize = (p[4] & 3) + 1; q = p + 6;
  for (k = p[5] & 31, i = 0; i < k; i++) { if (e - q < 2) return -1; n = q[0] << 8 | q[1]; q += 2; if (n < 4 || e - q < n) return -1; if ((prof = read_sps(&m->r, q, n)) < 0) return -1; q += n; }
  if (e - q < 1) return -1; for (k = *q++, i = 0; i < k; i++) { if (e - q < 2) return -1; n = q[0] << 8 | q[1]; q += 2; if (n < 2 || e - q < n) return -1; if ((cab = read_pps(&m->r, q, n)) < 0) return -1; q += n; }
  if (prof == 66 && !cab) return 0;                         /* already playable */
  m->recode = 1; p[1] = 66; p[2] = 0xc0; p[4] |= 3; q = p + 6;
  for (k = p[5] & 31; k--; q += n) { n = q[0] << 8 | q[1]; q += 2; fix_sps(q); }
  for (k = *q++; k--; q += n) { n = q[0] << 8 | q[1]; q += 2; if (fix_pps(q, n)) return -1; }
  return 0;
}
static int walk(Movie *m, u8 *p, u8 *e, int depth) {        /* boxes of the index */
  while (e - p >= 8) {
    u32 n = r32(p), ty = r32(p + 4); u8 *b = p + 8, *z = p + n; Track *t = m->nt ? &m->t[m->nt - 1] : 0; if (n < 8 || n > (u32)(e - p)) return -1;
#define T(a, b, c, d) ((u32)(a) << 24 | (b) << 16 | (c) << 8 | (d))
    if (ty == T('t','r','a','k')) { if (m->nt == MAXTRK) return -1; m->nt++; }
    if (ty == T('t','r','a','k') || ty == T('m','d','i','a') || ty == T('m','i','n','f') || ty == T('s','t','b','l')) { if (depth > 6 || walk(m, b, z, depth + 1)) return -1; }
    else if (t && ty == T('h','d','l','r') && n >= 24 && r32(b + 8) == T('v','i','d','e')) t->video = 1;
    else if (t && ty == T('s','t','s','z') && n >= 20) { t->uniform = r32(b + 4); t->n = r32(b + 8); t->sz = b + 12; if (t->n < 0 || (!t->uniform && (u32)t->n > (n - 20) / 4)) return -1; }
    else if (t && ty == T('s','t','s','c') && n >= 16) { t->nsc = r32(b + 4); t->sc = b + 8; if (t->nsc < 0 || (u32)t->nsc > (n - 16) / 12) return -1; }
    else if (t && (ty == T('s','t','c','o') || ty == T('c','o','6','4')) && n >= 16) { t->co64 = ty == T('c','o','6','4'); t->nco = r32(b + 4); t->co = b + 8; if (t->nco < 0 || (u32)t->nco > (n - 16) / (t->co64 ? 8 : 4)) return -1; }
    else if (t && t->video && ty == T('s','t','s','d') && n >= 16 + 86) { u8 *a = b + 8 + 86; while (z - a >= 8 && r32(a) >= 8 && r32(a) <= (u32)(z - a)) { if (r32(a + 4) == T('a','v','c','C')) { if (avcc(m, a + 8, a + r32(a))) return -1; break; } a += r32(a); } }
    p = z;
  }
  return 0;
}
static int layout(Movie *m) {                               /* list of chunks in file order and their new places */
  int i, k, j, total = 0, at[MAXTRK] = {0}; u32 dst; for (i = 0; i < m->nt; i++) { if (!m->t[i].sz || !m->t[i].co || !m->t[i].sc) return -1; total += m->t[i].nco; if (m->t[i].video && m->recode && m->t[i].uniform) return -1; }
  if (!total || total > 400000 || !(m->c = malloc(total * sizeof *m->c))) return -1;
  int samp[MAXTRK] = {0}, sc[MAXTRK] = {0};
  for (m->nc = 0; m->nc < total; m->nc++) {                 /* merge the tracks by position */
    u32 best = ~0u, v; for (i = 0, k = -1; i < m->nt; i++) if (at[i] < m->t[i].nco) { Track *t = &m->t[i]; v = r32(t->co + (t->co64 ? 8 * at[i] + 4 : 4 * at[i])); if (k < 0 || v < best) { best = v; k = i; } }
    Track *t = &m->t[k]; Chunk *c = &m->c[m->nc]; while (sc[k] + 1 < t->nsc && r32(t->sc + 12 * (sc[k] + 1)) <= (u32)at[k] + 1) sc[k]++;
    c->src = best; c->trk = k; c->first = samp[k]; c->n = t->nsc ? r32(t->sc + 12 * sc[k] + 4) : 0; if (c->n < 0 || c->n > t->n - c->first) c->n = t->n - c->first; samp[k] += c->n; at[k]++;
  }
  dst = m->headlen; memset(at, 0, sizeof at);
  for (i = 0; i < m->nc; i++) { Chunk *c = &m->c[i]; Track *t = &m->t[c->trk]; int s = t->video && m->recode; u8 *o = t->co + (t->co64 ? 8 * at[c->trk] + 4 : 4 * at[c->trk]); at[c->trk]++;
    c->dst = dst; w32(o, dst); for (j = 0; j < c->n; j++) { u32 n = insize(t, c->first + j); if (n > 4000000 || dst > 1900000000u) return -1; dst += s ? slot(m, n) : n; } }
  if (m->recode) for (i = 0; i < m->nt; i++) if (m->t[i].video) { if (m->vsz || !(m->vsz = malloc(4 * m->t[i].n + 4))) return -1; for (j = 0; j < m->t[i].n; j++) { m->vsz[j] = r32(m->t[i].sz + 4 * j); w32(m->t[i].sz + 4 * j, slot(m, m->vsz[j])); } }
  m->total = dst; w32(m->head + m->headlen - 8, dst - m->headlen + 8); return 0;
}
static u32 outsize(Movie *m, Chunk *c, int j) { return insize(&m->t[c->trk], c->first + j); }
static u32 srcsize(Movie *m, Chunk *c, int j) { return m->t[c->trk].video && m->recode ? m->vsz[c->first + j] : outsize(m, c, j); }

static void movie_free(Movie *m) { if (m) { net_close(m->net); free(m->head); free(m->c); free(m->vsz); free(m->keep); pthread_mutex_destroy(&m->lock); free(m); } }
static Movie *movie_open(const char *id, const char *source) {
  Movie *m = calloc(1, sizeof *m); u8 h[16]; int hop; u32 n; if (!m) return 0; pthread_mutex_init(&m->lock, 0); strcpy(m->id, id); snprintf(m->url, sizeof m->url, "%s/getvideo/%s", source, id);
  for (hop = 0; hop < 6; hop++) {
    if (!(m->net = net_wait(m->url))) goto bad; say("%s -> %d", m->net->host, m->net->code);
    if (m->net->code / 100 == 3 && !strncmp(m->net->loc, "http", 4)) { strcpy(m->url, m->net->loc); net_close(m->net); m->net = 0; continue; }
    if (m->net->code != 200) goto bad; break;
  }
  if (hop == 6) goto bad;
  for (;;) {                                                /* top-level boxes up to the media data */
    u32 at = m->headlen; if (net_full(m->net, h, 8)) goto bad; n = r32(h); m->pos += 8;
    if (!memcmp(h + 4, "mdat", 4)) { u8 *q = realloc(m->head, at + 8); if (!q || !m->nt) goto bad; m->head = q; memcpy(q + at, "\0\0\0\0mdat", 8); m->headlen += 8; if (n == 1) { if (net_full(m->net, h, 8)) goto bad; m->pos += 8; } break; }
    if (n < 8 || n > 12000000) goto bad;
    if (memcmp(h + 4, "ftyp", 4) && memcmp(h + 4, "moov", 4)) { u8 skip[512]; n -= 8; m->pos += n; while (n) { u32 k = n > 512 ? 512 : n; if (net_full(m->net, skip, k)) goto bad; n -= k; } continue; }
    u8 *q = realloc(m->head, at + n); if (!q) goto bad; m->head = q; memcpy(q + at, h, 8); if (net_full(m->net, q + at + 8, n - 8)) goto bad; m->pos += n - 8; m->headlen += n;
    if (!memcmp(h + 4, "moov", 4) && (m->nt || walk(m, q + at + 8, q + at + n, 0))) { say("index not usable"); goto bad; }
  }
  /* The buffer may have moved when the mdat header was added: find the tracks again. Settings already relabelled read as Baseline. */
  { int rec = m->recode, i = 1; u32 a = 0; Pps pps = m->r.pps; Sps sps = m->r.sps; int ls = m->lensize; memset(m->t, 0, sizeof m->t); m->nt = 0;
    for (i = 0; a + 8 < m->headlen - 8; a += r32(m->head + a)) if (!memcmp(m->head + a + 4, "moov", 4)) i = walk(m, m->head + a + 8, m->head + a + r32(m->head + a), 0);
    if (i) goto bad; m->recode = rec; m->r.pps = pps; m->r.sps = sps; m->lensize = ls; }
  m->pad = 200 + m->r.sps.mbw * m->r.sps.mbh; if (layout(m)) { say("layout failed"); goto bad; }
  say("%s: %s, %d chunks, %u bytes", id, m->recode ? "recode" : "as is", m->nc, m->total); return m;
bad: movie_free(m); return 0;
}
static int source_at(Reader *d, u32 pos) {                  /* continue the open download if possible */
  Movie *m = d->m; int hop, c, fresh = 0;
  if (!d->net) { pthread_mutex_lock(&m->lock); strcpy(d->url, m->url); if (m->net && pos >= m->pos && pos - m->pos < 150000) { d->net = m->net; d->pos = m->pos; m->net = 0; } pthread_mutex_unlock(&m->lock); }
  if (d->net && !d->net->bad && pos >= d->pos && pos - d->pos < 150000) { while (d->pos < pos) { u8 t[1024]; int k = pos - d->pos > sizeof t ? sizeof t : pos - d->pos; if (net_full(d->net, t, k)) goto again; d->pos += k; } return 0; }
again:
  for (hop = 0; hop < 8; hop++) {                           /* Google may move the file to another machine at any time */
    net_close(d->net); say("source from %u", pos); if (!(d->net = net_get(d->url, pos))) return -1; c = d->net->code;
    if (c / 100 == 3 && !strncmp(d->net->loc, "http", 4)) { strcpy(d->url, d->net->loc); continue; }
    if (c == 206 || (c == 200 && !pos)) { d->pos = pos; pthread_mutex_lock(&m->lock); strcpy(m->url, d->url); pthread_mutex_unlock(&m->lock); return 0; }
    say("source answered %d", c); if (fresh++) break;       /* the link has expired: ask for a new one */
    snprintf(d->url, sizeof d->url, "%s/getvideo/%s", SOURCE, m->id);
  }
  net_close(d->net); d->net = 0; return -1;
}
#define KEEP (192 * 1024)
/* The player reads the beginning several times before it starts, so the first part stays in memory. */
static int source_read(Reader *d, u32 src, u32 n) {
  Movie *m = d->m; int hit; pthread_mutex_lock(&m->lock); hit = m->keep && src >= m->kfrom && src + n <= m->kfrom + m->kept; if (hit) memcpy(d->in, m->keep + (src - m->kfrom), n); pthread_mutex_unlock(&m->lock); if (hit) return 0;
  if (source_at(d, src) || net_full(d->net, d->in, n)) return -1; d->pos += n;
  pthread_mutex_lock(&m->lock); if (!m->keep && src == m->c[0].src && (m->keep = malloc(KEEP))) m->kfrom = src;
  if (m->keep && src == m->kfrom + m->kept && m->kept + n <= KEEP) { memcpy(m->keep + m->kept, d->in, n); m->kept += n; } pthread_mutex_unlock(&m->lock);
  return 0;
}
static int sample(Reader *d, u32 n) {                       /* d->in -> d->out, exactly slot(m, n) bytes */
  Movie *m = d->m; u32 cap = slot(m, n), i = 0, o = 0; int k, hold;
  while (i + m->lensize <= n) {
    u32 l = 0; for (k = 0; k < m->lensize; k++) l = l << 8 | d->in[i++]; if (!l || l > n - i) break;
    for (hold = 0; hold < 2; hold++) if ((k = cap - 10 - o > 0 ? rc_nal(&d->r, d->in + i, l, d->out + o + 4, cap - 10 - o, hold) : -1) >= 0) break;
    if (hold && k >= 0) say("picture repeated"); if (k < 0) say("picture lost, type %d size %u", d->in[i] & 31, l);
    if (k > 0) { w32(d->out + o, k); o += k + 4; } i += l;
  }
  w32(d->out + o, cap - o - 4); d->out[o + 4] = 12; memset(d->out + o + 5, 255, cap - o - 6); d->out[cap - 1] = 128; return 0;
}
/* Writes to the player; waits as long as it pauses, but gives up when another video has been opened. */
static int feed(Reader *d, const u8 *p, u32 n) {
  int fd = d->fd;
  while (n) {
    fd_set w; struct timeval tv = {1, 0}; FD_ZERO(&w); FD_SET(fd, &w); int r = select(fd + 1, 0, &w, 0, &tv); if (d->m->old) return -1; if (r < 0 && errno != EINTR) return -1; if (r <= 0) continue;
    r = wr(&fd, p, n > 16384 ? 16384 : n); if (r <= 0) { if (errno == EAGAIN) continue; return -1; } p += r; n -= r;
  }
  return 0;
}
static int gone(int fd) { char c; fd_set s; struct timeval tv = {0, 0}; FD_ZERO(&s); FD_SET(fd, &s); return select(fd + 1, &s, 0, 0, &tv) == 1 && recv(fd, &c, 1, MSG_PEEK) <= 0; }
static int movie_send(Reader *d, u32 a, u32 b) {            /* bytes a..b of the recoded file */
  Movie *m = d->m;
  int lo = 0, hi = m->nc - 1, j, tries = 0;
  if (a < m->headlen) { u32 e = b < m->headlen ? b + 1 : m->headlen; if (feed(d, m->head + a, e - a)) return -1; a = e; } if (a > b) return 0;
  while (lo < hi) { int k = (lo + hi + 1) / 2; if (m->c[k].dst <= a) lo = k; else hi = k - 1; }
  for (; lo < m->nc && a <= b; lo++) { Chunk *c = &m->c[lo]; u32 src = c->src, dst = c->dst; int rec = m->recode && m->t[c->trk].video;
    for (j = 0; j < c->n && a <= b; j++) {
      u32 n = srcsize(m, c, j), z = outsize(m, c, j); if (dst + z <= a) { src += n; dst += z; continue; }
      if (n > (u32)d->incap) { u8 *q = realloc(d->in, n + 4096); if (!q) return -1; d->in = q; d->incap = n + 4096; }
      if (rec && z > (u32)d->outcap) { u8 *q = realloc(d->out, z + 4096); if (!q) return -1; d->out = q; d->outcap = z + 4096; }
retry: if (m->old || gone(d->fd)) return -1;
      if (TIME(0, source_read(d, src, n))) { if (d->net) d->net->bad = 1; if (++tries > 30) return -1; sleep(1); goto retry; } tries = 0;
      if (rec) TIME(1, sample(d, n));
      u32 from = a - dst, len = z - from; if (len > b - a + 1) len = b - a + 1; if (TIME(2, feed(d, (rec ? d->out : d->in) + from, len))) return -1;
      a += len; src += n; dst += z;
#ifdef LOG
      { static long last; if ((u32)(now() - last) > 4000000u) { last = now(); say("at sample %d of track %d, source %u: network %ld, recoding %ld, to player %ld (seconds/100)", c->first + j, c->trk, src, T[0] / 10000, T[1] / 10000, T[2] / 10000); } }
#endif
    } }
  return a > b ? 0 : -1;
}
