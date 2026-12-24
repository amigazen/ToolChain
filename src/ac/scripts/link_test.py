#!/usr/bin/env python3
"""
link_test.py - AC LINK end to end on the host (make test-link).

  1. AC LINK hello.c (ac.lib runtime), run on m68krun: output and rc.
  2. Two units, one given as an object: AC LINK main.c util.o.
  3. The cc front end (AC run as "cc"): cc -o prog main.c util.c.
  4. AC LINK -cclib: links against cc.o + cclib.lib (a load file is
     written; m68krun has no cclib.library, so it is not run).

Needs make dist (build/dist/AC) and the host tools; the NDK headers for
the -cclib case are taken from ../../../../NDK/NDK3.2R4/Include_H.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
AC = os.path.join(ROOT, "AC")
TOOLS = os.path.join(ROOT, "build", "host-tools")
DIST = os.path.join(ROOT, "build", "dist", "AC")
INC = os.path.join(DIST, "Include")
NDK = os.path.normpath(os.path.join(ROOT, "..", "..", "..", "..", "NDK",
                                    "NDK3.2R4", "Include_H"))

HELLO = r'''
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
    char buf[64];
    sprintf(buf, "%s|%d|%ld", "hello", argc, strtol("123", 0, 10));
    printf("%s %u\n", buf, (unsigned) strlen(buf));
    return 3;
}
'''

MAIN = r'''
#include <stdio.h>
extern int twice(int);
int main(void) { printf("twice=%d\n", twice(21)); return 0; }
'''

UTIL = r'''
int twice(int x) { return x * 2; }
'''

# #pragma flibcall in the first of two C files: its entries were freed
# with that file and the second compile walked them (AC crashed).
FLIB = r'''
char *FBase;
char *ff(long);
#pragma flibcall FBase ff 6 901
long useff(long i) { return i ? (long) ff(i) : 21; }
'''

FLIBMAIN = r'''
#include <stdio.h>
extern long useff(long);
int main(void) { printf("ff=%ld\n", useff(0)); return 0; }
'''


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True,
                          errors="backslashreplace", **kw)


def m68krun(prog, cwd, args=""):
    r = run([os.path.join(TOOLS, "m68krun"), prog],
            input="run %s\nquit\n" % args, cwd=cwd)
    m = re.search(r"^exit rc=(-?\d+) cycles=\d+ sp=(\w+) heap=(\d+)", r.stdout, re.M)
    if m is None:
        return None, r.stdout + r.stderr
    return (int(m.group(1)), m.group(2), int(m.group(3))), r.stdout[:m.start()]


def write(d, name, text):
    with open(os.path.join(d, name), "w") as f:
        f.write(text)


def main():
    for p in (AC, os.path.join(DIST, "lib", "ac.lib"), os.path.join(TOOLS, "m68krun")):
        if not os.path.exists(p):
            print("missing %s (make mac dist host-tools)" % p)
            return 1
    env = dict(os.environ, AC_LIBDIR=os.path.join(DIST, "lib"))
    work = tempfile.mkdtemp(prefix="ac_link_")
    fails = 0
    try:
        write(work, "hello.c", HELLO)
        write(work, "main.c", MAIN)
        write(work, "util.c", UTIL)

        # 1. one file, ac.lib
        r = run([AC, "-q", "LINK", "-I" + INC, "-o", "hello", "hello.c"],
                cwd=work, env=env)
        res, out = (None, r.stdout + r.stderr) if r.returncode else \
            m68krun("hello", work, "a b")
        ok = res == (3, "ok", 0) and out == "hello|3|123 11\n"
        ok = ok and not os.path.exists(os.path.join(work, "hello.s"))
        print("  %s AC LINK hello.c" % ("ok" if ok else "FAIL"))
        if not ok:
            fails += 1
            print(out)

        # 2. object input
        r = run([AC, "-q", "-I" + INC, "-o", "util.s", "util.c"], cwd=work, env=env)
        r2 = run([os.path.join(TOOLS, "A68k"), "-q", "-outil.o", "util.s"], cwd=work)
        r3 = run([AC, "-q", "link", "-I" + INC, "-o", "two", "main.c", "util.o"],
                 cwd=work, env=env)
        res, out = (None, r3.stdout + r3.stderr) if r3.returncode else \
            m68krun("two", work)
        ok = res == (0, "ok", 0) and out == "twice=42\n"
        print("  %s AC LINK main.c util.o" % ("ok" if ok else "FAIL"))
        if not ok:
            fails += 1
            print(out)

        # 2b. two C files, the first with #pragma flibcall
        write(work, "flib.c", FLIB)
        write(work, "flibmain.c", FLIBMAIN)
        r = run([AC, "-q", "LINK", "-I" + INC, "-o", "flib", "flib.c", "flibmain.c"],
                cwd=work, env=env)
        res, out = (None, r.stdout + r.stderr + " rc=%d" % r.returncode) \
            if r.returncode else m68krun("flib", work)
        ok = res == (0, "ok", 0) and out == "ff=21\n"
        print("  %s AC LINK flib.c flibmain.c (#pragma flibcall)" % ("ok" if ok else "FAIL"))
        if not ok:
            fails += 1
            print(out)

        # 3. cc front end links unless -c
        cc = os.path.join(work, "cc")
        shutil.copy(AC, cc)
        os.chmod(cc, 0o755)
        r = run([cc, "-I" + INC, "-o", "prog", "main.c", "util.c"], cwd=work, env=env)
        res, out = (None, r.stdout + r.stderr) if r.returncode else \
            m68krun("prog", work)
        ok = res == (0, "ok", 0) and out == "twice=42\n"
        print("  %s cc -o prog main.c util.c" % ("ok" if ok else "FAIL"))
        if not ok:
            fails += 1
            print(out)

        # 4. -cclib links (not run: needs cclib.library)
        if os.path.isdir(NDK):
            r = run([AC, "-q", "LINK", "-cclib", "-I" + INC, "-I" + NDK,
                     "-o", "hellocc", "hello.c"], cwd=work, env=env)
            prog = os.path.join(work, "hellocc")
            ok = r.returncode == 0 and os.path.exists(prog)
            if ok:
                with open(prog, "rb") as f:
                    ok = f.read(4) == b"\x00\x00\x03\xf3"
            print("  %s AC LINK -cclib hello.c (link only)" % ("ok" if ok else "FAIL"))
            if not ok:
                fails += 1
                print(r.stdout + r.stderr)
        else:
            print("  skip AC LINK -cclib (no NDK at %s)" % NDK)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("link test: %s" % ("PASS" if fails == 0 else "%d FAILED" % fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
