#!/usr/bin/env python3
"""
Compile-smoke every NDK Include_H header with host AC as SAS/C.

AC already defines __SASC / __SASC__, so <proto/*.h> takes the
pragmas/ path (not GCC inline/ or Aztec pragma/).

Usage (from github/TCC/src/ac):
  make mac
  python3 scripts/ndk_include_h_smoke.py
  python3 scripts/ndk_include_h_smoke.py --skip-inline   # omit GCC inline/
  python3 scripts/ndk_include_h_smoke.py --tcpip         # Roadshow TCP/IP SDK

--tcpip compiles NDK3.2R4/SANA+RoadshowTCP-IP netinclude/ and include/
(netinclude first, then Include_H, as a program using bsdsocket.library
would) and skips its GCC inline/, inline4/ and OS4 interfaces/ headers.
"""
from __future__ import print_function

import argparse
import os
import subprocess
import sys


def repo_paths():
    here = os.path.dirname(os.path.abspath(__file__))
    ac_root = os.path.dirname(here)
    # .../ToolChain/github/TCC/src/ac -> ToolChain
    toolchain = os.path.abspath(os.path.join(ac_root, "..", "..", "..", ".."))
    ndk = os.path.join(toolchain, "NDK", "NDK3.2R4", "Include_H")
    ac_bin = os.path.join(ac_root, "AC")
    ac_inc = os.path.join(ac_root, "src", "include")
    out_dir = os.path.join(ac_root, "build", "ndk-include-smoke")
    return ac_root, ndk, ac_bin, ac_inc, out_dir


NOT_SASC = ("inline", "inline4", "interfaces")


def list_headers(ndk, skip_inline):
    headers = []
    for root, dirs, files in os.walk(ndk):
        dirs.sort()
        # Keep walk stable; optionally prune GCC-only inline macros.
        if skip_inline:
            for d in NOT_SASC:
                if d in dirs:
                    dirs.remove(d)
        for name in sorted(files):
            if not name.endswith(".h"):
                continue
            full = os.path.join(root, name)
            rel = os.path.relpath(full, ndk).replace(os.sep, "/")
            headers.append(rel)
    return headers


# Headers that fail only because NDK3.2R4 ships an incomplete include set
# (not an AC bug). Keep the smoke green while still reporting them.
NDK_KNOWN_GAPS = {
    "pragmas/listview_pragmas.h": "missing clib/listview_protos.h in NDK3.2R4",
}


def compile_one(ac_bin, ac_inc, ndk, out_dir, rel, incs=None):
    safe = rel.replace("/", "__").replace(".", "_")
    src = os.path.join(out_dir, "t_%s.c" % safe)
    obj = os.path.join(out_dir, "t_%s.s" % safe)
    err = os.path.join(out_dir, "t_%s.err" % safe)
    with open(src, "w") as f:
        f.write("/* NDK Include_H smoke: <%s> (SAS/C path) */\n" % rel)
        f.write("#include <%s>\n" % rel)
        f.write("int ndk_smoke_anchor(void) { return 0; }\n")
    cmd = [
        ac_bin,
        "-c",
        "-q",
        "-f",
        "sasc",
    ] + ["-I" + d for d in (incs or [ndk])] + [
        "-I" + ac_inc,
        "-o",
        obj,
        src,
    ]
    with open(err, "w") as ef:
        rc = subprocess.call(cmd, stdout=ef, stderr=subprocess.STDOUT)
    return rc, err


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--skip-inline",
        action="store_true",
        help="Skip Include_H/inline (GCC macro stubs; not the SAS/C path)",
    )
    ap.add_argument(
        "--strict-ndk",
        action="store_true",
        help="Fail on known NDK packaging gaps too",
    )
    ap.add_argument(
        "--limit",
        type=int,
        default=0,
        help="Stop after N headers (0 = all)",
    )
    ap.add_argument(
        "--tcpip",
        action="store_true",
        help="Compile the Roadshow TCP/IP SDK headers instead",
    )
    args = ap.parse_args()

    ac_root, ndk, ac_bin, ac_inc, out_dir = repo_paths()
    incs = None
    trees = [ndk]
    if args.tcpip:
        net = os.path.join(os.path.dirname(ndk), "SANA+RoadshowTCP-IP")
        trees = [os.path.join(net, "netinclude"), os.path.join(net, "include")]
        incs = trees + [ndk]
        out_dir = out_dir + "-tcpip"
        args.skip_inline = True
    if not os.path.isfile(ac_bin):
        print("FAIL: missing host AC at %s (run make mac)" % ac_bin)
        return 1
    if not os.path.isdir(ndk):
        print("FAIL: missing NDK Include_H at %s" % ndk)
        return 1

    if not os.path.isdir(out_dir):
        os.makedirs(out_dir)

    headers = []
    for t in trees:
        headers += [(t, h) for h in list_headers(t, args.skip_inline)]
    if args.limit > 0:
        headers = headers[: args.limit]

    ok = 0
    fail = []
    crash = []
    gaps = []
    for i, (tree, rel) in enumerate(headers):
        rc, err = compile_one(ac_bin, ac_inc, ndk, out_dir, rel, incs)
        if rc == 0:
            ok += 1
            print("  OK  %s" % rel)
        elif (not args.strict_ndk) and rel in NDK_KNOWN_GAPS:
            gaps.append((rel, NDK_KNOWN_GAPS[rel]))
            print("  GAP  %s (%s)" % (rel, NDK_KNOWN_GAPS[rel]))
        elif rc < 0 or rc >= 128:
            crash.append((rel, rc, err))
            print("  CRASH(%d) %s" % (rc, rel))
        else:
            fail.append((rel, rc, err))
            print("  FAIL(%d) %s" % (rc, rel))

    if args.tcpip:
        # All of them at once with the C library, as a program would use
        # them, with ac.lib and with -cclib.
        src = os.path.join(out_dir, "t_all.c")
        with open(src, "w") as f:
            for h in ("stdio.h", "stdlib.h", "string.h", "time.h",
                      "errno.h", "signal.h", "exec/types.h"):
                f.write("#include <%s>\n" % h)
            for tree, rel in headers:
                if tree == trees[0]:
                    f.write("#include <%s>\n" % rel)
            f.write("#include <proto/exec.h>\n#include <proto/dos.h>\n"
                    "struct Library *SocketBase;\n"
                    "int f(void) { struct sockaddr_in a; int s;\n"
                    "  struct hostent *h = gethostbyname(\"x\");\n"
                    "  s = socket(AF_INET, SOCK_STREAM, 0);\n"
                    "  memset(&a, 0, sizeof a); a.sin_family = AF_INET;\n"
                    "  a.sin_port = htons(80);\n"
                    "  connect(s, (struct sockaddr *) &a, sizeof a);\n"
                    "  CloseSocket(s); return h != 0; }\n")
        # the installed AC:Include, which has proto/cclib.h for -cclib
        dist_inc = os.path.join(ac_root, "build", "dist", "AC", "Include")
        if not os.path.isdir(dist_inc):
            dist_inc = ac_inc
        for extra in ([], ["-cclib"]):
            name = "all headers together" + (" -cclib" if extra else "")
            err = os.path.join(out_dir, "t_all%s.err" % "".join(extra))
            cmd = [ac_bin, "-c", "-q"] + extra + ["-I" + d for d in incs] + [
                "-I" + dist_inc, "-o", os.path.join(out_dir, "t_all.s"), src]
            with open(err, "w") as ef:
                rc = subprocess.call(cmd, stdout=ef, stderr=subprocess.STDOUT)
            with open(err) as ef:
                noisy = ef.read().strip()
            headers.append((None, name))
            if rc == 0 and not noisy:
                ok += 1
                print("  OK  %s" % name)
            else:
                fail.append((name, rc, err))
                print("  FAIL(%d) %s" % (rc, name))

    print("--- %d / %d OK ---" % (ok, len(headers)))
    if gaps:
        print("NDK packaging gaps (ignored): %d" % len(gaps))
        for rel, why in gaps:
            print("  %s - %s" % (rel, why))
    if fail:
        print("FAIL count: %d" % len(fail))
        for rel, rc, err in fail[:25]:
            print("  %s" % rel)
            try:
                with open(err) as ef:
                    lines = [ln.strip() for ln in ef if "error" in ln.lower()]
                for ln in lines[:4]:
                    print("    %s" % ln)
            except IOError:
                pass
        if len(fail) > 25:
            print("  ... %d more" % (len(fail) - 25))
    if crash:
        print("CRASH count: %d" % len(crash))
        for rel, rc, err in crash[:10]:
            print("  %s (rc=%d)" % (rel, rc))
    if fail or crash:
        print("FAIL: NDK Include_H smoke")
        return 1
    print("PASS: NDK Include_H smoke")
    return 0


if __name__ == "__main__":
    sys.exit(main())
