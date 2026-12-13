/*
 * exec_regargs.c - SAS/C __regargs calls (D0/D1 integral, A0/A1
 * pointers, the rest on the stack), run by scripts/m68k_exec.py.
 * Each t_ function is a stack-convention entry the harness calls; it
 * calls the __regargs functions with argument mixes that put register
 * and stack parameters in every order.
 */

long g_buf[4];

long __regargs ra2(long a, long b) { return a * 3 + b; }
long __regargs ra_mixed(long a, long b, long c, long *p)
{
    return a + b * 5 + c * 7 + *p * 11;
}
long __regargs ra_ptrfirst(long *p, long a, long *q, long b, long c)
{
    return *p - *q + a * 3 + b * 5 + c * 7;
}
long __regargs ra_char(char c, short s, long l) { return c * 100 + s * 10 + l; }
long __regargs ra_many(long a, long b, long c, long d, long e)
{
    return a + b * 2 + c * 3 + d * 4 + e * 5;
}
static long sq(long v) { return v * v; }

long t_ra2(long x, long y) { return ra2(x, y); }
long t_ra2_expr(long x, long y) { return ra2(x + y, x - y); }
long t_ra2_calls(long x, long y) { return ra2(sq(x), sq(y)); }
long t_ra2_const(long x) { return ra2(7, x); }

long t_ra_mixed(long x, long y)
{
    long v;

    v = y;
    return ra_mixed(x, y, x + 1, &v);
}

long t_ra_ptrfirst(long x, long y)
{
    g_buf[0] = x;
    g_buf[1] = y;
    return ra_ptrfirst(&g_buf[0], x, &g_buf[1], y, x - y);
}

long t_ra_char(long x, long y)
{
    char c;
    short s;

    c = (char) x;
    s = (short) y;
    return ra_char(c, s, x + y);
}

long t_ra_many(long x, long y) { return ra_many(x, y, x + y, sq(x), 3); }

long (* __regargs g_fp)(long, long, long, long *);

long t_ra_fptr(long x, long y)
{
    long v;

    v = x ^ y;
    g_fp = ra_mixed;
    return g_fp(y, x, sq(y), &v);
}

/* register variables live across a regargs call must survive */
long t_ra_live(long x, long y)
{
    register long a, b;
    long r;

    a = x + 1;
    b = y + 2;
    r = ra2(a, b);
    return r + a * b;
}

/* heavily used register parameters: the allocator caches them in D3-D7/A2-A3 */
long __regargs ra_loop(long n, long *p, long k)
{
    long s;
    long i;

    s = 0;
    for (i = 0; i < n; i++)
        s += p[i & 3] * k + n + k;
    return s + n + k;
}

long t_ra_loop(long n, long k)
{
    long v[4];

    v[0] = 1;
    v[1] = 2;
    v[2] = 3;
    v[3] = 4;
    return ra_loop(n & 63, v, k);
}
