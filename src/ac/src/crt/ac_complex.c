/*
 * crt/ac_complex.c - the C99 _Complex operations the compiler calls by
 * name (Force.c cplx_binop / cplx_conv).  Part of crt/ac_ieee.lib, so
 * both runtimes have them.
 *
 * AC lays a complex value out as struct { T re; T im; } and returns one
 * in registers (float: D0 re, D1 im; double: D0:D1 re, A0:A1 im).  The
 * helpers take and return complex values, so they follow that ABI by
 * being compiled by AC; inside, the parts are reached through a union
 * so that no complex arithmetic (a call of these helpers) is used.
 *
 * Arithmetic is done in double; a float _Complex expression is
 * converted to double and back (__ac_ftoz / __ac_ztof).  Division uses
 * Smith's method, which avoids most intermediate overflow.
 *
 * Build: ac -c -o crt/ac_complex.s crt/ac_complex.c
 */

typedef union {
    double _Complex z;
    double          p[2];               /* p[0] real, p[1] imaginary */
} ac_zu;

typedef union {
    float _Complex  z;
    float           p[2];
} ac_fu;

double _Complex
__ac_zmake(double re, double im)
{
    ac_zu           r;

    r.p[0] = re;
    r.p[1] = im;
    return r.z;
}

double _Complex
__ac_zadd(double _Complex a, double _Complex b)
{
    ac_zu           x, y;

    x.z = a;
    y.z = b;
    x.p[0] += y.p[0];
    x.p[1] += y.p[1];
    return x.z;
}

double _Complex
__ac_zsub(double _Complex a, double _Complex b)
{
    ac_zu           x, y;

    x.z = a;
    y.z = b;
    x.p[0] -= y.p[0];
    x.p[1] -= y.p[1];
    return x.z;
}

double _Complex
__ac_zmul(double _Complex a, double _Complex b)
{
    ac_zu           x, y, r;

    x.z = a;
    y.z = b;
    r.p[0] = x.p[0] * y.p[0] - x.p[1] * y.p[1];
    r.p[1] = x.p[0] * y.p[1] + x.p[1] * y.p[0];
    return r.z;
}

double _Complex
__ac_zdiv(double _Complex a, double _Complex b)
{
    ac_zu           x, y, r;
    double          q, d;

    x.z = a;
    y.z = b;
    if ((y.p[0] < 0.0 ? -y.p[0] : y.p[0]) >= (y.p[1] < 0.0 ? -y.p[1] : y.p[1])) {
        if (y.p[0] == 0.0 && y.p[1] == 0.0) {   /* x / 0 */
            r.p[0] = x.p[0] / y.p[0];
            r.p[1] = x.p[1] / y.p[0];
            return r.z;
        }
        q = y.p[1] / y.p[0];
        d = y.p[0] + y.p[1] * q;
        r.p[0] = (x.p[0] + x.p[1] * q) / d;
        r.p[1] = (x.p[1] - x.p[0] * q) / d;
    } else {
        q = y.p[0] / y.p[1];
        d = y.p[0] * q + y.p[1];
        r.p[0] = (x.p[0] * q + x.p[1]) / d;
        r.p[1] = (x.p[1] * q - x.p[0]) / d;
    }
    return r.z;
}

double _Complex
__ac_zneg(double _Complex a)
{
    ac_zu           x;

    x.z = a;
    x.p[0] = -x.p[0];
    x.p[1] = -x.p[1];
    return x.z;
}

int
__ac_zeq(double _Complex a, double _Complex b)
{
    ac_zu           x, y;

    x.z = a;
    y.z = b;
    return x.p[0] == y.p[0] && x.p[1] == y.p[1];
}

int
__ac_ztest(double _Complex a)
{
    ac_zu           x;

    x.z = a;
    return x.p[0] != 0.0 || x.p[1] != 0.0;
}

double
__ac_zre(double _Complex a)
{
    ac_zu           x;

    x.z = a;
    return x.p[0];
}

double
__ac_zim(double _Complex a)
{
    ac_zu           x;

    x.z = a;
    return x.p[1];
}

double _Complex
__ac_ftoz(float _Complex a)
{
    ac_fu           f;
    ac_zu           r;

    f.z = a;
    r.p[0] = f.p[0];
    r.p[1] = f.p[1];
    return r.z;
}

float _Complex
__ac_ztof(double _Complex a)
{
    ac_zu           x;
    ac_fu           f;

    x.z = a;
    f.p[0] = (float) x.p[0];
    f.p[1] = (float) x.p[1];
    return f.z;
}
