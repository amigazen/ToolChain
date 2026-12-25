/*
 * exec_bigfn.c - branches further than 32K (m68krun).
 *
 * A 680x0 branch has a 16-bit displacement (the 68000 has no longer one).
 * AC left farther ones to A68k, which stopped with "Error in relative
 * branch" (QuickJS's bytecode interpreter).  They now go through a jmp.
 * Each STEPS is about 40K of code.
 */

#define S1      x = x * 5 + y; y ^= (x >> 3) + 0x12345;
#define S4      S1 S1 S1 S1
#define S16     S4 S4 S4 S4
#define S64     S16 S16 S16 S16
#define S256    S64 S64 S64 S64
#define STEPS   S256 S256 S256 S256 S256 S256 S256 S256

/* a loop round it, an if over it, and a goto back over it */
long t_far_branch(long x, long y)
{
    long            i, again;

    again = 0;
    i = 0;
top:
    while (i < 2) {
        i++;
        if ((x & 1) == 0) {
            STEPS
        }
        else
            x++;
        if (y & 4)
            continue;
        y += 7;
    }
    if (!again) {
        again = 1;
        i = 1;
        goto top;
    }
    return x ^ y;
}

/* the condition is a floating-point compare (FBcc with -math=68881) */
long t_far_fbranch(long x, long y)
{
    double          a, b;

    a = x;
    b = y;
    if (a < b) {
        STEPS
    }
    return x - y;
}

/* a counted loop (dbra when AC can) */
long t_far_loop(long x, long y)
{
    int             n;

    n = 3;
    do {
        STEPS
    } while (--n != 0);
    return x + y;
}

struct cp16 { long a, b, c, d; };
struct cp27 { long l[6]; char c[3]; };
struct cp28 { long l[7]; };

static struct cp27 cp27v;
static struct cp28 cp28v;

static struct cp16 cp_swap(struct cp16 v)
{
    struct cp16     r;

    r.a = v.d;
    r.b = v.c;
    r.c = v.b;
    r.d = v.a;
    return r;
}

/* struct copies either side of the size where the copy becomes a loop */
long t_struct_copy(long x, long y)
{
    struct cp16     p, q;
    struct { struct cp27 v; char guard; } g27;
    struct { struct cp28 v; long guard; } g28;
    int             i;

    p.a = x; p.b = y; p.c = x + y; p.d = x - y;
    q = cp_swap(p);
    p = q;
    for (i = 0; i < 6; i++)
        cp27v.l[i] = x + i;
    for (i = 0; i < 3; i++)
        cp27v.c[i] = (char) (y + i);
    for (i = 0; i < 7; i++)
        cp28v.l[i] = y - i;
    g27.guard = 77;
    g28.guard = 99;
    g27.v = cp27v;
    g28.v = cp28v;
    x = p.a + p.b * 3 + p.c * 5 + p.d * 7;
    for (i = 0; i < 6; i++)
        x = x * 3 + g27.v.l[i];
    for (i = 0; i < 3; i++)
        x = x * 3 + (g27.v.c[i] & 255);
    for (i = 0; i < 7; i++)
        x = x * 3 + g28.v.l[i];
    return x + g27.guard + g28.guard;
}
