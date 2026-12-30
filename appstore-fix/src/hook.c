/* App Store Fix, loaded into the App Store and its daemon by MobileSubstrate (iOS 3). Uses only the Objective-C runtime.
 * 1. Turns on Apple's own UnsignedBags option, in memory only: Apple now serves the store settings with a damaged certificate.
 * 2. Shrinks pages and icons before they are parsed (clean.h).
 * 3. Rebuilds Featured and app pages, which Apple now sends only as modern HTML (page.h).
 * 4. Opens the store of the country chosen in Settings > General > International > Region Format, in that country's language.
 *    A StoreFront string in org.appstorefix.plist overrides it.
 * 5. Loads public pages from Apple's unencrypted address, which is much faster on these phones (url.h).
 * 6. Keeps pages and icons on the phone, so they open at once the next time (cache.h).
 * 7. Shows apps first: free lists in Top 25 and Categories.
 * 8. Featured shows the apps still in the store that run on iOS 2 - 4.2.1 (old.h).
 * 9. Loads the store settings and pages with its own TLS and asks again when Apple does not answer (fetch.c). */
#include "clean.h"
#include "page.h"
#include "fronts.h"
#include "old.h"
#include "url.h"
extern void *malloc(sz); extern void free(void *);
#include "cache.h"
extern char *fetch(const char *, const char *, sz *, char *, int);
extern int pthread_key_create(unsigned long *, void *), pthread_setspecific(unsigned long, const void *); extern void *pthread_getspecific(unsigned long);
typedef void *id; typedef void *SEL; typedef void *Class; typedef void *Method; typedef void (*IMP)(void);
extern id objc_msgSend(id, SEL, ...), objc_getClass(const char *); extern SEL sel_registerName(const char *);
extern Method class_getInstanceMethod(Class, SEL); extern void *object_getInstanceVariable(id, const char *, id *); extern Class objc_allocateClassPair(Class, const char *, sz); extern void objc_registerClassPair(Class); extern signed char class_addMethod(Class, SEL, IMP, const char *);
extern IMP method_setImplementation(Method, IMP);
extern void *dlopen(const char *, int), *dlsym(void *, const char *);
#define S(n) sel_registerName(n)
#define SEND(T, ...) ((T)objc_msgSend)(__VA_ARGS__)
typedef id (*M0)(id, SEL); typedef id (*M1)(id, SEL, id); typedef id (*MC)(id, SEL, const char *); typedef sz (*U0)(id, SEL);
typedef signed char (*B1)(id, SEL, id); typedef id (*M2)(id, SEL, id, id); typedef id (*MS)(id, SEL, id, id *, id *); typedef void (*TI)(id, SEL, double);
typedef id (*MB)(id, SEL, void *, sz); typedef signed char (*Parse)(id, SEL, id, id *);

static id str(const char *s) { return SEND(MC, objc_getClass("NSString"), S("stringWithUTF8String:"), s); }
static Parse parse_orig; static id front; static char cc[3];

#ifdef TIMING   /* measuring build only: where loading time goes, in /tmp/asf.log */
extern int gettimeofday(long *, void *), snprintf(char *, sz, const char *, ...);
static void mark(const char *w, sz n, id u) { long t[2]; char b[400]; int f, k; gettimeofday(t, 0); id d = u ? SEND(M0, u, S("description")) : 0;
  k = snprintf(b, sizeof b, "%ld.%03ld %s %lu %.200s\n", t[0], t[1] / 1000, w, n, d ? (char *)SEND(M0, d, S("UTF8String")) : ""); f = open("/tmp/asf.log", 0x209, 0666); if (f >= 0) { write(f, b, k < 400 ? k : 399); close(f); } }
static void (*run_o)(id, SEL), (*resp_o)(id, SEL, id, id), (*fin_o)(id, SEL, id);
static void t_run(id s, SEL c) { mark("start", 0, SEND(M0, s, S("url"))); run_o(s, c); mark("end", 0, SEND(M0, s, S("url"))); }
static void t_resp(id s, SEL c, id k, id r) { mark("response", 0, SEND(M0, r, S("URL"))); resp_o(s, c, k, r); }
static void t_fin(id s, SEL c, id k) { mark("downloaded", 0, 0); fin_o(s, c, k); }
#endif
static signed char h_parse(id s, SEL c, id data, id *err) {
  sz n = data ? SEND(U0, data, S("length")) : 0;
  if (n > 2048 && n < 3000000) {
    const char *b = SEND(M0, data, S("bytes")); char *o = *b == '<' ? malloc(n + n / 4 + 64) : 0;
    if (o) data = SEND(MB, objc_getClass("NSData"), S("dataWithBytesNoCopy:length:"), o, clean(b, n, o));   /* NSData frees o */
  }
#ifdef TIMING
  signed char r; mark("cleaned", n, 0); r = parse_orig(s, c, data, err); mark("parsed", SEND(U0, data, S("length")), 0); return r;
#endif
  return parse_orig(s, c, data, err);
}
#define AGENT "iTunes-iPhone/3.1.3 (2)"
static Parse page_orig;
/* Runs on the page's own loading thread, so waiting here does not freeze the screen. */
static signed char h_page(id s, SEL c, id data, id *err) {
  static const char lookup[] = "http://ax.itunes.apple.com/lookup?id=";
  char u[sizeof lookup + 400 + sizeof old_apps], *o = 0; const char *h; sz n = data ? SEND(U0, data, S("length")) : 0, cap, r; int one, i; id q, a, f, resp = 0; char hd[200], ty[64];
  a = SEND(M0, s, S("contentType"));
  if (a && n > 200 && n < 2000000 && SEND(B1, a, S("hasPrefix:"), str("text/javascript"))) {    /* app data, see url.h */
    cap = n * 2 + 20000; if (!(o = malloc(cap))) return page_orig(s, c, data, err);
    r = app_page(SEND(M0, data, S("bytes")), n, o, cap); a = SEND(MB, objc_getClass("NSData"), S("dataWithBytesNoCopy:length:"), o, r);
    if (r) { SEND(M1, s, S("setContentType:"), str("text/xml")); data = a; }
    return page_orig(s, c, data, err);
  }
  if (!a || n < 2000 || !SEND(B1, a, S("hasPrefix:"), str("text/html"))) return page_orig(s, c, data, err);
  h = SEND(M0, data, S("bytes")); for (i = 0; lookup[i]; i++) u[i] = lookup[i];
  one = ids(h, n, "salableAdamId=", 0, 1, u + i);
  if (!one) { if (ids(h, n, "href=\"https://apps.apple.com/", "/id", 25, u + i) < 5) return page_orig(s, c, data, err); for (r = 0; old_apps[r]; r++) u[i + r] = old_apps[r]; u[i + r] = 0; }
  if ((o = load(u, keep(u), &n))) a = SEND(MB, objc_getClass("NSData"), S("dataWithBytesNoCopy:length:"), o, n); else {
  f = front ? front : SEND(M0, SEND(M0, objc_getClass("ISClient"), S("currentClient")), S("storeFrontID"));
  { Out h2 = { hd, hd + sizeof hd - 1 }; put(&h2, "User-Agent: " AGENT "\r\n"); if (f) { put(&h2, "X-Apple-Store-Front: "); put(&h2, SEND(M0, f, S("UTF8String"))); put(&h2, "\r\n"); } *h2.p = 0; }
  if ((o = fetch(u, hd, &n, ty, sizeof ty))) a = SEND(MB, objc_getClass("NSData"), S("dataWithBytesNoCopy:length:"), o, n); else {
  q = SEND(M1, objc_getClass("NSMutableURLRequest"), S("requestWithURL:"), SEND(M1, objc_getClass("NSURL"), S("URLWithString:"), str(u)));
  SEND(TI, q, S("setTimeoutInterval:"), 30.0);
  if (f) SEND(M2, q, S("setValue:forHTTPHeaderField:"), f, str("X-Apple-Store-Front"));
  a = SEND(MS, objc_getClass("NSURLConnection"), S("sendSynchronousRequest:returningResponse:error:"), q, &resp, 0); }
  if (a && SEND(U0, a, S("length")) > 2000) save(u, SEND(M0, a, S("bytes")), SEND(U0, a, S("length")), 2); }
  n = a ? SEND(U0, a, S("length")) : 0; if (n < 200 || n > 2000000) return page_orig(s, c, data, err);
  h = SEND(M0, a, S("bytes")); cap = n * 2 + 20000; if (!(o = malloc(cap))) return page_orig(s, c, data, err);
  r = one ? app_page(h, n, o, cap) : list_page(h, n, "Featured", 1, o, cap);
  a = SEND(MB, objc_getClass("NSData"), S("dataWithBytesNoCopy:length:"), o, r);   /* NSData frees o */
  if (!r) return page_orig(s, c, data, err);
  SEND(M1, s, S("setContentType:"), str("text/xml"));
  return page_orig(s, c, a, err);
}
static id (*url_orig)(id, SEL, id);
static id h_url(id s, SEL c, id k) {
  if (k && SEND(B1, k, S("isEqualToString:"), str("p2-panda-top-fifty")))
    return SEND(M1, objc_getClass("NSURL"), S("URLWithString:"), str("https://itunes.apple.com/WebObjects/MZStore.woa/wa/viewTop?selected-tab-index=1&top-ten-m=1&genreId=36"));
  return url_orig(s, c, k);
}
static id region(void) {      /* "ru_RU" -> "143469,2" */
  char b[] = "143000,2"; int i, v; sz n; const char *l;
  id a = SEND(M1, SEND(M0, objc_getClass("NSUserDefaults"), S("standardUserDefaults")), S("objectForKey:"), str("AppleLocale"));
  if (!a || !(l = SEND(M0, a, S("UTF8String")))) return 0;
  for (n = 0; l[n] && l[n] != '@'; n++); if (n < 3 || l[n - 3] != '_') return 0;
  for (i = 0; i < (int)(sizeof fronts / sizeof *fronts); i++) if (fronts[i].c[0] == (l[n - 2] | 32) && fronts[i].c[1] == (l[n - 1] | 32)) {
    v = fronts[i].n; b[3] = '0' + v / 100; b[4] = '0' + v / 10 % 10; b[5] = '0' + v % 10; cc[0] = fronts[i].c[0]; cc[1] = fronts[i].c[1]; return str(b); }
  return 0;
}
static id (*req_orig)(id, SEL);
static id h_req(id s, SEL c) {
  static const char *drop[] = { "Cookie", "X-Token", "X-Dsid", "Authorization", 0 };
  id q = req_orig(s, c), u, m; char b[1024]; int i; const char *t;
  if (!q || !SEND(B1, q, S("isKindOfClass:"), objc_getClass("NSMutableURLRequest"))) return q;
  u = SEND(M0, q, S("URL")); m = SEND(M0, q, S("HTTPMethod"));
  if (!u || !m || !SEND(B1, m, S("isEqualToString:"), str("GET"))) return q;
  if (SEND(B1, s, S("respondsToSelector:"), S("needsAuthentication")) && (SEND(U0, s, S("needsAuthentication")) & 255)) return q;
  t = SEND(M0, SEND(M0, u, S("absoluteString")), S("UTF8String")); if (!t || !fast(t, cc, b, sizeof b)) return q;
  if (!(u = SEND(M1, objc_getClass("NSURL"), S("URLWithString:"), str(b)))) return q;
  SEND(M1, q, S("setURL:"), u); ((void (*)(id, SEL, int))objc_msgSend)(q, S("setHTTPShouldHandleCookies:"), 0);
  for (i = 0; drop[i]; i++) SEND(M2, q, S("setValue:forHTTPHeaderField:"), 0, str(drop[i]));
  return q;
}
/* The request's own headers without anything personal, one per line. */
static void lines(id q, char *out, sz cap) {
  static const char *skip[] = { "cookie", "x-token", "x-dsid", "authorization", "host", "connection", "accept-encoding", "content-", "if-", "range", 0 };
  id h = SEND(M0, q, S("allHTTPHeaderFields")), e = h ? SEND(M0, h, S("keyEnumerator")) : 0, k; Out o = { out, out + cap - 1 }; int i, j, agent = 0;
  while (e && (k = SEND(M0, e, S("nextObject")))) {
    const char *n = SEND(M0, k, S("UTF8String")), *v = SEND(M0, SEND(M1, h, S("objectForKey:"), k), S("UTF8String")); if (!n || !v || slen(n) + slen(v) + 5 > (sz)(o.e - o.p)) continue;
    for (i = 0; skip[i]; i++) { for (j = 0; skip[i][j] && (n[j] | 32) == (skip[i][j] | 32); j++) ; if (!skip[i][j]) break; } if (skip[i]) continue;
    for (i = 0; v[i] && v[i] != '\r' && v[i] != '\n'; i++) ; if (v[i]) continue;
    if (starts(n, "User-Agent")) agent = 1; put(&o, n); put(&o, ": "); put(&o, v); put(&o, "\r\n");
  }
  if (!agent && (sz)(o.e - o.p) > sizeof AGENT + 16) put(&o, "User-Agent: " AGENT "\r\n"); *o.p = 0;
}
/* Answers a request from the cache by giving the operation the same three messages a network connection would. */
static unsigned long tkey; static void (*orun)(id, SEL), (*ofin)(id, SEL, id);
static int r_status(id s, SEL c) { return 200; }
static id r_fields(id s, SEL c) { return SEND(M0, objc_getClass("NSDictionary"), S("dictionary")); }
static void h_run(id s, SEL c) {
  id q = SEND(M0, s, S("createRequest")), m, u, d, r, old = pthread_getspecific(tkey), pool; const char *t; char *b, *k = 0, hd[1500], ty[64]; sz n, i, l; long life; int fresh = 0;
  if (q && (m = SEND(M0, q, S("HTTPMethod"))) && SEND(B1, m, S("isEqualToString:"), str("GET")) && (u = SEND(M0, q, S("URL"))) && (t = SEND(M0, SEND(M0, u, S("absoluteString")), S("UTF8String"))) && (life = keep(t))
      && !(SEND(U0, SEND(M0, s, S("dataProvider")), S("isStream")) & 255)) {
    const char *f = front ? SEND(M0, front, S("UTF8String")) : "-"; l = slen(f); n = slen(t); k = malloc(n + l + 2);
    if (k) { for (i = 0; i < l; i++) k[i] = f[i]; k[l] = ' '; for (i = 0; i <= n; i++) k[l + 1 + i] = t[i]; }
    ty[0] = 0; b = k ? load(k, life, &n) : 0;
    if (k && !b && !find(t, "/image") && !find(t, "/images/")) { lines(q, hd, sizeof hd); fresh = (b = fetch(t, hd, &n, ty, sizeof ty)) != 0; }
    if (b) {
#ifdef TIMING
      mark("from cache", n, u);
#endif
      pool = SEND(M0, SEND(M0, objc_getClass("NSAutoreleasePool"), S("alloc")), S("init"));
      d = SEND(MB, objc_getClass("NSData"), S("dataWithBytesNoCopy:length:"), b, n);
      m = str(ty[0] ? ty : find(t, "/image") ? "image/png" : find(t, "/lookup?") ? "text/javascript" : find(t, "/viewGrouping?") || find(t, "/pandaStoreFront") ? "text/html" : "text/xml");
      r = ((id (*)(id, SEL, id, id, long long, id))objc_msgSend)(SEND(M0, objc_getClass("ASFResponse"), S("alloc")), S("initWithURL:MIMEType:expectedContentLength:textEncodingName:"), u, m, n, str("utf-8"));
      SEND(M2, s, S("connection:didReceiveResponse:"), 0, r); SEND(M2, s, S("connection:didReceiveData:"), 0, d); SEND(M1, s, S("connectionDidFinishLoading:"), 0);
      if (fresh && n > 2000 && (SEND(U0, s, S("success")) & 255)) save(k, b, n, (int)((sz)s >> 5));
      SEND(M0, r, S("release")); SEND(M0, pool, S("release")); SEND(M0, q, S("release")); free(k); return;
    }
  }
  if (q) SEND(M0, q, S("release"));
  pthread_setspecific(tkey, k); orun(s, c); pthread_setspecific(tkey, old); free(k);
}
static void h_fin(id s, SEL c, id conn) {
  char *k = pthread_getspecific(tkey); id d = 0, r; if (k && conn) object_getInstanceVariable(s, "_dataBuffer", &d);
  if (d) SEND(M0, d, S("retain"));
  ofin(s, c, conn);
  if (d) {
    sz n = SEND(U0, d, S("length")); r = SEND(M0, s, S("response"));
    if (r && ((int (*)(id, SEL))objc_msgSend)(r, S("statusCode")) == 200 && (SEND(U0, s, S("success")) & 255) && n > (find(k, "/image") ? 100 : 2000)) save(k, SEND(M0, d, S("bytes")), n, (int)((sz)s >> 5));
    SEND(M0, d, S("release"));
  }
}
static id h_front(id s, SEL c) { return front; }

static IMP hook(const char *cls, const char *sel, void *imp) {
  Class k = objc_getClass(cls); Method m = k ? class_getInstanceMethod(k, S(sel)) : 0;
  return m ? method_setImplementation(m, (IMP)imp) : 0;
}
#ifdef TIMING
static void (*nsel_o)(id, SEL, SEL); static void t_nsel(id s, SEL c, SEL x) { mark(x, 0, SEND(M0, s, S("class"))); nsel_o(s, c, x); }
static void (*raise_o)(id, SEL); static void t_raise(id s, SEL c) { mark("RAISE", 0, SEND(M0, s, S("reason"))); raise_o(s, c); }
static void timing(void) { nsel_o = (void (*)(id, SEL, SEL))hook("NSObject", "doesNotRecognizeSelector:", t_nsel); raise_o = (void (*)(id, SEL))hook("NSException", "raise", t_raise);  run_o = (void (*)(id, SEL))hook("ISURLOperation", "_run", t_run); resp_o = (void (*)(id, SEL, id, id))hook("ISURLOperation", "connection:didReceiveResponse:", t_resp); fin_o = (void (*)(id, SEL, id))hook("ISURLOperation", "connectionDidFinishLoading:", t_fin); mark("loaded", 0, front); }
#endif
__attribute__((constructor)) static void init(void) {
  id pool = SEND(M0, SEND(M0, objc_getClass("NSAutoreleasePool"), S("alloc")), S("init")), d;
  void *cf = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", 1);
  void (*set)(id, id, id) = (void (*)(id, id, id))dlsym(cf, "CFPreferencesSetAppValue"); id *yes = dlsym(cf, "kCFBooleanTrue");
  if (set && yes) set(str("UnsignedBags"), *yes, str("com.apple.itunesstored"));
  parse_orig = (Parse)hook("ISPropertyListProvider", "parseData:returningError:", h_parse);
  page_orig = (Parse)hook("SUStorePageDataProvider", "parseData:returningError:", h_page);
  d = SEND(M1, objc_getClass("NSDictionary"), S("dictionaryWithContentsOfFile:"), str("/var/mobile/Library/Preferences/org.appstorefix.plist"));
  front = d ? SEND(M1, d, S("objectForKey:"), str("StoreFront")) : 0; if (!front) front = region();
  req_orig = (id (*)(id, SEL))hook("ISURLOperation", "createRequest", h_req);
  url_orig = (id (*)(id, SEL, id))hook("ISURLBag", "urlForKey:", h_url);
  if (front) { SEND(M0, front, S("retain")); hook("ISClient", "storeFrontID", h_front); }
#ifdef TIMING
  timing();
#endif
  if (!pthread_key_create(&tkey, 0) && (d = objc_getClass("NSHTTPURLResponse")) && (d = objc_allocateClassPair(d, "ASFResponse", 0))) {
    class_addMethod(d, S("statusCode"), (IMP)r_status, "i@:"); class_addMethod(d, S("allHeaderFields"), (IMP)r_fields, "@@:"); objc_registerClassPair(d);
    ofin = (void (*)(id, SEL, id))hook("ISURLOperation", "connectionDidFinishLoading:", h_fin); orun = (void (*)(id, SEL))hook("ISURLOperation", "_run", h_run);
  }
  SEND(M0, pool, S("release"));
}
