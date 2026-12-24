#!/usr/bin/env python3
"""Whole programs compiled by AC, compared with the host compiler.

Run from github/TCC/src/ac:  make test-probes
  python3 scripts/probe_test.py [--ac PATH] [--keep DIR] [NAME ...]

Every src/unittest/probes/NAME.c is built with AC, A68k and alink against
ac.lib, run on m68krun, and must print what the host cc's build prints.
A probe may therefore only print what C defines, and must allow for a
64-bit long on the host.  Each runs on a 68000, a 68020 and a 68040 with
-math=68881 -fpstrict, several at a time, and those must match the host.
The Amiga is the target, not the host: a run with plain -math=68881 keeps
results in FP0 at FPU precision, as SAS/C does, so it may round differently
from the host.  A difference there is reported as a note, not a failure.
"""
import argparse, concurrent.futures, difflib, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'src', 'unittest', 'probes')
LIB = os.path.join(ROOT, 'build', 'dist', 'AC', 'lib')
TOOLS = os.path.join(ROOT, 'build', 'host-tools')
# (label, cpu, options, must match the host)
SETUPS = [('68000', '68000', [], True), ('68020', '68020', [], True),
          ('68040', '68040', ['-math=68881', '-fpstrict'], True),
          ('68040 extended', '68040', ['-math=68881'], False)]


def run(cmd, **kw):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=60, **kw)
    return p.returncode, p.stdout.decode('latin-1')


def host(name, d):
    exe = os.path.join(d, name)
    rc, out = run(['cc', '-w', '-o', exe, os.path.join(SRC, name + '.c')])
    if rc:
        return None, 'host cc: ' + out
    return run([exe])


def amiga(ac, name, cpu, opts, d, tag):
    base = os.path.join(d, name + '.' + tag)
    steps = [[ac, '-q', '-c', '-code=far', '-cpu=' + cpu] + opts
             + ['-I' + os.path.join(ROOT, 'src', 'include'), '-o', base + '.s',
                os.path.join(SRC, name + '.c')],
             [os.path.join(TOOLS, 'A68k'), '-q0', '-o' + base + '.o',
              base + '.s'],
             [os.path.join(TOOLS, 'alink'), 'WITH', base + '.with']]
    with open(base + '.with', 'w') as f:
        f.write('FROM %s/c.o\nFROM %s.o\nLIBRARY %s/ac.lib\nTO %s\nNODEBUG\n'
                % (LIB, base, LIB, base))
    for s in steps:
        rc, out = run(s)
        if rc:
            return 'build: ' + os.path.basename(s[0]) + ': ' + out
    if not os.path.exists(base):
        return 'build: no program: ' + out
    rc, out = run([os.path.join(TOOLS, 'm68krun'), '-c', cpu, base],
                  input=b'run\nquit\n')
    return out[:out.rstrip('\n').rfind('\n') + 1]   # m68krun's exit line


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ac', default=os.path.join(ROOT, 'AC'))
    ap.add_argument('--keep', help='leave the .s files and programs here')
    ap.add_argument('names', nargs='*')
    a = ap.parse_args()
    names = a.names or sorted(f[:-2] for f in os.listdir(SRC)
                              if f.endswith('.c'))
    bad = notes = 0
    with tempfile.TemporaryDirectory() as tmp, \
            concurrent.futures.ThreadPoolExecutor(6) as pool:
        d = a.keep or tmp
        os.makedirs(d, exist_ok=True)
        want = {n: pool.submit(host, n, d) for n in names}
        got = {(n, l): pool.submit(amiga, a.ac, n, c, o, d,
                                     l.replace(' ', '-'))
               for n in names for l, c, o, _ in SETUPS}
        for n in names:
            w = want[n].result()[1]
            for l, c, o, strict in SETUPS:
                g = got[n, l].result()
                if g != w and not strict and not g.startswith('build: '):
                    notes += 1
                    print('NOTE: %s (%s) differs from the host' % (n, l))
                elif g != w:
                    bad += 1
                    print('FAIL: %s (%s)' % (n, l))
                    print('\n'.join(list(difflib.unified_diff(
                        w.splitlines(), g.splitlines(), 'host', 'AC',
                        lineterm='', n=0))[:20]))
    print('%s: %d probes in %d setups, %d wrong, %d extended-precision notes'
          % ('FAIL' if bad else 'PASS', len(names), len(SETUPS), bad, notes))
    return bad != 0


sys.exit(main())
