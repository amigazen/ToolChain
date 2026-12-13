/*
 * exec_long32.c - 32-bit multiply/divide/modulus (crt/ac_lmath.s helpers
 * and inline forms), run on Musashi by scripts/m68k_exec.py.
 */

long t_lmul(long a, long b) { return a * b; }
unsigned long t_lmulu(unsigned long a, unsigned long b) { return a * b; }
long t_ldiv(long a, long b) { return a / b; }
long t_lmod(long a, long b) { return a % b; }
unsigned long t_ldivu(unsigned long a, unsigned long b) { return a / b; }
unsigned long t_lmodu(unsigned long a, unsigned long b) { return a % b; }
long t_ldiveq(long a, long b) { a /= b; return a; }
long t_lmodeq(long a, long b) { a %= b; return a; }
unsigned long t_ldivueq(unsigned long a, unsigned long b) { a /= b; return a; }
unsigned long t_lmodueq(unsigned long a, unsigned long b) { a %= b; return a; }
long t_lmuleq(long a, long b) { a *= b; return a; }
long t_ldiv10(long a) { return a / 10; }
long t_lmod10(long a) { return a % 10; }
unsigned long t_ldivu10(unsigned long a) { return a / 10; }
long t_ldiv7(long a) { return a / 7; }
long t_lmul10(long a) { return a * 10; }
int t_lt_uns(int i, unsigned int u) { return i < u; }
int t_ptr_lt(char *p, char *q) { return p < q; }
long t_ldiv8(long a) { return a / 8; }
long t_lmod8(long a) { return a % 8; }
long t_ldiv2(long a) { return a / 2; }
long t_ldiv255(long a) { return a / 255; }
unsigned long t_ldivu255(unsigned long a) { return a / 255; }
unsigned long t_lmodu255(unsigned long a) { return a % 255; }
unsigned long t_ldivu8(unsigned long a) { return a / 8; }
unsigned long t_lmodu8(unsigned long a) { return a % 8; }
long t_ldiv65536(long a) { return a / 65536; }
long t_ldiveq8(long a) { a /= 8; return a; }
long t_lmodeq8(long a) { a %= 8; return a; }
unsigned long t_ldivueq8(unsigned long a) { a /= 8; return a; }
unsigned long t_lmodueq8(unsigned long a) { a %= 8; return a; }

/* constant multipliers: shift-add forms and the muls.l/helper fallback */
long t_cmul_m3(long a) { return a * 3L; }
long t_cmul_m5(long a) { return a * 5L; }
long t_cmul_m6(long a) { return a * 6L; }
long t_cmul_m7(long a) { return a * 7L; }
long t_cmul_m9(long a) { return a * 9L; }
long t_cmul_m10(long a) { return a * 10L; }
long t_cmul_m12(long a) { return a * 12L; }
long t_cmul_m15(long a) { return a * 15L; }
long t_cmul_m24(long a) { return a * 24L; }
long t_cmul_m100(long a) { return a * 100L; }
long t_cmul_m120(long a) { return a * 120L; }
long t_cmul_m255(long a) { return a * 255L; }
long t_cmul_m1000(long a) { return a * 1000L; }
long t_cmul_mn3(long a) { return a * (-3L); }
long t_cmul_mn12(long a) { return a * (-12L); }
long t_cmul_m4660(long a) { return a * 4660L; }
long t_cmul_m65793(long a) { return a * 65793L; }
long t_cmul_m1234567(long a) { return a * 1234567L; }
long t_cmul_live(long a, long b) { return (a * 7) + (b * 12) + a * b; }

/* Unfolded constant products and carrying short/char arithmetic stored
 * into a long: they were evaluated at 16 bits (CORPUS_SIZE became 0). */
long t_cbig(long a) { unsigned long g; g = 256UL * 1024; return (long) g + a; }
long t_cbig2(long a) { long g; g = 30000 + 30000; return g + a; }
long t_ucmul(long a) { unsigned char c; long r; c = (unsigned char) a; r = c * 300; return r; }
long t_shadd(long a) { short s; long r; s = (short) a; r = s + 30000; return r; }

/* Structs passed by value: the caller copies them into the argument
 * area, in whole longs (1- and 2-byte structs in the low bytes). */
typedef struct { long x[6]; char c; } big_t;
typedef struct { char c[3]; } s3_t;
typedef struct { short s; } s2_t;
typedef struct { char c; } s1_t;

static long sbig(big_t t, unsigned short k)
{
    t.x[0] += 1;        /* the callee's copy, not the caller's */
    return t.x[0] + t.x[5] * 3 + t.c * 5 + (long) k * 7;
}

static long ssmall(s3_t a, s2_t b, s1_t c, short k)
{
    return a.c[0] + a.c[2] * 3 + b.s * 5 + c.c * 7 + k * 11;
}

long t_spass(long a, long b)
{
    big_t g, *p;
    s3_t t3;
    s2_t t2;
    s1_t t1;
    long r;
    int i;

    for (i = 0; i < 6; i++)
        g.x[i] = a + i;
    g.c = (char) b;
    p = &g;
    r = sbig(g, (unsigned short) b) + sbig(*p, 3);
    r += g.x[0];        /* unchanged by the calls */
    t3.c[0] = (char) a;
    t3.c[1] = 9;
    t3.c[2] = (char) b;
    t2.s = (short) a;
    t1.c = (char) (a >> 8);
    return r + ssmall(t3, t2, t1, (short) b);
}

/* op= shifts on char/short: shifted as int, stored at their width
 * (unsigned short m >>= 1 was shifted in a copy and never stored). */
static unsigned short g_um;
static short g_sm;
static unsigned char g_uc;
long t_asshift(long a, long n)
{
    register unsigned short r;
    int k;

    k = (int) (n & 7);
    g_um = (unsigned short) a;
    g_sm = (short) a;
    g_uc = (unsigned char) a;
    r = (unsigned short) (a >> 8);
    g_um >>= 1;
    g_sm >>= 3;
    g_uc <<= 2;
    r >>= k;
    r <<= 9;
    return (long) g_um + (long) g_sm * 3 + (long) g_uc * 5 + (long) r * 7;
}

/* c ? a : b is as wide as its wider arm: (j > d) ? j - d : 0 */
long t_hookw(long j, long d)
{
    unsigned long u, r;

    u = (unsigned long) j;
    r = (u > (unsigned long) d) ? u - (unsigned long) d : 0;
    return (long) r;
}

/* a post-incremented unsigned short used as an index */
static unsigned char g_buf[300];
static unsigned short g_pos;
long t_usidx(long a, long c)
{
    g_pos = (unsigned short) (a & 0xff);
    g_buf[g_pos++] = (unsigned char) c;
    g_buf[g_pos++] = (unsigned char) (c >> 8);
    return g_buf[(a & 0xff)] + g_buf[(a & 0xff) + 1] * 256L + g_pos * 65536L;
}

/*
 * Casts between signed and unsigned narrow types, then widened.  A cast
 * that only changes the sign keeps the narrow value, so the widening must
 * use the cast's signedness, not the source's ((unsigned long)(unsigned
 * char)c sign-extended in AC 4.0).
 */
char ncs_c;
unsigned char ncs_uc;
short ncs_s;
unsigned short ncs_us;

unsigned long t_nc_uc_mem(long a) { ncs_c = a; return (unsigned long)(unsigned char)ncs_c; }
long t_nc_sc_mem(long a) { ncs_uc = a; return (long)(signed char)ncs_uc; }
unsigned long t_nc_us_mem(long a) { ncs_s = a; return (unsigned long)(unsigned short)ncs_s; }
long t_nc_ss_mem(long a) { ncs_us = a; return (long)(short)ncs_us; }
unsigned long t_nc_uc_ret(long a) { ncs_c = a; return (unsigned char)ncs_c; }
long t_nc_sc_ret(long a) { ncs_uc = a; return (signed char)ncs_uc; }
unsigned long t_nc_uc_reg(long a) { register char c = a; c += 1; return (unsigned long)(unsigned char)c; }
long t_nc_sc_reg(long a) { register unsigned char c = a; c += 1; return (long)(signed char)c; }
unsigned long t_nc_us_reg(long a) { register short s = a; s += 1; return (unsigned long)(unsigned short)s; }
long t_nc_ss_reg(long a) { register unsigned short s = a; s += 1; return (long)(short)s; }
unsigned long t_nc_uc_int(long a) { return (unsigned long)(unsigned char)a; }
long t_nc_sc_int(long a) { return (long)(signed char)a; }
unsigned long t_nc_us_int(long a) { return (unsigned long)(unsigned short)a; }
long t_nc_ss_int(long a) { return (long)(short)a; }
unsigned long t_nc_uc_expr(long a) { return (unsigned long)(unsigned char)(a * 3 + 1); }
long t_nc_sc_expr(long a) { return (long)(signed char)(a ^ 0x55); }
long t_nc_uc_cmp(long a) { ncs_c = a; return (unsigned char)ncs_c > 127; }
long t_nc_uc_add(long a) { ncs_c = a; return (unsigned char)ncs_c + 1; }
unsigned long t_nc_uc_u(long a) { ncs_c = a; return (unsigned)(unsigned char)ncs_c; }

/* constant divisors up to 16 bits: inline divs.w / divu.w, helper on overflow */
long t_kdiv7(long a) { return a / 7; }
long t_kmod7(long a) { return a % 7; }
unsigned long t_kdivu7(unsigned long a) { return a / 7; }
unsigned long t_kmodu7(unsigned long a) { return a % 7; }
long t_kdiv32767(long a) { return a / 32767; }
long t_kmod32767(long a) { return a % 32767; }
unsigned long t_kdivu65535(unsigned long a) { return a / 65535; }
unsigned long t_kmodu65535(unsigned long a) { return a % 65535; }
long t_kexpr(long a, long b) { return (a + b) / 255 + (a - b) % 3; }

/*
 * Regressions found by scripts/fuzz_expr.py (2026-12-04): temporaries
 * freed out of order, narrow casts and compares, flags after arithmetic.
 */
long t_rg_ormix(long a) { short s; s = (short) a; return 5L | s; }
long t_rg_hook(long a, long b, long c)
{
    unsigned char u;
    u = (unsigned char) (a - b);
    return a * 100000L - (a + c) + 100L * (b ? b : u);
}
long t_rg_negu(long a) { return -((unsigned char) a); }
long t_rg_relhook(long a, long b) { return (7L << (b & 31)) | ((a == a) > (a == 200L)); }
long t_rg_compl(long a)
{
    unsigned char u;
    u = (unsigned char) a;
    return (~((unsigned short) u)) < u;
}
long t_rg_shlu(long b) { return (b << (((unsigned long) 200L) & 31)) <= 65536L; }
long t_rg_scus(long a) { return (unsigned short) ((signed char) a); }
long t_rg_shlneg(long a, long b) { return (a << (b & 31)) < 0L; }
long t_rg_addneg(long a) { return ((char) a + 2147483647L) >= 0L; }
long t_rg_notmul(long a)
{
    unsigned char u;
    u = (unsigned char) a;
    return !((-128L) * u);
}
long t_rg_charu(long a)
{
    unsigned char u;
    u = (unsigned char) a;
    return ((char) u) <= 2L;
}
long t_rg_modne(long a, long b) { return (a != 10L) != (32767L % ((b & 32767L) | 1)); }
long t_rg_mulmod(long a, long b, long c)
{
    return c | (32840L % (((b * (c != a)) & 32767L) | 1));
}
long t_rg_hookus(long a, long b, long c)
{
    short s;
    unsigned char u;
    s = (short) b;
    u = (unsigned char) c;
    return a ? ((unsigned short) (b ? s : u)) : 5L;
}
long t_rg_usmul(long a)
{
    unsigned char u;
    u = (unsigned char) a;
    return (unsigned short) (u * (-255L));
}
long t_rg_charshort(long a) { short s; s = (short) a; return (char) s; }
/* C99 compound literals and struct copy-initialization of locals */
typedef struct { long x; short y; char *p; } rg_cl_t;
long t_rg_complit(long a)
{
    rg_cl_t t = ((rg_cl_t) { a, 3, 0 });
    long *ip;
    ip = (long [3]) { a, a + 1, a + 2 };
    return t.x + t.y + ip[2] + (t.p == 0) + ((rg_cl_t) { 0, (short) a, 0 }).y;
}
static long rg_copy(rg_cl_t *q) { rg_cl_t u = *q; rg_cl_t v = u; return v.x - v.y; }
long t_rg_structcopy(long a) { rg_cl_t t; t.x = a; t.y = 7; t.p = 0; return rg_copy(&t); }

/* memset/memcpy expansion walked a register-variable pointer (ctx in A2) */
void *memset(void *, int, unsigned long);
void *memcpy(void *, const void *, unsigned long);
typedef struct { unsigned char b[64]; unsigned long n; } rg_ms_t;
static long rg_ms(rg_ms_t *c, rg_ms_t *d, long a)
{
    c->n = a;
    memset(c->b, 1, 56);
    memcpy(d->b, c->b, 56);
    d->n = c->n + d->b[55];
    return (long) c->n + (long) d->n;
}
long t_rg_memreg(long a) { rg_ms_t c, d; return rg_ms(&c, &d, a); }

/* a cast in an array bound changed the element type: char[(T) 8] */
typedef unsigned long rg_u32;
long t_rg_castdim(long a) { unsigned char b[(rg_u32) 8]; b[7] = (unsigned char) a; return (long) sizeof(b) + b[7]; }

/* unsigned constant divide/shift fold with 32-bit semantics (SIZE_MAX / 8) */
long t_rg_udivc(long a)
{
    unsigned long n = (unsigned long) a;
    return (long) (0xFFFFFFFFUL / 8) - (long) (0xFFFFFFF0UL >> 4)
        + (n > 0xFFFFFFFFUL / 8 ? 1L : 0L);
}
