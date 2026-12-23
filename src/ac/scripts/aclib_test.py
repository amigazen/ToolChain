#!/usr/bin/env python3
"""
ac.lib whole-program tests (make test-aclib).

Each src/unittest/aclib/t_*.c is built twice:
  - with AC + A68k + alink against build/aclib/c.o and ac.lib, then run
    on m68krun ("run" starts it at its entry as AmigaDOS would);
  - natively with the host C compiler and C library (TZ=UTC).
Standard output and the exit code must match.  m68krun also reports
exec memory still allocated when the program ended: it must be 0.

  python3 scripts/aclib_test.py [--cpu 68000|68020] [--keep] [t_name ...]
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AC = os.path.join(ROOT, "AC")
TOOLS = os.path.join(ROOT, "build", "host-tools")
ACLIB = os.path.join(ROOT, "build", "aclib")
INC = os.path.join(ROOT, "src", "include")
TESTS = os.path.join(ROOT, "src", "unittest", "aclib")


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True,
                          errors="backslashreplace", **kw)


def build_amiga(src, work, cpu, extra):
    base = os.path.join(work, "amiga")
    r = run([AC, "-q", "-I" + INC, "-cpu=%s" % cpu] + extra
            + ["-o", base + ".s", src])
    if r.returncode != 0:
        return None, "AC failed:\n" + r.stdout + r.stderr
    r = run([os.path.join(TOOLS, "A68k"), "-q", "-o" + base + ".o", base + ".s"])
    if r.returncode != 0:
        return None, "A68k failed:\n" + r.stdout + r.stderr
    r = run([os.path.join(TOOLS, "alink"), "FROM", os.path.join(ACLIB, "c.o"),
             base + ".o", "TO", base, "LIB", os.path.join(ACLIB, "ac.lib"),
             "quiet"])
    if r.returncode != 0 or not os.path.exists(base):
        return None, "alink failed:\n" + r.stdout + r.stderr
    return base, None


def run_amiga(prog, work, cpu, args):
    r = run([os.path.join(TOOLS, "m68krun"), "-c", str(cpu), prog],
            input="run %s\nquit\n" % " ".join(args), cwd=work)
    out = r.stdout
    m = re.search(r"^(exit rc=(-?\d+) cycles=(\d+) sp=(\w+) heap=(\d+)"
                  r"|exception .*|timeout .*)\n?\Z", out, re.M)
    if m is None:
        return out, None, "no exit line (m68krun rc=%d)\n%s" % (r.returncode, r.stderr)
    body = out[:m.start()]
    if not m.group(0).startswith("exit"):
        return body, None, m.group(0) + "\n" + r.stderr
    info = {"rc": int(m.group(2)), "cycles": int(m.group(3)),
            "sp": m.group(4), "heap": int(m.group(5))}
    return body, info, None


def run_native(src, work, args):
    exe = os.path.join(work, "native")
    r = run(["cc", "-w", "-o", exe, src])
    if r.returncode != 0:
        return None, None, "host cc failed:\n" + r.stderr
    env = dict(os.environ, TZ="UTC")
    r = run([exe] + args, cwd=work, env=env)
    return r.stdout, r.returncode, None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cpu", default="68000")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("tests", nargs="*")
    ap.add_argument("extra", nargs=argparse.REMAINDER)
    opt = ap.parse_args()
    names = opt.tests or sorted(f[:-2] for f in os.listdir(TESTS)
                                if f.startswith("t_") and f.endswith(".c"))
    failed = 0
    for name in names:
        src = os.path.join(TESTS, name + ".c")
        work = tempfile.mkdtemp(prefix="aclib_" + name + "_")
        args = ["one", "two words"] if name == "t_args" else []
        prog, err = build_amiga(src, work, opt.cpu, [])
        if err:
            print("FAIL %s: %s" % (name, err))
            failed += 1
            continue
        a_out, info, err = run_amiga(prog, work, opt.cpu, args)
        n_out, n_rc, nerr = run_native(src, work, args)
        problems = []
        if err:
            problems.append(err.strip())
        if nerr:
            problems.append(nerr.strip())
        if not problems:
            if a_out != n_out:
                a_l = a_out.splitlines()
                n_l = n_out.splitlines()
                for i in range(max(len(a_l), len(n_l))):
                    x = a_l[i] if i < len(a_l) else "<none>"
                    y = n_l[i] if i < len(n_l) else "<none>"
                    if x != y:
                        problems.append("line %d:\n  ac.lib: %s\n  host:   %s" % (i + 1, x, y))
                        if len(problems) > 8:
                            break
            if info["rc"] != n_rc:
                problems.append("exit code %d, host %d" % (info["rc"], n_rc))
            if info["sp"] != "ok":
                problems.append("stack not restored")
            if info["heap"] != 0:
                problems.append("%d bytes of exec memory left allocated" % info["heap"])
        size = os.path.getsize(prog)
        if problems:
            failed += 1
            print("FAIL %s (%s)" % (name, opt.cpu))
            for p in problems:
                print("  " + p.replace("\n", "\n  "))
        else:
            print("  ok %s (%s) %d bytes, %d cycles" % (name, opt.cpu, size, info["cycles"]))
        if not opt.keep:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("  kept " + work)
    if failed:
        print("%d of %d ac.lib tests failed" % (failed, len(names)))
        sys.exit(1)
    print("--- ac.lib tests OK (%s, %d programs) ---" % (opt.cpu, len(names)))


if __name__ == "__main__":
    main()
