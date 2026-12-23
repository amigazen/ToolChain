/* op=: the left side is evaluated once, whatever its type */
#include <stdio.h>
static int calls; static int idx(void) { calls++; return 1; }
#define T(N,TY,F) static void N(TY r) { TY a[4] = { 10, 20, 30, 40 }; TY *p = a; int i = 0; \
 a[i++] += r; *p++ *= r; a[idx()] -= r; *++p /= r; p[-idx()] += r; printf("" #N " %d %d %d " F " " F " " F " " F "\n", i, (int) (p - a), calls, a[0], a[1], a[2], a[3]); }
T(f_float,float,"%g") T(f_double,double,"%g") T(f_ll,long long,"%lld") T(f_ull,unsigned long long,"%llu")
T(f_int,int,"%d") T(f_short,short,"%d") T(f_uchar,unsigned char,"%d")
struct b { unsigned a : 5, b : 11; int c; };
static void bf(int r, double d) { struct b b[2] = { { 3, 100, -7 }, { 4, 200, 9 } }; int i = 0; b[i++].b *= r; b[i].c /= r; b[0].a += r; b[1].b %= r; b[0].c *= d; b[idx()].a <<= 1; b[1].a |= 1; printf("bf %d %d %d %d %d %d %d\n", i, b[0].a, b[0].b, b[0].c, b[1].a, b[1].b, b[1].c); }
static void mix(double d, long long q) { int a[3] = { 10, 20, 30 }, i = 0; short s[3] = { 5, 6, 7 }; a[i++] *= d; s[i++] += d; a[idx()] /= d; s[2] *= q; a[2] += q; printf("mix %d %d %d %d %d %d %d\n", i, a[0], a[1], a[2], s[0], s[1], s[2]); }
int main(void) { f_float(2); f_double(2); f_ll(2); f_ull(2); f_int(2); f_short(2); f_uchar(2); bf(3, 1.5); mix(2.5, 3); return 0; }
