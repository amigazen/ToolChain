# AC

AC is a freely distributable C99 compatible C compiler for Amiga, based on prior work by Matthew Brandt and Jeff Lydiatt, with compatibility to many features of Lattice and SAS/C.

The current version is **AC 4.1**. AC compiles C to Motorola 680x0 assembly in A68k syntax, for the 68000 to the 68040. It runs on AmigaOS, where it can compile itself, and on POSIX hosts such as macOS and Linux as a cross compiler. AC is written in ANSI C89, so it builds with SAS/C, with itself and with any modern C compiler.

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
- **C89/C90** - `__STDC_VERSION__` is 199901.
- **C99**:
  - `long long` and `unsigned long long`, with every operator including the op-assign forms, `++`/`--` and `switch`.
  - `_Bool` and `<stdbool.h>`.
  - `//` comments.
  - Declarations after statements and in `for (int i = ...)`.
  - Variadic macros.
  - Designated initialisers (`.member =`, `[index] =`, nested and in any order) and compound literals `(T){ ... }`, `(T[]){ ... }`, at file scope too.
  - `__func__` and `_Pragma`.
  - `<stdint.h>` and `<inttypes.h>`.
- **C11/C23** - `static_assert`, `alignof`/`alignas`, `bool`/`true`/`false`, `nullptr`, `restrict`, `inline`, `noreturn`, `0b` binary literals, `'` digit separators.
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
- **`__chip` and `__attribute__((chip))`** - chip-memory data goes in CHIP-flagged hunks; GCC attributes `chip`, `far`, `near`, `fast` map to the SAS/C keywords, other attributes are ignored.
- **GCC keyword spellings** - `typeof`/`__typeof__` (C23), `__inline__`, `__const__`, `__volatile__`, `__signed__`, `__restrict__`, `__alignof__` and `__extension__` are accepted; AC does not define `__GNUC__`.
- **Implicit declarations** - a call to an undeclared function warns; `-Wno-implicit-function-declaration` turns that off.
- **`ERRORREXX`** - On AmigaOS, `AC ERRORREXX file.c` sends every error and warning to the `acmsg` message browser (`src/acmsg`; as `newbld` / `newmsg` commands to its `SC_SCMSG` ARexx port, the port and commands of SAS/C's `scmsg`), so editors, IDEs and debuggers that work with `sc` and `scmsg` (TurboText, CygnusEd, GoldED, SE and others) can step through AC's diagnostics. The message numbers are AC's own. `acmsg` is started on the first message if it is not running (SAS/C's `scmsg` is used if that is all there is). The messages are still printed on the console. The POSIX host build accepts the option and ignores it.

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
    -math=68881       Use FPU instructions (68881/68882, 68040, 68080);
                      implies -cpu=68020 (also MATH=68881, -m68881).
                      Like SAS/C, results stay in FP0 at FPU precision
                      within an expression.
    -fpstrict         With -math=68881: round every result to its C type
                      (bit-identical to the soft-float build).
                      Doubles are still returned in D0:D1, so FPU code
                      links with libraries built without it
    -defer=KB         Compiler memory for holding functions back until
                      the end of the file, so that functions defined
                      later can be inlined into them (default 128;
                      more for big files on big-memory machines; 0 off)
    -W error|no-error Treat warnings as errors, or not
    -W column|no-column
                      Show column numbers in messages, or not
    -W commentnest    Enable SAS/C nested block comments
    LINK              Assemble with A68k and link with ALink after
                      compiling; -o names the program (also -link)
    CCLIB             Use the cclib.library runtime instead of ac.lib;
                      defines __CCLIB__ (also -cclib)
    errorrexx         Send diagnostics to the acmsg message browser
                      (SAS/C ERRORREXX; AmigaOS build; also errrexx,
                      -errorrexx; noerrorrexx turns it off)
    @file             Read more options from a file
    -?                This help information
```

`-L` and `-s` are accepted but not implemented. A failed compile exits with 20 (RETURN_FAIL) on AmigaOS and 1 on POSIX hosts. Messages use the GCC format `file:line:column: error: message` by default. When the compiler is invoked as `cc`, it takes gcc-style options.

### Runtimes and linking

AC has two C runtimes. Both use the same standard headers in `AC:Include`.

- **ac.lib** (the default) is a small static C99 library that is part of AC. Its start-up, `AC:lib/c.o`, works like SAS/C's `c.o`: CLI arguments, Workbench start, `exit` and `atexit`. It has no other start-up features. Programs need no shared library. Only AC can use it.
- **cclib.library** (`CCLIB` / `-cclib`) is the shared C library, which SAS/C and gcc programs can use too. AC links `AC:lib/cc.o` and `AC:lib/cclib.lib` (the start-up, the stack stubs for every cclib function, and the compiler helpers). `__CCLIB__` is defined, and the headers then declare cclib's functions and types.

`LINK` compiles each C file, assembles it, and links the program. It deletes the `.s` files it writes.

```
AC LINK hello.c                       ; -> hello, ac.lib runtime
AC LINK CCLIB -o tool main.c util.o   ; -> tool, cclib.library runtime
cc -o hello hello.c                   ; the cc front end links unless -c or -E
```

The link line is `ALink FROM AC:lib/c.o (or cc.o) objects TO program LIB user-libraries [AC:lib/ma.lib] AC:lib/ac.lib (or cclib.lib) [AC:lib/amiga.lib]`. `ma.lib` and `amiga.lib` are used only when they are present (`make dist` builds `ma.lib` from the ma.lib repository next to TCC). Inputs ending in `.o` or `.lib` go straight to the linker. `.s` inputs are assembled. With `cc`, `-lNAME` adds `AC:lib/NAME.lib`. On a POSIX host, `AC_LIBDIR`, `AC_A68K` and `AC_ALINK` override the library directory and tools; the defaults are `build/dist/AC/lib` and `build/host-tools`.

### Installing on the Amiga

`make dist` builds the distribution in `build/dist/AC`, and `make install` puts it in `AC:`. Both work on the host (from this directory) and on the Amiga (from `src/`, see [Building AC](#on-the-amiga)):

| Directory | Contents |
|---|---|
| `AC:C/` | `AC`, `A68k`, `ALink` |
| `AC:lib/` | `c.o`, `ac.lib`, `ac_ieee.lib`, `cc.o`, `cclib.lib`, `ma.lib` |
| `AC:Include/` | the standard C headers, and cclib.library's own headers (`proto/`, `clib/`, `pragmas/`, `libraries/`, POSIX headers) |

If you built it with `make dist`, copy it to the Amiga. `AC:` is the only assign. In `S:SDK-Startup` (ToolKit's AC section) or `S:User-Startup`:

```
Assign >NIL: AC: Dev:AC
Path >NIL: AC:C ADD
```

### Headers and builtins

`src/include` holds AC's own headers. Including `<string.h>`, `<stdlib.h>` or `<math.h>` maps `memcpy`, `memset`, `abs`, `labs` and `fabs` to inline builtins, and the `<math.h>` functions to direct library calls. Define `AC_NO_BUILTINS` or `AC_NO_MATH_PRAGMAS` to turn these off.

On the Amiga, headers are searched in this order:
1. The `-I` directories, in order.
2. `AC:Include/`.
3. `include:` (the NDK). It is always searched last, even when it is given with `-I`, so that another compiler's `stdio.h` there never shadows AC's.

## Building AC

### On a POSIX host (macOS, Linux)

From this directory:

```
make mac            # build ./AC
make test           # ASCII check + unit tests
make host-tools     # A68k 4.x, m68krun and Alink for the host
make test-exec      # run generated code on a 68000 and 68020 emulator
make selfhost       # AC compiles itself; the output is checked
make test-aclib     # ac.lib programs on m68krun, compared with the host libc
make dist           # build/dist/AC: AC:C, AC:lib, AC:Include for the Amiga
make install INSTALLDIR=/path/AC/   # make dist, then copy it there
make test-link      # AC LINK end to end, both runtimes
make test-malib     # <math.h> accuracy (ma.lib + ac_ieee.lib) against Python
```

### On the Amiga

From `src/`:
1. Build `ac` with SAS/C: `smake -f smakefile all`.
2. Build the runtime: `make cclib-crt`. AC itself runs on cclib.library and is compiled with `-cclib`.
3. Install: `smake -f smakefile install` (or `make install`) builds the libraries and copies everything to `AC:`. For another place, use `make install AC_DEST=Work:AC/`. `ma.lib` is built on the host and is copied when `build/malib/ma.lib` exists.
4. Self-host with GNU make:
   - `make selfhost-ac` (`ac` -> `ac-self`).
   - `make selfhost-self` (`ac-self` -> `ac-self2`).

The comments at the top of `src/Makefile` describe every target. The compiler is built with `-code=far` because some modules are over 32K.

## Testing

- **`make test`** - Compiles the unit tests in `src/unittest`. These cover C89, C99, C23 and the SAS/C extensions, including calling conventions and pragmas.
- **`make test-exec`** - Runs `src/unittest/exec/*.c` on the Musashi emulator (`tools/m68krun`) for the 68000 and the 68020. Each result is checked against a reference model, as is preservation of the callee-saved registers and stack balance.
- **`scripts/fuzz_expr.py`** - Compares random expressions compiled by AC with the host compiler's results.
- **Real code** - `scripts/mbedtls_selftest.py` and `scripts/mbedtls_tls_test.py` build Mbed TLS 4 with AC and run its self-tests and real TLS 1.2/1.3 handshakes on the emulator. `make test-bearssl` builds BearSSL, and `make test-ndk` compiles every NDK include.
- **`scripts/bench_host.py`** - Runs the Benchwork kernels and reports cycle counts.
