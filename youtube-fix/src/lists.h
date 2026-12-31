/* Lists, search, video details and comments in the form the old YouTube app expects.
 * The TubeRepair server supplies the data; its XML is often broken, so only the values are taken and the pages are written anew. */
static char lang[3] = "en"; static int port;                 /* set by the hook */
typedef struct { char *p; int n, cap; } Str;
static void add(Str *s, const char *p, int n) { if (s->n + n + 1 > s->cap) { int c = (s->n + n) * 2 + 4096; char *q = realloc(s->p, c); if (!q) return; s->p = q; s->cap = c; } memcpy(s->p + s->n, p, n); s->n += n; s->p[s->n] = 0; }
static void put(Str *s, const char *f, ...) { char b[1024]; va_list a; va_start(a, f); int k = vsnprintf(b, sizeof b, f, a); va_end(a); add(s, b, k < (int)sizeof b ? k : (int)sizeof b - 1); }
static void text(Str *s, const char *p) {                    /* escaped once: known entities stay, loose & < > " ' are escaped */
  for (; *p; p++) {
    unsigned char c = *p; int k = 1;
    if (c == '&') { static const char *const known[] = {"&amp;", "&lt;", "&gt;", "&quot;", "&apos;", 0}; const char *const *e; for (e = known; *e && strncmp(p, *e, strlen(*e)); e++) ;
      if (!*e && p[1] == '#') { k = 2; while ((p[k] >= '0' && p[k] <= '9') || (p[2] == 'x' && ((p[k] | 32) >= 'a' && (p[k] | 32) <= 'x'))) k++; if (p[k] != ';' || k < 3 || k > 9) k = 0; } else if (!*e) k = 0;
      if (k) add(s, p, 1); else add(s, "&amp;", 5); }
    else if (c == '<') add(s, "&lt;", 4); else if (c == '>') add(s, "&gt;", 4); else if (c == '"') add(s, "&quot;", 6); else if (c == '\'') add(s, "&#39;", 5);
    else if (c >= 32 || c == '\n' || c == '\t') add(s, p, 1);
  }
}
typedef struct { char id[12], title[256], who[96], uid[40], date[32], text[500], sec[8], views[16]; int up, down; } Item;
static Item known[120]; static int nknown; static pthread_mutex_t klock = PTHREAD_MUTEX_INITIALIZER;   /* videos seen lately */

static void remember(const Item *q) { int i; pthread_mutex_lock(&klock); for (i = 0; i < 120 && strcmp(known[i].id, q->id); i++) ; known[i < 120 ? i : nknown++ % 120] = *q; pthread_mutex_unlock(&klock); }
static const char *seek(const char *p, const char *e, const char *s) { int l = strlen(s); for (; p + l <= e; p++) if (*p == *s && !memcmp(p, s, l)) return p; return 0; }
static int grab(const char *p, const char *e, const char *from, char stop, char *out, int cap) {   /* text after `from` up to `stop` */
  int i = 0; out[0] = 0; if (!(p = seek(p, e, from))) return 0; p += strlen(from);
  if (from[0] == '<' && from[strlen(from) - 1] != '>') { while (p < e && *p != '>') p++; p++; }
  while (p < e && (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r')) p++;
  while (p < e && *p != stop && i < cap - 1) out[i++] = *p++; if (p < e && *p != stop) while (i && (out[i] & 0xc0) == 0x80) i--; out[i] = 0; return i;
}
static int okid(const char *p) { int i; for (i = 0; i < 11; i++) if (!((p[i] | 32) >= 'a' && (p[i] | 32) <= 'z') && !(p[i] >= '0' && p[i] <= '9') && p[i] != '-' && p[i] != '_') return 0; return 1; }
static int parse(const char *b, Item *v, int max) {
  int n = 0, i; char t[16]; const char *p = b, *end = b + strlen(b), *e;
  while (n < max && (p = seek(p, end, "<entry")) && (e = seek(p, end, "</entry>"))) {
    Item *q = &v[n]; memset(q, 0, sizeof *q);
    if (grab(p, e, "/getvideo/", '"', q->id, 12) == 11 && okid(q->id)) {
      for (i = 0; i < n && strcmp(v[i].id, q->id); i++) ;
      if (i == n) {
        const char *a = seek(p, e, "<author"); grab(p, e, "<title", '<', q->title, sizeof q->title); if (a) grab(a, e, "<name>", '<', q->who, sizeof q->who); grab(p, e, "<yt:userId>", '<', q->uid, sizeof q->uid);
        grab(p, e, "<published>", '<', q->date, sizeof q->date); grab(p, e, "<media:description", '<', q->text, sizeof q->text); if (!grab(p, e, "yt:duration seconds=\"", '"', q->sec, 8)) grab(p, e, "yt:duration seconds='", '\'', q->sec, 8);
        if (!grab(p, e, "viewCount=\"", '"', q->views, 16)) grab(p, e, "viewCount='", '\'', q->views, 16); if (grab(p, e, "numLikes='", '\'', t, 16)) q->up = atoi(t); if (grab(p, e, "numDislikes='", '\'', t, 16)) q->down = atoi(t);
        for (i = strlen(q->who); i && q->who[i - 1] == ' '; ) q->who[--i] = 0; n++;
        remember(q);
      } }
    p = e;
  }
  return n;
}
static int lists(Str *s, const char *path, const char *q); static volatile int got;   /* the source's last answer, 0: none */
static int load(const char *path, Item *v, int max) { char u[1500], *b; int n = 0, code; if (snprintf(u, sizeof u, SOURCE "%s", path) >= (int)sizeof u) return 0; b = page(u, &code); got = code; if (b) n = parse(b, v, max); say("%s -> %d, %d videos", path, code, n); free(b); return n; }
/* The last good copy of every list is kept on the phone. A list of the last 10 minutes opens at once; an older one is shown when the
 * network does not answer, so a tab is not left empty. */
#ifndef STORE
#define STORE "/var/mobile/Library/Caches/YouTubeFix"
#endif
#define MARK 0x59540002
static int stored(const char *path, Item *v, int max, int *age) {
  char f[100]; u32 h = 5381; const char *c; int fd, k[2], n = 0; struct stat st; for (c = path; *c; c++) h = h * 33 ^ (u8)*c; snprintf(f, sizeof f, STORE "/%08x", h);
  if ((fd = open(f, O_RDONLY)) < 0) return 0; if (!fstat(fd, &st) && read(fd, k, 8) == 8 && k[0] == MARK && k[1] > 0 && k[1] <= max && read(fd, v, k[1] * sizeof *v) == (ssize_t)(k[1] * sizeof *v)) { n = k[1]; for (k[0] = 0; k[0] < n; k[0]++) remember(&v[k[0]]); *age = time(0) - st.st_mtime; if (*age < 0) *age = 1 << 30; } close(fd); return n;
}
static void store(const char *path, const Item *v, int n) {
  char f[100], t[110]; u32 h = 5381; const char *c; int fd, k[2] = {MARK, n}, ok; for (c = path; *c; c++) h = h * 33 ^ (u8)*c; mkdir(STORE, 0755); snprintf(f, sizeof f, STORE "/%08x", h); snprintf(t, sizeof t, "%s.%lx", f, (long)pthread_self());
  if ((fd = open(t, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) return; ok = write(fd, k, 8) == 8 && write(fd, v, n * sizeof *v) == (ssize_t)(n * sizeof *v); close(fd); if (ok) rename(t, f); else unlink(t);
}
static int list(const char *path, Item *v, int max, int fixed) {   /* fixed: one of the app's own lists, never really empty */
  static time_t nonet; int n, age = 0, have, tries = 0; time_t t = time(0); have = stored(path, v, max, &age); if (have && age < 600) { say("%s: stored %d s ago", path, age); return have; }
  do {
    if ((n = load(path, v, max)) > 0) { store(path, v, n); return n; }
    if (got && !fixed && ++tries > 2) return 0; sleep(1);
  } while (time(0) - t < (have ? 6 : 20) && (got || time(0) - nonet > 10));
  if (!got) nonet = time(0);
  if ((n = stored(path, v, max, &age))) say("%s: old copy", path); return n;
}
static void offline_if_so(void) { if (!got) offline(); }
static void *early(void *a) {                               /* the first two tabs are fetched before they are opened */
  static const char *const f[] = {"most_viewed", "recently_featured"}; int i; sleep(4);
  for (i = 0; i < 2; i++) { Str s = {0, 0, 0}; char p[64]; snprintf(p, sizeof p, "/feeds/api/standardfeeds/%s", f[i]); lists(&s, p, i ? "start-index=1&max-results=25" : "start-index=1&max-results=25&time=today"); free(s.p); } return 0;
}
static int recall(const char *id, Item *v) { int i, r = 0; pthread_mutex_lock(&klock); for (i = 0; i < 120; i++) if (!strcmp(known[i].id, id)) { *v = known[i]; r = 1; } pthread_mutex_unlock(&klock); return r; }
static int one(const char *id, Item *v) {                    /* the source has no page for one video: it is found through search */
  char p[120]; Item *t; if (recall(id, v)) return 1; if (!(t = malloc(12 * sizeof *t))) return 0;
  snprintf(p, sizeof p, "/feeds/api/videos?q=%s&max-results=10&v=2", id); list(p, t, 12, 0); free(t); return recall(id, v);
}
#define NS "xmlns='http://www.w3.org/2005/Atom' xmlns:gd='http://schemas.google.com/g/2005' xmlns:openSearch='http://a9.com/-/spec/opensearch/1.1/' xmlns:yt='http://gdata.youtube.com/schemas/2007' xmlns:media='http://search.yahoo.com/mrss/' xmlns:batch='http://schemas.google.com/gdata/batch'"
static void show(Str *s, Item *i, const char *ns, int batch) {
  const char *d = i->date[0] ? i->date : "2026-01-01T00:00:00.000Z", *v = i->id; int n = i->up + i->down, k;
  if (!i->sec[0]) strcpy(i->sec, "0"); if (!i->views[0]) strcpy(i->views, "0");
  put(s, "<entry %s><id>http://gdata.youtube.com/feeds/api/videos/%s</id><published>%s</published><updated>%s</updated><category scheme='http://schemas.google.com/g/2005#kind' term='http://gdata.youtube.com/schemas/2007#video'/><title type='text'>", ns, v, d, d);
  text(s, i->title); put(s, "</title><content type='text'>"); text(s, i->text);
  put(s, "</content><link rel='alternate' type='text/html' href='http://www.youtube.com/watch?v=%s'/><link rel='self' type='application/atom+xml' href='http://gdata.youtube.com/feeds/api/videos/%s'/><author><name>", v, v); text(s, i->who);
  put(s, "</name><uri>http://gdata.youtube.com/feeds/api/users/%s</uri></author><media:group><media:title type='plain'>", i->uid); text(s, i->title); put(s, "</media:title><media:description type='plain'>"); text(s, i->text);
  put(s, "</media:description><media:keywords></media:keywords><yt:duration seconds='%s'/><yt:videoid>%s</yt:videoid><media:category label='People' scheme='http://gdata.youtube.com/schemas/2007/categories.cat'>People</media:category><media:credit role='uploader' scheme='urn:youtube'>", i->sec, v); text(s, i->who); put(s, "</media:credit>");
  for (k = 2; k < 4; k++) put(s, "<media:content url='http://127.0.0.1:%d/v/%s.mp4' type='video/mp4' medium='video' expression='full' duration='%s' yt:format='%d'/>", port, v, i->sec, k);
  put(s, "<media:player url='http://www.youtube.com/watch?v=%s'/><media:thumbnail url='http://i.ytimg.com/vi/%s/default.jpg' height='90' width='120' time='00:00:00'/></media:group><yt:statistics viewCount='%s' favoriteCount='0'/>", v, v, i->views);
  if (n > 0) { int a = i->up, m = n, r; while (m > 4000000) { m /= 2; a /= 2; } r = 100 + 400 * a / m; put(s, "<gd:rating min='1' max='5' numRaters='%d' average='%d.%02d'/>", n, r / 100, r % 100); }
  put(s, "<gd:comments><gd:feedLink href='http://127.0.0.1:%d/feeds/api/videos/%s/comments' countHint='20'/></gd:comments>%s</entry>", port, v, batch ? "<batch:status code='200' reason='Success'/><batch:operation type='query'/>" : "");
}
#define XML "<?xml version='1.0' encoding='UTF-8'?>"
static void feed_page(Str *s, Item *v, int n, int first, int batch) {
  int i; put(s, XML "<feed " NS "><id>http://gdata.youtube.com/feeds</id><title>YouTube</title>");
  if (!batch) put(s, "<openSearch:totalResults>%d</openSearch:totalResults><openSearch:startIndex>%d</openSearch:startIndex><openSearch:itemsPerPage>%d</openSearch:itemsPerPage>", first + n - 1 + (n > 4 ? 500 : 0), first, n);
  for (i = 0; i < n; i++) show(s, &v[i], "", batch); put(s, "</feed>");
}
static void comments(Str *s, const char *id) {
  char u[200], *b, who[96], date[32], *msg = malloc(2000); int n = 0; const char *p, *e, *end; snprintf(u, sizeof u, SOURCE "/feeds/api/videos/%s/comments?v=2", id); b = page(u, 0);
  put(s, XML "<feed " NS "><title>Comments</title>");
  if (b && msg) for (p = b, end = b + strlen(b); n < 20 && (p = seek(p, end, "<entry")) && (e = seek(p, end, "</entry>")); p = e, n++) {
    grab(p, e, "<content", '<', msg, 2000); grab(p, e, "<name>", '<', who, sizeof who); grab(p, e, "<published>", '<', date, sizeof date);
    put(s, "<entry><id>http://gdata.youtube.com/feeds/api/videos/%s/comments/%d</id><published>%s</published><title type='text'>Comment</title><content type='text'>", id, n, date[0] ? date : "2026-01-01T00:00:00.000Z"); text(s, msg);
    put(s, "</content><author><name>"); text(s, who); put(s, "</name></author></entry>"); }
  put(s, "</feed>"); free(b); free(msg);
}
static int param(const char *q, const char *name, char *out, int cap) {   /* still percent-encoded, as it is passed on */
  int l = strlen(name), i = 0; out[0] = 0;
  while (q && *q) { if (!strncmp(q, name, l) && q[l] == '=') { for (q += l + 1; *q && *q != '&' && i < cap - 1; q++) if (*q > 32 && *q < 127 && *q != '"' && *q != '<') out[i++] = *q; out[i] = 0; return i; } if ((q = strchr(q, '&'))) q++; }
  return 0;
}
#include "region.h"
/* Several lists at the same time, one after the other in v; n[i] is the length of each. */
typedef struct { char p[1100]; Item *v; int max, fixed, n; } Part;
static void *get_part(void *a) { Part *q = a; q->n = list(q->p, q->v, q->max, q->fixed); return 0; }
static void get_all(Part *q, int k) { pthread_t t[3]; char on[3] = {0}; pthread_attr_t at; int i; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 256 * 1024); for (i = 1; i < k; i++) on[i] = !pthread_create(&t[i], &at, get_part, &q[i]); get_part(&q[0]); for (i = 1; i < k; i++) if (on[i]) pthread_join(t[i], 0); else get_part(&q[i]); pthread_attr_destroy(&at); }
/* Pages that YouTube no longer has (Featured, Most Viewed...) are made from popular search results. */
static int lists(Str *s, const char *path, const char *q) {
  int tab = -1, first, max, n; char w[600], o[24], t[24], num[12], p[900]; const char *r = path + 11, *x; Item *v;
  param(q, "start-index", num, sizeof num); first = atoi(num); if (first < 1) first = 1; param(q, "max-results", num, sizeof num); max = atoi(num); if (max < 1) max = 20; if (max > 50) max = 50;
  if (!param(q, "q", w, sizeof w)) param(q, "vq", w, sizeof w); param(q, "orderby", o, sizeof o); param(q, "time", t, sizeof t);
  if (!strncmp(r, "standardfeeds/", 14)) {
    const char *week = "this_week"; if (!(x = strrchr(r, '/'))) return 0; x++;
    tab = !strncmp(x, "recently", 8) ? 0 : !strncmp(x, "top", 3) ? 2 : 1; if (tab == 2 && !t[0]) strcpy(t, "this_month"); strcpy(o, tab == 1 || !only_one(1) ? "viewCount" : "relevance");
    if (!t[0]) strcpy(t, week);
  } else if (!strcmp(r, "videos") || !strcmp(r, "videos/")) { if (!q) return 0; if (!w[0]) { tab = 1; strcpy(o, "published"); strcpy(t, "today"); } }
  else if (!strncmp(r, "videos/", 7) && okid(r + 7) && !r[18]) { Item i; if (!one(r + 7, &i)) return 0; put(s, XML); show(s, &i, NS, 0); return 1; }
  else if (!strncmp(r, "videos/", 7) && okid(r + 7) && !strncmp(r + 18, "/comments", 9)) { char id[12]; memcpy(id, r + 7, 11); id[11] = 0; comments(s, id); return 1; }
  else if (!strncmp(r, "users/", 6) && (x = strchr(r + 6, '/')) && !strncmp(x, "/uploads", 8)) {
    char who[96], uid[96]; int i, k = 0; const char *c; for (c = r + 6; c < x && k < 95; c++) if (*c == '%' && c[1] && c[2]) { char h[3] = {c[1], c[2], 0}; who[k++] = strtol(h, 0, 16); c += 2; } else who[k++] = *c; who[k] = 0;
    snprintf(uid, sizeof uid, "%.*s", (int)(x - r - 6), r + 6); pthread_mutex_lock(&klock); for (i = 0; i < 120; i++) if (known[i].uid[0] && !strcmp(known[i].who, who)) { strcpy(uid, known[i].uid); break; } pthread_mutex_unlock(&klock);
    snprintf(p, sizeof p, "/feeds/api/users/%s/uploads?v=2", uid); goto get; }
  else { snprintf(p, sizeof p, "%s?%s", path, q ? q : ""); goto get; }
  if (!strcmp(t, "all_time")) t[0] = 0; {
    Part *z = calloc(3, sizeof *z); const char *a = tab < 0 ? w : region_words(tab), *b; int k = 0, i; if (!z || !(v = malloc(150 * sizeof *v))) { free(z); return 0; }
    for (; k < 3 && a; k++) {
      char one_[604]; if (tab < 0) { if (k == 1) break; snprintf(one_, sizeof one_, "%s", a); } else { b = strchr(a, '|'); enc(a, b ? b - a : 999, one_, sizeof one_); a = b ? b + 1 : 0; }
      snprintf(z[k].p, sizeof z[k].p, "/feeds/api/videos?q=%s&start-index=%d&max-results=%d&v=2%s%s%s%s", one_, first, max, o[0] ? "&orderby=" : "", o, t[0] ? "&time=" : "", t); z[k].v = v + 50 * k; z[k].max = max; z[k].fixed = tab >= 0;
    }
    if (tab < 0 && land()->say[0] && strlen(w) < 300) { char e[200]; enc(land()->say, 999, e, sizeof e); snprintf(z[1].p, sizeof z[1].p, "/feeds/api/videos?q=%s%%20%s&start-index=%d&max-results=%d&v=2%s%s%s%s", w, e, first, max, o[0] ? "&orderby=" : "", o, t[0] ? "&time=" : "", t); z[1].v = v + 50; z[1].max = max; k = 2; }
    get_all(z, k);
    if (tab < 0) { n = z[0].n; if (k == 2) memmove(v + n, v + 50, z[1].n * sizeof *v); n = arrange_search(v, n, k == 2 ? z[1].n : 0, w); }
    else { Item *u = malloc(150 * sizeof *u); int m = 0; if (u) { for (i = 0; i < 50; i++) for (n = 0; n < k; n++) if (i < z[n].n) u[m++] = z[n].v[i]; free(v); v = u; n = arrange_list(v, m); } else n = z[0].n; }
    free(z); if (n > max) n = max; if (!n) offline_if_so(); feed_page(s, v, n, first, 0); free(v); return 1; }
get:
  if (!(v = malloc(50 * sizeof *v))) return 0; n = list(p, v, max, strncmp(r, "videos", 6)); if (!n) offline_if_so();
  feed_page(s, v, n, first, 0); free(v); return 1;
}
/* Favorites and History: the app asks for many videos at once. */
typedef struct { char id[25][12]; Item v[25]; char ok[25]; int n, next; pthread_mutex_t l; } Batch;
static void *batch_work(void *a) { Batch *b = a; for (;;) { int i; pthread_mutex_lock(&b->l); i = b->next++; pthread_mutex_unlock(&b->l); if (i >= b->n) return 0; b->ok[i] = one(b->id[i], &b->v[i]); } }
static int batch(Str *s, const char *body) {
  Batch *b = calloc(1, sizeof *b); const char *p = body; pthread_t t[3]; int i, k, m = 0; if (!b) return 0; pthread_mutex_init(&b->l, 0);
  while (b->n < 25 && (p = strstr(p, "/videos/"))) { p += 8; if (strlen(p) > 11 && okid(p)) { memcpy(b->id[b->n], p, 11); for (i = 0; strcmp(b->id[i], b->id[b->n]); i++) ; if (i == b->n) b->n++; } }
  for (k = 0; k < 3; k++) if (pthread_create(&t[k], 0, batch_work, b)) break; batch_work(b); while (k--) pthread_join(t[k], 0);
  for (i = 0; i < b->n; i++) if (b->ok[i]) b->v[m++] = b->v[i]; feed_page(s, b->v, m, 1, 1); free(b); return 1;
}
