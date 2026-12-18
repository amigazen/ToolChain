/*
 * aclib/fscanf.c - scanf, fscanf, vscanf, vfscanf.
 */
#include "aclib.h"
#include <stdarg.h>

static int fget(void *arg)
{
    return getc((FILE *) arg);
}

static void funget(void *arg, int c)
{
    ungetc(c, (FILE *) arg);
}

int vfscanf(FILE *fp, const char *fmt, va_list ap)
{
    return __ac_vscan(fget, funget, fp, fmt, ap);
}

int vscanf(const char *fmt, va_list ap)
{
    return __ac_vscan(fget, funget, stdin, fmt, ap);
}

int fscanf(FILE *fp, const char *fmt, ...)
{
    va_list         ap;
    int             n;

    va_start(ap, fmt);
    n = __ac_vscan(fget, funget, fp, fmt, ap);
    va_end(ap);
    return n;
}

int scanf(const char *fmt, ...)
{
    va_list         ap;
    int             n;

    va_start(ap, fmt);
    n = __ac_vscan(fget, funget, stdin, fmt, ap);
    va_end(ap);
    return n;
}
