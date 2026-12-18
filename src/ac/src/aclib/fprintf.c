/*
 * aclib/fprintf.c - printf, fprintf, vprintf, vfprintf.
 */
#include "aclib.h"
#include <stdarg.h>

static int to_file(void *arg, const char *s, int n)
{
    return (int) fwrite(s, 1, (size_t) n, (FILE *) arg);
}

int vfprintf(FILE *fp, const char *fmt, va_list ap)
{
    int             n;

    n = __ac_vformat(to_file, fp, fmt, ap);
    return ferror(fp) ? -1 : n;
}

int vprintf(const char *fmt, va_list ap)
{
    return vfprintf(stdout, fmt, ap);
}

int fprintf(FILE *fp, const char *fmt, ...)
{
    va_list         ap;
    int             n;

    va_start(ap, fmt);
    n = vfprintf(fp, fmt, ap);
    va_end(ap);
    return n;
}

int printf(const char *fmt, ...)
{
    va_list         ap;
    int             n;

    va_start(ap, fmt);
    n = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return n;
}
