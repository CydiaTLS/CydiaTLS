/* Lossless H.264 recoding for old iPhones: Main profile CABAC (I and P slices) -> Baseline CAVLC.
 * Only the entropy coding changes: motion, prediction modes and coefficients are copied, so the picture stays identical and the
 * work is small enough for a 412 MHz ARM. Baseline has no B pictures: each becomes a repeat of the neighbouring picture. It has no
 * weighted prediction either: the weights are left out, which can shift brightness a little during fades.
 * Not supported (rc_nal returns -1): interlace, 8x8 transform, slice groups. */
#include "tables.h"
typedef unsigned char u8; typedef unsigned int u32;
#define RC_MAXMB 1620          /* 720x576; the phones take 640x480 at most */
#define RC_MAXNAL (256 * 1024)

typedef struct { const u8 *p; int n, pos; } Bits;          /* reader over an unescaped NAL, position in bits */
static int gb(Bits *b) { int i = b->pos++, y = i >> 3; return y < b->n ? b->p[y] >> (7 - (i & 7)) & 1 : 0; }
static u32 gbn(Bits *b, int n) { u32 v = 0; while (n--) v = v << 1 | gb(b); return v; }
static u32 gue(Bits *b) { int z = 0; while (!gb(b)) if (++z > 31 || b->pos > b->n * 8) return 0; return z ? (1u << z) - 1 + gbn(b, z) : 0; }
static int gse(Bits *b) { u32 v = gue(b); return v & 1 ? (int)(v + 1) / 2 : -(int)(v / 2); }

typedef struct { u32 *p, *end; u32 acc; int room, over; } Out;   /* whole words; emulation prevention is done afterwards */
static inline void pb(Out *o, u32 v, int n) {               /* n <= 24 */
  int f = o->room; v &= (1u << n) - 1;
  if (n < f) { o->acc = o->acc << n | v; o->room = f - n; return; }
  if (o->p < o->end) *o->p++ = __builtin_bswap32(o->acc << f | v >> (n - f)); else o->over = 1;
  o->acc = v; o->room = f + 32 - n;
}
static u8 *flush(Out *o) { u8 *q = (u8 *)o->p; int k = 32 - o->room; while (k >= 8) { k -= 8; *q++ = o->acc >> k; } return q; }
static void pue(Out *o, u32 v) { int n = 31 - __builtin_clz(++v); if (n > 11) { pb(o, 0, n); pb(o, v >> 12, n - 11); pb(o, v, 12); } else pb(o, v, 2 * n + 1); }
static void pse(Out *o, int v) { pue(o, v > 0 ? 2 * v - 1 : -2 * v); }

typedef struct { int ok, mbw, mbh, fnum_bits, poc_type, poc_bits, delta_zero, refs; } Sps;
typedef struct { int ok, cabac, pic_order, ref0, weighted, bipred, qp, deblock; } Pps;

typedef struct {
  int slice; u8 skip, intra, i4, pcm, cbp, chroma, dc;     /* cbp: luma 4 bits | chroma << 4; dc: coded flags Y,Cb,Cr */
  u8 nnz[24], ref[4], mvd[16][2];                          /* coefficients per 4x4: 16 luma in raster order, 4 Cb, 4 Cr */
} Mb;
typedef struct {
  Sps sps; Pps pps; Mb mb[RC_MAXMB], none; int slice;
  u32 range, off; int bits, ready; const u8 *in, *ie; u32 lps[128]; u8 mps_next[128], lps_next[128], st[460];
  u32 tmp[RC_MAXNAL / 4 + 1]; u8 raw[RC_MAXNAL + 8192];     /* damaged data can be read a little past the end */
} Recoder;

/* ---- CABAC reading ---- */
/* The decoder's registers are kept in local variables inside long loops: LOAD, then DEC and BYPASS, then SAVE. */
#define LOAD u32 R_ = r->range, O_ = r->off; int K_ = r->bits; const u8 *I_ = r->in
#define SAVE (r->range = R_, r->off = O_, r->bits = K_, r->in = I_)
#define FILL if (K_ < 8) { O_ = O_ << 16 | I_[0] << 8 | I_[1]; I_ += 2; K_ += 16; }
#define DEC(ctx) ({ u8 *c_ = (ctx); u32 s_ = *c_, l_ = r->lps[s_] >> (R_ >> 3 & 24) & 255, g_ = R_ - l_; int v_ = s_ & 1; FILL \
  if (O_ < g_ << K_) { if (g_ < 256) { g_ <<= 1; K_--; } R_ = g_; *c_ = r->mps_next[s_]; } \
  else { O_ -= g_ << K_; int n_ = __builtin_clz(l_) - 23; R_ = l_ << n_; K_ -= n_; *c_ = r->lps_next[s_]; v_ ^= 1; } v_; })
#define BYPASS ({ FILL K_--; u32 g_ = R_ << K_; int v_ = O_ >= g_; if (v_) O_ -= g_; v_; })
static void tables(Recoder *r) {                            /* state: index << 1 | most probable value */
  int s; for (s = 0; s < 128; s++) { const u8 *l = LPS[s >> 1]; int v = s & 1; r->lps[s] = l[0] | l[1] << 8 | l[2] << 16 | (u32)l[3] << 24;
    r->mps_next[s] = NEXT[s >> 1][1] << 1 | v; r->lps_next[s] = s >> 1 ? NEXT[s >> 1][0] << 1 | v : v ^ 1; } r->ready = 1;
}
static __attribute__((noinline)) int dec(Recoder *r, int c) { LOAD; int v = DEC(r->st + c); SAVE; return v; }
static int bypass(Recoder *r) { LOAD; int v = BYPASS; SAVE; return v; }
static int terminate(Recoder *r) { { LOAD; FILL SAVE; } r->range -= 2; if (r->off >= r->range << r->bits) return 1; if (r->range < 256) { r->range <<= 1; r->bits--; } return 0; }
static void cabac_start(Recoder *r, const u8 *p) { r->in = p; r->off = 0; r->bits = -9; r->range = 510; while (r->bits < 8) { r->off = r->off << 8 | *r->in; r->in++; r->bits += 8; } }

/* ---- coefficients ---- */
static const u8 ZX[16] = {0,1,0,1,2,3,2,3,0,1,0,1,2,3,2,3}, ZY[16] = {0,0,1,1,0,0,1,1,2,2,3,3,2,2,3,3};
static const short SIG[5] = {105, 120, 134, 149, 152}, LAST[5] = {166, 181, 195, 210, 213}, ABS[5] = {227, 237, 247, 257, 266};

static int coeffs(Recoder *r, int cat, int max, int *lev, u8 *pos) {   /* highest frequency first; returns the count */
  u8 idx[16], *sig = r->st + SIG[cat], *last = r->st + LAST[cat], *ab = r->st + ABS[cat]; int n = 0, i, k, gt = 0, eq = 1, top = 4 - (cat == 3); LOAD;
  for (i = 0; i < max - 1; i++) { k = cat == 3 && i > 2 ? 2 : i; if (DEC(sig + k)) { idx[n++] = i; if (DEC(last + k)) break; } }
  if (i == max - 1) idx[n++] = i;
  for (i = 0; i < n; i++) {
    int v = 1; pos[i] = idx[n - 1 - i];
    if (DEC(ab + (gt ? 0 : eq))) {
      u8 *c = ab + 5 + (gt < top ? gt : top); v = 2; while (v < 15 && DEC(c)) v++;
      if (v == 15) { int e = 0; while (e < 16 && BYPASS) { v += 1 << e; e++; } while (e--) v += BYPASS << e; }
      gt++;
    } else if (eq < 4) eq++;
    lev[i] = BYPASS ? -v : v;
  }
  SAVE; return n;
}
static void put_block(Out *o, int nc, int max, int n, const int *lev, const u8 *pos) {
  int t1 = 0, i, sl, tab = nc < 0 ? 4 : nc < 2 ? 0 : nc < 4 ? 1 : nc < 8 ? 2 : 3, zl;
  while (t1 < 3 && t1 < n && (lev[t1] == 1 || lev[t1] == -1)) t1++;
  pb(o, TOKEN[tab][n][t1][0], TOKEN[tab][n][t1][1]); if (!n) return;
  for (i = 0; i < t1; i++) pb(o, lev[i] < 0, 1);
  sl = n > 10 && t1 < 3;
  for (; i < n; i++) {
    int v = lev[i], a = v < 0 ? -v : v, c = 2 * a - 2 + (v < 0), e; if (i == t1 && t1 < 3) c -= 2;
    if (!sl) { if (c < 14) pb(o, 1, c + 1); else if (c < 30) { pb(o, 1, 15); pb(o, c - 14, 4); } else { e = c - 30; if (e > 4095) e = 4094 + (e & 1); pb(o, 1, 16); pb(o, e, 12); } }
    else if (c < 15 << sl) { pb(o, 1, (c >> sl) + 1); pb(o, c, sl); }
    else { e = c - (15 << sl); if (e > 4095) e = 4094 + (e & 1); pb(o, 1, 16); pb(o, e, 12); }
    if (!sl) sl = 1; if (a > 3 << (sl - 1) && sl < 6) sl++;
  }
  zl = pos[0] + 1 - n;
  if (n < max) { if (nc < 0) pb(o, ZEROSDC[n][zl][0], ZEROSDC[n][zl][1]); else pb(o, ZEROS[n][zl][0], ZEROS[n][zl][1]); }
  for (i = 0; i < n - 1 && zl > 0; i++) { int run = pos[i] - pos[i + 1] - 1; pb(o, RUN[zl > 6 ? 7 : zl][run][0], RUN[zl > 6 ? 7 : zl][run][1]); zl -= run; }
}
/* One block: read its coded flag and coefficients with CABAC, write it with CAVLC. b: raster 4x4 index for AC and 4x4 blocks. */
static void block(Recoder *r, Out *o, Mb *m, const Mb *A, const Mb *B, int cat, int b, int max) {
  int lev[16], n = 0, a, t, nc = -1, un = m->intra, *l = lev; u8 pos[16];
  if (cat == 0) { a = A ? A->dc & 1 : un; t = B ? B->dc & 1 : un; }
  else if (cat == 3) { a = A ? A->dc >> (1 + b) & 1 : un; t = B ? B->dc >> (1 + b) & 1 : un; }
  else {
    int x, y, w, base; if (cat == 4) { base = 16 + (b & 4); x = b & 1; y = b >> 1 & 1; w = 2; } else { base = 0; x = b & 3; y = b >> 2; w = 4; }
    a = x ? m->nnz[base + y * w + x - 1] : A ? A->nnz[base + y * w + w - 1] : -1;
    t = y ? m->nnz[base + (y - 1) * w + x] : B ? B->nnz[base + (w - 1) * w + x] : -1;
    nc = a < 0 ? (t < 0 ? 0 : t) : t < 0 ? a : (a + t + 1) >> 1;
    a = a < 0 ? un : a != 0; t = t < 0 ? un : t != 0;
  }
  if (cat == 0) { int p = A ? A->nnz[3] : -1, q = B ? B->nnz[12] : -1; nc = p < 0 ? (q < 0 ? 0 : q) : q < 0 ? p : (p + q + 1) >> 1; }
  if (dec(r, 85 + cat * 4 + a + 2 * t)) n = coeffs(r, cat, max, l, pos);
  if (cat == 0) m->dc |= n != 0; else if (cat == 3) m->dc |= (n != 0) << (1 + b); else m->nnz[(cat == 4 ? 16 : 0) + b] = n;
  put_block(o, nc, max, n, l, pos);
}

/* ---- macroblocks ---- */
static const u8 CBP_INTRA[48] = {47,31,15,0,23,27,29,30,7,11,13,14,39,43,45,46,16,3,5,10,12,19,21,26,28,35,37,42,44,1,2,4,8,17,18,20,24,6,9,22,25,32,33,34,36,40,38,41};
static const u8 CBP_INTER[48] = {0,16,1,2,4,8,32,3,5,10,12,15,47,7,11,13,14,6,9,31,35,37,42,44,33,34,36,40,39,43,45,46,17,18,20,24,19,21,26,28,23,27,29,30,22,25,38,41};
static int intra_type(Recoder *r, int base, int islice, const Mb *A, const Mb *B) {
  int c = base, t;
  if (islice) { if (!dec(r, base + (A && !A->i4) + (B && !B->i4))) return 0; c += 2; } else if (!dec(r, base)) return 0;
  if (terminate(r)) return 25;
  t = 1 + 12 * dec(r, c + 1); if (dec(r, c + 2)) t += 4 + 4 * dec(r, c + 2 + islice);
  t += 2 * dec(r, c + 3 + islice); return t + dec(r, c + 3 + 2 * islice);
}
static int read_mvd(Recoder *r, int c, int sum) {
  int v, k; if (!dec(r, c + (sum < 3 ? 0 : sum < 33 ? 1 : 2))) return 0;
  v = 1; c += 3; while (v < 9 && dec(r, c)) { if (v < 4) c++; v++; }
  if (v >= 9) { k = 3; while (bypass(r) && k < 20) { v += 1 << k; k++; } while (k--) v += bypass(r) << k; }
  return bypass(r) ? -v : v;
}
static void part(Recoder *r, Out *o, Mb *m, const Mb *A, const Mb *B, int x, int y, int w, int h) {
  const u8 *a = x ? m->mvd[y * 4 + x - 1] : A ? A->mvd[y * 4 + 3] : r->none.mvd[0], *b = y ? m->mvd[(y - 1) * 4 + x] : B ? B->mvd[12 + x] : r->none.mvd[0];
  int dx = read_mvd(r, 40, a[0] + b[0]), dy = read_mvd(r, 47, a[1] + b[1]), i, j, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy; pse(o, dx); pse(o, dy);
  if (ax > 100) ax = 100; if (ay > 100) ay = 100;
  for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) { m->mvd[j * 4 + i][0] = ax; m->mvd[j * 4 + i][1] = ay; }
}
static int read_ref(Recoder *r, Mb *m, const Mb *A, const Mb *B, int b) {
  int a = b & 1 ? m->ref[b - 1] : A ? A->ref[b + 1] : 0, t = b & 2 ? m->ref[b - 2] : B ? B->ref[b + 2] : 0, c = (a > 0) + 2 * (t > 0), v = 0;
  while (v < 32 && dec(r, 54 + c)) { v++; c = (c >> 2) + 4; } return v;
}
static void put_ref(Out *o, int v, int n) { if (n == 2) pb(o, !v, 1); else pue(o, v); }
static void zero(void *p, int n) { u32 *q = p; for (n >>= 2; n--;) *q++ = 0; }

static int slice_data(Recoder *r, Out *o, int first, int islice, int nref) {
  int at = first, total = r->sps.mbw * r->sps.mbh, w = r->sps.mbw, run = 0, dqp = 0, i, j, k;
  for (;;) {
    if (at >= total || r->in > r->ie + 4 || o->over) return -1;
    Mb *m = &r->mb[at]; const Mb *A = at % w && m[-1].slice == r->slice ? m - 1 : 0, *B = at >= w && m[-w].slice == r->slice ? m - w : 0;
    int type, i16 = 0, pcm = 0, ptype = -1, cbp; zero((char *)m, sizeof *m); m->slice = r->slice;
    if (!islice && dec(r, 11 + (A && !A->skip) + (B && !B->skip))) { m->skip = 1; run++; dqp = 0; goto next; }
    if (!islice) { pue(o, run); run = 0; }
    if (islice) type = intra_type(r, 3, 1, A, B);
    else if (!dec(r, 14)) { ptype = !dec(r, 15) ? 3 * dec(r, 16) : 2 - dec(r, 17); type = -1; }
    else type = intra_type(r, 17, 0, A, B);
    if (ptype >= 0) {
      pue(o, ptype);
      if (ptype == 3) {
        int sub[4], ref[4];
        for (i = 0; i < 4; i++) { sub[i] = dec(r, 21) ? 0 : !dec(r, 22) ? 1 : dec(r, 23) ? 2 : 3; pue(o, sub[i]); }
        if (nref > 1) for (i = 0; i < 4; i++) { ref[i] = read_ref(r, m, A, B, i); m->ref[i] = ref[i]; put_ref(o, ref[i], nref); }
        for (i = 0; i < 4; i++) { int x = (i & 1) * 2, y = i & 2;
          if (!sub[i]) part(r, o, m, A, B, x, y, 2, 2);
          else if (sub[i] == 1) { part(r, o, m, A, B, x, y, 2, 1); part(r, o, m, A, B, x, y + 1, 2, 1); }
          else if (sub[i] == 2) { part(r, o, m, A, B, x, y, 1, 2); part(r, o, m, A, B, x + 1, y, 1, 2); }
          else for (j = 0; j < 4; j++) part(r, o, m, A, B, x + (j & 1), y + (j >> 1), 1, 1); }
      } else {
        int n = ptype ? 2 : 1;
        if (nref > 1) for (i = 0; i < n; i++) { int b = ptype == 1 ? i * 2 : i; k = read_ref(r, m, A, B, b); m->ref[b] = k; if (ptype != 1) m->ref[b + 2] = k; if (ptype != 2) m->ref[b + 1] = k; if (!ptype) m->ref[3] = k; put_ref(o, k, nref); }
        for (i = 0; i < n; i++) if (!ptype) part(r, o, m, A, B, 0, 0, 4, 4); else if (ptype == 1) part(r, o, m, A, B, 0, i * 2, 4, 2); else part(r, o, m, A, B, i * 2, 0, 2, 4);
      }
    } else {
      m->intra = 1; pue(o, type + (islice ? 0 : 5));
      if (type == 25) {
        /* Raw samples: they start at the next whole byte after the arithmetic decoder's last bit. */
        int used = (int)(r->in - r->raw) * 8 - r->bits + 7; const u8 *s = r->raw + (used + 7) / 8; if (s + 384 > r->ie) return -1;
        if (o->room & 7) pb(o, 0, o->room & 7); for (i = 0; i < 384; i++) pb(o, s[i], 8);
        cabac_start(r, s + 384); pcm = m->pcm = 1; m->cbp = 0x2f; m->dc = 7; for (i = 0; i < 24; i++) m->nnz[i] = 16; dqp = 0; goto next;
      }
      if (!type) { m->i4 = 1; for (i = 0; i < 16; i++) if (dec(r, 68)) pb(o, 1, 1); else { k = dec(r, 69); k |= dec(r, 69) << 1; k |= dec(r, 69) << 2; pb(o, k, 4); } } else i16 = 1;
      k = dec(r, 64 + (A && A->chroma) + (B && B->chroma)); if (k && dec(r, 67)) k = 2 + dec(r, 67); m->chroma = k; pue(o, k);
    }
    if (i16) cbp = (type >= 13 ? 15 : 0) | ((type - 1) / 4 % 3) << 4;
    else {
      const u8 *t = m->intra ? CBP_INTRA : CBP_INTER; cbp = 0;
#define Z(M, bit) ((M) && !((M)->cbp >> (bit) & 1))
      cbp |= dec(r, 73 + Z(A, 1) + 2 * Z(B, 2)); cbp |= dec(r, 73 + !(cbp & 1) + 2 * Z(B, 3)) << 1; cbp |= dec(r, 73 + Z(A, 3) + 2 * !(cbp & 1)) << 2; cbp |= dec(r, 73 + !(cbp & 4) + 2 * !(cbp & 2)) << 3;
      int a = A ? A->cbp >> 4 : 0, b = B ? B->cbp >> 4 : 0;
      if (dec(r, 77 + (a != 0) + 2 * (b != 0))) cbp |= 16 << dec(r, 81 + (a == 2) + 2 * (b == 2));
      for (i = 0; t[i] != cbp; i++) ; pue(o, i);
    }
    m->cbp = cbp;
    if (cbp || i16) {
      int c = dqp != 0, v = 0; while (v < 104 && dec(r, 60 + c)) { c = 2 + (c >> 1); v++; } dqp = v & 1 ? (v + 1) / 2 : -(v / 2); pse(o, dqp);
      if (i16) block(r, o, m, A, B, 0, 0, 16);
      for (i = 0; i < 16; i++) if (cbp >> (i >> 2) & 1) block(r, o, m, A, B, i16 ? 1 : 2, ZY[i] * 4 + ZX[i], i16 ? 15 : 16);
      if (cbp >> 4) { block(r, o, m, A, B, 3, 0, 4); block(r, o, m, A, B, 3, 1, 4); }
      if (cbp >> 4 == 2) for (i = 0; i < 8; i++) block(r, o, m, A, B, 4, i, 15);
    } else dqp = 0;
next:
    at++; (void)pcm;
    if (terminate(r)) { if (!islice && run) pue(o, run); return at; }
  }
}

/* ---- parameter sets and slice headers ---- */
static int unescape(const u8 *s, int n, u8 *d) { int i, k = 0, z = 0; for (i = 0; i < n; i++) { if (z >= 2 && s[i] == 3) { z = 0; continue; } z = s[i] ? 0 : z + 1; d[k++] = s[i]; } return k; }
static int escape(const u8 *s, int n, u8 *d, int cap) { int i, k = 0, z = 0; for (i = 0; i < n; i++) { if (k + 2 > cap) return -1; if (z >= 2 && s[i] <= 3) { d[k++] = 3; z = 0; } d[k++] = s[i]; z = s[i] ? 0 : z + 1; } return k; }
static int read_sps(Recoder *r, const u8 *s, int n) {
  u8 t[256]; Bits b = {t, 0, 0}; Sps *q = &r->sps; int i, k, prof; if (n > 256) return -1; q->ok = 0; b.n = unescape(s, n, t);
  gbn(&b, 8); prof = gbn(&b, 8); gbn(&b, 16); gue(&b); if (prof != 66 && prof != 77 && prof != 88) return -1;
  q->fnum_bits = gue(&b) + 4; q->poc_type = gue(&b); q->poc_bits = 0; q->delta_zero = 0;
  if (!q->poc_type) q->poc_bits = gue(&b) + 4; else if (q->poc_type == 1) { q->delta_zero = gb(&b); gse(&b); gse(&b); k = gue(&b); for (i = 0; i < k && i < 256; i++) gse(&b); }
  q->refs = gue(&b); gb(&b); q->mbw = gue(&b) + 1; q->mbh = gue(&b) + 1; if (!gb(&b)) return -1;
  if (q->mbw < 1 || q->mbh < 1 || q->mbw > 120 || q->mbh > 120 || q->mbw * q->mbh > RC_MAXMB) return -1; q->ok = 1; return prof;
}
static int read_pps(Recoder *r, const u8 *s, int n) {
  u8 t[256]; Bits b = {t, 0, 0}; Pps *q = &r->pps; if (n > 256) return -1; q->ok = 0; b.n = unescape(s, n, t);
  gbn(&b, 8); gue(&b); gue(&b); q->cabac = gb(&b); q->pic_order = gb(&b); if (gue(&b)) return -1;
  q->ref0 = gue(&b) + 1; gue(&b); q->weighted = gb(&b); q->bipred = gbn(&b, 2); q->qp = 26 + gse(&b); gse(&b); gse(&b); q->deblock = gb(&b); gb(&b); if (gb(&b)) return -1;
  int e = b.n * 8; while (e > b.pos && !(t[(e - 1) >> 3] >> (7 - ((e - 1) & 7)) & 1)) e--; if (e - 1 > b.pos) return -1;   /* 8x8 transform or matrices follow */
  q->ok = 1; return q->cabac;
}
/* The same parameter sets, relabelled: Baseline, no CABAC, no weights. In place; the length does not change. */
static void fix_sps(u8 *s) { s[1] = 66; s[2] = 0xc0 | (s[2] & 0x3f); }
static int fix_pps(u8 *s, int n) { int i; u8 t[256]; Bits b = {t, 0, 0}; b.n = unescape(s, n, t); if (b.n != n) return -1; gbn(&b, 8); gue(&b); gue(&b); s[b.pos >> 3] &= ~(128 >> (b.pos & 7));
  gb(&b); gb(&b); gue(&b); gue(&b); gue(&b); for (i = 0; i < 3; i++, b.pos++) s[b.pos >> 3] &= ~(128 >> (b.pos & 7)); return 0; }

/* hold: write a P picture as a plain repeat (used when its recoded size does not fit).
 * One NAL unit without its length. Returns the new size, 0 to leave it out, -1 if it cannot be recoded. */
static int rc_nal(Recoder *r, const u8 *s, int n, u8 *out, int cap, int hold) {
  int type = n ? s[0] & 31 : 0, i, k, p, islice, nref, first, qp, idr = type == 5; Bits b; Out o = {r->tmp, r->tmp + RC_MAXNAL / 4, 0, 32, 0};
  if (type != 1 && type != 5) return type >= 2 && type <= 4 ? -1 : 0;
  if (!r->sps.ok || !r->pps.ok || n > RC_MAXNAL) return -1;
  b.p = r->raw; b.n = unescape(s, n, r->raw); b.pos = 8;
#define UE(v) (k = gue(&b), pue(&o, k), v = k)
#define SE(v) (p = gse(&b), pse(&o, p), v = p)
#define U(n) (k = gbn(&b, n), pb(&o, k, n), k)
  pb(&o, s[0], 8); UE(first); k = gue(&b); islice = k % 5 == 2; int bs = k % 5 == 1; if (k % 5 > 2) return -1; if (bs && first) return 0; pue(&o, bs ? 5 : k); UE(k); U(r->sps.fnum_bits); if (idr) UE(k);
  if (!r->sps.poc_type) { U(r->sps.poc_bits); if (r->pps.pic_order) SE(i); } else if (r->sps.poc_type == 1 && !r->sps.delta_zero) { SE(i); if (r->pps.pic_order) SE(i); }
  nref = r->pps.ref0;
  if (bs) { gb(&b); if (gb(&b)) { gue(&b); gue(&b); } for (p = 0; p < 2; p++) if (gb(&b)) for (i = 0; i < 66 && gue(&b) != 3; i++) gue(&b); if (r->pps.bipred == 1 && s[0] >> 5 & 3) return -1; pb(&o, 1, 1); pue(&o, 0); pb(&o, 0, 1); }
  if (!islice && !bs) {
    if (U(1)) { UE(nref); nref++; }
    if (U(1)) for (i = 0; i < 66; i++) { int op; UE(op); if (op == 3) break; UE(k); }
    if (r->pps.weighted) { gue(&b); gue(&b); for (i = 0; i < nref && i < 32; i++) { if (gb(&b)) { gse(&b); gse(&b); } if (gb(&b)) { gse(&b); gse(&b); gse(&b); gse(&b); } } }
  }
  if (s[0] >> 5 & 3) { if (idr) U(2); else if (U(1)) for (i = 0; i < 66; i++) { int op; UE(op); if (!op) break; if (op != 5) UE(k); if (op == 3) UE(k); } }
  if (bs) { pse(&o, 0); if (r->pps.deblock) pue(&o, 1); pue(&o, r->sps.mbw * r->sps.mbh); goto end; }
  int idc = 0; if (r->pps.cabac && !islice) { idc = gue(&b) + 1; if (idc > 3) return -1; }
  SE(qp); qp += r->pps.qp; if (r->pps.deblock) { UE(i); if (i != 1) { SE(i); SE(i); } }
  if (b.pos > b.n * 8 || nref > 32) return -1;
  if (hold) { if (islice || first) return -1; pue(&o, r->sps.mbw * r->sps.mbh); goto end; }
  if (!r->pps.cabac) { while (b.pos < b.n * 8) U(1); goto finish; }
  while (b.pos & 7) gb(&b);
  qp = qp < 0 ? 0 : qp > 51 ? 51 : qp;
  for (i = 0; i < 460; i++) { int v = (CTX[i][idc][0] * qp >> 4) + CTX[i][idc][1]; v = v < 1 ? 1 : v > 126 ? 126 : v; r->st[i] = v <= 63 ? (63 - v) << 1 : (v - 64) << 1 | 1; }
  r->ie = r->raw + b.n; for (i = 0; i < 8; i++) r->raw[b.n + i] = 0; if (!r->ready) tables(r); r->slice++; cabac_start(r, r->raw + (b.pos >> 3));
  if (slice_data(r, &o, first, islice, nref) < 0) return -1;
end:
  pb(&o, 1, 1); if (o.room & 7) pb(&o, 0, o.room & 7);
finish:
  if (o.over) return -1; return escape((u8 *)r->tmp, flush(&o) - (u8 *)r->tmp, out, cap);
}
