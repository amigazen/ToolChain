/* a op= b for every pair of types: the common type, and a stored */
#include <stdio.h>
#define SHOW(x) printf(" %ld", (long) (x))
#define T(N, L, R, ARITH, BITS) static void N(L v, R r, int i) \
{ struct { char pad; L m, a[3]; } s, *p = &s; L x, y; \
  printf(#N); ARITH(+) ARITH(-) ARITH(*) ARITH(/) BITS printf("\n"); }
#define A(op) p->m = v; p->m op##= r; SHOW(p->m); p->a[i] = v; x = p->a[i] op##= r; SHOW(x); y = v; y op##= i ? r : 1; SHOW(y); if ((p->m op##= r) == x) printf("=");
#define B A(%) A(&) A(|) A(^) A(<<) A(>>)
#define I(N, L) T(N##c, L, signed char, A, B) T(N##uc, L, unsigned char, A, B) T(N##s, L, short, A, B) T(N##us, L, unsigned short, A, B) \
  T(N##i, L, int, A, B) T(N##u, L, unsigned, A, B) T(N##q, L, long long, A, B) T(N##uq, L, unsigned long long, A, B) T(N##f, L, float, A, ) T(N##d, L, double, A, )
#define C(N, v, r) N##c(v, r, 1); N##uc(v, r, 1); N##s(v, r, 1); N##us(v, r, 1); N##i(v, r, 1); N##u(v, r, 1); N##q(v, r, 1); N##uq(v, r, 1);
#define CF(N, v, r) N##f(v, r, 1); N##d(v, r, 1);
I(c, signed char) I(uc, unsigned char) I(s, short) I(us, unsigned short) I(n, int) I(u, unsigned) I(q, long long)
T(ff, float, float, A, ) T(fd, float, double, A, ) T(fi, float, int, A, ) T(dd, double, double, A, ) T(df, double, float, A, ) T(du, double, unsigned, A, )
int main(void)
{
    C(c, 7, 3) C(uc, 200, 5) C(s, 300, 7) C(us, 60000, 7) C(n, 70000, 9) C(u, 70001, 11) C(q, 90000, 7)
    cc(-100, 3, 1); si(-20000, 3, 1); ni(-9, 2, 1); usi(60000, 5, 1);
    CF(c, 7, 2.5) CF(uc, 20, 2.5) CF(s, 300, 1.5) CF(us, 300, 1.5) CF(n, 1000, .5) CF(u, 1000, .25) CF(q, 90000, .5)
    ff(300, .5, 1); fd(1000, .1, 1); fi(77, 3, 1); dd(1000, .1, 1); df(1000, .25, 1); du(9, 3, 1);
    return 0;
}
