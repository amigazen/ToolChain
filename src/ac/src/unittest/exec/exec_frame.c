/*
 * exec_frame.c - frames addressed from A7 with A5 as a register variable,
 * bitfield initializers, merged error tails, leaf functions in scratch
 * registers and register value tracking.  Run by scripts/m68k_exec.py.
 */

struct bf {
    long            a;
    unsigned int    k : 1;
    unsigned int    m : 5;
    long            c;
};

struct bf2 {
    unsigned        x : 3, y : 5;
    long            z;
};

static struct bf2 gbf = { 5, 9, 11 };

static long
bf_sum(struct bf *p)
{
    return p->a * 3 + p->k * 5 + p->m * 7 + p->c * 11;
}

long
t_bf_init(long x, long y)
{
    struct bf       s = { 0, 1, 0, 0 };
    struct bf       t = { 2, 0, 17, 3 };
    long            r;

    s.a = x;
    s.c = y;
    r = bf_sum(&s) + bf_sum(&t) * 13;
    return r + gbf.x * 100 + gbf.y * 1000 + gbf.z * 10000;
}

static void
fr_fill(long *a, long *b, long v)
{
    *a = v * 3;
    *b = v + 7;
}

static long
fr_add(char *p, char *q, char *r, char *s)
{
    return (long) p[0] + q[1] * 2 + r[2] * 3 + s[3] * 4;
}

/* four pointers live across calls, two locals passed by address */
long
t_fr_locals(long x, long y)
{
    char            b1[4], b2[4], b3[4], b4[4];
    char           *p, *q, *r, *s;
    long            u, w, i;

    p = b1;
    q = b2;
    r = b3;
    s = b4;
    for (i = 0; i < 4; i++) {
        p[i] = (char) (x + i);
        q[i] = (char) (y - i);
        r[i] = (char) (x ^ i);
        s[i] = (char) (y + i * 3);
    }
    fr_fill(&u, &w, x);
    u += fr_add(p, q, r, s);
    fr_fill(&w, &u, y + u);
    return u * 5 + w + fr_add(s, r, q, p);
}

static long     xj_err;

static void
xj_set(long e)
{
    xj_err = e;
}

static long
xj_body(long x, long y)
{
    if (x < 0) {
        xj_set(8713);
        return 0;
    }
    if (y < 0) {
        xj_set(8713);
        return 0;
    }
    if (x == y) {
        xj_set(8712);
        return 0;
    }
    if ((x & 7) == 3) {
        xj_set(8713);
        return 0;
    }
    return x * 2 + y;
}

long
t_xj(long x, long y)
{
    long            r;

    xj_err = 0;
    r = xj_body(x, y);
    return r * 7 + xj_err;
}

struct lf {
    short           f1, f2;
    long            v;
    short           f3;
};

static void
lf_merge(struct lf *d, struct lf *s)
{
    if (d == 0 || s == 0)
        return;
    d->f1 |= s->f1;
    d->f3 |= s->f3;
    if (s->f2) {
        if (!d->f2 || s->v < d->v) {
            d->v = s->v;
            d->f2 = 1;
        }
    }
}

long
t_leaf(long x, long y)
{
    struct lf       a, b;

    a.f1 = (short) x;
    a.f2 = (short) (x & 1);
    a.v = x;
    a.f3 = 0;
    b.f1 = (short) y;
    b.f2 = (short) (y & 2);
    b.v = y;
    b.f3 = (short) (x + y);
    lf_merge(&a, &b);
    lf_merge(&a, 0);
    return a.f1 + a.f2 * 3 + a.v * 5 + a.f3 * 7;
}

struct vt {
    long            a;
    long            b;
};

static long
vt_alias(struct vt *p, long *q, long y)
{
    long            r;

    r = 0;
    if (p->a != 0)
        r = p->a;           /* reuses the loaded p->a */
    *q = y;                 /* may be p->a */
    r += p->a * 3;          /* must load again */
    if (p->b > 2)
        r += p->b;
    return r;
}

long
t_vt(long x, long y)
{
    struct vt       s;
    long            other;

    s.a = x;
    s.b = y;
    return vt_alias(&s, (x & 1) ? &s.a : &other, y + 1) * 3
        + vt_alias(&s, &s.b, x) + s.a + s.b;
}

/*
 * va_start from word-aligned frames: 680x0 stacks are only word aligned,
 * so the argument slots of a variadic call may start at 2 mod 4 (here a
 * caller with a 6-byte local area).  va_start must step from &last, not
 * round the address up to a longword.
 */
#include <stdarg.h>

static long
va_sum(long n, ...)
{
    va_list ap;
    long s = 0;

    va_start(ap, n);
    while (n-- > 0)
        s = s * 7 + va_arg(ap, long);
    va_end(ap);
    return s;
}

static long
va_sumc(char k, ...)
{
    va_list ap;
    long s = k;

    va_start(ap, k);
    s = s * 7 + va_arg(ap, long);
    s = s * 7 + va_arg(ap, int);
    va_end(ap);
    return s;
}

static long
va_odd_frame(long x, long y)
{
    volatile char pad[6];

    pad[0] = (char)x;
    pad[5] = (char)y;
    return va_sum(3L, x, y, x ^ y) + va_sumc((char)(pad[0] + 1), y, (int)pad[5])
        + va_sum(2L, (long)pad[0], (long)pad[5]) * 3;
}

long
t_va(long x, long y)
{
    return va_odd_frame(x, y) * 5 + va_sum(1L, x + y);
}

/*
 * Widening in an assignment follows the source type: an unsigned short
 * stored in an unsigned int register variable was sign-extended (ext.l)
 * when the optimizer dropped the conversion node.
 */
static unsigned short wd_us[2];
static short wd_ss[2];
static unsigned char wd_uc[2];
static signed char wd_sc[2];

long
t_widen(long x, long y)
{
    unsigned int    a, c;
    int             b, d;
    unsigned long   r;

    wd_us[1] = (unsigned short) x;
    wd_ss[1] = (short) y;
    wd_uc[1] = (unsigned char) y;
    wd_sc[1] = (signed char) x;
    a = wd_us[1];
    b = wd_us[1];
    c = wd_ss[1];
    d = wd_uc[1];
    r = (a >> 3) + (unsigned long) b * 3 + (c >> 4) * 5 + (unsigned long) d * 7;
    a = wd_sc[1];
    c = wd_uc[1];
    return (long) (r + (a >> 2) * 11 + c * 13);
}

/*
 * Loop-invariant code motion: i * 7 / 3 and u % 9 move out of the inner
 * loop, k * 5 % 11 must not (k changes inside it), and s is updated
 * through a pointer as well.
 */
long
t_licm(long x, long y)
{
    long            n, m, i, j, s, k;
    long           *pk;
    unsigned long   u;

    n = (x & 7) + 2;
    m = (y & 3) + 1;
    s = 0;
    k = y;
    u = (unsigned long) x;
    pk = &s;
    for (i = 0; i < n; i++) {
        for (j = 0; j < m; j++) {
            s += i * 7 / 3 + (k * 5) % 11 + (long) (u % 9);
            if (j == 1)
                k++;
        }
        *pk += x * 3 / 2;
    }
    return s;
}

/* a = x / y; b = x % y -> b = x - a * y (signed and unsigned) */
long
t_divmod(long x, long y)
{
    long            q, r, d;
    unsigned long   uq, ur, ux, ud;

    d = (y & 0xFF) + 1;
    if (y & 0x100)
        d = -d;
    q = x / d;
    r = x % d;
    ux = (unsigned long) x;
    ud = (unsigned long) (y & 0xFFF) + 1;
    uq = ux / ud;
    ur = ux % ud;
    return q * 7 + r * 3 + (long) (uq * 5 + ur);
}

/*
 * && / || order: dm_pure() has no side effect and is tested after the
 * cheap right operand; dm_count() stores a global and keeps its place.
 */
static long dm_calls;
static long dm_pure(long v) { if (v < 0) return 0; return v * 3 / 7; }
static long dm_count(long v) { dm_calls++; if (v == 12346) return 0; return v & 1; }

long
t_andorder(long x, long y)
{
    long            n, s;

    dm_calls = 0;
    s = 0;
    for (n = 0; n < 6; n++) {
        if (dm_pure(x + n) > 2 && y > n)
            s += 1;
        if (dm_pure(y - n) < 5 || x < n)
            s += 10;
        if (dm_count(x + n) && y > n)
            s += 100;
    }
    return s + dm_calls * 1000;
}

/*
 * Per-iteration reuse: &v[i] is computed once per pass of the first
 * loop (continue included); in the second, i changes in the body, so
 * the address after i++ must be the new one.
 */
struct bc_s { long a; short b; char c[6]; };

/* row-invariant work: a guarded division, a once-set variable, a const call */
static long
lc_hash(long v)
{
    return (long) (((unsigned long) v * 2654435761UL) >> 13) & 255;
}

long
t_licm2(long x, long y)
{
    short           a, b;
    long            s, d, hz;

    d = y & 3;      /* sometimes 0: the hoisted divide must be guarded */
    hz = x & 3;
    s = 0;
    for (b = 0; b < 4; b++) {
        for (a = 0; a < 5; a++) {
            if (d != 0)
                s += a + 1000 / d;
            else
                s -= a;
            if (hz != 0 && b < hz) {
                long            t;

                t = b * 255 / hz;
                s += t * 200 / 255 + lc_hash(b) / 8;
            }
            else
                s ^= x % 7;
        }
    }
    return s;
}

/* 16x16 multiplies chosen from operand ranges, at their extremes */
long
t_wmul(long x, long y)
{
    short           a, b;
    unsigned short  ua, ub;
    unsigned char   c;
    long            s;

    a = (short) x;
    b = (short) y;
    ua = (unsigned short) x;
    ub = (unsigned short) y;
    c = (unsigned char) y;
    s = a * b;
    s ^= (long) (ua * ub);
    s += c * a;
    s -= (x & 0x7FFF) * (y % 1000);
    s ^= (long) (((unsigned long) x >> 17) * ub);
    s += ((x & 255) - 128) * ((y >> 20) + 1);
    return s;
}

static long     wm_calls;

static long
wm_next(long v)
{
    wm_calls++;
    return v & 3;
}

/* !x as a value, and x == f() with the call evaluated first */
long
t_notcall(long x, long y)
{
    long            k, s;
    short           h;

    k = y & 3;
    h = (short) x;
    s = !h + !(x & 0x10000) * 2 + !(unsigned char) y * 4;
    if (k == wm_next(x))
        s += 8;
    if (wm_next(y) != k)
        s += 16;
    return s;
}

/* round 6: copy propagation, wider inlining, deferral, cond jumps */
long            r6_glob;
char            r6_ch;
long            r6_arr[4][6];

long            r6_later(long a, char c);   /* defined after its caller */
void            r6_set(long v);

static long
r6_pick(char a, char b)
{
    char            c1, c2;

    c1 = a;
    c2 = c1;            /* a copy: c2 is just another name for c1 */
    if (c2 != b)
        return 0;
    r6_ch = c1;
    return 1;
}

struct r6_s {
    long            w[5];
    short           h;
};

long
t_inl6(long x, long y)
{
    struct r6_s     s1, s2, *ps;
    long            i, k, n;

    for (i = 0; i < 24; i++)
        r6_arr[i / 6][i % 6] = 0;
    n = 0;
    for (i = 0; i < 4; i++) {
        if (r6_pick((char) (x + i), (char) y) == 0)
            n += 3;
        else
            n += r6_ch;
        if (r6_pick((char) x, (char) (y - i)))
            n ^= 0x55;
    }
    r6_set(x);
    n += r6_glob;
    n += r6_later(y, (char) x);
    switch ((int) (y & 7)) {
    case 0: break;
    case 1: n += 1; break;
    case 2: break;
    case 3: n -= 7; break;
    case 4: break;
    default: n ^= 9;
    }
    for (i = 0; i < 5; i++)
        s1.w[i] = x * i + y;
    s1.h = (short) n;
    ps = &s2;
    *ps = s1;
    k = (y & 1) + 1;
    r6_arr[k][0] = n;
    r6_arr[k][k] = x;
    r6_arr[k][k - 1] += 1;
    for (i = 0; i < 6; i++)
        r6_arr[k][i] += i;
    for (i = 0; i < 6; i++)
        n += r6_arr[k][i];
    for (i = 0; i < 5; i++)
        n += s2.w[i];
    return n + s2.h;
}

void
r6_set(long v)
{
    r6_glob = v * 3;
}

long
r6_later(long a, char c)
{
    if (a < 0)
        return c;
    return a + c;
}

long
t_bcse(long x, long y)
{
    struct bc_s     v[5];
    long            i, s;

    for (i = 0; i < 5; i++) {
        v[i].a = x + i * 3;
        v[i].b = (short) (y - i);
        if ((x + i) & 1)
            continue;
        v[i].c[1] = (char) (v[i].a + v[i].b);
        v[i].a += v[i].c[1];
    }
    s = 0;
    for (i = 0; i < 4; i++) {
        s += v[i].a * 3 + v[i].b;
        i++;
        s += v[i].a - v[i].b;
    }
    return s;
}

/*
 * memcmp through crt __ac_memcmp: every alignment pair, lengths 0-39, a
 * difference at any position (or none), bytes either side of 0x80 so the
 * unsigned-char sign shows.  The result minus a byte loop's must be 0.
 */
int __builtin_memcmp(const void *a, const void *b, unsigned long n);

static unsigned char mc_a[48], mc_b[48];

long
t_memcmp(long x, long y)
{
    long            oa, ob, n, d, i, want, got;
    unsigned char  *p, *q;

    oa = x & 3;
    ob = (x >> 2) & 3;
    n = (y & 0x7fff) % 40;
    d = ((y >> 8) & 0xff) % (n + 2);    /* n or n + 1: no difference */
    p = mc_a + oa;
    q = mc_b + ob;
    for (i = 0; i < n; i++) {
        p[i] = (unsigned char) (x + i * 7);
        q[i] = p[i];
    }
    if (d < n)
        q[d] = (unsigned char) (p[d] ^ (((x >> 4) & 1) ? 0x81 : 0x7f));
    want = 0;
    for (i = 0; i < n; i++)
        if (p[i] != q[i]) {
            want = (long) p[i] - (long) q[i];
            break;
        }
    got = __builtin_memcmp(p, q, (unsigned long) n);
    return got - want;
}

/* C99 sqrtf / fabsf (crt ac_ieeec.c): float in, float out */
#include <math.h>

long
t_sqrtf(long x, long y)
{
    float           v, w;

    v = (float) (x & 0xFFFFF);
    w = -(float) (y & 0xFFFF) / 8.0f;
    return (long) (sqrtf(v) * 1024.0f) + (long) (fabsf(w) * 8.0f) * 4096L;
}

/*
 * C23 typeof / typeof_unqual and GCC __typeof__, plus the GCC keyword
 * spellings (__inline__, __const__, __volatile__, __signed__,
 * __restrict__, __extension__, __alignof__).
 */
static long ty_a;
static const short ty_cs = 2;
static char ty_s[2] = "A";
static char *ty_p = ty_s;
typeof(ty_a) ty_b = 4;
__typeof__(ty_p) ty_q;
typeof_unqual(ty_cs) ty_u;
#define TY_SWAP(x, y) do { __typeof__(x) _t = (x); (x) = (y); (y) = _t; } while (0)

static __inline__ long
ty_twice(long v)
{
    return v * 2;
}

long
t_typeof(long x, long y)
{
    typeof(ty_a + 1) s = x & 0xFF;
    __typeof__(*ty_p) c = *ty_p;
    typeof(ty_cs) k = 3;
    typeof(long *) lp = &s;
    __const__ long cl = 1;
    __volatile__ long vl = 2;
    __signed__ char sc = -1;
    char * __restrict__ rp = ty_s;
    short m = (short) y, n = 2;
    typeof(ty_a) i;

    ty_u = 7;
    for (i = 0; i < 2; i++)
        s += i;
    TY_SWAP(m, n);
    return sizeof(ty_b) * 100000 + sizeof(ty_q) * 10000 + sizeof(c) * 1000
        + sizeof(k) * 100 + __alignof__(long) * 10 + sizeof(m)
        + *lp + c + k + ty_u + cl + vl + sc + *rp + ty_twice(m) + n
        + __extension__ 0;
}

/* GCC named variadic macros (args...), beside C99 __VA_ARGS__ */
#define GV_CALL(f, a...)    f(a)
#define GV_SUM(args...)     gv_sum3(args)
#define GV_C99(f, ...)      f(__VA_ARGS__)

static long
gv_sum3(long a, long b, long c)
{
    return a * 100 + b * 10 + c;
}

static long
gv_neg(long a)
{
    return -a;
}

long
t_gccva(long x, long y)
{
    return GV_CALL(gv_sum3, x & 7, y & 7, 1) + GV_SUM(2, x & 3, y & 3)
        + GV_C99(gv_neg, x & 15) + GV_CALL(gv_neg, 4);
}
