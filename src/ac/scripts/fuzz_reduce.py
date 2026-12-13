#!/usr/bin/env python3
"""Find the smallest sub-expression AC gets wrong in a fuzz_expr.py function.

    python3 scripts/fuzz_reduce.py build/fuzz/fz5_0.c f12 A B C [--cpu 68020]

Runs the function's statements under the host C compiler (long mapped to
int, so 32-bit as on the Amiga) to get the values of x, y, i, s and u at
each statement, then evaluates every parenthesised sub-expression of each
statement with AC on m68krun and with the host, and prints the smallest
that differ.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_exec as mx  # noqa: E402

PARAMS = 'long a, long b, long c, long x, long y, long i, long sl, long ul'
PRE = '    short s = (short) sl; unsigned char u = (unsigned char) ul;\n'


def func_text(path, name):
    src = open(path).read()
    m = re.search(r'^long %s\(.*?^}\n' % re.escape(name), src, re.S | re.M)
    if not m:
        raise SystemExit('no function ' + name)
    return m.group(0)


def statements(text):
    """(kind, expr) for x =, y =, loop y +=, return."""
    out = []
    for line in text.splitlines():
        line = line.strip()
        for kind, pat in (('x', r'^x = (.*);$'), ('y', r'^y = (.*);$'),
                          ('loop', r'^y \+= (.*);$'), ('ret', r'^return (.*);$')):
            m = re.match(pat, line)
            if m:
                out.append((kind, m.group(1)))
    n = int(re.search(r'i < (\d+)', text).group(1))
    return out, n


def subexprs(e):
    """Every balanced (...) group, shortest first."""
    res = set()
    stack = []
    for k, ch in enumerate(e):
        if ch == '(':
            stack.append(k)
        elif ch == ')':
            j = stack.pop()
            g = e[j:k + 1]
            if not re.match(r'^\((unsigned |signed )?(char|short|long)\)$', g):
                res.add(g)      # not a cast's type name
    res.add(e)
    return sorted(res, key=len)


def host_eval(exprs, envs):
    """Values of exprs[k] under envs[k] with the host compiler."""
    with tempfile.TemporaryDirectory() as d:
        c = os.path.join(d, 'h.c')
        with open(c, 'w') as f:
            f.write('#include <stdio.h>\n#define long int\n')
            for k, e in enumerate(exprs):
                # 123L is a 64-bit long on the host: drop the suffix
                e = re.sub(r'(\d)L\b', r'\1', e)
                f.write('long h%d(%s)\n{\n%s    return %s;\n}\n' % (k, PARAMS, PRE, e))
            f.write('int main(void)\n{\n')
            for k, env in enumerate(envs):
                f.write('    printf("%%d\\n", (int) h%d(%s));\n'
                        % (k, ', '.join('%dL' % v for v in env)))
            f.write('    return 0;\n}\n')
        exe = os.path.join(d, 'h')
        subprocess.run(['cc', '-w', '-fwrapv', '-o', exe, c], check=True)
        out = subprocess.run([exe], capture_output=True, text=True).stdout
    return [int(v) for v in out.split()]


def ac_eval(exprs, envs, cpu):
    os.makedirs(os.path.join(mx.ROOT, 'build', 'fuzz'), exist_ok=True)
    c = os.path.join(mx.ROOT, 'build', 'fuzz', 'reduce.c')
    with open(c, 'w') as f:
        for k, e in enumerate(exprs):
            f.write('long h%d(%s)\n{\n%s    return %s;\n}\n' % (k, PARAMS, PRE, e))
    obj = mx.build(c, cpu, [])
    crt, _ = mx.crt_objects()
    sess = mx.Session([obj] + crt, cpu)
    lines = ['call _h%d %s' % (k, ' '.join(str(v) for v in env))
             for k, env in enumerate(envs)]
    res = []
    for line in sess.batch(lines):
        if line.startswith('ok'):
            d0, _, _, regs, sp = mx.parse_ok(line)
            d0 = d0 - (1 << 32) if d0 >> 31 else d0
            res.append(d0 if regs == 'ok' and sp == 'ok' else '%d regs=%s sp=%s' % (d0, regs, sp))
        else:
            res.append(line)
    return res


def wrap32(v):
    v &= 0xffffffff
    return v - (1 << 32) if v >> 31 else v


def whole(args):
    """The function as written, returning each sub-expression of its return."""
    text = func_text(args.file, args.func)
    ret = re.search(r'^    return (.*);$', text, re.M).group(1)
    subs = subexprs(ret)
    funcs = [text.replace('long %s(' % args.func, 'long w%d(' % k, 1)
             .replace('return %s;' % ret, 'return %s;' % sx)
             for k, sx in enumerate(subs)]
    abc = (args.a, args.b, args.c)
    with tempfile.TemporaryDirectory() as d:
        c = os.path.join(d, 'h.c')
        with open(c, 'w') as f:
            f.write('#include <stdio.h>\n#define long int\n')
            for t in funcs:
                f.write(re.sub(r'(\d)L\b', r'\1', t))
            f.write('int main(void)\n{\n')
            for k in range(len(funcs)):
                f.write('    printf("%%d\\n", (int) w%d(%d, %d, %d));\n' % ((k,) + abc))
            f.write('    return 0;\n}\n')
        exe = os.path.join(d, 'h')
        subprocess.run(['cc', '-w', '-fwrapv', '-o', exe, c], check=True)
        want = [int(v) for v in subprocess.run([exe], capture_output=True,
                                               text=True).stdout.split()]
    cf = os.path.join(mx.ROOT, 'build', 'fuzz', 'reduce.c')
    with open(cf, 'w') as f:
        f.write(''.join(funcs))
    obj = mx.build(cf, args.cpu, [])
    crt, _ = mx.crt_objects()
    sess = mx.Session([obj] + crt, args.cpu)
    out = sess.batch(['call _w%d %d %d %d' % ((k,) + abc) for k in range(len(funcs))])
    shown = 0
    for k, (line, w) in enumerate(zip(out, want)):
        g = line
        if line.startswith('ok'):
            d0, _, _, regs, sp = mx.parse_ok(line)
            g = d0 - (1 << 32) if d0 >> 31 else d0
            if regs != 'ok' or sp != 'ok':
                g = '%d regs=%s sp=%s' % (g, regs, sp)
        if g != w:
            print('  w%d AC %s host %s: %s' % (k, g, w, subs[k]))
            shown += 1
            if shown >= args.show:
                return 1
    if not shown:
        print('no difference found')
    return 1 if shown else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('file')
    ap.add_argument('func')
    ap.add_argument('a', type=int)
    ap.add_argument('b', type=int)
    ap.add_argument('c', type=int)
    ap.add_argument('--cpu', type=int, default=68000)
    ap.add_argument('--show', type=int, default=3)
    ap.add_argument('--whole', action='store_true',
                    help='keep the function body, vary only its return value')
    args = ap.parse_args()
    if args.whole:
        return whole(args)
    stmts, n = statements(func_text(args.file, args.func))
    a, b, c = args.a, args.b, args.c
    x = y = i = s = u = 0
    # walk the function on the host, collecting (expr, env) pairs
    work = []
    for kind, e in stmts:
        if kind == 'loop':
            for i in range(n):
                env = [a, b, c, x, y, i, s, u]
                work.append((kind, e, env))
                y = wrap32(y + host_eval([e], [env])[0])
            i = n
            continue
        env = [a, b, c, x, y, i, s, u]
        work.append((kind, e, env))
        v = host_eval([e], [env])[0]
        if kind == 'x':
            x = v
        elif kind == 'y':
            y = v
            s = ((x ^ y) & 0xffff)
            s = s - 65536 if s > 32767 else s
            u = (y - x) & 0xff
    for kind, e, env in work:
        subs = subexprs(e)
        envs = [env] * len(subs)
        want = host_eval(subs, envs)
        got = ac_eval(subs, envs, args.cpu)
        bad = [(sx, g, w) for sx, g, w in zip(subs, got, want) if g != w]
        if bad:
            print('statement %s, env a b c x y i s u = %s' % (kind, ' '.join(map(str, env))))
            for sx, g, w in bad[:args.show]:
                print('  AC %s host %s: %s' % (g, w, sx))
            return 1
    print('no difference found')
    return 0


if __name__ == '__main__':
    sys.exit(main())
