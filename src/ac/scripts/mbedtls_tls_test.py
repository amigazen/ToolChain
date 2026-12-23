#!/usr/bin/env python3
"""Real TLS handshakes by AC-compiled Mbed TLS (amitls config) on m68krun.

    python3 scripts/mbedtls_tls_test.py [--cpu 68000|68020] [--no-build]
                                        [--only NAME]

Builds the amitls configuration with scripts/mbedtls_ac.py, makes a test
CA with ECDSA P-256, P-384, RSA-2048 and RSA-4096 server certificates
(openssl), also forces P-384 and P-256 key exchange, and
for each case starts `openssl s_server -www` on 127.0.0.1 and runs
ports/mbedtls/tls_client_test.c on m68krun.  The emulated client reaches
the server through m68krun-hostnet.library, verifies its certificate
chain and host name, sends an HTTP request and checks the reply.

The string/format functions are AmiTLS's own mbedtls_port/atls_mbedtls_libc.c
(github/AmiTLS next to github/TCC), so this also tests that file.
"""
import argparse
import glob
import os
import re
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_exec as mx  # noqa: E402
import mbedtls_ac  # noqa: E402

PORT_DIR = os.path.join(mx.ROOT, 'ports', 'mbedtls')
AMITLS_PORT = os.path.abspath(os.path.join(mx.ROOT, '..', '..', '..', 'AmiTLS',
                                           'Source', 'lib_source', 'mbedtls_port'))

# (name, server key, extra s_server flags, client mode)
CASES = [
    ('tls13-ecdsa', 'ec', '-tls1_3', 13),
    ('tls12-ecdsa', 'ec', '-tls1_2', 12),
    ('tls13-rsa', 'rsa', '-tls1_3', 13),
    ('tls12-rsa', 'rsa', '-tls1_2', 12),
    ('any-ecdsa', 'ec', None, 0),
    ('bad-hostname', 'ec', None, 100),
    ('p384-tls13', 'ec384', '-tls1_3', 13),
    ('p384-tls12', 'ec384', '-tls1_2', 12),
    ('rsa4096-tls13', 'rsa4k', '-tls1_3', 13),
    ('group-p384', 'ec', '-groups secp384r1', 0),
    ('group-p256', 'ec', '-groups P-256', 0),
]

EXT = """[req]
distinguished_name = dn
[dn]
[ca]
basicConstraints = critical,CA:TRUE
keyUsage = critical,keyCertSign,cRLSign
subjectKeyIdentifier = hash
[srv]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = DNS:localhost
"""


def sh(cmd, cwd):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(' '.join(cmd) + '\n' + r.stdout + r.stderr)


def make_certs(d):
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, 'ext.cnf'), 'w') as f:
        f.write(EXT)
    sh(['openssl', 'ecparam', '-name', 'prime256v1', '-genkey', '-noout',
        '-out', 'ca.key'], d)
    sh(['openssl', 'req', '-new', '-x509', '-key', 'ca.key', '-sha256', '-days', '30',
        '-subj', '/CN=AC Test CA', '-config', 'ext.cnf', '-extensions', 'ca',
        '-out', 'ca.pem'], d)
    sh(['openssl', 'ecparam', '-name', 'prime256v1', '-genkey', '-noout',
        '-out', 'ec.key'], d)
    sh(['openssl', 'genrsa', '-out', 'rsa.key', '2048'], d)
    sh(['openssl', 'ecparam', '-name', 'secp384r1', '-genkey', '-noout',
        '-out', 'ec384.key'], d)
    sh(['openssl', 'genrsa', '-out', 'rsa4k.key', '4096'], d)
    for k in ('ec', 'rsa', 'ec384', 'rsa4k'):
        sh(['openssl', 'req', '-new', '-key', k + '.key', '-subj', '/CN=localhost',
            '-config', 'ext.cnf', '-out', k + '.csr'], d)
        sh(['openssl', 'x509', '-req', '-in', k + '.csr', '-CA', 'ca.pem',
            '-CAkey', 'ca.key', '-CAcreateserial', '-sha256', '-days', '30',
            '-extfile', 'ext.cnf', '-extensions', 'srv', '-out', k + '.pem'], d)
    pem = open(os.path.join(d, 'ca.pem')).read()
    c = os.path.join(d, 'tls_test_ca.c')
    with open(c, 'w') as f:
        f.write('const char tls_test_ca_pem[] =\n')
        for line in pem.splitlines():
            f.write('    "%s\\n"\n' % line)
        f.write('    ;\n')
    return c


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


def compile_c(src, outdir, cpu, flags, cfg, cwd):
    base = os.path.splitext(os.path.basename(src))[0]
    s = os.path.join(outdir, base + '.s')
    o = os.path.join(outdir, base + '.o')
    mx.run([os.path.join(mx.ROOT, 'AC'), '-q', '-c', '-code=far',
            '-I' + os.path.join(mx.ROOT, 'src', 'include')] + flags + cfg
           + (['-cpu=68020'] if cpu >= 68020 else []) + ['-o', s, os.path.abspath(src)], cwd=cwd)
    mx.run([os.path.join(mx.TOOLS, 'A68k'), '-q0', '-o' + o, s])
    return o


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--cpu', type=int, default=68000)
    ap.add_argument('--no-build', action='store_true')
    ap.add_argument('--only')
    ap.add_argument('--cycles', default='2000000000000')
    ap.add_argument('--profile', action='store_true',
                    help='sample the PC (M68KRUN_PROFILE) and print the hottest functions')
    a = ap.parse_args()
    if not os.path.isfile(os.path.join(AMITLS_PORT, 'atls_mbedtls_libc.c')):
        sys.exit('AmiTLS mbedtls_port not found at %s' % AMITLS_PORT)
    lib = os.path.join(mbedtls_ac.DEFAULT_MBEDTLS, 'library')
    outdir = os.path.join(mx.ROOT, 'build', 'mbedtls', 'amitls.c%d' % a.cpu)
    if not a.no_build:
        r = subprocess.run([sys.executable, os.path.join(mx.ROOT, 'scripts', 'mbedtls_ac.py'),
                            '--config', 'amitls', '--cpu', str(a.cpu)])
        if r.returncode != 0:
            return 1
    test_dir = os.path.join(mx.ROOT, 'build', 'mbedtls', 'tls-test.c%d' % a.cpu)
    ca_c = make_certs(os.path.join(test_dir, 'certs'))
    flags = [f for src, f in mbedtls_ac.make_commands(lib) if src == 'ssl_tls.c'][0]
    cfg = mbedtls_ac.config_flags(mbedtls_ac.DEFAULT_MBEDTLS, 'amitls')
    extra = [compile_c(c, test_dir, a.cpu, flags, cfg, lib) for c in (
        os.path.join(PORT_DIR, 'tls_client_test.c'),
        os.path.join(PORT_DIR, 'tls_test_support.c'),
        os.path.join(AMITLS_PORT, 'atls_mbedtls_libc.c'),
        ca_c)]
    skip = ('emu_support.o', 'emu_cswitch.o', 'ac_string.o', 'probe.o',
            'atls_mbedtls_libc.o')
    objs = [o for o in sorted(glob.glob(os.path.join(outdir, '*.o'))) if not o.endswith(skip)]
    # AC runtime units amitls.library links, plus emu_alloc for
    # emu_AllocVec (m68krun guarded heap used by tls_test_support.c).
    crt = [o for o in mx.crt_objects()[0] if os.path.basename(o) in (
        'ac_lmath.o', 'ac_llmath.o', 'ac_string.o', 'ac_cswitch.o',
        'emu_alloc.o')]
    cmd = [os.path.join(mx.TOOLS, 'm68krun'), '-t', a.cycles, '-c', str(a.cpu)] + objs + extra + crt
    certs = os.path.join(test_dir, 'certs')
    bad = 0
    n = 0
    for name, key, vflag, mode in CASES:
        if a.only and a.only not in name:
            continue
        n += 1
        port = free_port()
        srv = subprocess.Popen(['openssl', 's_server', '-accept', str(port), '-www', '-quiet',
                                '-cert', key + '.pem', '-key', key + '.key']
                               + (vflag.split() if vflag else []),
                               cwd=certs, stdin=subprocess.DEVNULL,
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        for _ in range(50):
            try:
                socket.create_connection(('127.0.0.1', port), 0.2).close()
                break
            except OSError:
                time.sleep(0.1)
        t0 = time.time()
        env = dict(os.environ, M68KRUN_PROFILE='1') if a.profile else None
        r = subprocess.run(cmd, input='call _tls_test %d %d\n%squit\n' % (
                               port, mode, 'profile\n' if a.profile else ''),
                           capture_output=True, text=True, env=env)
        secs = time.time() - t0
        srv.kill()
        srv_err = srv.communicate()[1].decode('latin-1', 'replace')
        line = (r.stdout.splitlines() or [''])[0]
        info = '; '.join(l.strip() for l in r.stderr.splitlines() if l.strip())
        if line.startswith('ok'):
            d0, _, cyc, regs, sp = mx.parse_ok(line)
            d0s = d0 - (1 << 32) if d0 & 0x80000000 else d0
            ok = d0 == 0 and regs == 'ok' and sp == 'ok'
            print('%-14s %s %14d cycles %6.1fs  %s' % (
                name, 'passed' if ok else 'FAILED', cyc, secs,
                info if ok else 'ret=%d (-0x%04X) regs=%s sp=%s %s' % (
                    d0s, -d0s if d0s < 0 else d0s, regs, sp, info)))
        else:
            ok = False
            print('%-14s FAILED  %s %s' % (name, line, r.stderr.strip()[:400]))
        if not ok and srv_err.strip():
            print('    server: ' + '; '.join(l.strip() for l in srv_err.splitlines()
                                             if l.strip())[:600])
        bad += not ok
        if a.profile:
            print('\n'.join(r.stdout.splitlines()[1:]))
    print('%d of %d TLS cases passed (amitls, cpu %d)' % (n - bad, n, a.cpu))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
