#!/usr/bin/env python3
"""Random assignments through nested pointers, AC against the host cc.

Each program stores mixed types (char to long long, float, double, structs)
through pointers held in memory, parameters, arrays and locals, in chains and
from calls, with few registers left over; the state is hashed after each
function.  Needs make dist and make host-tools.

Run from github/TCC/src/ac:
    python3 scripts/fuzz_assign.py [--seed N] [--count N] [--jobs N]
                                   [--cpu C] [--ac-exe AC]
The files of a program that goes wrong stay in build/fuzz-assign.
"""
import argparse, concurrent.futures, os, random, subprocess, sys

ap = argparse.ArgumentParser()
ap.add_argument("--ac-exe")
ap.add_argument("--seed", type=int, default=1); ap.add_argument("--count", type=int, default=100)
ap.add_argument("--jobs", type=int, default=6); ap.add_argument("--cpu", default="68020")
o = ap.parse_args()
A = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); AC = o.ac_exe or A + "/AC"; T = A + "/build/host-tools/"; L = A + "/build/dist/AC/lib/"
KEEP = A + "/build/fuzz-assign"
os.makedirs(KEEP, exist_ok=True)

HEAD = """#include <stdio.h>
typedef struct { int num, den; } Q;
typedef struct { short c[5]; } R;
typedef struct { int w[9]; } B;
typedef struct S {
    int i; unsigned u; long long l; short h; unsigned char b; signed char sb;
    unsigned short uh; float f; double d; Q q; R r; B big; unsigned long long ul;
    int a[8]; long long la[4]; short ha[8]; struct S *n, *m;
} S;
static S g[6]; static S *gp[6]; static int calls;
static unsigned long hh;
static void mix(long long v) { hh = (hh * 31 + (unsigned long) (v & 0xffff) + (unsigned long) ((v >> 16) & 0xffff) * 7
    + (unsigned long) ((v >> 32) & 0xffff) * 11 + (unsigned long) ((v >> 48) & 0xffff) * 13) & 0xffffffffUL; }
long long gl(int x) { calls++; return (long long) x * 0x10000001LL + calls; }
int gi(int x) { calls++; return x * 3 + calls; }
double gd(int x) { calls++; return (x & 1023) * 0.5; }
S *gs(int x) { calls++; return &g[(unsigned) x % 6]; }
Q gq(int x) { Q q; calls++; q.num = x; q.den = calls; return q; }
void setup(void) {
    int i, j;
    for (i = 0; i < 6; i++) {
        S *s = &g[i];
        s->i = i * 77 + 3; s->u = i * 99999; s->l = i * 0x100000007LL; s->h = i * 300; s->b = i * 50; s->sb = i * 20;
        s->uh = i * 9000; s->f = i; s->d = i * 2.5; s->q.num = i; s->q.den = i + 40; s->ul = i * 0x3000000005ULL;
        for (j = 0; j < 5; j++) s->r.c[j] = i * j; for (j = 0; j < 9; j++) s->big.w[j] = i * j + 1;
        for (j = 0; j < 8; j++) s->a[j] = i * 10 + j, s->ha[j] = i + j; for (j = 0; j < 4; j++) s->la[j] = i * 0x200000003LL + j;
        s->n = &g[(i + 1) % 6]; s->m = &g[(i + 4) % 6]; gp[i] = s;
    }
}
void show(int k) {
    int i, j; hh = 0;
    for (i = 0; i < 6; i++) { S *s = &g[i];
        mix(s->i); mix(s->u); mix(s->l); mix(s->h); mix(s->b); mix(s->sb); mix(s->uh); mix((long long) (s->f * 4)); mix((long long) (s->d * 4));
        mix(s->q.num); mix(s->q.den); mix(s->ul); for (j = 0; j < 5; j++) mix(s->r.c[j]); for (j = 0; j < 9; j++) mix(s->big.w[j]);
        for (j = 0; j < 8; j++) { mix(s->a[j]); mix(s->ha[j]); } for (j = 0; j < 4; j++) mix(s->la[j]); mix(gp[i] - g); mix(s->n - g); }
    printf("%d %08lx %d\\n", k, hh, calls);
}
"""
def gen(seed):
    R = random.Random(seed)
    def ptr(d=0):
        c = R.random()
        if c < .34 or d > 2: return R.choice(["s", "t", "v", "w"])
        if c < .5: return R.choice(["(*pp)", "(*qq)", "pp[1]", "qq[%d]" % R.randrange(3)])
        if c < .62: return "pp[%s & 3]" % R.choice("ijk")
        if c < .70: return "gp[%s & 3]" % R.choice("ijk")
        if c < .76: return "gs(%s)" % R.choice("ijk")
        return ptr(d + 1) + "->" + R.choice("nm")
    def idx(n): return R.choice([str(R.randrange(n)), "%s & %d" % (R.choice("ijk"), n - 1), "%s->i & %d" % (ptr(2), n - 1)])
    def ilv():
        p = ptr(); c = R.randrange(10)
        return p + "->" + ("i u h b sb uh l l ul ul".split()[c] if R.random() < .7 else
                           R.choice(["a[%s]" % idx(8), "la[%s]" % idx(4), "ha[%s]" % idx(8), "q.num", "q.den", "r.c[%s]" % idx(4)]))
    def flv(): return ptr() + "->" + R.choice("fd")
    def rv(d=0):
        c = R.random()
        if c < .5 or d > 2: return ilv()
        if c < .56: return R.choice("ijk")
        if c < .60: return str(R.randrange(-9, 70000))
        if c < .66: return "gl(%s)" % R.choice("ijk")
        if c < .71: return "gi(%s)" % ilv_int(d)
        if c < .76: return "(int) ((unsigned) (%s) %s %d)" % (rv(d + 1), R.choice([">>", "<<"]), R.randrange(0, 31))
        if c < .82: return "(int) ((unsigned long long) %s >> %d)" % (R.choice(["%s->l", "%s->ul", "%s->la[1]"]) % ptr(), R.randrange(1, 63))
        if c < .86: return "(%s ? %s : %s)" % (rv(d + 1), rv(d + 1), rv(d + 1))
        # unsigned arithmetic: no overflow
        return "(%s) ((unsigned long long) (%s) %s (unsigned long long) (%s))" % (
            R.choice(["int", "unsigned", "short", "long long", "unsigned char"]), rv(d + 1), R.choice("+-*&|^"), rv(d + 1))
    def ilv_int(d): return "(int) (%s & 0xffff)" % rv(d + 1)
    def st(d=0):
        c = R.random()
        if c < .42: s = "%s = %s;" % (ilv(), rv())
        elif c < .54: s = "%s = %s = %s;" % (ilv(), ilv(), rv())
        elif c < .64: s = "%s %s= %s;" % (ilv(), R.choice("+-^|&"), rv(1))
        elif c < .72:
            f = R.choice(["q", "q", "r", "big"])
            v = {"q": "lq", "r": "lr", "big": "lb"}[f]
            e = [ptr() + "->" + f for _ in range(R.randrange(1, 4))] + [R.choice([v, ptr() + "->" + f, "gq(i)" if f == "q" else v])]
            s = " = ".join(e) + ";"
        elif c < .76: s = "%s = %s->%s;" % ({"q": "lq", "r": "lr", "big": "lb"}[(f := R.choice(["q", "r", "big"]))], ptr(), f)
        elif c < .84: s = "%s = %s;" % (flv(), R.choice([flv(), "gd(i)", "(float) (%s->i & 255)" % ptr(), "%s + %s" % (flv(), flv())]))
        elif c < .88: s = "%s = %s;" % (R.choice(["v", "w", "gp[%s & 3]" % R.choice("ijk")]), ptr())
        elif c < .92: s = "%s = %s & 0xffff;" % (R.choice("ijk"), rv(1))
        elif d < 2: s = "if (%s %s %s) { %s }" % (rv(1), R.choice(["<", "==", "!=", ">="]), rv(1), " ".join(st(d + 1) for _ in range(2)))
        else: s = "%s++;" % ilv()
        # more than one call in a statement: the order is not defined
        if d == 0 and sum(s.count(x) for x in ("gl(", "gi(", "gd(", "gs(", "gq(")) > 1: return st(d)
        if d and any(x in s for x in ("gl(", "gi(", "gd(", "gs(", "gq(")): return st(d)
        return s
    fs = []
    N = 5
    for n in range(N):
        body = "\n    ".join(st() for _ in range(R.randrange(4, 10)))
        extra = R.randrange(0, 6)
        ex = "".join("    int x%d = i + %d;\n" % (e, e) for e in range(extra))
        us = "".join("    x%d ^= s->i + x%d;\n" % (e, (e + 1) % extra) for e in range(extra)) * 2
        rt = " + ".join(["i"] + ["(x%d & 255)" % e for e in range(extra)])
        fs.append("int f%d(S **pp, S **qq, S *s, S *t, int i, int j)\n{\n    S *v = s->n, *w = t->m; Q lq; R lr; B lb; int k = i ^ j;\n%s"
                  "    lq = s->q; lr = t->r; lb = v->big;\n%s    %s\n%s    return %s;\n}\n" % (n, ex, us, body, us, rt))
    calls = "".join("    setup(); printf(\"%%d\\n\", f%d(gp + 1, gp + 2, &g[%d], &g[%d], %d, %d)); show(%d);\n"
                    % (n, R.randrange(6), R.randrange(6), R.randrange(60), R.randrange(60), n) for n in range(N))
    return HEAD + "\n".join(fs) + "int main(void)\n{\n" + calls + "    return 0;\n}\n"

def run(cmd, **k):
    try: p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20, **k)
    except subprocess.TimeoutExpired: return -1, "timeout"
    return p.returncode, p.stdout.decode("latin-1")

def one(seed):
    b = "%s/%d" % (KEEP, seed); open(b + ".c", "w").write(gen(seed))
    def done(r):
        if r is None:
            for x in ".c .s .o .with .h1 .amiga".split():
                if os.path.exists(b + x): os.remove(b + x)
        return seed, r
    rc, m = run(["cc", "-w", "-O0", "-fwrapv", "-o", b + ".h1", b + ".c"])
    if rc: return done("HOST " + m[:300])
    rc, want = run([b + ".h1"])
    if rc: return done(None)
    rc, m = run([AC, "-q", "-c", "-code=far", "-cpu=" + o.cpu, "-I" + A + "/src/include", "-o", b + ".s", b + ".c"])
    if rc or not os.path.exists(b + ".s"): return done("AC " + m[-300:])
    rc, m = run([T + "A68k", "-q0", "-o" + b + ".o", b + ".s"])
    if rc: return done("A68k " + m[-300:])
    open(b + ".with", "w").write("FROM %sc.o\nFROM %s.o\nLIBRARY %sac.lib\nTO %s.amiga\nNODEBUG\n" % (L, b, L, b))
    rc, m = run([T + "alink", "WITH", b + ".with"])
    if rc: return done("alink " + m[-300:])
    rc, got = run([T + "m68krun", "-c", o.cpu, b + ".amiga"], input=b"run\nquit\n")
    w = [l for l in want.split("\n") if l]; g = [l for l in got.split("\n") if l]
    if any(x not in g for x in w):
        bad = [i // 2 for i, x in enumerate(w) if x not in g]
        return done("WRONG in f" + ",f".join(map(str, sorted(set(bad)))))
    return done(None)

bad = 0
with concurrent.futures.ThreadPoolExecutor(o.jobs) as ex:
    for seed, r in ex.map(one, range(o.seed, o.seed + o.count)):
        if r: bad += 1; print(seed, r, flush=True)
print("%d programs, %d bad" % (o.count, bad))
sys.exit(bad != 0)
