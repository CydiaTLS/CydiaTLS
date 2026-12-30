/* Apple now sends Featured and app pages as HTML that iOS 3 cannot show. These functions take the app numbers from
 * that HTML and turn the answer of Apple's lookup service (JSON) into the page format the old App Store understands. */
typedef struct { char *p, *e; } Out;
static void put(Out *o, const char *s) { while (*s && o->p < o->e) *o->p++ = *s++; }
static void raw(Out *o, const char *s, const char *e) { while (s < e && o->p < o->e) *o->p++ = *s++; }
static void num(Out *o, unsigned long v) { char b[24], *p = b + 23; *p = 0; do *--p = '0' + v % 10; while (v /= 10); put(o, p); }

/* Comma-separated app numbers that follow `mark` in the HTML, without repeats. Returns how many. */
static int ids(const char *h, sz n, const char *mark, const char *link, int max, char *out) {
  const char *e = h + n, *p = h, *q; int c = 0, len = 0, i, k; sz m = 0; while (mark[m]) m++;
  while (c < max && (p = seek(p, e, mark, m))) {
    p += m;
    if (link) { sz l = 0; while (link[l]) l++; for (q = p; q < e && q < p + 300 && *q != '"' && !((sz)(e - q) > l && same(q, link, l)); q++); if (q >= e || q >= p + 300 || *q == '"') continue; p = q + l; }
    for (q = p; q < e && q < p + 14 && *q >= '0' && *q <= '9'; q++);
    k = (int)(q - p); if (k < 6 || k > 12) continue;
    for (i = 0; i + k <= len; i++) if ((!i || out[i - 1] == ',') && same(out + i, p, k) && (i + k == len || out[i + k] == ',')) break;
    if (i + k <= len) continue;
    if (len) out[len++] = ',';
    for (i = 0; i < k; i++) out[len++] = p[i]; c++;
  }
  out[len] = 0; return c;
}

static const char *ws(const char *p, const char *e) { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; return p; }
/* End of the JSON value at p, or 0. */
static const char *val(const char *p, const char *e) {
  int d = 0;
  while (p < e) {
    if (*p == '"') { for (p++; p < e && *p != '"'; p++) if (*p == '\\') p++; if (p >= e) return 0; p++; }
    else if (*p == '{' || *p == '[') { d++; p++; continue; }
    else if (*p == '}' || *p == ']') { if (--d < 0) return 0; p++; }
    else if (*p == ',' || *p == ':' || *p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') { p++; continue; }
    else while (p < e && !(*p == ',' || *p == '}' || *p == ']' || *p == ' ' || *p == '\n' || *p == '\r')) p++;
    if (!d) return p;
  }
  return 0;
}
/* Value of `key` in the object at o (which starts with '{'). Sets *end. */
static const char *get(const char *o, const char *e, const char *key, const char **end) {
  const char *p = o + 1, *k, *ke, *v; sz n = 0; while (key[n]) n++;
  for (;;) {
    p = ws(p, e); if (p < e && *p == ',') p = ws(p + 1, e);
    if (p >= e || *p != '"') return 0;
    k = p + 1; if (!(ke = val(p, e))) return 0;
    p = ws(ke, e); if (p >= e || *p != ':') return 0;
    v = ws(p + 1, e); if (!(p = val(v, e))) return 0;
    if ((sz)(ke - 1 - k) == n && same(k, key, n)) { *end = p; return v; }
  }
}
static int hex4(const char *p) { int i, v = 0, c; for (i = 0; i < 4; i++) { c = p[i]; c = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (c < 0) return -1; v = v * 16 + c; } return v; }
/* JSON string (or number) as XML text. Drops emoji and control characters, which iOS 3 cannot show. */
static void text(Out *o, const char *p, const char *e) {
  if (!p) return; if (*p == '"') { p++; e--; }
  while (p < e) {
    int c = (unsigned char)*p++;
    if (c == '\\' && p < e) {
      c = *p++;
      if (c == 'n') c = '\n'; else if (c == 't') c = ' '; else if (c == 'r' || c == 'b' || c == 'f') continue;
      else if (c == 'u') { if (e - p < 4 || (c = hex4(p)) < 0) continue; p += 4; if ((c < 32 && c != 10) || (c >= 0xd800 && c < 0xe000) || c >= 0xfffe) continue; }
    } else if (c >= 0xf0) { while (p < e && (*p & 0xc0) == 0x80) p++; continue; }
    else if (c >= 0x80) { if (o->p < o->e) *o->p++ = (char)c; continue; }
    if (c == '&') put(o, "&amp;"); else if (c == '<') put(o, "&lt;"); else if (c == '>') put(o, "&gt;");
    else if (c < 32 && c != '\n') continue;
    else { char b[4] = { 0, 0, 0, 0 }; if (c < 0x80) b[0] = c; else if (c < 0x800) { b[0] = 0xc0 | c >> 6; b[1] = 0x80 | (c & 63); } else { b[0] = 0xe0 | c >> 12; b[1] = 0x80 | (c >> 6 & 63); b[2] = 0x80 | (c & 63); } put(o, b); }
  }
}
static void key(Out *o, const char *k) { put(o, "<key>"); put(o, k); put(o, "</key>"); }
static void str_from(Out *o, const char *a, const char *e, const char *from, const char *k) { const char *z, *v = get(a, e, from, &z); if (v && *v == '"') { key(o, k); put(o, "<string>"); text(o, v, z); put(o, "</string>"); } }
/* An Apple picture address at another size, over plain HTTP. */
static void pic(Out *o, const char *v, const char *z, const char *size) {
  const char *s = z - 1, *h; if (*v == '"') v++; z--; while (s > v && *s != '/') s--;
  if (AT(v, z, "https://is") && (h = seek(v, s, L("-ssl.mzstatic.com")))) { put(o, "http://"); raw(o, v + 8, h); v = h + 4; }
  raw(o, v, s); put(o, "/"); put(o, size);
}
static void icon(Out *o, const char *a, const char *e, int group) {
  const char *z, *v = get(a, e, "artworkUrl100", &z); if (!v || *v != '"') return;
  if (group) { put(o, "<dict>"); key(o, "image-type"); put(o, "<string>software-icon</string>"); key(o, "default"); }
  put(o, "<dict>"); key(o, "box-height"); put(o, "<integer>57</integer>"); key(o, "box-width"); put(o, "<integer>57</integer>"); key(o, "needs-shine"); put(o, "<false/>");
  key(o, "url"); put(o, "<string>"); pic(o, v, z, "57x57bb.png"); put(o, "</string></dict>"); if (group) put(o, "</dict>");
}
static void shots(Out *o, const char *a, const char *e, const char *k, int max) {
  const char *z, *v = get(a, e, k, &z), *q, *s; if (!v || *v != '[') return;
  for (v = ws(v + 1, z); max-- && v < z && *v == '"' && (q = val(v, z)); v = ws(q, z), v = v < z && *v == ',' ? ws(v + 1, z) : z) {
    int w = 0, h = 0; for (s = q - 1; s > v && *s != '/'; s--); for (s++; *s >= '0' && *s <= '9'; s++) w = w * 10 + *s - '0'; if (*s == 'x') for (s++; *s >= '0' && *s <= '9'; s++) h = h * 10 + *s - '0';
    put(o, "<dict>"); key(o, "image-type"); put(o, "<string>screenshot</string>"); key(o, "default"); put(o, "<dict>");
    key(o, "box-height"); put(o, w > h ? "<integer>320</integer>" : "<integer>480</integer>"); key(o, "box-width"); put(o, w > h ? "<integer>480</integer>" : "<integer>320</integer>");
    key(o, "url"); put(o, "<string>"); pic(o, v, q, w > h ? "480x320bb.jpg" : "320x480bb.jpg"); put(o, "</string></dict></dict>");
  }
}
/* Fields shared by list rows and app pages. */
static void common(Out *o, const char *a, const char *e) {
  const char *z, *v; unsigned long c = 0; int i;
  str_from(o, a, e, "artistName", "artist-name"); str_from(o, a, e, "bundleId", "bundle-id"); str_from(o, a, e, "version", "version");
  if ((v = get(a, e, "trackId", &z))) { key(o, "item-id"); put(o, "<integer>"); raw(o, v, z); put(o, "</integer>"); }
  if ((v = get(a, e, "averageUserRating", &z)) && *v >= '0' && *v <= '5') {    /* 0-5 stars -> 0-1 */
    c = (*v - '0') * 200; if (v + 2 < z && v[1] == '.') c += (v[2] - '0') * 20; if (c > 1000) c = 1000;
    key(o, "average-user-rating"); put(o, "<real>"); put(o, c == 1000 ? "1." : "0."); c %= 1000; for (i = 100; i; i /= 10) { char d[2] = { (char)('0' + c / i % 10), 0 }; put(o, d); } put(o, "</real>");
  }
  if ((v = get(a, e, "userRatingCount", &z)) && *v >= '0' && *v <= '9') { key(o, "user-rating-count"); put(o, "<integer>"); raw(o, v, z); put(o, "</integer>"); key(o, "user-rating-count-string"); put(o, "<string>"); raw(o, v, z); put(o, "</string>"); }
  if ((v = get(a, e, "trackContentRating", &z)) && *v == '"') { key(o, "rating"); put(o, "<dict>"); key(o, "label"); put(o, "<string>"); text(o, v, z); put(o, "</string>"); key(o, "system"); put(o, "<string>itunes-games</string></dict>"); }
  if ((v = get(a, e, "currentVersionReleaseDate", &z)) && z - v == 22) { key(o, "release-date"); put(o, "<date>"); raw(o, v + 1, z - 1); put(o, "</date>"); }
}
static void head(Out *o, const char *type, const char *title) {
  put(o, "<?xml version=\"1.0\" encoding=\"UTF-8\"?><!DOCTYPE plist PUBLIC \"-//Apple Computer//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\"><plist version=\"1.0\"><dict>");
  key(o, "page-type"); put(o, "<dict>"); key(o, "template-name"); put(o, "<string>"); put(o, type); put(o, "</string></dict>"); key(o, "store-version"); put(o, "<string>1.0</string>");
  key(o, "store-client-application"); put(o, "<string>Software</string>"); if (title) { key(o, "title"); put(o, "<string>"); put(o, title); put(o, "</string>"); }
}
/* The first result, then the next; 0 at the end. */
static const char *result(const char *j, const char *e, const char *prev, const char **end) {
  const char *p, *z; if (prev) p = ws(*end, e); else { p = ws(j, e); if (p >= e || *p != '{' || !(p = get(p, e, "results", &z)) || *p != '[') return 0; p++; }
  p = ws(p, e); if (p < e && *p == ',') p = ws(p + 1, e); if (p >= e || *p != '{' || !(z = val(p, e))) return 0; *end = z; return p;
}
static sz finish(Out *o, char *b) { put(o, "</dict></plist>"); return o->p < o->e ? (sz)(o->p - b) : 0; }   /* 0 = did not fit */
#define REVIEWS "https://itunes.apple.com/WebObjects/MZStore.woa/wa/viewContentsUserReviews?type=Purple+Software&amp;id="

static sz app_page(const char *j, sz n, char *b, sz cap) {
  Out o = { b, b + cap }; const char *e = j + n, *z = 0, *a = result(j, e, 0, &z), *v, *q; unsigned long mb = 0; if (!a) return 0;
  head(&o, "software", "Info"); key(&o, "software-metadata"); put(&o, "<dict>"); key(&o, "type"); put(&o, "<string>software</string>");
  str_from(&o, a, z, "trackName", "title"); if ((v = get(a, z, "sellerName", &q))) { key(&o, "company"); put(&o, "<dict>"); key(&o, "title"); put(&o, "<string>"); text(&o, v, q); put(&o, "</string></dict>"); } str_from(&o, a, z, "trackViewUrl", "url"); common(&o, a, z);
  key(&o, "artwork-urls"); put(&o, "<array>"); icon(&o, a, z, 1); v = get(a, z, "screenshotUrls", &q); shots(&o, a, z, v && q - v > 4 ? "screenshotUrls" : "ipadScreenshotUrls", 5); put(&o, "</array>");
  key(&o, "description"); put(&o, "<string>");
  if ((v = get(a, z, "formattedPrice", &q))) { text(&o, v, q); put(&o, "  |  "); }
  if ((v = get(a, z, "fileSizeBytes", &q))) { for (v += *v == '"'; *v >= '0' && *v <= '9'; v++) mb = mb < 400000000UL ? mb * 10 + *v - '0' : 4000000000UL; num(&o, mb / 1048576); put(&o, " MB  |  "); }
  if ((v = get(a, z, "minimumOsVersion", &q))) { put(&o, "iOS "); text(&o, v, q); put(&o, "+"); }
  put(&o, "\n\n"); if ((v = get(a, z, "description", &q))) text(&o, v, q); put(&o, "</string>");
  if ((v = get(a, z, "trackId", &q))) { key(&o, "view-user-reviews-url"); put(&o, "<string>" REVIEWS); raw(&o, v, q); put(&o, "</string>"); }
  put(&o, "</dict>"); return finish(&o, b);
}
/* old: the apps of old.h, paid ones too, with the iOS version each one needs in the second line. */
static sz list_page(const char *j, sz n, const char *title, int old, char *b, sz cap) {
  Out o = { b, b + cap }; const char *e = j + n, *z = 0, *a = 0; int c = 0;
  head(&o, "list", title); key(&o, "items"); put(&o, "<array>");
  while ((a = result(j, e, a, &z))) {
    const char *q, *v = get(a, z, "price", &q); if (!old && v && !AT(v, q, "0.0")) continue;   /* free apps only */
    put(&o, "<dict>"); key(&o, "type"); put(&o, "<string>link</string>"); key(&o, "link-type"); put(&o, "<string>software</string>"); key(&o, "url-page-type"); put(&o, "<string>software</string>");
    str_from(&o, a, z, "trackName", "title"); if (old && (v = get(a, z, "minimumOsVersion", &q))) { key(&o, "title2"); put(&o, "<string>iOS "); text(&o, v, q); put(&o, "+"); if ((v = get(a, z, "primaryGenreName", &q))) { put(&o, " - "); text(&o, v, q); } put(&o, "</string>"); }
    else str_from(&o, a, z, "primaryGenreName", "title2"); str_from(&o, a, z, "trackViewUrl", "url"); common(&o, a, z);
    key(&o, "artwork-urls"); put(&o, "<array>"); icon(&o, a, z, 0); put(&o, "</array></dict>"); c++;
  }
  put(&o, "</array>"); return c ? finish(&o, b) : 0;
}
