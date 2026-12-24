#!/usr/bin/env python3
"""
amiga_exec.py - the exec tests as self-checking programs for a real Amiga.

Each src/unittest/exec/*.c becomes one program that calls every test
function with the same arguments m68k_exec.py uses, checks the results
(and callee-saved registers and A7) itself and prints PASS/FAIL.  The
expected values come from m68k_exec.py's Python references, so no host is
needed on the Amiga.

  python3 scripts/amiga_exec.py [--out DIR] [--check]

Variants (one folder each, plus a RunAll script):
  fpu     -cpu=68020 -math=68881   needs an FPU (68881/2, 040/060, 080)
  c020    -cpu=68020 soft float
  c000    68000 soft float
  x080    x080check: the 68080 integer extensions (ADDIW, CMPIW, MOVIW,
          MOVS, MOVZ, EXTUB/EXTUW, DBRA.L) on real hardware; core 12870+.
          Not in RunAll; it cannot run on m68krun.

--check runs every program on m68krun (68040 for fpu) before you copy the
folder to the Amiga.  Needs make mac dist host-tools.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
AC = os.path.join(ROOT, 'AC')
TOOLS = os.path.join(ROOT, 'build', 'host-tools')
DIST = os.path.join(ROOT, 'build', 'dist', 'AC')
SRC = os.path.join(ROOT, 'src', 'unittest', 'exec')
AMI = os.path.join(SRC, 'amiga')

VARIANTS = [
    ('fpu', 68040, ['-cpu=68020', '-math=68881']),
    ('c020', 68020, ['-cpu=68020']),
    ('c000', 68000, []),
]


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True,
                          errors='backslashreplace', **kw)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument('--out', default=os.path.join(ROOT, 'build', 'amiga_exec'))
    ap.add_argument('--check', action='store_true', help='run each program on m68krun')
    ap.add_argument('--variant', help='build only this variant')
    args = ap.parse_args()
    env = dict(os.environ, AC_LIBDIR=os.path.join(DIST, 'lib'))
    inc = '-I' + os.path.join(DIST, 'Include')
    fails = 0
    runall = []
    for name, emu_cpu, flags in VARIANTS:
        if args.variant and args.variant != name:
            continue
        d = os.path.join(args.out, name)
        if os.path.isdir(d):
            for f in os.listdir(d):
                os.remove(os.path.join(d, f))
        os.makedirs(d, exist_ok=True)
        r = run([sys.executable, os.path.join(HERE, 'm68k_exec.py'),
                 '--emit-amiga', d, '--'] + flags)   # flags: 4-ulp doubles under FPU
        if r.returncode:
            sys.exit(r.stdout + r.stderr)
        for f in ('amiga_exec.c', 'amiga_exec.h', 'ac_xcall.s'):
            shutil.copy(os.path.join(AMI, f), d)
        shutil.copy(os.path.join(SRC, 'emu_alloc.s'), d)   # real exec calls
        for a in ('ac_xcall', 'emu_alloc'):
            run([os.path.join(TOOLS, 'A68k'), '-q0', '-o%s.o' % a, a + '.s'], cwd=d)
        r = run([AC, '-q', '-c', inc] + flags + ['-o', 'amiga_exec.s', 'amiga_exec.c'], cwd=d, env=env)
        r2 = run([os.path.join(TOOLS, 'A68k'), '-q0', '-oamiga_exec.o', 'amiga_exec.s'], cwd=d)
        if r.returncode or r2.returncode:
            sys.exit(r.stdout + r.stderr + r2.stdout + r2.stderr)
        for drv in sorted(f for f in os.listdir(d) if f.endswith('_drv.c')):
            base = drv[:-6]
            shutil.copy(os.path.join(SRC, base + '.c'), d)
            r = run([AC, '-q', 'LINK', inc] + flags + ['-o', base, base + '.c', drv,
                    'amiga_exec.o', 'ac_xcall.o', 'emu_alloc.o'], cwd=d, env=env)
            if r.returncode or not os.path.exists(os.path.join(d, base)):
                print('FAIL: build %s/%s\n%s' % (name, base, r.stdout + r.stderr))
                fails += 1
                continue
            runall.append('%s/%s' % (name, base))
            if args.check:
                r = run([os.path.join(TOOLS, 'm68krun'), '-c', str(emu_cpu), '-t', '20000000000', base],
                        input='run\nquit\n', cwd=d)
                m = re.search(r'^exit rc=(-?\d+)', r.stdout, re.M)
                last = [l for l in r.stdout.splitlines() if l.startswith(('PASS:', 'FAIL:'))]
                ok = m is not None and m.group(1) == '0'
                print('%s %s/%s  %s' % ('ok  ' if ok else 'FAIL', name, base,
                                        last[-1] if last else r.stdout[-300:] + r.stderr[-300:]))
                fails += not ok
        for f in os.listdir(d):
            if f.endswith(('.s', '.o', '.c', '.h')):
                os.remove(os.path.join(d, f))
    if not args.variant or args.variant == 'x080':
        # Apollo 68080 integer extensions: runs only on a 68080 (core 12870+)
        d = os.path.join(args.out, 'x080')
        os.makedirs(d, exist_ok=True)
        for f in ('x080_test.s', 'x080_main.c'):
            shutil.copy(os.path.join(AMI, f), d)
        r = run([os.path.join(TOOLS, 'A68k'), '-q0', '-ox080_test.o', 'x080_test.s'], cwd=d)
        r2 = run([AC, '-q', 'LINK', inc, '-cpu=68020', '-o', 'x080check', 'x080_main.c',
                  'x080_test.o'], cwd=d, env=env)
        if r.returncode or r2.returncode or 'rror' in r.stdout + r.stderr:
            print('FAIL: build x080check\n' + r.stdout + r.stderr + r2.stdout + r2.stderr)
            fails += 1
        else:
            print('ok   x080/x080check  (68080 only: not run on m68krun)')
        for f in os.listdir(d):
            if f.endswith(('.s', '.o', '.c')):
                os.remove(os.path.join(d, f))
    if runall:
        with open(os.path.join(args.out, 'RunAll'), 'w') as f:
            f.write('; run from this folder: Execute RunAll\nFailAt 21\n')
            for p in runall:
                f.write('%s\n' % p)
    print('%s: %d programs in %s' % ('FAIL' if fails else 'PASS', len(runall), args.out))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
