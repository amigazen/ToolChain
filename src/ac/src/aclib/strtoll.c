/*
 * aclib/strtoll.c - strtoll, strtoull, atoll.
 */
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>

static unsigned long long conv(const char *s, char **end, int base,
                               int *neg, unsigned long long lim_pos,
                               unsigned long long lim_neg)
{
    const char     *p, *start = s;
    unsigned long long v, lim;
    int             d, over;

    while (isspace((unsigned char) *s))
        s++;
    *neg = 0;
    if (*s == '-' || *s == '+')
        *neg = *s++ == '-';
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')
        && isxdigit((unsigned char) s[2])) {
        base = 16;
        s += 2;
    }
    else if (base == 0)
        base = s[0] == '0' ? 8 : 10;
    lim = *neg ? lim_neg : lim_pos;
    v = 0;
    over = 0;
    for (p = s;; p++) {
        int             c = (unsigned char) *p;

        d = c >= '0' && c <= '9' ? c - '0'
          : c >= 'a' && c <= 'z' ? c - 'a' + 10
          : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 99;
        if (d >= base)
            break;
        if (v > (lim - d) / base)
            over = 1;
        else
            v = v * base + d;
    }
    if (end != NULL)
        *end = (char *) (p == s ? start : p);
    if (over) {
        errno = ERANGE;
        return lim;
    }
    return v;
}

long long strtoll(const char *s, char **end, int base)
{
    unsigned long long v;
    int             neg;

    v = conv(s, end, base, &neg, (unsigned long long) LLONG_MAX,
             (unsigned long long) LLONG_MAX + 1ULL);
    return neg ? (long long) (0ULL - v) : (long long) v;
}

unsigned long long strtoull(const char *s, char **end, int base)
{
    unsigned long long v;
    int             neg;

    v = conv(s, end, base, &neg, ULLONG_MAX, ULLONG_MAX);
    return neg ? 0ULL - v : v;
}

long long atoll(const char *s)
{
    return strtoll(s, NULL, 10);
}
