#!/usr/bin/env python3
"""Random mixed int / float / double expressions, AC against the host cc.

Run from github/TCC/src/ac:
  python3 scripts/fuzz_float.py [--seed N] [--count N] [--cpu 68020] [--keep DIR]

Results are compared bit for bit, so the host build must not fuse or
widen (-ffp-contract=off, no x87).  Library calls are kept to those that
are exact (sqrtf, fabsf, floorf): others differ in the last digit.
"""
import argparse, os, random, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, 'build', 'dist', 'AC', 'lib')
TOOLS = os.path.join(ROOT, 'build', 'host-tools')
VARS = {'i': 'int', 'n': 'int', 'u': 'unsigned', 's': 'short', 'c': 'unsigned char',
        'f': 'float', 'g': 'float', 'd': 'double'}
FLT = ['f', 'g', 'p->x', 'p->a[n & 3]', 'q[1]', 'lf']
DBL = ['d', 'p->d', 'ld']
INT = ['i', 'n', 's', 'c', 'u', 'p->k', 'p->h', 'p->b', 'li']
FC = ['0.5f', '1.75f', '120.0f', '0.1f', '3.0f', '1e-3f']
DC = ['0.5', '1.75', '0.1', '3.0', '1.15']
IC = ['1', '2', '7', '16', '100']


def num(r, d):
    """a floating or integer expression of small magnitude"""
    k = r.random()
    if d <= 0 or k < .12:
        return r.choice(r.choice([FLT, FLT, FLT, DBL, INT, INT, FC, DC, IC]))
    a, b = num(r, d - 1), num(r, d - 1)
    if k < .30: return '(%s + %s)' % (a, b)
    if k < .44: return '(%s - %s)' % (a, b)
    if k < .62: return '(%s * %s)' % (a, b)
    if k < .72: return '(%s / NZ(%s))' % (a, b)
    if k < .77: return '(%s < %s ? %s : %s)' % (a, b, num(r, d - 2), num(r, d - 2))
    if k < .81: return 'FFMAX(%s, %s)' % (a, b)
    if k < .85: return 'clipf(%s, -50.0f, %s)' % (a, r.choice(['50', '9.5f', '120.0']))
    if k < .88: return 'sqrtf(fabsf(%s))' % a
    if k < .90: return 'fabsf(%s)' % a
    if k < .93: return '(float) (%s)' % a
    if k < .95: return '(int) CL(%s)' % a
    if k < .97: return 'idf(%s, %s)' % (a, b)
    return '-(%s)' % a


def func(r, k):
    o = ['static void t%d(struct s *p, float *q, int i, int n, unsigned u, short s,'
         ' unsigned char c, float f, float g, double d)\n{' % k,
         '    float lf = %s; double ld = %s; int li = (int) CL(%s);'
         % (r.choice(['f', 'g', 'i', 'd']), r.choice(['d', 'f', 'u']), r.choice(['g', 'd']))]
    for _ in range(r.randint(3, 7)):
        x = num(r, r.randint(1, 4)); m = r.random()
        if m < .30: o.append('    %s = LIM(%s);' % (r.choice(FLT + DBL), x))
        elif m < .55: o.append('    %s %s= LIM(%s);' % (r.choice(FLT + DBL), r.choice('+-*'), x))
        elif m < .65: o.append('    li = (int) CL(%s);' % x)
        elif m < .72: o.append('    li %s= CL(%s); li &= 63;' % (r.choice('+-'), x))
        elif m < .84: o.append('    if (%s %s %s) lf = LIM(%s); else ld += LIM(%s);' %
                               (x, r.choice(['<', '>', '<=', '==', '!=']), num(r, 2), num(r, 1), num(r, 1)))
        elif m < .92: o.append('    { int j; for (j = 0; j < 4; j++) { p->a[j] += LIM(%s); lf = LIM(lf + p->a[j]); } }' % x)
        else: o.append('    { float *w = p->a; *w++ += LIM(%s); *w = LIM(*w * lf); }' % x)
        o.append('    LIMS;')
    o.append('    show(%d, p, q, lf, ld, li, f, d);\n}' % k)
    return '\n'.join(o)


HEAD = r'''#include <stdio.h>
#include <string.h>
#include <math.h>
struct s { float x, a[4]; double d; int k; short h; unsigned char b; };
#define FFMAX(a, b) ((a) > (b) ? (a) : (b))
#define CL(x) clipf(x, -30.0f, 30.0f)
#define NZ(x) nz(x)
#define LIM(x) (lim((double) (x)) ? (x) : 1)
#define LIMS do { li &= 63; } while (0)
static float clipf(float a, float lo, float hi) { return a > lo ? a < hi ? a : hi : lo; }
static double nz(double x) { return x > -1e-3 && x < 1e-3 ? 2.5 : x; }
static int lim(double x) { return x > -1e5 && x < 1e5; }
static float idf(float a, double b) { return a + b * 0.5f; }
static unsigned fb(float f) { unsigned u; f += 0.0f; memcpy(&u, &f, 4); return u; }
static void db(double d) { union { double d; unsigned u[2]; } v; int one = 1;
    d += 0.0; v.d = d; printf(" %08x%08x", v.u[*(char *) &one], v.u[!*(char *) &one]); }
static void show(int k, struct s *p, float *q, float lf, double ld, int li, float f, double d)
{ int i; printf("%d: %08x", k, fb(p->x)); for (i = 0; i < 4; i++) printf(" %08x", fb(p->a[i]));
  printf(" %08x %08x %08x %d", fb(q[1]), fb(lf), fb(f), li); db(p->d); db(ld); db(d); printf("\n"); }
'''


def program(r, n):
    o = [HEAD] + [func(r, k) for k in range(n)]
    o.append('int main(void)\n{\n    struct s s; float q[2];')
    for k in range(n):
        for _ in range(3):
            g = lambda: '%.3f' % r.uniform(-20, 20)
            o.append('    s.x = %sf; s.a[0] = %sf; s.a[1] = %sf; s.a[2] = %sf; s.a[3] = 1; s.d = %s; s.k = %d; s.h = %d; s.b = %d; q[0] = q[1] = %sf;'
                     % (g(), g(), g(), g(), g(), r.randint(-50, 50), r.randint(-50, 50), r.randint(0, 200), g()))
            o.append('    t%d(&s, q, %d, %d, %d, %d, %d, %sf, %sf, %s);' % (k, r.randint(-60, 60), r.randint(0, 90),
                     r.randint(0, 90), r.randint(-90, 90), r.randint(0, 255), g(), g(), g()))
    return '\n'.join(o + ['    return 0;\n}\n'])


def run(cmd, **kw):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=100, **kw)
    return p.returncode, p.stdout.decode('latin-1')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--count', type=int, default=60)
    ap.add_argument('--cpu', default='68020'); ap.add_argument('--keep'); ap.add_argument('--opt', action='append', default=[])
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        d = a.keep or tmp; os.makedirs(d, exist_ok=True); b = os.path.join(d, 'ff')
        with open(b + '.c', 'w') as f: f.write(program(random.Random(a.seed), a.count))
        with open(b + '.with', 'w') as f:
            f.write('FROM %s/c.o\nFROM %s.o\nLIBRARY %s/ma.lib\nLIBRARY %s/ac.lib\nTO %s.x\nNODEBUG\n' % (LIB, b, LIB, LIB, b))
        for c in (['cc', '-w', '-O0', '-ffp-contract=off', '-o', b + '.nat', b + '.c'],
                  [ROOT + '/AC', '-q', '-c', '-code=far', '-cpu=' + a.cpu] + a.opt + ['-I' + ROOT + '/src/include', '-o', b + '.s', b + '.c'],
                  [TOOLS + '/A68k', '-q0', '-o' + b + '.o', b + '.s'], [TOOLS + '/alink', 'WITH', b + '.with']):
            rc, out = run(c)
            if rc: print('FAIL: %s:\n%s' % (c[0], out[:2000])); return 1
        want = run([b + '.nat'])[1].splitlines()
        got = run([TOOLS + '/m68krun', '-c', a.cpu, '-t', '4000000000', b + '.x'], input=b'run\nquit\n')[1].splitlines()
    bad = [(w, g) for w, g in zip(want, got) if w != g]
    if len(got) < len(want): bad.append((want[len(got) - 1], 'stopped: ' + got[-1] if got else ''))
    for w, g in bad[:6]: print('host ' + w + '\nAC   ' + g)
    print('%s: seed %d cpu %s, %d calls, %d wrong, functions %s' % ('FAIL' if bad else 'PASS', a.seed, a.cpu, len(want), len(bad),
          ' '.join(sorted({w.split(':')[0] for w, _ in bad}, key=int)[:20])))
    return bool(bad)


sys.exit(main())
