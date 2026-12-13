/*
 * exec_static.c - static functions take register arguments (@name) when
 * optimizing; their address is the _name stub, which loads the registers
 * from the stack.  Run by scripts/m68k_exec.py.
 */

static long kr_early();         /* no prototype: stack call, _name stub */

static long
st_mix(long a, char *p, long b, char *q, long c, short d)
{
    return a * 3 + p[0] + b * 5 + q[1] * 7 + c * 11 + d * 13;
}

static long
st_char(char c, unsigned char u, short s)
{
    return c * 100 + u * 10 + s;
}

static long
st_sub(long a, long b)
{
    return a - b;
}

static long
st_loop(long n, long k)
{
    long s;

    s = 0;
    while (n-- > 0)
        s += n * k + (s >> 3);
    return s;
}

static long (*st_pick(long x))(long, long)
{
    return (x & 1) ? st_sub : st_loop;
}

static long
st_rec(long n, long acc)
{
    if (n <= 0)
        return acc;
    return st_rec(n - 1, acc + n * 3);
}

long
t_st_mix(long x, long y)
{
    char            p[2], q[2];

    p[0] = (char) x;
    q[1] = (char) y;
    return st_mix(x, p, y, q, x ^ y, (short) (x + y));
}

long t_st_char(long x, long y) { return st_char((char) x, (unsigned char) y, (short) (x - y)); }

long
t_st_ptr(long x, long y)
{
    long (*f)(long, long);

    f = st_pick(x);
    return f(x & 15, y) + st_sub(y, x) + st_loop(y & 7, x);
}

long t_st_rec(long x, long y) { return st_rec(x & 31, y); }

long t_st_kr(long x, long y) { return kr_early(x, y); }

/* live values in callee-saved registers across register-argument calls */
long
t_st_live(long x, long y)
{
    long            a, b, c;

    a = x * 7;
    b = y + 3;
    c = st_sub(a, b);
    c += st_loop(b & 7, a) + st_sub(c, a);
    return a + b * 3 + c * 5;
}

static long
kr_early(long a, long b)
{
    return a * 9 - b;
}
