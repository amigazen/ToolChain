# AC

AC is a freely distributable C99 compatible C compiler for Amiga, based on prior work by Matthew Brandt and Jeff Lydiatt, with compatibility to many features of Lattice and SAS/C.

The current version is **AC 4.1**. AC compiles C to Motorola 680x0 assembly in A68k syntax, for the 68000 to the 68040. It runs on AmigaOS, where it can compile itself, and on POSIX hosts such as macOS and Linux as a cross compiler. AC is written in ANSI C89, so it builds with SAS/C, with itself and with any modern C compiler.

See [CHANGELOG.md](CHANGELOG.md) for the full list of changes in each version and [IMPLEMENTATION_DEFINED.md](IMPLEMENTATION_DEFINED.md) for how AC resolves the C89 implementation-defined behaviours.

## Copyright and Distribution

**PDC Compiler 3.30 Copyright (C) 1989 Paul Petersen and Lionel Hummel.**
**PDC Software Distribution (C) 1989 Lionel Hummel and Paul Petersen.**

This code is freely redistributable upon the conditions that this notice remains intact and that modified versions of this file not be distributed as part of the PDC Software Distribution without the express consent of the copyright holders.

## Why a new C compiler?

In 2026 the Amiga has two C compilers that are still maintained: GCC and VBCC.

Much classic Amiga software was written for SAS/C (or its predecessor Lattice C), and SAS/C is still widely used. While SAS/C is not open source, it is readily available. SAS/C does have limitations:

* Variable declarations must always be at the start of blocks. Easily fixed, but frustrating, and a major obstacle to porting otherwise compatible cross-platform software.
* Incomplete C99 support - naturally, since SAS/C has not been updated in decades. Despite this, a surprising number of ANSI/ISO C99 features were already fully or partially implemented in SAS/C.
* Buggy CRT startup code - features such as stack size growth using the `__stack` global are broken and will result in memory leaks.
* No support for `long long` or 64-bit values, especially with primitive operators `+`, `*` and friends.
* While not strictly a limitation of the compiler, SAS/C's libc implementation, sc.lib, lacks many modern functions, most notably memory-safe string functions like `snprintf()`, and is frozen in time.
  * AC supports both a lightweight `ac.lib` Standard C Library and the more full-featured CCLib, as well as the `ma.lib` C99 libm, all from amigazen project.

AC aims to be a compiler for that SAS/C code which also accepts the C99-C23 features that matter when porting modern code, and which produces fast 68000 and 68020 code.

## AC Features

### C language
- **C89/C90** - The full language, with the implementation-defined choices documented in [IMPLEMENTATION_DEFINED.md](IMPLEMENTATION_DEFINED.md). `__STDC_VERSION__` is 199901.
- **C99**:
  - `long long` and `unsigned long long`, with every operator including the op-assign forms, `++`/`--` and `switch`.
  - `_Bool` and `<stdbool.h>`.
  - `//` comments.
  - Declarations after statements and in `for (int i = ...)`.
  - Variadic macros.
  - Designated initialisers (`.member =`, `[index] =`) and compound literals `(T){ ... }`.
  - `<stdint.h>` and `<inttypes.h>`.
- **C11/C23** - `static_assert`, `alignof`/`alignas`, `bool`/`true`/`false`, `nullptr`, `restrict`, `inline`, `noreturn`, `0b` binary literals, `'` digit separators and the iso646 spellings.
- **POSIX type names** - `size_t`, `ssize_t`, `off_t`, `mode_t` and `time_t` are built in.
- **Not supported** - Variable-length arrays, `_Complex`, threads and atomics (`__STDC_NO_VLA__`, `__STDC_NO_COMPLEX__`, `__STDC_NO_THREADS__` and `__STDC_NO_ATOMICS__` are defined).

### SAS/C and Lattice compatibility
- **Keywords** - `__asm`, `__regargs`, `__stdargs`, `__saveds`, `__far`, `__near`, `__chip`, `__fast`, `__interrupt`, `__aligned`, and `register __d0` ... `register __a6` parameters.
- **`__asm` register functions** - Each parameter can be given its own register, both when defining and when calling.
- **Register arguments** - `__regargs` and `-parms=register|both` (`@name` entry points, D0/D1/A0/A1), including calls through function pointers.
- **Pragmas** - `#pragma libcall`, `flibcall`, `syscall`, `tagcall` and `msg`, with SAS/C argument order. The NDK `proto/` headers work as with SAS/C (`__USE_SYSBASE` is defined).
- **Library bases** - A library base can be a local variable, which is how code that serves several tasks or library openers calls a shared library through its own base (`struct Library *SocketBase = conn->base;`).
- **Predefined macros** - `__SASC`, `_SASC`, `__SASC__`, `__VERSION__` (4) and `__REVISION__` (1), `_AMIGA`, `__AMIGA__`, `amiga`, `__amigaos__`, and `_M68000` ... `_M68040` according to `-cpu=`.
- **Options** - SAS/C-style spellings such as `CPU=68020`, `CODE=FAR` and `MATH=INLINE` are accepted.

### Code generation
- **CPUs** - 68000 to 68040 (`-cpu=`). 68020+ code uses 32-bit `muls.l`/`divs.l`/`divsl.l` and 32x32->64 multiplies.
- **Optimiser** (on by default):
  - Register allocation over D2-D7 and A2-A6, weighted by loop depth.
  - Inlining of small `static` functions.
  - Strength reduction of constant multiplies and divides.
  - Inline 64-bit arithmetic, and inline `memcpy`/`memset`/`abs`/`fabs`.
  - Peephole optimisation, and dropping of unused `static` functions.
- **Floating point** - Calls the AmigaOS `mathieee` libraries directly, as SAS/C does, with no maths link library. The libraries are opened automatically on first use. `<math.h>` functions are inline library calls.
- **Large programs** - `-code=far` for modules over 32K. Objects and stack frames can be larger than 64K.

## Using AC

### Toolchain

AC writes assembly source. A complete build uses:

- **AC** - the compiler (`ac` on the Amiga, `AC` on a POSIX host).
- **A68k 4.x** - the assembler (A68kEnh 3.01 + AmigaZen 4.01, from `github/a68k-amiga`). It accepts the 68020+ instructions and the `MACHINE` directive AC emits.
- **Alink** - the linker (Blink also works for most programs).
- **The C runtime** - cclib.library (shared) with AC's own startup code in `src/crt`:
  - `ac_start.o`, which must be linked first.
  - `ac_crt.o`, `ac_lvos.o`, `ac_lmath.o`, `ac_llmath.o`, `ac_fdopen.o` and `ac_fdtopen.o`.
  - `ac_ieee.lib`, which every program links. It holds the floating-point glue, the `<math.h>` functions and the string helpers.
  - The SDK's `amiga.lib`, and `math.lib` for the remaining maths extras.

```
ac -c -o hello.s hello.c
A68k -ohello.o hello.s
Alink WITH hello.with
```

`hello.with` lists the startup code first, then the program's objects, then the libraries. `src/Makefile` (target `hello-dos`) shows a complete example.

### Command-line options

```
Usage: AC [options] file...

    -c                Compile source files without linking
    -D name[=value]   Define a preprocessor symbol
    -E                Preprocess only
    -g                Generate debugging information
    -I directory      Add directory to include search path
    -o outfile        Specify output file name
    -O                Optimize code (default: ON, use -n to turn off)
    -U name           Undefine a preprocessor symbol
    -a                Annotate the assembler listing with source
    -b                Generate inline assembler for builtins
    -f reg            Use address register [4|5|6] as the frame pointer
    -f gcc|sasc|pdc   Select error output format
    -l                Create a source listing file
    -n                Turn off optimization
    -p [0|file]       Create or use precompiled header
    -q                Run quietly
    -r                Use library for integer math
    -rr / -rb / -rs   parameters=register / both / stack (default)
    -parms=mode       stack, register or both (also parameters=)
    -S                Enable stack checking
    -cpu=680x0        68000 (default), 68010, 68020, 68030 or 68040
                      (also cpu=, CPU=, -mcpu=, -m680x0)
    -code=far         Call functions in this file with jsr, not bsr
                      (SAS/C CODE=FAR: modules over 32K; default near)
    -math=inline      Call the IEEE maths libraries in place (default
                      when optimizing)
    -math=stub        Call the smaller .FD/.FS helpers instead
    -W error|no-error Treat warnings as errors, or not
    -W column|no-column
                      Show column numbers in messages, or not
    -W commentnest    Enable SAS/C nested block comments
    @file             Read more options from a file
    -?                This help information
```

`-L` and `-s` are accepted but not implemented. A failed compile exits with 20 (RETURN_FAIL) on AmigaOS and 1 on POSIX hosts. Messages use the GCC format `file:line:column: error: message` by default. When the compiler is invoked as `cc`, it takes gcc-style options.

### Headers and builtins

`src/include` holds AC's own headers. Including `<string.h>`, `<stdlib.h>` or `<math.h>` maps `memcpy`, `memset`, `abs`, `labs` and `fabs` to inline builtins, and the `<math.h>` functions to direct library calls. Define `AC_NO_BUILTINS` or `AC_NO_MATH_PRAGMAS` to turn these off.

On the Amiga, headers are searched in this order:
1. The cclib headers, `compinc/` and `include/`.
2. The `-I` directories, in order.
3. `include:`.

### Stack

AC needs a large stack. The Amiga build of `ac` declares a 256K stack.

## Building AC

### On a POSIX host (macOS, Linux)

From this directory:

```
make mac            # build ./AC
make test           # ASCII check + unit tests
make host-tools     # A68k 4.x, m68krun and Alink for the host
make test-exec      # run generated code on a 68000 and 68020 emulator
make selfhost       # AC compiles itself; the output is checked
```

### On the Amiga

From `src/`:
1. Build `ac` with SAS/C: `smake -f smakefile all`.
2. Build the runtime: `make cclib-crt`.
3. Self-host with GNU make:
   - `make selfhost-ac` (`ac` -> `ac-self`).
   - `make selfhost-self` (`ac-self` -> `ac-self2`).

The comments at the top of `src/Makefile` describe every target. The compiler is built with `-code=far` because some modules are over 32K.

## Testing

- **`make test`** - Compiles the unit tests in `src/unittest`. These cover C89, C99, C23 and the SAS/C extensions, including calling conventions and pragmas.
- **`make test-exec`** - Runs `src/unittest/exec/*.c` on the Musashi emulator (`tools/m68krun`) for the 68000 and the 68020. Each result is checked against a reference model, as is preservation of the callee-saved registers and stack balance.
- **`scripts/fuzz_expr.py`** - Compares random expressions compiled by AC with the host compiler's results.
- **Real code** - `scripts/mbedtls_selftest.py` and `scripts/mbedtls_tls_test.py` build Mbed TLS 4 with AC and run its self-tests and real TLS 1.2/1.3 handshakes on the emulator. `make test-bearssl` builds BearSSL, and `make test-ndk` compiles every NDK include.
- **`scripts/bench_host.py`** - Runs the Benchwork kernels and reports cycle counts.

## History

AC continues PDC, the Publicly Distributable C compiler:

- **Fish disk #110** - Gathered Charlie Gibb's assembler and Jeff Lydiatt's PDC port.
- **PDC 3.1** - Paul Petersen added floats and an integrated preprocessor, and fixed many bugs.
- **PDC 3.2** - Repackaging and maintenance release (limited distribution).
- **PDC 3.33** (1989) - ANSI preprocessor, function prototypes, structure passing and assignment, Lattice libcall pragmas, pre-compiled headers, inline builtins, stack checking and DBX debugging information.
- **AC 4.0** - Renamed and modernised by amigazen project:
  - C99 `long long`, `_Bool`, mixed declarations and variadic macros.
  - SAS/C keywords and pragmas.
  - GCC-style diagnostics, self-hosting, and a POSIX host build.
  - Fixes for the PDC 3.33 known bugs (`&` of char/short parameters, stack frames over 32K).
- **AC 4.1** - Builds Mbed TLS, AmiTLS and BearSSL:
  - C99 initialisers and compound literals.
  - SAS/C `__asm` register functions.
  - 68010-68040 targets.
  - Direct IEEE maths.
  - Inlining and a much faster code generator, verified by running the generated code under emulation.

PDC 3.33 shipped with the A68k assembler, the BLink linker, the CCX front end and the PDC.lib and Math.lib libraries. AC 4.1 uses A68k 4.x, Alink, cclib.library and its own runtime in `src/crt` instead.
