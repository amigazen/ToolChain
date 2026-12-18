/*
 * aclib/vformat.c - the formatting engine of every printf in ac.lib.
 *
 * C99 conversions d i u o x X c s p n % and e E f F g G a A (those in
 * fmtflt.c), flags - + space # 0, width and precision (also *), and
 * the length modifiers hh h l ll j z t L.  Output goes through put() in
 * runs, so sprintf and fprintf share it.
 */
#include "aclib.h"
#include <string.h>
#include <stdarg.h>

static const char zeros16[] = "0000000000000000";
static const char blanks16[] = "                ";

static int fill(__ac_putfn put, void *arg, const char *with, int n)
{
    int             k, t;

    for (t = n; t > 0; t -= k) {
        k = t > 16 ? 16 : t;
        put(arg, with, k);
    }
    return n > 0 ? n : 0;
}

int __ac_fmtemit(__ac_putfn put, void *arg, int flags, int width,
                 const char *pfx, int pfxlen, int zeros,
                 const char *body, int len)
{
    int             pad, n;

    if (zeros < 0)
        zeros = 0;
    pad = width - pfxlen - zeros - len;
    if (pad > 0 && (flags & __F_ZERO) && !(flags & __F_MINUS)) {
        zeros += pad;
        pad = 0;
    }
    n = 0;
    if (pad > 0 && !(flags & __F_MINUS))
        n += fill(put, arg, blanks16, pad);
    if (pfxlen > 0) {
        put(arg, pfx, pfxlen);
        n += pfxlen;
    }
    n += fill(put, arg, zeros16, zeros);
    if (len > 0) {
        put(arg, body, len);
        n += len;
    }
    if (pad > 0 && (flags & __F_MINUS))
        n += fill(put, arg, blanks16, pad);
    return n;
}

int __ac_vformat(__ac_putfn put, void *arg, const char *fmt, char *ap)
{
    const char     *s;
    char            buf[24], pfx[2], *p;
    int             total, flags, width, prec, len, plen, base, upper;
    int             conv, lmod, neg;
    unsigned long   u;
    unsigned long long uu;

    total = 0;
    for (;;) {
        for (s = fmt; *fmt != '\0' && *fmt != '%'; fmt++)
            ;
        if (fmt > s) {
            put(arg, s, (int) (fmt - s));
            total += (int) (fmt - s);
        }
        if (*fmt == '\0')
            return total;
        fmt++;

        flags = 0;
        for (;; fmt++) {
            if (*fmt == '-') flags |= __F_MINUS;
            else if (*fmt == '+') flags |= __F_PLUS;
            else if (*fmt == ' ') flags |= __F_SPACE;
            else if (*fmt == '#') flags |= __F_ALT;
            else if (*fmt == '0') flags |= __F_ZERO;
            else break;
        }
        width = 0;
        if (*fmt == '*') {
            fmt++;
            width = va_arg(ap, int);
            if (width < 0) {
                flags |= __F_MINUS;
                width = -width;
            }
        }
        else
            while (*fmt >= '0' && *fmt <= '9')
                width = width * 10 + (*fmt++ - '0');
        prec = -1;
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') {
                fmt++;
                prec = va_arg(ap, int);
                if (prec < 0)
                    prec = -1;
            }
            else
                while (*fmt >= '0' && *fmt <= '9')
                    prec = prec * 10 + (*fmt++ - '0');
        }
        /* lmod: 0 int, 'h' short, 'H' char, 'l' long, 'q' long long */
        lmod = 0;
        switch (*fmt) {
        case 'h':
            lmod = 'h';
            if (*++fmt == 'h') {
                lmod = 'H';
                fmt++;
            }
            break;
        case 'l':
            lmod = 'l';
            if (*++fmt == 'l') {
                lmod = 'q';
                fmt++;
            }
            break;
        case 'j':
            lmod = 'q';
            fmt++;
            break;
        case 'z': case 't': case 'L':
            lmod = 'l';
            fmt++;
            break;
        }
        conv = *fmt++;
        plen = 0;
        upper = 0;
        neg = 0;
        switch (conv) {
        case 'd':
        case 'i':
            base = 10;
            if (lmod == 'q') {
                long long v = va_arg(ap, long long);

                if (v < 0) {
                    neg = 1;
                    uu = (unsigned long long) -v;
                }
                else
                    uu = (unsigned long long) v;
            }
            else {
                long v = va_arg(ap, long);

                if (lmod == 'h')
                    v = (short) v;
                else if (lmod == 'H')
                    v = (signed char) v;
                if (v < 0) {
                    neg = 1;
                    uu = (unsigned long) -v;
                }
                else
                    uu = (unsigned long) v;
            }
            if (neg)
                pfx[plen++] = '-';
            else if (flags & __F_PLUS)
                pfx[plen++] = '+';
            else if (flags & __F_SPACE)
                pfx[plen++] = ' ';
            goto number;
        case 'o':
            base = 8;
            goto unsign;
        case 'X':
            upper = 1;
            /* fall through */
        case 'x':
            base = 16;
            goto unsign;
        case 'p':
            base = 16;
            lmod = 'l';
            flags |= __F_ALT;
            goto unsign;
        case 'u':
            base = 10;
        unsign:
            if (lmod == 'q')
                uu = va_arg(ap, unsigned long long);
            else {
                u = va_arg(ap, unsigned long);
                if (lmod == 'h')
                    u = (unsigned short) u;
                else if (lmod == 'H')
                    u = (unsigned char) u;
                uu = u;
            }
            if ((flags & __F_ALT) && base == 16 && (uu != 0 || conv == 'p')) {
                pfx[plen++] = '0';
                pfx[plen++] = upper ? 'X' : 'x';
            }
        number:
            p = buf + sizeof buf;
            {
                union { unsigned long long q; unsigned long w[2]; unsigned short h[4]; } x;
                const char     *dg = upper ? "0123456789ABCDEF" : "0123456789abcdef";
                unsigned long   r;
                int             i;

                x.q = uu;
                /* 64 bits: divide by base 16 bits at a time (no helpers) */
                while (x.w[0] != 0) {
                    r = 0;
                    for (i = 0; i < 4; i++) {
                        r = (r << 16) | x.h[i];
                        x.h[i] = (unsigned short) (r / (unsigned) base);
                        r %= (unsigned) base;
                    }
                    *--p = dg[r];
                }
                u = x.w[1];
                while (u != 0) {
                    if (base == 16)
                        *--p = dg[u & 15], u >>= 4;
                    else if (base == 8)
                        *--p = (char) ('0' + (u & 7)), u >>= 3;
                    else
                        *--p = (char) ('0' + u % 10), u /= 10;
                }
            }
            len = (int) (buf + sizeof buf - p);
            if (prec < 0) {
                prec = 1;
            }
            else
                flags &= ~__F_ZERO;
            if (base == 8 && (flags & __F_ALT) && prec <= len)
                prec = len + 1;
            total += __ac_fmtemit(put, arg, flags, width, pfx, plen,
                                  prec - len, p, len);
            break;
        case 'c':
            buf[0] = (char) va_arg(ap, int);
            total += __ac_fmtemit(put, arg, flags & ~__F_ZERO, width, pfx, 0, 0, buf, 1);
            break;
        case 's':
            s = va_arg(ap, const char *);
            if (s == NULL)
                s = "(null)";
            if (prec >= 0) {
                p = (char *) memchr(s, 0, (size_t) prec);
                len = p != NULL ? (int) (p - s) : prec;
            }
            else
                len = (int) strlen(s);
            total += __ac_fmtemit(put, arg, flags & ~__F_ZERO, width, pfx, 0, 0, s, len);
            break;
        case 'n':
            p = va_arg(ap, char *);
            if (lmod == 'H')
                *(signed char *) p = (signed char) total;
            else if (lmod == 'h')
                *(short *) p = (short) total;
            else if (lmod == 'q')
                *(long long *) p = total;
            else
                *(long *) p = total;
            break;
        case 'e': case 'E': case 'f': case 'F':
        case 'g': case 'G': case 'a': case 'A':
            total += __ac_fmtflt(put, arg, va_arg(ap, double), conv, flags, width, prec);
            break;
        case '%':
            put(arg, "%", 1);
            total++;
            break;
        default:
            /* unknown: print it as it was written */
            if (conv == '\0')
                return total;
            buf[0] = '%';
            buf[1] = (char) conv;
            put(arg, buf, 2);
            total += 2;
            break;
        }
    }
}
