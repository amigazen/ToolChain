/*
 * exec_float.c - IEEE double and float code, run on Musashi by
 * scripts/m68k_exec.py (make test-exec).  m68krun fakes exec and the
 * mathieee libraries with host IEEE arithmetic; results are compared
 * bit for bit with Python.  Floats travel as their bit patterns (long)
 * so the test does not depend on how float arguments are passed.
 */
#include <math.h>

typedef union {
    float           f;
    long            l;
} fbits;

static float
F(l)
    long            l;
{
    fbits           u;

    u.l = l;
    return u.f;
}

static long
B(f)
    float           f;
{
    fbits           u;

    u.f = f;
    return u.l;
}

double t_dadd(double a, double b) { return a + b; }
double t_dsub(double a, double b) { return a - b; }
double t_dmul(double a, double b) { return a * b; }
double t_ddiv(double a, double b) { return a / b; }
double t_dneg(double a) { return -a; }

int t_dcmp(double a, double b)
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

long t_d2l(double a) { return (long) a; }
double t_l2d(long i) { return i; }
long t_d2f(double a) { float f; f = (float) a; return B(f); }

/* a prototype converts int <-> floating arguments (was an error) */
static double argd(double a, double b) { return a * 2.0 + b; }
static long argl(long a) { return a; }
static long argf(float a) { return B(a); }
/* static float initialisers fold float arithmetic, negation and casts */
static float ftab[8] = { -1.5f, (float) 2.5, 1.0f / 3.0f, -1e999f,
                         (float) 1e300, (float) 3, 1.5f * 2.0f, -(float) 0.25 };
long t_ftab(long i) { return B(ftab[i & 7]); }
/*
 * Comparisons with a NaN are unordered (C99 F.3): all false but !=, both
 * as values and as branches.  Bits: <, <=, >, >=, ==, != as values, then
 * the same as if conditions, for x (NaN or 0..2) against y = 1.
 */
static double fzero = 0.0;
long t_cmpd(long i)
{
    double x, y;
    long r;

    x = (i & 1) ? fzero / fzero : (double) ((i >> 1) % 3);
    y = (i & 4) ? fzero / fzero : 1.0;
    r = (x < y) | (x <= y) << 1 | (x > y) << 2 | (x >= y) << 3
        | (x == y) << 4 | (x != y) << 5;
    if (x < y) r |= 1 << 6;
    if (x <= y) r |= 1 << 7;
    if (x > y) r |= 1 << 8;
    if (x >= y) r |= 1 << 9;
    if (x == y) r |= 1 << 10;
    if (x != y) r |= 1 << 11;
    if (!(x > y)) r |= 1 << 12;
    if (!(x >= y)) r |= 1 << 13;
    return r;
}
long t_cmpf(long i)
{
    float x, y;
    long r;

    x = (i & 1) ? (float) (fzero / fzero) : (float) ((i >> 1) % 3);
    y = (i & 4) ? (float) (fzero / fzero) : 1.0f;
    r = (x < y) | (x <= y) << 1 | (x > y) << 2 | (x >= y) << 3
        | (x == y) << 4 | (x != y) << 5;
    if (x < y) r |= 1 << 6;
    if (x <= y) r |= 1 << 7;
    if (x > y) r |= 1 << 8;
    if (x >= y) r |= 1 << 9;
    if (x == y) r |= 1 << 10;
    if (x != y) r |= 1 << 11;
    if (!(x > y)) r |= 1 << 12;
    if (!(x >= y)) r |= 1 << 13;
    return r;
}
/* 64-bit and unsigned long <-> floating point (crt/ac_ieeec.c helpers) */
double t_ll2d(long long x) { return (double) x; }
double t_ull2d(unsigned long long x) { return x; }
double t_u2d(unsigned long u) { double d; d = u; return d; }
long long t_d2ll(double a) { return (long long) a; }
unsigned long long t_d2ull(double a) { return a; }
unsigned long t_d2u(double a) { unsigned long u; u = a; return u; }
long t_ll2f(long long x) { float f; f = (float) x; return B(f); }
long long t_f2ll(long b) { return (long long) F(b); }
double t_llmix(long long x, double a) { return x + a; }
static double argdd(double a) { return a; }
double t_llarg(long long x) { return argdd(x) * 0.5; }
static long long llstat[8] = {
    1ULL << 40, 3LL * 1000000000, -5LL >> 1, 1000000000000,
    -1e15, 0x123456789LL * 0x1000, ~0LL ^ 0xFFLL, 1099511627776ULL
};
static double dstat[4] = { 5LL, 3000000000UL, (unsigned long long) -1, 1ULL << 40 };
long long t_llstat(long i) { return llstat[i & 7]; }
double t_dstat(long i) { return dstat[i & 3]; }
double t_arg_l2d(long i) { return argd(i, 3); }
long t_arg_d2l(double a) { return argl(a); }
long t_arg_l2f(long i) { return argf(i); }
double t_f2d(long b) { return F(b); }

long t_fadd(long a, long b) { return B(F(a) + F(b)); }
long t_fsub(long a, long b) { return B(F(a) - F(b)); }
long t_fmul(long a, long b) { return B(F(a) * F(b)); }
long t_fdiv(long a, long b) { return B(F(a) / F(b)); }
long t_fneg(long a) { return B(-F(a)); }
long t_f2l(long a) { return (long) F(a); }
long t_l2f(long i) { float f; f = (float) i; return B(f); }

int t_fcmp(long a, long b)
{
    float x, y;
    int r;

    x = F(a);
    y = F(b);
    r = 0;
    if (x < y) r |= 1;
    if (x <= y) r |= 2;
    if (x > y) r |= 4;
    if (x >= y) r |= 8;
    if (x == y) r |= 16;
    if (x != y) r |= 32;
    return r;
}

/* temporaries, mixed int/double, loops, op= and ++/-- */
double t_mix(double a, int i) { return a * i + 1.0; }
double t_poly(double x) { return ((2.0 * x + 3.0) * x - 4.5) * x + 0.25; }

double t_harmonic(int n)
{
    double s;
    int i;

    s = 0.0;
    for (i = 1; i <= n; i++)
        s += 1.0 / i;
    return s;
}

double t_dopeq(double a, double b)
{
    a += b;
    a *= b;
    a -= 1.0;
    a /= 2.0;
    return a;
}

double t_dincdec(double a)
{
    double old;

    a++;
    ++a;
    old = a--;
    return old * 2.0 + a;
}

long t_fopeq(long a, long b)
{
    float x, y;

    x = F(a);
    y = F(b);
    x += y;
    x *= y;
    return B(x);
}

double g_arr[4];
struct dpair { int tag; double v; };

double t_dmem(double a, int i)
{
    struct dpair p;
    int j;

    j = i & 3;
    g_arr[j] = a;
    p.tag = j;
    p.v = g_arr[j] * 2.0;
    g_arr[(j + 1) & 3] = p.v - a;
    return g_arr[(j + 1) & 3] + p.tag;
}

int t_dtruth(double a) { return a ? 1 : 2; }
int t_dnot(double a) { return !a; }

/* <math.h>: library pragmas, the C ones, and calls through pointers */
double t_sin(double x) { return sin(x); }
double t_cos(double x) { return cos(x); }
double t_tan(double x) { return tan(x); }
double t_atan(double x) { return atan(x); }
double t_asin(double x) { return asin(x); }
double t_acos(double x) { return acos(x); }
double t_sinh(double x) { return sinh(x); }
double t_cosh(double x) { return cosh(x); }
double t_tanh(double x) { return tanh(x); }
double t_exp(double x) { return exp(x); }
double t_log(double x) { return log(x); }
double t_log10(double x) { return log10(x); }
double t_sqrt(double x) { return sqrt(x); }
double t_pow(double x, double y) { return pow(x, y); }
double t_floor(double x) { return floor(x); }
double t_ceil(double x) { return ceil(x); }
double t_fabs(double x) { return fabs(x); }
double t_ldexp(double x, int n) { return ldexp(x, n); }
double t_frexpm(double x) { int e; return frexp(x, &e); }
long t_frexpe(double x) { int e; frexp(x, &e); return e; }
double t_modff(double x) { double ip; return modf(x, &ip); }
double t_modfi(double x) { double ip; modf(x, &ip); return ip; }
double t_fmod(double x, double y) { return fmod(x, y); }
double t_atan2(double y, double x) { return atan2(y, x); }

static double (*fp1)(double) = sqrt;
static double (*fp2)(double, double) = pow;
double t_fpsqrt(double x) { return fp1(x); }
double t_fppow(double x, double y) { return fp2(x, y); }

/* a value kept in a register variable across library calls */
double t_keep(double x, int n)
{
    register int i;
    double s;

    s = 0.0;
    for (i = 0; i < n; i++)
        s = s + sqrt(x + i);
    return s + i;
}

/* (float) of a plain load while 1.0f waits in D1: the call changes D1 */
static long fl_k;
long t_fconv_live(long k) { fl_k = k | 1; return B(1.0f / (float) fl_k); }

/*
 * -math=68881 keeps a right operand in FP1 while the left side is
 * computed (peep_fpu_fp1).  No cancellation, so the FPU-precision and
 * -fpstrict builds agree within the harness's 4 ulp.  t_fp1call has a
 * call between the operands (FP1 is scratch: the rewrite must stop).
 */
double t_fp1d(double a, double b, double c)
{
    return (a * a + b * b) / (c * c + 1.0);
}

long t_fp1f(long a, long b, long c)
{
    return B((F(a) * F(a) + F(b) * F(b)) / (F(c) * F(c) + 1.0f));
}

long t_fp1cmp(double a, double b)
{
    return (a * a + 1.0) / (b * b + 1.0) > (b * b + 2.0) / (a * a + 2.0);
}

/* uses FP1 itself: a caller's FP1 does not survive the call */
static double fp1_sqf(double x) { return (x * x + 1.0) / (x * x * 0.5 + 2.0); }
static double (*volatile fp1_sq)(double);

double t_fp1call(double a, double b)
{
    fp1_sq = fp1_sqf;
    return (a * a + 1.0) * fp1_sq(b) + fp1_sq(a) / (b * b + 1.0);
}
