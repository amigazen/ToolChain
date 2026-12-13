/*
 * exec_longlong.c - long long semantics, run on Musashi by
 * scripts/m68k_exec.py (make test-exec).  Each function is checked
 * against Python big-integer reference results.
 */

long long g_ll;

long long t_add(long long a, long long b) { return a + b; }
long long t_sub(long long a, long long b) { return a - b; }
long long t_mul(long long a, long long b) { return a * b; }
long long t_div(long long a, long long b) { return a / b; }
long long t_mod(long long a, long long b) { return a % b; }
unsigned long long t_umul(unsigned long long a, unsigned long long b) { return a * b; }
unsigned long long t_udiv(unsigned long long a, unsigned long long b) { return a / b; }
unsigned long long t_umod(unsigned long long a, unsigned long long b) { return a % b; }

long long t_neg(long long a) { return -a; }
long long t_and(long long a, long long b) { return a & b; }
long long t_or(long long a, long long b) { return a | b; }
long long t_xor(long long a, long long b) { return a ^ b; }
long long t_not(long long a) { return ~a; }
long long t_shl(long long a, int n) { return a << n; }
long long t_shr(long long a, int n) { return a >> n; }
unsigned long long t_ushr(unsigned long long a, int n) { return a >> n; }

int t_lt(long long a, long long b) { return a < b; }
int t_eq(long long a, long long b) { return a == b; }
int t_ult(unsigned long long a, unsigned long long b) { return a < b; }

long long t_from_int(int i) { return i; }
long long t_from_uint(unsigned int u) { return u; }
long long t_from_short(short s) { return s; }
long long t_from_uchar(unsigned char c) { return c; }
long long t_cast_int(int i) { return (long long) i; }
long t_to_long(long long a) { return (long) a; }

long long t_mix_add(long long a, int i) { return a + i; }
long long t_mix_mul(long long a, int i) { return a * i; }
unsigned long long t_mix_unsigned(long long a, unsigned long long b) { return a + b; }

static long long twice(long long v) { return v + v; }
long long t_arg_widen(int i) { return twice(i); }
long long t_arg_const(void) { return twice(-3); }

void t_store(int i) { g_ll = i; }
long long t_load(void) { return g_ll; }

long long t_sum_to(int n)
{
    long long s;
    int i;

    s = 0;
    for (i = 1; i <= n; i++)
        s += (long long) i * i;
    return s;
}

/* operands must survive unary ops (results go to a fresh slot) */
long long t_neg_keep(long long a) { return (-a) + a + a; }
long long t_not_keep(long long a) { return (~a) ^ a ^ a; }

/* constant shifts: inline one-bit steps, longword moves, helper calls */
long long t_shl1(long long a) { return a << 1; }
long long t_shl3(long long a) { return a << 3; }
long long t_shl5(long long a) { return a << 5; }
long long t_shl32(long long a) { return a << 32; }
long long t_shl40(long long a) { return a << 40; }
long long t_shl63(long long a) { return a << 63; }
long long t_shr1(long long a) { return a >> 1; }
long long t_shr3(long long a) { return a >> 3; }
long long t_shr31(long long a) { return a >> 31; }
long long t_shr32(long long a) { return a >> 32; }
long long t_shr45(long long a) { return a >> 45; }
long long t_shr63(long long a) { return a >> 63; }
unsigned long long t_ushr1(unsigned long long a) { return a >> 1; }
unsigned long long t_ushr33(unsigned long long a) { return a >> 33; }
long long t_shl_llcount(long long a, int n) { long long c; c = n; return a << c; }
int t_int_shl_llcount(int i, int n) { long long c; c = n & 31; return i << c; }

/* op= */
long long t_addeq(long long a, long long b) { a += b; return a; }
long long t_subeq(long long a, long long b) { a -= b; return a; }
long long t_muleq(long long a, long long b) { a *= b; return a; }
long long t_diveq(long long a, long long b) { a /= b; return a; }
long long t_modeq(long long a, long long b) { a %= b; return a; }
long long t_andeq(long long a, long long b) { a &= b; return a; }
long long t_oreq(long long a, long long b) { a |= b; return a; }
long long t_xoreq(long long a, long long b) { a ^= b; return a; }
long long t_shleq(long long a, int n) { a <<= n; return a; }
long long t_shreq(long long a, int n) { a >>= n; return a; }
unsigned long long t_ushreq(unsigned long long a, int n) { a >>= n; return a; }
unsigned long long t_udiveq(unsigned long long a, unsigned long long b) { a /= b; return a; }
unsigned long long t_umodeq(unsigned long long a, unsigned long long b) { a %= b; return a; }
long long t_addeq_int(long long a, int i) { a += i; return a; }
long long t_addeq_ptr(long long a, long long b)
{
    long long *p;

    p = &a;
    *p += b;
    return a;
}

/* compares in branch context, all six relations at once */
int t_cmpbr(long long a, long long b)
{
    int r;

    r = 0;
    if (a < b) r |= 1;
    if (a <= b) r |= 2;
    if (a > b) r |= 4;
    if (a >= b) r |= 8;
    if (a == b) r |= 16;
    if (a != b) r |= 32;
    return r;
}

int t_ucmpbr(unsigned long long a, unsigned long long b)
{
    int r;

    r = 0;
    if (a < b) r |= 1;
    if (a <= b) r |= 2;
    if (a > b) r |= 4;
    if (a >= b) r |= 8;
    if (a == b) r |= 16;
    if (a != b) r |= 32;
    return r;
}

int t_cmpconst(long long a)
{
    int r;

    r = 0;
    if (a < 0) r |= 1;
    if (a > 0) r |= 2;
    if (a == 0) r |= 4;
    if (a < 100000) r |= 8;
    if (a >= -5) r |= 16;
    if (a <= 0x100000000LL) r |= 32;
    return r;
}

/* truth values */
int t_not_ll(long long a) { return !a; }
int t_land_ll(long long a, long long b) { return a && b; }
int t_lor_ll(long long a, long long b) { return a || b; }
long long t_max(long long a, long long b) { return a > b ? a : b; }
int t_popcount(unsigned long long a)
{
    int n;

    n = 0;
    while (a) {
        n += (int) (a & 1);
        a >>= 1;
    }
    return n;
}

/* 32-bit: the usual arithmetic conversions pick unsigned */
int t_int_lt_uns(int i, unsigned int u) { return i < u; }
unsigned long t_uldiveq(unsigned long a, unsigned long b) { a /= b; return a; }

/* addressing: arrays with a computed index, struct members, pointers */
long long g_arr[8];
struct llpair { int tag; long long v; };

long long t_arr(long long a, int i)
{
    int j, k;

    j = i & 7;
    k = (j + 1) & 7;
    g_arr[k] = ~a;
    g_arr[j] = a;
    g_arr[j] += g_arr[j] << 1;
    return g_arr[j] ^ g_arr[k];
}

long long t_member(long long a, long long b)
{
    struct llpair p;

    p.tag = 1;
    p.v = a;
    p.v -= b;
    return p.v + p.tag;
}

void t_padd(long long *p, long long *q) { *p += *q; }
long long t_via_ptr(long long a, long long b) { t_padd(&a, &b); return a; }

/* ++ and -- */
long long t_preinc(long long a) { return ++a; }
long long t_postdec(long long a) { long long b; b = a--; return a + b; }

/* long long calls inside compares and as conditions */
static long long id(long long v) { return v; }
int t_call_cmp(long long a, long long b) { return id(a) < id(b); }
int t_call_truth(long long a) { return id(a) ? 1 : 2; }
long long t_loop_shift(unsigned long long a)
{
    int n;

    for (n = 0; a > 1; n++)
        a >>= 1;
    return n;
}

/*
 * 64-bit += into d8(An,Dn.l) (Mbed TLS sha512: ctx->state[i] +=
 * local.A[i]): the halves' code must not take the index register.
 */
struct lli_s { long pad[4]; unsigned long long st[8]; };
static struct lli_s lli_g;

static void
lli_add(struct lli_s *p, long long b)
{
    struct { long w[3]; unsigned long long a[8]; } loc;
    long            i;

    for (i = 0; i < 8; i++)
        loc.a[i] = (unsigned long long) b * (unsigned long long) (i + 1);
    for (i = 0; i < 8; i++)
        p->st[i] += loc.a[i];
}

long long
t_ll_idxadd(long long a, long long b)
{
    long            i;
    long long       r;

    for (i = 0; i < 8; i++)
        lli_g.st[i] = (unsigned long long) a + (unsigned long long) i;
    lli_add(&lli_g, b);
    r = 0;
    for (i = 0; i < 8; i++)
        r ^= (long long) lli_g.st[i] + i;
    return r;
}
