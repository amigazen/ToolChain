/* a = b = c for structures, and structures used as values on the way */
#include <stdio.h>
struct q { int num, den; };
struct big { int a[5]; char c; };
struct st { int id; struct q r, avg, third; struct big x, y; };
union u { long long l; struct q q; };
static struct q mk(int n, int d) { struct q r = { n, d }; return r; }
static int sum(struct q v) { return v.num * 100 + v.den; }
static void chain(struct st *s, struct st *t, const struct q *p, int k)
{
    struct q a, b, c;
    union u v, w;
    s->avg = s->r = *p;
    s->third = a = b = mk(3, 4);
    t->x = s->y = s->x;
    c = (k ? a : *p);
    c.num += (a = c).den;
    v = w = *(const union u *)p;
    printf("%d %d %d\n", sum(s->avg), sum(s->r), sum(s->third));
    printf("%d %d %d %d\n", sum(a), sum(b), sum(c), sum(v.q));
    printf("%d %d\n", (s->r = s->third).num, sum(s->avg = a));
    printf("%d %d %d\n", t->x.a[4], t->x.c, s->y.a[0]);
    *(k ? &s->r : &s->avg) = t->r = (struct q){ 8, 9 };
    printf("%d %d %d\n", sum(s->r), sum(s->avg), sum(t->r));
}
int main(void)
{
    static struct st s = { 1, { 2, 3 }, { 4, 5 }, { 6, 7 }, { { 1, 2, 3, 4, 5 }, 'x' } }, t;
    struct q p = { 25, 1 };
    chain(&s, &t, &p, 0);
    chain(&s, &t, &p, 1);
    return 0;
}
