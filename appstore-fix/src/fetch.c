/* Downloads one public store page with the tweak's own TLS 1.2 (../../src/net.h), so no other TLS fix is needed.
 * Apple's old address sometimes accepts a request and never answers. Then the page is asked for again at the encrypted address. */
#include "../../src/net.h"
#include <dlfcn.h>
#define MOST 3000000
typedef struct { const void *in; unsigned nin; unsigned long tin; void *out; unsigned nout; unsigned long tout; const char *msg; void *st, *za, *zf, *op; int type; unsigned long adler, res; } Z;

static char *unzip(char *b, size_t n, size_t *len) {         /* gzip, by the phone's own libz; frees b */
  void *h = dlopen("/usr/lib/libz.1.dylib", 1); int (*start)(Z *, int, const char *, int) = h ? dlsym(h, "inflateInit2_") : 0, (*step)(Z *, int) = h ? dlsym(h, "inflate") : 0, (*end)(Z *) = h ? dlsym(h, "inflateEnd") : 0;
  size_t cap = n * 6 + 20000; char *o = 0, *t; Z z; int r = -1; memset(&z, 0, sizeof z); z.in = b; z.nin = n;
  if (start && step && end && !start(&z, 31, "1.2.3", sizeof z)) {
    if ((o = malloc(cap))) for (;;) {
      z.out = o + z.tout; z.nout = cap - z.tout; if ((r = step(&z, 0))) break;   /* 1: complete */
      if (z.nout) { r = -1; break; } if (cap >= MOST || !(t = realloc(o, cap * 2))) { r = -1; break; } o = t; cap *= 2;
    }
    *len = z.tout; end(&z);
  }
  free(b); if (r != 1) { free(o); o = 0; } return o;
}
static char *once(const char *url, const char *headers, int wait, size_t *len, char *type, int tcap) {
  Ask q = { 0, headers }; int e, r = 0; Net *n; size_t have = 0, cap = 65536; char *b, *t, v[32]; q.gzip = 1; q.wait = wait; if (!(n = net_open(url, &q, &e))) return 0;
  b = n->code == 200 ? malloc(cap) : 0;
  while (b) { if (have == cap) { if (cap >= MOST || !(t = realloc(b, cap * 2))) { r = -1; break; } b = t; cap *= 2; } if ((r = net_read(n, b + have, cap - have > 16384 ? 16384 : cap - have)) <= 0) break; have += r; }
  if (b && (r < 0 || n->left > 0 || !have)) { free(b); b = 0; }     /* never half a page */
  if (b) { *type = 0; header(n->head, "Content-Type", type, tcap); type[strcspn(type, "; ")] = 0; *len = have; if (header(n->head, "Content-Encoding", v, sizeof v) && strstr(v, "gzip")) b = unzip(b, have, len); }
  net_close(n); return b;
}
/* The page, or 0. The caller frees it. */
char *fetch(const char *url, const char *headers, unsigned long *len, char *type, int tcap) {
  static const char old[] = "http://ax.itunes.apple.com/", bag[] = "http://ax.init.itunes.apple.com/"; char u[1200], *b; size_t n = 0; const char *second = url;
  if (strlen(url) < 1100) {
    if (!strncmp(url, bag, sizeof bag - 1)) { snprintf(u, sizeof u, "https://init.itunes.apple.com/%s", url + sizeof bag - 1); url = second = u; }   /* where Apple redirects it anyway */
    if (!strncmp(url, old, sizeof old - 1)) { snprintf(u, sizeof u, "https://itunes.apple.com/%s", url + sizeof old - 1); second = u; }
  }
  if (!(b = once(url, headers, 6, &n, type, tcap))) b = once(second, headers, 20, &n, type, tcap);
  *len = n; return b;
}
