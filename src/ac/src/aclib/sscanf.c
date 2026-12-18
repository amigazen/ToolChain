/*
 * aclib/sscanf.c - sscanf, vsscanf.
 */
#include "aclib.h"
#include <stdarg.h>

static int sget(void *arg)
{
    const unsigned char **p = (const unsigned char **) arg;

    return **p != '\0' ? *(*p)++ : EOF;
}

static void sunget(void *arg, int c)
{
    (*(const unsigned char **) arg)--;
}

int vsscanf(const char *s, const char *fmt, va_list ap)
{
    return __ac_vscan(sget, sunget, &s, fmt, ap);
}

int sscanf(const char *s, const char *fmt, ...)
{
    va_list         ap;
    int             n;

    va_start(ap, fmt);
    n = __ac_vscan(sget, sunget, &s, fmt, ap);
    va_end(ap);
    return n;
}
