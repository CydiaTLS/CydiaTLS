/* Integer division helpers: libSystem on iOS 1-4 does not export them. */
typedef unsigned u; typedef unsigned long long ull;
u __udivmodsi4(u n, u d, u *r) {
    u q = 0, m = 0; int i;
    for (i = 31; i >= 0; i--) { m = m << 1 | (n >> i & 1); if (m >= d) { m -= d; q |= 1u << i; } }
    if (r) *r = m;
    return q;
}
u __udivsi3(u a, u b) { return __udivmodsi4(a, b, 0); }
u __umodsi3(u a, u b) { u r; __udivmodsi4(a, b, &r); return r; }
int __divsi3(int a, int b) { u q = __udivsi3(a < 0 ? -(u)a : (u)a, b < 0 ? -(u)b : (u)b); return (a ^ b) < 0 ? (int)-q : (int)q; }
int __modsi3(int a, int b) { u r = __umodsi3(a < 0 ? -(u)a : (u)a, b < 0 ? -(u)b : (u)b); return a < 0 ? (int)-r : (int)r; }
