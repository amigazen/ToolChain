/*
 * test_sasc_bench_compat.c - SAS/C / Dhrystone / Benchwork compile idioms.
 *
 * compiler.h under __SASC does typedef enum { false, true } bool and
 * #define inline / restrict.  dhry.h does #define true 1 / false 0 and
 * #include <sys/times.h>.  main.c uses __near long __stack.
 */

#define inline      __inline
#define restrict

typedef enum { false, true } bool;

#define true  1
#define false 0

#ifdef true
#define TRUE_WAS_DEFINED 1
#endif
#if !defined(TRUE_WAS_DEFINED)
#error #ifdef true should see the macro
#endif

#include <limits.h>
#include <math.h>
#include <string.h>
#include <sys/times.h>

#ifndef __VERSION__
#error expected predefined __VERSION__
#endif
#ifndef __REVISION__
#error expected predefined __REVISION__
#endif

#define STR_(x) #x
#define STR(x) STR_(x)

static const char bench_compiler[] =
    "SAS/C " STR(__VERSION__) "." STR(__REVISION__);

#define STACK_NEEDED (32 * 1024)
__near long __stack = STACK_NEEDED * 2;

struct rec {
    int a;
    int b;
};

static inline int
add1(int x)
{
    return x + true;
}

int
main(void)
{
    bool ok;
    int *restrict p;
    int v;
    struct rec a;
    struct rec b;
    struct tms tinfo;
    char buf[8];
    unsigned long us;
    double d;

    v = 0;
    p = &v;
    *p = add1(false);
    ok = true;
    a.a = 1;
    a.b = 2;
    b = a;
    tinfo.tms_utime = 0;
    tinfo.tms_stime = 0;
    tinfo.tms_cutime = 0;
    tinfo.tms_cstime = 0;
    (void)times;
    (void)bench_compiler;
    (void)__stack;
    (void)buf;
    if (ok != 1)
        return 1;
    if (b.a != 1 || b.b != 2)
        return 2;
    if (INT_MAX < 1)
        return 3;
    if (*p != 1)
        return 4;
    us = 1000UL;
    d = log((double) us);
    us = (unsigned long) (exp(d) + 0.5);
    if (us == 0UL && d > 1.0)
        return 5;
    if (__stack < 65536L)
        return 6;
    return 0;
}
