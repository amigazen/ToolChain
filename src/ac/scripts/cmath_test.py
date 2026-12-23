#!/usr/bin/env python3
"""
<complex.h> on m68krun: AC's _Complex support plus ma.lib's complex
functions, checked against Python's cmath.

Each function runs on a set of points in all four quadrants, near the
axes and near the branch points.  A result passes when both parts are
within TOL of cmath's answer, relative to the larger part (|re|, |im|)
of that answer; float forms use FTOL.

    python3 scripts/cmath_test.py [--cpu 68020] [-v]
Needs `make dist` (AC:lib with ma.lib and ac_ieee.lib).
"""
import argparse
import cmath
import math
import os
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from malib_test import build_and_run  # noqa: E402

TOL = 1e-13
FTOL = 2e-6

PTS = [complex(a, b) for a, b in [
    (0.5, 0.25), (-0.5, 0.25), (-0.5, -0.25), (0.5, -0.25),
    (2.0, 3.0), (-3.0, 1.5), (1e-5, 2e-5), (0.0, 1.5), (1.5, 0.0),
    (-1.5, 0.0), (0.0, -0.75), (10.0, -4.0), (1.0, 1e-8), (0.999, 0.001),
    (-7.0, 0.3), (0.3, 7.0)]]

FUNCS = {
    "csqrt": cmath.sqrt, "cexp": cmath.exp, "clog": cmath.log,
    "csin": cmath.sin, "ccos": cmath.cos, "ctan": cmath.tan,
    "csinh": cmath.sinh, "ccosh": cmath.cosh, "ctanh": cmath.tanh,
    "casin": cmath.asin, "cacos": cmath.acos, "catan": cmath.atan,
    "casinh": cmath.asinh, "cacosh": cmath.acosh, "catanh": cmath.atanh,
    "conj": lambda z: z.conjugate(), "cproj": lambda z: z,
}
REAL = {"cabs": abs, "carg": cmath.phase}
CPOW = [(complex(2, 1), complex(0.5, -0.25)), (complex(-1, 0.5), complex(2, 0)),
        (complex(0.25, 3), complex(-1.5, 0.5)), (complex(0, 0), complex(2, 0))]


def bits(v):
    return "0x%08lxUL, 0x%08lxUL" % struct.unpack(">II", struct.pack(">d", v))


def source():
    out = ['#include <stdio.h>', '#include <complex.h>', '#include <math.h>',
           'typedef union { unsigned long w[2]; double d; } U;',
           'static void P(double _Complex z) { U a, b;'
           ' a.d = creal(z); b.d = cimag(z);'
           ' printf("%08lx%08lx %08lx%08lx\\n", a.w[0], a.w[1], b.w[0], b.w[1]); }',
           'static void PF(float _Complex z) { P(z); }',
           'typedef double _Complex (*ZF)(double _Complex);',
           'typedef float _Complex (*FF)(float _Complex);',
           'typedef double (*RF)(double _Complex);']
    out.append('static U pts[] = {')
    for p in PTS:
        out.append('{{%s}}, {{%s}},' % (bits(p.real), bits(p.imag)))
    out.append('};')
    out.append('static struct { char *n; ZF f; FF ff; } zt[] = {')
    for n in FUNCS:
        out.append('{"%s", %s, %sf},' % (n, n, n))
    out.append('};')
    out.append('static struct { char *n; RF f; } rt[] = {')
    for n in REAL:
        out.append('{"%s", %s},' % (n, n))
    out.append('};')
    out += ['int main(void) {', 'double _Complex z, w; int i, k;',
            'for (k = 0; k < sizeof zt / sizeof zt[0]; k++) {',
            ' printf("@%s\\n", zt[k].n);',
            ' for (i = 0; i < %d; i++) P(zt[k].f(CMPLX(pts[2*i].d, pts[2*i+1].d)));' % len(PTS),
            ' printf("@%sf\\n", zt[k].n);',
            ' for (i = 0; i < %d; i++) { z = CMPLX(pts[2*i].d, pts[2*i+1].d);'
            ' PF(zt[k].ff((float _Complex) z)); }' % len(PTS),
            '}',
            'for (k = 0; k < sizeof rt / sizeof rt[0]; k++) {',
            ' printf("@%s\\n", rt[k].n);',
            ' for (i = 0; i < %d; i++) P(CMPLX(rt[k].f(CMPLX(pts[2*i].d, pts[2*i+1].d)), 0.0));' % len(PTS),
            '}']
    out.append('printf("@cpow\\n");')
    for a, b in CPOW:
        out.append('z = CMPLX(%r, %r); w = CMPLX(%r, %r); P(cpow(z, w));'
                   % (a.real, a.imag, b.real, b.imag))
    # language checks: arithmetic, ?:, compound assignment, compares
    out += ['printf("@lang\\n");',
            'z = CMPLX(1.5, -2.0); w = 3.0 - 0.5 * I;',
            'P(z + w); P(z - w); P(z * w); P(z / w); P(-z);',
            'P(creal(z) > 0 ? z : w);',
            'P(creal(z) < 0 ? z : -w);',
            'z += w; P(z); z *= 2; P(z); z /= w; P(z);',
            'P(CMPLX((double) (z == z), (double) (z != w)));',
            '{ float _Complex f = CMPLXF(0.5f, 2.0f); f *= f; PF(f); }',
            'return 0; }']
    return "\n".join(out) + "\n"


def lang_ref():
    z, w = complex(1.5, -2.0), complex(3.0, -0.5)
    r = [z + w, z - w, z * w, z / w, -z, z, -w]
    z += w
    r.append(z)
    z *= 2
    r.append(z)
    z /= w
    r.append(z)
    r.append(complex(1, 1))
    r.append(complex(0.5, 2.0) ** 2)
    return r


def dec(word):
    return struct.unpack(">d", bytes.fromhex(word))[0]


def close(got, want, tol):
    scale = max(abs(want.real), abs(want.imag), 1e-300)
    return (abs(got.real - want.real) <= tol * scale
            and abs(got.imag - want.imag) <= tol * scale)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cpu", default="68020")
    ap.add_argument("-v", action="store_true")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as work:
        out = build_and_run(source(), work, a.cpu)
    sec, cur = {}, None
    for line in out.splitlines():
        if line.startswith("@"):
            cur = line[1:]
            sec[cur] = []
        elif cur and line.strip():
            re_, im_ = line.split()
            sec[cur].append(complex(dec(re_), dec(im_)))
    plan = []
    for n, f in FUNCS.items():
        plan.append((n, [f(p) for p in PTS], TOL))
        plan.append((n + "f", [f(complex(struct.unpack("f", struct.pack("f", p.real))[0],
                                         struct.unpack("f", struct.pack("f", p.imag))[0]))
                               for p in PTS], FTOL))
    for n, f in REAL.items():
        plan.append((n, [complex(f(p), 0) for p in PTS], TOL))
    plan.append(("cpow", [complex(0, 0) if a_ == 0 else a_ ** b for a_, b in CPOW], 1e-12))
    plan.append(("lang", lang_ref(), 1e-6))
    failed = 0
    for n, want, tol in plan:
        got = sec.get(n, [])
        bad = [(i, g, w) for i, (g, w) in enumerate(zip(got, want))
               if not close(g, w, tol)]
        if len(got) != len(want):
            bad.append((len(got), "count", len(want)))
        print("%-8s %3d  %s" % (n, len(want), "ok" if not bad else "FAIL"))
        for i, g, w in bad[:50 if a.v else 4]:
            print("    #%s got %r want %r" % (i, g, w))
        failed += bool(bad)
    print("%d failing" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
