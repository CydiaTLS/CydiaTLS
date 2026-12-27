/* Apple still answers public store pages without encryption at ax.itunes.apple.com, the address iOS 3 was made for.
 * That saves the 3-7 seconds an encrypted connection costs on these phones. Only the public pages listed here are moved:
 * sign-in, purchases and downloads keep their encrypted address. The device number (guid) is left out. */
#define FAST "http://ax.itunes.apple.com"
static int starts(const char *p, const char *s) { while (*s) if (*p++ != *s++) return 0; return 1; }
static const char *find(const char *p, const char *s) { for (; *p; p++) if (starts(p, s)) return p; return 0; }
/* Writes the faster address to out and returns 1, or returns 0 to leave the request alone. cc is the store country or "". */
static int fast(const char *u, const char *cc, char *out, sz cap) {
  static const char *pages[] = { "viewTop?", "viewTopFifty?", "viewFeaturedSoftwareCategories", "viewAutoSourcedGenrePage?", "viewGrouping?", "viewContentsUserReviews?", "footerSections?", "pandaStoreFront", 0 };
  Out o = { out, out + cap - 1 }; const char *p, *q; int i, apps;
  if (starts(u, "https://")) u += 8; else if (starts(u, "http://")) u += 7; else return 0;
  if (starts(u, "s.mzstatic.com/images/mobile/")) { put(&o, FAST); p = u + 14; }
  else {
    apps = starts(u, "apps.apple.com/"); if (!apps && !starts(u, "itunes.apple.com/") && !starts(u, "search.itunes.apple.com/")) return 0;
    for (p = u; *p != '/'; p++);
    if (starts(p, "/WebObjects/MZSearch.woa/wa/search?")) i = 0;
    else if (starts(p, "/WebObjects/MZStore.woa/wa/")) { for (i = 0; pages[i] && !starts(p + 27, pages[i]); i++); if (!pages[i]) return 0; }
    else {                                                     /* an app: ask the lookup service for its data directly */
      for (q = p; *q && *q != '?' && !starts(q, "/app/"); q++); if (!starts(q, "/app/")) return 0;
      for (p = 0; *q && *q != '?'; q++) if (starts(q, "/id") && q[3] >= '0' && q[3] <= '9') p = q + 3;
      if (!p) return 0; for (q = p; *q >= '0' && *q <= '9'; q++); if (q - p < 6 || q - p > 12) return 0;
      put(&o, FAST "/lookup?id="); raw(&o, p, q); *o.p = 0; return o.p < o.e;
    }
    put(&o, FAST);
    if (cc[0] && starts(p + 27, "viewGrouping?") && (q = find(p, "cc=")) && !starts(q + 3, cc)) { put(&o, "/WebObjects/MZStore.woa/wa/pandaStoreFront"); *o.p = 0; return o.p < o.e; }   /* saved from another country */
  }
  for (; *p; p++) {
    if ((p[-1] == '?' || p[-1] == '&') && starts(p, "guid=")) { while (*p && *p != '&') p++; if (!*p) { if (o.p > out && (o.p[-1] == '?' || o.p[-1] == '&')) o.p--; break; } continue; }
    if (o.p < o.e) *o.p++ = *p;
  }
  *o.p = 0; return o.p < o.e;
}
