#!/usr/bin/env python3
"""Compare AC with gcc on the Benchwork kernels, in 680x0 cycles on Musashi.

    python3 scripts/bench_gcc.py [--cpu 68000|68020] [--bench NAME]

Runs gcc's own Benchwork build (Benchwork/benchwork-000 or -020, a load
file that kept its symbols) on m68krun next to scripts/bench_host.py's AC
build, and prints both cycle counts, AC/gcc, and geometric means.

gcc's binary is run as it is, with its own runtime (newlib memcpy etc.).
Nothing of AmigaOS runs: tools/benchhost/gcc_shim.s calls each benchmark's
setup and run, bench_alloc / malloc / calloc / free are patched to jump to
the shim's bump heap, and the three mathieee library bases point at
m68krun's emulated libraries.  The check values must match gcc's Amiga
runs (Benchwork/000.txt, 020.txt).

Caveats: Musashi counts cycles without caches or memory wait states, so
these are not wall times; the memcpy/memmove rows compare runtimes
(newlib's versus tools/benchhost/hb_support.c's C), not compilers, so a
second geometric mean leaves them out.
"""
import argparse
import math
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_exec as mx  # noqa: E402
import bench_host  # noqa: E402

BW_BIN = os.path.normpath(os.path.join(mx.ROOT, '..', '..', '..', '..', 'Benchwork'))
SHIM = os.path.join(mx.ROOT, 'tools', 'benchhost', 'gcc_shim.s')
OUT = os.path.join(mx.ROOT, 'build', 'benchhost')
# bench_host.py names -> gcc struct symbols
SYMS = {'dhrystone': 'dhry', 'backdrop': 'backdrop', 'lha-pack': 'lha_pack',
        'lha-unpack': 'lha_unpack', 'memcpy-small': 'memcpy_small',
        'memcpy-large': 'memcpy_large', 'memcpy-var-small': 'memcpy_var_small',
        'memcpy-var-large': 'memcpy_var_large', 'memmove-small': 'memmove_small',
        'memmove-large': 'memmove_large', 'wipeout-tris': 'wipeout_tris'}
FAKE_LIB = {'_MathIeeeDoubBasBase': 0xF41000, '_MathIeeeDoubTransBase': 0xF42000,
            '_MathIeeeSingBasBase': 0xF43000}   # m68krun FAKE_LIB(1..3)


def run_gcc(exe, cpu, names):
    os.makedirs(OUT, exist_ok=True)
    shim = os.path.join(OUT, 'gcc_shim.o')
    mx.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + shim, SHIM])
    cmd = [os.path.join(mx.TOOLS, 'm68krun'), '-t', '400000000000', '-c', str(cpu), exe, shim]
    r = subprocess.run(cmd, input='addr _gs_alloc\naddr _gs_zalloc\naddr _gs_free\n'
                       'addr _gs_calloc\nquit\n', capture_output=True, text=True)
    a, z, f, c = [l.split()[1] for l in r.stdout.splitlines()]
    patch = ''.join('poke %s 4EF9%s\n' % p for p in (
        ('_bench_alloc', a), ('_bench_free', f), ('_bench_zalloc', z),
        ('_bench_zfree', f), ('_malloc', a), ('_free', f), ('_calloc', c)))
    patch += ''.join('poke %s %08X\n' % kv for kv in FAKE_LIB.items())
    res = {}
    for n in names:
        s = SYMS[n]
        r = subprocess.run(cmd, input=patch + 'call _gs_setup @_bench_%s\n'
                           'call _gs_run @_bench_%s\nquit\n' % (s, s),
                           capture_output=True, text=True)
        oks = [l for l in r.stdout.splitlines() if l.startswith(('ok', 'exception', 'timeout'))]
        if len(oks) < 2 or not oks[-1].startswith('ok'):
            res[n] = None
            print('gcc %-17s FAILED %s %s' % (n, ' | '.join(oks), r.stderr.strip()[:200]))
            continue
        d0, _, cyc, _, _ = mx.parse_ok(oks[-1])
        if d0 != bench_host.CHECK[n]:
            print('gcc %-17s WRONG check %08x' % (n, d0))
            res[n] = None
            continue
        res[n] = cyc
    return res


def run_ac(cpu, names):
    args = [sys.executable, os.path.join(mx.ROOT, 'scripts', 'bench_host.py'), '--cpu', str(cpu)]
    for n in names:
        args += ['--bench', n]
    r = subprocess.run(args, capture_output=True, text=True)
    res = {}
    for l in r.stdout.splitlines():
        m = re.match(r'(\S+)\s+(\d+) cycles  check \w+ ok', l)
        if m:
            res[m.group(1)] = int(m.group(2))
        elif 'FAILED' in l or 'WRONG' in l:
            print('AC  ' + l)
    return res


def gmean(v):
    return math.exp(sum(map(math.log, v)) / len(v)) if v else float('nan')


def prof_funcs(out):
    """{function: cycles} from the last `profile` report in m68krun output"""
    blocks = out.split('profile ')
    res = {}
    for l in blocks[-1].splitlines()[1:]:
        m = re.match(r'\s+[\d.]+%\s+(\d+)\s+(\S+)$', l)
        if m:
            res[m.group(2)] = int(m.group(1))
    return res


def profile(exe, cpu, n):
    """Cycle-exact per-function profile of benchmark n, gcc beside AC."""
    env = dict(os.environ, M68KRUN_PROFILE='1')
    shim = os.path.join(OUT, 'gcc_shim.o')
    os.makedirs(OUT, exist_ok=True)
    mx.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + shim, SHIM])
    cmd = [os.path.join(mx.TOOLS, 'm68krun'), '-t', '400000000000', '-c', str(cpu), exe, shim]
    r = subprocess.run(cmd, input='addr _gs_alloc\naddr _gs_zalloc\naddr _gs_free\n'
                       'addr _gs_calloc\nquit\n', capture_output=True, text=True)
    a, z, f, c = [l.split()[1] for l in r.stdout.splitlines()]
    patch = ''.join('poke %s 4EF9%s\n' % p for p in (
        ('_bench_alloc', a), ('_bench_free', f), ('_bench_zalloc', z),
        ('_bench_zfree', f), ('_malloc', a), ('_free', f), ('_calloc', c)))
    patch += ''.join('poke %s %08X\n' % kv for kv in FAKE_LIB.items())
    s = SYMS[n]
    r = subprocess.run(cmd, input=patch + 'call _gs_setup @_bench_%s\nprofile\n'
                       'call _gs_run @_bench_%s\nprofile\nquit\n' % (s, s),
                       capture_output=True, text=True, env=env)
    g = prof_funcs(r.stdout)
    i = bench_host.NAMES.index(n)
    r = subprocess.run([sys.executable, os.path.join(mx.ROOT, 'scripts', 'bench_host.py'),
                        '--cpu', str(cpu), '--bench', n,
                        '--cmd', 'call _hb_setup %d' % i, '--cmd', 'profile',
                        '--cmd', 'call _hb_run %d' % i, '--cmd', 'profile'],
                       capture_output=True, text=True, env=env)
    c = prof_funcs(r.stdout)
    print('%-24s %12s %12s %10s  (%s, cpu %d)' % ('function', 'AC cycles', 'gcc cycles',
                                                  'AC-gcc', n, cpu))
    for k in sorted(set(g) | set(c), key=lambda k: -max(g.get(k, 0), c.get(k, 0))):
        print('%-24s %12d %12d %+10d' % (k, c.get(k, 0), g.get(k, 0), c.get(k, 0) - g.get(k, 0)))
    print('%-24s %12d %12d %+10d' % ('total', sum(c.values()), sum(g.values()),
                                     sum(c.values()) - sum(g.values())))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--cpu', type=int, default=68020)
    ap.add_argument('--bench', action='append')
    ap.add_argument('--gcc', help='gcc Benchwork load file (default Benchwork/benchwork-000|020)')
    ap.add_argument('--profile', metavar='NAME',
                    help='cycle-exact per-function profile of one benchmark, AC beside gcc')
    a = ap.parse_args()
    exe = a.gcc or os.path.join(BW_BIN, 'benchwork-%s' % ('020' if a.cpu >= 68020 else '000'))
    if a.profile:
        profile(exe, a.cpu, a.profile)
        return 0
    names = [n for n in bench_host.NAMES if not a.bench or n in a.bench]
    g = run_gcc(exe, a.cpu, names)
    c = run_ac(a.cpu, names)
    print('%-18s %14s %14s %8s  (cpu %d)' % ('benchmark', 'AC cycles', 'gcc cycles', 'AC/gcc', a.cpu))
    allr, comp = [], []
    for n in names:
        if g.get(n) and c.get(n):
            r = c[n] / g[n]
            allr.append(r)
            if not n.startswith('mem'):
                comp.append(r)
            print('%-18s %14d %14d %7.2fx' % (n, c[n], g[n], r))
        else:
            print('%-18s %14s %14s' % (n, c.get(n, 'fail'), g.get(n) or 'fail'))
    print('geomean AC/gcc: all %.2fx, without memcpy/memmove rows %.2fx (below 1 = AC faster)'
          % (gmean(allr), gmean(comp)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
