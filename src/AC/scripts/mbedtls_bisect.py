#!/usr/bin/env python3
"""Find the Mbed TLS source file an AC change miscompiles.

Give an environment variable that switches the change off in a debug
build of AC (for example a temporary `if (!getenv("G2"))` around the new
code).  The whole amitls library is built with it set (the good build),
the TLS test must pass, then halves of the file list are rebuilt without
it until one file is left whose AC output makes the test fail.

    python3 scripts/mbedtls_bisect.py --gate G2 [--cpu 68000] [--case group-p256]
"""
import argparse
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mbedtls_ac as m  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--gate', required=True, help='env variable that turns the change off')
    ap.add_argument('--cpu', type=int, default=68000)
    ap.add_argument('--case', default='group-p256', help='mbedtls_tls_test.py --only case')
    a = ap.parse_args()
    libdir = os.path.join(m.DEFAULT_MBEDTLS, 'library')
    cfg = m.config_flags(m.DEFAULT_MBEDTLS, 'amitls')
    outdir = os.path.join(m.mx.ROOT, 'build', 'mbedtls', 'amitls.c%d' % a.cpu)
    jobs = m.make_commands(libdir)
    jobs = [(os.path.join(m.AMITLS_BN_DIR, os.path.basename(s)), f + ['-DATLS_ASM_BIGNUM'])
            if os.path.basename(s) in m.AMITLS_BN_C else (s, f) for s, f in jobs]

    def build(js, good):
        if good:
            os.environ[a.gate] = '1'
        else:
            os.environ.pop(a.gate, None)
        with ThreadPoolExecutor(8) as ex:
            res = list(ex.map(lambda j: m.compile_one(libdir, j[0], j[1], cfg, outdir,
                                                      a.cpu, []), js))
        bad = [r[0] for r in res if r[1] != 'ok']
        if bad:
            sys.exit('compile failed: %s' % bad)

    def passes():
        r = subprocess.run([sys.executable, os.path.join(m.mx.ROOT, 'scripts', 'mbedtls_tls_test.py'),
                            '--cpu', str(a.cpu), '--no-build', '--only', a.case],
                           capture_output=True, text=True)
        return '1 of 1' in r.stdout

    build(jobs, True)
    if not passes():
        sys.exit('the build with %s set fails too: not this change' % a.gate)
    cand = jobs
    while len(cand) > 1:
        half = cand[:len(cand) // 2]
        build(half, False)
        bad = not passes()
        build(half, True)
        cand = half if bad else cand[len(cand) // 2:]
        print('%3d left: %s' % (len(cand), ' '.join(os.path.basename(c[0]) for c in cand[:6])),
              flush=True)
    print('miscompiled: %s' % cand[0][0])
    return 0


if __name__ == '__main__':
    sys.exit(main())
