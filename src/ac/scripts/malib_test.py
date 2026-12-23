#!/usr/bin/env python3
"""
<math.h> accuracy on m68krun: AC:lib/ma.lib plus crt/ac_ieee.lib
(make test-malib).

One C program calls every function under test on a set of inputs (edge
cases and seeded random values in each function's domain).  Inputs and
results cross as IEEE bit patterns, so neither AC's float literals nor
printf's formatting blur them.  The results are compared with Python's
math module (decimal/fractions where math has no function), and the
worst error in ULPs is reported per function.

A function fails when it is off by more than its tolerance (0 for the
exact ones: rounding, min/max, copysign, ...) or gets a special value
wrong (NaN, infinity, the sign of zero).

  python3 scripts/malib_test.py [--cpu 68000|68020] [--keep] [-v] [name ...]
"""
import argparse
import decimal
import fractions
import math
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AC = os.path.join(ROOT, "AC")
TOOLS = os.path.join(ROOT, "build", "host-tools")
DIST = os.path.join(ROOT, "build", "dist", "AC")
INC = os.path.join(ROOT, "src", "include")

INF = math.inf
NAN = math.nan
DMAX = 1.7976931348623157e308
DMIN = 2.2250738585072014e-308
FMAX = 3.4028234663852886e38

# ------------------------------------------------------------ references

decimal.getcontext().prec = 60


def dec_to_float(v):
    return float(v)


def r_cbrt(x):
    if x == 0 or math.isinf(x) or math.isnan(x):
        return x
    v = decimal.Decimal(abs(x)) ** (decimal.Decimal(1) / 3)
    return math.copysign(dec_to_float(v), x)


def r_exp2(x):
    if math.isnan(x):
        return x
    if x > 1024:
        return INF
    if x < -1080:
        return 0.0
    return dec_to_float(decimal.Decimal(2) ** decimal.Decimal(x))


def r_fma(x, y, z):
    if any(math.isnan(v) or math.isinf(v) for v in (x, y, z)):
        return x * y + z
    v = fractions.Fraction(x) * fractions.Fraction(y) + fractions.Fraction(z)
    try:
        r = float(v)
    except OverflowError:
        return INF if v > 0 else -INF
    if r == 0 and v == 0:
        # exact zero: sign by IEEE rules for x*y + z
        p = math.copysign(1.0, x) * math.copysign(1.0, y)
        return 0.0 if (p > 0 or math.copysign(1.0, z) > 0) else -0.0
    return r


def keep_sign0(r, x):
    return math.copysign(r, x) if r == 0 else r


def r_trunc(x):
    if math.isnan(x) or math.isinf(x):
        return x
    return keep_sign0(float(math.trunc(x)), x)


def r_round(x):
    if math.isnan(x) or math.isinf(x):
        return x
    f = fractions.Fraction(x)
    a = abs(f)
    n = math.floor(a)
    if a - n >= fractions.Fraction(1, 2):
        n += 1
    return keep_sign0(math.copysign(float(n), x), x)


def r_rint(x):
    if math.isnan(x) or math.isinf(x):
        return x
    return keep_sign0(float(round(x)), x)


def r_logb(x):
    if math.isnan(x):
        return x
    if math.isinf(x):
        return INF
    if x == 0:
        return -INF
    return float(math.frexp(x)[1] - 1)


def r_ilogb(x):
    if x == 0:
        return -2147483647      # FP_ILOGB0 (fdlibm: -INT_MAX)
    if math.isnan(x) or math.isinf(x):
        return 2147483647       # FP_ILOGBNAN, INT_MAX

    return math.frexp(x)[1] - 1


def r_lround(x):
    r = r_round(x)
    if math.isnan(r) or math.isinf(r) or not -2**31 <= r < 2**31:
        return None             # unspecified
    return int(r)


def r_lrint(x):
    r = r_rint(x)
    if math.isnan(r) or math.isinf(r) or not -2**31 <= r < 2**31:
        return None
    return int(r)


def r_llround(x):
    r = r_round(x)
    if math.isnan(r) or math.isinf(r) or not -2**63 <= r < 2**63:
        return None
    return int(r)


def r_llrint(x):
    r = r_rint(x)
    if math.isnan(r) or math.isinf(r) or not -2**63 <= r < 2**63:
        return None
    return int(r)


def r_fmax(x, y):
    if math.isnan(x):
        return y
    if math.isnan(y):
        return x
    return max(x, y)


def r_fmin(x, y):
    if math.isnan(x):
        return y
    if math.isnan(y):
        return x
    return min(x, y)


def r_fdim(x, y):
    if math.isnan(x) or math.isnan(y):
        return NAN
    return x - y if x > y else 0.0


# ln Gamma in Decimal: shift the argument past 40 with the recurrence,
# then Stirling's series with Bernoulli numbers (error far below 1e-40).
# Python's math.lgamma is several ulps out near its minimum.
def _bernoulli(n):
    a = [fractions.Fraction(0)] * (n + 1)
    b = []
    for m in range(n + 1):
        a[m] = fractions.Fraction(1, m + 1)
        for j in range(m, 0, -1):
            a[j - 1] = j * (a[j - 1] - a[j])
        b.append(a[0])
    return b


_B = _bernoulli(40)
_D = decimal.Decimal


def _dec_pi():
    decimal.getcontext().prec += 5
    # Machin: pi = 16 atan(1/5) - 4 atan(1/239)
    def atan_inv(n):
        x = _D(1) / n
        x2 = x * x
        s = t = x
        k = 1
        while True:
            t = -t * x2
            term = t / (2 * k + 1)
            if abs(term) < _D(10) ** -(decimal.getcontext().prec + 2):
                break
            s += term
            k += 1
        return s
    v = 16 * atan_inv(5) - 4 * atan_inv(239)
    decimal.getcontext().prec -= 5
    return +v


_PI = _dec_pi()


def _dec_sin(x):
    """sin of a Decimal, by its Taylor series after reduction."""
    x = x % (2 * _PI)
    s = t = x
    k = 1
    while True:
        t = -t * x * x / ((2 * k) * (2 * k + 1))
        if abs(t) < _D(10) ** -(decimal.getcontext().prec + 2):
            break
        s += t
        k += 1
    return s


def lgamma_dec(x):
    """(ln |Gamma(x)|, sign) for finite x not a pole, as Decimal."""
    z = _D(x)
    if z < _D("0.5"):
        # reflection: Gamma(x) Gamma(1-x) = pi / sin(pi x)
        s = _dec_sin(_PI * z)
        lg, sg = lgamma_dec(1 - z)
        return (_PI / abs(s)).ln() - lg, (1 if s > 0 else -1) * sg
    shift = _D(0)
    while z < 40:
        shift += z.ln()
        z += 1
    r = (z - _D("0.5")) * z.ln() - z + (2 * _PI).ln() / 2
    zp = z
    for k in range(1, 20):
        b = _B[2 * k]
        r += _D(b.numerator) / _D(b.denominator) / (2 * k * (2 * k - 1) * zp)
        zp *= z * z
    return r - shift, 1


def r_lgamma(x):
    if math.isnan(x):
        return x
    if math.isinf(x):
        return INF
    if x <= 0 and x == math.floor(x):
        return INF              # pole
    if abs(x) > 1e300:
        return INF
    if x == 1 or x == 2:
        return 0.0
    return float(lgamma_dec(x)[0])


def r_tgamma(x):
    if math.isnan(x) or x == INF:
        return x
    if x == -INF:
        return NAN
    if x == 0:
        return math.copysign(INF, x)
    if x < 0 and x == math.floor(x):
        return NAN
    if x > 171.7:
        return INF
    if x < -200:
        return 0.0 if math.floor(x) % 2 == 0 else -0.0
    lg, sg = lgamma_dec(x)
    try:
        return sg * float(lg.exp())
    except OverflowError:
        return sg * INF


def r_frexp_m(x):
    if math.isnan(x) or math.isinf(x) or x == 0:
        return x
    return math.frexp(x)[0]


def r_modf_f(x):
    if math.isinf(x):
        return math.copysign(0.0, x)
    if math.isnan(x):
        return x
    return keep_sign0(x - math.trunc(x), x)


def r_remainder(x, y):
    if math.isnan(x) or math.isnan(y) or math.isinf(x) or y == 0:
        return NAN
    if math.isinf(y):
        return x
    return math.remainder(x, y)


def r_fmod(x, y):
    if math.isnan(x) or math.isnan(y) or math.isinf(x) or y == 0:
        return NAN
    if math.isinf(y):
        return x
    return math.fmod(x, y)


def r_pow(x, y):
    try:
        return math.pow(x, y)
    except OverflowError:
        return INF if x > 0 or float(y).is_integer() and int(y) % 2 == 0 else -INF
    except ValueError:
        if x == 0 and y < 0:     # pole
            return math.copysign(INF, x) if float(y).is_integer() and int(y) % 2 else INF
        return NAN


def pyfn(f, pole=None, odd=False):
    """Wrap a math function: ValueError -> NaN (or pole()), OverflowError
    -> inf, with the argument's sign for an odd function (sinh)."""
    def g(*a):
        try:
            return f(*a)
        except ValueError:
            return NAN if pole is None else pole(*a)
        except OverflowError:
            return math.copysign(INF, a[0]) if odd else INF
    return g


def r_scalbn(x, n):
    try:
        return math.ldexp(x, n)
    except OverflowError:
        return math.copysign(INF, x)


# ------------------------------------------------------------ inputs

EDGE = [0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 2.0, -2.0, 1.5, -1.5, 2.5, -2.5,
        3.5, 0.49999999999999994, 4503599627370497.0, 9.0e15 + 1, 1e300,
        -1e300, DMAX, DMIN, 5e-324, 1e-310, INF, -INF, NAN, 0.1, 10.0,
        100.0, 1e-8, -1e-8, 709.0, 710.0, -745.0, 3.0e9, -3.0e9]


def rnd(rng, lo, hi, n):
    return [rng.uniform(lo, hi) for _ in range(n)]


def logrnd(rng, lo, hi, n, sign=True):
    out = []
    for _ in range(n):
        v = 10 ** rng.uniform(lo, hi)
        if sign and rng.random() < 0.5:
            v = -v
        out.append(v)
    return out


def dom_default(rng):
    return EDGE + rnd(rng, -10, 10, 16) + logrnd(rng, -12, 12, 16)


def dom_pos(rng):
    return EDGE + rnd(rng, 0, 10, 12) + logrnd(rng, -12, 12, 16, sign=False)


def dom_unit(rng):
    return EDGE + rnd(rng, -1, 1, 24)


def dom_acosh(rng):
    return EDGE + rnd(rng, 1, 3, 12) + logrnd(rng, 0, 12, 16, sign=False)


def dom_gamma(rng):
    return EDGE + rnd(rng, -20, 30, 24) + rnd(rng, 0, 172, 8) + [-0.5, -1.5, 1e-5]


def dom_int(rng):
    return EDGE + [x + d for x in rnd(rng, -1e6, 1e6, 10) for d in (0.0, 0.5)] \
        + [float(rng.randint(-2**40, 2**40)) + 0.5 for _ in range(6)] \
        + [2.0**62 + 2048, -2.0**63, 2.0**63, 2.0**31 - 0.5, -2.0**31]


def pairs(rng, n=40, dom=dom_default):
    xs = dom(rng)
    ys = dom(rng)
    out = [(x, y) for x, y in zip(EDGE, reversed(EDGE))]
    for _ in range(n):
        out.append((rng.choice(xs), rng.choice(ys)))
    return out


# name: (C kind, reference, domain, ulp tolerance)
#   kinds: d_d  double f(double)       dd_d  double f(double, double)
#          d_i  int f(double)          d_l   long f(double)
#          d_ll long long f(double)    ddd_d double f(double, double, double)
#          di_d double f(double, int)  frexp/modf: the double part
#          f_f  float f(float)
TESTS = {
    # ma.lib
    "acosh": ("d_d", pyfn(math.acosh), dom_acosh, 2),
    "asinh": ("d_d", pyfn(math.asinh), dom_default, 2),
    "atanh": ("d_d", pyfn(math.atanh, lambda x: math.copysign(INF, x) if abs(x) == 1 else NAN), dom_unit, 2),
    "cbrt": ("d_d", r_cbrt, dom_default, 2),
    "erf": ("d_d", pyfn(math.erf), dom_default, 2),
    "erfc": ("d_d", pyfn(math.erfc), dom_default, 4),
    "exp2": ("d_d", r_exp2, dom_default, 2),
    "expm1": ("d_d", pyfn(math.expm1), dom_default, 2),
    "log1p": ("d_d", pyfn(math.log1p, lambda x: -INF if x == -1 else NAN), dom_pos, 2),
    "log2": ("d_d", pyfn(math.log2, lambda x: -INF if x == 0 else NAN), dom_pos, 2),
    "logb": ("d_d", r_logb, dom_default, 0),
    "ilogb": ("d_i", r_ilogb, dom_default, 0),
    "lgamma": ("d_d", r_lgamma, dom_gamma, 4),
    "tgamma": ("d_d", r_tgamma, dom_gamma, 8),
    "trunc": ("d_d", r_trunc, dom_int, 0),
    "round": ("d_d", r_round, dom_int, 0),
    "rint": ("d_d", r_rint, dom_int, 0),
    "nearbyint": ("d_d", r_rint, dom_int, 0),
    "lround": ("d_l", r_lround, dom_int, 0),
    "lrint": ("d_l", r_lrint, dom_int, 0),
    "llround": ("d_ll", r_llround, dom_int, 0),
    "llrint": ("d_ll", r_llrint, dom_int, 0),
    "hypot": ("dd_d", pyfn(math.hypot), None, 1),
    "copysign": ("dd_d", math.copysign, None, 0),
    "fmax": ("dd_d", r_fmax, None, 0),
    "fmin": ("dd_d", r_fmin, None, 0),
    "fdim": ("dd_d", r_fdim, None, 0),
    "nextafter": ("dd_d", math.nextafter, None, 0),
    "remainder": ("dd_d", r_remainder, None, 0),
    "fma": ("ddd_d", r_fma, None, 0),
    "scalbn": ("di_d", r_scalbn, None, 0),
    # crt/ac_ieee.lib (mathieee libraries and ac_ieeec.c)
    "sin": ("d_d", pyfn(math.sin), dom_default, 2),
    "cos": ("d_d", pyfn(math.cos), dom_default, 2),
    "tan": ("d_d", pyfn(math.tan), dom_default, 2),
    "asin": ("d_d", pyfn(math.asin), dom_unit, 2),
    "acos": ("d_d", pyfn(math.acos), dom_unit, 2),
    "atan": ("d_d", pyfn(math.atan), dom_default, 2),
    "sinh": ("d_d", pyfn(math.sinh, odd=True), dom_default, 2),
    "cosh": ("d_d", pyfn(math.cosh), dom_default, 2),
    "tanh": ("d_d", pyfn(math.tanh), dom_default, 2),
    "exp": ("d_d", pyfn(math.exp), dom_default, 2),
    "log": ("d_d", pyfn(math.log, lambda x: -INF if x == 0 else NAN), dom_pos, 2),
    "log10": ("d_d", pyfn(math.log10, lambda x: -INF if x == 0 else NAN), dom_pos, 2),
    "sqrt": ("d_d", pyfn(math.sqrt), dom_pos, 0),
    "floor": ("d_d", lambda x: x if math.isnan(x) or math.isinf(x) else keep_sign0(float(math.floor(x)), x), dom_int, 0),
    "ceil": ("d_d", lambda x: x if math.isnan(x) or math.isinf(x) else keep_sign0(float(math.ceil(x)), x), dom_int, 0),
    "atan2": ("dd_d", pyfn(math.atan2), None, 2),
    "pow": ("dd_d", r_pow, None, 2),
    "fmod": ("dd_d", r_fmod, None, 0),
    "frexp": ("frexp", r_frexp_m, dom_default, 0),
    "modf": ("modf", r_modf_f, dom_int, 0),
    "ldexp": ("di_d", r_scalbn, None, 0),
    # float forms (wrappers or ma.lib's own)
    "sinf": ("f_f", pyfn(math.sin), dom_default, 1),
    "expf": ("f_f", pyfn(math.exp), dom_default, 1),
    "logf": ("f_f", pyfn(math.log, lambda x: -INF if x == 0 else NAN), dom_pos, 1),
    "sqrtf": ("f_f", pyfn(math.sqrt), dom_pos, 0),
    "acoshf": ("f_f", pyfn(math.acosh), dom_acosh, 2),
    "asinhf": ("f_f", pyfn(math.asinh), dom_default, 2),
    "atanhf": ("f_f", pyfn(math.atanh, lambda x: math.copysign(INF, x) if abs(x) == 1 else NAN), dom_unit, 2),
    "log1pf": ("f_f", pyfn(math.log1p, lambda x: -INF if x == -1 else NAN), dom_pos, 2),
    "log2f": ("f_f", pyfn(math.log2, lambda x: -INF if x == 0 else NAN), dom_pos, 2),
    "exp2f": ("f_f", r_exp2, dom_default, 2),
    "cbrtf": ("f_f", r_cbrt, dom_default, 1),
    "truncf": ("f_f", r_trunc, dom_int, 0),
    "roundf": ("f_f", r_round, dom_int, 0),
}

# ------------------------------------------------------------ bits


def dbits(x):
    return struct.unpack(">Q", struct.pack(">d", x))[0]


def bdouble(b):
    return struct.unpack(">d", struct.pack(">Q", b))[0]


def to_f32(x):
    try:
        return struct.unpack(">f", struct.pack(">f", x))[0]
    except OverflowError:
        return math.copysign(INF, x)


def fbits(x):
    return struct.unpack(">I", struct.pack(">f", to_f32(x)))[0]


def bfloat(b):
    return struct.unpack(">f", struct.pack(">I", b))[0]


def ordered(b, width):
    """Bit pattern -> integer whose order is the float order."""
    sign = 1 << (width - 1)
    return -(b & (sign - 1)) if b & sign else b


def ulps(got, want, width):
    """ULP distance, or None when the special values disagree."""
    if math.isnan(want) or math.isnan(got):
        return 0 if math.isnan(want) and math.isnan(got) else None
    if math.isinf(want) or math.isinf(got):
        return 0 if got == want else None
    if want == 0 and got == 0:
        return 0 if math.copysign(1, want) == math.copysign(1, got) else None
    if width == 64:
        return abs(ordered(dbits(got), 64) - ordered(dbits(want), 64))
    return abs(ordered(fbits(got), 32) - ordered(fbits(want), 32))


# ------------------------------------------------------------ program


def c_words(xs):
    out = []
    for x in xs:
        b = dbits(x)
        out.append("0x%08XUL,0x%08XUL" % (b >> 32, b & 0xFFFFFFFF))
    return ",\n".join(out)


def gen_program(names, rng):
    """C source plus, per test, the input list in output order."""
    body = []
    data = []
    plan = []
    for n in names:
        kind, ref, dom, tol = TESTS[n]
        if kind in ("dd_d",):
            ins = pairs(rng)
            flat = [v for p in ins for v in p]
        elif kind == "ddd_d":
            ins = [(x, y, z) for (x, y), z in zip(pairs(rng, 40), dom_default(rng) * 3)]
            flat = [v for p in ins for v in p]
        elif kind == "di_d":
            xs = dom_default(rng)
            ins = [(rng.choice(xs), rng.choice([0, 1, -1, 5, -5, 52, -52, 1023, -1022,
                                                -1074, 1100, -1100, rng.randint(-60, 60)]))
                   for _ in range(60)]
            flat = [p[0] for p in ins]
        else:
            ins = dom(rng)
            flat = ins
        plan.append((n, kind, ins))
        arr = "in_%s" % n
        data.append("static unsigned long %s[] = {\n%s};" % (arr, c_words(flat)))
        cnt = len(ins)
        if kind == "d_d":
            call = "outd(%s(A(%s, i)));" % (n, arr)
        elif kind == "f_f":
            call = "outf(%s((float) A(%s, i)));" % (n, arr)
        elif kind == "d_i":
            call = "printf(\"%%ld\\n\", (long) %s(A(%s, i)));" % (n, arr)
        elif kind == "d_l":
            call = "printf(\"%%ld\\n\", (long) %s(A(%s, i)));" % (n, arr)
        elif kind == "d_ll":
            call = "outll(%s(A(%s, i)));" % (n, arr)
        elif kind == "dd_d":
            call = "outd(%s(A(%s, 2 * i), A(%s, 2 * i + 1)));" % (n, arr, arr)
        elif kind == "ddd_d":
            call = "outd(%s(A(%s, 3 * i), A(%s, 3 * i + 1), A(%s, 3 * i + 2)));" % (n, arr, arr, arr)
        elif kind == "di_d":
            ints = ",".join(str(p[1]) for p in ins)
            data.append("static int n_%s[] = {%s};" % (n, ints))
            call = "outd(%s(A(%s, i), n_%s[i]));" % (n, arr, n)
        elif kind == "frexp":
            call = "{ int e; outd(frexp(A(%s, i), &e)); }" % arr
        elif kind == "modf":
            call = "{ double ip; outd(modf(A(%s, i), &ip)); }" % arr
        body.append("    printf(\"@%s\\n\");\n    for (i = 0; i < %d; i++)\n        %s"
                    % (n, cnt, call))
    src = """#include <stdio.h>
#include <math.h>

typedef union { double d; unsigned long w[2]; } DB;
typedef union { float f; unsigned long w; } FB;

static double A(const unsigned long *a, int i)
{
    DB u;

    u.w[0] = a[2 * i];
    u.w[1] = a[2 * i + 1];
    return u.d;
}

static void outd(double r)
{
    DB u;

    u.d = r;
    printf("%%08lX%%08lX\\n", u.w[0], u.w[1]);
}

static void outf(float r)
{
    FB u;

    u.f = r;
    printf("%%08lX\\n", u.w);
}

static void outll(long long v)
{
    printf("%%08lX%%08lX\\n", (unsigned long) (v >> 32), (unsigned long) v);
}

%s

int main(void)
{
    int i;

%s
    return 0;
}
""" % ("\n".join(data), "\n".join(body))
    return src, plan


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True,
                          errors="backslashreplace", **kw)


def build_and_run(src, work, cpu):
    with open(os.path.join(work, "m.c"), "w") as f:
        f.write(src)
    env = dict(os.environ, AC_LIBDIR=os.path.join(DIST, "lib") + "/")
    r = run([AC, "-q", "LINK", "-cpu=%s" % cpu, "-I" + INC, "-o", "m", "m.c"],
            cwd=work, env=env)
    if r.returncode != 0 or not os.path.exists(os.path.join(work, "m")):
        sys.exit("build failed:\n" + r.stdout + r.stderr)
    r = run([os.path.join(TOOLS, "m68krun"), "-c", str(cpu), "m"],
            input="run\nquit\n", cwd=work)
    m = re.search(r"^exit rc=(-?\d+) cycles=(\d+)", r.stdout, re.M)
    if m is None:
        sys.exit("program did not finish:\n" + r.stdout[-2000:] + r.stderr)
    return r.stdout[:m.start()]


def check(plan, out, verbose):
    sections = {}
    cur = None
    for line in out.splitlines():
        if line.startswith("@"):
            cur = line[1:]
            sections[cur] = []
        elif cur is not None:
            sections[cur].append(line.strip())
    failed = []
    print("%-11s %5s %8s %4s  %s" % ("function", "tests", "max ulp", "tol", "result"))
    for n, kind, ins in plan:
        ref, tol = TESTS[n][1], TESTS[n][3]
        got = sections.get(n, [])
        worst = 0
        bad = []
        for i, x in enumerate(ins):
            if i >= len(got):
                bad.append((x, "missing", None))
                continue
            g = got[i]
            if kind in ("d_i", "d_l", "d_ll"):
                want = ref(x)
                if kind == "d_ll":
                    v = int(g, 16)
                    v = v - (1 << 64) if v >> 63 else v
                else:
                    v = int(g)
                if want is not None and v != want:
                    bad.append((x, v, want))
                continue
            args = x if isinstance(x, tuple) else (x,)
            if kind == "f_f":
                fx = to_f32(args[0])
                want = to_f32(ref(fx))
                gv = bfloat(int(g, 16))
                d = ulps(gv, want, 32)
            else:
                want = ref(*args)
                gv = bdouble(int(g, 16))
                d = ulps(gv, want, 64)
            if (d is not None and d > tol and n == "lgamma" and args[0] < 0
                    and abs(gv - want) <= tol * math.ulp(max(abs(want), 1.0))):
                d = tol         # x < 0: fdlibm subtracts log terms near 1
            if d is None or d > tol:
                bad.append((x, gv, want))
            if d is not None:
                worst = max(worst, d)
        status = "ok" if not bad else "FAIL %d/%d" % (len(bad), len(ins))
        print("%-11s %5d %8d %4d  %s" % (n, len(ins), worst, tol, status))
        if bad:
            failed.append(n)
            for x, gv, want in bad[:verbose and 50 or 4]:
                print("      %-28r got %-24r want %r" % (x, gv, want))
    return failed


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--cpu", default="68020")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--keep", action="store_true", help="keep the work directory")
    ap.add_argument("-v", action="store_true", help="list every failing input")
    ap.add_argument("names", nargs="*")
    a = ap.parse_args()
    names = a.names or list(TESTS)
    for n in names:
        if n not in TESTS:
            sys.exit("unknown function %s" % n)
    if not os.path.exists(os.path.join(DIST, "lib", "ma.lib")):
        sys.exit("no %s: run make dist" % os.path.join(DIST, "lib", "ma.lib"))
    rng = random.Random(a.seed)
    src, plan = gen_program(names, rng)
    work = tempfile.mkdtemp(prefix="malib_")
    try:
        out = build_and_run(src, work, a.cpu)
        failed = check(plan, out, a.v)
    finally:
        if a.keep:
            print("work directory:", work)
        else:
            shutil.rmtree(work)
    if failed:
        print("--- ma.lib: %d of %d functions FAIL (%s) ---"
              % (len(failed), len(names), " ".join(failed)))
        sys.exit(1)
    print("--- ma.lib: %d functions OK (cpu %s) ---" % (len(names), a.cpu))


if __name__ == "__main__":
    main()
