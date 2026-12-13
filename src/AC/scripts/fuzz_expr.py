#!/usr/bin/env python3
"""Random-expression fuzzer for AC's code generator.

Generates functions of three long parameters with register-sized locals,
narrow casts, mixed signedness, multiply/divide/shift and a loop, compiles
them with the host AC, runs them on Musashi (m68krun) and compares every
result with a Python model of 32-bit C.  Aimed at the register allocator:
expressions deep enough to need more temporaries than D0/D1/A0/A1.

Run from github/TCC/src/ac:
    python3 scripts/fuzz_expr.py [--seed N] [--funcs 40] [--rounds 5] [--cpu 68000]
A failing function is kept in build/fuzz/ with its inputs.
"""
import argparse
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_exec as mx  # noqa: E402

M32 = (1 << 32) - 1
OUT = os.path.join(mx.ROOT, 'build', 'fuzz')


def wrap(v, uns):
    v &= M32
    if not uns and v >> 31:
        v -= 1 << 32
    return v


class E:
    """An expression: C text, and a Python evaluator over an environment."""

    def __init__(self, text, fn):
        self.text = text
        self.fn = fn          # env -> (value, unsigned)


def cdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


class Gen:
    def __init__(self, rnd, names):
        self.rnd = rnd
        self.names = names

    def leaf(self):
        r = self.rnd.random()
        if r < 0.65:
            n = self.rnd.choice(self.names)
            return E(n, lambda env, n=n: (env[n], False))
        c = self.rnd.choice([0, 1, 2, 3, 5, 7, 10, 100, 127, 128, 200, 255, 256,
                             1000, 32767, 32768, 65535, 65536, 100000,
                             0x7fffffff, -1, -2, -7, -128, -255, -32768,
                             self.rnd.randint(-2 ** 31, 2 ** 31 - 1)])
        if c == -2 ** 31:
            c += 1
        txt = '(%dL)' % c if c >= 0 else '(-%dL)' % -c
        return E(txt, lambda env, c=c: (c, False))

    def expr(self, depth):
        if depth <= 0 or self.rnd.random() < 0.2:
            return self.leaf()
        k = self.rnd.random()
        if k < 0.12:
            return self.cast(depth)
        if k < 0.17:
            a = self.expr(depth - 1)
            op = self.rnd.choice(['-', '~', '!'])

            def f(env, a=a, op=op):
                v, u = a.fn(env)
                if op == '-':
                    return wrap(-v, u), u
                if op == '~':
                    return wrap(~v, u), u
                return (0 if v else 1), False
            return E('(%s%s)' % (op, a.text), f)
        if k < 0.22:
            c = self.expr(depth - 1)
            a = self.expr(depth - 1)
            b = self.expr(depth - 1)

            def f(env, c=c, a=a, b=b):
                cv, _ = c.fn(env)
                av, au = a.fn(env)
                bv, bu = b.fn(env)
                u = au or bu
                return wrap(av if cv else bv, u), u
            return E('(%s ? %s : %s)' % (c.text, a.text, b.text), f)
        a = self.expr(depth - 1)
        b = self.expr(depth - 1)
        op = self.rnd.choice(['+', '-', '*', '&', '|', '^', '<<', '>>', '/', '%',
                              '<', '>', '==', '!=', '<=', '>=', '+', '*', '-'])
        if op in ('<<', '>>'):
            text = '(%s %s (%s & 31))' % (a.text, op, b.text)

            def f(env, a=a, b=b, op=op):
                av, au = a.fn(env)
                n = b.fn(env)[0] & 31
                if op == '<<':
                    return wrap(av << n, au), au
                if au:
                    return (av & M32) >> n, True
                return av >> n, False
            return E(text, f)
        if op in ('/', '%'):
            text = '(%s %s ((%s & 32767L) | 1))' % (a.text, op, b.text)

            def f(env, a=a, b=b, op=op):
                av, au = a.fn(env)
                bv, bu = b.fn(env)
                d = (bv & 32767) | 1
                if au or bu:
                    x = av & M32
                    return (x // d if op == '/' else x % d), True
                q = cdiv(av, d)
                return (q if op == '/' else av - q * d), False
            return E(text, f)
        text = '(%s %s %s)' % (a.text, op, b.text)

        def f(env, a=a, b=b, op=op):
            av, au = a.fn(env)
            bv, bu = b.fn(env)
            u = au or bu
            x, y = wrap(av, u), wrap(bv, u)
            if op == '+':
                return wrap(x + y, u), u
            if op == '-':
                return wrap(x - y, u), u
            if op == '*':
                return wrap(x * y, u), u
            if op == '&':
                return wrap(x & y, u), u
            if op == '|':
                return wrap(x | y, u), u
            if op == '^':
                return wrap(x ^ y, u), u
            r = {'<': x < y, '>': x > y, '==': x == y, '!=': x != y,
                 '<=': x <= y, '>=': x >= y}[op]
            return int(r), False
        return E(text, f)

    def cast(self, depth):
        a = self.expr(depth - 1)
        t = self.rnd.choice(['char', 'unsigned char', 'short', 'unsigned short',
                             'unsigned long', 'long', 'signed char'])

        def f(env, a=a, t=t):
            v, _ = a.fn(env)
            if t in ('char', 'signed char'):
                v &= 0xff
                return (v - 256 if v > 127 else v), False
            if t == 'unsigned char':
                return v & 0xff, False
            if t == 'short':
                v &= 0xffff
                return (v - 65536 if v > 32767 else v), False
            if t == 'unsigned short':
                return v & 0xffff, False
            if t == 'unsigned long':
                return v & M32, True
            return wrap(v, False), False
        return E('((%s)%s)' % (t, a.text), f)


def make_func(rnd, idx, depth):
    """long fN(long a, long b, long c): locals, a loop, narrow locals."""
    g = Gen(rnd, ['a', 'b', 'c'])
    e1 = g.expr(depth)
    g2 = Gen(rnd, ['a', 'b', 'c', 'x'])
    e2 = g2.expr(depth)
    g3 = Gen(rnd, ['a', 'b', 'c', 'x', 'y', 'i'])
    e3 = g3.expr(depth - 1)
    n = rnd.randint(0, 4)
    # z, w: more longs than D2-D7 hold, so some live in A-registers;
    # compound assignments must still get a data register for &=, <<= ...
    g5 = Gen(rnd, ['a', 'b', 'c', 'x', 'y'])
    e5 = g5.expr(max(1, depth - 2))
    g6 = Gen(rnd, ['a', 'b', 'c', 'x', 'y', 'i', 'z', 'w'])
    e6 = g6.expr(max(1, depth - 2))
    cop = rnd.choice(['+=', '-=', '*=', '&=', '|=', '^=', '<<=', '>>='])
    e6t = '(%s & 31)' % e6.text if cop in ('<<=', '>>=') else e6.text
    g4 = Gen(rnd, ['a', 'b', 'c', 'x', 'y', 's', 'u', 'z', 'w'])
    e4 = g4.expr(depth)
    text = ('long f%d(long a, long b, long c)\n{\n'
            '    long x, y, i, z, w;\n    short s;\n    unsigned char u;\n'
            '    x = %s;\n    y = %s;\n'
            '    s = (short) (x ^ y);\n    u = (unsigned char) (y - x);\n'
            '    z = %s;\n    w = z + a;\n'
            '    for (i = 0; i < %d; i++) {\n        y += %s;\n'
            '        z %s %s;\n        w += i;\n    }\n'
            '    return %s;\n}\n') % (idx, e1.text, e2.text, e5.text, n, e3.text,
                                    cop, e6t, e4.text)

    def run(a, b, c):
        env = {'a': a, 'b': b, 'c': c}
        env['x'] = wrap(e1.fn(env)[0], False)
        env['y'] = wrap(e2.fn(env)[0], False)
        sv = (env['x'] ^ env['y']) & 0xffff
        env['s'] = sv - 65536 if sv > 32767 else sv
        env['u'] = (env['y'] - env['x']) & 0xff
        env['z'] = wrap(e5.fn(env)[0], False)
        env['w'] = wrap(env['z'] + a, False)
        for i in range(n):
            env['i'] = i
            env['y'] = wrap(env['y'] + e3.fn(env)[0], False)
            v = e6.fn(env)[0]
            z = env['z']
            if cop == '+=':
                z += v
            elif cop == '-=':
                z -= v
            elif cop == '*=':
                z *= v
            elif cop == '&=':
                z &= v
            elif cop == '|=':
                z |= v
            elif cop == '^=':
                z ^= v
            elif cop == '<<=':
                z <<= (v & 31)
            else:
                z >>= (v & 31)
            env['z'] = wrap(z, False)
            env['w'] = wrap(env['w'] + i, False)
        env['i'] = n
        return wrap(e4.fn(env)[0], False)
    return text, run


ARGS = [0, 1, -1, 2, 7, -7, 100, -100, 255, 256, 32767, -32768, 65535, 65536,
        0x7fffffff, -0x7fffffff - 1, 123456789, -987654321]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--funcs', type=int, default=40)
    ap.add_argument('--rounds', type=int, default=5)
    ap.add_argument('--depth', type=int, default=5)
    ap.add_argument('--cpu', type=int, default=68000)
    ap.add_argument('ccflags', nargs='*')
    args = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    crt, _ = mx.crt_objects()
    bad = 0
    total = 0
    for rd in range(args.rounds):
        rnd = random.Random(args.seed * 1000 + rd)
        funcs = [make_func(rnd, i, args.depth) for i in range(args.funcs)]
        cfile = os.path.join(OUT, 'fz%d_%d.c' % (args.seed, rd))
        with open(cfile, 'w') as f:
            f.write('/* fuzz_expr.py seed %d round %d */\n' % (args.seed, rd))
            for text, _ in funcs:
                f.write(text + '\n')
        obj = mx.build(cfile, args.cpu, args.ccflags)
        sess = mx.Session([obj] + crt, args.cpu)
        lines, meta = [], []
        for i, (text, ref) in enumerate(funcs):
            for _ in range(6):
                a, b, c = (rnd.choice(ARGS) if rnd.random() < 0.5
                           else rnd.randint(-2 ** 31, 2 ** 31 - 1) for _ in range(3))
                lines.append('call _f%d %d %d %d' % (i, a, b, c))
                meta.append((i, a, b, c, ref(a, b, c)))
        out = sess.batch(lines)
        for line, (i, a, b, c, want) in zip(out, meta):
            total += 1
            if not line.startswith('ok'):
                got = line
            else:
                d0, _, _, regs, sp = mx.parse_ok(line)
                got = wrap(d0, False)
                if regs != 'ok' or sp != 'ok':
                    got = '%s regs=%s sp=%s' % (got, regs, sp)
            if got != want:
                bad += 1
                if bad <= 10:
                    print('FAIL %s f%d(%d, %d, %d): got %s want %d'
                          % (os.path.basename(cfile), i, a, b, c, got, want))
    print('%s: %d calls, %d wrong (cpu %d)' % ('PASS' if not bad else 'FAIL',
                                                total, bad, args.cpu))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
