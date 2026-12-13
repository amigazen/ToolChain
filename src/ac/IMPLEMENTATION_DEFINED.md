# AC implementation-defined behavior (ANSI C89 / C90)

This document records how **AC 4.1** resolves the areas listed in ANSI X3J11
F.3 / ISO C90 Annex G, aligned with **SAS/C 6.x** on Amiga where that is
the product target (see SASC6V1 Appendix 3).

**Dialect:** ANSI C89/C90 language (`__STDC__` 1). Default preprocessor is
ANSI-style (`#` / `##`), equivalent to SAS/C `nooldpp`. Trigraphs and nested
comments are off by default.

**Out of scope here:** Chapter 11 Amiga extensions, full libc (F.3.14), locale
(F.3.15), and C99/C23 features (tracked separately in `TODO.md`).

---

## F.3.1 Translation

Diagnostics are printed to the diagnostic stream (stderr / console). Current
shapes include a GCC-like `file:line:col:` line and/or a legacy
"Errors in line N" block. A dedicated AC one-line format is planned but
parked; see `TODO.md` section 1.5.

## F.3.2 Environment

AC targets a **hosted** AmigaOS environment when linked with the cclib CRT
(`crt/`). `main` receives `(argc, argv)` in the usual C fashion. Workbench
`WBStartup` is not part of the language MVP.

Runtime requires **cclib.library** with distinct `stdin` / `stdout` /
`stderr` `FILE*` objects (shared underlying `FileDesc` when Shell
`ErrorOutput` equals `Output`). The CRT rejects an older library that
still aliases `stdout` and `stderr` as one pointer.

## F.3.3 Identifiers

| Item | AC behavior |
|------|-------------|
| Significant length | Up to `MAX_ID` (64) characters stored |
| Case | Significant for all identifiers (internal and external) |
| External linkage | Same spelling significance as internal (no forced uppercasing) |

## F.3.4 Characters

| Item | AC behavior |
|------|-------------|
| Source / execution set | 8-bit Amiga character set (Latin-1 / ISO-8859-1 style); 1:1 mapping |
| Plain `char` | **Signed** (`bt_char`), matching SAS/C default (`nouchar`) |
| `signed char` / `unsigned char` | Distinct types, size 1 |
| Wide characters | Not a C89 MVP focus; wide APIs are library concerns |
| UTF-8 in source | **Warned** (once per line); multi-byte sequences skipped so modern-editor files still compile. Prefer Latin-1 or ASCII for Amiga-native text. UTF-8 BOM at file start is stripped with the same warning. Identifiers remain ASCII. String/character literals may contain Latin-1 bytes. No UTF-8 identifiers, `u8` strings, or Unicode console I/O in MVP |

## F.3.5 Integers

| Item | AC behavior |
|------|-------------|
| Representation | Two's complement |
| `sizeof(char)` | 1 |
| `sizeof(short)` | 2 |
| `sizeof(int)` | 4 (same as `long`; SAS/C default `nosint`) |
| `sizeof(long)` | 4 |
| `sizeof(pointer)` | 4 |
| Signed `>>` | **Arithmetic** (68000 `asr`) |
| Unsigned `>>` | **Logical** (68000 `lsr`) |
| Signed `%` / `/` | Remainder sign follows **dividend** (SAS F.3.5); division truncates toward zero for positive operands as usual |
| Narrowing conversions | High bytes discarded; bit pattern of remaining bytes unchanged |

## F.3.6 Floating-point

| Item | AC behavior |
|------|-------------|
| Default format | IEEE (Amiga soft-float / IEEE libs via CRT `_math`) |
| `float` | 32-bit IEEE single |
| `double` / `long double` | 64-bit IEEE double (`long double` is `double`) |
| Float args | Widened to `double` at call sites (K&R / cclib convention) |

FFP (`math=ffp`) is not the AC default.

## F.3.7 Arrays and pointers

| Item | AC behavior |
|------|-------------|
| Pointer to/from integer | Via full 32-bit bit pattern (`unsigned long` / `long` sized) |
| Array parameters | Adjusted to pointers; `sizeof` on such a parameter is pointer width (4) |
| Max object size | Limited by 32-bit addresses and frame / BSS sizing |

## F.3.8 Registers

`register` is accepted as a storage-class hint. AC does not guarantee
SAS/C's exact "N integer / M pointer / K FP" register allocation counts.
SAS/C register keywords (`__d0`..`__a6`, `__regargs`) are **Chapter 11**
(parse may exist; call codegen is post-MVP).

## F.3.9 Structures, unions, enumerations, bit-fields

| Item | AC behavior |
|------|-------------|
| `char` members | May sit at any byte offset |
| Other scalar members | Aligned to an **even** boundary (`AL_SHORT`/`AL_LONG`/`AL_POINTER` = 2) |
| Struct / union overall | Align to most restrictive member (minimum even for typical structs) |
| Padding at end | Yes, to the structure's alignment |
| Bit-field order | **Left to right** in the storage unit (MSB first on big-endian m68k) |
| Bit-fields cross units | No � a field that does not fit starts a new unit |
| Zero-width bit-field | Forces alignment to the next unit |
| `int` bit-fields | Treated as **unsigned** for packing/access (SAS F.3.9) |
| Enumeration type | **`int` (4 bytes)**; sized enums (`char enum`, ...) are Chapter 11 |

## F.3.10 Qualifiers

`volatile`: any reference is treated as an access for codegen purposes (no
extra elision of volatile loads/stores beyond normal AC rules).
`const`: enforced in the type system for assignment / qualification.

## F.3.11 Declarators

No fixed low limit on declarator nesting beyond available memory / table
sizes.

## F.3.12 Statements

No fixed low limit on the number of `case` labels beyond memory.

## F.3.13 Preprocessing directives

| Item | AC behavior |
|------|-------------|
| `#if` character constants | Same values as in execution (plain `char` may be negative) |
| `#include "file"` | 1) current directory / literal path  2) directory of the including file  3) `-I` list  4) `INCLUDE:` (or host `INCLUDE` macro) |
| `#include <file>` | 1) `-I` list  2) `INCLUDE:` � **cwd and including-file dir are skipped** |
| Include name mapping | None � string is passed to the file system |
| `__FILE__` / `__LINE__` / `__DATE__` / `__TIME__` | Defined |
| `__STDC__` | `1` |
| `__STDC_VERSION__` | `199409` (C95 version macro as decimal; language MVP remains C89/C90) |
| `#` / `##` | Supported (string-level implementation; full token PP is a follow-up) |
| Trigraphs | Off by default |
| Nested `/* */` | Off by default (`-Wcommentnest` enables SAS-style nesting) |

---

## Related files

- Compiler: `src/Decl.c` (`alignment`, enums), `src/PreProc.c` (`doinclude`),
  `src/Expr.c` / `src/GenCode.c` (shifts), `src/include/stdarg.h`
- Tests: `src/unittest/ac_tests.c`, `src/unittest/test_c89_*.c`
- Roadmap: `TODO.md` (MVP section)

## Revision

- 2026-08-28 � Initial AC F.3.1�F.3.13 language notes for SAS/C ANSI parity MVP.
- 2026-08-28 � Enumerations documented/implemented as 4-byte `int`; struct pad test noted.
