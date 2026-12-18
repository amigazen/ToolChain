/*
 * crt/ac_ieeec.c - the C89 <math.h> functions the IEEE libraries lack:
 * atan2, frexp, ldexp, modf, fmod, and C99 sqrtf and fabsf.  Part of
 * crt/ac_ieee.lib with the library glue (ac_ieeedb.s, ac_ieeedt.s,
 * ac_ieeefd.s, ac_ieeesb.s).
 *
 * frexp, ldexp, modf and fmod work on the bits and are exact; atan2
 * uses atan from mathieeedoubtrans.  Doubles are big-endian: w[0]
 * holds the sign, the 11-bit exponent and the top 20 mantissa bits.
 *
 * Build: ac -c -o crt/ac_ieeec.s crt/ac_ieeec.c
 */

#include <math.h>

typedef union {
    double          d;
    unsigned long   w[2];
} ac_dbits;

#define EXPO(u)     ((long) (((u).w[0] >> 20) & 0x7FFL))
#define SIGN        0x80000000UL
#define TWO54       18014398509481984.0         /* 2^54 */
#define PI          3.14159265358979311600
#define PI_2        1.57079632679489655800
#define PI_4        0.78539816339744827900

static double
ac_nan()
{
    ac_dbits        u;

    u.w[0] = 0x7FF80000UL;
    u.w[1] = 0;
    return u.d;
}

/* x * 2^n, exact unless the result over- or underflows */
double
ldexp(x, n)
    double          x;
    int             n;
{
    ac_dbits        u;
    long            e;

    u.d = x;
    e = EXPO(u);
    if (e == 0x7FF || ((u.w[0] & ~SIGN) == 0 && u.w[1] == 0))
        return x;                       /* inf, NaN, zero */
    if (e == 0) {                       /* denormal: normalise first */
        u.d = x * TWO54;
        e = EXPO(u) - 54;
    }
    e += n;
    if (e >= 0x7FF) {                   /* overflow: signed infinity */
        u.w[0] = (u.w[0] & SIGN) | 0x7FF00000UL;
        u.w[1] = 0;
        return u.d;
    }
    if (e <= 0) {                       /* denormal or zero result */
        if (e < -53) {
            u.w[0] &= SIGN;
            u.w[1] = 0;
            return u.d;
        }
        u.w[0] = (u.w[0] & 0x800FFFFFUL) | ((unsigned long) (e + 54) << 20);
        return u.d / TWO54;
    }
    u.w[0] = (u.w[0] & 0x800FFFFFUL) | ((unsigned long) e << 20);
    return u.d;
}

/* x = m * 2^*ep with 0.5 <= |m| < 1 */
double
frexp(x, ep)
    double          x;
    int            *ep;
{
    ac_dbits        u;
    long            e;

    u.d = x;
    e = EXPO(u);
    *ep = 0;
    if (e == 0x7FF || ((u.w[0] & ~SIGN) == 0 && u.w[1] == 0))
        return x;
    if (e == 0) {
        u.d = x * TWO54;
        e = EXPO(u) - 54;
    }
    *ep = (int) (e - 1022);
    u.w[0] = (u.w[0] & 0x800FFFFFUL) | (1022UL << 20);
    return u.d;
}

/* integer and fraction parts, both with the sign of x */
double
modf(x, ip)
    double          x;
    double         *ip;
{
    ac_dbits        u;
    long            e;
    unsigned long   m;

    u.d = x;
    e = EXPO(u) - 1023;
    if (e < 0) {                        /* |x| < 1 */
        u.w[0] &= SIGN;
        u.w[1] = 0;
        *ip = u.d;
        return x;
    }
    if (e >= 52) {                      /* integral, inf or NaN */
        *ip = x;
        if (e == 1024 && ((u.w[0] & 0xFFFFFUL) | u.w[1]) != 0)
            return x;                   /* NaN */
        u.w[0] &= SIGN;
        u.w[1] = 0;
        return u.d;
    }
    if (e < 20) {                       /* fraction bits reach w[0] */
        m = 0xFFFFFUL >> e;
        u.w[0] &= ~m;
        u.w[1] = 0;
    }
    else {
        m = 0xFFFFFFFFUL >> (e - 20);
        u.w[1] &= ~m;
    }
    *ip = u.d;
    x -= u.d;
    if (x == 0.0) {                     /* keep the sign on a zero part */
        u.d = x;
        u.w[0] = (u.w[0] & ~SIGN) | (((ac_dbits *) ip)->w[0] & SIGN);
        return u.d;
    }
    return x;
}

/*
 * x - n*y with n = trunc(x/y), computed exactly: subtract the largest
 * y * 2^k not above |x| until |x| < |y|.  Each step is exact because
 * y * 2^k <= |x| < y * 2^(k+1).
 */
double
fmod(x, y)
    double          x, y;
{
    ac_dbits        ux, uy;
    double          ax, ay, t;
    int             ex, ey;

    ux.d = x;
    uy.d = y;
    if (EXPO(ux) == 0x7FF || EXPO(uy) == 0x7FF && ((uy.w[0] & 0xFFFFFUL) | uy.w[1]))
        return ac_nan();                /* x inf/NaN, or y NaN */
    if (y == 0.0)
        return ac_nan();
    ax = x < 0.0 ? -x : x;
    ay = y < 0.0 ? -y : y;
    if (EXPO(uy) == 0x7FF || ax < ay)
        return x;                       /* y infinite, or |x| < |y| */
    frexp(ay, &ey);
    while (ax >= ay) {
        frexp(ax, &ex);
        t = ldexp(ay, ex - ey);
        if (t > ax)
            t = ldexp(ay, ex - ey - 1);
        ax -= t;
    }
    return x < 0.0 ? -ax : ax;
}

/*
 * C99 F.9.1.4 special cases on the bits (signed zeros, infinities, NaN),
 * then atan(y/x) moved into the right quadrant.
 */
double
atan2(y, x)
    double          y, x;
{
    ac_dbits        uy, ux;
    double          a;
    int             sy, sx, iy, ix;

    uy.d = y;
    ux.d = x;
    sy = (uy.w[0] & SIGN) != 0;
    sx = (ux.w[0] & SIGN) != 0;
    if (EXPO(ux) == 0x7FF && ((ux.w[0] & 0xFFFFFUL) | ux.w[1]))
        return x;                       /* NaN */
    if (EXPO(uy) == 0x7FF && ((uy.w[0] & 0xFFFFFUL) | uy.w[1]))
        return y;
    if ((uy.w[0] & ~SIGN) == 0 && uy.w[1] == 0) {       /* y = +-0 */
        if (sx)
            return sy ? -PI : PI;
        return y;
    }
    if ((ux.w[0] & ~SIGN) == 0 && ux.w[1] == 0)         /* x = +-0 */
        return sy ? -PI_2 : PI_2;
    iy = EXPO(uy) == 0x7FF;
    ix = EXPO(ux) == 0x7FF;
    if (ix) {
        if (iy) {
            a = sx ? 3.0 * PI_4 : PI_4;
            return sy ? -a : a;
        }
        if (sx)
            return sy ? -PI : PI;
        return sy ? -0.0 : 0.0;
    }
    if (iy)
        return sy ? -PI_2 : PI_2;
    a = atan(y / x);
    if (!sx)
        return a;
    return sy ? a - PI : a + PI;
}

/*
 * C99 float functions.  Prototype definitions: a float argument arrives
 * as a float (4 bytes), not promoted, and the result is a float in D0.
 * sqrtf rounds the double square root once, which gives the correctly
 * rounded float result; fabsf clears the sign bit.
 */
typedef union {
    float           f;
    unsigned long   w;
} ac_fbits;

float
sqrtf(float x)
{
    return (float) sqrt((double) x);
}

float
fabsf(float x)
{
    ac_fbits        u;

    u.f = x;
    u.w &= ~SIGN;
    return u.f;
}

/*
 * Integer <-> double conversions the compiler calls by name (Force.c
 * conv_call): long long, unsigned long long and unsigned long, which
 * the signed 32-bit IEEEDPFlt / IEEEDPFix cannot do alone.  Results are
 * correctly rounded (one rounding, in the final add) or truncated
 * toward zero as C requires.  Out-of-range double -> integer is
 * undefined in C; these saturate.
 */
typedef union {
    long long       ll;
    unsigned long   w[2];               /* w[0] high, w[1] low */
} ac_llbits;

#define TWO31       2147483648.0
#define TWO32       4294967296.0
#define TWO63       9223372036854775808.0
#define TWO64       18446744073709551616.0

double
__ac_ultod(u)
    unsigned long   u;
{
    /* one conversion; only values >= 2^31 need the 2^32 correction */
    if ((long) u >= 0)
        return (double) (long) u;
    return (double) (long) u + TWO32;
}

double
__ac_lltod(x)
    long long       x;
{
    ac_llbits       b;

    b.ll = x;
    return (double) (long) b.w[0] * TWO32 + __ac_ultod(b.w[1]);
}

double
__ac_ulltod(x)
    unsigned long long x;
{
    ac_llbits       b;

    b.ll = (long long) x;
    return __ac_ultod(b.w[0]) * TWO32 + __ac_ultod(b.w[1]);
}

unsigned long
__ac_dtoul(d)
    double          d;
{
    if (!(d > -1.0))
        return d < 0.0 ? (unsigned long) (long) d : 0;  /* negative, NaN */
    if (d < TWO31)
        return (unsigned long) (long) d;
    if (d >= TWO32)
        return 0xFFFFFFFFUL;
    return (unsigned long) (long) (d - TWO31) + 0x80000000UL;
}

/* |d| < 2^64, d >= 0: truncated to a 64-bit pattern */
static void
ac_dtou64(d, b)
    double          d;
    ac_llbits      *b;
{
    unsigned long   hi;

    hi = __ac_dtoul(d * (1.0 / TWO32));
    b->w[0] = hi;
    b->w[1] = __ac_dtoul(d - __ac_ultod(hi) * TWO32);
}

unsigned long long
__ac_dtoull(d)
    double          d;
{
    ac_llbits       b;

    if (!(d >= 1.0)) {                  /* < 1, NaN */
        b.w[0] = b.w[1] = 0;
    } else if (d >= TWO64) {
        b.w[0] = b.w[1] = 0xFFFFFFFFUL;
    } else
        ac_dtou64(d, &b);
    return (unsigned long long) b.ll;
}

long long
__ac_dtoll(d)
    double          d;
{
    ac_llbits       b;
    int             neg;

    if (d != d) {
        b.w[0] = b.w[1] = 0;
        return b.ll;
    }
    neg = d < 0.0;
    if (neg)
        d = -d;
    if (d >= TWO63) {                   /* saturate */
        b.w[0] = neg ? 0x80000000UL : 0x7FFFFFFFUL;
        b.w[1] = neg ? 0 : 0xFFFFFFFFUL;
        return b.ll;
    }
    if (d < 1.0)
        b.w[0] = b.w[1] = 0;
    else
        ac_dtou64(d, &b);
    if (neg) {
        b.w[0] = ~b.w[0];
        b.w[1] = ~b.w[1] + 1;
        if (b.w[1] == 0)
            b.w[0]++;
    }
    return b.ll;
}
