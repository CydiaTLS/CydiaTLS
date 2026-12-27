/* Keeps downloaded store pages and icons in the phone's Caches folder, so that opening them again does not need the network.
 * There are 1024 files at most: a new page replaces the old one in its slot. File: 4 bytes time, 2 bytes key length, key, data. */
#ifndef CACHE
#define CACHE "/var/mobile/Library/Caches/AppStoreFix"
#endif
extern int open(const char *, int, ...), close(int), rename(const char *, const char *), mkdir(const char *, unsigned short), unlink(const char *);
extern long read(int, void *, sz), write(int, const void *, sz), time(long *); extern long long lseek(int, long long, int);
#ifndef O_NEW
#define O_NEW 0x601   /* write, create, truncate (Darwin) */
#endif
static sz slen(const char *s) { sz n = 0; while (s[n]) n++; return n; }
static void slot(const char *key, char *path, const char *ext) {
  unsigned h = 2166136261u; char b[2] = { 0, 0 }; Out o = { path, path + 119 }; int i; for (; *key; key++) h = (h ^ (unsigned char)*key) * 16777619u; h ^= h >> 15;
  put(&o, CACHE "/"); for (i = 8; i >= 0; i -= 4) { b[0] = "0123456789abcdef"[(h & 1023) >> i & 15]; put(&o, b); } put(&o, ext); *o.p = 0;
}
/* How long (seconds) an address may be reused, or 0 if it must not be kept at all. */
static long keep(const char *u) {
  if (find(u, ".mzstatic.com/image/thumb/") || starts(u, FAST "/images/")) return 30 * 86400;
  if (find(u, "init.itunes.apple.com/bag.xml")) return 43200;
  return starts(u, FAST "/") ? 21600 : 0;
}
static char *load(const char *key, long life, sz *n) {
  char p[128], h[6], k[1100], *b; sz kl = slen(key), i; long now = time(0); int f; long long len; unsigned t;
  if (!life || kl > 1000) return 0; slot(key, p, ""); if ((f = open(p, 0)) < 0) return 0;
  len = lseek(f, 0, 2); lseek(f, 0, 0);
  if (len < (long long)(7 + kl) || len > 3000000 || read(f, h, 6) != 6) goto no;
  t = (unsigned char)h[0] | (unsigned char)h[1] << 8 | (unsigned char)h[2] << 16 | (unsigned)(unsigned char)h[3] << 24;
  if ((unsigned)now < t || (unsigned)now - t > (unsigned)life || ((unsigned char)h[4] | (unsigned char)h[5] << 8) != (int)kl || read(f, k, kl) != (long)kl) goto no;
  for (i = 0; i < kl; i++) if (k[i] != key[i]) goto no;
  *n = (sz)len - 6 - kl; if (!(b = malloc(*n))) goto no;
  if (read(f, b, *n) != (long)*n) { free(b); goto no; }
  close(f); return b;
no: close(f); return 0;
}
static void save(const char *key, const char *b, sz n, int who) {
  char p[128], t[128], h[6], e[] = ".a"; sz kl = slen(key); unsigned now = (unsigned)time(0); int f, ok; if (kl > 1000 || !n || n > 2900000) return;
  mkdir(CACHE, 0755); e[1] = 'a' + (who & 15); slot(key, p, ""); slot(key, t, e); if ((f = open(t, O_NEW, 0644)) < 0) return;
  h[0] = now; h[1] = now >> 8; h[2] = now >> 16; h[3] = now >> 24; h[4] = kl; h[5] = kl >> 8;
  ok = write(f, h, 6) == 6 && write(f, key, kl) == (long)kl && write(f, b, n) == (long)n; close(f); if (!ok || rename(t, p)) unlink(t);   /* renamed when complete: never half a file */
}
