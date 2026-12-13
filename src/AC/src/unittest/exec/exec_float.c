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
