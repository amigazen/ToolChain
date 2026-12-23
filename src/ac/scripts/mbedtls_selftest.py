#!/usr/bin/env python3
"""Run Mbed TLS's *_self_test() functions, compiled by AC, on m68krun.

    python3 scripts/mbedtls_selftest.py [--config amiga] [--cpu 68000|68020]
                                        [--only NAME] [--no-build]

Builds the library with scripts/mbedtls_ac.py (unless --no-build), adds
ports/mbedtls/emu_support.c (bump-heap libc, deterministic entropy, no
output) and AC's runtime, then calls each self-test with verbose 0.  A
self-test returns 0 when every known-answer vector matches; the script
prints one line per test with its result and 680x0 cycle count.
"""
import argparse
import glob
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_exec as mx  # noqa: E402
import mbedtls_ac  # noqa: E402

PORT = os.path.join(mx.ROOT, 'ports', 'mbedtls')
AMITLS_PORT = os.path.abspath(os.path.join(mx.ROOT, '..', '..', '..', 'AmiTLS',
                                           'Source', 'lib_source', 'mbedtls_port'))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--config', default='amiga')
    ap.add_argument('--cpu', type=int, default=68000)
    ap.add_argument('--only')
    ap.add_argument('--no-build', action='store_true')
    ap.add_argument('--trace', action='store_true', help='m68krun -T: last PCs on an exception')
    ap.add_argument('--cycles', default='40000000000', help='m68krun cycle limit')
    ap.add_argument('--amitls-libc', action='store_true',
                    help="link AmiTLS's mbedtls_port/atls_mbedtls_libc.c for the "
                    'string and snprintf functions (default for config amitls*)')
    ap.add_argument('--probe', help='also compile this C file (library flags) and call '
                    'its functions named probe_*, each taking no arguments')
    a = ap.parse_args()
    outdir = os.path.join(mx.ROOT, 'build', 'mbedtls', '%s.c%d' % (a.config, a.cpu))
    if not a.no_build:
        r = subprocess.run([sys.executable, os.path.join(mx.ROOT, 'scripts', 'mbedtls_ac.py'),
                            '--config', a.config, '--cpu', str(a.cpu)])
        if r.returncode != 0:
            return 1
    objs = sorted(glob.glob(os.path.join(outdir, '*.o')))
    objs = [o for o in objs if not o.endswith(('emu_support.o', 'emu_cswitch.o', 'ac_string.o',
                                               'probe.o', 'atls_mbedtls_libc.o'))]
    # the emulator support file
    es = os.path.join(outdir, 'emu_support.s')
    eo = os.path.join(outdir, 'emu_support.o')
    use_libc = a.amitls_libc or a.config.startswith('amitls')
    mx.run([os.path.join(mx.ROOT, 'AC'), '-q', '-c', '-I' + os.path.join(mx.ROOT, 'src', 'include')]
           + (['-DEMU_AMITLS_LIBC'] if use_libc else [])
           + (['-cpu=68020'] if a.cpu >= 68020 else []) + ['-o', es, os.path.join(PORT, 'emu_support.c')])
    mx.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + eo, es])
    if use_libc:
        lib = os.path.join(mbedtls_ac.DEFAULT_MBEDTLS, 'library')
        flags = [f for src, f in mbedtls_ac.make_commands(lib) if src == 'ssl_tls.c'][0]
        ls = os.path.join(outdir, 'atls_mbedtls_libc.s')
        lo = os.path.join(outdir, 'atls_mbedtls_libc.o')
        mx.run([os.path.join(mx.ROOT, 'AC'), '-q', '-c', '-code=far',
                '-I' + os.path.join(mx.ROOT, 'src', 'include')] + flags
               + mbedtls_ac.config_flags(mbedtls_ac.DEFAULT_MBEDTLS, a.config)
               + (['-cpu=68020'] if a.cpu >= 68020 else [])
               + ['-o', ls, os.path.join(AMITLS_PORT, 'atls_mbedtls_libc.c')], cwd=lib)
        mx.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + lo, ls])
    crt, _ = mx.crt_objects()       # includes ac_string (__ac_memcpy etc.) and ac_cswitch
    tests = []
    for s in sorted(glob.glob(os.path.join(outdir, '*.s'))):
        tests += re.findall(r'^\s+XDEF\s+(_mbedtls_\w+_self_test)\b', open(s).read(), re.M)
    if a.probe:
        ps = os.path.join(outdir, 'probe.s')
        po = os.path.join(outdir, 'probe.o')
        lib = os.path.join(mbedtls_ac.DEFAULT_MBEDTLS, 'library')
        flags = [f for src, f in mbedtls_ac.make_commands(lib) if src == 'ssl_tls.c'][0]
        mx.run([os.path.join(mx.ROOT, 'AC'), '-q', '-c', '-code=far',
                '-I' + os.path.join(mx.ROOT, 'src', 'include')] + flags
               + mbedtls_ac.config_flags(mbedtls_ac.DEFAULT_MBEDTLS, a.config)
               + (['-cpu=68020'] if a.cpu >= 68020 else [])
               + ['-o', ps, os.path.abspath(a.probe)], cwd=lib)
        mx.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + po, ps])
        objs.append(po)
        tests = re.findall(r'^\s+XDEF\s+(_probe_\w+)\b', open(ps).read(), re.M)
    if a.only:
        tests = [t for t in tests if a.only in t]
    if use_libc:
        objs.append(lo)
        # the runtime units amitls.library links: exec_support.o has its
        # own memcpy & co, and the float units are not needed
        crt = [o for o in crt if os.path.basename(o) in (
            'ac_lmath.o', 'ac_llmath.o', 'ac_string.o', 'ac_cswitch.o',
            'emu_alloc.o')]
    cmd = [os.path.join(mx.TOOLS, 'm68krun'), '-t', a.cycles, '-c', str(a.cpu)] + (['-T'] if a.trace else []) + objs + [eo] + crt
    bad = 0
    for t in tests:
        r = subprocess.run(cmd, input='call %s 0\nquit\n' % t, capture_output=True, text=True)
        line = (r.stdout.splitlines() or [''])[0]
        if line.startswith('ok'):
            d0, _, cyc, regs, sp = mx.parse_ok(line)
            ok = d0 == 0 and regs == 'ok' and sp == 'ok'
            print('%-36s %s  %12d cycles%s' % (t[1:], 'passed' if ok else 'FAILED', cyc,
                                               '' if ok else '  d0=%08x regs=%s sp=%s' % (d0, regs, sp)))
        else:
            ok = False
            print('%-36s FAILED  %s %s' % (t[1:], line, r.stderr.strip()[:300 if not a.trace else 4000]))
        bad += not ok
    print('%d of %d self-tests passed (%s, cpu %d)' % (len(tests) - bad, len(tests), a.config, a.cpu))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
