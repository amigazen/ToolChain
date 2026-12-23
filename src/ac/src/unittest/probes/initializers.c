/* Designators, compound literals, anonymous members, brace elision. */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
typedef struct { int a, b; } P;
typedef struct { P p; int c; union { long long m; int i; const char *s; } u; short q[3]; char n[5]; } B;
typedef struct { int k; union { int x; struct { short lo, hi; }; }; struct { int y; char z; }; unsigned f:3, g:7; int last; } An;
typedef struct { unsigned char a:3, b:5; unsigned char c; unsigned short d:4, e:12; int t; } Bf;
typedef struct Node { const struct Node *next; const int *v; int n; } Node;
struct flex { int n; short d[]; };

static B s1 = { .p.b = 2, .p.a = 1, .u.i = 7, .q[2] = 9, .q[0] = 3, .n = "abcde", .c = -1 };
static B s2 = { .p.a = 5, 6, 7, { 1LL << 40 }, 1, 2, .n = { 'x', [3] = 'y' } };
static B s3[] = { [2] = { .c = 4 }, [0] = { { 1, 2 }, 3, { .s = "str" }, { 4 } }, { 8, 9 } };
static B s4[2] = { 1, 2, 3, { 4 }, 5, 6, 7, "ab", { { 10 } } };
static int s5[] = { [4] = 1, 2, [1] = 3, 4, [8 ... 10] = 5, 6 };
static P s6[3] = { [0 ... 2] = { 1, 2 }, [1].b = 7 };
static An a1 = { 1, { 0x20002 }, { 3, 4 }, 5, 100, 6 }, a2 = { .hi = 3, .lo = 2, .z = 'q', .g = 9, .last = 1, .k = 8 };
static Bf b1 = { 5, 17, 200, 9, 3000, 77 };
static const Node n1 = { &(const Node){ &(const Node){ NULL, (const int[]){ 1, 2, 3 }, 3 }, (const int[]){ 4 }, 1 }, NULL, 0 };
static P s7 = (P){ 3, 4 }, *s8 = &(P){ 5, 6 };
static P s9[] = { (P){ 1, 2 }, { 3, 4 }, (P){ .b = 5 } };
static struct flex fl = { 3, { 7, 8, 9 } };
static const char *names[] = { [1] = "one", [3] = "three", [0] = "zero" };
static char grid[][4] = { "ab", { 'c' }, "wxyz" };
static P over = { .a = 1, .a = 2, .b = 3 };
static union { char c[4]; int i; } un = { .i = 1, .c = { 9 } };
static int *addr[] = { &s5[4], s5 + 2, &s6[1].b, (int *) ((char *) s5 + 8) };
static double dt[] = { [1] = 1.5, 2, [0] = -1 };
static float ft[2][2] = { { 1 }, { [1] = 2.5f } };
static unsigned char bt[] = { (unsigned char)(1.5 * 3), 300 & 255, (1.0 == 1.0) + 1 };
static _Bool bo[] = { 256, 0, 2, 0.5, 0.0 };
static int big[20000] = { [19999] = 5, [10] = 1 };
static int *bigp = &big[19999];

static void pb(const char *t, const B *b)
{
    int i;
    printf("%s %d %d %d %d %d %d %d ", t, b->p.a, b->p.b, b->c, b->u.m != 0, b->q[0], b->q[1], b->q[2]);
    for (i = 0; i < 5; i++) printf("%d,", b->n[i]);
    printf("\n");
}
static void pa(const char *t, const An *a)
{
    printf("%s %d %d %d %d %d %d %d %d\n", t, a->k, a->lo, a->hi, a->y, a->z, a->f, a->g, a->last);
}
static void pi(const char *t, const int *p, int n)
{
    printf("%s", t); while (n-- > 0) printf(" %d", *p++); printf("\n");
}
static void dirty(int n) { volatile char b[600]; int i; for (i = 0; i < 600; i++) b[i] = (char) (n + i); }
static P mk(int a) { P p; p.a = a; p.b = -a; return p; }
static int sum(const int *p, int n) { int s = 0; while (n--) s = s * 3 + *p++; return s; }
static int sumn(const Node *p) { int s = 0; for (; p; p = p->next) s = s * 7 + (p->v ? sum(p->v, p->n) : 1); return s; }

static void locals(int v, P *pp)
{
    B l1 = { .p.b = v, .p.a = v + 1, .u.i = 7, .q[2] = v + 2, .n = "abc", .c = -v };
    B l2 = { .p = { v }, .c = 3, .n = { [1] = 'z' } };
    int l3[] = { [3] = v, 1, [0] = v * 2 };
    P l4[] = { *pp, { v }, mk(v), [4] = { .b = 2 }, [3] = *pp };
    struct { P p; int e; P r[2]; } l5 = { v, 2, 3, *pp, { 4, v } }, l6 = { mk(9), 1, .r[1].a = 5 };
    An l7 = { .hi = (short) v, .lo = 1, .y = 2, .f = v, .g = 4, .last = 5 };
    Bf l8 = { .b = 3, .a = v, .c = 255, .e = 100, .t = v };
    int l9[2][3] = { 1, 2, 3, 4 };
    int l10[] = { sum((int[]){ v, 2 }, 2), sum((int[]){ 1, 2, v }, 3) };
    short r[8] = { [2 ... 5] = v };
    P rp[3] = { [0 ... 1] = { v, 1 } };
    dirty(v);
    pb("l1", &l1); pb("l2", &l2);
    printf("l3 %d:", (int) (sizeof l3 / 4)); pi("", l3, 5);
    printf("l4 %d:", (int) (sizeof l4 / sizeof *l4)); pi("", &l4[0].a, 10);
    pi("l5", &l5.p.a, 7); pi("l6", &l6.p.a, 7);
    pa("l7", &l7);
    printf("l8 %d %d %d %d %d %d\n", l8.a, l8.b, l8.c, l8.d, l8.e, l8.t);
    pi("l9", &l9[0][0], 6); pi("l10", l10, 2);
    printf("r %d %d %d %d rp %d %d %d\n", r[1], r[2], r[5], r[6], rp[1].a, rp[1].b, rp[2].a);
}
static const int *const st = (const int[]){ 11, 12 };
static void lits(int v, B *b)
{
    P x;
    P *q = &(P){ v, v + 1 };
    const char *s = (char[]){ "hey" };
    int i, t = 0;
    *b = (B){ .c = v, .p.b = 3 }; pb("b", b);
    x = (P){ .b = v }; printf("x %d %d q %d %d %s %d\n", x.a, x.b, q->a, q->b, s, st[1]);
    for (i = 0; i < 3; i++) t += sum((int[4]){ i, [3] = v }, 4);
    printf("t %d %d\n", t, sumn(&(Node){ &(Node){ NULL, (int[]){ v }, 1 }, (int[]){ 1, v }, 2 }));
    printf("sz %d %d\n", (int) sizeof((int[]){ 1, 2, 3 }), (int) sizeof(((An *) 0)->hi));
    printf("(%d)\n", (v > 2 ? (P){ 1, 2 } : (P){ 3, 4 }).b);
}
int main(void)
{
    B b; P p = { 21, 22 };
    pb("s1", &s1); pb("s2", &s2); pb("s30", &s3[0]); pb("s31", &s3[1]); pb("s32", &s3[2]);
    pb("s40", &s4[0]); pb("s41", &s4[1]);
    printf("%d %d %s\n", (int) (sizeof s3 / sizeof *s3), (int) (sizeof s5 / 4), s3[0].u.s);
    pi("s5", s5, 12); pi("s6", &s6[0].a, 6); pa("a1", &a1); pa("a2", &a2);
    printf("b1 %d %d %d %d %d %d %d\n", b1.a, b1.b, b1.c, b1.d, b1.e, b1.t, (int) sizeof b1);
    b1.a = 2; b1.e = 4001; b1.c++; printf("b1 %d %d %d %d %d %d\n", b1.a, b1.b, b1.c, b1.d, b1.e, b1.t);
    printf("n %d s7 %d %d s8 %d %d\n", sumn(&n1), s7.a, s7.b, s8->a, s8->b); pi("s9", &s9[0].a, 6);
    printf("fl %d %d %d\n", fl.n, fl.d[0], fl.d[2]);
    printf("%s %s %s %d\n", names[0], names[1], names[3], names[2] == NULL);
    printf("%.4s %.4s %.4s %d\n", grid[0], grid[1], grid[2], (int) sizeof grid);
    printf("%d %d %d %d\n", over.a, over.b, un.c[0], un.c[1]);
    printf("%d %d %d %d\n", *addr[0], *addr[1], *addr[2], *addr[3]);
    printf("%g %g %g %g %g\n", dt[0], dt[1], dt[2], ft[0][0], ft[1][1]);
    printf("%d %d %d  %d%d%d%d%d\n", bt[0], bt[1], bt[2], bo[0], bo[1], bo[2], bo[3], bo[4]);
    printf("%d %d %d\n", *bigp, big[10], big[19998]);
    printf("%d %d\n", (int) offsetof(An, z) , (int) (offsetof(B, q[1]) - offsetof(B, q)));
    dirty(1); locals(5, &p); dirty(9); lits(6, &b);
    return 0;
}
