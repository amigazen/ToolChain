/*
 * p->i = q->ll with p and q both loaded from memory: the register that
 * held q was freed while the low half of q->ll was still to be read, and
 * p was loaded into it.
 */
#include <stdio.h>

typedef struct { int q[3]; unsigned long long w, h; long long s[4]; } T;
typedef struct { int ty; int w, h; long long l; short k[4]; } P;

static T t1, t2;
static P p1, p2;

void both(T **t, P **p) { (*p)->w = (*t)->w; (*p)->h = (*t)->h; }
void high(T **t, P **p) { (*p)->w = (*t)->w >> 32; (*p)->h = (*t)->h >> 40; }
void mid(T **t, P **p) { (*p)->w = (*t)->w >> 8; (*p)->h = (*t)->s[1] >> 3; }
void arr(int x, T **t, P **p, int i)
{
    p[i]->w = t[i]->w + x;
    p[i]->h = t[1 - i]->s[i + 1];
    p[i]->k[i] = t[i]->h;
}
void addto(T **t, P **p) { (*p)->w += (int) (*t)->w; (*p)->h ^= (int) (*t)->h; }
int same(T **t, P **p) { return (int) (*t)->w == (*p)->w; }
int both2(T **t, T **u) { return (int) (*t)->w - (int) (*u)->h * (int) (*t)->s[2]; }
void copyll(T **t, P **p) { (*p)->l = (*t)->w; }

void show(char *s)
{
    printf("%s %d %d %d %d %d %d %d %d\n", s, p1.ty, p1.w, p1.h, (int) p1.l,
           p1.k[0], p2.w, p2.h, p2.k[1]);
}

int main(void)
{
    T *t[2];
    P *p[2];
    int i;

    t[0] = &t1; t[1] = &t2; p[0] = &p1; p[1] = &p2;
    t1.w = 0x0000001200000340ULL; t1.h = 0x0005600000000078ULL;
    t2.w = 99; t2.h = 1234567;
    for (i = 0; i < 4; i++) {
        t1.s[i] = -1000 * (i + 1);
        t2.s[i] = 7777 + i;
    }
    both(t, p); show("both");
    printf("%d\n", same(t, p));
    high(t, p); show("high");
    mid(t, p); show("mid");
    arr(5, t, p, 0); arr(6, t, p, 1); show("arr");
    addto(t, p); show("addto");
    copyll(t, p); show("copyll");
    printf("%d %d\n", same(t, p), both2(t, t + 1));
    return 0;
}
