/* C99 _Bool: every conversion gives 0 or 1. */
#include <stdio.h>
#include <stdbool.h>
struct S { bool f; unsigned a:4; bool b:1; };
static bool g;
static bool ri(int v) { return v; }
static bool rd(double v) { return v; }
static bool rl(long long v) { return v; }
static bool rp(const void *p) { return p; }
static int par(bool b) { return b; }
static int parp(bool b, int *q) { *q = b; return b + 1; }
static bool rf(float f) { return f; }
int main(void)
{
    struct S s; int i, q; bool b, c[3]; volatile int two = 2; volatile double h = 0.25; long long big = 1LL << 40;
    int vals[] = { 0, 1, 2, 256, 65536, -1 };
    s.a = 0; s.b = 0;
    for (i = 0; i < 6; i++) {
        b = vals[i]; s.f = vals[i]; s.b = vals[i]; g = vals[i]; c[i % 3] = vals[i];
        printf("%d%d%d%d%d%d%d%d%d ", b, s.f, s.b, g, c[i % 3], ri(vals[i]), par(vals[i]), (bool) vals[i], parp(vals[i], &q));
        printf("%d%d%d ", !!vals[i], b ? 5 : 6, (int) sizeof b);
    }
    printf("\n%d%d%d%d%d%d%d\n", rd(0.5), rd(0), rl(big), rl(0), rp(&s), rp(0), rf(0.1f));
    b = h; printf("%d", b); b = big; printf("%d", b); b = &s; printf("%d", b); b = (big > 3) + 1; printf("%d\n", b);
    b = 1; b &= two; printf("%d", b); b = 1; b += two; printf("%d", b); b = 0; b |= 6; printf("%d", b); b = 1; b ^= two; printf("%d", b); b ^= 1; printf("%d", b); b = 1; b *= two; printf("%d", b); b -= 1; printf("%d\n", b);
    b = two; if (b == true) printf("eq "); if (b != 1) printf("ne "); printf("%d %d\n", b + 1, b << 3);
    { bool n = two, m = !two, o[2] = { 7, 0 }; struct S t = { 3, 2, 4 }; printf("%d%d%d%d%d%d%d\n", n, m, o[0], o[1], t.f, t.a, t.b); }
    return 0;
}
