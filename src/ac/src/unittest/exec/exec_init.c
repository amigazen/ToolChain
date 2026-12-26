/*
 * exec_init.c - C99 designated initializers, union initializers and
 * preprocessor regressions found building Mbed TLS (amitls config).
 */

struct S { char c; long a; short b; const char *n; long z[3]; };
union U { long l; unsigned char c[4]; };
struct L { char a[3]; char b[5]; };

static const struct S s1 = { .a = 5, .n = "hi", };
static const struct S s2 = { 'x', .b = 7, "q", { 1, 2 } };
static const struct S s3 = { .z = { [1] = 9 } };
static const long arr[8] = { [2] = 3, 4, [6] = 7 };
static union U u1 = { .c = { 1, 2 } };
static union U u2 = { 0x11223344L };
static const struct L lab = { .a = "abc", .b = "hello" };

/* #undef after an identical redefinition */
#define TWICE 1
#define TWICE 1
#undef TWICE
#ifdef TWICE
#define TWICE_LEFT 1000
#else
#define TWICE_LEFT 0
#endif

/* a variadic macro used more than once, with commas in __VA_ARGS__ */
#define SUM3(first, ...) ((first) + sum2(__VA_ARGS__))
static long sum2(long a, long b) { return a * 2 + b; }

long
t_desig(long x, long y)
{
    long i, j;

    i = x & 7;
    j = y & 2;
    return s1.c + s1.a * 3 + s1.b + s1.n[1] + s1.z[0] + s1.z[2]
         + s2.c + s2.a + s2.b * 5 + s2.n[0] + s2.z[0] + s2.z[1] * 7 + s2.z[2]
         + s3.a + s3.z[0] + s3.z[1] * 11 + s3.z[2]
         + arr[i] * 13 + arr[j]
         + (long) sizeof(s1) + (long) sizeof(lab);
}

long
t_union(long x, long y)
{
    return u1.c[(int) (x & 3)] * 100 + u1.c[(int) (y & 3)]
         + (u2.l == 0x11223344L ? 1000 : 0)
         + lab.a[(int) (x & 1)] + lab.b[4] + lab.b[(int) (y & 3)];
}

long
t_pp(long x, long y)
{
    return SUM3(x, y, 3) + SUM3(y, x, 5) + TWICE_LEFT;
}

/* ?: with folded 64-bit constant arms (Mbed TLS extension masks) */
#define EXT(n) (1ULL << (n))
static unsigned long long llsel(long c)
{
    return c ? (EXT(5) | EXT(20)) : (EXT(3) | 1ULL);
}

long
t_llcond(long x, long y)
{
    unsigned long long a, b;
    unsigned long m;

    a = llsel(x & 1);
    b = (y & 1) ? (1ULL << 40) : (EXT(2) | EXT(30));
    m = (x & 2) ? (EXT(4) | EXT(9)) : EXT(1);
    return (long) (a & 0xffffffffUL) + (long) (a >> 32) * 1000
         + (long) (b >> 32) * 7 + (long) (b & 0xffffUL) + (long) m;
}

/* &*p and &**pp with p pointing at a struct (Mbed TLS ecp.c MOD_MUL) */
struct adr { long v; short s; };
static long adr_get(struct adr *a) { return a->v + a->s; }
static long adr_one(struct adr *X, long k)
{
    X->v += k;
    return adr_get(&(*X)) + adr_get(&*X);
}
static long adr_two(struct adr **pp) { return adr_get(&**pp); }

long
t_addrderef(long x, long y)
{
    struct adr a, *p;

    a.v = x;
    a.s = (short) (y & 0x7fff);
    p = &a;
    return adr_one(&a, 3) + adr_two(&p) * 2;
}

/* unsized local arrays from brace lists (Mbed TLS ecp self-test) */
struct apt { long x; short y; char c; };
static long apt_sum(const struct apt *p, int n)
{
    long s = 0;
    int i;

    for (i = 0; i < n; i++)
        s += p[i].x * 3 + p[i].y * 5 + p[i].c;
    return s;
}

long
t_autoarr(long x, long y)
{
    const char *a[] = { "one", "three", "seven" };
    long guard1;
    struct apt p[] = { { 1, 2, 3 }, { 4 }, { 0, 0, 9 } };
    long guard2;
    char s[] = { 'a', 'b', 'c' };
    long w[] = { 11, 22, 33, 44 };

    guard1 = x;
    guard2 = y;
    return (long) (a[x & 1][1] + a[2][4]) + apt_sum(p, 3) + s[(int) (y & 1)] + s[2]
         + w[(int) (x & 3)] + guard1 * 7 + guard2 * 13 + (long) sizeof(p) + (long) sizeof(w);
}

/* switch on a long long (Mbed TLS ssl_tls13_client.c extension masks) */
#define LLM(id) (1ULL << (id))
long
t_llswitch(long x, long y)
{
    unsigned long r = (unsigned long) x;
    long a, b, c;
    long long v = (long long) y;
    unsigned long long w;

    switch (r & (LLM(13) | LLM(22))) {
    case LLM(13): a = 1; break;
    case LLM(22): a = 2; break;
    case (LLM(13) | LLM(22)): a = 3; break;
    default: a = 4; break;
    }
    switch (v) {
    case -1: b = 10; break;
    case -7: b = 70; break;
    case 5: b = 5; break;
    case 0x7fffffffLL: b = 99; break;
    default: b = 0; break;
    }
    w = ((unsigned long long) (r & 1) << 32) | (unsigned long) (y & 15);
    switch (w) {
    case 0x100000003ULL: c = 100; break;
    case 0x100000007ULL: c = 200; break;
    case 0x100000009ULL: c = 300; break;
    default: c = 400; break;
    }
    return a + b + c;
}

/* function-type parameters adjust to pointers (Mbed TLS ssl_tls_prf_t) */
typedef long fnp_t(long, long);
static long fnp_add(long a, long b) { return a + b; }
static long fnp_mul(long a, long b) { return a * b; }
static long fnp_is_add(fnp_t *f) { return f == fnp_add; }
static long fnp_typedef(fnp_t f, long a, long b) { return f(a, b) * 10 + fnp_is_add(f); }
static long fnp_decl(long f(long, long), long a, long b) { return (*f)(a, b) + f(b, 1); }

long
t_fnparam(long x, long y)
{
    long a = x & 0xff, b = y & 0xff;

    return fnp_typedef(fnp_add, a, b) + fnp_typedef(fnp_mul, a, b) + fnp_decl(fnp_add, a, b);
}

/* 68020 mulu.l with every D register busy (Mbed TLS core_montmul) */
static unsigned long msp_acc(unsigned long *t, unsigned long n, unsigned long *b,
                             unsigned long nb, unsigned long u)
{
    return t[0] + n * 3 + b[nb - 1] * 5 + u;
}

long
t_mulspill(long x, long y)
{
    unsigned long A[3], B[3], N[3], Tb[8], *T = Tb;
    unsigned long i, acc = 0, an = 3, nb = 3, mm = (unsigned long) y | 1;

    A[0] = (unsigned long) x; A[1] = (unsigned long) y; A[2] = (unsigned long) (x ^ y);
    B[0] = (unsigned long) y * 7 + 1; B[1] = 3; B[2] = (unsigned long) x;
    N[0] = 11; N[1] = 13; N[2] = 17;
    for (i = 0; i < 8; i++)
        Tb[i] = i * 0x01010101UL;
    for (i = 0; i < an; i++) {
        unsigned long u0 = A[i];
        unsigned long u1 = (T[0] + u0 * B[0]) * mm;

        acc += msp_acc(T, an + 2, B, nb, u0);
        acc += msp_acc(T, an + 2, N, an, u1);
        T++;
    }
    return (long) acc;
}

/*
 * 32x32 -> 64 products ((u64)a * b): mulu.l/muls.l <ea>,Dh:Dl on the
 * 68020+.  Operands from a register variable, memory through a pointer
 * temporary (the Mbed TLS MULADDC loop) and a constant; signed too.
 */
static unsigned long
m64_mla(unsigned long *d, const unsigned long *s, int n, unsigned long b)
{
    unsigned long long r;
    unsigned long c = 0, r0, r1;

    while (n-- > 0) {
        r = *(s++) * (unsigned long long) b;
        r0 = (unsigned long) r;
        r1 = (unsigned long) (r >> 32);
        r0 += c; r1 += (r0 < c);
        r0 += *d; r1 += (r0 < *d);
        c = r1; *(d++) = r0;
    }
    return c;
}

long
t_mul64(long x, long y)
{
    unsigned long s[4], d[4], h = 0;
    unsigned long long u;
    long long v;
    int i;

    s[0] = (unsigned long) x; s[1] = (unsigned long) y;
    s[2] = (unsigned long) (x ^ y); s[3] = 0xFFFFFFFFUL;
    for (i = 0; i < 4; i++)
        d[i] = (unsigned long) i * 0x9E3779B9UL;
    h = m64_mla(d, s, 4, (unsigned long) y);
    for (i = 0; i < 4; i++)
        h = h * 31 + d[i];
    u = (unsigned long long) (unsigned long) x * (unsigned long) 0xDEADBEEFUL;
    h = h * 31 + (unsigned long) (u >> 32) + (unsigned long) u;
    v = (long long) x * (long long) y;
    h = h * 31 + (unsigned long) (v >> 32);
    h = h * 31 + (unsigned long) v;
    return (long) h;
}

/*
 * Inlined static functions (Func.c inline_offer/inline_expand): side
 * effects in arguments, a parameter reassigned in the body, a parameter
 * read twice, nested helpers, constants, unused parameters, pointers.
 */
static volatile unsigned long inl_zero;
static long inl_glob;

static unsigned long
inl_opaque(unsigned long x)
{
    return x ^ inl_zero;
}

static unsigned long
inl_bool(unsigned long x)
{
    const unsigned long xo = inl_opaque(x);
    const unsigned long y = (-xo | -(xo >> 1));

    return (unsigned long) (((long) y) >> 31);
}

static unsigned long
inl_if(unsigned long c, unsigned long a, unsigned long b)
{
    unsigned long nc = ~inl_opaque(c);

    return (c & a) | (nc & b);
}

static long
inl_twice(long a, long b)
{
    a = a * 3 + b;
    b = a - b;
    return a ^ (b << 2);
}

static long
inl_unused(long a, long b, long c)
{
    return b - 7;
}

static long
inl_glob_add(long v)
{
    inl_glob += v;
    return inl_glob;
}

static long
inl_deref(const long *p, long i)
{
    return p[i] + p[i + 1];
}

long
t_inline(long x, long y)
{
    long arr[4], h, i, k;
    unsigned long m;

    arr[0] = x; arr[1] = y; arr[2] = x - y; arr[3] = 5;
    k = 0;
    h = inl_twice(k++, k + 10);         /* k++ then k + 10: unspecified */
    h = 0;                              /* order, so only k is kept */
    h += k;
    h = h * 31 + inl_twice(x, y);
    h = h * 31 + inl_unused(k++, y, k++);
    h = h * 31 + k;
    m = inl_bool((unsigned long) x);
    h = h * 31 + (long) inl_if(m, (unsigned long) y, 0x12345678UL);
    h = h * 31 + (long) inl_if(inl_bool(0), 1, 2);
    inl_glob = 3;
    h = h * 31 + inl_glob_add(x) + inl_glob_add(1);
    for (i = 0; i < 3; i++)
        h = h * 31 + inl_deref(arr, i);
    h = h * 31 + inl_twice(arr[1], inl_twice(x, 2));
    return h;
}

/*
 * Arguments built from short/char arithmetic are promoted and pushed as
 * longwords.  getsize() of UWORD + UWORD is 2 and push_param pushed a
 * word: amitls' FreeMem(base - neg, neg + pos) got size<<16 | junk.
 */
long
wa_take(unsigned long v, long w)
{
    return (long) (v * 3 + (unsigned long) w);
}

long
t_wordarg(long x, long y)
{
    unsigned short a = (unsigned short) x, b = (unsigned short) y;
    short c = (short) x, d = (short) y;
    unsigned char e = (unsigned char) x;
    signed char f = (signed char) y;
    long h;

    h = wa_take(a + b, c + d);
    h = h * 31 + wa_take(a - b, c * 2);
    h = h * 31 + wa_take(a | b, d - c);
    h = h * 31 + wa_take(e + f, f - e);
    return h;
}

/*
 * String literals keep "\0" escapes: AC cut them at the first NUL, in the
 * bytes and in sizeof, so Mbed TLS OIDs such as secp384r1
 * ("\x2b\x81\x04" "\x00\x22") came out 3 bytes long.
 */
static const unsigned char sn_oid[] = "\x2b\x81\x04" "\x00\x22";
static char sn_arr[8] = "a\0b";

long
t_strnul(long x)
{
    char loc[] = "x\0yz";
    long h;
    int i;

    h = (long) sizeof(sn_oid) * 1000 + (long) sizeof("ab\0cd") * 100
        + (long) sizeof(loc) * 10;
    for (i = 0; i < (int) sizeof(sn_oid); i++)
        h = h * 31 + sn_oid[i];
    for (i = 0; i < 8; i++)
        h = h * 31 + sn_arr[i];
    for (i = 0; i < (int) sizeof(loc); i++)
        h = h * 31 + loc[i];
    return h + x;
}

/*
 * Inliner chain forwarding: t = E; t = F(t) becomes t = F(E) (the
 * Mbed TLS constant-time helpers).  ich_mask is mbedtls_ct_bool's shape.
 */
static volatile unsigned long ich_zero;

static unsigned long
ich_mask(unsigned long x)
{
    unsigned long xo = x ^ ich_zero;
    long y = (long) ((0UL - xo) | (0UL - (xo >> 1)));

    y = (long) (((unsigned long) y) >> 31);
    return 0UL - (unsigned long) y;
}

static unsigned long
ich_twice(unsigned long a, unsigned long b)
{
    unsigned long t = a + b;

    t = t * 3;
    t = t ^ a;
    a = b - t;
    return a + t;
}

long
t_inlchain(long x, long y)
{
    unsigned long h;

    h = ich_mask((unsigned long) x) & 0x12345678UL;
    h = h * 31 + ich_mask(0);
    h = h * 31 + ich_twice((unsigned long) x, (unsigned long) y);
    h = h * 31 + ich_twice(ich_mask((unsigned long) y), (unsigned long) x);
    return (long) h;
}

/*
 * Assigned locals in registers: a local that is reassigned must still
 * get a register, and stay correct beside whole-struct copies, unions
 * and branch-assigned values (the old "r = 90" sky bug).
 */
struct ral_pair {
    long            a;
    long            b;
};

struct ral_bits {
    unsigned        a:4;
    unsigned        b:12;
};

union ral_pun {
    long            l;
    short           s;
};

long
t_regalias(long x, long y)
{
    struct ral_pair s, t;
    union ral_pun   u;
    struct ral_bits bf;
    long            r, acc, i, d, *p;

    s.a = x;
    s.b = y;
    s.a = s.a * 5 + s.b;
    t = s;
    t.a = t.a + 1;
    s = t;
    acc = s.a * 3 + s.b;

    u.l = x;
    r = u.s;
    u.s = 7;
    acc = acc * 31 + r + u.l;

    d = y & 15;
    r = x;
    for (i = 0; i < 6; i++) {
        if ((i + y) & 1)
            r = 90;
        else
            r = (x >> 3) + i;
        acc = acc * 7 + r + d;
        r = r + d;
        acc ^= r;
    }

    bf.a = (unsigned) x;
    bf.b = (unsigned) y;
    bf.a = bf.a + 1;
    acc = acc * 3 + (long) bf.a * 1000 + (long) bf.b;
    p = &r;
    r = 3;
    *p += x;
    acc = acc + r;
    return acc;
}

/*
 * Indexed addressing: d8(An,Dn.l[*s]) with a register-variable index
 * (any base) or a register base (any index); chained stores reuse the
 * destination operand; 8-byte elements take +4 for the low word.
 */
struct six_pair {
    long            a;
    short           b;
    short           c;
};

static long     six_l[16];
static short    six_w[16];
static long long six_q[8];
static struct six_pair six_p[8];
static unsigned char six_b[32], six_b2[32];

long
t_scaledidx(long x, long y)
{
    long            i, j, acc;
    long           *lp;
    unsigned char  *bp;

    acc = 0;
    for (i = 0; i < 16; i++) {
        six_l[i] = x + i;
        six_w[i] = (short) (y - i);
    }
    for (i = 0; i < 32; i++)
        six_b[i] = six_b2[i] = (unsigned char) (x + i * 3);
    for (i = 0; i < 8; i++) {
        six_q[i] = ((long long) x << 20) + i;
        six_p[i].a = y ^ i;
        six_p[i].b = (short) i;
        six_p[i].c = (short) (x + i);
    }
    j = (y & 7) + 4;
    lp = six_l + 8;
    bp = six_b + 16;
    for (i = 0; i < 8; i++) {
        acc = acc * 3 + six_l[i] + six_w[i + 1] + six_w[j];
        acc = acc * 5 + (long) (six_q[i] >> 16) + (long) six_q[i];
        acc = acc * 7 + six_p[i].a + six_p[i].c - six_p[i].b;
        acc = acc + lp[-(long) i] + lp[i - 4] + bp[-(long) i] + six_b2[i * 2];
    }
    return acc;
}

/*
 * Carry idioms and frame forwarding: Mbed TLS MULADDC in C (64-bit
 * product, add with carry out as (r0 < c)), a compare used as a value,
 * and a local whose address is passed so its store must stay.
 */
static unsigned long cry_d[8], cry_s[8];

static void
cry_poke(long *p, long v)
{
    *p += v;
}

static unsigned long
cry_mla(unsigned long *d, const unsigned long *s, unsigned long n,
        unsigned long b)
{
    unsigned long   c = 0;

    while (n--) {
        unsigned long long r;
        unsigned long   r0, r1;

        r = *(s++) * (unsigned long long) b;
        r0 = (unsigned long) r;
        r1 = (unsigned long) (r >> 32);
        r0 += c;
        r1 += (r0 < c);
        r0 += *d;
        r1 += (r0 < *d);
        c = r1;
        *(d++) = r0;
    }
    return c;
}

/*
 * Constant shifts of 16..24 and 31 (swap / clr.w / ext.l, add+addx),
 * the flags after them, and and-mask folding (peep_mask, x & ~0).
 */
long
t_shiftk(long x, long y)
{
    unsigned long   u, h;
    long            s;

    u = (unsigned long) x;
    s = x;
    h = u >> 16;
    h = h * 3 + (u >> 17);
    h = h * 3 + (u >> 24);
    h = h * 3 + (u >> 31);
    h = h * 3 + (unsigned long) (s >> 16);
    h = h * 3 + (unsigned long) (s >> 20);
    h = h * 3 + (unsigned long) (s >> 24);
    h = h * 3 + (unsigned long) (s >> 31);
    h = h * 3 + (u << 16);
    h = h * 3 + (u << 20);
    h = h * 3 + (u << 24);
    if ((u >> 31) != 0)
        h += 7;
    if ((s >> 16) < 0)
        h += 11;
    if ((u << 16) == 0)
        h += 13;
    if ((u >> 24) == 0)
        h += 17;
    if ((s >> 31) == 0)
        h += 19;
    h = h * 3 + ((unsigned char) (u >> 8) & 0xff);
    h = h * 3 + ((u >> 24) & 0xff);
    h = h * 3 + ((u >> 20) & 0xfff);
    h = h * 3 + (((u & 0xFFFFFFFFUL) ^ 0UL) | 0UL);
    h = h * 3 + ((unsigned long) (unsigned short) (u >> 3) & 0xFFFFUL);
    h = h * 3 + ((unsigned long) (unsigned char) y & 0x7fUL);
    return (long) (h + (unsigned long) y);
}

/*
 * Constant members and elements of frame objects are k+off(A5): union
 * views of other sizes, stores read only through an escaped pointer,
 * whole-object copies (peep_frame_fwd must see each as a read).
 */
struct fm_s {
    long            a;
    union {
        long            l;
        short           w[2];
        unsigned char   b[4];
    }               u;
    long            w[3];
};

static long
fm_sum(struct fm_s *p)
{
    return p->a * 7 + p->u.l * 5 + p->w[0] * 3 + p->w[2];
}

long
t_frmem(long x, long y)
{
    struct fm_s     s, t;
    long            r;

    s.a = x;
    s.u.l = y;
    r = s.u.w[0] + s.u.b[3];
    s.u.b[0] = (unsigned char) x;
    r = r * 3 + s.u.l;
    s.w[0] = x ^ y;
    s.w[1] = 99;
    s.w[2] = y - x;
    t = s;
    t.w[1] = x;
    r = r * 3 + t.w[1] + t.u.w[1];
    s.a = r;
    r = r * 3 + fm_sum(&s);
    r = r * 3 + fm_sum(&t);
    return r;
}

/* while (n--) loops (subq / bcs) and p + k passed or kept (lea / pea) */
static long pd_acc;

static void
pd_take(long *p)
{
    pd_acc = pd_acc * 3 + p[0];
}

long
t_postdec(long x, long y)
{
    long            buf[8], *p, r;
    unsigned long   n, m;
    int             i;

    for (i = 0; i < 8; i++)
        buf[i] = x * (i + 1) + y;
    pd_acc = 0;
    n = (unsigned long) x & 7UL;
    p = buf;
    while (n--) {
        pd_take(p + 1);
        pd_take(p);
    }
    r = pd_acc + (long) n;
    m = (unsigned long) y & 3UL;
    while (m-- != 0)
        r = r * 5 + (long) m;
    r = r * 7 + (long) m;
    i = (int) (y & 3);
    while (i--)
        r += i;
    p = buf + 2;
    r = r * 3 + *(p + 3) + (long) i;
    return r;
}

long
t_carry(long x, long y)
{
    unsigned long   c, h;
    long            v, i;

    for (i = 0; i < 8; i++) {
        cry_d[i] = (unsigned long) x * (unsigned long) (i + 1) + (unsigned long) y;
        cry_s[i] = (unsigned long) y * 2654435761UL + (unsigned long) i;
    }
    c = cry_mla(cry_d, cry_s, 8, (unsigned long) x | 1UL);
    h = c;
    for (i = 0; i < 8; i++)
        h = h * 31 + cry_d[i];
    v = (long) h;
    cry_poke(&v, y);
    h = (unsigned long) v + ((unsigned long) x < (unsigned long) y)
        + (x < y) * 2 + (x == y) * 4 + ((unsigned long) x >= 7UL) * 8;
    return (long) h;
}

/*
 * Switch forms: the inline case chain (sparse, negative, extreme
 * values), PC-relative word jump tables (nonzero and negative minimum),
 * then *p++ copies and n-- > 0 loops.
 */
static int
sx_sparse(long v)
{
    switch (v) {
    case -2147483647L - 1L: return 11;
    case -100: return 12;
    case -1: return 13;
    case 0: return 14;
    case 3: return 15;
    case 4:
    case 5: return 16;
    case 1000: return 17;
    case 2147483647L: return 18;
    }
    return 19;
}

static int
sx_dense(int v)
{
    int             r;

    r = 0;
    switch (v) {
    case -3: r = 1; break;
    case -2: r = 2;
    case -1: r += 3; break;
    case 0: r = 4; break;
    case 2: r = 5; break;
    case 3: r = 6; break;
    case 4: r = 7; break;
    default: r = 8; break;
    }
    return r;
}

static int
sx_short(short t)
{
    switch (t) {
    case 7: return 1;
    case 8: return 2;
    case 9: return 3;
    }
    return 4;
}

static void
sx_fill(char *d, long n, char c)
{
    while (n-- > 0)
        *d++ = c;
}

static long
sx_copy(short *d, short *s)
{
    long            n;

    n = 0;
    while (*s) {
        *d++ = *s++;
        n++;
    }
    *d = 0;
    return n;
}

long
t_switchx(long x, long y)
{
    char            buf[12];
    short           a[6], b[6];
    long            r, i;

    r = sx_sparse(x) + sx_sparse((x % 11) - 5) * 3
        + sx_sparse(y % 2 == 0 ? 1000L : -100L) * 5;
    r = r * 7 + sx_dense((int) (x % 9) - 4) + sx_dense((int) (y & 7) - 3) * 11;
    r = r * 3 + sx_short((short) ((x & 7) + 5));
    for (i = 0; i < 12; i++)
        buf[i] = 'a';
    sx_fill(buf, x & 7, 'z');
    sx_fill(buf + 9, (long) (y % 3) - 1, 'q');
    for (i = 0; i < 12; i++)
        r = r * 3 + buf[i];
    for (i = 0; i < 6; i++)
        a[i] = (short) ((x >> i) | 1);
    a[(y & 3) + 1] = 0;
    for (i = 0; i < 5; i++)
        b[i] = -1;
    b[5] = 77;
    r = r * 5 + sx_copy(b, a);
    for (i = 0; i < 6; i++)
        r = r * 3 + b[i];
    return r;
}

/*
 * Clearing h is a memset(h, 0, 16) made by the compiler.  16 is used so
 * often that it lives in a register, so the memset is a call: AC crashed
 * on it, walking an argument type list that call does not have.
 */
struct clr_s {
    int             a, b, c, d, e, f, g, w[4], z[4];
};

static struct clr_s clr_v;

long
t_init_clear(x, y)
    long            x, y;
{
    struct clr_s   *s = &clr_v;
    int             i, r = 0;
    unsigned long   id = (unsigned long) x;
    int             h[4] = { 0 };

    s->a = (int) y & 1;
    s->e = (int) y & 16;
    s->z[2] = (int) x & 3;
    s->w[3] = 16;
    for (i = 0; i < 4; i++)
        if (s->z[i] >= 2)
            r += s->z[i] + s->w[i];
    if (s->e && s->a)
        r += 5;
    if (s->w[1] != h[0] || s->z[2] != h[2]) {
        for (i = 0; i < 8; i++) {
            int             j = 6 + (i & 1) - (i & 6);
            int             is = (id >> (4 * i)) & 15;
            int             js = (id >> (4 * j)) & 15;

            if (is == 1 && js != 2)
                r += 16;
            js = (id >> (16 + 4 * (i & 1))) & 15;
            r = r * 3 + js + is;
        }
    }
    if (s->e <= 16 && s->w[3] == 16)
        r += 16;
    return r + h[0] + h[1] + h[2] + h[3];
}
