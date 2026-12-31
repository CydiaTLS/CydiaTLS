/* iOS 1 only: MobileSubstrate was never released for it, so the YouTube app itself is told to load the tweak.
 * Usage: ytfix-ios1 add|remove [FILE]. Adds or removes one load command in the unused space of the header; nothing else in the file changes. */
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#define LIB "/usr/lib/YouTubeFix.dylib"
typedef unsigned u;
static u buf[16384 / 4];
static int say(const char *s, int r) { write(2, s, strlen(s)); return r; }
int main(int argc, char **argv) {
  const char *file = argc > 2 ? argv[2] : "/Applications/YouTube.app/YouTube"; char *b = (char *)buf; int fd, n, add; u i, k, o, z, first = 1u << 30, mine = 0, size = 24 + ((sizeof LIB + 3) & ~3u);
  if (argc < 2 || (strcmp(argv[1], "add") && strcmp(argv[1], "remove"))) return say("usage: ytfix-ios1 add|remove\n", 2); add = argv[1][0] == 'a';
  if ((fd = open(file, O_RDWR)) < 0) return say("ytfix: the YouTube app was not found\n", 1);
  n = read(fd, b, sizeof buf); if (n != sizeof buf || buf[0] != 0xfeedface || buf[1] != 12 || buf[3] != 2 || buf[5] > sizeof buf - 28) goto bad;
  z = 28 + buf[5];
  for (i = 0, o = 28; i < buf[4]; i++, o += k) {
    if (o + 8 > z || (k = buf[o / 4 + 1]) < 8 || k & 3 || k > z - o) goto bad;
    if (buf[o / 4] == 1) { u s, c; if (k < 56 || (c = buf[o / 4 + 12]) > (k - 56) / 68) goto bad; for (s = 0; s < c; s++) { u at = buf[(o + 56 + 68 * s + 40) / 4]; if (at && at < first) first = at; } }
    if (buf[o / 4] == 12 && k == size && !strcmp(b + o + 24, LIB)) mine = o;
    if (buf[o / 4] == 0x1d) return say("ytfix: this app is signed, it is not from iOS 1\n", 1);
  }
  if (o != z) goto bad;
  if (add == !!mine) { close(fd); return 0; }              /* nothing to do */
  if (add) {                                                /* last in the list: the system's libraries are ready before the tweak starts */
    if (z + size > first || z + size > sizeof buf) goto bad; for (i = z; i < z + size; i++) if (b[i]) goto bad;
    o = z / 4; buf[o] = 12; buf[o + 1] = size; buf[o + 2] = 24; buf[o + 3] = 2; buf[o + 4] = 0; buf[o + 5] = 0; memcpy(b + z + 24, LIB, sizeof LIB); buf[4]++; buf[5] += size;
  } else { memmove(b + mine, b + mine + size, z - mine - size); memset(b + z - size, 0, size); buf[4]--; buf[5] -= size; }
  k = z + (add ? size : 0);
  if (lseek(fd, 0, SEEK_SET) || write(fd, b, k) != (int)k) return say("ytfix: the YouTube app could not be changed\n", 1); close(fd); return 0;
bad: close(fd); return say("ytfix: this YouTube app is not known, it was left as it is\n", 1);
}
