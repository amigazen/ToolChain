/*
 * aclib/sprintf.c - sprintf, snprintf, vsprintf, vsnprintf.  No stdio
 * streams: a program that only formats into strings links none.
 */
#include "aclib.h"
#include <stdarg.h>
#include <string.h>

struct strout {
    char           *p;
    size_t          left;           /* room before the final '\0' */
};

static int to_str(void *arg, const char *s, int n)
{
    struct strout  *o = (struct strout *) arg;
    size_t          k = (size_t) n;

    if (k > o->left)
        k = o->left;
    memcpy(o->p, s, k);
    o->p += k;
    o->left -= k;
    return n;
}

int vsnprintf(char *s, size_t size, const char *fmt, va_list ap)
{
    struct strout   o;
    int             n;

    o.p = s;
    o.left = size > 0 ? size - 1 : 0;
    n = __ac_vformat(to_str, &o, fmt, ap);
    if (size > 0)
        *o.p = '\0';
    return n;
}

int vsprintf(char *s, const char *fmt, va_list ap)
{
    return vsnprintf(s, 0x7FFFFFFFUL, fmt, ap);
}

int snprintf(char *s, size_t size, const char *fmt, ...)
{
    va_list         ap;
    int             n;

    va_start(ap, fmt);
    n = vsnprintf(s, size, fmt, ap);
    va_end(ap);
    return n;
}

int sprintf(char *s, const char *fmt, ...)
{
    va_list         ap;
    int             n;

    va_start(ap, fmt);
    n = vsnprintf(s, 0x7FFFFFFFUL, fmt, ap);
    va_end(ap);
    return n;
}
