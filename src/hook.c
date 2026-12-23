/* Loaded into Cydia by MobileSubstrate (iOS 2-4). Turns https:// sources into bridge addresses.
 * Uses only the Objective-C runtime, so no iOS SDK is needed to build it. */
#include <stddef.h>
typedef void *id; typedef void *SEL; typedef void *Class; typedef void *Method; typedef void (*IMP)(void);
extern id objc_msgSend(id, SEL, ...);
extern id objc_getClass(const char *);
extern SEL sel_registerName(const char *);
extern Method class_getInstanceMethod(Class, SEL);
extern IMP method_setImplementation(Method, IMP);

#define S(n) sel_registerName(n)
#define SEND(T, ...) ((T)objc_msgSend)(__VA_ARGS__)
typedef id (*M0)(id, SEL); typedef id (*M1)(id, SEL, id); typedef id (*MC)(id, SEL, const char *);
typedef signed char (*B1)(id, SEL, id); typedef signed char (*BS)(id, SEL, SEL); typedef id (*MU)(id, SEL, unsigned);

static id str(const char *s) { return SEND(MC, objc_getClass("NSString"), S("stringWithUTF8String:"), s); }

static id rewrite(id text) {
    id t;
    if (!text) return text;
    t = SEND(M1, text, S("stringByTrimmingCharactersInSet:"), SEND(M0, objc_getClass("NSCharacterSet"), S("whitespaceAndNewlineCharacterSet")));
    if (!SEND(B1, SEND(M0, t, S("lowercaseString")), S("hasPrefix:"), str("https://"))) return text;
    t = SEND(M1, str("http://127.0.0.1:8124/"), S("stringByAppendingString:"), SEND(MU, t, S("substringFromIndex:"), 8));
    return SEND(B1, t, S("hasSuffix:"), str("/")) ? t : SEND(M1, t, S("stringByAppendingString:"), str("/"));
}

static void fix(id alert) {
    id ctx, field = NULL, old, now;
    if (!SEND(BS, alert, S("respondsToSelector:"), S("context"))) return;
    ctx = SEND(M0, alert, S("context"));
    if (!ctx || !SEND(B1, ctx, S("isEqualToString:"), str("source"))) return;
    if (SEND(BS, alert, S("respondsToSelector:"), S("textField"))) field = SEND(M0, alert, S("textField"));
    if (!field) return;
    old = SEND(M0, field, S("text"));
    now = rewrite(old);
    if (now != old) SEND(M1, field, S("setText:"), now);
}

typedef void (*Alert)(id, SEL, id, int); typedef signed char (*Add)(id, SEL, id);
static Alert view_new, view_old, sheet_new, sheet_old;
static Add add_orig;
static void h_view_new(id s, SEL c, id a, int b) { fix(a); view_new(s, c, a, b); }
static void h_view_old(id s, SEL c, id a, int b) { fix(a); view_old(s, c, a, b); }
static void h_sheet_new(id s, SEL c, id a, int b) { fix(a); sheet_new(s, c, a, b); }
static void h_sheet_old(id s, SEL c, id a, int b) { fix(a); sheet_old(s, c, a, b); }
static signed char h_add(id s, SEL c, id href) { return add_orig(s, c, rewrite(href)); }

static void hook(const char *cls, const char *sel, void *imp, void *orig) {
    Class k = objc_getClass(cls);
    Method m = k ? class_getInstanceMethod(k, S(sel)) : NULL;
    if (m) *(IMP *)orig = method_setImplementation(m, (IMP)imp);
}

__attribute__((constructor)) static void init(void) {
    /* Cydia 1.1.x names the screen SourcesController; 1.0.x names it SourceTable. */
    hook("SourcesController", "alertView:clickedButtonAtIndex:", h_view_new, &view_new);
    hook("SourceTable", "alertView:clickedButtonAtIndex:", h_view_old, &view_old);
    hook("SourcesController", "alertSheet:buttonClicked:", h_sheet_new, &sheet_new);
    hook("SourceTable", "alertSheet:buttonClicked:", h_sheet_old, &sheet_old);
    hook("Cydia", "addTrivialSource:", h_add, &add_orig);
}
