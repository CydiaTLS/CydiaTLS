/* t_recode in.264 out.264 : recodes an Annex B stream; compare both with ffmpeg afterwards */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/recode.h"
static Recoder R; static u8 out[RC_MAXNAL * 2];
static void put(FILE *f, const u8 *p, int n) { fwrite("\0\0\0\1", 1, 4, f); fwrite(p, 1, n, f); }
int main(int c, char **v) {
  FILE *f = fopen(v[1], "rb"), *g = fopen(v[2], "wb"); static u8 d[64 << 20]; int n = fread(d, 1, sizeof d, f), i = 0, in = 0, ot = 0, bad = 0, nal = 0, big = 0; double worst = 0; clock_t t = clock();
  while (i + 3 < n) {
    while (i + 3 < n && !(d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1)) i++; int s = i + 3, e = s; if (s >= n) break;
    while (e + 2 < n && !(d[e] == 0 && d[e + 1] == 0 && d[e + 2] <= 1)) e++; if (e + 2 >= n) e = n; while (e > s && !d[e - 1]) e--; i = e;
    int ty = d[s] & 31;
    if (ty == 7) { int k = read_sps(&R, d + s, e - s); if (k < 0) bad++; fix_sps(d + s); put(g, d + s, e - s); }
    else if (ty == 8) { int k = read_pps(&R, d + s, e - s); if (k < 0) bad++; if (fix_pps(d + s, e - s)) bad++; put(g, d + s, e - s); }
    else { int k = rc_nal(&R, d + s, e - s, out, sizeof out, 0); if (k < 0) { bad++; if (bad < 4) printf("nal %d type %d size %d failed\n", nal, ty, e - s); } else if (k) { put(g, out, k); in += e - s; ot += k; double q = (double)k / (e - s); if (e - s > 300 && q > worst) worst = q; if (k > big) big = k; } }
    nal++;
  }
  fclose(g); printf("nals %d bad %d in %d out %d (%.3f) worst %.2f biggest %d  %.2fs\n", nal, bad, in, ot, (double)ot / in, worst, big, (double)(clock() - t) / CLOCKS_PER_SEC); return bad != 0;
}
