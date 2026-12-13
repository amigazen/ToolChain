#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Compile AmiTLS BearSSL BROBJS sources with host AC (m68k .s), then a
small smoke TU that references core symbols used by amitls.

Usage (from github/TCC/src/ac):
  make mac
  python3 scripts/bearssl_amitls_smoke.py
"""
from __future__ import print_function

import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
AC = os.path.join(ROOT, "AC")
# AmiTLS lives next to TCC under ToolChain/github/
AMITLS_LIB = os.path.abspath(
    os.path.join(ROOT, "..", "..", "..", "AmiTLS", "Source", "lib_source")
)
BR_SRC = os.path.join(AMITLS_LIB, "third_party", "bearssl", "src")
OUT = os.path.join(ROOT, "build", "bearssl-smoke")
SMOKE_C = os.path.join(OUT, "smoke_core.c")
MK = os.path.join(AMITLS_LIB, "smakefile.bearssl")


def brobjs_sources():
    text = open(MK).read()
    return sorted(set(re.findall(r"third_party/bearssl/src/[^\s]+\.c", text)))


def ac_flags():
    return [
        "-c",
        "-q",
        "-Isrc/include",
        "-Isrc/compinc",
        "-I" + os.path.join(AMITLS_LIB, "bearssl_port"),
        "-I" + os.path.join(AMITLS_LIB, "third_party", "bearssl", "inc"),
        "-I" + BR_SRC,
        "-DBR_LOMUL",
        "-DBR_USE_UNIX_TIME=0",
        "-DBR_USE_WIN32_TIME=0",
    ]


def run_ac(src, out_s, err_path):
    cmd = [AC] + ac_flags() + ["-o", out_s, src]
    with open(err_path, "w") as err:
        rc = subprocess.call(cmd, cwd=ROOT, stdout=err, stderr=subprocess.STDOUT)
    try:
        err_text = open(err_path).read()
    except IOError:
        err_text = ""
    ok = False
    if rc == 0 and os.path.isfile(out_s) and os.path.getsize(out_s) > 0:
        # Quiet mode may omit the success line; require non-empty .s and rc 0.
        if re.search(r"\berror\b", err_text, re.I):
            ok = False
        else:
            ok = True
    return ok, rc, err_text


def write_smoke_c():
    # Compile-only smoke: pull headers + reference symbols from BROBJS objects.
    body = (
        '#include "inner.h"\n'
        "\n"
        "/*\n"
        " * Smoke: ensure AC can parse BearSSL entry points that amitls links\n"
        " * from smakefile.bearssl.  No runtime; host AC emits m68k .s.\n"
        " */\n"
        "extern const br_hash_class br_sha256_vtable;\n"
        "extern const br_hash_class br_sha384_vtable;\n"
        "extern const br_sslrec_in_gcm_class br_sslrec_in_gcm_vtable;\n"
        "extern const br_sslrec_out_gcm_class br_sslrec_out_gcm_vtable;\n"
        "extern const br_ec_impl br_ec_p256_m15;\n"
        "extern const br_ec_impl br_ec_c25519_m15;\n"
        "extern uint32_t br_rsa_i15_public(unsigned char *x, size_t xlen,\n"
        "\tconst br_rsa_public_key *pk);\n"
        "extern const br_x509_class br_x509_minimal_vtable;\n"
        "\n"
        "void\n"
        "atls_bearssl_smoke_refs(void)\n"
        "{\n"
        "\tconst void *p;\n"
        "\n"
        "\tp = &br_sha256_vtable;\n"
        "\tp = &br_sha384_vtable;\n"
        "\tp = &br_sslrec_in_gcm_vtable;\n"
        "\tp = &br_sslrec_out_gcm_vtable;\n"
        "\tp = &br_ec_p256_m15;\n"
        "\tp = &br_ec_c25519_m15;\n"
        "\tp = (const void *)&br_rsa_i15_public;\n"
        "\tp = &br_x509_minimal_vtable;\n"
        "\t(void)p;\n"
        "}\n"
    )
    open(SMOKE_C, "w").write(body)


def main():
    if not os.path.isfile(AC):
        print("FAIL: missing host AC; run: make mac", file=sys.stderr)
        return 1
    if not os.path.isfile(MK):
        print("FAIL: missing %s" % MK, file=sys.stderr)
        return 1

    os.makedirs(OUT, exist_ok=True)
    srcs = brobjs_sources()
    print("AmiTLS BearSSL smoke: %d BROBJS sources via %s" % (len(srcs), AC))
    fail = 0
    for rel in srcs:
        src = os.path.join(AMITLS_LIB, rel)
        base = rel.replace("third_party/bearssl/src/", "").replace("/", "_")
        if base.endswith(".c"):
            base = base[:-2]
        out_s = os.path.join(OUT, base + ".s")
        err_path = os.path.join(OUT, base + ".err")
        ok, rc, err_text = run_ac(src, out_s, err_path)
        if ok:
            print("  ok   %s" % rel)
        else:
            fail += 1
            print("  FAIL %s (rc=%s)" % (rel, rc))
            lines = [ln for ln in err_text.strip().splitlines() if ln.strip()]
            for ln in lines[-12:]:
                print("       %s" % ln)

    write_smoke_c()
    smoke_s = os.path.join(OUT, "smoke_core.s")
    smoke_err = os.path.join(OUT, "smoke_core.err")
    ok, rc, err_text = run_ac(SMOKE_C, smoke_s, smoke_err)
    if ok:
        print("  ok   smoke_core.c")
    else:
        fail += 1
        print("  FAIL smoke_core.c (rc=%s)" % rc)
        for ln in err_text.strip().splitlines()[-20:]:
            print("       %s" % ln)

    total = len(srcs) + 1
    ok_n = total - fail
    print("--- %d / %d OK ---" % (ok_n, total))
    if fail:
        print("FAIL: BearSSL AmiTLS smoke")
        return 1
    print("PASS: BearSSL AmiTLS smoke")
    return 0


if __name__ == "__main__":
    sys.exit(main())
