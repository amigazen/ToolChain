/* a 64-bit argument for a narrower parameter, and the other way round */
#include <stdio.h>
enum e { A = -1, B, C };
struct o { union { long long i64; double d; } u; const char *s; };
static struct o tab[] = { { { 298 }, "a" }, { { 1 }, "b" }, { { -1 }, "c" } };
extern int ext(int v);
const char *en(enum e v) { static const char *n[] = { "A", "B", "C" }; return v >= -1 && v < 2 ? n[v + 1] : "?"; }
int in(int v) { return v; }
int ush(unsigned short v) { return v; }
int sch(signed char v) { return v; }
int bl(_Bool v) { return v; }
long long wide(long long v) { return v; }
static int two(int a, enum e b, long long c) { return a * 10 + b + (int)c; }
struct ops {
    long long (*w)(long long, int);
    double (*d)(double, float);
    int (*k)();
};
typedef int (*cb)(_Bool, long long, unsigned char, const char *);
static long long fw(long long a, int b) { return a * 2 + b; }
static double fd(double a, float b) { return a * 2 + b; }
static int fk(int a, int b) { return a - b; }
static int fc(_Bool a, long long b, unsigned char c, const char *s) { return a * 1000 + (int)b + c + (s ? *s : 0); }
static cb pick(void) { return fc; }
static void indirect(const struct ops *o, enum e v, short s, long long l, float f)
{
    cb c = fc;
    char *p, buf[4];
    printf("%lld %lld %lld\n", o->w(v, l), o->w(s, 3), (*o->w)(l, l));
    printf("%.2f %.2f %.2f\n", o->d(v, s), o->d(3, 1), o->d(f, (short)l));
    printf("%d %d\n", o->k(9, 4), o->k('a', s));
    printf("%d %d %d\n", c(l, v, l, "x"), pick()(256, s, 300, 0), c(0.5, 2, 'c', NULL));
    l = (long)buf;
    p = (char *)l;
    printf("%d\n", sizeof(long) == 4 ? p == buf : 1);
}
int main(void)
{
    static const struct ops ops = { fw, fd, fk };
    const struct o *p;
    long long l = 0x100000002LL;
    int (*fp)(int) = in;

    for (p = tab; p < tab + 3; p++) {
        printf("%s %d %d ", en(p->u.i64), in(p->u.i64), ush(p->u.i64));
        printf("%d %d %d ", sch(p->u.i64), bl(p->u.i64), fp(p->u.i64));
        printf("%d %d\n", two(p->u.i64, p->u.i64, p->u.i64), (int)wide(in(p->u.i64)));
    }
    printf("%d %d %d\n", in(l), bl(l & ~3LL), in(l * 3 + 1));
    printf("%s\n", en(l - 1 - 0x100000000LL));
    indirect(&ops, A, -7, 0x100000003LL, 1.5f);
    printf("%lld %lld\n", wide(B), wide((_Bool)1));
    return 0;
}
