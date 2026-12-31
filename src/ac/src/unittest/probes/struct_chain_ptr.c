/*
 * o->st->sar = o->par->sar = s;  With the address of o->st in A0, the
 * inner copy pushed its own two addresses, pushed A0 to get a register,
 * and then popped them in the wrong order: it wrote to o->st itself.
 */
#include <stdio.h>
#include <string.h>

typedef struct { int num, den; } Q;
typedef struct { int w[9]; } BIG;           /* copied by a loop */
typedef struct { char c[7]; } ODD;
typedef struct { int a, index, id; Q sar; BIG big; ODD odd; int end; } ST;
typedef struct { ST *st, *par; int i; } OST;

static ST x[4], y[4];

void two(OST *o, Q *q) { Q s; s = *q; o->st->sar = o->par->sar = s; }
void ptr(OST *o, Q *q) { o->st->sar = o->par->sar = *q; }
void three(OST *o, OST *p, OST *r)
{
    Q s;

    s = r->par->sar;
    o->st->sar = p->st->sar = o->par->sar = p->par->sar = s;
}
void loop(OST *o, BIG *b) { BIG s; s = *b; o->st->big = o->par->big = s; }
void odd(OST *o, ODD *b) { ODD s; s = *b; o->st->odd = o->par->odd = s; }
int within(OST *o, int n, BIG *b)
{
    BIG s;

    s = *b;
    return (n * o->i + 1) + (o->st->big = o->par->big = s).w[n & 7] * (n + o->i);
}
void indexed(OST *o, int i, int j)
{
    Q s;

    s.num = i; s.den = j;
    o->st[i].sar = o->par[j].sar = s;
    x[j].sar = o->st[i].sar = y[i].sar = s;
}

void show(char *name)
{
    int i, j;
    unsigned long h = 0;

    for (i = 0; i < 4; i++) {
        h = h * 31 + x[i].a + x[i].index * 3 + x[i].id * 5 + x[i].end * 7;
        h = h * 31 + y[i].a + y[i].index * 3 + y[i].id * 5 + y[i].end * 7;
        h = h * 31 + x[i].sar.num + x[i].sar.den * 3;
        h = h * 31 + y[i].sar.num + y[i].sar.den * 3;
        for (j = 0; j < 9; j++)
            h = h * 31 + x[i].big.w[j] + y[i].big.w[j] * 3;
        for (j = 0; j < 7; j++)
            h = h * 31 + x[i].odd.c[j] + y[i].odd.c[j] * 3;
        h &= 0xffffffffUL;
    }
    printf("%s %d:%d %d:%d %d %d %08lx\n", name, x[0].sar.num, x[0].sar.den,
           y[0].sar.num, y[0].sar.den, x[0].index, y[0].index, h);
}

int main(void)
{
    OST o, p;
    Q q;
    BIG b;
    ODD c;
    int i;

    for (i = 0; i < 4; i++) {
        x[i].a = y[i].a = 100 + i;
        x[i].index = y[i].index = i;
        x[i].id = y[i].id = 7 * i;
        x[i].end = y[i].end = 1000 * i;
    }
    o.st = &x[0]; o.par = &y[0]; o.i = 2;
    p.st = &x[1]; p.par = &y[1]; p.i = 3;
    q.num = 3; q.den = 4;
    for (i = 0; i < 9; i++)
        b.w[i] = i * i + 1;
    strcpy(c.c, "abcdef");
    two(&o, &q); show("two");
    q.num = 16; q.den = 9;
    ptr(&p, &q); show("ptr");
    q.num = 5;
    two(&p, &q);
    three(&o, &p, &p); show("three");
    loop(&o, &b); show("loop");
    odd(&o, &c); show("odd");
    b.w[3] = 77;
    printf("%d\n", within(&p, 3, &b)); show("within");
    indexed(&o, 2, 3); show("indexed");
    return 0;
}
