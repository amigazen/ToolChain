/* temporaries live across branches, indexes in D0, sizes of arguments */
#include <stdio.h>
typedef struct { unsigned long long h[40]; double d[8]; } V;
static V v;
static int calls;
static int yes(int x) { calls++; return x > 2; }
static int sum(int a, int b, int c, int d) { return a * 1000 + b * 100 + c * 10 + d; }
static void hist(V *p, short *s, int n) { int i; for (i = 0; i < n; i++) p->h[s[i] + 3]++; }
static void hdn(V *p, short *s, int n) { int i; for (i = 0; i < n; i++) p->h[s[i] + 3]--; }
static double pick(V *p, int c, int i, double *q) { return c ? p->d[(int)(q[0] * i)] : q[1]; }
static const char *msg(int a, int b) { return "abcdefghijklmnop" + (a || yes(b)) * 6 + !(a && yes(b)) * 2; }
static int cmp(unsigned a, unsigned *b) { return sum(1, a <= *b, a > *b, 4) + sum(a < *b, 2, a >= *b, 1); }
static int uadd(unsigned a, unsigned b, unsigned char *c, unsigned short *s)
{ return sum(0, a + b, b - a, *c += 1) + sum(0, *s -= 2, a ? 1 : 2, b >= a); }
static long long mix(int a, int b, long long *t) { return t[a] + ((a || yes(b)) ? t[b] : t[0]) * (t[1] < t[2] || b); }
static int sw(int n)
{
    int r = 0;
    switch (n) { case 0: r = 5; case 1: r += 2; break; case 2: r = 7; break; case 3: r = 1; break;
                 case 4: return 9; case 5: r = 11; break; case 6: r = 3; default: r += 40; }
    return r;
    r = 99; goto x;
x:  return r;
}
int main(void)
{
    short s[6] = { 1, 1, 30, -3, 1, 30 }; double q[2] = { 2.0, 7.5 }; unsigned b = 5; int i;
    unsigned char c = 7; unsigned short w = 9; long long t[4] = { 5, 1LL << 33, 1LL << 34, -8 };
    v.h[4] = 0xffffffffULL; v.h[0] = 0;
    hist(&v, s, 6);
    for (i = 0; i < 40; i++) if (v.h[i]) printf("%d %lx %lx\n", i, (unsigned long)(v.h[i] >> 32), (unsigned long)(v.h[i] & 0xffffffffUL));
    hdn(&v, s, 6); printf("%lx %d\n", (unsigned long)v.h[4], v.h[33] == 0);
    for (i = 0; i < 8; i++) v.d[i] = i * 1.25;
    printf("%.2f %.2f %.2f\n", pick(&v, 1, 3, q), pick(&v, 0, 3, q), pick(&v, 1, 1, q));
    for (i = 0; i < 4; i++) printf("%s %s\n", msg(0, i), msg(i, 3));
    printf("%d %d %d\n", cmp(5, &b), cmp(6, &b), cmp(4, &b));
    i = uadd(3, 4, &c, &w); printf("%d %d %d\n", i, c, w);
    for (i = 0; i < 4; i++) printf("%ld %ld\n", (long)(mix(i, 3 - i, t) >> 20), (long)(mix(i, 3 - i, t) & 0xffff));
    for (i = -1; i < 9; i++) printf("%d ", sw(i));
    printf("%d\n", calls);
    return 0;
}
