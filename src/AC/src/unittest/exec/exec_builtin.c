/*
 * exec_builtin.c - SAS/C-style builtins from AC's headers, run on
 * Musashi by scripts/m68k_exec.py (make test-exec): constant-size
 * memcpy / memset in place at every address parity (the 68000 faults on
 * an odd word or long access), the library fallback, and abs / labs.
 * Each memcpy / memset test returns a weighted sum of the whole target
 * buffer, so a byte written out of range shows too.
 */
#include <string.h>
#include <stdlib.h>

#define GN 96
#define LN 80

static unsigned char gs[GN], gd[GN];

static void
init(void)
{
    int i;

    for (i = 0; i < GN; i++) {
        gs[i] = (unsigned char) (i * 7 + 3);
        gd[i] = 0xEE;
    }
}

static long
sum(const unsigned char *p, int n)
{
    long s;
    int i;

    s = 0;
    for (i = 0; i < n; i++)
        s += (long) p[i] * (i + 1);
    return s;
}

/* globals: parity known (word-aligned arrays + constant offset) */
#define GCPY(name, doff, soff, n) \
    long name(int k) { init(); memcpy(gd + doff, gs + soff, n); return sum(gd, GN); }
/* pointers: parity unknown */
#define PCPY(name, n) \
    long name(int k) { unsigned char *d, *s; init(); d = gd + k; s = gs + (k ^ 5); \
                       memcpy(d, s, n); return sum(gd, GN); }
/* locals: parity from the frame offset */
#define LCPY(name, doff, soff, n) \
    long name(int k) { unsigned char ls[LN], ld[LN]; int i; \
                       for (i = 0; i < LN; i++) { ls[i] = (unsigned char) (i * 7 + 3); ld[i] = 0xEE; } \
                       memcpy(ld + doff, ls + soff, n); return sum(ld, LN); }
#define GSET(name, doff, c, n) \
    long name(int k) { init(); memset(gd + doff, c, n); return sum(gd, GN); }
#define PSET(name, c, n) \
    long name(int k) { init(); memset(gd + k, c, n); return sum(gd, GN); }

GCPY(c1ee, 0, 0, 1)    GCPY(c2ee, 0, 0, 2)    GCPY(c3ee, 0, 0, 3)
GCPY(c4ee, 0, 0, 4)    GCPY(c5ee, 0, 0, 5)    GCPY(c7ee, 0, 0, 7)
GCPY(c8ee, 0, 0, 8)    GCPY(c9ee, 0, 0, 9)    GCPY(c15ee, 0, 0, 15)
GCPY(c16ee, 2, 4, 16)  GCPY(c17ee, 0, 0, 17)  GCPY(c31ee, 0, 0, 31)
GCPY(c32ee, 0, 0, 32)  GCPY(c33ee, 0, 0, 33)  GCPY(c63ee, 0, 0, 63)
GCPY(c64ee, 0, 0, 64)  GCPY(c65ee, 0, 0, 65)
GCPY(c1oo, 1, 3, 1)    GCPY(c2oo, 1, 3, 2)    GCPY(c3oo, 1, 3, 3)
GCPY(c4oo, 1, 3, 4)    GCPY(c7oo, 1, 3, 7)    GCPY(c8oo, 1, 3, 8)
GCPY(c9oo, 1, 3, 9)    GCPY(c33oo, 1, 3, 33)  GCPY(c64oo, 5, 1, 64)
GCPY(c2eo, 2, 1, 2)    GCPY(c5eo, 2, 1, 5)    GCPY(c8oe, 1, 2, 8)
GCPY(c9oe, 1, 2, 9)    GCPY(c40eo, 0, 3, 40)
PCPY(p1, 1)  PCPY(p4, 4)  PCPY(p8, 8)  PCPY(p9, 9)  PCPY(p32, 32)
LCPY(l4ee, 0, 0, 4)    LCPY(l9oo, 1, 1, 9)    LCPY(l8eo, 0, 1, 8)
LCPY(l33oe, 1, 2, 33)  LCPY(l64ee, 2, 4, 64)
GSET(s1e, 0, 0, 1)     GSET(s4e, 0, 0, 4)     GSET(s7e, 0, 0x5A, 7)
GSET(s9o, 1, 0, 9)     GSET(s16o, 3, 0xA5, 16) GSET(s33o, 1, 0x80, 33)
GSET(s64e, 2, 255, 64) GSET(s65e, 0, -2, 65)  GSET(s3o, 5, 0x7F, 3)
PSET(q2, 0x11, 2)      PSET(q8, 0x80, 8)      PSET(q40, 0, 40)

/* the value of the call: its first argument */
long rcpy(int k) { init(); return (long) ((unsigned char *) memcpy(gd + 3, gs, 8) - gd); }
long rset(int k) { init(); return (long) ((unsigned char *) memset(gd + 6, 1, 12) - gd); }
/* memset with a run-time value: the library call */
long vset(int k) { init(); memset(gd + 1, k * 37, 10); return sum(gd, GN); }

long t_abs(long x) { return abs((int) x); }
long t_labs(long x) { return labs(x); }
/* a register variable must keep its value */
long t_absreg(long x) { register long r; r = x - 3; return labs(r) * 2 + r; }

/*
 * Local initializers: char arrays from string literals (copied, the rest
 * zeroed) and brace lists that leave members out (zeroed).  dirty() first
 * fills the stack the test frame will reuse, so a missing clear shows.
 */
static long sink;

static void
dirty(void)
{
    unsigned char junk[200];
    int i;

    for (i = 0; i < 200; i++)
        junk[i] = 0x5A;
    sink += junk[(int) (sink & 127)];
}

struct ipt { long x; short y; char c; char d[5]; };

static long
init_strs(int k)
{
    char a[7] = "abc";
    char b[] = "hello";
    char c;
    char z[70] = "";
    char e[3] = "xyz";
    char q[5] = {'x', 'y'};
    unsigned char u[9] = {"pq"};

    c = (char) k;
    return sum((unsigned char *) a, 7) + sum((unsigned char *) b, 6) * 3
        + sum((unsigned char *) z, 70) * 5 + sum((unsigned char *) q, 5) * 7
        + sum((unsigned char *) e, 3) * 11 + sum(u, 9) * 13
        + (long) sizeof b * 1000 + c;
}

static long
init_aggr(int k)
{
    struct ipt p = {5};
    struct ipt r = {1, 2, 3, "ab"};
    long part[6] = {9, (long) k};
    short w[3] = {1, 2, 3};

    return sum((unsigned char *) &p, (int) sizeof p)
        + sum((unsigned char *) &r, 9) * 3
        + sum((unsigned char *) part, (int) sizeof part) * 5
        + sum((unsigned char *) w, 6) * 7 + (long) sizeof p * 1000;
}

long t_initstr(int k) { dirty(); return init_strs(k); }
long t_initaggr(int k) { dirty(); return init_aggr(k); }
