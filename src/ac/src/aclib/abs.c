/*
 * aclib/abs.c - abs, labs, llabs, div, ldiv, lldiv.
 */
#include <stdlib.h>

#undef abs
#undef labs

int abs(int j) { return j < 0 ? -j : j; }
long labs(long j) { return j < 0 ? -j : j; }
long long llabs(long long j) { return j < 0 ? -j : j; }

div_t div(int n, int d)
{
    div_t           r;

    r.quot = n / d;
    r.rem = n % d;
    return r;
}

ldiv_t ldiv(long n, long d)
{
    ldiv_t          r;

    r.quot = n / d;
    r.rem = n % d;
    return r;
}

lldiv_t lldiv(long long n, long long d)
{
    lldiv_t         r;

    r.quot = n / d;
    r.rem = n % d;
    return r;
}
