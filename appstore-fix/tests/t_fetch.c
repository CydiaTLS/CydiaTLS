/* Host test of fetch.c: t_fetch URL FILE [store front] */
#include <dlfcn.h>
#define dlopen(a, b) (dlopen)("libz.so.1", 2)
#include "../src/fetch.c"
int main(int c, char **v) {
  char h[200], ty[64] = ""; unsigned long n = 0; struct timeval a, b; FILE *f; snprintf(h, sizeof h, "User-Agent: iTunes-iPhone/3.1.3 (2)\r\nX-Apple-Store-Front: %s\r\n", c > 3 ? v[3] : "143469,2");
  gettimeofday(&a, 0); char *p = fetch(v[1], h, &n, ty, sizeof ty); gettimeofday(&b, 0); printf("%s %lu bytes %s %.1f s  %.90s\n", p ? "ok  " : "FAIL", n, ty, b.tv_sec - a.tv_sec + (b.tv_usec - a.tv_usec) / 1e6, v[1]);
  if (p && (f = fopen(v[2], "wb"))) { fwrite(p, 1, n, f); fclose(f); } free(p); return !p;
}
