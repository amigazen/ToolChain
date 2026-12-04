# Changelog

All notable changes to AC will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [4.1] - 2026-12-04

Version 4.1 (`__VERSION__` 4 / `__REVISION__` 1, `$VER: AC 4.1`). `__STDC_VERSION__` is 199901. This release makes AC capable of compiling large modern C code bases including Mbed TLS 4 (TLS 1.2/1.3) and BearSSL. It also adds C99 initialisers and compound literals, SAS/C `__asm` register functions, 68010-68040 targets, SAS/C-style direct IEEE maths, inlining, and generates much more performant 68000/68020 code.

### Added

#### Language
- **C99 compound literals** - `(T){ ... }` inside functions is an unnamed auto object; a scalar may omit the braces (`(int){5}`)
- **C99 designated initialisers** - `.member =` and `[index] =`, and union initialisers, for static data
- **Initialisers** - C89 brace elision (an array member without its own braces takes as many values as it has elements); braced scalars (`int a = { 3 };`); `char a[2] = "ab"` with no NUL stored; unsized local arrays sized from a brace list or string; local aggregate brace lists zero the members they leave out
- **Tentative definitions** - `int x; int x = 5;` and `APTR T[]; APTR T[] = {...};` at file scope are one object; uninitialised ones become BSS at the end of the file
- **Struct arguments by value** - Structs are copied onto the stack (previously their address was pushed)
- **Prototype conversions** - Arguments are converted to the parameter type (for example an `int` passed to a `long long` parameter is widened); K&R definitions are not prototypes, so calls to them get only the default promotions
- **Function parameters declared as functions** - `int f(int)` or a function typedef as a parameter is adjusted to a function pointer
- **Function designator casts** - `(ULONG)func` / `(APTR)func` give the function's address (function tables, ROMTags)
- **Declarators** - Qualifiers after the type specifier (`char const *p`, `unsigned const char`); SAS/C memory keywords after the type (`int __chip buf[64]`, `int __far f(void)`); complex declarators such as `T (*f(int x))[4]`; array bounds containing casts (`char b[(uint32_t)32]`)
- **32-bit object sizes** - `char b[70000]` and `long a[36000]` are no longer taken modulo 64K; sizes up to 16M, including initialiser padding
- **`long long` everywhere** - All op-assign forms (`+= -= &= |= ^= *= /= %= <<= >>=`), `++`/`--`, `switch` on a `long long` value (reduced to a 32-bit selector), `?:` with 64-bit constant arms
- **POSIX type names** - `off_t`, `ssize_t`, `mode_t`, `time_t` (long) and `size_t` (unsigned long) are built-in and need no header; a matching `typedef` of them is accepted. These names are now reserved words
- **C23 keyword names may be re-`#define`d** - `true`, `false`, `bool`, `inline`, `restrict` 
- **SAS/C `__asm` register functions** - `register __d0` ... `register __a6` on each parameter. A definition gets a register-entry stub `_name` that calls the body; a C call to a known `__asm` function loads the registers and jumps to `_name`
- **Library base as a local variable** - When the base named in a `#pragma libcall` / `flibcall` / `tagcall` is a local variable or parameter (`struct Library *SocketBase = conn->base;`), that variable is used instead of the global, as SAS/C does
- **`__regargs` completed** - Calls load D0/D1/A0/A1 directly; `__regargs` calls through function pointers (`int (* __regargs fp)(int)`); a `*` in a declarator resets the convention keywords (SAS/C rule); variadic prototypes always stay `_name` with stack arguments, even under `-parms=register`

#### Preprocessor
- **`#include MACRO`** (C89 3.8.2) - The macro is expanded until it reads `"name"` or `<name>`
- **`#if`** - Expands function-like macro calls (`#if M(x)`), supports `?:`, and does exactly 32-bit arithmetic with C unsigned rules on every host (`0xffff0000` is unsigned and positive)
- **Argument prescan** - Macro arguments are fully expanded before substitution, so `STR(__VERSION__)` works; `#` and `##` still see the raw tokens
- **`#formal "literal"`** in a macro body joins into one string literal
- **Line splicing** - Backslash-newline (including CRLF) works on every line (C89 phase 2), not only in `#define`; diagnostics report the first physical line
- **Comments and directives** - Block comments that open on a directive line and close later; `#` lines inside a block comment in a skipped `#if 0` region are not directives
- **`#pragma libcall` aliases** - A function-like `#define name(...)` after `#pragma libcall name` replaces the pragma's alias macro (cclib `getchar`, `fgetc`, `abs`)
- **Limits** - `#include` nesting 64; 32 include directories (warning beyond); 32768-byte logical lines and macro bodies; 255-character file names
- **Amiga include search order** - cclib headers, `compinc/`, `include/`, the `-I` directories in order, then `include:` (always last, even when given with `-I`); duplicate directories are dropped

#### Predefined macros
- **`_AMIGA`**, **`_M68000`**, and cumulatively (SAS/C table 8.3) **`_M68010`**, **`_M68020`**, **`_M68030`**, **`_M68040`** according to `-cpu=`
- **`__REVISION__`** is now 1

#### Command line
- **`-cpu=680x0`** - 68000 (default), 68010, 68020, 68030 or 68040 (also `-mcpu=N`, `-mN`, `cpu=N`, `CPU=N`). 68020 and up use `muls.l` / `divs.l` / `divsl.l` and write a `MACHINE 680x0` directive for A68k 4.x
- **`-code=far` / `-code=near`** (also `CODE=FAR`) - Calls within the file use `jsr` instead of `bsr` (SAS/C CODE=FAR, for modules over 32K); `__far` functions are always called with `jsr`, `__near` ones with `bsr`. Default near
- **`-math=inline`** (default when optimising) - Floating-point operators call the `mathieee` libraries in place (`jsr -LVO(A6)`), as SAS/C does
- **`-math=stub`** (and under `-n`) - Call the smaller `.FD*` / `.FS*` helpers instead
- **`@file` response files** - Whitespace-separated words, `"..."` quoting, `#` comment lines
- **cc front end** accepts `-rr` / `-rb` / `-rs` / `-parms=`, `-cpu=`, `-code=` and `-math=`
- **Exit status** - A failed compile returns 20 (RETURN_FAIL) on AmigaOS, so scripts stop; 1 on POSIX hosts. `#error` now fails the compile
- **The Amiga-built `ac` declares a 256K stack**

#### Code generation and optimisation
- **Inlining of small static functions** (when optimising) - A `static` function made of straight-line expression statements ending in one `return`, with no calls and no addresses of its locals, taking and returning 4-byte integers or pointers, is expanded at each later call before register allocation; temporaries used once are forwarded into their use. The Mbed TLS constant-time helpers (`mbedtls_ct_*`) no longer cost a call per limb: TLS handshakes take about 31% fewer cycles on the 68020
- **32x32->64 multiply** - `(long long)a * b` with both operands widened from 32 bits is one `mulu.l` / `muls.l <ea>,Dh:Dl` on the 68020+; on the 68000 `.llmul` skips the cross products when both high longwords are zero (TLS handshakes 23-30% fewer cycles on the 68020)
- **Register allocation** - Uses are weighted x8 per enclosing loop; D2-D7 are register variables (D0/D1 are the temporaries); A6 can hold register variables; longs that are only moved, added or compared can live in A2/A3/A6; stack parameters and `__regargs` parameters are candidates; pointers that are only indexed get an address register with `(An,Dn)` addressing; char/short register variables keep their width
- **Addressing** - `d8(An,Dn.l)` through register variables; `pea d(An)` for `&p->field`; `(X+c1)+c2` folded into one displacement
- **Division and modulus** - 68000 constant divisors up to 16 bits use `divs.w` / `divu.w #c` with a helper fallback on overflow; signed `x / 2^k` uses `asr` with a rounding fix-up and `x % 2^k` a sign-correct mask; unsigned `/` and `%` by powers of two become shifts and masks; 68020+ remainders use `divsl.l` / `divul.l <ea>,Dr:Dq`
- **Constant multiply** - Signed-digit shift/add/sub chains and 2^n-2^m forms; on the 68020 only when they beat `muls.l #imm`
- **Register-ABI helpers** - `.rmuls .rmulu .rdivs .rdivu .rmods .rmodu` (D0 op D1 -> D0, no stack traffic) when D0/D1 are free; the stack helpers `.lmul*` / `.ldiv*` / `.lmod*` were rewritten with fast paths and preserve every register
- **64-bit operations** - Add, subtract, logic, negate, not and compares inline; constant shifts inline, other shifts via `.llshl` / `.llshr` / `.llshru`; `.llmul .lldivs .lldivu .llmods .llmodu` in `crt/ac_llmath.s`
- **Builtins enabled by the headers** - `<string.h>`, `<stdlib.h>` and `<math.h>` map `memcpy`, `memset`, `abs`, `labs` and `fabs` to `__builtin_*` with function-like macros (`&memcpy` still names the function; `-DAC_NO_BUILTINS` turns them off). `memcpy` / `memset` of any constant size expand in place, using the known address parity of locals, globals and literals or testing it at run time (long moves when even, a byte `dbra` loop when odd; always long moves on the 68020); large copies use a `dbra` loop of longs; `strcpy(d, "literal")` becomes a `memcpy`; `abs` / `labs` become `tst` / `bpl` / `neg`; `fabs` clears the sign bit
- **AC string helpers** - Calls to `memcpy`, `memmove`, `memset`, `strcpy`, `strcmp` and `strlen` that are not expanded go to AC's own `__ac_*` routines in `crt/ac_string.s`, not cclib.library (unless the file defines that function itself)
- **`math.h` library calls** - `sin cos tan atan sinh cosh tanh exp log log10 pow sqrt asin acos floor ceil` are inline `#pragma libcall`s of `mathieeedoubtrans` / `mathieeedoubbas` (`-DAC_NO_MATH_PRAGMAS` turns them off)
- **Narrow loads and compares** - `moveq #0,Dn` / `move.b|w` for unsigned byte and word loads; byte or word compares only when they give the same result as the 32-bit compare
- **Peephole** - Dead `moveq` / `clr` before `move.l <ea>,Dn` removed; repeated `ext.l` removed; `tst` dropped after arithmetic or shifts only when the branch uses only Z/N (`blt` / `bge` become `bmi` / `bpl`)
- **Unused `static` functions are dropped**; the static functions kept share one CODE hunk
- **Local arrays** of 2 or more bytes are word-aligned and padded to an even size (68000 word/long moves on them are safe); odd-sized static strings are padded too
- **Floating point** - Real literals are converted with exact rounding (round-to-nearest-even, denormals; `f` literals rounded to single) and emitted big-endian on every host; truth tests treat +0 and -0 as false; only IEEE-exact identities are folded; float to long truncates

#### Runtime, headers and libraries
- **`crt/ac_ieee.lib`** - Linked by every program:
  - Lazy `_MathIeeeDoubBasBase`, `_MathIeeeSingBasBase` and `_MathIeeeDoubTransBase`: each starts as a jump table that opens the library on first use (Alert and `exit(20)` if it is missing) and closes it at exit, so no `_math` or CRT open is needed
  - `.FD*` / `.FS*` double and single helpers and conversions, `fabs`, `floor`, `ceil`
  - Stack-ABI `sin cos tan atan sinh cosh tanh exp log log10 pow sqrt asin acos`
  - `atan2`, `frexp`, `ldexp`, `modf`, `fmod` (exact, bit-level)
  - `__ac_memcpy` / `memmove` / `memset` / `strcpy` / `strcmp` / `strlen` (`ac_string.s`) and `.cswitch` (`ac_cswitch.s`, usable without cclib)
  - The SDK `math.lib` is needed only for extras such as `acosh` and `rint`
- **`crt/ac_llmath.s`** - 64-bit multiply, divide, modulus and shift helpers
- **`crt/ac_lvos.s`** - Tagcall stubs save D2-D7/A2-A6 (cclib printf clobbers A5 as well as A2); the thunks save A6; new `___builtin_printf`, `___builtin_memcpy`, `___builtin_memset`, `___builtin_strcmp`, `___builtin_strcpy` and `_memcmp`
- **`<inttypes.h>`** - `PRI*` / `SCN*` macros for 8, 16, 32 and 64 bits, LEAST, MAX and PTR, and `imaxdiv_t` (no functions)
- **Include guards** added to `fcntl.h`, `stat.h`, `sys/stat.h`, `sys/time.h`, `sys/types.h`, `time.h`, `types.h`, `varargs.h`

#### Tooling and tests
- **`make test-exec`** - Runs the generated code on the Musashi 680x0 emulator for 68000 and 68020, with and without linking through Alink: `src/unittest/exec/exec_{asmreg,builtin,float,init,long32,longlong,regargs,string}.c`, checked against Python reference models (`scripts/m68k_exec.py`)
- **`make host-tools`** - Builds A68k 4.x, `m68krun` and Alink for the host
- **`make check-ascii`** - Compiler sources must be 7-bit ASCII (run by `make test`)
- **`tools/m68krun`** - AmigaOS hunk loader on Musashi: `-c 680x0`, `-t cycles`, `-T` (last 256 control transfers), `call` / `peek` / `poke` commands, checks that D2-D7/A2-A6 survive and the stack balances, cycle counts, a PC-sampling profiler (`M68KRUN_PROFILE`), fake exec and mathieee libraries, and a test-only TCP `m68krun-hostnet.library`
- **Fuzzing** - `scripts/fuzz_expr.py` (random expressions compared against the host compiler) and `scripts/fuzz_reduce.py` (shrinks a failure)
- **Benchmarks** - `scripts/bench_host.py` with `tools/benchhost` runs the Benchwork kernels with 680x0 cycle counts
- **Mbed TLS 4** - `scripts/mbedtls_ac.py` (builds the library), `scripts/mbedtls_selftest.py` (runs every `*_self_test()` on m68krun), `scripts/mbedtls_tls_test.py` (real TLS 1.2/1.3 handshakes against `openssl s_server`), `scripts/mbedtls_amiga_script.py` (writes an AmigaDOS build script), configurations in `ports/mbedtls`
- **Smoke tests** - `make test-bearssl` (AmiTLS BearSSL), `make test-ndk` (every NDK include), `make validate-asm`
- **Unit tests** - `check-live-param`, `check-lmath-helper`, `check-regargs`; `test_c89_pp_unsigned`, `test_posix_types`, `test_sasc_bench_compat`
- **Documentation** - `IMPLEMENTATION_DEFINED.md` (the C89 F.3 implementation-defined choices) and `README.md`

### Changed
- **`__saveds`** - Accepted and generates no code: AC never addresses data through A4 (it used to emit an invalid `movem.l #$3F00,A7`)
- **Soft-float runtime** - `_math` and the CRT's eager library opens are gone (`ac_math0.o` is kept only for old with-files); the `.FD*` / `.FS*` helpers come from `crt/ac_ieee.lib` instead of the SDK `math.lib`
- **Amiga self-host build** - Alink is the default linker; the compiler is built with `-code=far` / `CODE=FAR`; `RegArgs.c` added
- **Host build** - The Makefile rebuilds every object when a compiler header changes
- **Bootstrap check** - Success is judged by the absence of `error:` rather than by "Compilation successful"

### Fixed
- **Stack overflow in the SAS/C build**: the preprocessor no longer recurses once per directive line or include end. Long runs of `#define`/`#if` (mbed TLS config headers) used to exhaust the stack and trip the SAS/C stack-check panic, whatever `__stack` was set to. Handlers now ask `ac_getline()` for the next line, and it reads that line in its own loop.
- **Mbed TLS 4 / AmiTLS** (each has an `exec_init.c` test)
  - `#define` of a macro already defined replaces it instead of stacking, so one `#undef` removes it
  - A variadic macro used twice keeps binding `__VA_ARGS__` (matched by name, not split at commas)
  - `struct T` / `union T` / `enum T` is no longer expanded when `T` is also a `#pragma libcall` name (`struct DateStamp` with `<proto/dos.h>`)
  - `?:` with 64-bit constant arms: both arms are typed `long long`, and folding `1ULL << n` masks keeps them 64-bit
  - `&*p` / `&(*p)` / `&**pp` with `p` pointing to a struct, union, array or function gave `&p`
  - Unsized local arrays from brace lists got no frame space and overlapped other locals and the saved A5
  - `switch` on a `long long` dispatched on the high longword
  - Calls through parameters declared as functions used the address of the stack slot
  - 68020 `mulu.l` / `muls.l` with every data register busy: out-of-order temporaries overwrote the product
  - `opt0` optimises the operands of unsigned `*`, `+`, `-`, `+=`, `-=` and `^=`
- **Temporaries (found by the fuzzer)** - Temporaries freed out of order in multiply, divide, remainder, `^` and shifts with register variables (a pop overwrote the result); a `?:` arm pushing a temporary the other arm popped; `x ? i : a` returning in the register variable `i`; `tst` dropped after an overflowing `asl`
- **Narrow widths** - Casts to char/short convert where the cast is; unary `-` and `~` promote to int; `!x` is an int; `unsigned short m; m >>= 1` stores its result; arithmetic that can carry is done at int width (`long r = c * 300`); `buf[pos++]` with an unsigned short `pos`; `?:` takes the width of its wider arm; register variables are no longer truncated by a cast
- **Comparisons** follow the usual arithmetic conversions (`u < -5` was true for an unsigned char `u`); **shifts** have the left operand's type, and a `long long` count is cut to 32 bits
- **Mixed `double * int`** read the int's memory as a double
- **Prototypes ending in `...`** gained a phantom parameter, so every double argument mismatched
- **Constant folding** - `256UL * 1024` folded to 0; unfolded constant arithmetic was stored at a narrow width
- **`-n` builds** taking `&local` failed to assemble (`move.l #n(A5)`)
- **SAS/C-built `ac`** ended the compile after a preprocessor directive with no `.s` written (it used the value of a void function)
- **Path buffers** - `__FILE__` overflowed on long include paths; 40-byte path buffers truncated output names
- **Preprocessor** - Macro argument text was freed between functions; `#if` treated large hex values as negative
- **Infinite loops** - A repeated error at the same place aborts; a stray `#`, `)` or `,` at file scope no longer spins
- **Out of memory** is always reported; failed compiles exit with 20 on the Amiga (`exit(1)` was below FailAt)
- **`memmove` expansion** copied an overlapping `a+1 <- a` forward; it now calls the helper. **`memset` / `memcpy` expansions** no longer advance a register pointer argument or leak a stack push
- **`case 1: ;`** (an empty statement after a case label)

## [4.00]

The first AC release: PDC 3.33 renamed and modernised. `__STDC_VERSION__` 199901: a C99 subset (long long, `//`, mixed declarations, `_Bool`, variadic macros) on a C89 implementation with SAS/C and Lattice compatibility.

### Added

#### Language and types
- **C99 long long** - `long long` / `unsigned long long`, `LL`/`ll`/`ULL` suffixes, 64-bit arithmetic (ADDX/SUBX, MULS cross-products, DIVS/MODS) and sign/zero extension
- **C99 _Bool** - `_Bool` / `bool`, 1-byte storage, `<stdbool.h>`
- **C99 mixed declarations** - Declarations after statements in blocks; `for (int i = …)` with loop scope
- **C11/C23 syntax** - `static_assert` / `_Static_assert`, `alignof` / `_Alignof`, `alignas` / `_Alignas`, `<stdalign.h>`
- **C23-style names** - `bool` / `true` / `false` / `nullptr`, `restrict` / `inline` / `noreturn`, `intN_t` / `uintN_t` / `intptr_t` / `uintmax_t`, iso646 `and` / `or` / `not` / …
- **Integer spelling** - `unsigned long int` and other C89/C23 specifier lists; `0b` / `0B` literals; `'` digit separators
- **Type qualifiers** - `const` and `volatile` with ANSI promotion, usual arithmetic conversions, array decay, and function pointers
- **ANSI prototypes** - `declproto` in declarators, including empty `(void)` parameter lists
- **Incomplete struct/union tags** - cclib-style opaque `typedef struct Foo Foo`
- **Unary `+`**, **`fp()` call sugar**, **post-`*` qualifiers**

#### Preprocessor
- **`#warning`**, **`#pragma once`**, **enhanced `#error`**
- **Variadic macros** - `__VA_ARGS__` and `#define M(...)` / `#define M(a, ...)`
- **`#` stringize** and **`##` token paste** (order, escaping, getparm trim)
- **Identical macro redefinition** allowed; warn when the body differs
- **PpToken preprocessor** - Heap token lists for `#if` / `#elif` / expansion; NDK-safe spelling of `#if` / `#else`
- **Function-like vs object-like** - Name not followed by `(` stays an identifier (no expand-forever)
- **Whitespace `#`** and **object-like `#define` continuation** (`\` / CRLF)
- **`#if` nesting depth 32** with bounds checks
- **`#undef`** of user and predefined macros
- **`-W commentnest`** - SAS/C nested block comments

#### Predefined macros
- **Standards** - `__STDC__`, `__STDC_VERSION__` 199901, `__STDC_NO_ATOMICS__` / `__STDC_NO_THREADS__` / `__STDC_NO_COMPLEX__` / `__STDC_NO_VLA__`
- **Identity** - `__AC__`, `__PDC__`, `pdc`, `__VERSION__` 4, `__REVISION__` 0
- **Amiga / SAS/C** - `__AMIGA__`, `__amigaos__`, `amiga`, `__SASC`, `_SASC`, `__SASC__`, `__USE_SYSBASE`
- **`__inline`** and C23-keyword names

#### SAS/C and Lattice
- **Keywords** - `__asm`, `__regargs`, `__stdargs`, `__saveds`, `__far`, `__near`, `__chip`, `__fast`, `__interrupt`, `__aligned`, `__d0`–`__a6`
- **`decl_callconv`** - Convention keywords between type and declarator
- **Memory sections** - `__chip` / `__far` / `__near` / `__fast` on types
- **`__saveds`** - Accepted (see 4.1)
- **Pragmas** - `libcall` (SAS/C argument order), `flibcall`, `syscall` (including 3-field), `tagcall`, `msg` with push/pop
- **Named LVO** - libcall/pragma dispatch by basename
- **`parms=register` / `both`** - `@name` registerized entry; `-rr` / `-rb` / `-rs` / `-parms`
- **RegArgs** - D0/D1 and A0/A1, spill/XDEF for the stack stub

#### 68000 code generation
- **32-bit wrap-mul** - Never 16-bit `mulu` for `int`/`long`; helper `.lmuls`/`.lmulu` when D0 is live
- **Const-mul** - Shift-add for small constants; `/255` special case
- **lmath helper ABI** - Push divisor, push dividend, `jsr`, result on TOS
- **`-cpu=68020`** - `muls.l` / `divs.l` when this CPU is targeted
- **memcpy/memset expand** - Short constant lengths inlined
- **Builtin dispatch** - `strcmp` / `strcpy` / `strlen` / `strcat` / `bcopy` / `bzero` dispatched by basename (the `-b` `__BUILTIN_` macros and the pragmas' `__LIBCALL_` aliases are resolved to the plain name)

#### Tooling, CRT, host
- **GCC-style diagnostics** - `file:line:column: error:`; GCC / SASC / PDC formats; `-W` / `-f`; POSIX exit codes
- **Column tracking** and **warning()** vs **error()**
- **AC CRT** - `ac_start.s`, `ac_crt.c`, `ac_lvos.s`, `ac_fdopen.s`, `ac_fdtopen.s`, `ac_math0.c`, `feof`; IEEE opt-in via `_math` (replaced by lazy bases in 4.1)
- **Amiga self-host** - Makefile bootstrap, assemble/link gen-1 and gen-2, with-files, smakefile notes
- **POSIX host build** - `host_posix.h` / `AC_HOST_POSIX` for Mac/Linux `./AC` (LP64 struct sizes)
- **Headers** - `<stdbool.h>`, `<stdint.h>`, `<stdnoreturn.h>`, `<iso646.h>`, `<stdalign.h>`, `<stab.h>`
- **Include-open diagnostics** - Every tried path when a header is missing

### Changed
- **Error formatting** - `#error` uses `%s`; compiler messages are GCC/Clang-style
- **Macro architecture** - Token-based replacement (`#` / `##` / arguments) with GetSym pushback
- **libcall argument order** - Reversed to match existing SAS/C pragma files
- **Output format names** - MSVC/Classic renamed to SASC/PDC
- **Command line** - POSIX-style options; `-?` removed from the demo CLI
- **Self-host layouts** - `OPT_REF`, `SZ_SYM` / `SZ_TYP` / `SZ_ENODE`, `LIBCALL_*`, `ICON16L` / `icon_unpoison` so ac-self matches SAS/C object layout
- **32-bit constant fold** - Shifts and bitwise ops are full 32-bit (BearSSL `BR_HASHDESC_*`); add/sub/mul folds stay inside 16-bit range so displacements stay valid
- **Unittest layout** - Demos moved from top-level / `demo/` to `src/unittest`

### Fixed
- **3.33 char/short `&param`** - Addresses use the big-endian 4-byte stack slot
- **3.33 large frames** - `icon_unpoison` / `type_size` so `char buf[34000]` is 34000 bytes (not 0); no A5 smash
- **ICON16L** - Init, putconst, struct field adds, argv stride, and BSS `int[10]` no longer collapse through 16-bit poison
- **sizeof** - Array parameters, string literals, and `sizeof` on cast-macro members
- **Typedef array parameters** - Decay to pointer; `getsize(en_llcl)` pushes `.l` not `.w`
- **Enum deref** - 32-bit so `needpunc` / typedefs work under ac-self
- **Shifts** - `1U<<31` uses int-sized ASL/LS (was `asl.b` → 0)
- **Function-like macros** - Missing `(` is not an invocation; `#define M(...)` binds `__VA_ARGS__`
- **Object-like `#define`** - `\` continuation and lastch fold (NDK `#define ItemBar\`)
- **Soft float** - Shared IEEE base; float args widened to double; results in fresh frame slots; `link A5,#-N`; double return in D0:D1
- **`make_autocon`** - Always `xalloc` (empty `jsr` after first `.Fl2d` when `AC_DEBUG` was off)
- **Helpers** - No bury under live TOS; peep pop after `jsr`; A0/A1 spill across helpers; libcall pops `argbytes`
- **Peep** - `moveq` only for 32-bit; no live-D0 fold; no `#autocon` → lea/pea rewrite of `%s` addresses
- **CSE** - No voidauto on assign; no param D-reg CSE; no `en_nacon` in A2 after printf; no CSE of symbol addresses into A-regs
- **initstack** - A7 drain; register tables always cleared
- **Libcall** - LP64 records; 3-field syscall
- **Protos** - `float`/`double` match; `(double)ULONG`
- **Inits** - Large aggregates, `sizeof` casts, auto brace, switch declarations before `case`
- **I/O** - `fprintf`/`sprintf` CRT stubs no longer clobber A2 across tagcalls
- **Includes** - Quoted `#include` beside the caller; real `inclfile`/`inclline`/`inclname`/`incldir` arrays (not `char` overlays)
- **Keyword compare** - Inline `kw_streq` (no cclib `strcmp` / `safe_ldiv` binsearch under ac-self)
- **stdbool.h** - Does not clobber `true`/`false` keywords
- **Self-host** - `makenode` layout; gen-1 rebuilt from gen-2 `.s`; CRT acdbg off by default

### Removed
- **CSE of symbol addresses into A-regs**
- **Obsolete top-level `test_*.c` demos** - Replaced by `src/unittest`

## [3.33] - 1989-08-01

### Added
- **ANSI C Features**:
  - All ANSI preprocessor directives
  - Function prototyping
  - Structure passing and assignment
- **Lattice Compatibility**: Supports Lattice-compatible libcall #pragmas
- **Pre-compiled Headers**: Generate and use pre-compiled header files for faster compilation
- **Inline Builtins**: Allows inline code generation for `__BUILTIN_` functions
- **Stack Checking**: Capable of generating stack-checking code (function wrappers)
- **Debugging Support**: Generate debugging information in DBX-compatible format
- **Cross-Platform**: Can be compiled and run under UNIX (SunOS)

### Changed
- **Fixed moveq peephole optimization** - Eliminated needless sign extensions
- **Fixed sign problem** - With libcall pragma function offsets
- **Improved support** - For unsigned types
- **Changed acrt0.o** - So that entry stack pointer is available in _initialSP
- **Fixed semantics** - Of multidimensional arrays
- **Fixed external libcall names** - Conflict with user-defined globals of the same name
- **system() improvements**:
  - Maximum path of 255 characters
  - Dynamic allocation for parameters
  - Parameter list can be of any length
  - Removed recursion from path-building function
  - Fixed to release FileLocks correctly
- **Added checking** - For 0x80000000 special case to format()
- **Added missing formatting character** - In putword()
- **Fixed formatting** - Of padded strings
- **Added PDCTmpArea support** - Environment variable support in ccx.c
- **Corrected default make targets** - For PDC in rules.c
- **Fixed trailing-newline make bug** - In reader.c
- **Made getenv return null** - In accordance with ANSI spec when no variable found
- **Added function wrappers** - Generate .entry and .exit wrappers for stack checking, profiling, etc.

### Fixed
- **CCX improvements**:
  - Can now take options interspersed with operands (e.g., `ccx Pi.c -lmath`)
  - Added PDC-specific default rules to Make utility

### Known Issues
- **Function parameter addressing** - PDC cannot correctly take the address of function parameters that are of type `char` or `short`. Workaround: assign parameter to dummy variable and take address of that. *(Addressed in 4.00.)*
- **Floating-point arithmetic** - The arithmetic assignment and (++/--) operators do not function correctly for floating-point values
- **Stack frame limitations** - PDC cannot generate correct code for automatic variables beyond 32K into the stack frame (common limitation due to 68000 address modes). *(Large frames addressed in 4.00 via `icon_unpoison`.)*
- **Buffer flushing** - Buffer flushing is not being performed as it should be on writes to interactive files (consoles)

## [3.32] - 1989-02-03

### Changed
- **Repackaging and maintenance release** - Did not see extensive distribution

## [3.31] - 1988-07-01

### Added
- **First release** - Of Paul Petersen's work distributed at AmiExpo/Midwest
- **Added crucial missing features**:
  - Floating-point support
  - Integrated preprocessor
- **Fixed many bugs** - From previous Fish disk versions
- **More robust implementation** - For experienced programmers

## [3.30] - 1988-01-01

### Added
- **Initial PDC port** - By Jeff Lydiatt
- **Charlie Gibb's assembler** - Version 2.6
- **Basic C compiler functionality** - Limited application due to missing features
