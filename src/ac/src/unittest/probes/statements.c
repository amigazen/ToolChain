/* Nested cases, case ranges, 64-bit switches, macros, specifier order. */
#include <stdio.h>
static int plus1 = 5, A1 = 40;
#define self self
#define wrap(x) wrap(x + 1)
#define A1 B1 + 1
#define B1 A1
#define ID(x) x
#define STR_(x) #x
#define STR(x) STR_(x)
#define P_ _Pragma("GCC diagnostic push")
#define plus1 plus1 + 1
#define MC(a) (a + mc2)
#define mc2 MC
P_
enum early;
typedef enum early E;
struct withenum { enum { RED = 3, GREEN } col; int v; };
const static int cs = 4;
inline static int is(int x) { return x + 1; }
static int inline si(int x) { return x + 2; }
int const static ics = 9;
static int (wrap)(int x) { return x * 10; }
static int copy(short *d, const short *s, int n)
{
    int k = (n + 7) / 8;
    switch (n & 7) do {
    case 0: *d++ = *s++;
    case 7: *d++ = *s++;
    case 6: *d++ = *s++;
    case 5: *d++ = *s++;
    case 4: *d++ = *s++;
    case 3: *d++ = *s++;
    case 2: *d++ = *s++;
    case 1: *d++ = *s++;
    } while (--k > 0);
    return k;
}
static int nested(int x, int y)
{
    int r = 0;
    switch (x) {
    case 1: if (y) { r += 1; case 2: r += 2; } else r += 4; break;
    case 3: { r += 8; }
    case 4 ... 8: r += 16; if (x == 6) break;
    default: r += 32;
    case 9: r += 64; goto out; out:
    case 10: r += 128;
    }
    return r;
}
static int far(unsigned long long v)
{
    switch (v) {
    case 0x415550522D484452ULL: return 1;
    case 0x4255494C44564552ULL: return 2;
    case (0x7A561F5F04ADULL + (((unsigned long long) (78 << 8) + 77) << 48)): return 3;
    case 3: return 4;
    case 0x100000003ULL: return 5;
    case ~0ULL: return 6;
    default: return 0;
    }
}
static int farb(long long v)
{
    int r = 0;
    switch (v) { case 1LL << 40: r = 1; case -5: r += 2; break; case 1LL << 50 | 7: r = 4; }
    return r;
}
static int pick(int c, int x) { return (c ? is : si)(x); }
static int post(const unsigned char *p) { int c; c = p++[1]; return c * 256 + *p; }
static int par(int n, int a[static 2], int b[const], int c[restrict], int d[n]) { return a[0] + b[1] + c[2] + d[n - 1]; }
static const char *fn(void) { return __func__; }
int main(void)
{
    static const short s[20] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
    static const unsigned long long k[] = { 0x415550522D484452ULL, 0x4255494C44564552ULL, 0x4E4D7A561F5F04ADULL, 3, 0x100000003ULL, ~0ULL, 0xFFFFFFFFULL, 0x415550522D484453ULL };
    int i, j, n, self = 7, and = 1, or = 2;
    short d[24];
    struct withenum w = { GREEN, RED };
    int v[4] = { 1, 2, 3, 4 };

    for (n = 1; n <= 20; n++) {
        for (i = 0; i < 24; i++) d[i] = 0;
        copy(d, s, n);
        for (i = j = 0; i < 24; i++) j += d[i];
        printf("%d ", j);
    }
    printf("\n");
    for (i = 0; i < 12; i++) printf("%d,%d ", nested(i, 0), nested(i, 1));
    printf("\n");
    for (i = 0; i < 8; i++) printf("%d ", far(k[i]));
    printf("%d %d %d %d\n", farb(1LL << 40), farb(-5), farb(1LL << 50 | 7), farb(0xFFFFFFFBLL));
    printf("%d %d %d\n", self, wrap(2), ID(wrap(3)));
    printf("%d %d %s\n", ID(plus1), ID(ID(plus1)), STR(self));
    printf("%s %d %d\n", STR(plus1), (int) sizeof STR(MC(1)) > 8, (int) sizeof STR(wrap(2)) > 11);
    printf("%s %s\n", STR(A1), STR(ID(B1)));
    printf("%d %d\n", A1, ID(A1));
    printf("%d %d %d %d %d %d\n", cs, ics, is(1), si(1), w.col, w.v);
    printf("%d %d %d %d %s %d %d\n", pick(1, 5), pick(0, 5), post((const unsigned char *) "abc"), par(4, v, v, v, v), fn(), and, or);
    return 0;
}
