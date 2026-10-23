#!/usr/bin/env python3
"""Prove .ldivs/.lmuls do not bury the helper result under a D0 spill.

The bug: after jsr, temp_data() could emit move.l D0,-(A7) on top of
the quotient.  The following pop read the spill; addq dropped the
real result.  A 0 quotient became horizon or w/10, then x/step
took vector 5.

Pass: each jsr .ldivs/.ldivu/.lmuls/.lmulu/.lmods/.lmodu is followed
by move.l (A7)+,<ea> where <ea> is not -(A7), then addq/add #4,A7.
Fail: spill, same-reg nop, 16-bit divs/divu, or a helper with no pop.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

HELPERS = (".ldivs", ".ldivu", ".lmuls", ".lmulu", ".lmods", ".lmodu")
HELPER_RE = re.compile(
    r"^\s+(?:jsr|bsr)\s+(" + "|".join(re.escape(h) for h in HELPERS) + r")\b",
    re.IGNORECASE,
)
WORD_DIV_RE = re.compile(r"^\s+(divs|divu)(?:\.\w+)?\b", re.IGNORECASE)
POP_RE = re.compile(
    r"^\s+move\.l\s+\(A7\)\+\s*,\s*(\S+)\s*$",
    re.IGNORECASE,
)
ADDQ4_RE = re.compile(
    r"^\s+add(?:q)?\.(?:w|l)\s+#4\s*,\s*A7\s*$",
    re.IGNORECASE,
)
SPILL_RE = re.compile(
    r"^\s+move\.l\s+D[01]\s*,\s*-\(A7\)\s*$",
    re.IGNORECASE,
)


def real_lines(text: str) -> list[tuple[int, str]]:
    out: list[tuple[int, str]] = []
    for i, raw in enumerate(text.splitlines(), 1):
        line = raw.split(";")[0].rstrip()
        if not line.strip():
            continue
        out.append((i, line))
    return out


def check(path: Path) -> list[str]:
    lines = real_lines(path.read_text())
    errors: list[str] = []
    nhelp = 0
    for idx, (lineno, line) in enumerate(lines):
        mdiv = WORD_DIV_RE.match(line)
        if mdiv:
            errors.append(
                f"{path}:{lineno}: 16-bit {mdiv.group(1)} "
                f"(C long must use .ldivs/.ldivu): {line.strip()}"
            )
        if not HELPER_RE.match(line):
            continue
        nhelp += 1
        if idx + 2 >= len(lines):
            errors.append(f"{path}:{lineno}: helper with no pop/addq: {line.strip()}")
            continue
        n1 = lines[idx + 1][1]
        n2 = lines[idx + 2][1]
        if SPILL_RE.match(n1):
            errors.append(
                f"{path}:{lineno}: D0/D1 spill on helper result: {n1.strip()}"
            )
            continue
        pop = POP_RE.match(n1)
        if pop is None:
            errors.append(
                f"{path}:{lineno}: expected move.l (A7)+,<ea> after helper, "
                f"got: {n1.strip()}"
            )
            continue
        dest = pop.group(1)
        if dest.upper() == "-(A7)":
            errors.append(
                f"{path}:{lineno}: helper pop destination is TOS: {n1.strip()}"
            )
            continue
        if not ADDQ4_RE.match(n2):
            errors.append(
                f"{path}:{lineno}: expected addq #4,A7 after helper pop, "
                f"got: {n2.strip()}"
            )
    if nhelp == 0:
        errors.append(f"{path}: no .ldivs/.lmuls helpers (test did not exercise them)")
    return errors


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print("usage: check_lmath_helper.py file.s [file.s ...]", file=sys.stderr)
        return 2
    errors: list[str] = []
    for arg in argv[1:]:
        path = Path(arg)
        if not path.is_file() or path.stat().st_size == 0:
            errors.append(f"{path}: missing or empty assembly")
            continue
        errors.extend(check(path))
    if errors:
        for e in errors:
            print(f"FAIL {e}")
        return 1
    for arg in argv[1:]:
        print(f"ok {arg}: helper result popped before any spill")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
