#!/usr/bin/env python3
"""Compile Mbed TLS's library sources with the host AC and A68k.

    python3 scripts/mbedtls_ac.py [--mbedtls DIR] [--config NAME] [--cpu 68020]
                                  [--only SUBSTR] [-v] [-- extra AC flags]

The source list and include paths come from mbedtls/library/Makefile
(`make -n`), so they track the checkout.  Generated sources (error.c, the
PSA driver wrappers, config checks) must exist: build the library once with
the host cc first (see the end of this docstring).  Objects go to
build/mbedtls/<config>/.  Prints one line per failing file with its first
error, then a summary.

Configs: NAME selects config-NAME.h and, if present, crypto-config-NAME.h
from ports/mbedtls (default amiga) or else from mbedtls/configs.

Generate the sources once (needs jinja2 and jsonschema for python):
    make -C mbedtls/library PYTHON=python3 CC=cc \\
        CFLAGS='-DMBEDTLS_CONFIG_FILE=... -DTF_PSA_CRYPTO_CONFIG_FILE=...' \\
        libmbedcrypto.a libmbedx509.a libmbedtls.a
"""
import argparse
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_exec as mx  # noqa: E402

DEFAULT_MBEDTLS = os.path.normpath(os.path.join(mx.ROOT, '..', '..', '..', '..', 'mbedtls'))


PORT = os.path.join(mx.ROOT, 'ports', 'mbedtls')

# AmiTLS (github/AmiTLS next to github/TCC): for the amitls configurations
# the bignum limb loops come from its 680x0 code (mbedtls_port/atls_bignum.i),
# with its vendored bignum_core.c and ecp_curves.c, which leave them out
# under -DATLS_ASM_BIGNUM - as in amitls.library.
AMITLS_SRC = os.path.abspath(os.path.join(mx.ROOT, '..', '..', '..', 'AmiTLS',
                                          'Source', 'lib_source'))
AMITLS_BN_DIR = os.path.join(AMITLS_SRC, 'third_party', 'mbedtls', 'tf-psa-crypto',
                             'drivers', 'builtin', 'src')
AMITLS_BN_C = ('bignum_core.c', 'ecp_curves.c')


def amitls_asm(config):
    return config.startswith('amitls') and os.path.isfile(
        os.path.join(AMITLS_SRC, 'mbedtls_port', 'atls_bignum.i'))


def assemble_amitls_bignum(outdir, cpu):
    """mbedtls_port/atls_bn680x0.s -> outdir/atls_bignum.o (A68k runs in
    lib_source, where its INCLUDE path starts)."""
    src = 'mbedtls_port/atls_bn%d.s' % (68020 if cpu >= 68020 else 68000)
    o = os.path.join(outdir, 'atls_bignum.o')
    r = subprocess.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + o, src],
                       cwd=AMITLS_SRC, capture_output=True, text=True)
    if r.returncode != 0:
        return 'asm %s: %s' % (src, (r.stdout + r.stderr).strip()[:400])
    return None


def config_flags(mbedtls, name):
    """-D flags selecting config-NAME.h and crypto-config-NAME.h: from
    ports/mbedtls when present there (config amiga), else mbedtls/configs."""
    d = PORT if os.path.exists(os.path.join(PORT, 'config-%s.h' % name)) \
        else os.path.join(mbedtls, 'configs')
    cfg = ['-DMBEDTLS_CONFIG_FILE="%s"' % os.path.join(d, 'config-%s.h' % name)]
    if os.path.exists(os.path.join(d, 'crypto-config-%s.h' % name)):
        cfg.append('-DTF_PSA_CRYPTO_CONFIG_FILE="%s"'
                   % os.path.join(d, 'crypto-config-%s.h' % name))
    return cfg


def make_commands(libdir):
    """[(source, [-I/-D flags])] from make -n -B, cwd libdir."""
    r = subprocess.run(['make', '-n', '-B', 'CC=cc', 'CFLAGS=', 'PYTHON=true',
                        'libmbedcrypto.a', 'libmbedx509.a', 'libmbedtls.a'],
                       cwd=libdir, capture_output=True, text=True)
    out = []
    for line in r.stdout.splitlines():
        if not line.startswith('cc ') or ' -c ' not in line:
            continue
        toks = line.split()
        src = toks[-1]
        flags = [t for t in toks if t.startswith('-I') or t.startswith('-D')]
        flags = [f for f in flags if not f.startswith('-D_FILE_OFFSET')]
        out.append((src, flags))
    return out


def compile_one(libdir, src, flags, cfg, outdir, cpu, extra):
    base = os.path.splitext(os.path.basename(src))[0]
    s = os.path.join(outdir, base + '.s')
    o = os.path.join(outdir, base + '.o')
    # -code=far: the library is far over 32K, so calls use jsr (SAS/C CODE=FAR)
    cmd = [os.path.join(mx.ROOT, 'AC'), '-q', '-c', '-code=far',
           '-I' + os.path.join(mx.ROOT, 'src', 'include')] + flags + cfg + extra
    if cpu >= 68020:
        cmd.append('-cpu=68020')
    cmd += ['-o', s, src]
    r = subprocess.run(cmd, cwd=libdir, capture_output=True, text=True,
                       errors="replace")
    text = (r.stdout + r.stderr).strip()
    if r.returncode != 0 or not os.path.exists(s) or re.search(r'(?i)\berror\b', text):
        if not re.search(r'(?i)\berror\b', text):
            text = 'error: exit status %d, no message; last output: %s' % (
                r.returncode, (text.splitlines() or [''])[-1])
        return src, 'ac', text
    r = subprocess.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + o, s],
                       capture_output=True, text=True)
    t2 = (r.stdout + r.stderr)
    if r.returncode != 0 or ('error' in t2.lower() and 'no errors' not in t2.lower()):
        return src, 'asm', t2.strip()
    return src, 'ok', text


def first_error(text):
    for line in text.splitlines():
        if re.search(r'(?i)error', line):
            return line.strip()[:200]
    return text.splitlines()[0][:200] if text else ''


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--mbedtls', default=DEFAULT_MBEDTLS)
    ap.add_argument('--config', default='amiga')
    ap.add_argument('--cpu', type=int, default=68000)
    ap.add_argument('--only')
    ap.add_argument('-v', action='store_true', help='print every error line')
    ap.add_argument('extra', nargs='*')
    a = ap.parse_args()
    libdir = os.path.join(a.mbedtls, 'library')
    cfg = config_flags(a.mbedtls, a.config)
    outdir = os.path.join(mx.ROOT, 'build', 'mbedtls', '%s.c%d' % (a.config, a.cpu))
    os.makedirs(outdir, exist_ok=True)
    jobs = make_commands(libdir)
    bn_obj = os.path.join(outdir, 'atls_bignum.o')
    if amitls_asm(a.config):
        jobs = [(os.path.join(AMITLS_BN_DIR, os.path.basename(s)), f + ['-DATLS_ASM_BIGNUM'])
                if os.path.basename(s) in AMITLS_BN_C else (s, f) for s, f in jobs]
    elif os.path.exists(bn_obj):
        os.remove(bn_obj)
    if a.only:
        jobs = [j for j in jobs if a.only in j[0]]
    with ThreadPoolExecutor(8) as ex:
        res = list(ex.map(lambda j: compile_one(libdir, j[0], j[1], cfg, outdir,
                                                a.cpu, a.extra), jobs))
    bad = 0
    if amitls_asm(a.config) and not a.only:
        err = assemble_amitls_bignum(outdir, a.cpu)
        if err:
            bad += 1
            print(err)
    for src, st, text in res:
        if st != 'ok':
            bad += 1
            print('%-4s %-55s %s' % (st, src, first_error(text)))
            if a.v:
                print('\n'.join('      ' + l for l in text.splitlines()[:40]))
    print('%d of %d files compiled and assembled (%s, cpu %d) -> %s'
          % (len(res) - bad, len(res), a.config, a.cpu, outdir))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
