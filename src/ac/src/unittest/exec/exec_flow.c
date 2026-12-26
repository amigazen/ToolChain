/*
 * Loops and conditions that Flow.c (liveness based peepholes) rewrites:
 * cmpm loops, CRC loops, reversed compares, btst/bset, scaled index,
 * (An)+, and leaf functions with many pointers.
 */

static unsigned char fa[80], fb[80];
static unsigned long ft[256];
static long     fl[16];
static short    fs[16];

static void
fill(x)
    unsigned long   x;
{
    int             i;

    for (i = 0; i < 80; i++)
        fa[i] = fb[i] = (unsigned char) (i * 7 + (x >> 8));
    for (i = 0; i < 16; i++) {
        fl[i] = (long) (x + (unsigned long) i * 40503UL);
        fs[i] = (short) (x ^ (unsigned long) (i * 773));
    }
}

/* deflate's longest_match loop: equal for n bytes, then different */
static long
match(s, m, end)
    register unsigned char *s, *m, *end;
{
    unsigned char  *s0 = s, *m0 = m;

    do {
    } while (*++s == *++m && *++s == *++m && *++s == *++m
             && *++s == *++m && s < end);
    return (long) (s - s0) * 100L + (long) (m - m0);
}

long
t_fl_match(x, y)
    long            x, y;
{
    int             n = (int) (x & 63), lim = (int) (y & 63);

    fill((unsigned long) y);
    fb[n] ^= 0x55;
    return match(fa, fb, fa + lim);
}

/* the same, only one of the pointers wanted afterwards */
long
t_fl_match1(x, y)
    long            x, y;
{
    register unsigned char *s = fa, *m = fb;
    unsigned char  *end = fa + (y & 63);

    fill((unsigned long) x);
    fb[x & 63] ^= 1;
    do {
        s++;
        m++;
    } while (*s == *m && s < end);
    return (long) (m - fb);
}

long
t_fl_crc(x, y)
    long            x, y;
{
    register unsigned long c = (unsigned long) x;
    register unsigned char *p = fa;
    int             i, n = (int) (y & 31) + 8;
    unsigned long   k;

    for (i = 0; i < 256; i++) {
        k = (unsigned long) i;
        ft[i] = k * 0x01010101UL ^ (k << 13) ^ (k * k);
    }
    fill((unsigned long) y);
    while (n >= 4) {
        c = ft[(c ^ *p++) & 0xff] ^ (c >> 8);
        c = ft[(c ^ *p++) & 0xff] ^ (c >> 8);
        c = ft[(c ^ *p++) & 0xff] ^ (c >> 8);
        c = ft[(c ^ *p++) & 0xff] ^ (c >> 8);
        n -= 4;
    }
    while (n-- > 0)
        c = ft[(c ^ *p++) & 0xff] ^ (c >> 8);
    return (long) c;
}

struct fcmp {
    long            l;
    unsigned long   ul;
    short           s;
    unsigned short  us;
    signed char     c;
    unsigned char   uc;
};

#define REL(a, b) \
    r = r * 3; \
    if ((a) < (b)) r += 1; \
    if ((a) <= (b)) r ^= 2; \
    if ((a) > (b)) r += 4; \
    if ((a) >= (b)) r ^= 8; \
    if ((a) == (b)) r += 16; \
    if ((a) != (b)) r ^= 32;

static unsigned long
cmps(p, l, ul, s, us, c, uc)
    struct fcmp    *p;
    long            l;
    unsigned long   ul;
    int             s;
    unsigned int    us;
    int             c;
    unsigned int    uc;
{
    unsigned long   r = 0;
    short           ss = (short) s;
    unsigned short  uss = (unsigned short) us;
    signed char     cc = (signed char) c;
    unsigned char   ucc = (unsigned char) uc;

    REL(p->l, l)
    REL(l, p->l)
    REL(p->ul, ul)
    REL(ul, p->ul)
    REL(p->s, ss)
    REL(uss, p->us)
    REL(p->c, cc)
    REL(ucc, p->uc)
    return r;
}

long
t_fl_cmp(x, y)
    long            x, y;
{
    struct fcmp     f;

    f.l = x;
    f.ul = (unsigned long) x;
    f.s = (short) x;
    f.us = (unsigned short) x;
    f.c = (signed char) x;
    f.uc = (unsigned char) x;
    return (long) cmps(&f, y, (unsigned long) y, (int) y,
                       (unsigned int) y, (int) y, (unsigned int) y);
}

long
t_fl_bits(x, y)
    long            x, y;
{
    register unsigned long v = (unsigned long) x, r = 0;
    register int    n = (int) (y & 31);

    if (v & (1UL << n))
        r |= 1;
    if (v & 0x40000UL)
        r |= 2;
    if (v & 0x80000000UL)
        r |= 4;
    if (!(v & 0x80UL))
        r |= 8;
    if (v & 0x8000UL)
        r |= 16;
    if ((v & 32) == 0)
        r |= 32;
    r |= 1UL << (n & 7) << 8;
    v |= 1UL << n;
    r ^= v & ((1UL << n) - 1);
    r += -v;
    if (-(long) v < 0)
        r ^= 0x1000;
    return (long) r;
}

/* scaled index, displacements and steps in both directions */
long
t_fl_index(x, y)
    long            x, y;
{
    register long  *p = fl, *q;
    register short *s;
    unsigned long   i = (unsigned long) y & 7, r;

    fill((unsigned long) x);
    q = p + i;
    r = (unsigned long) q[0] + (unsigned long) q[3];
    r = r * 5 + (unsigned long) *(p + i + 2);
    s = fs + i;
    r = r * 5 + (unsigned long) (long) *s++;
    r = r * 5 + (unsigned long) (long) *s++;
    s += 3;
    r = r * 5 + (unsigned long) (long) *s;
    r = r * 5 + (unsigned long) (long) *--s;
    p += 15;
    r = r * 5 + (unsigned long) *p--;
    r = r * 5 + (unsigned long) *p;
    return (long) (r + (unsigned long) (p - fl) + (unsigned long) (s - fs));
}

/* overlapping copy: the order of the accesses must stay */
long
t_fl_overlap(x, y)
    long            x, y;
{
    register unsigned char *d, *s;
    int             n = (int) (y & 31) + 3, dist = (int) (x & 7) + 1;
    unsigned long   r = 0;

    fill((unsigned long) x);
    s = fa;
    d = fa + dist;
    while (n > 2) {
        *d++ = *s++;
        *d++ = *s++;
        *d++ = *s++;
        n -= 3;
    }
    if (n) {
        *d++ = *s++;
        if (n > 1)
            *d++ = *s++;
    }
    for (n = 0; n < 48; n++)
        r = r * 3 + fa[n];
    return (long) (r + (unsigned long) (d - fa));
}

/* calls nothing and wants every address register, A4 too */
static long
leaf(a, b, c, d, e, f, n)
    unsigned char  *a, *b;
    long           *c, *d;
    short          *e, *f;
    int             n;
{
    unsigned long   r = 0;

    while (n-- > 0) {
        *a++ ^= *b++;
        r += (unsigned long) *c++ ^ (unsigned long) *--d;
        r += (unsigned long) (long) (*e++ - *--f);
        r = r * 3 + a[-1];
    }
    return (long) r;
}

long
t_fl_leaf(x, y)
    long            x, y;
{
    fill((unsigned long) x);
    return leaf(fa, fb + 9, fl, fl + 16, fs, fs + 16, (int) (y & 15) + 1);
}

/* a helper's result popped into a slot that nothing reads: x & 0 */
long
t_fl_deadpop(x, y)
    long            x, y;
{
    long            a, b, c, d;

    a = (x + y) << (((x >= 1L) - ((65536L * 65536L) & (y / ((y & 32767L) | 1)))) & 31);
    b = a - x;
    c = b ^ (y / ((x & 255L) | 1));
    for (d = 0; d < 3; d++) {
        b += (d - 65536L) % (((c & 7L) | 1));
        c -= b;
    }
    return a + b * 3 + c * 5;
}

/* ~u and u + 1 are ints: only the low byte or word was tested */
long
t_fl_testint(x, y)
    long            x, y;
{
    unsigned char   u = (unsigned char) (x | (y & 1 ? 255 : 0));
    unsigned short  w = (unsigned short) (y | (x & 1 ? 0xFFFF : 0));
    long            r = 0;

    if (~u)
        r += 1;
    if (u + 1)
        r += 2;
    if (~w)
        r += 4;
    r += (w + 1) ? 8 : 0;
    r += (~u && ~w) ? 16 : 0;
    if (!~u || !(u + 1))
        r += 32;
    if (-u)
        r += 64;
    if ((unsigned char) ~u)
        r += 128;
    return r;
}

/* float values of calls and of ?: compared: it was done on their bits */
static float
fhalf(a)
    long            a;
{
    return (float) a * 0.5f;
}

static double
dhalf(a)
    long            a;
{
    return (double) a * 0.5;
}

static long long
llof(a)
    long            a;
{
    return (long long) a << 32;
}

long
t_fl_fcallcmp(x, y)
    long            x, y;
{
    long            a = x >> 12, b = y >> 12, r = 0;
    float           f = (float) a, g = (float) b;
    double          d = (double) a, e = (double) b;

    if (fhalf(a) < fhalf(b))
        r += 1;
    if (fhalf(a) >= fhalf(b))
        r += 2;
    if (dhalf(a) > dhalf(b))
        r += 4;
    if ((a & 1 ? f : g) <= (b & 1 ? g : f))
        r += 8;
    if ((a & 1 ? f : g) > fhalf(b))
        r += 16;
    if ((a & 1 ? d : e) < (b & 1 ? e : d))
        r += 32;
    if (fhalf(a & 3))
        r += 64;
    r += (fhalf(a) == fhalf(b)) ? 128 : 0;
    r += -fhalf(a & 1) ? 256 : 0;
    if (b & 1 ? llof(a) : llof(b))
        r += 512;
    if (a & 1 ? f : fhalf(b))
        r += 1024;
    return r;
}

/* an unsigned constant shifted right is a 32-bit shift on any host */
long
t_fl_constshr(x, y)
    long            x, y;
{
    return (long) (((unsigned long) (-128L)) >> 31) + (x ^ y)
        + (long) (((unsigned long) (-256L)) >> (255L & 28));
}
