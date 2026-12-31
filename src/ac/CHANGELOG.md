# Changelog

All notable changes to AC will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- **`scripts/fuzz_assign.py`** - Random stores through nested pointers, of all types and in chains, compared with the host compiler
- **Hexadecimal floating constants** - C99's `0x1.8p3`, `0x.8p-1f`, also in initialisers. Test: probe `c11_bits`
- **Fields kept in registers (`Flow.c`)** - A `long` read again and again through a pointer (`s->strstart`) stays in a spare register along straight-line code, and an address worked out twice is reused. zlib's deflate is 20% faster than before on repetitive data and 3-6% on text and code. Not done in a file that uses `volatile`
- **`-alias`** (also `-fno-strict-aliasing`) - As SAS/C's ALIAS. AC now takes a `short` stored through one pointer not to change a `long` read through another; this option turns that off, and so does using a union of 4 bytes or more in the file
- **Faster `memcpy`/`memmove` when one address is odd** - Longs on a 68020 or later (from `AttnFlags`, so one library serves every CPU), an unrolled byte loop on the 68000
- **A liveness-based optimizer pass (`Flow.c`)** - Works out, for every instruction of a finished function, which registers (and which bytes of them) and condition codes are still wanted, across branches and loops, and uses that to drop useless instructions and copies, work in the variable's own register, test memory and single bits directly (`tst`, `btst`, `bset`), reverse compares to save a load, form `(An)+`, `n(An)`, `lea 0(An,Dn.l*4)` and scaled indexes on the 68020, and turn `while (*++p == *++q)` loops into `cmpm (An)+,(An)+`. On a 68020 AC's zlib now beats SAS/C's: inflate takes 87% of the cycles, deflate 97% (level 1), 83% (level 6) and 76% (level 9), `crc32` 80%; `adler32` is still at 102%. Before, deflate took 105 to 111%. The Benchwork kernels take 2% fewer cycles, none more, and the zlib objects are 5% smaller. Compiling takes about a quarter longer. Tests: `exec_flow.c`; benchmark: `Host/zlibbench`
- **`long __stack = N;` (SAS/C)** - A program that defines `__stack` runs on a stack of at least N bytes: when less is left, ac.lib's `c.o` allocates a block, moves to it with `StackSwap` before `main()`, and moves back and frees it at exit. ac.lib's default is 0 (no stack of its own). QuickJS's `qjs` crashed or hung on a Shell's 4 KB stack without it
- **More `errno` codes** - `EPIPE`, `ESPIPE`, `EXDEV`, `ENOTEMPTY`, `ENAMETOOLONG`, `ECHILD`, `E2BIG`, `ENXIO`, `ENODEV`, `EFAULT`, `EFBIG`, `ENFILE`, `EMLINK`, `ENOEXEC`, `ETXTBSY`, `ENOTSUP` and `ECANCELED` (26-42, after AC's own 21-25), with `EWOULDBLOCK` and `EOPNOTSUPP` as aliases, `strerror` messages, and dos.library errors 215, 216 and 121 mapped to `EXDEV`, `ENOTEMPTY` and `ENOEXEC`
- **m68krun: `Lock`, `UnLock`, `DupLock`, `Examine`, `ExNext` and `CurrentDir`** on host paths, so whole programs that look at files (QuickJS's `qjs`) run under `run`
- **`__SASC_60`** - Predefined, as SAS/C 6.x does. The NDK's and AmiSSL's `pragmas/*.h` give their `#pragma tagcall` stubs (`OpenWindowTags`, `SetAttrs`, `OpenAmiSSLTags`) only under it, so tag functions are now called inline through the library, as with SAS/C, instead of through amiga.lib stubs. Under `-cclib`, `printf`, `sprintf`, `snprintf` and the `scanf` functions are tagcalls into cclib.library too
- **`make test-ndk` compiles the Roadshow TCP/IP SDK headers** (`NDK3.2R4/SANA+RoadshowTCP-IP` `netinclude/` and `include/`, without GCC `inline/` and OS4 `interfaces/`), each on its own and all together with the C library, with ac.lib and with `-cclib` (`ndk_include_h_smoke.py --tcpip`)
- **`-math=68881`** (SAS/C `MATH=68881`, gcc `-m68881`) - Floating point with FPU instructions instead of the IEEE library calls: `fadd`/`fsub`/`fmul`/`fdiv`, `fneg`, conversions (`fintrz` truncates for casts to integer), `fcmp` with `FBcc`/`FScc` (ordered predicates, so comparisons with a NaN stay false), and `++`/`--`. Implies `-cpu=68020` and writes `MACHINE 68881` for A68k. Only FP0 is used. As with SAS/C, a result used straight away stays in FP0 at FPU precision (80-bit on a 68881/2/040, 64-bit on the 68080) instead of being stored and reloaded, double arguments are pushed with one `fmove.d FP0,-(A7)`, and the right operand of `+ - * /` and comparisons is kept in FP1 (scratch, never across a call) instead of a data register or stack slot; for `+`/`*` it is used from FP0 directly. ProVector's FPU build went from 607,076 to 560,760 bytes. **`-fpstrict`** rounds every result to its C type, so results match the soft-float build bit for bit; doubles are still returned in D0:D1, so FPU code links with soft-float libraries. `fmod` still calls its helper. Needs A68k with 68881 support. `make test-exec` runs the whole exec suite this way on a 68040 (Musashi FPU)
- **ac.lib** - A new small static C99 library, used by default (`src/aclib`). Its start-up `c.o` handles CLI arguments (AmigaDOS quoting), Workbench start, `exit`/`atexit` and Ctrl-C. It provides stdio (buffered, with `%e %f %g %a`, `long long` and C99 length modifiers, scanf), string, ctype, stdlib (strtod, strtoll, qsort, bsearch), time and strftime, setjmp, signal, locale and errno. Memory comes from an exec pool that is freed at exit. Hello world links to about 15K
- **One set of standard headers** for both runtimes, with C99 additions (`float.h`, `lldiv_t`, `strtoll`, `snprintf`, `strdup`, `strtok_r`, `static_assert`, ...). `__CCLIB__` selects the cclib.library declarations
- **`CCLIB` / `-cclib`** - Use the cclib.library runtime: defines `__CCLIB__` and links with `cc.o` and `cclib.lib`
- **`LINK` / `-link`** - Compile, assemble with A68k and link with ALink in one command. The `cc` front end links unless given `-c` or `-E`, and takes `-lNAME`
- **`cclib.lib`** - Stack-call stubs for every cclib.library function, generated from `cclib_lib.sfd` by `Host/scripts/sfd2stubs.py` into `src/cclibstubs`
- **`make install` and `make dist` on the Amiga and the host** - `install` builds the libraries and copies AC, A68k, ALink, the libraries and the headers to `AC:` (Amiga: `smake -f smakefile install` or `make install` in `src`, `AC_DEST=` for another place; host: `INSTALLDIR=`). `dist` does the same to `build/dist/AC`. Neither is part of `all`. `lib/ac_ieee.lib` is now included, and the host `dist` takes AC from `src/ac`, where SAS/C writes it, not the older copy in `SDK/C`
- **`make dist`** - Builds the Amiga distribution (`AC:C`, `AC:lib`, `AC:Include`), with `AC:` as the only assign; `make test-aclib` and `make test-link`
- **`ma.lib` in `AC:lib`** - The C99 maths library, built with AC from the ma.lib repository (`makefile.ac`), for both runtimes; `AC LINK` searches it. The core functions stay in `crt/ac_ieee.lib`. `make test-malib` measures every function on m68krun against Python
- **C99 `<math.h>`** - Every C99 function in double, float and long double form, `INFINITY`, `NAN`, `HUGE_VAL` as infinity, `FP_*`, `fpclassify`, `isnan`, `isinf`, `isfinite`, `isnormal`, `signbit`, the `isgreater` family, `float_t`/`double_t`, `math_errhandling` and the `M_` constants
- **ALink reads indexed libraries** (`HUNK_LIB`/`HUNK_INDEX`, as written by SAS/C's oml)
- **`-E`** - Preprocess only: the macro-expanded token stream on stdout (or `-o file`), one line per source line with `# line "file"` markers. Pragmas are not reproduced
- **`long long` <-> floating point** - `(double) ll`, `(long long) d`, `unsigned long long` and `float` forms, in casts, assignments, arguments, returns and mixed arithmetic, through helpers in `crt/ac_ieee.lib` (`__ac_lltod`, `__ac_dtoll`, ...); constant ones fold in static initialisers
- **`_Complex` and `<complex.h>`** - C99 complex types (`float`, `double`, `long double _Complex`, also `__complex__`), `I`, `CMPLX`/`CMPLXF`/`CMPLXL`, arithmetic, comparisons, conversions, `?:`, compound assignment, arguments, returns (in D0/D1, A0/A1) and constant static initialisers. Operations call helpers in `crt/ac_complex.c`. ma.lib has all 22 C99 complex functions in each form (`ma.lib/src/ac/ac_c*.c`), checked against Python's cmath by `scripts/cmath_test.py` (part of `make test-malib`)
- **ALink: CHIP/FAST hunks** - Per-hunk memory flags are kept and written, so `__chip` data links
- **C99 initialisers** - Designators in any order, nested (`.p.name =`, `.a[2].x =`), mixed with plain values and in local initialisers and compound literals; `(T[]){ ... }` of unknown size; compound literals at file scope and their address
- **`__func__`** and **`_Pragma("...")`**
- **GNU case ranges** (`case 1 ... 5:`) and `case` labels inside nested blocks of a `switch`
- **Constant 64-bit `/` and `%`** fold, also in `case` labels and static initialisers
- **`make test-probes`** - Runs the programs in `src/unittest/probes`, each a construct AC once compiled wrongly, on 68000, 68020 and 68040 with `-math=68881 -fpstrict`, and compares their output with the host compiler's. A fourth run with plain `-math=68881` keeps FPU precision as SAS/C does; since the Amiga, not the host, is the target, a difference from the host there is reported as a note, not a failure

### Changed
- **Register allocation follows how often code is likely to run** - Uses are weighted by loop depth and by the conditions they sit under, not counted equally, so an inner loop's variables get the registers first. A variable that is only an address moves to an address register when data registers run out, and A4 is used in functions that call nothing with `-data=far`
- `and`, `or`, `not` and the other iso646 spellings are macros from `<iso646.h>`, not keywords, as in C (a struct member may be called `not` or `xor`)
- Code that cannot be reached is removed, and constant operands of `&&` and `||` are folded, so `if (HAVE_THREADS && x) f();` with `HAVE_THREADS` 0 leaves no reference to `f`
- On the Amiga, headers are searched in the `-I` directories, then `AC:Include/`, then `include:`. The development tree's own paths are no longer built in; `src/Makefile` passes them with `-I`
- The cclib start-up (`crt/ac_crt.c`) calls exec and dos through the library bases, so programs need no `amiga.lib`
- `sys/types.h` is cclib's (the PDC one is gone)
- Float compares (`.FScmp`, `.FDcmp`) are integer code with no mathieee call, and set the condition codes themselves: smaller and no slower than before
- Number tokens follow C99 pp-number rules, so `0.5f` stays one token inside macro arguments; `'` digit separators (C23) are accepted in `#if`
- The PDC `Math.lib` is retired (moved to `archive/pdc-math`); ma.lib and `crt/ac_ieee.lib` replace it
- **64-bit shifts by a constant** are inline for every count (4 to 31 called `.llshl`/`.llshr`/`.llshru`), a shift cut to 32 bits makes only that half, and 32-bit constants stay immediate in 64-bit arithmetic: `(int) (((long long) a * b + round) >> 31)` is now ten instructions
- **m68krun** - `M68KRUN_PROFILE` also covers a whole program (`run`)
- **m68krun** - `StackSwap`, real `tc_SPLower`/`tc_SPUpper` for the fake task and `SysBase->ThisTask`; `-T` prints the trace for `run` too, and with alink `ADDSYM` names functions in a linked program
- Structs of 16 to 27 bytes are copied with a row of `move.l (An)+,(An)+` instead of a `dbra` loop: faster, for the same size or a few bytes more

### Removed
- The PDC, Manx and UNIX makefiles in `src` (`Make.CHK`, `Make.DBG`, `Make.Manx`, `Make.PDC`, `Make.UNIX`, `MakeWith.CHK`, `MakeWith.PDC`, `PDC/Make.UNIX`)

### Fixed
- **64-bit store through an index that is in D0** - `fd->t[2] = f();` with a `long long` element stored the result at the wrong address, without a message, when the index was a shared value kept on the stack: the index was loaded into D0, and then the result came back into D0:D1 over it. The address is now worked out first. Found with FFmpeg 7.1, where it damaged memory at random; code built before this fix may be affected, and wants compiling again. Test: probe `store64_index`
- **A 64-bit field assigned to a narrower one** - `p->i = q->ll;`, also with a cast or a shift, read `q->ll` through the wrong pointer when both pointers had to be loaded first: the register with `q` was freed too early. Test: probe `ll_to_int`
- **Structures assigned in a chain through pointers** - `o->st->sar = o->par->sar = s;` could write the inner copy over the start of `*o->st`: saving that address to free a register came between the copy's own two pushes and pops. Test: probe `struct_chain_ptr`
- **Declarations after `case N:;`** - Were a syntax error, though C99 allows them; a `switch` now has a scope of its own. Test: probe `c11_bits`
- **`long long` initialisers from 32-bit constant expressions** - `static const long long n = 7680 * 4320 * 120u;` was refused. Test: probe `c11_bits`
- **`static_assert` with a message of several strings** - `static_assert(x, "a" "b")` was a syntax error. Test: probe `c11_bits`
- **Compiler crash clearing a local array** - `int h[4] = { 0 };` crashed the host AC when the array's size was a constant used often enough to be kept in a register: the clearing is then a call, and `gen_parms` walked an argument type list that call does not have. The Amiga AC read low memory instead. Found in FFmpeg's `mjpegdec.c`; test `t_init_clear`
- **`~u` and `u + 1` tested as a byte or word** - `if (~u)` with `unsigned char u = 255` was false: only the low byte was tested, though C makes `~u` an `int`. The same for `u + 1` and for `unsigned short`, when the test jumps on false. Test: `t_fl_testint`
- **Two `float` function results compared as integers** - `if (f(a) < f(b))` compared the bits, wrong when both are negative; the same for `?:` with `float` or `double` arms on both sides. A `float` result of -0.0 also tested as true. Test: `t_fl_fcallcmp`
- **`(unsigned long) -128L >> 31` folded to -1** by an AC built on a 64-bit host (the Amiga build was right). Test: `t_fl_constshr`
- **Stack left unbalanced when a helper's result was not used** - With an unused 32-bit division result (`x & 0`), the pop that held it could be removed, and the function returned with the wrong registers. Test: `t_fl_deadpop`
- **Functions with more than 32K of code** - A branch across more than 32K was still written as `bra` or `bcc`, and A68k stopped with "Error in relative branch". Such branches now go through a `jmp`, on every CPU; shorter functions are unchanged. QuickJS's `JS_CallInternal` with its fast paths on is one
- **`float` or `double` returned from a `_Bool` function** - The value was truncated to an integer first, so `bool f(double d) { return d; }` gave 0 for 0.5. A regression from the `char`/`short` return fix below
- **A value returned as `char` or `short` is converted to that type** - `unsigned short f(unsigned short x) { return x << 8; }` gave back the whole `int`, and the caller used all of D0. Only an explicit cast was converted. QuickJS's `bswap16` returned 0x00030003 for 0x0300, and loading the REPL's bytecode then overwrote memory and froze the machine. Tests: `t_ret_narrow`, `t_ret_narrowx`
- **Functions used far more stack than they needed**: every frame temporary made while generating code (the space for a call's struct result, 64-bit and helper spills) kept its own slot for the whole function, and locals of sibling blocks never shared space, because each declaration raised the compound-literal mark. Temporaries now go back after each statement, and local structs, unions and arrays of sibling blocks share one area, placed below the scalars once the function is parsed. Scalars keep a slot each, so register allocation and loop-invariant code motion see the same variables as before: benchmark cycles are unchanged on the 68000 and the 68020. QuickJS's interpreter loop (`JS_CallInternal`) went from a 6,942-byte frame to 1,000, so JavaScript recursion goes about five times deeper in the same stack (`check-frame-share` unit test, `t_slot_*` exec tests)
- **A `#pragma libcall` with a one-digit register mask was never called**: `#pragma libcall QuickJSBase QJS_NewRuntime 1e 0` (no arguments, written `0` instead of `00`) made AC drop the call and use whatever was in D0. AC now reads a one-digit mask as no arguments with the result in D0 (`test_libcall_nomask` unit test). Found in quickjs.library's `QJS_NewRuntime` and `QJS_GetVersion`, and checked in FS-UAE on Kickstart 3.1.4 and 3.2
- **A `struct`, `union` or `enum` tag declared in a block was not local to it**: tags had one table for the whole file, so `struct S { ... }` in a block clashed with a file-scope `struct S`, and a tag declared in one function was still visible in the next. A tag declared in a `{ }` block now hides an outer one there and goes away at the end of the block (`tag_scope` probe)
- **A second definition of a complete `struct` or `union` tag was a syntax error**: AC took the tag name and left the body, so `struct sockaddr { ... };` after a program's own `struct sockaddr` (then the TCP/IP SDK's, as AmiSSL's `amiga_ssl.c` does) failed with Punctuation. As with SAS/C, the second body is read and discarded and the first layout kept, with a warning if its size differs (`tag_redefine` probe)
- **`#pragma tagcall` with the tag list in a data register passed the first tag instead of the list**: `AllocDosObjectTags` and `SystemTags` (tags in D2) got the first tag's value, so their tags were lost. The register now gets the list's address. Checked in FS-UAE on Kickstart 3.1.4 and 3.2 (`SystemTags` with `SYS_Output`)
- **Every `#pragma tagcall` call warned "implicit declaration of function '__TAGCALL_...'"**, and was typed `int`: it now takes the plain function's prototype, as `__LIBCALL_` calls do
- **`(void) s` of a struct or union was a Mismatch error**: C allows any expression to be cast to void. The operand is still evaluated, so `(void) f()` still calls `f` (`void_struct` probe)
- **`#define __attribute__(x)`, `#define __attribute(x)` and `#define __extension__` were rejected**: the scanner handled the built-in forms even on a `#define` line, so the first two failed with "(( expected after __attribute__" and left `x` defined as a macro (every later parameter named `x` then broke), and the third failed with "token to define is not an identifier". Shims written for SAS/C and other compilers (QuickJS's `amiga_compat.h`) now define them, and the macro then replaces the built-in (`compat_shim` probe)
- **A program's own `__builtin_` function was called under the wrong name**: `static int __builtin_clz(unsigned x) { ... }` (a fallback for a compiler without the builtin) was called as `clz`, an undefined symbol. A `__builtin_` name the unit defines keeps its own name and is not expanded inline
- **UTF-8 in comments warned**: the "UTF-8 encoding in source" warning was given for any line holding UTF-8, though comments skip it and strings keep its bytes. It is now given only for a sequence outside both, where it is skipped
- **A narrow assignment's value used as a word read the wrong width**: `(uc = (unsigned char) x) == 200` compares as a word, and the value was reloaded from the byte's slot with `move.w` (an odd address: the next byte came along, and a real 68000 takes an address error). The value is now extended to any wider use, not only to a long (`t_assign_cmpw`)
- **`AC LINK a.c b.c` broke the second and later C files**: `release_global()` after each unit freed the `-I` directories and `-D`/`-U` definitions, so `#include <stdio.h>` in `b.c` searched freed paths (on the host it ended in the SDK's `/usr/include`), and the `#pragma flibcall` list was never reset, so a second unit walked the first unit's freed entries (crash). Command-line data now lives for the whole run and the flibcall list is cleared per unit (`scripts/link_test.py`)
- **Opening a math library changed the FPU mode for the rest of the program**: on 3.1.4 and 3.2 mathieeedoubbas sets round toward zero (FPCR $10) and 3.2's mathieeesingbas single precision ($40), which then applied to every later FPU operation, including `-math=68881` code. The lazy opens in `ac_ieee.lib` now keep the task's FPCR
- **`(int)` and `(long)` of `float` and `double`** (`.Fs2l`, `.Fd2l`) are now integer code instead of IEEESPFix/IEEEDPFix, which follow the FPU mode (with round to nearest they rounded: `(int)2.7` gave 3). The compiler always calls them, also with `-math=inline`. Out of range values give LONG_MIN or LONG_MAX by sign
- **`continue` in `do ... while`** jumped to the top of the body without evaluating the condition, so the loop ran on (FFmpeg's AAC decoder); `do { ... continue; } while (0)` never ended. It now goes to the test. `break` in a body of one statement also left the enclosing loop instead of this one
- **64-bit statics initialised from an unsigned constant** - `static long long g = UINT_MAX - 10;` was sign-extended and gave -11
- **`static` library base** - `static struct Library *FooBase;` with `#pragma libcall FooBase ...` loaded A6 from an undefined `_FooBase` instead of the variable's label
- **Statements and labels before the first `case`** of a switch (`switch (x) { L: ...; case 1: ...}`) gave "No case" errors. C allows them: they are now compiled, reached only through their labels, and fall through into the first case (`switch_prefix` probe)
- **ALink**: a response file (`@file`) named inside a WITH file stopped after 64 input files with no error; the input list now grows
- **A test of a register parameter used another register's flags** - In a static function that calls nothing, `if (!g)` on a parameter arriving in D0 or D1 could lose its `tst`, so the branch followed the flags of the instruction before (FFmpeg aac encoder, `ff_pns_bits`; probe `param_flags.c`)
- **`float` parameters were `double` in the function's body** - `&x` pointed at a `double`, `sizeof(x)` was 8, arithmetic used the double library calls, and an argument kept more than `float` precision (`sinf((i + 0.5) * k)`). The body now has a `float` local; the calling convention is unchanged (probe `float_params.c`)
- **`*=`, `/=` and `%=` on a `char` or `short` in memory** computed the result and did not store it (FFmpeg `block[0] *= scale`)
- **`a[i++] += x`, `*p++ *= x` and `++*p++` on `float` and `double`** evaluated the left side twice. An address that must not be read again is now kept in a hidden pointer
- **`a op= b` is computed in the common type of `a` and `b`** - `i *= 2.5` truncated 2.5 to 2, `f *= 0.1` rounded 0.1 to `float`, `i /= u` and `i %= ll` divided as the wrong type
- **`op=`, `++` and `--` on bit-fields** changed the whole word, or were rejected (`++b.x`); the value of a bit-field assignment is now the field's, and `b[i++].x = v` evaluates `i++` once
- **The value of a narrow `op=`** - `x = (s <<= 1)` read a long at the short's address, `x = (uc += 200)` sign-extended (probes `compound_types.c`, `compound_once.c`, `increments.c`)
- **Static functions returning a structure, called through a pointer** - The stack-to-register stub of such a function (and of every one under `-parms=both`) took the hidden result pointer for the first argument, so all arguments were shifted by one (FFmpeg aac encoder; probe `struct_result_pointer.c`)
- **Result type of `#pragma libcall` and `flibcall` calls** whose prototype comes before the pragma, as in the NDK's `proto/` headers, was `int`. `FindTask(NULL)->tc_Node` was "No Pointer", `double` and 64-bit results were converted from 32 bits, `ULONG` results compared as signed, and `UWORD` and `WORD` results were not widened (`t_res_arrow`, `t_res_store`, `t_res_ll`, `t_res_dbl`)
- **Calls with floating-point or 64-bit results in one expression** - `f(a) + f(b) + f(c)` with `double` results, or several unsigned-to-`double` conversions, shared one frame slot and lost a value. Values still needed in D0/D1/A0/A1 are now saved before every soft-float operation, and before a `&&`, `||` or `?:` used as a value
- **Narrow and 64-bit mixes** - Storing a `long long` in a `char`, `short` or bit-field, or returning one from a function of narrower type, used the wrong half; so did pointer + `long long`
- **Calls through function pointers** convert their arguments to the parameter types, as named calls do. `ops->read(ctx, 1)` for a `long long` or `double` parameter pushed 4 bytes where the callee reads 8
- **`a = b = c` for structures**, and `f(a = b)` or `(a = b).x`, copied from a wrong address after the first copy
- **`(n = f()) > 0`** with a 64-bit call result lost the low half of the value being tested
- **64-bit arguments for `enum` and `bool` parameters**, and `enum` arguments for 64-bit parameters, were not converted
- **Casting a `long long` to a pointer** took the wrong half; the address of a local converted to `long long` did not assemble
- **Reaching the end of `main`** returns 0 (C99)
- **Conversion to `bool`** gives 0 or 1 for every type (`bool b = 256` was 0)
- **Unsigned narrow `?:`, `+`, `-` and comparisons**, and `!x`, were evaluated at too small a size
- **`&(T){ ... }`** gave the value instead of the address
- **`char` and `short` variables** could be put in an address register (`move.b D0,A6`)
- **Labels in dead code** - `if (0)` and `while (0)` bodies that contain a label are kept
- **Structures over 32K** - Member offsets past 32,767 gave addresses that did not assemble
- **Preprocessor** - A macro that expands to its own name (`#define X X`), including through another macro, no longer loops; comments with apostrophes, commas or parentheses in macro arguments; adjacent operators are no longer pasted together; long backslash-continued macros use less of the line limit
- **Functions returning a function pointer** whose own parameters include one
- **Compared narrow assignments** - `while ((*d++ = *s++) != 0)` stored the byte and then tested the 32 bits at the destination, so the copy ran past the end of the string. The value of an assignment to a `char` or `short` is now compared at its own width, and widened when an `int` is needed
- **`long d = u & ~0x40`** with `u` an `unsigned char` or `unsigned short` (also `|` and `^`, and operands of different signedness) was computed at the narrow width and then sign-extended, so 0x82 became -126 (`t_logic_widen`)
- **Assigning a narrow expression to a `long`**: `r = (s * 960) / t` kept only the low word of the quotient, and `/`, `%`, `?:`, comma and chained assignments of `unsigned char`/`unsigned short` values were sign-extended (`t_narrow_widen`)
- **`d = uc = x`** with `uc` an unsigned narrow variable in a register copied the whole register, not the converted value (`t_narrow_widen`)
- **`#pragma libcall` with 8 or more arguments** loaded only `count & 7` registers, so `NewModifyProp`, `BltTemplate`, `ClipBlit` and `BltBitMap` were called with garbage and no diagnostic. Up to 15 are loaded now (`t_many8`, `t_many9`, `t_many11`)
- **A block holding only a label** (`if (x) { L: ; } y = 2;`) took the following statement into itself, or failed to parse before `else` (`t_label_block`)
- **A local variable or parameter named like a typedef** (`Object *Object`, `struct Message *Msg` under the NDK typedefs) was still read as the typedef. The innermost declaration now decides, as C requires
- **A typedef name as a later declarator** (`double CurrSeg[3], Point[3];`) was rejected; after a comma the name is always the new identifier
- **Duplicate `case` labels**: `default:` before an empty `case 0:` gave a false "Duplicate case", and a real duplicate such as `case 1:` twice was missed when the cases had code. The case values themselves are now compared (`exec_scope.c`)
- **ALink**: a chip or fast memory BSS hunk failed with "unsupported block inside a hunk" (the memory flags were not masked), and A4-relative references to absolute symbols, such as `jsr _LVOOpenLibrary(a6)` in amiga.lib, were refused. The absolute value is now stored as is, as Blink does, with a 16-bit range check
- The inliner's if/else flattening copied the statements after each `if` into both arms before checking the cost, so memory doubled with every `if` in a function: compiling `GenCode.c` took 1.3 GB and ran out of memory on the Amiga. It now gives up after a fixed number of steps (largest compiler source now about 4.5 MB)
- **Struct and union return now follows SAS/C**: the caller pushes the address of its result space after the arguments and the callee copies the value there (and leaves the address in D0). AC used to return a pointer into the callee's freed stack frame, which an interrupt or task switch could overwrite, and which did not link with SAS/C code. `div()`/`ldiv()` through cclib.library now work, since its LVOs expect this layout; with `-cclib`, `<stdlib.h>` now declares the ISO `div_t div(int, int)` forms instead of cclib's result-pointer prototypes, which gave `Mismatch` errors, and the stack stubs return the pointer in D0. Objects built by older AC that return structs must be rebuilt
- `#pragma once`, `#pragma msg ... pop` and other one-line directives could swallow the rest of the file; a re-included `#pragma once` header now ends cleanly
- `test-feature`: the demo includes `<stdbool.h>` and puts `__interrupt` after `static`
- Calls through function pointers could crash the compiler when inlining copied the call (the call-type mark is now a leaf node)
- The address of a register parameter of a static function pointed to a frame slot that was never written
- `-5LL` and `~5LL` folded to 32-bit constants
- No implicit-declaration warning for `#pragma libcall` functions
- An int argument to a `double` (or `float`) prototype parameter, or the reverse (`hypot(3, 4)`), was a "Prototype mismatch" error; it is now converted
- Static `float` initialisers other than a plain literal (`-1.5f`, `(float) 2.5`, `1.0f / 3.0f`, `-INFINITY`) were a "Syntax" error
- `unsigned long` to and from `double`/`float` used the signed conversion, so values from 2^31 up were wrong
- Comparisons with a NaN operand are now false (`!=` true): `IEEEDPCmp` has no unordered result, so the compare helpers (`.FDcmp`, `.FScmp`) check for NaN first
- A comparison of `double` or `long long` operands stored as an `int`/`long` (`long r = x < y;`) was always 0: the 0/1 was stored as a 64-bit pair
- A live comparison result in D0 was overwritten by a following `double` compare (`(x < y) | (x <= y)`)
- Integer literals too big for 32 bits without an `LL` suffix (`1000000000000`, `0x10000000000`) lost their high word; they are now `long long` (C99). Cross builds on a 64-bit host also lost the carry into the high word (`1099511627776ULL`)
- Static `long long` initialisers with constant arithmetic (`1ULL << 40`, `3LL * 1000000000`) and integer initialisers from floating constants (`unsigned long u = 3e9;`) were a "Syntax" error
- `ma.lib`: cbrt, remainder, hypot, acosh, asinh, atanh, round, expm1, exp2, log2, logb, fma, tgamma, lrint/nearbyint and the float/long double forms rewritten or fixed; all 65 functions pass `make test-malib`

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
- **`-code=far` / `-code=near`** (also `CODE=FAR`) - Function calls use `jsr` instead of `bsr` (SAS/C CODE=FAR); `__far` functions are always called with `jsr`, `__near` ones with `bsr`. Default near
- **`-math=inline`** (default when optimising) - Floating-point operators call the `mathieee` libraries in place (`jsr -LVO(A6)`), as SAS/C does
- **`-math=stub`** (and under `-n`) - Call the smaller `.FD*` / `.FS*` helpers instead
- **`ERRORREXX`** (also `errrexx`, `-errorrexx`; `NOERRORREXX` turns it off) - The AmigaOS build sends each error and warning to a message browser: a `newbld` when a file starts and a `newmsg` per diagnostic (class Error or Warning, AC's own message number, the full path of the file, which may be a header, and the line) on the `SC_SCMSG` ARexx port, so editors, IDEs and debuggers integrated with SAS/C (TurboText's `ttx2_sasc`, for example) can step through AC's messages. The browser is `acmsg`, AC's own (`src/acmsg`: window, `SC_SCMSG` port with the `scmsg` commands, options file, editor and build control); SAS/C's `scmsg` is used if only that is installed. The message number is AC's error class number plus one (0 for none), not a SAS/C number. The browser is started at the first message if it is not running; console output is unchanged. New source `ErrRexx.c`. The host build accepts the option and ignores it
- **`-g` source line debug** - Each statement is marked with `DEBUGFILE "file"` / `DEBUGLINE n` for A68k 4.x, which writes SAS/C `LINE` HUNK_DEBUG blocks (one per source file, so functions from headers carry the header's name). The generated code is the same as without `-g`. Assemble with `A68k -d!L` to add HUNK_SYMBOL for every symbol except AC's local labels
- **`@file` response files** - Whitespace-separated words, `"..."` quoting, `#` comment lines
- **cc front end** accepts `-rr` / `-rb` / `-rs` / `-parms=`, `-cpu=`, `-code=` and `-math=`
- **Exit status** - A failed compile returns 20 (RETURN_FAIL) on AmigaOS, so scripts stop; 1 on POSIX hosts. `#error` now fails the compile
- **The Amiga-built `ac` declares a 256K stack**

#### Code generation and optimisation
- **Inlining of small static functions** (when optimising) - A `static` function made of straight-line expression statements ending in one `return`, with no calls and no addresses of its locals, taking and returning 4-byte integers or pointers, is expanded at each later call before register allocation; temporaries used once are forwarded into their use. The Mbed TLS constant-time helpers (`mbedtls_ct_*`) no longer cost a call per limb: TLS handshakes take about 31% fewer cycles on the 68020
- **32x32->64 multiply** - `(long long)a * b` with both operands widened from 32 bits is one `mulu.l` / `muls.l <ea>,Dh:Dl` on the 68020+; on the 68000 `.llmul` skips the cross products when both high longwords are zero (TLS handshakes 23-30% fewer cycles on the 68020)
- **Register allocation** - Locals that are assigned more than once are register candidates (previously any reassignment after a use kept a variable in memory); a slot also read as another type (a union member, the first member of a struct copied whole) or as a bitfield stays in memory. Inliner temporaries of different expressions share registers. TLS handshakes take about 14% fewer cycles on the 68020. Uses are weighted x8 per enclosing loop; D2-D7 are register variables (D0/D1 are the temporaries); A6 can hold register variables; longs that are only moved, added or compared can live in A2/A3/A6; stack parameters and `__regargs` parameters are candidates; pointers that are only indexed get an address register with `(An,Dn)` addressing; char/short register variables keep their width
- **Addressing** - `d8(An,Dn.l)` through register variables, now also with any base when the index is a data register variable (no `add.l Dn,An` per access); on the 68020 `i << k` and `i * 2^k` indexes use the scaled form `d8(An,Dn.l*2|4|8)` (TLS handshakes about 8% fewer cycles); `pea d(An)` for `&p->field`; `(X+c1)+c2` folded into one displacement
- **Frame members** - A constant member or element of a local struct or array (`t.b`, `w[1]`) is addressed directly as `k(A5)`. Previously each access was `lea off(A5),A0` / `k(A0)`, costing an address temporary and 4 bytes
- **Constant shifts** - Shifts by 16-24 use `swap` / `clr.w` / `ext.l` (plus one immediate shift). `x >> 31` is `add.l` / `moveq #0` / `addx.l` (unsigned) or `add.l` / `subx.l` (signed). Neither needs a count register (the 68000 register shift took 8+2n cycles and often a push/pop for the count). `x & 0xFFFFFFFF`, `x | 0` and `x ^ 0` on 32-bit values are folded away
- **Comparisons and 64-bit arithmetic** - A comparison used as a value is branchless: `Scc` / `extb.l` (68020) or `ext.w` / `ext.l` / `neg.l`. `r = (u64)a * b` writes the 68020 `mulu.l` result straight into `r`, and `(u32)(x >> 32)` reads the high longword
- **More peepholes** - The carry of a 32-bit add-with-compare idiom becomes `moveq #0` / `addx.l`, and `neg.l` + `add.l` becomes `sub.l`. A load from a frame slot that was just stored is forwarded from the register, and stores to locals that nothing reads are removed. `move.l ea,Dt` / `op.l Dt,Dn` becomes `op.l ea,Dn`, and back-to-back or redundant `and.l #mask` (after `lsr`, zero extension or `clr.w`+`swap`) are merged or removed. `bcc L1` / `bra L2` / `L1:` becomes `b!cc L2`. An address plus a constant computed in a data register becomes `lea k(An),Am` / `pea k(An)`. `while (n--)` tests compile to `subq.l #1` / `bcs`, and `move.l An,An` is removed. Register liveness now follows branches. 
- **Library calls** - `#pragma libcall` / `flibcall` arguments are evaluated straight into the LVO's registers: complex ones are pushed and popped into theirs, the last is evaluated in place, and simple ones are loaded directly. Previously every argument was pushed, A2-A6 were saved, each register was reloaded from the stack, and the stack was popped (20-25 bytes more per call). Only D2-D7/A2/A3 targets are saved round the call (A2-A5 too for `CCLibBase`). A function that makes library calls saves A6 once in its prologue, unless A6 holds a register variable. Calls fall back to the old sequence for doubles, tagcalls, local bases and targets that hold register variables
- **Frames** - A function without locals no longer needs `link A5` / `unlk` when it makes calls. Parameters become `n(A7)` at the stack depth of each instruction, which is followed through pushes, pops, `pea`, `movem`, branches and jump tables; the frame stays if any of them disagree. A `bra` to a bare `rts` becomes `rts`
- **Register cost** - Outside loops, a stack parameter or computed value used once or twice stays in memory. If the remaining candidates save less than the `movem` save and restore costs, none of them gets a register. A frame slot that was just loaded is not loaded again. amihttp.library (amitls version, 68000) went from 73,032 to 68,148 bytes with this and the two items above
- **Near calls to external functions** - Under `-code=near` (the default), calls to functions in other files are `bsr` too, as with SAS/C CODE=NEAR. That is 2 bytes and a RELOC32 entry less per call than `jsr` abs.l. Alink sends a call that cannot reach its target (another section, or more than 32K away) through a 6-byte `JMP` stub, an ALV, so a program of any size links. This needs the A68k and Alink from this release. amihttp.library (amitls version, 68000) links to 62,440 bytes with `-code=near`, against 68,148 with `-code=far`. Mbed TLS built near passes its self-tests and TLS handshakes, at 406,048 bytes linked against 420,816 bytes (68020)
- **`-data=near`** (also `DATA=NEAR`; default far) - Global and static variables go in the `__MERGED` section and are addressed as `sym(A4)`, as with SAS/C DATA=NEAR. That is 2 bytes and a RELOC32 entry less than abs.l per reference. A `__saveds` function saves A4 and loads it with `_LinkerDB` on entry; before this, `__saveds` generated no code. The keyword also counts when it lands on a pointer return type (`struct X * __saveds f()`). `__far` and `__chip` variables stay absolute in their own `far_data` / `far_bss` sections, and so does anything whose declaration the file cannot see. Entry points called by the OS (library vectors, process entries, hooks) must be `__saveds`, as with SAS/C. amihttp.library (68000) went from 62,440 to 60,380 bytes, and amitls.library (68020) from 378,740 to 374,720. Needs the A68k and Alink from this release
- **Single-register saves** - A `movem` of one register (the A6 save in functions that make library calls, the A4 save of `__saveds`, one register variable) is written as `move.l`, 2 bytes shorter. `move.l` sets the flags and `movem` does not, so this is done only where nothing reads them before they are set again (a pop into an address register leaves them alone)
- **PC-relative literals** - String and floating-point literals are written right after the function that uses them, instead of at the end of the file, and that function reads them as `Ln(PC)`: 2 bytes and a RELOC32 entry less per use. When a function and its literals could be over 32K, they stay abs.l. An unused `static` function's literals now go with it. A `static` function whose body uses a literal is no longer offered for inlining
- **Switch statements** - A jump table is PC-relative words (`DC.w Lcase-Ltab`, read with `move.w tab(PC,D0.l),D0` / `jmp tab(PC,D0.w)`) with no relocations, and one unsigned bounds test (`cmp.l #range,D0` / `bhi`) instead of two; in a function that could be over 32K it stays a table of `DC.l` addresses. A switch with few cases is a chain of `subq.l` / `sub.l` and `beq` over the sorted values, as SAS/C writes it, instead of a call to `.cswitch` and its 8-byte entries, whenever that is no larger
- **`*p++` and `*p--`** - `move.l An,Am` / `addq #k,An` / `op (Am)` becomes `op (An)+` when the copy is not needed afterwards: `while (*s) *d++ = *s++;` is `move.b (A2)+,(A3)+`
- **Unused frames** - Functions that make calls lose `link`/`unlk` when their locals ended up in registers (before, only a `link #0` frame was dropped). The register allocator counts the 6 bytes of `link`/`unlk` saved when registers can hold every local. A push of a constant 0 (`clr.l -(A7)`) no longer stops the frame from being dropped
- **Deferred argument pops** - In straight-line code the stack cleanup after a call is merged into the next call's (`bsr f` / `addq.w #4,A7` / ... / `bsr g` / `addq.w #8,A7` -> one `add.w #12,A7`). A7-relative operands in between are adjusted
- **Smaller peepholes** - `move.w #0,Dn` / `move.b #0,Dn` are `clr.w` / `clr.b` (2 bytes less); `while (n-- > 0)` is `subq.l #1,Dn` / `blt` with no copy of `n`; D0 and D1 count as free at `rts` in a function with no `return` value, which lets more of these apply; the epilogue `movem.l (A7)+,regs` counts as a write of those registers
- **`__asm` parameters in registers** - An `__asm` function reads its parameters from the registers they arrive in, as SAS/C does: a parameter used often stays in its register (D2-D7/A2/A3/A6) or moves to one, the rest are stored to the frame. There is no longer a stub that pushes the registers and calls the body under `_name__asmbody`. Only a function with a parameter in A4, A5 or the frame register keeps the stub. That stub pops its arguments with `addq.w` when there are one or two (2 bytes less than `lea`), and pushes three or more registers with one `movem.l` when they come in register order
- **Register arguments for `static` functions** (when optimising) - A prototyped `static` function takes its first two integer and first two pointer arguments in D0/D1 and A0/A1 and is called as `@name`, as with SAS/C `__regargs`, whatever `-parms` says. Its address (a function pointer, a table entry) is a `_name` stub that loads those registers from the stack, so calls through pointers keep the stack convention. The stub is dropped when nothing takes the address. A call made before the prototype is seen uses the stub. Such functions are still inlined. amitls.library (68020) went from 358,960 to 352,028 bytes
- **Frame stores** - A load from a frame slot is forwarded from the address or data register just stored there, into pushes and memory destinations and into `add`/`sub`/`and`/`or` too (`move.l A6,-8(A5)` / `move.l -8(A5),-(A7)` is `move.l A6,-(A7)`). Calls to runtime helpers (`.rmulu` and the like) no longer stop unread stores to locals from being removed, and stores into slots nothing reads go even when a label follows
- **Small immediates** - `add`/`sub`/`and`/`or`/`cmp.l #k,Dn` with `k` in `moveq` range (and not `addq`/`subq`) is `moveq #k,Dt` / `op.l Dt,Dn` when D0 or D1 is free: 4 bytes instead of 6, and faster on the 68000. On the 68020+, where the immediate form is no slower, this is done only outside loops
- **Register liveness at calls and returns** - D0 and D1 are free after a call that takes no argument in them (a stack-convention C function, or a register-argument one that does not use them), and D1 is free at `rts` when the result fits in D0
- **A6 for register variables** - In a function with `#pragma` library calls, A6 holds a variable only if it is used more than twice as often as the calls (each call saves and restores it)
- **Address arguments** - `&p->field` for an A0/A1 register argument is `lea d(Ap),An` (`move.l Dp,An` first when `p` is in a data register)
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
- **Frames without A5** (when optimising, not with `-g` or `__asm` statements) - Locals are addressed as `n(A7)` too: `link` becomes `subq`/`lea -N(A7),A7`, where N covers only the locals still in memory, and `unlk` becomes `addq`/`lea N(A7),A7`. A5 is then free for a register variable. A function whose stack depth cannot be followed is an internal error, never wrong code. All `return`s share one epilogue at the end of the function
- **Register value tracking** - The peephole optimiser knows which registers hold copies of each other or of a memory operand, through branches and labels (a label takes what all its predecessors agree on). Redundant loads and register copies are removed. Calls forget scratch registers and memory, but a library call keeps its base in A6. Memory values are not tracked in a file that uses `volatile`, or for absolute or custom-chip addresses
- **Cross-jumping** - Identical instruction sequences before a `bra L` and before the code that falls into `L` are kept once. Chains of branches are followed to their end, and code after a `bra`, `jmp` or `rts` that nothing reaches is removed
- **Leaf functions** use the scratch registers D0/D1/A0/A1 for their variables instead of saving D2-D7/A2-A6
- **Small folds** - `move.l #k,Dn` / `neg.l Dn` is one `moveq`; a `moveq #0` before a `move.b` is dropped when only the low byte is used; a dead `ext` is removed; `move.l #k,<mem>` uses `moveq` / `move.l Dn` when a scratch register is free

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
- **`make test-exec`** - Runs the generated code on the Musashi 680x0 emulator for 68000 and 68020, with and without linking through Alink: `src/unittest/exec/exec_{asmreg,builtin,float,frame,heap,init,long32,longlong,regargs,static,string}.c`, checked against Python reference models (`scripts/m68k_exec.py`)
- **`make host-tools`** - Builds A68k 4.x, `m68krun` and Alink for the host
- **Alink near data** - DATA and BSS sections named `__MERGED` are always linked as one hunk, with the BSS part after the data. Alink defines `_LinkerDB` (that hunk + $7FFE), `__BSSBAS` and `__BSSLEN`. HUNK_DREL16 and EXT_DEXT16 fields are made relative to `_LinkerDB` and range-checked; a reference to a symbol outside `__MERGED` is an error that names the symbol. Resolved DREL blocks are no longer copied into the load file, where LoadSeg rejects them. EXT_DEXT16 read the wrong word of the field, and hunks moved by SMALLDATA kept their old section in relocations and symbols; both are fixed
- **Alink LIBRARY objects link on demand** - A plain `.o` named after `LIBRARY` is linked only when something refers to it, as with slink and Blink. Before, it was always linked whole: amihttp.library carried 1,608 bytes of unused runtime helpers
- **`m68krun -a4`** finds Alink's `_LinkerDB` in a linked load file. `make test-exec` also runs the suite linked with `-data=near` on both CPUs
- **Alink ALVs** - A 16-bit PC-relative branch to an XREF (`bsr`, `bra`, `Bcc.w`, `jsr`/`jmp d16(PC)`) that cannot reach its target gets a `JMP` abs.l stub right after the calling hunk, with a RELOC32 entry. The same applies to a RELOC16 branch inside one section that went out of range (an object whose code is over 32K). Other PC-relative fields are still errors when out of range
- **Alink debug hunks** - HUNK_SYMBOL values and the base offset of SAS/C `LINE` / `HCLN` HUNK_DEBUG blocks are moved to each object hunk's place in the merged section (they were copied unchanged, so everything after the first object's code pointed at the wrong place); every HUNK_DEBUG block of a hunk is kept, not only the first; one HUNK_SYMBOL block per output hunk
- **`make check-ascii`** - Compiler sources must be 7-bit ASCII (run by `make test`)
- **`tools/m68krun`** - AmigaOS hunk loader on Musashi: `-c 680x0`, `-t cycles`, `-T` (last 256 control transfers), `call` / `peek` / `poke` commands, checks that D2-D7/A2-A6 survive and the stack balances, cycle counts, a PC-sampling profiler (`M68KRUN_PROFILE`), fake exec (`OpenLibrary`/`CloseLibrary`, guarded `AllocMem`/`FreeMem`/`AllocVec`/`FreeVec`/`AvailMem` with canary write traps), mathieee libraries, and a test-only TCP `m68krun-hostnet.library`
- **Fuzzing** - `scripts/fuzz_expr.py` (random expressions compared against the host compiler) and `scripts/fuzz_reduce.py` (shrinks a failure)
- **Speed** - division and remainder by a constant use a multiply by a magic number (`muls.l`/`mulu.l` 64-bit) on 68020+ instead of `divs.l`; `for` and `while` loops are rotated to test at the bottom; `*p++` pointers prefer address registers; constant folding works on 32-bit values; `a + (x + c)` and `(x + c) << k` move the constant out to an addressing displacement; `strcmp` compares a longword at a time when both strings are even-aligned
- **Frameless functions with rotated loops** - the stack-depth follower used when the frame is dropped learns label depths until no more are found (nested rotated loops), and a `switch` jump table takes its depth only from a `jmp` it has followed
- **Loop-invariant code motion** - in `while`, `do` and `for` loops, a pure integer expression with a multiply, divide or remainder that reads only constants and autos the loop never stores (and whose address is never taken) is computed once before the loop; division and remainder move only by a nonzero constant, and loops with a label or inline assembler are left alone (`exec_frame.c` `t_licm`)
- **One divide for a quotient and remainder** - `a = x / y;` followed by `b = x % y;` (unaddressed autos or constants) computes `b = x - a * y`: a multiply instead of a second divide (`exec_frame.c` `t_divmod`)
- **Cheap test first in `&&` / `||`** - AC records functions without side effects (stores only to their own unaddressed autos, calls only to such functions, no loop, label or goto). When the left operand of `&&` or `||` calls one and the right operand is cheap and cannot fault (autos, globals, constants, arithmetic without division), the right one is tested first. `y > ridge(...) && y < horizon` no longer calls `ridge()` on water rows: backdrop 2.40x -> 1.81x gcc's cycles on the 68020, and 0.88x (faster than gcc) on the 68000 (`exec_frame.c` `t_andorder`)
- **Per-function volatile check** - a volatile access turns these optimisations off for its own function only (`volatile_fn`), no longer for the rest of the file
- **Per-iteration reuse in loops** - inside a loop body, an address or arithmetic expression (with a shift, multiply or divide) that reads only autos the body never stores and appears twice or more is computed once at the top of the body; a constant offset stays a displacement. `tris.vertices[i].x` fields shared one address: 1.52x -> 1.23x gcc's cycles on the 68020, 1.45x -> 1.21x on the 68000. On the 68020 a scale of 2, 4 or 8 is not worth a register (`(An,Dn.l*4)` is free) (`exec_frame.c` `t_bcse`)
- **More loop-invariant code motion** - a divide or remainder by a variable now moves out of the loop too, behind a test that the divisor is nonzero (a loop that never divides cannot trap). So do calls with invariant arguments to *const* functions: pure functions that read no memory but their own autos and parameters, returning 4 bytes or fewer, such as `hash8()`. A variable set once per iteration to an invariant value (`int t = y * 255 / horizon;` inside the x loop) is set before the loop when every read of it follows that store in the same block, which lets `t * 200 / 255` move out as well. Loop-store overlap checks now use each access's real width, so writing one `short` no longer pins the `short` beside it. Backdrop: 1.82x -> 1.35x gcc's cycles on the 68020, 0.89x -> 0.64x on the 68000 (`exec_frame.c` `t_licm2`)
- **16-bit multiplies from operand ranges** - a 32-bit multiply whose operands are provably within 16 bits (`char`/`short` values, `x & 0x7FFF`, `x % 1000`, `x >> 17`, sums of those) uses `muls.w` or `mulu.w`. On the 68000 that replaces a `jsr .rmulu`, and on the 68020 it is 28 cycles instead of 43 for `muls.l` (`exec_frame.c` `t_wmul`)
- **`!x` as a value** - `tst` / `seq` / extend / `neg`, with no branches, as comparisons already were
- **`x == f()` calls first** - for `==` and `!=` against a constant or a plain variable, the call is made first and the variable compared straight from memory, instead of being pushed round the call and popped (`exec_frame.c` `t_notcall`)
- **Inlining functions defined later (`-defer=KB`)** - a non-static function that calls something the inliner does not know yet is parsed but generated later, at the end of the file, with its local trees and symbols kept. So a function defined further down can still be inlined into it. Held functions go out in order when their memory passes the budget (default 128 KB, `-defer=0` turns it off). This costs compiler memory only, never code size: amitls's Mbed TLS code got 608 bytes smaller, because more static helpers are inlined everywhere and then dropped
- **Wider inlining** - `void` functions, `char`/`short` parameters (stack or register) and returns, and bodies with `if`/`else` and early returns (`if (c) return a; s; return b;` becomes `c ? a : (s, b)`). Non-static functions, and bodies with branches, are inlined only while very small (cost 24), because a copy is kept. A condition on an inlined `?:` with constant arms branches on each arm directly, with no 0/1 value made and tested. Dhrystone 1.40x -> 1.25x gcc's cycles on the 68020, 1.47x -> 1.35x on the 68000 (`exec_frame.c` `t_inl6`)
- **Copy propagation** - a top-level `v2 = v1` between unaddressed scalar autos, the only store to v2, with no later store to v1, makes v2 another name for v1. Dhrystone's `Func_1` no longer saves a register to copy a byte
- **Reuse across a function's statements** - the per-iteration reuse of round 4 also runs on the rest of a function body after each top-level statement, and counts the parts of larger expressions there. Dhrystone's `Proc_8` computes its `Arr_2[Int_Loc]` row address once
- **Smaller code fixes** - no `bra` to the very next label; jump-table entries point straight at a case's final target, and nothing dead is left after the table; a struct copy whose addresses are already in A0/A1, or whose destination holds no temporary, loads its copy registers directly (no push / pop round them); `ext` before a byte or word store of only the bytes it left alone is dropped; `Scc / extb.l / neg.l` is not extended again
- **Pointers indexed by a plain variable get address registers** - `p[i]` with a `char` element (no scaling) now counts `p` as an address, so a pointer used only that way goes in A2/A3 instead of a data register copied to A0 on every access (Dhrystone `Func_2`'s string loop)
- **Fewer temporaries pushed in `a + b`, `a & b`, `a | b`** - the side that needs more working registers is computed first, so the other side's value no longer goes to the stack round it (LHA `fillbuf`: `move.l D0,-(A7)` / `move.l (A7)+,D0` per call)
- **Redundant masks removed** - an `and.l #k,Dn` goes when `Dn` already has no bits outside `k` (an earlier mask, or a zero-extended byte/word load, also through register copies), or when only its low byte/word is stored next and `Dn` dies there
- **`__chip` data goes in chip memory** - `__chip` variables were accepted but put in the ordinary DATA/BSS hunks, so on a machine with fast RAM the custom chips could not see them (images, sprites, audio). They now go in `SECTION chip_data,DATA,CHIP` / `chip_bss,BSS,CHIP`, as with SAS/C, and are addressed absolutely under `-data=near`
- **`__fast` data goes in fast memory** - `SECTION fast_data,DATA,FAST` / `fast_bss,BSS,FAST`, addressed absolutely under `-data=near`, as SAS/C does
- **`__interrupt` sets the condition codes from D0** - a `tst.l D0` before the `rts`, as SAS/C does, so an Exec interrupt server's Z flag follows its result (the register restore could leave Z from another register). Together with `__asm`/`register __dn`, `__stdargs`, `__saveds`, `__far`, `__chip` and `__fast`, every keyword NDK `clib/compiler-specific.h` maps its macros to under `__SASC` now works. Test: `make test` check-memkw
- **C23 `typeof` / `typeof_unqual`** (also GCC `__typeof__`, `__typeof`, `__typeof_unqual__`) - a type specifier taking an expression (not evaluated) or a type name, so `#define SWAP(a, b) do { __typeof__(a) t = (a); ... } while (0)` works
- **GCC named variadic macros** - `#define M(f, args...) f(args)` as well as C99 `...` / `__VA_ARGS__`
- **GCC spellings of standard keywords** - `__inline__`, `__const`/`__const__`, `__volatile`/`__volatile__`, `__signed`/`__signed__`, `__restrict`/`__restrict__` and `__alignof`/`__alignof__` are the standard keywords; `__extension__` is accepted and ignored. AC still identifies as SAS/C (it does not define `__GNUC__`), so headers keep their SAS/C branches
- **GCC `__attribute__((...))`** - accepted wherever the SAS/C keyword it stands for is: `chip` (also `section("...chip...")`) means `__chip`, and `far`, `near`, `fast` mean `__far`, `__near`, `__fast`. Other attributes (`aligned`, `packed`, `unused`, `noreturn`, ...) are accepted and have no effect
- **C99 `sqrtf` and `fabsf`** in `<math.h>` (crt/ac_ieee.lib)
- **`snprintf` and `vsnprintf`** in `<stdio.h>`, and the missing `vprintf`, `vfprintf`, `vsprintf` stubs (cclib.library LVOs -996, -738, -744, -750); they were declared but not defined, so programs using them failed to link
- **Warning for calls to undeclared functions** - `implicit declaration of function 'f'`, once per name: such a call assumes `extern int f()`, which gives garbage for a float or pointer result. `-Wno-implicit-function-declaration` turns it off
- **`__chip` / `__far` / `__near` / `__fast` after a typedef name or struct marked the shared type** - `UWORD __chip a[2];` made every later `UWORD` variable chip data (and `struct Image __chip i` every `struct Image`); a chip array also lost its absolute addressing once a later declaration marked the type differently. The keyword now marks a copy, as `const`/`volatile` already did
- **Fast `memcmp`** - with optimisation (or `__builtin_memcmp`), `memcmp` calls go to a new `__ac_memcmp` in `crt/ac_string.s` instead of cclib.library, whose `memcmp` polls for Ctrl-C, checks both buffers with `TypeOfMem` and compares a byte at a time. The helper compares a longword at a time when both pointers have the same alignment (68000-safe) and returns the C result (difference of the first differing unsigned bytes). `memcmp` itself is now faster than gcc's. Test: `exec_frame.c` `t_memcmp` (all alignments, lengths 0-39)
- **Store then reload** - the register-value tracking now also runs after constant stores become `moveq` + `move.l`, so `move.l D0,12(A3)` / `move.l 12(A3),12(A2)` stores `D0` the second time
- **`bench_gcc.py --profile NAME`** - a cycle-exact per-function table for one kernel, AC beside gcc. m68krun's `M68KRUN_PROFILE=1` now charges every instruction's cycles to its own address (it sampled every 97 cycles, which lined up with dhrystone's loop)
- **`(x + c) << k` and `a + (x + c)` work again** - their 32-bit checks tested node sizes that are still 0 when they run, which turned both off; they now check the operands' natural size. A multiply by a power of two becomes a shift before these rules run, and `(x + c) << k` moves the constant out only while it fits an 8-bit index displacement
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
- **64-bit op= through an indexed address** - `p->st[i] += x` on a `long long` with the address in `d8(An,D0.l)` used D0 for the halves and lost the index (Mbed TLS sha512 on the 68000). The address is now put in an address register first (`exec_longlong.c` `t_ll_idxadd`)
- **A local's address as an immediate** - `gen_index` and `gen_binary` could add a frame address as `#off`, which the frameless rewrite cannot move; it is loaded with `lea` instead
- **Float conversion lost D1** - `(float)` of a plain load called `IEEESPFlt` without saving a live D1 (or A1), so `1.0f / (float) n` divided by the wrong value. Present before 4.1 (`exec_float.c` `t_fconv_live`)
- **An address register variable as a scaled index** - with an address register variable as both base and index (`r[k][k]`, k in A6), the index was printed as `D14` and A68k rejected the file. It is now `d8(An,Am.l*s)`. Present before; function-level reuse exposed it (`exec_frame.c` `t_inl6`)
- **Add/sub/and/or popped over the right operand** - with every data register taken, the left operand of `+ - & |` was pushed while the right one was computed into the same temporary, then popped over it. The left operand now comes straight from the stack (`add.l (A7)+,D0`). Present before 4.1 (`exec_init.c` `t_mulspill` once LICM raised register pressure)
- **`unsigned short` widened as signed** - With optimisation on, `unsigned int i = us[k];` (an unsigned char or short stored in a wider variable held in a register) was sign-extended with `ext.l`, so 0xFFFF became -1. The optimiser drops the conversion node, and the assignment then widened by the destination's signedness instead of the source's. Present before 4.1 (`exec_frame.c` `t_widen`)
- **Bitfield initialisers** - A local struct initialised with a bitfield member wrote through a wild address (the packed value was used as a frame offset); static initialisers did not pack bitfields into their storage unit; members of a local aggregate initialiser could be put in registers and lost (`exec_frame.c` `t_bf_init`). Found in Mbed TLS `ssl_tls.c`
- **`volatile` on a typedef** - `volatile ULONG x;` made every later `ULONG` volatile, because the qualifier was added to the shared typedef type
- **`switch` with cases far apart** - Case values spanning more than 2^31 (for example `INT_MIN` and `INT_MAX` in one switch) overflowed the density test, which then chose a jump table and looped forever building it
- **Stack overflow in the SAS/C build**: the preprocessor no longer recurses once per directive line or include end. Long runs of `#define`/`#if` (mbed TLS config headers) used to exhaust the stack and trip the SAS/C stack-check panic, whatever `__stack` was set to. Handlers now ask `ac_getline()` for the next line, and it reads that line in its own loop.
- **String literals cut at an embedded NUL**: `"\x2b\x81\x04" "\x00\x22"` was emitted, and measured by `sizeof`, only up to the `\x00`, in expressions, static and auto `char[]` initializers and concatenations. Mbed TLS OIDs containing `00` (the secp384r1 and secp521r1 curves) were truncated, so P-384 certificates failed to parse. The lexer now records the literal's length, and `strcpy` of a literal still stops at its first NUL (`exec_init.c` `t_strnul`).
- **Register variables beside struct copies and unions**: a struct whose first member lived in a register was copied whole (`t = s`) from memory, losing the register value, and a union's `long` member in a register did not see stores through its `short` member (`exec_init.c` `t_regalias`).
- **Short arithmetic arguments pushed as words**: a call argument such as `lib_NegSize + lib_PosSize` (`UWORD + UWORD`) was pushed as 2 bytes while the callee read 4. In amitls' `ExpungeLib` this passed `FreeMem` a size of `(neg+pos)<<16 | junk`, corrupting the memory list. Every argument now takes a full longword (`exec_init.c` `t_wordarg`).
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
