# TODO

This file contains the current status and future plans for the A68k assembler project.

## Current Status

### A68k (Charlie Gibbs + Willi Kusche + amigazen)
- **Status**: Complete for 68000/68010, partial 68020+ support, 68080 AMMX gated mode
- **Version**: 4.01 (November 10, 2026)
- **Architecture**: Motorola 68000 series (68000/68010 complete, 68020+ partial, Apollo 68080 AMMX)
- **Target**: AmigaDOS
- **License**: Freely distributable (non-commercial use)
- **Note**: AMMX opcodes require `-c68080` or `CPU 68080`

## Completed Features

### Core Assembler Features
- [x] Motorola 68000/68010 instruction set support (complete)
- [x] AmigaDOS object file format output
- [x] Motorola S-record format output
- [x] Symbol table with hashing
- [x] Macro system with parameter substitution
- [x] INCLUDE file support with nesting
- [x] Cross-reference listing
- [x] Expression parser with operator precedence
- [x] Conditional assembly (IFxx/ENDC)
- [x] Section support (CODE, DATA, BSS)
- [x] Relocation support
- [x] Error reporting with source line display
- [x] Branch optimization
- [x] Instruction size optimization
- [x] PC-relative addressing
- [x] Small code/data model (limited)
- [x] Function prototyping support
- [x] INCBIN directive
- [x] ORG/RORG directives
- [x] Various addressing modes
- [x] Register equates (EQUR/REG)
- [x] External symbol handling (XDEF/XREF/PUBLIC)

### 68020+ Enhancements (Partial)
- [x] 68020+ instruction support (partial)
- [x] Bit field instructions (BFCHG, BFCLR, BFEXTS, BFEXTU, BFFFO, BFINS, BFSET, BFTST)
- [x] Long division instructions (DIVS.L, DIVSL.L, DIVU.L, DIVUL.L)
- [x] Long multiplication instructions (MULS.L, MULU.L)
- [x] Scale factor support ('*1', '*2', '*4', '*8')
- [x] Odd offsets support
- [x] 32-bit offsets
- [x] MOVEC instruction with control registers
- [x] Various 68020+ addressing modes

### 68080 / AMMX (Gated)
- [x] `-c68080` / `CPU 68080` mode switch (AMMX disabled by default)
- [x] Core AMMX arithmetic / logic / pack / permute / load-store set
- [x] E0–E23 and B0–B7 register names in 68080 mode
- [ ] Full 64-bit immediate parsing beyond 32-bit CalcValue
- [ ] Complete STOREM3 / TEX / MINTERM coverage and encoding validation
- [ ] Exhaustive encoding cross-check against Vampire / vasm golden binaries
- [x] 68080 integer extensions: ADDIW/CMPIW/MOVIW, MOVS/MOVZ, EXTUB/EXTUW, DBcc.L (`tests/cpu080_int.s`)
- [ ] 68080 integer: bank (A/B) extensions, CLR8/16/32, MOVE8/16/32, PERM, MOVE2, MOVZ2
- [ ] Run tests/cpu080_int.s results on real Vampire hardware

## In Progress

### 68020+ Instruction Completion
- [ ] Complete implementation of remaining 68020+ instructions
- [ ] Implement missing addressing modes
- [ ] Add validity checks for register pair operands
- [x] MULU.L / DIVU.L encodings documented in tests/cpu020_muldiv.s
- [ ] Complete remaining 68020 test case validation

## Planned Features

### Short Term (Next Release)
- [ ] Complete 68020+ instruction set support
- [ ] Implement remaining missing instructions:
  - [ ] Bcc.L (long branches)
  - [ ] BKPT (breakpoint)
  - [ ] BRA/BSR (long forms)
  - [ ] CALLM (call module)
  - [ ] CAS/CAS2 (compare and swap)
  - [ ] CHK/CHK2 (bounds checking)
  - [ ] CMP2 (compare two)
- [ ] Implement missing addressing modes
- [ ] Add comprehensive test suite
- [ ] Improve error messages for 68020+ features

### Medium Term
- [ ] Enhanced optimization for 68020+ processors
- [ ] Improved small code/data model
- [ ] Better integration with modern Amiga development tools
- [ ] Enhanced macro system with more features
- [ ] Improved listing file formatting
- [ ] Better error reporting and diagnostics
- [ ] Support for additional object file formats

### Long Term
- [ ] Modern C compiler integration
- [ ] IDE integration
- [ ] Debugging symbol support
- [ ] Source-level debugging integration
- [ ] Performance profiling support
- [ ] Code analysis tools
- [ ] Documentation generation

## Known Issues

### A68k (Current Version)
- [ ] Some edge cases in expression evaluation
- [ ] Limited small code/data model implementation
- [ ] Some optimization opportunities missed
- [ ] Limited error recovery in some cases
- [ ] Incomplete 68020+ instruction implementation
- [ ] Missing validity checks for some operand combinations
- [ ] Some test cases fail validation
- [ ] Incomplete addressing mode support
- [ ] Need better error messages for unsupported features

## Technical Debt

### Code Quality
- [ ] Modernize C code to current standards
- [ ] Improve code documentation
- [ ] Add comprehensive unit tests
- [ ] Improve error handling
- [ ] Add input validation
- [ ] Improve memory management
- [ ] Add bounds checking

### Build System
- [ ] Modernize build system
- [ ] Add cross-compilation support
- [ ] Improve dependency management
- [ ] Add automated testing
- [ ] Add continuous integration
- [ ] Improve packaging

### Documentation
- [ ] Update user manual
- [ ] Add developer documentation
- [ ] Create migration guide
- [ ] Add examples and tutorials
- [ ] Improve inline documentation
- [ ] Add API documentation

## Lowest Priority (Future Versions)

These items sit below finishing 68020+, hardening AMMX, and general tooling work.
Do not schedule them ahead of Short / Medium / Long Term items above.

### FPU: 68881 / 68882
- [x] FPU enabled by `-c68881`/`-c68882` or `MACHINE 68881`/`68882` (68020+), always with 68080
- [x] Floating-point data registers `FP0`–`FP7` and control/status registers (`FPCR`, `FPSR`, `FPIAR`)
- [x] FPU addressing / immediate / memory operand forms for `.S` / `.D` / `.X` / `.P` / `.W` / `.L` sizes
- [ ] `.D` / `.X` / `.P` immediates (needs 64/96-bit values beyond CalcValue)
- [x] `FMOVE`, `FMOVEM`, `FADD`/`FSUB`/`FMUL`/`FDIV`, `FCMP`, `FBcc`, `FScc`, `FTST`, `FNOP`
- [ ] `FDBcc`, `FTRAPcc`, `FMOVECR`, `FSINCOS`, `FSAVE`/`FRESTORE`, dynamic `FMOVEM` lists
- [x] Transcendental and conversion ops (`FSQRT`, `FABS`, `FNEG`, `FINT`/`FINTRZ`, `FGETEXP`/`FGETMAN`, `FSGLMUL`/`FSGLDIV`, etc.)
- [x] Encodings cross-checked against the MC68881 layouts, Musashi's disassembler and gcc's FMOVEM mask order
- [x] Self-checking test `tests/cpu020_fpu.s` (`tests/check_listing.py`)
- [ ] Reject 68040/060-unimplemented ops (transcendentals) in `CPU 68040`/`68060` mode, or warn

### CPU: 68030-specific
- [ ] Gate 68030-only instructions behind `CPU 68030` / `-c68030`
- [ ] MMU instructions and control registers (`PMOVE`, `PLOAD`, `PFLUSH`/`PFLUSHA`/`PFLUSHR`, `PTEST`, `TC`/`SRP`/`CRP`/`TT0`/`TT1`/`MMUSR` as applicable)
- [ ] 68030 cache control extras beyond base 68020 (`CINV`/`CPUSH` family where distinct)
- [ ] Validate against 68030 User’s Manual encodings; add `tests/cpu030_*.s`

### CPU: 68040-specific
- [ ] Gate 68040-only instructions behind `CPU 68040` / `-c68040`
- [ ] 68040 FPU subset vs full 68881 (note missing transcendentals; soft-float / library traps as docs require)
- [ ] 68040 cache / MMU ops (`CINV`, `CPUSH`, `PFLUSH`, `PTEST`, move to/from `URP`/`SRP`/`TC`/`DTT*`/`ITT*`/`MMUSR`)
- [ ] Integer extras unique to 040 where not already covered by 68020 path
- [ ] Smoke tests `tests/cpu040_*.s` and encoding cross-check

### CPU: 68060-specific
- [ ] Gate 68060-only instructions behind `CPU 68060` / `-c68060`
- [ ] 68060 instruction set deltas vs 040 (removed/privileged ops, LPSTOP, cache/branch extras)
- [ ] Document unsupported 68881/040 FPU ops on 060 and reject or warn in 060 mode
- [ ] Smoke tests `tests/cpu060_*.s` and encoding cross-check

### Shared work for FPU / 030 / 040 / 060
- [ ] Extend `CpuType` (and optional `FpuType`) so mnemonics are rejected outside the selected mode
- [ ] Keep opcode table / codegen paths isolated (same pattern as OpAMMX) to avoid breaking 68000–68020
- [ ] Update CHANGELOG / user docs only when a gated mode ships a usable subset

