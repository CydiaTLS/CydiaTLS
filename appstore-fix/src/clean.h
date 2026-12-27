/* Shrinks an App Store page before iOS parses it: drops long lists that iOS 3 never shows, and asks
 * for 57-pixel icons instead of the full-size originals (up to 1 MB each) that Apple now sends. */
typedef unsigned long sz;
static int same(const char *a, const char *b, sz n) { while (n--) if (*a++ != *b++) return 0; return 1; }
static const char *seek(const char *p, const char *e, const char *k, sz n) { for (; p + n <= e; p++) if (*p == *k && same(p, k, n)) return p; return 0; }
#define L(s) (s), (sizeof(s) - 1)
#define AT(p, e, s) ((sz)((e) - (p)) >= sizeof(s) - 1 && same(p, L(s)))
/* Skips one <array>, nested arrays included. Returns 0 if it does not close. */
static const char *skip(const char *p, const char *e) {
  int depth = 0;
  for (; p < e; p++) {
    if (*p != '<') continue;
    if (AT(p, e, "<array>")) depth++;
    else if (AT(p, e, "</array>") && !--depth) return p + 8;
  }
  return 0;
}
/* out needs n + n / 4 + 64 bytes. Returns the new length. */
static sz clean(const char *in, sz n, char *out) {
  const char *p = in, *e = in + n, *q, *w, *b; char *o = out;
  while (p < e) {
    if (*p == '<' && (AT(p, e, "<key>version-external-identifiers</key>") || AT(p, e, "<key>supported-device-types</key>"))) {
      q = seek(p, e, L("</key>")) + 6; while (q < e && (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t')) q++;
      if (AT(q, e, "<array>") && (w = skip(q, e))) { p = w; continue; }
    }
    if (*p == 'h' && AT(p, e, "http://a") && (q = seek(p, p + 48 < e ? p + 48 : e, L(".phobos.apple.com/us/r30/")))) {
      b = p - in > 260 ? p - 260 : in; w = 0;            /* only icons: this dict must say box-width 57 */
      for (; (b = seek(b, p, L("<key>box-width</key>"))); b++) w = b;
      if (w && seek(w, p, L("<integer>57</integer>")) && !seek(w, p, L("</dict>")) && (w = seek(q, q + 400 < e ? q + 400 : e, L("</string>")))) {
        const char *h = "http://is1.mzstatic.com/image/thumb/"; while (*h) *o++ = *h++;
        for (q += 25; q < w; ) *o++ = *q++;
        for (h = "/57x57bb.png"; *h; ) *o++ = *h++;
        p = w; continue;
      }
    }
    if (*p == 's' && AT(p, e, "selected-tab-index=0") && seek(p - in > 64 ? p - 64 : in, p, L("viewAutoSourcedGenrePage?"))) {
      const char *h = "selected-tab-index=1"; while (*h) *o++ = *h++;   /* categories: the free list instead of the paid one */
      p += 20; continue;
    }
    *o++ = *p++;
  }
  return (sz)(o - out);
}
