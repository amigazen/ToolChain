/*
 * aclib/strtol.c - strtol, strtoul, atoi, atol (32-bit; strtoll.c has
 * the long long forms).
 */
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>

/* digits in base, from s; *neg the sign; returns the end, or NULL */
static const char *scan(const char *s, int *base, int *neg)
{
    while (isspace((unsigned char) *s))
        s++;
    *neg = 0;
    if (*s == '-' || *s == '+')
        *neg = *s++ == '-';
    if ((*base == 0 || *base == 16) && s[0] == '0'
        && (s[1] == 'x' || s[1] == 'X') && isxdigit((unsigned char) s[2])) {
        *base = 16;
        return s + 2;
    }
    if (*base == 0)
        *base = s[0] == '0' ? 8 : 10;
    return s;
}

static int digit(int c, int base)
{
    int             d;

    if (c >= '0' && c <= '9')
        d = c - '0';
    else if (c >= 'a' && c <= 'z')
        d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'Z')
        d = c - 'A' + 10;
    else
        return -1;
    return d < base ? d : -1;
}

/* the magnitude, saturated at lim (with ERANGE) */
static unsigned long conv(const char *s, char **end, int base, int *neg,
                          unsigned long lim_pos, unsigned long lim_neg)
{
    const char     *p, *start = s;
    unsigned long   v, lim, cut;
    int             d, over;

    if (base < 0 || base == 1 || base > 36) {
        errno = EINVAL;
        if (end != NULL)
            *end = (char *) start;
        return 0;
    }
    p = scan(s, &base, neg);
    lim = *neg ? lim_neg : lim_pos;
    cut = lim / (unsigned long) base;
    v = 0;
    over = 0;
    s = p;
    while ((d = digit((unsigned char) *p, base)) >= 0) {
        if (v > cut || (v == cut && (unsigned long) d > lim - cut * base))
            over = 1;
        else
            v = v * base + d;
        p++;
    }
    if (end != NULL)
        *end = (char *) (p == s ? start : p);
    if (over) {
        errno = ERANGE;
        return lim;
    }
    return v;
}

long strtol(const char *s, char **end, int base)
{
    unsigned long   v;
    int             neg;

    v = conv(s, end, base, &neg, (unsigned long) LONG_MAX,
             (unsigned long) LONG_MAX + 1UL);
    return neg ? (long) (0UL - v) : (long) v;
}

unsigned long strtoul(const char *s, char **end, int base)
{
    unsigned long   v;
    int             neg;

    v = conv(s, end, base, &neg, ULONG_MAX, ULONG_MAX);
    return neg ? 0UL - v : v;
}

int atoi(const char *s)
{
    return (int) strtol(s, NULL, 10);
}

long atol(const char *s)
{
    return strtol(s, NULL, 10);
}
