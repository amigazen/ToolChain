/* complex.h - C99 complex arithmetic for AC
 *
 * AC has _Complex as a type: float _Complex and double _Complex (long
 * double _Complex is double _Complex, as long double is double).  A
 * value is laid out as { re, im } and returned in registers.  The
 * operators are compiler helpers in crt/ac_ieee.lib; the functions
 * below are in AC:lib/ma.lib.
 */

#ifndef _AC_COMPLEX_H
#define _AC_COMPLEX_H

#define complex         _Complex
#define _Complex_I      ((float _Complex) __builtin_complex(0.0, 1.0))
#define I               _Complex_I

#define CMPLX(x, y)     __builtin_complex((double) (x), (double) (y))
#define CMPLXF(x, y)    ((float _Complex) __builtin_complex((double) (x), (double) (y)))
#define CMPLXL(x, y)    __builtin_complex((double) (x), (double) (y))

/* basic */
double      cabs(double _Complex);
float       cabsf(float _Complex);
long double cabsl(long double _Complex);
double      carg(double _Complex);
float       cargf(float _Complex);
long double cargl(long double _Complex);
double      cimag(double _Complex);
float       cimagf(float _Complex);
long double cimagl(long double _Complex);
double      creal(double _Complex);
float       crealf(float _Complex);
long double creall(long double _Complex);
double _Complex conj(double _Complex);
float _Complex conjf(float _Complex);
long double _Complex conjl(long double _Complex);
double _Complex cproj(double _Complex);
float _Complex cprojf(float _Complex);
long double _Complex cprojl(long double _Complex);

/* exponential, logarithm, power, root */
double _Complex cexp(double _Complex);
float _Complex cexpf(float _Complex);
long double _Complex cexpl(long double _Complex);
double _Complex clog(double _Complex);
float _Complex clogf(float _Complex);
long double _Complex clogl(long double _Complex);
double _Complex csqrt(double _Complex);
float _Complex csqrtf(float _Complex);
long double _Complex csqrtl(long double _Complex);

/* trigonometric and hyperbolic */
double _Complex csin(double _Complex);
float _Complex csinf(float _Complex);
long double _Complex csinl(long double _Complex);
double _Complex ccos(double _Complex);
float _Complex ccosf(float _Complex);
long double _Complex ccosl(long double _Complex);
double _Complex ctan(double _Complex);
float _Complex ctanf(float _Complex);
long double _Complex ctanl(long double _Complex);
double _Complex csinh(double _Complex);
float _Complex csinhf(float _Complex);
long double _Complex csinhl(long double _Complex);
double _Complex ccosh(double _Complex);
float _Complex ccoshf(float _Complex);
long double _Complex ccoshl(long double _Complex);
double _Complex ctanh(double _Complex);
float _Complex ctanhf(float _Complex);
long double _Complex ctanhl(long double _Complex);

/* inverse */
double _Complex casin(double _Complex);
float _Complex casinf(float _Complex);
long double _Complex casinl(long double _Complex);
double _Complex cacos(double _Complex);
float _Complex cacosf(float _Complex);
long double _Complex cacosl(long double _Complex);
double _Complex catan(double _Complex);
float _Complex catanf(float _Complex);
long double _Complex catanl(long double _Complex);
double _Complex casinh(double _Complex);
float _Complex casinhf(float _Complex);
long double _Complex casinhl(long double _Complex);
double _Complex cacosh(double _Complex);
float _Complex cacoshf(float _Complex);
long double _Complex cacoshl(long double _Complex);
double _Complex catanh(double _Complex);
float _Complex catanhf(float _Complex);
long double _Complex catanhl(long double _Complex);

/* power */
double _Complex cpow(double _Complex, double _Complex);
float _Complex cpowf(float _Complex, float _Complex);
long double _Complex cpowl(long double _Complex, long double _Complex);

/* creal / cimag are free: they read the part directly */
#define creal(z)        __builtin_creal(z)
#define cimag(z)        __builtin_cimag(z)
#define crealf(z)       ((float) __builtin_creal(z))
#define cimagf(z)       ((float) __builtin_cimag(z))
#define creall(z)       __builtin_creal(z)
#define cimagl(z)       __builtin_cimag(z)

#endif /* _AC_COMPLEX_H */
