# Changelog

All notable changes to the A68k assembler are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- **Source line debug** - `DEBUGFILE "name"` and `DEBUGLINE n` directives; each hunk gets
  SAS/C-format `LINE` HUNK_DEBUG blocks (base offset, `LINE`, file name, then line/offset
  pairs), one per source file. Lines in BSS are ignored; DEBUGLINE with no code after it
  is replaced by the next one. AC writes these with `-g`
- **Relocatable small-data references** - `sym(A4)` (or the register a `NEAR` directive
  named), where `sym` is a label in a DATA/BSS section or an XREF, assembles to a
  HUNK_DREL16 or EXT_DEXT16 reference that the linker makes relative to `_LinkerDB`
  (SAS/C `__MERGED` near data). Before this, local labels gave "Relocatability error" and
  XREFs became EXT_REF16. AC writes these with `-data=near`
- **68881/68882 FPU** (new `Fpu.c`), enabled separately from the CPU with `-c68881`/`-c68882` or `MACHINE 68881`/`68882` (on a 68020 or later), and always in 68080 mode; a 68040 does not imply one (68LC040) - `FP0`-`FP7`, `FPCR`/`FPSR`/`FPIAR`;
  `.S .D .X .P` size suffixes; `FMOVE` (all directions, control registers), `FMOVEM`
  (data and control register lists), the general arithmetic, compare and transcendental
  ops, the 68040 `FS`/`FD` rounding forms (`FSADD`, `FDMUL` ...), `FTST`, `FBcc` (.W/.L, all
  32 conditions, `FBRA`), `FScc` and `FNOP`. Not yet: `FMOVECR`, `FSINCOS`, `FDBcc`,
  `FTRAPcc`, `FSAVE`/`FRESTORE`, dynamic `FMOVEM` lists and `.D/.X/.P` immediates
- **68080 integer extensions** (68080 mode only) - `ADDIW.L`, `CMPIW.L`, `MOVIW.L`,
  `MOVS`/`MOVZ` (.B/.W, both directions), `EXTUB.L`/`EXTUW.L` and `DBcc.L` (32-bit counter),
  encoded from the AC68080 programmer's reference. Several need a recent core (`MOVIW`
  and `MOVZ` 12870+); bank (`B`/`E` register) extensions are not supported
- **Self-checking encoding tests** - `tests/check_listing.py` assembles a file and compares
  each line marked `; =HEX` with the listing: `tests/cpu020_fpu.s`, `tests/cpu080_int.s`

### Fixed
- **"32767" printed on the console for long sources** - the `-z` debug display was "off" by starting at line 32767, so any source that long (AC's output for a big C file) printed that line number on stderr. Off is now no line at all, and `-z` without an end runs to the end of the file
- **Phase error at the 32K limit** - `jsr`, `lea` and other references to a label almost 32K back
  were absolute long in pass 1 and PC-relative in pass 2, when branches shortened in between
  brought the label into range (`tests/far_backref.s`). They now stay absolute long
- **Relocations after an empty `SECTION`** pointed one hunk too far: pass 2 dropped the
  empty section that pass 1 had already numbered. Empty sections are now kept as 0-length
  hunks (`tests/empty_section_reloc.s`). Where the wrong hunk existed, the program got wrong
  addresses with no error
- **Global `.name` labels** - XDEF, XREF and PUBLIC of a `.name` symbol (compiler runtime
  helpers such as `.cswitch`, `.lmuls`) now mean the global symbol; it was exported as a
  local label (`.cswitch$0`). Other `.name` labels are still local to the preceding label
- An INCLUDE directory too long for the path buffer is skipped instead of overflowing it
- **Source files over 32,767 lines** - Symbols defined after that line were reported as
  undefined or used before definition
- **MOVEM register ranges in 68080 mode** - `movem.l d2-d7/a2,-(a7)` gave "Error in operand format" and `d0-d3` was taken as an AMMX `En-Em` range; that range syntax is now parsed only for AMMX instructions (`tests/cpu080_int.s`)
- **XREF after a forward reference** - `bsr _f` (or any use) before `XREF _f` no
  longer stops with "Undefined Symbol": the XREF turns the forward reference into
  the external, as when the XREF comes first. AC's near-code calls to external
  functions rely on this

## [4.01] - 2026-11-10

### Added
- **68080 / Apollo AMMX mode** — AMMX opcodes assemble only when enabled
- Command-line switch `-c68080`
- Assembler directives `CPU 68080` / `MACHINE 68080`
- Classic targets via `CPU 68000` (default) — AMMX mnemonics are unknown opcodes
- AMMX instructions from Apollo docs: LOAD/LOADI, STORE/STOREC/STOREI/STOREILM/STOREM,
  PADDx/PSUBx (incl. unsigned saturate), PAND/POR/PEOR/PANDN, PAVGB, PMULxx,
  PCMPccB/W, PMINx/PMAXx, PACKUSWB/PACK3216, UNPACK1632, VPERM, TRANSHI/TRANSLO,
  BFLYW, BSEL, C2P, LSLQ/LSRQ, BANK
- Apollo registers `E0`–`E23` and `B0`–`B7` (68080 mode only)
- Immediate splat via `.W` size suffix (e.g. `PADDW.W #$8100,D1,D2`)
- Smoke test: `tests/cpu080_ammx.s`

### Fixed
- Bare absolute size suffixes `n.w` / `n.l` (e.g. `move.l 4.w,a6`) — parenthesised
  `(n).w` / `(n).l` unchanged; register stems like `d0.w` are not treated as absolute
- JMP/JSR no longer silently shorten absolute constants to Abs.W (e.g. `jmp $00000000`
  stays Abs.L / `4EF9` so runtime destination patches remain safe; use `.w` to force Abs.W)
- `CPU 68020` / `-c68020` (and 010/030/040/060) now set the real `CpuType` instead of
  collapsing to 68000; AMMX still requires 68080
- 68020+ `TST An` and PC-relative `TST` accepted (68000 still rejects; `TST.B An` illegal;
  CLR/NEG/NOT EA rules unchanged). Test: `tests/cpu020_tst_an.s`

### Notes
- Full 64-bit immediates beyond 32-bit `CalcValue` limits should use `.W` splat where possible
- Encodings follow the Apollo AMMX PRM / public vasm Apollo tables

## [3.01] - 1991-04-16 (A68kEnh)

### Added
- Support for 'MOVEC' instruction with control register mnemonics:
  - CAAR, CACR, DFC, DTT0, DTT1, ISP, ITT0, ITT1, MMUSR, MSP, SFC, SRP, TC, URP, USP, VBR
- Partial 68020+ instruction support (see TODO for remaining instructions)
- Bit field instructions (BFCHG, BFCLR, BFEXTS, BFEXTU, BFFFO, BFINS, BFSET, BFTST)
- Long division instructions (DIVS.L, DIVSL.L, DIVU.L, DIVUL.L)
- Long multiplication instructions (MULS.L, MULU.L)
- Scale factor support ('*1', '*2', '*4', '*8')
- Odd offsets support
- 32-bit offsets

### Changed
- Enhanced instruction support for 68020+ processors
- This version represents the continuation of A68k development with 68020+ support

## [2.71] - 1991-04-16

### Fixed
- Enforcer checks were being generated if command-line parameters that took a numeric value had no value or the value was invalid
- CalcValue was attempting to look up a label in the symbol table, which having not been allocated yet was causing a null pointer to be dereferenced

### Added
- Function prototyping has been added
- All function prototypes are in a new include file, protos.h, which is included by A68kdef.h
- Prototyping can be disabled (for compilers which do not support it) by defining the symbol __NOPROTO

## [2.70] - 1991-02-25

### Fixed
- The definition of tempstr in WriteSymTab (24 bytes) was being overrun in some cases, causing A68k to hang
- If A7 was in a list of registers in the source operand of a MOVEM instruction, all registers would be moved (i.e. the mask was set to 0xFFFF)
- Octal or binary values that set bit 31 were being flagged as overflow errors
- ORGs were unnecessarily restricted when the -s flag was specified

### Added
- A new INCBIN directive has been added
- The opcode TTL is now accepted as a synonym for TITLE
- A new command-line keyword (-g) has been added to cause all undefined symbols to be treated as XREF
- The register list in a MOVEM instruction can now be an immediate operand which specifies the actual mask bits
- The default value for the -q option has been changed from 10 to 100

### Changed
- The file mode in the creat() call in xopen() has been changed from 1 to 0644
- All initialized fields in opcodes.c have been made global for compatibility with more compilers

## [2.62] - 1990-03-19

### Added
- A new command-line keyword (-m) has been added
- It must be immediately followed by a number which specifies the offset from the beginning of a small data section to the base register specified in the NEAR directive (defaulting to A4)
- If this parameter is omitted, the offset defaults to 32768 bytes
- This parameter is meaningful only if the NEAR directive is used

## [2.61] - 1990-01-11

### Fixed
- ORG and RORG at the beginning of the program were being processed incorrectly
- A branch instruction to its own label would cause phase errors
- The instruction was being shortened on pass 2 but not on pass 1

### Added
- Labels may begin with '@' if the next character is not numeric (to avoid confusion with octal constants)
- Write errors now cause A68k to terminate gracefully with an appropriate error message

## [2.6] - 1989-11-02

### Fixed
- If a space is left between a file keyword and the file name, the source file was scratched
- All code using post-increment addressing in references to toupper() has been reworked to avoid post-increment
- The spelling of the include files A68kdef.h and A68kglb.h has been made correct as to case
- If comments immediately follow the operands of an XDEF, XREF, or PUBLIC statement with no intervening white space, A68k would hang
- Numeric values (any radix) which do not fit into 32 bits were not being flagged
- DC statements with no operands were not being flagged
- The -f option was suggesting short branches where the displacement would be zero, which is illegal
- Branches outside the current section had the offset set to zero
- ADDI, ANDI, CMPI, EORI, ORI, and SUBI instructions whose source operand was not immediate were not being flagged
- Unary NOT of a byte or word immediate operand whose value was negative was being flagged as a size error
- All forward branches were rejected when the NEAR directive was active

### Added
- Single-byte immediate operands are now padded with a high-order byte of zero, rather than being sign-extended
- The message "Error in operand format." has been changed to "Addressing mode not allowed here." in places where the latter message is more appropriate
- If the -q option species a value of zero (or no value is given, defaulting to zero), all console output will be suppressed except for error messages
- The 128-byte restriction on constant length no longer applies to the entire code generated by a single DCB statement
- Forward branches are now optimized
- The -d switch can now be followed by an optional prefix string (with or without a leading !) which specifies which symbols should or should not be included in the symbol table dump

## [2.5] - 1989-06-18

### Fixed
- Upon normal termination, A68k occasionally crashed in quit_cleanup by trying to free the relocation table twice
- MEMF_CHIP and MEMF_FAST bits were being set in the hunk length, rather than in the hunk type
- BCHG.L, BCLR.L, BSET.L, and BTST.L were causing phase errors
- PC-relative offset to a label was calculated as two bytes too great for MOVEM instructions

### Added
- If the length code on an opcode is not .B, .W, .L, .S, or omitted, it will be flagged as an error
- JMP.S and JSR.S are flagged as errors
- Operands of the form (xxxx).W and (xxxx).L are now supported
- All optimization can be disabled by the new -n switch
- The NEAR directive can now take a single operand, which can be any address register (or equated symbol) except A7
- Instructions of the form BTST Dn,#nn are no longer flagged

## [2.42] - 1989-01-10

### Fixed
- Small code/data conversion was sometimes taking place when no NEAR directive was active

## [2.41] - 1989-01-06

### Fixed
- The second operand of LINK instructions was being erroneously flagged
- If a macro was used before it was defined, it was being expanded during pass 2 but not during pass 1, causing severe phase errors

## [2.4] - 1989-01-04

### Fixed
- If comments immediately followed the operands of a DC statement with no intervening white space, A68k would hang
- In command line parsing, the space between the -w and 15000 would cause A68k to look for a source file called "15000"
- If an INCLUDE file that is skipped on pass 2 contains a macro call, subsequent uses of \@ (macro sequence number) are subsequently flagged

### Added
- ORG and RORG are now fully implemented
- The SET symbols A68k, a68K, and a68k are defined in the same way as A68K, making it effectively case-insensitive
- MOVEM and REG now accept equated register names (EQUR) in register lists
- INCLUDE files will now be skipped on pass 2 even when a listing file is requested, if the listing has been turned off by a NOLIST directive
- A new switch (-f) causes forward branches that could be coded as short branches to be flagged
- A limited small code / small data model has been provided
- Miscellaneous optimizations, for speed, including:
  - Most of the object code generator in pass 1 is bypassed
  - If GetValue gets a single term it takes a short cut
  - IsOperator now uses a table look-up
  - Instructions now only searches that portion of the opcode table whose opcodes start with the same letter

## [2.31] - 1988-11-30

### Fixed
- Even though a macro definition was being skipped by IFxx/ENDC, its ENDM directive was still being detected, causing spurious diagnostics
- NOP was not being recognized
- Symbols defined in the current module and declared as PUBLIC were not being written to the object code file when -d was specified
- Conversion of 0(An) to (An) was causing errors in the MOVEP instruction
- User macros containing invalid opcodes caused A68k to get lost when returning to the outer source file
- Large values of -w (over 6000 or so) would cause a visit from the Guru
- Although user macros are no longer displayed when -q is a negative number, the calling file's name was still being displayed at the end of the macro

## [2.3] - 1988-11-21

### Added
- All file I/O has been rewritten to use level 1 I/O (open, creat, close, read, write, and lseek) instead of level 2 I/O
- A68k now does its own buffering and unbuffering to reduce system overhead and increase speed
- All assembler directives have been incorporated into the opcode table
- Miscellaneous code optimization for additional speed

## [2.2] - 1988-11-04

### Fixed
- Macro definitions within an INCLUDE file were disabling the test for skipping the file on pass 2
- Errors encountered in an INCLUDE file on pass 1 were not disabling the skip of the file on pass 2
- XDEF information and optional symbol table dumps were not being written to the object code file for any hunks that did not contain relocatable code or data

### Added
- If the -q option is specified as a negative value, user macros are no longer included in line number displays, reducing clutter
- Some source code has been re-arranged to reduce size

## [2.1] - 1988-11-01

### Fixed
- Macro definitions that span two chunks of memory were causing garbage and probably a crash when the macro was being expanded
- Statements such as EQU and SET were not being flagged as illegal forward references if referencing a label defined on the same line
- The position within macros and INCLUDE files was sometimes out by one line when reported in error messages

### Added
- If the -q option is specified as a negative value, line numbers will be displayed as positions within the current module
- INCLUDE files can be skipped on pass 2 even if they contain SET statements
- The values of all symbols SET in the INCLUDE file are stored in a separate table and are patched when the INCLUDE file is skipped

## [2.00] - 1988-10-26

### Fixed
- The last digit of the statement number display was not being erased before displaying error messages
- A68k would go into a loop if a user macro was missing an ENDC directive

### Added
- The highest statement number displayed at the end of each pass is now left on the screen
- The symbol table is now built using a hashing algorithm
- If A68k terminates abnormally for any reason, the object file is scratched (unless the -k option is set)
- Any INCLUDE files which cannot be found are flagged as errors in pass 1, and the assembly is aborted at the end of pass 1
- Missing ENDC directives are flagged in macro expansions
- If an INCLUDE file doesn't generate any code and no listing file is required, it won't be read again in pass 2

## [1.24] - 1988-10-11

### Fixed
- MOVEA to a data register was not being flagged, even though all other invalid addressing modes were
- Attempts to ORG out of the current hunk (including to an absolute address) were not being flagged
- If the size of the bottom of the primary heap (symbols and macro text) exceeded 32K, any further macro definitions would expand as endless garbage
- If the size of the bottom of the primary heap (symbols and macro text) exceeded 64K, any further external symbols (XDEF) would be flagged as relocatability errors upon each reference

### Added
- Where statement numbers are displayed as fixed-length fields, their maximum length has been increased from 4 digits to 5
- The PUBLIC directive has been implemented
- Any labels defined as PUBLIC will be treated as XDEF if defined within the current module, and XREF otherwise

## [1.23] - 1988-09-20

### Fixed
- The test for a third operand was producing erroneous error messages on instructions whose second operand was in immediate mode

## [1.22] - 1988-08-31

### Fixed
- Expressions of the form R-A, where R is a relocatable term or expression and A is an absolute term or expression, were being flagged as relocation errors
- Instructions with three operands were not being flagged as errors

### Added
- Excess spacing has been removed from the listing file
- If the first statement in the source file is TTL or PAGE, an empty page is no longer produced at the start of the listing

## [1.21] - 1988-07-29

### Fixed
- The instruction BTST.L #8,D0 had a long-word value generated for the bit number
- This bug also applies to BSET, BCLR, and BCHG
- The .L specification is now ignored

## [1.2] - 1988-07-19

### Fixed
- A reference to the label of the current instruction was being converted to PC-relative on pass 2 but not on pass 1, causing phase errors
- All string-type DC statements, regardless of length, were being treated as DC.B
- DC.W and DC.B statements were not being checked to ensure that their values would fit into a word or a byte respectively
- If a comment line had white space preceding the asterisk, A68k would hang
- If an instruction with no operands followed MOVE.L #rel,D0 where "rel" was a relocatable symbol, the RTS (etc.) would have its nonexistent operands flagged as invalid
- SECTION names enclosed in quotes were not being handled correctly
- Source modules that did not generate any code, data, or BSS areas, but only defined symbols, were generating incomplete object modules

### Added
- Jeff's experimental hunk code (prefixing hunk names with a sequence number before adding to the symbol table) has been permanently incorporated
- The macro parameter \0, which is replaced by the size specification in the macro call (B, W, or L, defaulting to W) is now supported
- Operands of the form 0(An) will be treated as (An)

## [1.12] - 1988-05-25

### Fixed
- If an instruction with no operands (e.g. RTS) followed a MOVE.L #label,D0 the RTS would be flagged with a relocatability error

## [1.11] - 1988-04-06

### Fixed
- A68k would go into a loop while processing the arguments of a macro call, if these arguments are followed by comments separated from the arguments by one or more tab characters, and the -t switch is specified on the command line
- The operand alignment checks were erroneously testing certain instructions that should be exempt

### Added
- A listing file name can now be specified with the -x switch
- DS statements with more than one operand are flagged and ignored
- A character string used as a numeric value is flagged and set to zero if it is more than four characters long

## [1.10] - 1988-03-20

### Fixed
- BSS sections were not being written to the object code file except for a BSS section at the end of a program
- If a source module contained a mixture of lengths (8, 16, or 32 bits) in external references (XREF) to the same label, all references were being treated as if they has the length of the first reference

### Added
- DS operands that are either a forward references or relocatable are now flagged
- Short branches (Bcc.S, including BRA and BSR) to the next instruction (i.e. a displacement of zero) are illegal and are now flagged

## [1.07] - 1988-03-11

### Fixed
- Instructions that take no operands (such as RTS) were being flagged if they had comments that were not preceded by a semicolon

### Added
- The following synonyms have been added:
  - CSEG for CODE (Aztec compatibility)
  - DSEG for DATA (Aztec compatibility)
  - ENDIF for ENDC (Assempro compatibility)
  - = for EQU (Assempro compatibility)
  - | for ! (Assempro compatibility)
- Strings and character values may be delimited by either apostrophes (') or quotation marks (")
- The object code file will be scratched if any errors were found, unless the -k (keep) flag is set
- The symbol .A68K is automatically defined at the beginning of each assembly as a SET symbol with an absolute value of 1
- The symbol table insertion routine has been greatly speeded up

## [1.06] - 1988-03-06

### Fixed
- Lines skipped by IFxx/ENDC were not being counted in the line number given in error messages
- DATA and BSS sections may be unnamed, or have names the same as CODE sections
- CHIP and FAST options on the CODE, DATA, and BSS synonyms for the SECTION directive were not being handled correctly
- XDEF records and symbol table records (if desired) were not being produced for symbols defined ahead of the first object-code producing instruction

### Added
- The CNOP instruction can now force alignment relative to any boundary up to 128 bytes
- The -q switch has been added to change the frequency with which progress reports are displayed on the console
- The -t switch has been added to keep any tabs in the source file when producing the listing file
- Any single-operand instruction with two operands, and any no-operand instruction with any operands, will be flagged
- Relocatable 8- or 16-bit immediate operands will be flagged
- Named local labels are now supported
- An alignment error will be flagged in various cases
- If a section is found to contain no data, A68k will back up to its beginning and overwrite it with the next section

## [1.05] - 1987-10-30

### Fixed
- If a section was continued later in the program, bad relocation information was being generated for the continuation of the SECTION

### Added
- All console output except for error messages is now sent to stderr
- Console (stderr) output has been modified to require fewer lines on the screen
- If an error occurs while expanding a macro or INCLUDE file, the position of the call in each outer file is given along with the position in the current (innermost) file

## [1.04] - 1987-10-21

### Fixed
- MOVE was being converted to MOVEQ regardless of operand size
- Modifications to version 1.03 caused bad relocatable entries to be generated

## [1.03] - 1987-10-14

### Fixed
- A situation was causing phase errors with XDEF and BRA instructions
- If the first operand of an two-operand executable instruction contained a character term containing a left or right parenthesis, it would generate error messages and be incorrectly evaluated
- Labels that don't begin in column 1 (denoted by a trailing colon) caused a Guru Meditation
- Certain ADD and SUB instructions using PC-relative addressing may cause phase errors

### Added
- The -z option has been added to display the current source program line on stdout as it is read
- Bcc, BSR, and DBcc to labels in other than the current section is now supported
- PC relative mode will be generated for backward references to labels within the current CODE section
- The cumulative sizes of all sections by type (i.e. CODE, DATA, and BSS) will be displayed at the end of the listing file and the console display
- In the symbol table dump, section names will no longer be indicated just as SECTION, but rather as CODE, DATA, or BSS, depending on type

## [1.02] - 1987-09-09

### Fixed
- Duplicate labels were not being flagged
- XDEF symbols were not being dumped to the object code file when the -d option was set

### Added
- A header file is now supported
- An equate file can now be produced
- No symbol table dump will be produced unless the -x (cross-reference) switch is set

## [1.01] - 1987-08-20

### Fixed
- Long-word constants and storage areas were being aligned on a double-word boundary
- If a label on an END statement or the first statement of a SECTION was named in an XDEF statement, it would not be written to the object code file
- If the last statement in the source file was not terminated with a newline character (premature EOF), it was being ignored altogether
- A register list as the source operand of a MOVE instruction was not being flagged as an error
- MOVE from USP was generating incorrect code
- MOVE from SR or CCR to an address register was generating incorrect code rather than being flagged

## [1.00] - 1987-06-18

### Added
- Initial release of A68k assembler
- Support for Motorola 68000 series assembly language
- AmigaDOS object file format output
- Motorola S-record format output option
- Symbol table with hashing
- Macro support with parameter substitution
- INCLUDE file support
- Cross-reference listing
- Multiple addressing modes
- Expression evaluation
- Conditional assembly (IFxx/ENDC)
- Section support (CODE, DATA, BSS)
- Relocation support
- Error reporting with line numbers
- Command-line options for various features

---

## A68k Features Summary

### Core Functionality
- **Motorola 68000 Series Support**: Full support for 68000, 68010, with partial 68020+ instruction support (see TODO for completion status)
- **AmigaDOS Object Format**: Native AmigaDOS hunk format output with proper relocation
- **Motorola S-Records**: Alternative S-record format output for cross-platform compatibility
- **Symbol Table**: Hash-based symbol table with unlimited symbol capacity
- **Macro System**: Full macro support with parameter substitution and nesting
- **INCLUDE Files**: Nested include file support with search path specification
- **Cross-Reference**: Complete cross-reference listing with line number references
- **Expression Parser**: Full expression evaluation with operator precedence
- **Conditional Assembly**: IFxx/ENDC conditional compilation directives
- **Section Support**: CODE, DATA, BSS section management with CHIP/FAST memory attributes
- **Relocation**: Complete relocation support for external references
- **Error Reporting**: Comprehensive error reporting with source line display
- **Optimization**: Branch optimization, instruction size optimization, PC-relative addressing
- **Small Code/Data Model**: Limited small code/data model support with NEAR/FAR directives

### Command Line Options
- `-d`: Dump symbol table to object file
- `-e`: Generate equate file
- `-f`: Flag unoptimized forward branches
- `-g`: Treat undefined symbols as XREF
- `-h`: Include header file
- `-i`: Specify include directories
- `-k`: Keep object file even if errors occur
- `-l`: Generate listing file
- `-m`: Set small data offset
- `-n`: Disable all optimizations
- `-o`: Specify object file name
- `-p`: Set page depth
- `-q`: Set quiet interval
- `-s`: Generate S-record format
- `-t`: Preserve tabs in listing
- `-w`: Set hash table and heap sizes
- `-x`: Generate cross-reference listing
- `-y`: Display hashing statistics
- `-z`: Debug mode with line display

### Supported Directives
- **ORG/RORG**: Origin and relative origin
- **DC/DS/DCB**: Data constant, data storage, data constant block
- **EVEN/CNOP**: Alignment directives
- **SECTION**: Section definition with memory attributes
- **CODE/DATA/BSS**: Section type synonyms
- **EQU/SET**: Symbol definition
- **XDEF/XREF/PUBLIC**: External symbol declaration
- **MACRO/ENDM**: Macro definition
- **INCLUDE**: Include file
- **IFxx/ENDC**: Conditional assembly
- **EQUR/REG**: Register equates
- **INCBIN**: Include binary file
- **NEAR/FAR**: Small code/data model
- **TITLE/PAGE**: Listing control
- **LIST/NOLIST**: Listing control
