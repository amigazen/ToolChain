/* goto and case labels inside code a constant condition would drop */
#include <stdio.h>
struct s { int pad; int alpha; unsigned char b; }; struct d { unsigned long long flags; double dd; float ff; };
static void nots(struct s *s, struct d *d) { s->alpha &= !!(d->flags & 16); s->alpha |= !d->flags; s->alpha += !d->dd; s->b ^= !!d->ff; s->alpha <<= !!d->flags; s->alpha *= 1 + !d->dd; }
static int g(int a) { return a & 1; }
static int f(int a)
{
    if (a > 13) goto fail;
    if (g(a)) goto in;
    if (a == 8) goto x;
    if (a == 6) goto y;
    return 1;
    if (0) { fail: a += 100; in: if (a) a--; }
    while (0) { x: a += 3; if (a > 50) goto in; }
    if (a == 9) goto x;
    if (1) return a; else { y: return 7; }
}
static int h(int a) { switch (a) { case 1: if (0) { case 2: a = 5; } return a; case 3: while (0) { case 4: a *= 2; } return a; } return 0; }
static int k(int a) { if (a) goto z; for (;0;) { z: return 2; } return 0; }
int main(void)
{
    int i; struct s s = { 0, 3, 1 }; struct d d = { 1ULL << 40, 0, .5f };
    for (i = 0; i < 16; i++) printf("%d %d %d\n", f(i), h(i), k(i & 1));
    nots(&s, &d); printf("%d %d\n", s.alpha, s.b); d.flags = 16; d.dd = 2; s.alpha = 7; nots(&s, &d); printf("%d %d\n", s.alpha, s.b);
    d.flags = 0; nots(&s, &d); printf("%d %d\n", s.alpha, s.b);
    return 0;
}
