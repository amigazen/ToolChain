/*
 * sret_probe.c - how does the compiler return a struct?
 *
 * Compile, do not link, and read the code:
 *   SAS/C:  sc NOLINK DISASM=sret_sasc.dis sret_probe.c
 *   AC:     ac -o sret_ac.s sret_probe.c
 *
 * Look at small() and big() (how the result leaves the function) and
 * at caller() (where it expects to find it).  Also try sc with
 * PARMS=REGISTERS, and with DATA=FAR, in case either changes it.
 */
struct s4  { long a; };
struct s8  { long a, b; };
struct s20 { long a, b, c, d, e; };

struct s4 small(long x)
{
    struct s4 r;
    r.a = x;
    return r;
}

struct s8 mid(long x)
{
    struct s8 r;
    r.a = x;
    r.b = x + 1;
    return r;
}

struct s20 big(long x)
{
    struct s20 r;
    r.a = x;
    r.b = x + 1;
    r.c = x + 2;
    r.d = x + 3;
    r.e = x + 4;
    return r;
}

long g;

void caller(void)
{
    struct s4 p;
    struct s8 q;
    struct s20 r;

    p = small(1);
    q = mid(2);
    r = big(3);
    g = p.a + q.b + r.e;
}
