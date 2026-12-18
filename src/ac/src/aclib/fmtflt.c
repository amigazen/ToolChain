/*
 * aclib/fmtflt.c - printf's %e %f %g %a (and upper case).
 *
 * The value is scaled by powers of ten into [1, 10) and 17 significant
 * digits are taken from it in two 32-bit pieces; rounding is done on
 * those decimal digits.  Good to about 16 digits, which is what a double
 * holds, without any big-number arithmetic.  Only the basic IEEE double
 * operations are used (no transcendental library).
 */
#include "aclib.h"

#define NDIG 17

static const double big[9] = {
    1e1, 1e2, 1e4, 1e8, 1e16, 1e32, 1e64, 1e128, 1e256
};

/* dig[1..NDIG] = the digits of v (> 0, finite); returns the exponent */
static int digits(double v, char *dig)
{
    int             e, i;
    unsigned long   hi, lo;
    double          r;

    e = 0;
    if (v >= 10.0) {
        for (i = 8; i >= 0; i--)
            if (v >= big[i]) {
                v /= big[i];
                e += 1 << i;
            }
    }
    else if (v < 1.0) {
        for (i = 8; i >= 0; i--)
            if (v * big[i] < 10.0) {
                v *= big[i];
                e -= 1 << i;
            }
    }
    while (v >= 10.0) {
        v /= 10.0;
        e++;
    }
    while (v < 1.0) {
        v *= 10.0;
        e--;
    }
    /* 9 digits, then 8 more */
    r = v * 1e8;
    hi = (unsigned long) r;
    lo = (unsigned long) ((r - (double) hi) * 1e8);
    if (hi > 999999999UL) {             /* scaling left v a hair >= 10 */
        hi = 999999999UL;
        lo = 99999999UL;
    }
    for (i = 9; i >= 1; i--) {
        dig[i] = (char) (hi % 10);
        hi /= 10;
    }
    for (i = NDIG; i >= 10; i--) {
        dig[i] = (char) (lo % 10);
        lo /= 10;
    }
    dig[0] = 0;
    return e;
}

/*
 * tz2e: trailing zero bits of the 53-bit mantissa M plus the binary
 * exponent E (v = M * 2^E).  A digit string ending ...5000 is an exact
 * decimal tie at 10^p only when v * 10^p * 2 = M * 5^p * 2^(E+p+1) is an
 * odd integer, that is tz2e + p + 1 == 0; those round half to even, as C
 * libraries do (0.5 -> 0, 2.5 -> 2).  Other ties round half up.
 */
static int tz2e;

/*
 * Keep n significant digits (0 <= n); a carry out of the first digit
 * moves everything right and raises the exponent.
 */
static int round_at(char *dig, int n, int e)
{
    int             i, up;

    if (n >= NDIG)
        return e;
    if (n < 0) {
        for (i = 1; i <= NDIG; i++)
            dig[i] = 0;
        return e;
    }
    up = dig[n + 1] >= 5;
    if (dig[n + 1] == 5 && (dig[n] & 1) == 0 && tz2e + (n - 1 - e) + 1 == 0) {
        for (i = n + 2; i <= NDIG && dig[i] == 0; i++)
            ;
        if (i > NDIG)
            up = 0;
    }
    if (up) {
        for (i = n; i >= 0; i--) {
            if (++dig[i] < 10)
                break;
            dig[i] = 0;
        }
    }
    for (i = n + 1; i <= NDIG; i++)
        dig[i] = 0;
    if (dig[0] != 0) {
        for (i = NDIG; i >= 1; i--)
            dig[i] = dig[i - 1];
        dig[0] = 0;
        e++;
    }
    return e;
}

/* the digit at decimal position k (10^k), from the digits and exponent */
static char digit_at(const char *dig, int e, int k)
{
    int             i = e - k + 1;

    return (char) ('0' + (i >= 1 && i <= NDIG ? dig[i] : 0));
}

int __ac_fmtflt(__ac_putfn put, void *arg, double v, int conv,
                int flags, int width, int prec)
{
    char            out[360], dig[NDIG + 1], pfx[3], *p;
    unsigned long   w0, w1;
    int             e, k, n, plen, upper, gmode, strip, len;
    union { double d; unsigned long w[2]; } bits;

    bits.d = v;
    w0 = bits.w[0];
    w1 = bits.w[1];
    upper = conv == 'E' || conv == 'F' || conv == 'G' || conv == 'A';
    plen = 0;
    if (w0 & 0x80000000UL) {
        pfx[plen++] = '-';
        w0 &= 0x7FFFFFFFUL;
        bits.w[0] = w0;
        v = bits.d;
    }
    else if (flags & __F_PLUS)
        pfx[plen++] = '+';
    else if (flags & __F_SPACE)
        pfx[plen++] = ' ';

    if ((w0 & 0x7FF00000UL) == 0x7FF00000UL) {
        p = (w0 & 0x000FFFFFUL) || w1 ? (upper ? "NAN" : "nan")
                                     : (upper ? "INF" : "inf");
        return __ac_fmtemit(put, arg, flags & ~__F_ZERO, width,
                            pfx, plen, 0, p, 3);
    }

    if (conv == 'a' || conv == 'A') {
        /* hex: 0x1.hhhp+d; 13 digits hold the mantissa exactly */
        const char     *hx = upper ? "0123456789ABCDEF" : "0123456789abcdef";
        int             bexp = (int) ((w0 >> 20) & 0x7FF), lead;
        char            nib[14];

        for (k = 0; k < 13; k++)
            nib[k] = (char) (k < 5 ? (w0 >> (16 - 4 * k)) & 15
                                   : (w1 >> (28 - 4 * (k - 5))) & 15);
        lead = bexp != 0;
        if (prec >= 0 && prec < 13) {
            /* round to nearest, ties to even */
            int             up = nib[prec] > 8;

            if (nib[prec] == 8) {
                for (k = prec + 1; k < 13 && nib[k] == 0; k++)
                    ;
                up = k < 13 || (prec > 0 ? nib[prec - 1] & 1 : lead & 1);
            }
            for (k = prec; k < 13; k++)
                nib[k] = 0;
            if (up) {
                for (k = prec - 1; k >= 0; k--) {
                    if (++nib[k] < 16)
                        break;
                    nib[k] = 0;
                }
                if (k < 0)
                    lead++;
            }
        }
        else if (prec < 0) {
            for (prec = 13; prec > 0 && nib[prec - 1] == 0; prec--)
                ;
        }
        else
            prec = 13;
        pfx[plen++] = '0';
        pfx[plen++] = upper ? 'X' : 'x';
        p = out;
        *p++ = (char) ('0' + lead);
        if (prec > 0 || (flags & __F_ALT))
            *p++ = '.';
        for (k = 0; k < prec; k++)
            *p++ = hx[(int) nib[k]];
        e = (w0 | w1) == 0 ? 0 : bexp == 0 ? -1022 : bexp - 1023;
        *p++ = upper ? 'P' : 'p';
        *p++ = (char) (e < 0 ? '-' : '+');
        if (e < 0)
            e = -e;
        if (e >= 1000) *p++ = (char) ('0' + e / 1000);
        if (e >= 100) *p++ = (char) ('0' + e / 100 % 10);
        if (e >= 10) *p++ = (char) ('0' + e / 10 % 10);
        *p++ = (char) ('0' + e % 10);
        return __ac_fmtemit(put, arg, flags, width, pfx, plen, 0, out,
                            (int) (p - out));
    }

    {
        int             bexp = (int) ((w0 >> 20) & 0x7FF), tz;
        unsigned long   lo = w1, hi = w0 & 0xFFFFFUL;

        if (bexp != 0)
            hi |= 0x100000UL;
        tz = 0;
        if (lo == 0) {
            tz = 32;
            lo = hi;
        }
        while (lo != 0 && (lo & 1) == 0) {
            lo >>= 1;
            tz++;
        }
        tz2e = tz + (bexp == 0 ? -1074 : bexp - 1075);
    }
    if (prec < 0)
        prec = 6;
    /* 309 integer digits + 40 decimals fit out[]; past 17 all are 0 */
    if (prec > 40)
        prec = 40;
    if (v == 0.0) {
        for (k = 0; k <= NDIG; k++)
            dig[k] = 0;
        e = 0;
    }
    else
        e = digits(v, dig);

    gmode = conv == 'g' || conv == 'G';
    strip = 0;
    if (gmode) {
        if (prec == 0)
            prec = 1;
        if (v != 0.0)
            e = round_at(dig, prec, e);
        if (e < -4 || e >= prec) {
            conv = upper ? 'E' : 'e';
            prec = prec - 1;
        }
        else {
            conv = 'f';
            prec = prec - 1 - e;
        }
        strip = !(flags & __F_ALT);
    }

    p = out;
    if (conv == 'e' || conv == 'E') {
        if (v != 0.0)
            e = round_at(dig, prec + 1, e);
        *p++ = (char) ('0' + dig[1]);
        if (prec > 0 || (flags & __F_ALT))
            *p++ = '.';
        for (k = 2; k <= prec + 1; k++)
            *p++ = (char) ('0' + (k <= NDIG ? dig[k] : 0));
        if (strip) {
            while (p[-1] == '0')
                p--;
            if (p[-1] == '.')
                p--;
        }
        if (v == 0.0)
            e = 0;
        *p++ = upper ? 'E' : 'e';
        *p++ = (char) (e < 0 ? '-' : '+');
        if (e < 0)
            e = -e;
        if (e >= 100)
            *p++ = (char) ('0' + e / 100);
        *p++ = (char) ('0' + e / 10 % 10);
        *p++ = (char) ('0' + e % 10);
    }
    else {
        /* %f: keep the digits down to 10^-prec */
        if (v != 0.0)
            e = round_at(dig, e + 1 + prec, e);
        if (e < 0)
            *p++ = '0';
        else
            for (k = e; k >= 0; k--)
                *p++ = digit_at(dig, e, k);
        if (prec > 0 || (flags & __F_ALT))
            *p++ = '.';
        for (k = 1; k <= prec; k++)
            *p++ = digit_at(dig, e, -k);
        if (strip && prec > 0) {
            while (p[-1] == '0')
                p--;
            if (p[-1] == '.')
                p--;
        }
    }
    len = (int) (p - out);
    return __ac_fmtemit(put, arg, flags, width, pfx, plen, 0, out, len);
}
