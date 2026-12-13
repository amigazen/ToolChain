#!/usr/bin/env python3
"""
Validate PDC/AC m68k assembly (.s) without A68k.

A68k rejects (d16,An) and (d16,PC) displacements outside -32768..32767.
This script flags those plus known ac-self "393216 poison" patterns.
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass
from pathlib import Path

# 680x0 short displacement limit for (d16,An) / (d16,PC).
DISP_MIN = -32768
DISP_MAX = 32767

# Known bad constants from ac-self codegen regressions.
POISON_IMM = frozenset(
    {
        393216,
        393218,
        393220,
        524288,
        524292,
        131072,
        131080,
        131082,
        131084,
        -65536,
        -65540,
        -65544,
        -65546,
    }
)

DISP_RE = re.compile(
    r"(?<![\w$#])(-?\d+)\(\s*(A[0-7]|PC)\s*\)",
    re.IGNORECASE,
)

IMM_RE = re.compile(r"#(-?\d+)")
PEA_NUM_RE = re.compile(r"\bpea\s+(-?\d+)\b", re.IGNORECASE)


@dataclass
class Issue:
    path: Path
    line_no: int
    kind: str
    value: int
    text: str

    def format(self) -> str:
        return f"{self.path}:{self.line_no}: {self.kind} {self.value}: {self.text.rstrip()}"


def check_line(path: Path, line_no: int, line: str, poison_only: int) -> list[Issue]:
    issues: list[Issue] = []
    stripped = line.split(";")[0].strip()
    if not stripped or stripped.endswith(":"):
        return issues

    for m in DISP_RE.finditer(stripped):
        val = int(m.group(1))
        if val < DISP_MIN or val > DISP_MAX:
            issues.append(
                Issue(path, line_no, "invalid displacement", val, stripped)
            )
        elif val in POISON_IMM or abs(val) >= 65536:
            issues.append(
                Issue(path, line_no, "suspicious displacement", val, stripped)
            )

    for m in IMM_RE.finditer(stripped):
        val = int(m.group(1))
        if val in POISON_IMM:
            issues.append(
                Issue(path, line_no, "poison immediate", val, stripped)
            )

    m = PEA_NUM_RE.search(stripped)
    if m:
        val = int(m.group(1))
        if val in POISON_IMM:
            issues.append(
                Issue(path, line_no, "poison pea", val, stripped)
            )
        elif not poison_only and val > 1024:
            issues.append(
                Issue(path, line_no, "suspicious pea size", val, stripped)
            )

    return issues


def check_makenode(path: Path, text: str) -> list[str]:
    """Expr.s _makenode should use pea 16, not folded sizeof poison."""
    notes: list[str] = []
    if path.name != "Expr.s":
        return notes
    in_makenode = False
    for line_no, line in enumerate(text.splitlines(), 1):
        s = line.strip()
        if s.startswith("_makenode:"):
            in_makenode = True
            continue
        if in_makenode:
            if s.startswith("_") and not s.startswith("_makenode"):
                break
            if re.search(r"\bpea\b", s, re.I):
                if "pea\t16" not in s and "pea 16" not in s:
                    notes.append(
                        f"{path}:{line_no}: _makenode pea should be 16, got: {s}"
                    )
                break
    return notes


def validate_file(path: Path, poison_only: int) -> tuple[list[Issue], list[str]]:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        return [], [f"{path}: read error: {exc}"]

    issues: list[Issue] = []
    for line_no, line in enumerate(text.splitlines(), 1):
        issues.extend(check_line(path, line_no, line, poison_only))
    notes = check_makenode(path, text)
    return issues, notes


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate m68k assembly for A68k-displacement and poison patterns."
    )
    parser.add_argument(
        "paths",
        nargs="+",
        type=Path,
        help=".s files or directories (searched recursively for *.s)",
    )
    parser.add_argument(
        "--quiet",
        action="store_true",
        help="Only print summary line",
    )
    parser.add_argument(
        "--poison-only",
        action="store_true",
        help="Only fail on poison immediates/displacements and _makenode pea 16",
    )
    args = parser.parse_args()

    files: list[Path] = []
    for p in args.paths:
        if p.is_dir():
            files.extend(sorted(p.rglob("*.s")))
        elif p.is_file():
            files.append(p)
        else:
            print(f"skip missing path: {p}", file=sys.stderr)

    if not files:
        print("validate_m68k_asm: no .s files found", file=sys.stderr)
        return 2

    all_issues: list[Issue] = []
    all_notes: list[str] = []
    poison_only = 1 if args.poison_only else 0
    for f in files:
        issues, notes = validate_file(f, poison_only)
        all_issues.extend(issues)
        all_notes.extend(notes)

    if not args.quiet:
        for issue in all_issues:
            print(issue.format())
        for note in all_notes:
            print(note)

    bad = len(all_issues) + len(all_notes)
    print(
        f"validate_m68k_asm: {len(files)} file(s), "
        f"{len(all_issues)} displacement/immediate issue(s), "
        f"{len(all_notes)} semantic note(s)"
    )
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
