/* YouTube Fix, loaded into the original YouTube app by MobileSubstrate. Uses only the Objective-C runtime.
 * The app's requests to YouTube's old addresses, which no longer exist, go to a small server inside the app itself (server.h). */
#include "server.h"
typedef void *id; typedef void *SEL; typedef void *Class; typedef void *Method; typedef void (*IMP)(void);
extern id objc_msgSend(id, SEL, ...), objc_getClass(const char *); extern SEL sel_registerName(const char *);
extern Method class_getInstanceMethod(Class, SEL); extern IMP method_setImplementation(Method, IMP);
extern int class_addMethod(Class, SEL, IMP, const char *);
#define S(n) sel_registerName(n)
#define SEND(T, ...) ((T)objc_msgSend)(__VA_ARGS__)
typedef id (*M0)(id, SEL); typedef id (*M1)(id, SEL, id); typedef id (*MC)(id, SEL, const char *);
static id str(const char *s) { return SEND(MC, objc_getClass("NSString"), S("stringWithUTF8String:"), s); }

#ifdef LOG
static void say(const char *f, ...) {
  char b[700]; struct timeval t; va_list a; int k, fd; gettimeofday(&t, 0); k = snprintf(b, sizeof b, "%ld.%02ld ", (long)t.tv_sec % 100000, (long)t.tv_usec / 10000);
  va_start(a, f); k += vsnprintf(b + k, sizeof b - k - 1, f, a); va_end(a); if (k > (int)sizeof b - 2) k = sizeof b - 2; b[k++] = '\n';
  if ((fd = open("/tmp/ytfix.log", 0x209, 0666)) >= 0) { write(fd, b, k); close(fd); }
}
#endif

/* Without a network the app shows its own message at once and then "No Videos" for good. The server waits for the network instead. */
static int (*net_orig)(id, SEL);
static int h_network(id s, SEL c) { int t = net_orig(s, c); return t > 1 ? t : 3; }
static void h_offline(id s, SEL c) {
  int ru = !strcmp(lang, "ru"); id a = SEND(M0, objc_getClass("UIAlertView"), S("alloc"));
  a = SEND(id (*)(id, SEL, id, id, id, id, id), a, S("initWithTitle:message:delegate:cancelButtonTitle:otherButtonTitles:"), str(ru ? "Нет интернета" : "No Internet Connection"),
    str(ru ? "Подключите телефон к Wi-Fi и откройте YouTube снова." : "Connect to Wi-Fi and open YouTube again."), 0, str("OK"), 0);
  SEND(M0, a, S("show")); SEND(M0, a, S("release"));
}
static void offline(void) {
  static time_t last; if (time(0) - last < 40) return; last = time(0);
  id pool = SEND(M0, objc_getClass("NSAutoreleasePool"), S("new")), o = SEND(M0, objc_getClass("NSObject"), S("new")); say("offline");
  SEND(void (*)(id, SEL, SEL, id, int), o, S("performSelectorOnMainThread:withObject:waitUntilDone:"), S("ytfixOffline"), 0, 0); SEND(M0, o, S("release")); SEND(M0, pool, S("release"));
}

/* The app asks for a list only once, and only while it believes YouTube's old server is reachable. After a short break in the network every tab
 * opened later stayed at "No Videos" until the app was started again. Now an empty tab is asked for again each time it is opened. */
static int h_reachable(id s, SEL c) { return 1; }
static void (*show_orig)(id, SEL);
static void h_show(id s, SEL c) {
  static const char *const tabs[] = {"YTFeaturedCategoryController", "YTMostViewedCategoryController", "YTRecentlyAddedCategoryController", "YTTopRatedCategoryController", 0}; int i; id d, v; Class k = *(Class *)s;
  show_orig(s, c); for (i = 0; tabs[i] && k != objc_getClass(tabs[i]); i++) ; if (!tabs[i] || !(d = SEND(M0, s, S("dataSource")))) return;
#define CAN(o, m) SEND(signed char (*)(id, SEL, SEL), o, S("respondsToSelector:"), S(m))
  if (!CAN(d, "isLoading") || !CAN(d, "videos") || !CAN(d, "reloadData") || SEND(signed char (*)(id, SEL), d, S("isLoading"))) return;
  v = SEND(M0, d, S("videos")); if (!v || !SEND(int (*)(id, SEL), v, S("count"))) { say("%s was empty", tabs[i]); SEND(M0, d, S("reloadData")); }
}

static M1 url_orig;
static id h_url(id cls, SEL c, id text) {
  const char *u = text ? (char *)SEND(M0, text, S("UTF8String")) : 0, *p; char b[3000];
  if (u && port && !strncmp(u, "http", 4) && ((p = strstr(u, "/feeds/api/")) || ((p = strstr(u, "youtube.com/feeds/")) && (p += 11)) || (p = strstr(u, "/youtube/accounts/applelogin"))) && p - u < 200 && strlen(p) < 2900) {
    snprintf(b, sizeof b, "http://127.0.0.1:%d%s", port, p); text = str(b);
  }
  return url_orig(cls, c, text);
}
#ifdef LOG
static M1 path_o; static M0 alert_o; static M1 state_o;
static id h_alert(id s, SEL c) { id t = SEND(M0, s, S("title")); say("ALERT %s", t ? (char *)SEND(M0, t, S("UTF8String")) : ""); return alert_o(s, c); }
static id mview; extern void *object_getInstanceVariable(id, const char *, void *);
static id h_state(id s, SEL c, id n) { mview = s; say("PLAYER state changed"); return state_o(s, c, n); }
#endif
#ifdef LOG
#include <dlfcn.h>
static double player_time(void) {
  id p = 0, w = mview, o[2]; double t = -1; int i; if (!w) return -2; object_getInstanceVariable(w, "_moviePlayer", &p); if (!p) return -3; o[0] = p; o[1] = 0;
  if (class_getInstanceMethod(*(Class *)p, S("videoView"))) o[1] = SEND(M0, p, S("videoView"));
  static const char *const n[] = {"currentTime", "currentPlaybackTime", "audioPlaybackTime"}; int k; o[1] = w;
  for (i = 0; i < 2 && t < 0; i++) for (k = 0; k < 3 && t < 0; k++) if (SEND(signed char (*)(id, SEL, SEL), o[i], S("respondsToSelector:"), S(n[k]))) t = SEND(double (*)(id, SEL), o[i], S(n[k]));
  return t;
}
static void h_rec(id s, SEL c) {                             /* what is really on the screen: every 8th pixel, with the player's time */
#define F(T, n) ((T)dlsym((void *)-2, n))
  static u8 rec[16 + 60 * 40]; struct timeval t; double pt; int x, y, fd; id g = F(id (*)(void), "UIGetScreenImage")(); if (!g) return;
  int bpr = F(int (*)(id), "CGImageGetBytesPerRow")(g); id d = F(id (*)(id), "CGDataProviderCopyData")(F(id (*)(id), "CGImageGetDataProvider")(g)); if (!d) return; const u8 *p = F(const u8 *(*)(id), "CFDataGetBytePtr")(d);
  gettimeofday(&t, 0); pt = player_time(); *(int *)rec = t.tv_sec % 100000 * 1000 + t.tv_usec / 1000; memcpy(rec + 8, &pt, 8);
  for (y = 0; y < 60; y++) for (x = 0; x < 40; x++) rec[16 + y * 40 + x] = p[(y * 8 + 4) * bpr + (x * 8 + 4) * 4 + 1];
  F(void (*)(id), "CFRelease")(d); F(void (*)(id), "CFRelease")(g); if ((fd = open("/tmp/ytrec", 0x209, 0666)) >= 0) { write(fd, rec, sizeof rec); close(fd); }
}
static void h_shot(id s, SEL c) {                            /* the app's screen as a picture */
  id (*grab_)(void) = (id (*)(void))dlsym((void *)-2, "UIGetScreenImage"), (*png)(id) = (id (*)(id))dlsym((void *)-2, "UIImagePNGRepresentation"); id g = grab_ ? grab_() : 0; say("shot %p %p %p", grab_, png, g);
  if (g && png) SEND(id (*)(id, SEL, id, int), png(SEND(M1, objc_getClass("UIImage"), S("imageWithCGImage:"), g)), S("writeToFile:atomically:"), str("/tmp/ytshot.png"), 1);
}
static int h_openurl(id s, SEL c, id u) { return 1; }
static void *shots(void *a) {
  say("shots"); id o = SEND(M0, objc_getClass("NSObject"), S("new")); class_addMethod(objc_getClass("NSObject"), S("ytshot"), (IMP)h_shot, "v@:");
  class_addMethod(objc_getClass("NSObject"), S("ytrec"), (IMP)h_rec, "v@:");
  { int f = open("/tmp/ytrecord", 0); if (f >= 0) { close(f); for (;;) { struct timeval v = {1, 500000}; select(0, 0, 0, 0, &v); SEND(void (*)(id, SEL, SEL, id, int), o, S("performSelectorOnMainThread:withObject:waitUntilDone:"), S("ytrec"), 0, 1); } } }
  for (;;) { sleep(1); int f = open("/tmp/ytshot", 0); if (f >= 0) { close(f); unlink("/tmp/ytshot"); SEND(void (*)(id, SEL, SEL, id, int), o, S("performSelectorOnMainThread:withObject:waitUntilDone:"), S("ytshot"), 0, 0); } }
}
#endif
static void hook(const char *cls, const char *sel, int meta, void *imp, void *orig) {
  Class k = objc_getClass(cls); if (k && meta) k = *(Class *)k; Method m = k ? class_getInstanceMethod(k, S(sel)) : 0; if (!m) return; IMP o = method_setImplementation(m, (IMP)imp); if (orig) *(IMP *)orig = o;
}
__attribute__((constructor)) static void init(void) {
  id pool = SEND(M0, objc_getClass("NSAutoreleasePool"), S("new")), d = SEND(M0, objc_getClass("NSUserDefaults"), S("standardUserDefaults")), l = SEND(M1, d, S("objectForKey:"), str("AppleLocale"));
  const char *s = l ? (char *)SEND(M0, l, S("UTF8String")) : 0; if (s && s[0] && s[1]) { lang[0] = s[0]; lang[1] = s[1]; }
  if (s) { const char *e = s + strcspn(s, "@"); if (e - s >= 5 && e[-3] == '_') { cc[0] = e[-2] & ~32; cc[1] = e[-1] & ~32; } }
  { id e = objc_getClass("NSLocale"), n; if (e && (e = SEND(M1, SEND(M0, e, S("alloc")), S("initWithLocaleIdentifier:"), str("en_US")))) { n = SEND(id (*)(id, SEL, id, id), e, S("displayNameForKey:value:"), str("kCFLocaleCountryCodeKey"), str(cc)); if (n) snprintf(cname, sizeof cname, "%s", (char *)SEND(M0, n, S("UTF8String"))); SEND(M0, e, S("release")); } }
  class_addMethod(objc_getClass("NSObject"), S("ytfixOffline"), (IMP)h_offline, "v@:");
  if (server_start(8130)) { hook("NSURL", "URLWithString:", 1, h_url, &url_orig); hook("YTNetworkController", "networkType", 0, h_network, &net_orig);
    hook("YTController", "serviceIsReachable", 0, h_reachable, 0); hook("YTVideoCategoryController", "willShow", 0, h_show, &show_orig); }
  say("started, port %d, language %s, country %s (%s)", port, lang, cc, cname);
#ifdef LOG
  { pthread_t t; pthread_create(&t, 0, shots, 0); int f = open("/tmp/ytplain", 0); if (f >= 0) { close(f); hook("YTApplication", "applicationOpenURL:", 0, h_openurl, 0); } }
  hook("UIAlertView", "show", 0, h_alert, &alert_o); hook("YTMovieView", "playbackStateDidChangeNotification:", 0, h_state, &state_o);
#endif
  SEND(M0, pool, S("release"));
}
