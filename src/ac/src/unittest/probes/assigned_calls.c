/* the value of an assignment whose right side is a call */
#include <stdio.h>
static int n;
static long long ll(int i) { static long long v[] = { 5, 0x100000000LL, -1, 0, 88244 }; n++; return v[i]; }
static unsigned long long ull(int i) { return (unsigned long long)ll(i); }
static double dd(int i) { static double v[] = { 1.5, -2, 0, 1e10, 7 }; return v[i]; }
static float ff(int i) { return (float)dd(i); }
static unsigned char uc(int i) { return (unsigned char)(240 + i * 3); }
static long long take(long long a, int b) { return a * 10 + b; }
struct s { long long a, b; double d; float f; unsigned char c; };
static void run(struct s *s, long long *p, int i)
{
    long long a, b = 0, c; double d, e; int k; unsigned long long u;
    if ((a = ll(i)) > 0) printf("pos ");
    if ((s->a = ll(i)) < 0) printf("neg ");
    if (!(*p = ll(i))) printf("zero ");
    if ((u = ull(i)) > 88243) printf("big ");
    if ((a = ll(i)) == -1 || (b = ll(i)) != 5) printf("eq ");
    a = b = s->b = ll(i);
    c = (a = ll(i)) + 1;
    k = (int)(b = ll(i));
    printf("%lld %lld %lld ", a, b, c);
    printf("%lld %d\n", take(s->a = ll(i), 3), k);
    if ((d = dd(i)) > 0) printf("dpos ");
    if ((s->d = dd(i)) != 0) printf("dnz ");
    if ((s->f = ff(i)) >= 1) printf("fge ");
    d = e = s->d = dd(i);
    a = (long long)(d = dd(i));
    d += (e = dd(i)) * 2;
    if ((s->c = uc(i)) > 245) printf("uc ");
    k = (s->c = uc(i)) + 1;
    printf("%g %g %lld %d ", d, e, a, k);
    printf("%lld\n", (a = ll(i)) ? (b = ll(i)) : -9LL);
}
int main(void)
{
    struct s s; long long q; int i;
    for (i = 0; i < 5; i++) run(&s, &q, i);
    i = 0;
    while ((q = ll(i)) != 0) i++;
    printf("%d %d\n", i, n);
    return 0;
}
