/*
 * exec_asmreg.c - SAS/C __asm functions (register __d0..__a6 on each
 * parameter), run by scripts/m68k_exec.py.  A C call loads the named
 * registers and enters the function's _name stub, as a function table or
 * an assembler caller would.  The t_ functions are stack-convention
 * entries the harness calls.
 */

long __asm as3(register __d2 long a, register __a2 long *p,
               register __a6 long b)
{
    return a * 100 + *p * 10 + b;
}

long __asm as_mix(register __a0 long *p, register __d0 long a,
                  register __d7 long b, register __a3 long c,
                  register __d1 long d)
{
    return *p + a * 3 + b * 5 + c * 7 + d * 11;
}

long __asm as_char(register __d3 char c, register __a1 short s,
                   register __d4 long l)
{
    return c * 100 + s * 10 + l;
}

static long sq(long v) { return v * v; }

long __asm as_nest(register __a6 long a, register __d0 long b)
{
    long v = a - b;

    /* a call inside an __asm function whose arguments are its own */
    return as3(a, &v, b) + sq(b);
}

long t_as3(long x, long y)
{
    long v;

    v = y;
    return as3(x, &v, x - y);
}

long t_as_mix(long x, long y)
{
    long v;

    v = x ^ y;
    return as_mix(&v, x, y, x + y, sq(y));
}

long t_as_char(long x, long y) { return as_char((char) x, (short) y, x + y); }

long t_as_nest(long x, long y) { return as_nest(x, y); }

/* Values live in callee-saved registers across the calls. */
long t_as_live(long x, long y)
{
    long a, b, c, d, e;
    long *p;

    a = x + 1;
    b = y + 2;
    c = x * y;
    d = x - y;
    e = a ^ b;
    p = &c;
    return as3(a, p, b) + as3(b, &d, a) + a + b * 3 + c * 5 + d * 7 + e * 11;
}

/*
 * Parameters read in place (no stub): crossed callee-saved registers
 * changed in a loop, busy locals that must not take an argument
 * register before it is read, a pointer in a data register.
 */
long __asm as_loop(register __d3 long n, register __d2 long k,
                   register __d4 long *p, register __a3 long m,
                   register __d5 long once)
{
    long s, t, u, i;

    s = 0;
    t = 1;
    u = *p;
    for (i = 0; i < 6; i++) {
        s += n * i + k;
        t = t * 3 + u;
        u ^= s;
        n--;
        k += 2;
        m += n;
    }
    return s + t * 5 + u * 7 + n * 11 + k * 13 + m * 17 + once;
}

long t_as_loop(long x, long y)
{
    long v, a, b;

    v = x - y;
    a = x * 3;
    b = y + 9;
    return as_loop(x, y, &v, x ^ y, a + b) + a * 19 + b * 23;
}

/*
 * #pragma libcall through a library base built here: two 6-byte jmp
 * entries below the base (LVO -6 and -12) that reach __asm functions.
 * SAS/C resolves the base name like any identifier, so a local or a
 * parameter called LvBase is used in place of the global.
 */
long __asm lv_one(register __d0 long a, register __a0 long *p,
                  register __a6 char *base)
{
    return a * 10 + *p + (base[0] == 'L' ? 1000 : 0);
}

long __asm lv_two(register __d1 long a, register __d2 long b,
                  register __a6 char *base)
{
    return a * 3 + b * 5 + (base[0] == 'L' ? 2000 : 0);
}

long __asm lv_three(register __d3 long a, register __a1 long *p,
                    register __d0 long b, register __a0 long *q,
                    register __a6 char *base)
{
    return a * 7 + *p * 11 + b * 13 + *q * 17 + (base[0] == 'L' ? 3000 : 0);
}

char *LvBase;
long lvone(long a, long *p);
long lvtwo(long a, long b);
long lvthree(long a, long *p, long b, long *q);
#pragma libcall LvBase lvone 6 8002
#pragma libcall LvBase lvtwo c 2102
#pragma libcall LvBase lvthree 12 809304

static unsigned short lv_table[10];

static char *
lv_make(void)
{
    unsigned long   a;

    a = (unsigned long) lv_three;
    lv_table[0] = 0x4EF9;   /* -18: jmp lv_three */
    lv_table[1] = (unsigned short) (a >> 16);
    lv_table[2] = (unsigned short) a;
    a = (unsigned long) lv_two;
    lv_table[3] = 0x4EF9;   /* -12: jmp lv_two */
    lv_table[4] = (unsigned short) (a >> 16);
    lv_table[5] = (unsigned short) a;
    a = (unsigned long) lv_one;
    lv_table[6] = 0x4EF9;   /* -6: jmp lv_one */
    lv_table[7] = (unsigned short) (a >> 16);
    lv_table[8] = (unsigned short) a;
    lv_table[9] = 0x4C00;   /* base: 'L' */
    return (char *) &lv_table[9];
}

/* A static base has only a label: both ways of loading A6 must use it. */
static char *StBase;
long stone(long a, long *p);
long sttwo(long a, long b);
#pragma libcall StBase stone 6 8002
#pragma libcall StBase sttwo c 2102

long t_lb_static(long x, long y)
{
    long            v;

    v = y;
    StBase = lv_make();
    return stone(x, &v) + sttwo(x, y);
}

long t_lb_static2(long x, long y)
{
    static char    *StBase;
    long            v;

    v = y;
    StBase = lv_make();
    return stone(x, &v) + sttwo(x, y);
}

static long
lv_plain(long a, long b)
{
    return a * 31 - b;
}

/*
 * Arguments loaded straight into the LVO registers (gen_lvo_direct):
 * nested library calls and plain calls as arguments, a D3 target,
 * register variables live across the calls, A6 saved by the prologue.
 */
long t_lb_mix(long x, long y)
{
    long            v[3], i, s, t, u;

    LvBase = lv_make();
    v[0] = x;
    v[1] = y;
    v[2] = x ^ y;
    s = 0;
    t = x + 1;
    u = y - 1;
    for (i = 0; i < 3; i++) {
        s += lvthree(lvone(t, &v[i]), &v[(i + 1) % 3],
                     lv_plain(u, i) + lvtwo(i, t), v + i);
        s = s * 3 + lvtwo(s, u) + t + u;
        t += lvthree(i, &v[2], s, &v[0]);
    }
    return s ^ t ^ u;
}

long t_lb_global(long x, long y)
{
    long v;

    LvBase = lv_make();
    v = y;
    return lvone(x, &v) + lvtwo(x, y);
}

long t_lb_local(long x, long y)
{
    char *LvBase;
    long v;

    LvBase = lv_make();
    v = y;
    return lvone(x, &v) + lvtwo(y, x);
}

static long lb_param(char *LvBase, long x, long y)
{
    long v;

    v = x - y;
    return lvone(y, &v) * 2 + lvtwo(x, x);
}

long t_lb_param(long x, long y)
{
    LvBase = (char *) 0;        /* must not be used */
    return lb_param(lv_make(), x, y);
}

/*
 * Library Open vector shape: __asm parameter in A6 used both as
 * base->field and as return base.  voidauto used to drop the A6 CSE so
 * the body read A0 instead (AmiTLS OpenLib / AvailMem memlist smash).
 */
struct AsmLib {
    long            pad[8];
    short           open;
};

struct AsmLib *__asm as_open(register __a6 struct AsmLib *base)
{
    base->open++;
    return base;
}

long t_as_open(long x, long y)
{
    struct AsmLib   lib;
    struct AsmLib  *r;
    int             i;

    (void) y;
    for (i = 0; i < 8; i++)
        lib.pad[i] = 0;
    lib.open = (short) x;
    r = as_open(&lib);
    if (r != &lib)
        return -1;
    return lib.open;
}

/* #pragma libcall with 8 to 11 arguments, through a jump table made here */
extern char *ManyBase;
char *ManyBase;
static short many_lib[12];

long many8(long, long, long, long, long, long, long, long);
long many9(long, long, long, long, long, long, long, long, long);
long many11(long, long, long, long, long, long, long, long, long, long, long);
#pragma libcall ManyBase many8 6 5432109808
#pragma libcall ManyBase many9 c 543210A9809
#pragma libcall ManyBase many11 12 A76543291080B

long __asm m8(register __a0 long a, register __a1 long b, register __d0 long c,
              register __d1 long d, register __d2 long e, register __d3 long f,
              register __d4 long g, register __d5 long h)
{
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8;
}

long __asm m9(register __a0 long a, register __a1 long b, register __a2 long c,
              register __d0 long d, register __d1 long e, register __d2 long f,
              register __d3 long g, register __d4 long h, register __d5 long i)
{
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9;
}

long __asm m11(register __a0 long a, register __d0 long b, register __d1 long c,
               register __a1 long d, register __d2 long e, register __d3 long f,
               register __d4 long g, register __d5 long h, register __d6 long i,
               register __d7 long j, register __a2 long k)
{
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9
        + j * 10 + k * 11;
}

static void many_open(void)
{
    ManyBase = (char *) &many_lib[9];
    many_lib[0] = many_lib[3] = many_lib[6] = 0x4EF9;      /* jmp abs.l */
    *(long *) &many_lib[1] = (long) m11;                    /* -18 */
    *(long *) &many_lib[4] = (long) m9;                     /* -12 */
    *(long *) &many_lib[7] = (long) m8;                     /* -6 */
}

long t_many8(long x, long y)
{
    many_open();
    return many8(x, y, x + 1, y + 2, x + 3, y + 4, x + 5, y + 6) + y;
}

long t_many9(long x, long y)
{
    many_open();
    return many9(x, y, x + 1, y + 2, x + 3, y + 4, x + 5, y + 6, x + 7) + y;
}

long t_many11(long x, long y)
{
    many_open();
    return many11(x, y, x + 1, y + 2, x + 3, y + 4, x + 5, y + 6, x + 7, y + 8,
                  x + 9) + y;
}

/*
 * Result type of a #pragma libcall / flibcall whose prototype comes first,
 * as in the NDK's proto/ headers (clib/, then pragmas/): the call was an
 * int, so FindTask(0)->tc_Node was "No Pointer", and a double or 64-bit
 * result was converted from D0.
 */
struct ResNode {
    long            pad;
    char           *name;
};
struct ResTask {
    short           type;
    struct ResNode  node;
    long            val;
};

struct ResTask *res_find(long i);
struct ResTask *res_ffind(long i);
long long       res_ll(long a, long b);
double          res_dbl(long i);

extern char    *ResBase;
#pragma libcall ResBase res_find 6 901
#pragma flibcall ResBase res_ffind 6 901
#pragma libcall ResBase res_ll c 1002
#pragma libcall ResBase res_dbl 12 001

char           *ResBase;
static short    res_lib[10];
static struct ResTask res_task[2];

struct ResTask *__asm rs_find(register __a1 long i)
{
    return &res_task[i];
}

long long __asm rs_ll(register __d0 long a, register __d1 long b)
{
    return ((long long) a << 32) | (unsigned long) b;
}

double __asm rs_dbl(register __d0 long i)
{
    return i ? 2.5 : -1.5;
}

static void res_open(long x, long y)
{
    ResBase = (char *) &res_lib[9];
    res_lib[0] = res_lib[3] = res_lib[6] = 0x4EF9;         /* jmp abs.l */
    *(long *) &res_lib[1] = (long) rs_dbl;                  /* -18 */
    *(long *) &res_lib[4] = (long) rs_ll;                   /* -12 */
    *(long *) &res_lib[7] = (long) rs_find;                 /* -6 */
    res_task[0].node.name = (char *) x;
    res_task[1].node.name = (char *) y;
    res_task[0].val = x ^ y;
    res_task[1].val = x - y;
}

long t_res_arrow(long x, long y)
{
    res_open(x, y);
    return (long) res_find(0)->node.name * 3
        + (long) (res_find(1))->node.name * 5
        + (*res_find(0)).val * 7 + res_find(0)[1].val * 11
        + (res_find(0) + 1)->val * 13
        + (long) res_ffind(1)->node.name * 17;
}

long t_res_store(long x, long y)
{
    res_open(x, y);
    res_find(1)->val = x + 1;
    (res_find(0))->val += y;
    return res_task[1].val * 3 + res_task[0].val;
}

long long t_res_ll(long x, long y)
{
    res_open(x, y);
    return res_ll(x, y) + 1;
}

long t_res_dbl(long x, long y)
{
    res_open(x, y);
    return (long) (res_dbl(x & 1) * 2.0) + sizeof(res_dbl(0)) * 100;
}
