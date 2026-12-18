/*
 * aclib/vscan.c - the scanf engine: d i u o x X c s [ ] p n % and
 * e f g a (E F G A), with *, widths and hh h l ll j z t L.
 * Numbers are gathered into a buffer and converted by strtol/strtod,
 * so they read exactly as those do.
 */
#include "aclib.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>

#define NBUF 80

int __ac_vscan(__ac_getfn get, __ac_ungetfn unget, void *arg,
               const char *fmt, char *ap)
{
    char            nb[NBUF], set[256], *dst, *end;
    int             c, n, count, width, skip, lmod, conv, nread, neg, k;
    int             base, isfloat;

    count = 0;
    nread = 0;
    c = 0;
    for (; *fmt != '\0'; fmt++) {
        if (isspace((unsigned char) *fmt)) {
            while (isspace(c = get(arg)))
                nread++;
            if (c != EOF)
                unget(arg, c);
            continue;
        }
        if (*fmt != '%' || fmt[1] == '%') {
            if (*fmt == '%')
                fmt++;
            if ((c = get(arg)) != (unsigned char) *fmt) {
                if (c != EOF)
                    unget(arg, c);
                return c == EOF && count == 0 ? EOF : count;
            }
            nread++;
            continue;
        }
        fmt++;
        skip = *fmt == '*';
        if (skip)
            fmt++;
        width = 0;
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
        lmod = 0;
        if (*fmt == 'h') {
            lmod = 'h';
            if (*++fmt == 'h') {
                lmod = 'H';
                fmt++;
            }
        }
        else if (*fmt == 'l') {
            lmod = 'l';
            if (*++fmt == 'l') {
                lmod = 'q';
                fmt++;
            }
        }
        else if (*fmt == 'j') {
            lmod = 'q';
            fmt++;
        }
        else if (*fmt == 'z' || *fmt == 't') {
            fmt++;
        }
        else if (*fmt == 'L') {
            lmod = 'l';
            fmt++;
        }
        conv = *fmt;
        if (conv == '\0')
            break;
        if (conv == 'n') {
            if (!skip) {
                if (lmod == 'H')
                    *va_arg(ap, signed char *) = (signed char) nread;
                else if (lmod == 'h')
                    *va_arg(ap, short *) = (short) nread;
                else
                    *va_arg(ap, int *) = nread;
            }
            continue;
        }
        /* all but %c and %[ skip leading white space */
        if (conv != 'c' && conv != '[') {
            while (isspace(c = get(arg)))
                nread++;
        }
        else
            c = get(arg);
        if (c == EOF)
            return count == 0 ? EOF : count;

        if (conv == 'c' || conv == 's' || conv == '[') {
            if (conv == '[') {
                fmt++;
                neg = *fmt == '^';
                if (neg)
                    fmt++;
                memset(set, neg, sizeof set);
                if (*fmt == ']')
                    set[(unsigned char) *fmt++] = (char) !neg;
                for (; *fmt != '\0' && *fmt != ']'; fmt++) {
                    if (fmt[1] == '-' && fmt[2] != ']' && fmt[2] != '\0') {
                        for (k = (unsigned char) fmt[0]; k <= (unsigned char) fmt[2]; k++)
                            set[k] = (char) !neg;
                        fmt += 2;
                    }
                    else
                        set[(unsigned char) *fmt] = (char) !neg;
                }
                if (*fmt == '\0')
                    fmt--;
            }
            if (width == 0)
                width = conv == 'c' ? 1 : 0x7FFFFFFF;
            dst = skip ? NULL : va_arg(ap, char *);
            n = 0;
            while (c != EOF && n < width) {
                if (conv == 's' && isspace(c))
                    break;
                if (conv == '[' && !set[c])
                    break;
                if (dst != NULL)
                    *dst++ = (char) c;
                n++;
                if (n < width)
                    c = get(arg);
                else
                    c = 0x100;          /* nothing held back */
            }
            if (c != EOF && c != 0x100)
                unget(arg, c);
            if (n == 0 || (conv == 'c' && n < width))
                return count;
            nread += n;
            if (dst != NULL && conv != 'c')
                *dst = '\0';
            if (!skip)
                count++;
            continue;
        }

        /* numbers: gather the characters strtol/strtod would take */
        isfloat = conv == 'e' || conv == 'f' || conv == 'g' || conv == 'a'
               || conv == 'E' || conv == 'F' || conv == 'G' || conv == 'A';
        base = conv == 'd' || conv == 'u' ? 10 : conv == 'o' ? 8
             : conv == 'x' || conv == 'X' || conv == 'p' ? 16 : 0;
        if (!isfloat && conv != 'd' && conv != 'i' && conv != 'u'
            && conv != 'o' && conv != 'x' && conv != 'X' && conv != 'p') {
            unget(arg, c);
            return count;
        }
        if (width == 0 || width > NBUF - 1)
            width = NBUF - 1;
        n = 0;
        if (c == '+' || c == '-') {
            nb[n++] = (char) c;
            c = get(arg);
        }
        if (c == '0' && n < width && (base == 0 || base == 16 || isfloat)) {
            nb[n++] = (char) c;
            c = get(arg);
            if ((c == 'x' || c == 'X') && n < width) {
                nb[n++] = (char) c;
                c = get(arg);
                if (base == 0)
                    base = 16;
            }
            else if (base == 0 && !isfloat)
                base = 8;
        }
        if (base == 0 && !isfloat)
            base = 10;
        while (c != EOF && n < width) {
            if (isfloat ? (isxdigit(c) || c == '.' || c == 'e' || c == 'E'
                           || c == 'p' || c == 'P'
                           || ((c == '+' || c == '-')
                               && ((nb[n - 1] | 0x20) == 'e' || (nb[n - 1] | 0x20) == 'p'))
                           || c == 'n' || c == 'N' || c == 'i' || c == 'I'
                           || c == 'a' || c == 'A' || c == 't' || c == 'T'
                           || c == 'y' || c == 'Y')
                : (base == 16 ? isxdigit(c) : base == 8 ? c >= '0' && c <= '7'
                   : isdigit(c))) {
                nb[n++] = (char) c;
                c = get(arg);
            }
            else
                break;
        }
        nb[n] = '\0';
        if (c != EOF)
            unget(arg, c);
        if (isfloat) {
            double          v = strtod(nb, &end);

            if (end == nb)
                return count;
            /* give back what strtod did not use */
            for (k = n - 1; k >= (int) (end - nb); k--)
                unget(arg, (unsigned char) nb[k]);
            nread += (int) (end - nb);
            if (!skip) {
                if (lmod == 'l')
                    *va_arg(ap, double *) = v;
                else
                    *va_arg(ap, float *) = (float) v;
                count++;
            }
            continue;
        }
        if (lmod == 'q') {
            long long       v;

            v = conv == 'd' || conv == 'i' ? strtoll(nb, &end, base)
              : (long long) strtoull(nb, &end, base);
            if (end == nb)
                return count;
            if (!skip)
                *va_arg(ap, long long *) = v;
        }
        else {
            long            v;

            v = conv == 'd' || conv == 'i' ? strtol(nb, &end, base)
              : (long) strtoul(nb, &end, base);
            if (end == nb)
                return count;
            if (!skip) {
                if (lmod == 'H')
                    *va_arg(ap, char *) = (char) v;
                else if (lmod == 'h')
                    *va_arg(ap, short *) = (short) v;
                else
                    *va_arg(ap, long *) = v;
            }
        }
        nread += n;
        if (!skip)
            count++;
    }
    return count;
}
