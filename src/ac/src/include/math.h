/*
 * math.h - AC standard C header (C99 <math.h>).
 *
 * double is IEEE 754 double; float is IEEE single, passed to functions
 * as a double; long double is double.  The core functions come from
 * crt/ac_ieee.lib (the mathieee libraries, opened on first use), the
 * rest of C99 from AC:lib/ma.lib, which AC LINK searches for both
 * runtimes (ac.lib and -cclib).
 */
#ifndef _AC_MATH_H     /* not _MATH_H: SAS/C's, which ma.lib tests */
#define _AC_MATH_H

/*
 * AC calls mathieeedoubtrans/doubbas in place for these (SAS/C style
 * #pragma libcall; a double fills a register pair, D0/D1 or D2/D3).
 * The bases in crt/ac_ieee.lib open their library on first use, so no
 * set-up is needed.  The pragma must come before the prototype: it
 * makes the name a macro for __LIBCALL_name, which crt/ac_ieee.lib also
 * defines for &sin and the like.  -DAC_NO_MATH_PRAGMAS for plain calls.
 */
#if defined(__AC__) && !defined(AC_NO_MATH_PRAGMAS)
#pragma libcall MathIeeeDoubTransBase atan 1e 001
#pragma libcall MathIeeeDoubTransBase sin 24 001
#pragma libcall MathIeeeDoubTransBase cos 2a 001
#pragma libcall MathIeeeDoubTransBase tan 30 001
#pragma libcall MathIeeeDoubTransBase sinh 3c 001
#pragma libcall MathIeeeDoubTransBase cosh 42 001
#pragma libcall MathIeeeDoubTransBase tanh 48 001
#pragma libcall MathIeeeDoubTransBase exp 4e 001
#pragma libcall MathIeeeDoubTransBase log 54 001
#pragma libcall MathIeeeDoubTransBase pow 5a 2002
#pragma libcall MathIeeeDoubTransBase sqrt 60 001
#pragma libcall MathIeeeDoubTransBase asin 72 001
#pragma libcall MathIeeeDoubTransBase acos 78 001
#pragma libcall MathIeeeDoubTransBase log10 7e 001
#pragma libcall MathIeeeDoubBasBase floor 5a 001
#pragma libcall MathIeeeDoubBasBase ceil 60 001
#endif

/* ---- types and constants (C99 7.12) ---- */

typedef float float_t;          /* FLT_EVAL_METHOD 0: float ops in float */
typedef double double_t;

#define HUGE_VAL    1e999       /* +infinity */
#define HUGE_VALF   1e999f
#define HUGE_VALL   1e999
#define INFINITY    1e999f
#define NAN         (0.0f / 0.0f)

#define FP_NAN          0
#define FP_INFINITE     1
#define FP_ZERO         2
#define FP_SUBNORMAL    3
#define FP_NORMAL       4

#define FP_ILOGB0       (-2147483647)   /* ma.lib (fdlibm): -INT_MAX */
#define FP_ILOGBNAN     2147483647      /* INT_MAX */

#define MATH_ERRNO      1
#define MATH_ERREXCEPT  2
#define math_errhandling MATH_ERRNO

/* XSI / BSD constants */
#define M_E         2.7182818284590452354
#define M_LOG2E     1.4426950408889634074
#define M_LOG10E    0.43429448190325182765
#define M_LN2       0.69314718055994530942
#define M_LN10      2.30258509299404568402
#define M_PI        3.14159265358979323846
#define M_PI_2      1.57079632679489661923
#define M_PI_4      0.78539816339744830962
#define M_1_PI      0.31830988618379067154
#define M_2_PI      0.63661977236758134308
#define M_2_SQRTPI  1.12837916709551257390
#define M_SQRT2     1.41421356237309504880
#define M_SQRT1_2   0.70710678118654752440

/* ---- classification (macros over a float or double argument) ---- */

int __fpclassify(double x);     /* ma.lib */
int __fpclassifyf(float x);
int __signbit(double x);
int __signbitf(float x);

#define fpclassify(x) (sizeof(x) == sizeof(float) ? __fpclassifyf(x) \
                                                   : __fpclassify(x))
#define isnan(x)      (fpclassify(x) == FP_NAN)
#define isinf(x)      (fpclassify(x) == FP_INFINITE)
#define isfinite(x)   (fpclassify(x) >= FP_ZERO)
#define isnormal(x)   (fpclassify(x) == FP_NORMAL)
#define signbit(x)    (sizeof(x) == sizeof(float) ? __signbitf(x) \
                                                   : __signbit(x))

#define isunordered(x, y)    (isnan(x) || isnan(y))
#define isgreater(x, y)      (!isunordered(x, y) && (x) > (y))
#define isgreaterequal(x, y) (!isunordered(x, y) && (x) >= (y))
#define isless(x, y)         (!isunordered(x, y) && (x) < (y))
#define islessequal(x, y)    (!isunordered(x, y) && (x) <= (y))
#define islessgreater(x, y)  (!isunordered(x, y) && ((x) < (y) || (x) > (y)))

/* ---- functions ---- */

/* trigonometric and hyperbolic */
double acos(double x);
double asin(double x);
double atan(double x);
double atan2(double y, double x);
double cos(double x);
double sin(double x);
double tan(double x);
double acosh(double x);
double asinh(double x);
double atanh(double x);
double cosh(double x);
double sinh(double x);
double tanh(double x);
float acosf(float x);
float asinf(float x);
float atanf(float x);
float atan2f(float y, float x);
float cosf(float x);
float sinf(float x);
float tanf(float x);
float acoshf(float x);
float asinhf(float x);
float atanhf(float x);
float coshf(float x);
float sinhf(float x);
float tanhf(float x);
long double acosl(long double x);
long double asinl(long double x);
long double atanl(long double x);
long double atan2l(long double y, long double x);
long double cosl(long double x);
long double sinl(long double x);
long double tanl(long double x);
long double acoshl(long double x);
long double asinhl(long double x);
long double atanhl(long double x);
long double coshl(long double x);
long double sinhl(long double x);
long double tanhl(long double x);

/* exponential and logarithmic */
double exp(double x);
double exp2(double x);
double expm1(double x);
double frexp(double value, int *exp);
int ilogb(double x);
double ldexp(double x, int exp);
double log(double x);
double log10(double x);
double log1p(double x);
double log2(double x);
double logb(double x);
double modf(double value, double *iptr);
double scalbn(double x, int n);
double scalbln(double x, long n);
float expf(float x);
float exp2f(float x);
float expm1f(float x);
float frexpf(float value, int *exp);
int ilogbf(float x);
float ldexpf(float x, int exp);
float logf(float x);
float log10f(float x);
float log1pf(float x);
float log2f(float x);
float logbf(float x);
float modff(float value, float *iptr);
float scalbnf(float x, int n);
float scalblnf(float x, long n);
long double expl(long double x);
long double exp2l(long double x);
long double expm1l(long double x);
long double frexpl(long double value, int *exp);
int ilogbl(long double x);
long double ldexpl(long double x, int exp);
long double logl(long double x);
long double log10l(long double x);
long double log1pl(long double x);
long double log2l(long double x);
long double logbl(long double x);
long double modfl(long double value, long double *iptr);
long double scalbnl(long double x, int n);
long double scalblnl(long double x, long n);

/* power and absolute value */
double cbrt(double x);
double fabs(double x);
double hypot(double x, double y);
double pow(double x, double y);
double sqrt(double x);
float cbrtf(float x);
float fabsf(float x);
float hypotf(float x, float y);
float powf(float x, float y);
float sqrtf(float x);
long double cbrtl(long double x);
long double fabsl(long double x);
long double hypotl(long double x, long double y);
long double powl(long double x, long double y);
long double sqrtl(long double x);

/* error and gamma */
double erf(double x);
double erfc(double x);
double lgamma(double x);
double tgamma(double x);
float erff(float x);
float erfcf(float x);
float lgammaf(float x);
float tgammaf(float x);
long double erfl(long double x);
long double erfcl(long double x);
long double lgammal(long double x);
long double tgammal(long double x);

/* nearest integer */
double ceil(double x);
double floor(double x);
double nearbyint(double x);
double rint(double x);
long lrint(double x);
long long llrint(double x);
double round(double x);
long lround(double x);
long long llround(double x);
double trunc(double x);
float ceilf(float x);
float floorf(float x);
float nearbyintf(float x);
float rintf(float x);
long lrintf(float x);
long long llrintf(float x);
float roundf(float x);
long lroundf(float x);
long long llroundf(float x);
float truncf(float x);
long double ceill(long double x);
long double floorl(long double x);
long double nearbyintl(long double x);
long double rintl(long double x);
long lrintl(long double x);
long long llrintl(long double x);
long double roundl(long double x);
long lroundl(long double x);
long long llroundl(long double x);
long double truncl(long double x);

/* remainder */
double fmod(double x, double y);
double remainder(double x, double y);
double remquo(double x, double y, int *quo);
float fmodf(float x, float y);
float remainderf(float x, float y);
float remquof(float x, float y, int *quo);
long double fmodl(long double x, long double y);
long double remainderl(long double x, long double y);
long double remquol(long double x, long double y, int *quo);

/* manipulation */
double copysign(double x, double y);
double nan(const char *tagp);
double nextafter(double x, double y);
double nexttoward(double x, long double y);
float copysignf(float x, float y);
float nanf(const char *tagp);
float nextafterf(float x, float y);
float nexttowardf(float x, long double y);
long double copysignl(long double x, long double y);
long double nanl(const char *tagp);
long double nextafterl(long double x, long double y);
long double nexttowardl(long double x, long double y);

/* maximum, minimum, positive difference, fused multiply-add */
double fdim(double x, double y);
double fmax(double x, double y);
double fmin(double x, double y);
double fma(double x, double y, double z);
float fdimf(float x, float y);
float fmaxf(float x, float y);
float fminf(float x, float y);
float fmaf(float x, float y, float z);
long double fdiml(long double x, long double y);
long double fmaxl(long double x, long double y);
long double fminl(long double x, long double y);
long double fmal(long double x, long double y, long double z);

/* XSI / BSD extras in ma.lib */
double j0(double x);
double j1(double x);
double jn(int n, double x);
double y0(double x);
double y1(double x);
double yn(int n, double x);
double gamma(double x);
double scalb(double x, double n);
double significand(double x);
int finite(double x);
extern int signgam;

/* fabs in place: clear the sign bit (GenFloat.c gen_builtin_fabs) */
#if defined(__AC__) && !defined(AC_NO_BUILTINS)
double __builtin_fabs(double x);
#define fabs(x)     __builtin_fabs(x)
#endif

#endif /* _AC_MATH_H */
