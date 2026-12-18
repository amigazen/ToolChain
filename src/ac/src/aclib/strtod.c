/*
 * aclib/strtod.c - strtod, strtof, atof: decimal and hex (0x1.8p3),
 * inf, nan.  Up to 19 significant digits are kept, then scaled by a
 * power of ten built by squaring, so good to about 1 ulp.
 */
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>

static const double p10[9] = {
    1e1, 1e2, 1e4, 1e8, 1e16, 1e32, 1e64, 1e128, 1e256
};

static int lowmatch(const char *s, const char *w)
{
    for (; *w; s++, w++)
        if ((*s | 0x20) != *w)
            return 0;
    return 1;
}

double strtod(const char *s, char **end)
{
    const char     *p, *start = s;
    unsigned long   hi, lo;
    int             neg, nd, e, esign, ex, i, any, hex;
    double          v, scale;
    union { double d; unsigned long w[2]; } u;

    while (isspace((unsigned char) *s))
        s++;
    neg = 0;
    if (*s == '-' || *s == '+')
        neg = *s++ == '-';
    if (lowmatch(s, "inf")) {
        p = s + (lowmatch(s, "infinity") ? 8 : 3);
        u.w[0] = 0x7FF00000UL;
        u.w[1] = 0;
        v = u.d;
        goto done;
    }
    if (lowmatch(s, "nan")) {
        p = s + 3;
        u.w[0] = 0x7FF80000UL;
        u.w[1] = 0;
        v = u.d;
        goto done;
    }
    hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    if (hex)
        s += 2;
    /* mantissa: first 9 digits in hi, next 10 in lo (decimal) */
    hi = lo = 0;
    nd = 0;
    e = 0;
    any = 0;
    v = 0.0;
    for (p = s;; p++) {
        int             c = (unsigned char) *p, d;

        if (c == '.') {
            if (any & 2)
                break;
            any |= 2;
            continue;
        }
        if (hex)
            d = c >= '0' && c <= '9' ? c - '0'
              : (c | 0x20) >= 'a' && (c | 0x20) <= 'f' ? (c | 0x20) - 'a' + 10 : -1;
        else
            d = c >= '0' && c <= '9' ? c - '0' : -1;
        if (d < 0)
            break;
        any |= 1;
        if (hex) {
            v = v * 16.0 + d;
            if (any & 2)
                e -= 4;
            continue;
        }
        if (nd == 0 && d == 0) {
            if (any & 2)
                e--;
            continue;
        }
        if (nd < 9)
            hi = hi * 10 + d;
        else if (nd < 19)
            lo = lo * 10 + d;
        else if (!(any & 2))
            e++;
        if (nd < 19 && (any & 2))
            e--;
        nd++;
    }
    if (!(any & 1)) {
        p = start;
        v = 0.0;
        neg = 0;
        goto done;
    }
    if ((*p | 0x20) == (hex ? 'p' : 'e')) {
        const char     *q = p + 1;

        esign = 1;
        if (*q == '-' || *q == '+')
            esign = *q++ == '-' ? -1 : 1;
        if (*q >= '0' && *q <= '9') {
            ex = 0;
            while (*q >= '0' && *q <= '9') {
                if (ex < 10000)
                    ex = ex * 10 + (*q - '0');
                q++;
            }
            e += esign * ex;
            p = q;
        }
    }
    if (hex) {
        /* v * 2^e */
        scale = e < 0 ? 0.5 : 2.0;
        for (i = e < 0 ? -e : e; i > 0; i >>= 1) {
            if (i & 1)
                v *= scale;
            scale *= scale;
        }
        goto done;
    }
    v = (double) hi;
    if (nd > 9) {
        double          m = 1.0;

        for (i = nd < 19 ? nd - 9 : 10; i > 0; i--)
            m *= 10.0;
        v = v * m + (double) lo;
    }
    if (e != 0) {
        int             k = e < 0 ? -e : e;

        if (k > 400) {
            v = e < 0 ? 0.0 : v * 1e308 * 10.0;
        }
        else {
            /* 10^k overflows past 308: take 10^256 out first */
            if (k > 300) {
                if (e < 0)
                    v /= 1e256;
                else
                    v *= 1e256;
                k -= 256;
            }
            scale = 1.0;
            for (i = 0; k != 0; i++, k >>= 1)
                if (k & 1)
                    scale *= p10[i];
            if (e < 0)
                v /= scale;
            else
                v *= scale;
        }
    }
    u.d = v;
    if ((u.w[0] & 0x7FF00000UL) == 0x7FF00000UL
        || (v == 0.0 && hi != 0))
        errno = ERANGE;
done:
    if (end != NULL)
        *end = (char *) p;
    return neg ? -v : v;
}

float strtof(const char *s, char **end)
{
    return (float) strtod(s, end);
}

double atof(const char *s)
{
    return strtod(s, NULL);
}
