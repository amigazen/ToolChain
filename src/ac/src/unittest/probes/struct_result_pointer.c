/* static functions with a structure result, called through a pointer */
#include <stdio.h>
struct w { int t[3]; int ch; int prev; short b; };
struct s2 { short a, b; };
union u { int i[4]; char c[16]; };
struct ops {
    struct w (*win)(void *, const int *, const int *, int, int);
    struct s2 (*small)(int, int, char *);
    union u (*un)(long long, short, char *, char *, char *, double);
    struct w (*none)(void);
};
static struct w win(void *c, const int *a, const int *b, int ch, int prev)
{ struct w w; w.t[0] = *(int *) c; w.t[1] = *a; w.t[2] = *b; w.ch = ch; w.prev = prev; w.b = -1; return w; }
static struct s2 small(int a, int b, char *p) { struct s2 s; s.a = a + *p; s.b = b; return s; }
static union u un(long long q, short h, char *a, char *b, char *c, double d)
{ union u u; u.i[0] = (int) (q >> 32); u.i[1] = (int) q + h; u.i[2] = *a * 10000 + *b * 100 + *c; u.i[3] = (int) d; return u; }
static struct w none(void) { struct w w = { { 1, 2, 3 }, 4, 5, 6 }; return w; }
static const struct ops ops = { win, small, un, none };
static void show(struct w w) { printf("%d %d %d %d %d %d\n", w.t[0], w.t[1], w.t[2], w.ch, w.prev, w.b); }
int main(void)
{
    const struct ops *volatile o = &ops; int c = 7, v[2] = { 8, 9 }; struct w w[2]; struct s2 s; union u u; char k[3] = { 1, 2, 3 };
    w[1] = o->win(&c, v, v + 1, 10, 11); show(w[1]); show(win(&c, v + 1, v, 12, 13)); show(o->none());
    s = o->small(20, 30, k); printf("%d %d\n", s.a, s.b); s = small(21, 31, k + 1); printf("%d %d\n", s.a, s.b);
    u = o->un(0x500000006LL, -2, k, k + 1, k + 2, 77.5); printf("%d %d %d %d\n", u.i[0], u.i[1], u.i[2], u.i[3]);
    u = un(0x700000008LL, 3, k + 2, k, k + 1, -8.5); printf("%d %d %d %d\n", u.i[0], u.i[1], u.i[2], u.i[3]);
    return 0;
}
