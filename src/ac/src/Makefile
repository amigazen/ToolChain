# AC 4.1 - Amiga self-host build (GNU Make 3.81+ / 4.x)
#
# Run from THIS directory (github/TCC/src/ac/src):
#
#   smake -f smakefile all     build bootstrap ./ac with SAS/C
#   make install               build the libraries and copy all to AC:
#
# Gen-1 (SAS/C ac compiles sources -- use until ac-self codegen is trusted):
#
#   make bootstrap-ac          ac -> bootstrap/ac/*.s
#   make assemble-ac           a68k -> bootstrap/ac/*.o
#   make link-ac               Blink -> ac-self
#   make selfhost-ac           bootstrap-ac + assemble-ac + link-ac
#
# Gen-2 (ac-self compiles sources -- regression test / next self-host step):
#
#   Sync updated .c files to Amiga, then:
#
#     smake -f smakefile all     rebuild ./ac (SAS/C) from sources
#     make selfhost-ac            ./ac -> bootstrap/ac -> ac-self
#     make selfhost-self          ac-self -> bootstrap/self -> ac-self2
#
#   Incremental: only .c newer than .s recompile for gen-2; gen-1 also
#   rebuilds when ./ac is newer.  selfhost-self does NOT pull in gen-1 and
#   does NOT rebuild all gen-2 .s just because ac-self was relinked.
#   After ac-self codegen fixes: make force-bootstrap-self
#
#   If AmigaDOS date-only stamps leave stale .o: make force-assemble-ac/self
#
#   Skipping selfhost-ac after smake leaves stale ac-self; dumpobj then shows
#   "103 items for hunk 2099356" and ac-self2 is not executable.
#
#   make bootstrap-self        ac-self -> bootstrap/self/*.s
#   make assemble-self         a68k -> bootstrap/self/*.o
#   make link-self             Blink -> ac-self2
#   make selfhost-self         gen-2 only (needs ac-self)
#   make force-bootstrap-self  wipe gen-2 .s/.o then recompile
#
#   make report-ac             list bootstrap/ac/*.s
#   make report-self           list bootstrap/self/*.s
#
# Unit test suite (src/unittest/):
#
#   make demo-self2 / demo-run-self2   DejaGnu ac_tests + compile smokes
#   Run:  unittest-out/ac-self2/ac_tests
#   make demo-ac / demo-self / demo   (aliases: unittest-*)
#   make clean-demo / clean-unittest
#
# Toolchain (github/TCC/SDK):
#
#   C runtime = cclib.library (shared) + AC-native CRT in crt/ -- NOT ac.lib.
#   First:  make cclib-crt     (needs ./ac from smake; A68k; Blink)
#   Install LIBS:cclib.library (copy from SDK/cclib.library/SDK/Libs/).
#
#   ../../../SDK/C/A68k        assembler (AC .s)
#   ../../../SDK/C/Blink       linker (AC CRT: no LinkerDB / near data)
#   ../../../SDK/lib/amiga.lib Amiga stubs
#   crt/ac_ieee.lib            AC float helpers (.FDadd etc.), <math.h> and
#                              the memcpy/strcpy/... helpers (ac_string.s),
#                              searched first; opens the IEEE libraries
#   (the PDC math.lib is retired: archive/pdc-math; C99 maths is ma.lib)
#
# Capture linker diagnostics:  make link-ac >build.log

ACC         = ac
ACSELF_CC   = ac-self
# AC itself runs on cclib.library (-cclib).  Search order
# (install_bootstrap_includes in PreProc.c): these -I dirs (the tree's own
# compinc/ and include/, then cclib's headers), AC:Include/, and include:
# (NDK + SAS/C C headers) always last -- even though it is listed here --
# so stdio.h and ctype.h are never the SAS/C ones.
ACFLAGS     = -cclib -Icompinc -Iinclude -I$(CCLIB_ROOT)/SDK/Include_H -Iinclude:
# Bootstrap compiles: -q suppresses per-function local-table dumps.
# -code=far (SAS/C code=far): GenCode's code is over 32K, past bsr.w range.
BOOTFLAGS   = $(ACFLAGS) -q -code=far

OUTDIR_AC   = bootstrap/ac
OUTDIR_SELF = bootstrap/self

BIN_AC      = ac-self
BIN_SELF    = ac-self2

# dos.library smoke test built by existing ac-self2 (see hello_dos.c).
HELLO_SRC   = hello_dos.c
HELLO_S     = hello_dos.s
HELLO_O     = hello_dos.o
HELLO_BIN   = hello_dos
HELLO_WITH  = hello_dos.with
HELLO_LOG   = hello_dos.blink.log
HELLO_CLOG  = hello_dos.compile.log

# github/TCC/SDK from github/TCC/src/ac/src
SDKC        = ///SDK/C
SDKLIB      = ///SDK/lib
CCLIB_ROOT  = ///SDK/cclib.library
CCLIB_BIN   = $(CCLIB_ROOT)/SDK/Libs/cclib.library

A68K        = $(SDKC)/A68k
LINKER      ?= $(SDKC)/Alink

# AC-native CRT (cclib SetupSTDIO contract). ac_start.o must be first.
# crt/ac_ieee.lib: IEEE soft-float glue, <math.h>, and the string and
# block-move helpers AC calls (ac_string.s), so every program links it.  Its library
# bases open on first use, so no program needs _math (ac_math0.o is
# kept only for old with-files that still name it).
CRT_DIR     = crt
CRT_START   = $(CRT_DIR)/ac_start.o
CRT_MATH0   = $(CRT_DIR)/ac_math0.o
CRT_OBJS_BASE = \
	$(CRT_START) \
	$(CRT_DIR)/ac_crt.o \
	$(CRT_DIR)/ac_lvos.o \
	$(CRT_DIR)/ac_lmath.o \
	$(CRT_DIR)/ac_llmath.o \
	$(CRT_DIR)/ac_fdopen.o \
	$(CRT_DIR)/ac_fdtopen.o
CRT_IEEE    = $(CRT_DIR)/ac_ieee.lib
IEEE_OBJS   = \
	$(CRT_DIR)/ac_ieeedb.o \
	$(CRT_DIR)/ac_ieeesb.o \
	$(CRT_DIR)/ac_ieeedt.o \
	$(CRT_DIR)/ac_ieeefd.o \
	$(CRT_DIR)/ac_ieeec.o \
	$(CRT_DIR)/ac_complex.o \
	$(CRT_DIR)/ac_string.o \
	$(CRT_DIR)/ac_cswitch.o
CRT_OBJS    = $(CRT_OBJS_BASE) $(CRT_IEEE)

LIBS        = $(SDKLIB)/amiga.lib

# Same modules as smakefile (actual source spellings on disk).
CSOURCES = \
	Analyze.c \
	Builtins.c \
	CGlbDef.c \
	Cmain.c \
	Decl.c \
	ErrRexx.c \
	Link.c \
	Expr.c \
	Flow.c \
	Force.c \
	FrontEnd.c \
	Func.c \
	GenCode.c \
	GenFloat.c \
	GenStmt.c \
	GetOpt.c \
	GetSym.c \
	Init.c \
	IntExpr.c \
	List.c \
	MemMgt.c \
	Optimize.c \
	OutCode.c \
	ParseCc.c \
	PeepGen.c \
	PreComp.c \
	PreProc.c \
	PpToken.c \
	RegArgs.c \
	Register.c \
	SearchKW.c \
	Stmt.c \
	Symbol.c \
	feof.c

# Object link order.
LINKMODULES = \
	Analyze \
	Expr \
	Init \
	Optimize \
	Register \
	Flow \
	Force \
	Func \
	IntExpr \
	OutCode \
	SearchKW \
	GenCode \
	GenFloat \
	List \
	PeepGen \
	Stmt \
	Cmain \
	FrontEnd \
	ParseCc \
	GenStmt \
	MemMgt \
	PreComp \
	PreProc \
	PpToken \
	Decl \
	GetSym \
	Symbol \
	Builtins \
	RegArgs \
	ErrRexx \
	Link \
	CGlbDef \
	GetOpt \
	feof

ASSEMBLY_AC   = $(CSOURCES:%.c=$(OUTDIR_AC)/%.s)
OBJECTS_AC     = $(LINKMODULES:%=$(OUTDIR_AC)/%.o)
LINKWITH_AC    = $(OUTDIR_AC)/link.with
LINKLOG_AC     = $(OUTDIR_AC)/link.log

ASSEMBLY_SELF  = $(CSOURCES:%.c=$(OUTDIR_SELF)/%.s)
OBJECTS_SELF   = $(LINKMODULES:%=$(OUTDIR_SELF)/%.o)
LINKWITH_SELF  = $(OUTDIR_SELF)/link.with
LINKLOG_SELF   = $(OUTDIR_SELF)/link.log

.PHONY: all help \
	bootstrap bootstrap-ac bootstrap-self \
	assemble assemble-ac assemble-self \
	force-assemble-ac force-assemble-self \
	force-bootstrap-self force-selfhost-ac \
	link link-ac link-self \
	selfhost selfhost-ac selfhost-self \
	cclib-crt \
	report report-ac report-self \
	hello-dos \
	install-cc \
	install dist dist-libs dist-copy clean-dist \
	demo demo-ac demo-self demo-self2 \
	demo-run-ac demo-run-self demo-run-self2 \
	demo-cli demo-cli-ac demo-cli-self demo-cli-self2 demo-cli-body \
	demo-compile-ac demo-compile-self demo-compile-self2 \
	demo-fail-ac demo-fail-self demo-fail-self2 clean-demo \
	clean clean-ac clean-self clean-hello-dos clean-cclib-crt

all: bootstrap-ac

help:
	@echo "Amiga ac self-host (separate bootstrap trees):"
	@echo ""
	@echo "  C library: cclib.library (dynamic) + AC CRT in $(CRT_DIR)/"
	@echo "    make cclib-crt           build AC CRT (ac + A68k); needs ./ac"
	@echo "    copy $(CCLIB_BIN) to LIBS:cclib.library"
	@echo ""
	@echo "  SAS/C ac (gen-1) -> $(BIN_AC):"
	@echo "    make bootstrap-ac    $(ACC) -> $(OUTDIR_AC)/*.s"
	@echo "    make assemble-ac     A68k -> $(OUTDIR_AC)/*.o  (incremental)"
	@echo "    make link-ac         $(LINKER) -> $(BIN_AC)"
	@echo "    make selfhost-ac     bootstrap + assemble + link"
	@echo "    make report-ac       list $(OUTDIR_AC)/*.s"
	@echo ""
	@echo "  ac-self (gen-2) -> $(BIN_SELF):"
	@echo "    make force-selfhost-ac    wipe gen-1 .s/.o and rebuild $(BIN_AC)"
	@echo "    make selfhost-ac         after smake if ./ac changed"
	@echo "    make selfhost-self       gen-2 only (needs $(BIN_AC); no gen-1)"
	@echo "    make force-bootstrap-self  rebuild all gen-2 .s after codegen fix"
	@echo "    make bootstrap-self      $(ACSELF_CC) -> $(OUTDIR_SELF)/*.s"
	@echo "    NDK types.h #if defined() fails => stale ac-self; force-selfhost-ac first"
	@echo "    make assemble-self       A68k -> $(OUTDIR_SELF)/*.o"
	@echo "    make link-self           $(LINKER) -> $(BIN_SELF)"
	@echo "    make report-self         list $(OUTDIR_SELF)/*.s"
	@echo ""
	@echo "  If AmigaDOS date stamps leave stale .o (same-day .s/.o):"
	@echo "    make force-assemble-ac / force-assemble-self   wipe *.o then assemble"
	@echo ""
	@echo "  Smoke test (existing ac-self2 only -- does not rebuild the compiler):"
	@echo "    make hello-dos           build $(HELLO_BIN); log: $(HELLO_CLOG)"
	@echo "    make install-cc          copy $(BIN_SELF) -> cc (gcc-style CLI)"
	@echo "    Verbose: -a annotate asm, -l listing; -q quiet (no -v flag)"
	@echo ""
	@echo "  Install (needs ./ac from smake):"
	@echo "    make install             build the libraries, copy all to $(AC_DEST)"
	@echo "    make dist                the same, to $(DIST_DEST)"
	@echo ""
	@echo "  Unit tests (DejaGnu/GCC .sum via ac_tests; sources in unittest/):"
	@echo "    make demo-self2          compile smokes + link ac_tests"
	@echo "    make demo-run-self2       build and run the suite"
	@echo "    make demo-cli-self2       exercise AC command-line options"
	@echo "    Run:  unittest-out/ac-self2/ac_tests"
	@echo "    make demo-ac / demo-self / demo  (or unittest-*)"
	@echo "    make demo-fail-self2      expect static_assert reject"
	@echo "    make clean-demo"
	@echo ""
	@echo "  make clean             remove both trees and linked binaries"
	@echo ""
	@echo "SDK tools:  $(A68K)  $(LINKER)"
	@echo "SAS/C ac:   smake -f smakefile all"
	@echo "cclib CRT:  $(CRT_DIR)/  (make cclib-crt)"

# Default aliases use the SAS/C ac path (safe bootstrap).
bootstrap: bootstrap-ac
assemble: assemble-ac
link: link-ac
selfhost: selfhost-ac
report: report-ac

bootstrap-ac: $(ASSEMBLY_AC)
	@echo "--- $(ACC) bootstrap assembly complete -> $(OUTDIR_AC) ---"

# Gen-2 compile only.  Does NOT run selfhost-ac (that was forcing a full
# gen-1 rebuild on every selfhost-self).  Requires $(BIN_AC) already built.
# If NDK include:exec/types.h dies on defined()/__STDC_VERSION__, ac-self is
# stale -- run: make force-selfhost-ac && make force-bootstrap-self
bootstrap-self: $(ASSEMBLY_SELF)
	@echo "--- $(ACSELF_CC) bootstrap assembly complete -> $(OUTDIR_SELF) ---"

# Wipe gen-1 assembly/objects and relink ac-self from current ./ac + sources.
# Use after PreProc/IntExpr/GetSym fixes (NDK #if defined() / UTF-8).
force-selfhost-ac:
	-delete $(OUTDIR_AC)/#?.s ALL QUIET
	-delete $(OUTDIR_AC)/#?.o ALL QUIET
	-delete $(BIN_AC) QUIET
	$(MAKE) selfhost-ac

# Gen-1: recompile if .c or ./ac is newer (SAS/C bootstrap binary changed).
# Assemble in the same rule: deleting the .o here and relying on the
# %.o: %.s rule fails on Amiga make (cached/date-only stamps skip A68k,
# then the link cannot find the objects).
$(OUTDIR_AC)/%.s: %.c ./ac
	-makedir $(OUTDIR_AC)
	$(ACC) $(BOOTFLAGS) -c -o $@ $<
	$(A68K) -o$(OUTDIR_AC)/$*.o $@

# Gen-2: recompile only if .c is newer.  Do NOT depend on $(BIN_AC) as a
# normal prerequisite -- make would refresh ac-self (gen-1) when stale, then
# treat the new ac-self as newer than every .s and rebuild all of gen-2.
# After intentional ac-self codegen fixes: make force-bootstrap-self
$(OUTDIR_SELF)/%.s: %.c
	-makedir $(OUTDIR_SELF)
	$(ACSELF_CC) $(BOOTFLAGS) -c -o $@ $<
	$(A68K) -o$(OUTDIR_SELF)/$*.o $@

# Optional full re-assemble when AmigaDOS date-only stamps make .o look
# newer than a same-day regenerated .s.  NOT part of normal assemble-*.
force-assemble-ac:
	-delete $(OUTDIR_AC)/#?.o ALL QUIET
	$(MAKE) assemble-ac

force-assemble-self:
	-delete $(OUTDIR_SELF)/#?.o ALL QUIET
	$(MAKE) assemble-self

# Wipe gen-2 assembly and objects, then recompile with current ac-self.
force-bootstrap-self:
	-delete $(OUTDIR_SELF)/#?.s ALL QUIET
	-delete $(OUTDIR_SELF)/#?.o ALL QUIET
	$(MAKE) bootstrap-self

assemble-ac: $(OBJECTS_AC)
	@echo "--- $(OUTDIR_AC) objects assembled ---"

assemble-self: $(OBJECTS_SELF)
	@echo "--- $(OUTDIR_SELF) objects assembled ---"

$(OUTDIR_AC)/%.o: $(OUTDIR_AC)/%.s
	$(A68K) -o$@ $<

$(OUTDIR_SELF)/%.o: $(OUTDIR_SELF)/%.s
	$(A68K) -o$@ $<

link-ac: $(BIN_AC)

link-self: $(BIN_SELF)

# --- AC-native CRT for cclib.library (crt/) ---
# Needs ./ac (smake) to compile ac_crt.c; A68k for .s; Blink to link apps.
# Runtime: LIBS:cclib.library
cclib-crt: $(CRT_OBJS)
	@echo "--- AC cclib CRT ready in $(CRT_DIR)/ ---"
	@echo "Install shared lib: copy $(CCLIB_BIN) LIBS:cclib.library"

$(CRT_DIR)/ac_start.o: $(CRT_DIR)/ac_start.s
	$(A68K) -o$@ $(CRT_DIR)/ac_start.s

$(CRT_DIR)/ac_lvos.o: $(CRT_DIR)/ac_lvos.s
	$(A68K) -o$@ $(CRT_DIR)/ac_lvos.s

$(CRT_DIR)/ac_lmath.o: $(CRT_DIR)/ac_lmath.s
	$(A68K) -o$@ $(CRT_DIR)/ac_lmath.s

$(CRT_DIR)/ac_llmath.o: $(CRT_DIR)/ac_llmath.s
	$(A68K) -o$@ $(CRT_DIR)/ac_llmath.s

$(CRT_DIR)/ac_fdopen.o: $(CRT_DIR)/ac_fdopen.s
	$(A68K) -o$@ $(CRT_DIR)/ac_fdopen.s

$(CRT_DIR)/ac_fdtopen.o: $(CRT_DIR)/ac_fdtopen.s
	$(A68K) -o$@ $(CRT_DIR)/ac_fdtopen.s

$(CRT_DIR)/ac_ieeedb.o: $(CRT_DIR)/ac_ieeedb.s
	$(A68K) -o$@ $(CRT_DIR)/ac_ieeedb.s

$(CRT_DIR)/ac_ieeesb.o: $(CRT_DIR)/ac_ieeesb.s
	$(A68K) -o$@ $(CRT_DIR)/ac_ieeesb.s

$(CRT_DIR)/ac_ieeedt.o: $(CRT_DIR)/ac_ieeedt.s
	$(A68K) -o$@ $(CRT_DIR)/ac_ieeedt.s

$(CRT_DIR)/ac_ieeefd.o: $(CRT_DIR)/ac_ieeefd.s
	$(A68K) -o$@ $(CRT_DIR)/ac_ieeefd.s

# memcpy / memmove / memset / strcpy / strcmp / strlen helpers that AC
# calls instead of the C library (Builtins.c try_expand_memop).
$(CRT_DIR)/ac_string.o: $(CRT_DIR)/ac_string.s
	$(A68K) -o$@ $(CRT_DIR)/ac_string.s

$(CRT_DIR)/ac_cswitch.o: $(CRT_DIR)/ac_cswitch.s
	$(A68K) -o$@ $(CRT_DIR)/ac_cswitch.s

$(CRT_DIR)/ac_ieeec.o: $(CRT_DIR)/ac_ieeec.c ./ac
	$(ACC) $(ACFLAGS) -c -o $(CRT_DIR)/ac_ieeec.s $(CRT_DIR)/ac_ieeec.c
	$(A68K) -o$@ $(CRT_DIR)/ac_ieeec.s

$(CRT_DIR)/ac_complex.o: $(CRT_DIR)/ac_complex.c ./ac
	$(ACC) $(ACFLAGS) -c -o $(CRT_DIR)/ac_complex.s $(CRT_DIR)/ac_complex.c
	$(A68K) -o$@ $(CRT_DIR)/ac_complex.s

# A library is the units joined; Blink and alink search it unit by unit.
$(CRT_IEEE): $(IEEE_OBJS)
	join $(IEEE_OBJS) as $@

$(CRT_DIR)/ac_math0.o: $(CRT_DIR)/ac_math0.c ./ac
	$(ACC) $(ACFLAGS) -c -o $(CRT_DIR)/ac_math0.s $(CRT_DIR)/ac_math0.c
	$(A68K) -o$@ $(CRT_DIR)/ac_math0.s

# Compile+assemble in one rule. Do not delete ac_crt.o from a separate
# ac_crt.s recipe: Amiga make caches "file exists" and then skips A68k
# (Blink Error 426: Cannot find object crt/ac_crt.o).
$(CRT_DIR)/ac_crt.o: $(CRT_DIR)/ac_crt.c ./ac
	$(ACC) $(ACFLAGS) -c -o $(CRT_DIR)/ac_crt.s $(CRT_DIR)/ac_crt.c
	$(A68K) -o$@ $(CRT_DIR)/ac_crt.s

# Blink with-file (ac_start.o first).
# Quote "to ..." lines: bare `echo to file` is AmigaDOS Echo TO-redirect,
# so the Blink TO line never lands in the with-file (rc 140 / empty log).
$(LINKWITH_AC): $(CRT_OBJS) $(OBJECTS_AC)
	-delete $(LINKWITH_AC) QUIET
	-delete $(LINKLOG_AC) QUIET
	@echo from $(CRT_START)+ >$(LINKWITH_AC)
	@echo $(CRT_DIR)/ac_crt.o $(CRT_DIR)/ac_lvos.o $(CRT_DIR)/ac_lmath.o $(CRT_DIR)/ac_llmath.o $(CRT_DIR)/ac_fdopen.o $(CRT_DIR)/ac_fdtopen.o+ >>$(LINKWITH_AC)
	@echo $(wordlist 1,8,$(OBJECTS_AC))+ >>$(LINKWITH_AC)
	@echo $(wordlist 9,16,$(OBJECTS_AC))+ >>$(LINKWITH_AC)
	@echo $(wordlist 17,24,$(OBJECTS_AC))+ >>$(LINKWITH_AC)
	@echo $(wordlist 25,999,$(OBJECTS_AC)) >>$(LINKWITH_AC)
	@echo library $(CRT_IEEE)+$(word 1,$(LIBS)) >>$(LINKWITH_AC)
	@echo "to $(BIN_AC)" >>$(LINKWITH_AC)
	@echo ver $(LINKLOG_AC) >>$(LINKWITH_AC)

$(LINKWITH_SELF): $(CRT_OBJS) $(OBJECTS_SELF)
	-delete $(LINKWITH_SELF) QUIET
	-delete $(LINKLOG_SELF) QUIET
	@echo from $(CRT_START)+ >$(LINKWITH_SELF)
	@echo $(CRT_DIR)/ac_crt.o $(CRT_DIR)/ac_lvos.o $(CRT_DIR)/ac_lmath.o $(CRT_DIR)/ac_llmath.o $(CRT_DIR)/ac_fdopen.o $(CRT_DIR)/ac_fdtopen.o+ >>$(LINKWITH_SELF)
	@echo $(wordlist 1,8,$(OBJECTS_SELF))+ >>$(LINKWITH_SELF)
	@echo $(wordlist 9,16,$(OBJECTS_SELF))+ >>$(LINKWITH_SELF)
	@echo $(wordlist 17,24,$(OBJECTS_SELF))+ >>$(LINKWITH_SELF)
	@echo $(wordlist 25,999,$(OBJECTS_SELF)) >>$(LINKWITH_SELF)
	@echo library $(CRT_IEEE)+$(word 1,$(LIBS)) >>$(LINKWITH_SELF)
	@echo "to $(BIN_SELF)" >>$(LINKWITH_SELF)
	@echo ver $(LINKLOG_SELF) >>$(LINKWITH_SELF)

$(BIN_AC): $(LINKWITH_AC)
	$(LINKER) with $(LINKWITH_AC)
	Protect $(BIN_AC) +e QUIET
	@echo "--- link log ($(BIN_AC)) ---"
	- type $(LINKLOG_AC)

$(BIN_SELF): $(LINKWITH_SELF)
	$(LINKER) with $(LINKWITH_SELF)
	Protect $(BIN_SELF) +e QUIET
	@echo "--- link log ($(BIN_SELF)) ---"
	- type $(LINKLOG_SELF)

selfhost-ac: cclib-crt bootstrap-ac assemble-ac link-ac
	@echo "--- $(BIN_AC) linked with cclib CRT ---"

# Gen-2 only.  Run make selfhost-ac (or force-selfhost-ac) first when ./ac
# or PreProc.c / IntExpr.c / GetSym.c changed.  Stale ac-self fails on
# include:exec/types.h (#if ... defined(AMIGA_STDC_C99)).
# Does not depend on $(BIN_AC) as a make target (that pulled gen-1 back in).
# CRT objs are still prerequisites of the link via $(LINKWITH_SELF).
selfhost-self: bootstrap-self assemble-self link-self
	@echo "--- $(BIN_SELF) linked with cclib CRT ---"
	@echo "Verify offsets first: bootstrap/self/Cmain.s must use 12(A0) not (A0)"

# --- AC: distribution (AC:C, AC:lib, AC:Include) ---
#
#   make install               build what is stale, then copy to AC:
#   make install AC_DEST=Work:AC/     the same, somewhere else
#   make dist                  the same, to ../build/dist/AC
#
# Neither is part of "all".  ./ac is the SAS/C build (smake -f smakefile);
# A68k and ALink come from TCC/SDK/C.  ma.lib is built on the host (make
# malib there) and is copied when it exists.  Objects go to $(DIST_OBJ).
# Join takes short lists: an AmigaDOS command line is limited, so each
# library is joined from parts.
AC_DEST     = AC:
DIST_DEST   = /build/dist/AC/
DIST_OBJ    = bootstrap/dist
MALIB       = /build/malib/ma.lib
DISTFLAGS   = -q -Iinclude

include cclibstubs/stubs.mk

ACLIB_C = \
	abort abs asctime assert ctype errno errnodos exit fileio fmisc \
	fmtflt fopen fprintf fputs fread fscanf fseek getenv locale malloc \
	mb qsort rand signal sprintf sscanf stack startup strcase strdup \
	string strtod strtol strtoll time tmpfile vformat vscan
ACLIB_S     = memfast setjmp
DIST_CRT_S  = ac_ieeedb ac_ieeesb ac_ieeedt ac_ieeefd ac_string ac_lmath ac_llmath ac_cswitch
DIST_CRT_C  = ac_ieeec ac_complex
CCLIB_CRT_S = ac_lvos ac_fdopen ac_fdtopen

DIST_CRT_O  = $(DIST_CRT_S:%=$(DIST_OBJ)/%.o) $(DIST_CRT_C:%=$(DIST_OBJ)/%.o)
ACLIB_O     = $(ACLIB_C:%=$(DIST_OBJ)/a_%.o) $(ACLIB_S:%=$(DIST_OBJ)/a_%.o) \
	$(DIST_CRT_O)
CCLIB_O     = $(DIST_OBJ)/ac_crt.o $(CCLIB_CRT_S:%=$(DIST_OBJ)/%.o) \
	$(CCLIB_STUBS:%=$(DIST_OBJ)/s_%.o) $(DIST_CRT_O)
DIST_LIBS   = $(DIST_OBJ)/c.o $(DIST_OBJ)/ac.lib $(DIST_OBJ)/ac_ieee.lib \
	$(DIST_OBJ)/cc.o $(DIST_OBJ)/cclib.lib

# Old PDC headers in include/ that are not installed
PDC_INC     = dbug.h functions.h regexp.h stab.h types.h varargs.h sys/stat.h sys/time.h sys/times.h

install: dist-libs
	$(MAKE) dist-copy DIST_DEST=$(AC_DEST)

dist: dist-libs
	-makedir /build
	-makedir /build/dist
	-makedir /build/dist/AC
	$(MAKE) dist-copy

dist-libs: ./ac $(DIST_LIBS)

$(DIST_OBJ):
	-makedir bootstrap
	-makedir $(DIST_OBJ)

$(ACLIB_C:%=$(DIST_OBJ)/a_%.o): $(DIST_OBJ)/a_%.o: aclib/%.c aclib/aclib.h ./ac | $(DIST_OBJ)
	$(ACC) $(DISTFLAGS) -o $(DIST_OBJ)/a_$*.s aclib/$*.c
	$(A68K) -q -o$@ $(DIST_OBJ)/a_$*.s

$(ACLIB_S:%=$(DIST_OBJ)/a_%.o): $(DIST_OBJ)/a_%.o: aclib/%.s | $(DIST_OBJ)
	$(A68K) -q -o$@ aclib/$*.s

$(DIST_OBJ)/c.o: aclib/c.s | $(DIST_OBJ)
	$(A68K) -q -o$@ aclib/c.s

$(DIST_OBJ)/cc.o: $(CRT_DIR)/ac_start.s | $(DIST_OBJ)
	$(A68K) -q -o$@ $(CRT_DIR)/ac_start.s

$(DIST_CRT_C:%=$(DIST_OBJ)/%.o) $(DIST_OBJ)/ac_crt.o: $(DIST_OBJ)/%.o: $(CRT_DIR)/%.c ./ac | $(DIST_OBJ)
	$(ACC) $(DISTFLAGS) -o $(DIST_OBJ)/$*.s $(CRT_DIR)/$*.c
	$(A68K) -q -o$@ $(DIST_OBJ)/$*.s

$(DIST_CRT_S:%=$(DIST_OBJ)/%.o) $(CCLIB_CRT_S:%=$(DIST_OBJ)/%.o): $(DIST_OBJ)/%.o: $(CRT_DIR)/%.s | $(DIST_OBJ)
	$(A68K) -q -o$@ $(CRT_DIR)/$*.s

$(CCLIB_STUBS:%=$(DIST_OBJ)/s_%.o): $(DIST_OBJ)/s_%.o: cclibstubs/%.s | $(DIST_OBJ)
	$(A68K) -q -o$@ cclibstubs/$*.s

$(DIST_OBJ)/ac_ieee.lib: $(DIST_CRT_O)
	join $(filter-out %/ac_lmath.o %/ac_llmath.o,$(DIST_CRT_O)) as $@

$(DIST_OBJ)/ac.lib: $(ACLIB_O)
	join $(wordlist 1,8,$(ACLIB_O)) as $(DIST_OBJ)/ac.p0
	join $(wordlist 9,16,$(ACLIB_O)) as $(DIST_OBJ)/ac.p1
	join $(wordlist 17,24,$(ACLIB_O)) as $(DIST_OBJ)/ac.p2
	join $(wordlist 25,32,$(ACLIB_O)) as $(DIST_OBJ)/ac.p3
	join $(wordlist 33,40,$(ACLIB_O)) as $(DIST_OBJ)/ac.p4
	join $(wordlist 41,48,$(ACLIB_O)) as $(DIST_OBJ)/ac.p5
	join $(wordlist 49,9999,$(ACLIB_O)) as $(DIST_OBJ)/ac.p6
	join $(DIST_OBJ)/ac.p0 $(DIST_OBJ)/ac.p1 $(DIST_OBJ)/ac.p2 $(DIST_OBJ)/ac.p3 $(DIST_OBJ)/ac.p4 $(DIST_OBJ)/ac.p5 $(DIST_OBJ)/ac.p6 as $@
	-delete $(DIST_OBJ)/ac.p#? QUIET

$(DIST_OBJ)/cclib.lib: $(CCLIB_O)
	join $(wordlist 1,14,$(CCLIB_O)) as $(DIST_OBJ)/cc.p0
	join $(wordlist 15,28,$(CCLIB_O)) as $(DIST_OBJ)/cc.p1
	join $(wordlist 29,42,$(CCLIB_O)) as $(DIST_OBJ)/cc.p2
	join $(wordlist 43,56,$(CCLIB_O)) as $(DIST_OBJ)/cc.p3
	join $(wordlist 57,70,$(CCLIB_O)) as $(DIST_OBJ)/cc.p4
	join $(wordlist 71,84,$(CCLIB_O)) as $(DIST_OBJ)/cc.p5
	join $(wordlist 85,98,$(CCLIB_O)) as $(DIST_OBJ)/cc.p6
	join $(wordlist 99,112,$(CCLIB_O)) as $(DIST_OBJ)/cc.p7
	join $(wordlist 113,126,$(CCLIB_O)) as $(DIST_OBJ)/cc.p8
	join $(wordlist 127,140,$(CCLIB_O)) as $(DIST_OBJ)/cc.p9
	join $(wordlist 141,154,$(CCLIB_O)) as $(DIST_OBJ)/cc.p10
	join $(wordlist 155,168,$(CCLIB_O)) as $(DIST_OBJ)/cc.p11
	join $(wordlist 169,182,$(CCLIB_O)) as $(DIST_OBJ)/cc.p12
	join $(wordlist 183,196,$(CCLIB_O)) as $(DIST_OBJ)/cc.p13
	join $(wordlist 197,210,$(CCLIB_O)) as $(DIST_OBJ)/cc.p14
	join $(wordlist 211,9999,$(CCLIB_O)) as $(DIST_OBJ)/cc.p15
	join $(DIST_OBJ)/cc.p0 $(DIST_OBJ)/cc.p1 $(DIST_OBJ)/cc.p2 $(DIST_OBJ)/cc.p3 $(DIST_OBJ)/cc.p4 $(DIST_OBJ)/cc.p5 $(DIST_OBJ)/cc.p6 $(DIST_OBJ)/cc.p7 $(DIST_OBJ)/cc.p8 $(DIST_OBJ)/cc.p9 $(DIST_OBJ)/cc.p10 $(DIST_OBJ)/cc.p11 $(DIST_OBJ)/cc.p12 $(DIST_OBJ)/cc.p13 $(DIST_OBJ)/cc.p14 $(DIST_OBJ)/cc.p15 as $@
	-delete $(DIST_OBJ)/cc.p#? QUIET

# cclib's headers first, AC's over them, then the few where cclib's stay.
# No $(foreach) here: the Amiga make runs its lines as one script, where a
# leading "-" is not understood and the first failure ends the rest.
dist-copy:
	-makedir $(DIST_DEST)C
	-makedir $(DIST_DEST)lib
	-makedir $(DIST_DEST)Include
	copy ac $(DIST_DEST)C/AC CLONE
	copy $(SDKC)/A68k $(DIST_DEST)C/A68k CLONE
	copy $(SDKC)/ALink $(DIST_DEST)C/ALink CLONE
	copy $(DIST_OBJ)/c.o $(DIST_DEST)lib/c.o CLONE
	copy $(DIST_OBJ)/cc.o $(DIST_DEST)lib/cc.o CLONE
	copy $(DIST_OBJ)/ac.lib $(DIST_DEST)lib/ac.lib CLONE
	copy $(DIST_OBJ)/ac_ieee.lib $(DIST_DEST)lib/ac_ieee.lib CLONE
	copy $(DIST_OBJ)/cclib.lib $(DIST_DEST)lib/cclib.lib CLONE
	-copy $(MALIB) $(DIST_DEST)lib/ma.lib CLONE
	copy $(CCLIB_ROOT)/SDK/Include_H $(DIST_DEST)Include ALL CLONE QUIET
	-delete $(DIST_DEST)Include/private ALL QUIET
	copy include $(DIST_DEST)Include ALL CLONE QUIET
	-delete $(PDC_INC:%=$(DIST_DEST)Include/%) QUIET
	copy $(CCLIB_ROOT)/SDK/Include_H/stat.h $(DIST_DEST)Include/stat.h CLONE
	copy $(CCLIB_ROOT)/SDK/Include_H/fcntl.h $(DIST_DEST)Include/fcntl.h CLONE
	@echo "--- AC installed in $(DIST_DEST) ---"

clean-dist:
	-delete $(DIST_OBJ) ALL QUIET

# --- ac-self2 smoke test (minimal first; does not rebuild ac-self2) ---
# After compiler fixes:
#   smake -f smakefile all
#   make force-selfhost-ac
#   make force-bootstrap-self
#   make selfhost-self
# then: make hello-dos / make demo-self2
#
# Phony target name differs from $(HELLO_BIN) so make does not see two recipes
# for the same target (was: hello-dos: hello-dos).

hello-dos: $(HELLO_BIN)
	@echo "--- built $(HELLO_BIN); compile log $(HELLO_CLOG); run: $(HELLO_BIN) ---"

# Basename "cc" selects POSIX/gcc option parsing + gcc diagnostics.
install-cc: $(BIN_SELF)
	-delete cc QUIET
	copy $(BIN_SELF) cc
	@echo "--- installed cc (copy of $(BIN_SELF)); try: cc -c -o t.s file.c ---"

# No dependency on $(BIN_SELF) link recipes -- invoke the binary by name only.
# Do not redirect compiler stdout into the log (Amiga shell >> can confuse stdio).
# Compile+assemble together (same make-cache trap as crt/ac_crt.o).
$(HELLO_O): $(HELLO_SRC)
	-delete $(HELLO_CLOG) QUIET
	@echo "hello-dos: invoking $(BIN_SELF) $(ACFLAGS) -c -o $(HELLO_S) $(HELLO_SRC)" >$(HELLO_CLOG)
	$(BIN_SELF) $(ACFLAGS) -c -o $(HELLO_S) $(HELLO_SRC)
	@echo "hello-dos: compile finished" >>$(HELLO_CLOG)
	@echo "--- compile log ($(HELLO_CLOG)) ---"
	- type $(HELLO_CLOG)
	$(A68K) -o$(HELLO_O) $(HELLO_S)

$(HELLO_WITH): $(CRT_OBJS) $(HELLO_O)
	-delete $(HELLO_WITH) QUIET
	-delete $(HELLO_LOG) QUIET
	@echo from $(CRT_START) + >$(HELLO_WITH)
	@echo $(CRT_DIR)/ac_crt.o $(CRT_DIR)/ac_lvos.o $(CRT_DIR)/ac_lmath.o $(CRT_DIR)/ac_llmath.o $(CRT_DIR)/ac_fdopen.o $(CRT_DIR)/ac_fdtopen.o $(HELLO_O) >>$(HELLO_WITH)
	@echo library $(CRT_IEEE) + $(word 1,$(LIBS)) >>$(HELLO_WITH)
	@echo "to $(HELLO_BIN)" >>$(HELLO_WITH)
	@echo ver $(HELLO_LOG) >>$(HELLO_WITH)

$(HELLO_BIN): $(HELLO_WITH)
	$(LINKER) with $(HELLO_WITH)
	@echo "--- link log ($(HELLO_BIN)) ---"
	- type $(HELLO_LOG)

# --- unit test / regression suite ---
# Sources: unittest/ (under src/).  Output: unittest-out/<compiler>/
#
#   make demo-self2     compile-check each test_*.c + link ac_tests (DejaGnu)
#   unittest-out/ac-self2/ac_tests
#
# ac_tests prints GCC/DejaGnu-style PASS/FAIL + Summary (compiler .sum format).
# demo-* target names kept as aliases for unittest-*.
DEMO_DIR       = unittest
DEMO_OUT_AC    = unittest-out/ac
DEMO_OUT_SELF  = unittest-out/ac-self
DEMO_OUT_SELF2 = unittest-out/ac-self2

# Compile-only language smokes (must produce .s; not linked).
DEMO_COMPILE = \
	test_align \
	test_binlit \
	test_bss_arrays \
	test_ac_debug_brace \
	test_param_addr \
	test_live_param \
	test_lmath_helper \
	test_fp_assign \
	test_large_frame \
	test_line_comments \
	test_comment_nest \
	test_cclib_syntax \
	test_static_assert \
	test_types_suffixes \
	test_c89_pp_cond \
	test_c89_stringize \
	test_c89_token_paste \
	test_c89_typedefs \
	test_c89_qualifiers \
	test_c89_decl_edge \
	test_c89_pp_expr \
	test_c89_sizeof \
	test_c89_include_order \
	test_c99_varargs_macro \
	test_c99_longlong \
	test_c99_bool \
	test_c99_inline_restrict \
	test_c99_pp \
	test_bearssl_patterns \
	test_sasc_compiler_specific \
	test_calling_conventions \
	test_sasc_pragmas \
	test_libcall_calls \
	test_typedef_array \
	test_sasc_bench_compat \
	test_memory_sections \
	test_interrupt \
	test_c23_types \
	test_posix_types \
	test_saveds

# Runnable DejaGnu suite.
DEMO_SUITE = ac_tests

DEMO_ASM_AC    = $(DEMO_COMPILE:%=$(DEMO_OUT_AC)/%.s)
DEMO_ASM_SELF  = $(DEMO_COMPILE:%=$(DEMO_OUT_SELF)/%.s)
DEMO_ASM_SELF2 = $(DEMO_COMPILE:%=$(DEMO_OUT_SELF2)/%.s)

$(DEMO_OUT_AC)/%.s: $(DEMO_DIR)/%.c
	-makedir unittest-out
	-makedir $(DEMO_OUT_AC)
	@echo "  $(ACC) $<"
	$(ACC) $(ACFLAGS) -q -c -o $@ $<

# SAS/C COMMENTNEST requires -Wcommentnest (default comments stay C89).
$(DEMO_OUT_AC)/test_comment_nest.s: $(DEMO_DIR)/test_comment_nest.c
	-makedir unittest-out
	-makedir $(DEMO_OUT_AC)
	@echo "  $(ACC) -Wcommentnest $<"
	$(ACC) $(ACFLAGS) -Wcommentnest -q -c -o $@ $<

$(DEMO_OUT_SELF)/%.s: $(DEMO_DIR)/%.c
	-makedir unittest-out
	-makedir $(DEMO_OUT_SELF)
	@echo "  $(ACSELF_CC) $<"
	$(ACSELF_CC) $(ACFLAGS) -q -c -o $@ $<

$(DEMO_OUT_SELF)/test_comment_nest.s: $(DEMO_DIR)/test_comment_nest.c
	-makedir unittest-out
	-makedir $(DEMO_OUT_SELF)
	@echo "  $(ACSELF_CC) -Wcommentnest $<"
	$(ACSELF_CC) $(ACFLAGS) -Wcommentnest -q -c -o $@ $<

$(DEMO_OUT_SELF2)/%.s: $(DEMO_DIR)/%.c
	-makedir unittest-out
	-makedir $(DEMO_OUT_SELF2)
	@echo "  $(BIN_SELF) $<"
	$(BIN_SELF) $(ACFLAGS) -q -c -o $@ $<

$(DEMO_OUT_SELF2)/test_comment_nest.s: $(DEMO_DIR)/test_comment_nest.c
	-makedir unittest-out
	-makedir $(DEMO_OUT_SELF2)
	@echo "  $(BIN_SELF) -Wcommentnest $<"
	$(BIN_SELF) $(ACFLAGS) -Wcommentnest -q -c -o $@ $<

$(DEMO_OUT_AC)/$(DEMO_SUITE).o: $(DEMO_OUT_AC)/$(DEMO_SUITE).s
	$(A68K) -o$@ $<

$(DEMO_OUT_SELF)/$(DEMO_SUITE).o: $(DEMO_OUT_SELF)/$(DEMO_SUITE).s
	$(A68K) -o$@ $<

$(DEMO_OUT_SELF2)/$(DEMO_SUITE).o: $(DEMO_OUT_SELF2)/$(DEMO_SUITE).s
	$(A68K) -o$@ $<

$(DEMO_OUT_AC)/$(DEMO_SUITE): $(DEMO_OUT_AC)/$(DEMO_SUITE).o $(CRT_OBJS_BASE) $(CRT_IEEE)
	-delete $@.with QUIET
	-delete $@.blink.log QUIET
	@echo from $(CRT_START) + >$@.with
	@echo $(CRT_DIR)/ac_crt.o $(CRT_DIR)/ac_lvos.o $(CRT_DIR)/ac_lmath.o $(CRT_DIR)/ac_llmath.o $(CRT_DIR)/ac_fdopen.o $(CRT_DIR)/ac_fdtopen.o $< >>$@.with
	@echo library $(CRT_IEEE) + $(word 1,$(LIBS)) >>$@.with
	@echo "to $@" >>$@.with
	@echo ver $@.blink.log >>$@.with
	$(LINKER) with $@.with
	@echo "--- link log ($@) ---"
	- type $@.blink.log

$(DEMO_OUT_SELF)/$(DEMO_SUITE): $(DEMO_OUT_SELF)/$(DEMO_SUITE).o $(CRT_OBJS_BASE) $(CRT_IEEE)
	-delete $@.with QUIET
	-delete $@.blink.log QUIET
	@echo from $(CRT_START) + >$@.with
	@echo $(CRT_DIR)/ac_crt.o $(CRT_DIR)/ac_lvos.o $(CRT_DIR)/ac_lmath.o $(CRT_DIR)/ac_llmath.o $(CRT_DIR)/ac_fdopen.o $(CRT_DIR)/ac_fdtopen.o $< >>$@.with
	@echo library $(CRT_IEEE) + $(word 1,$(LIBS)) >>$@.with
	@echo "to $@" >>$@.with
	@echo ver $@.blink.log >>$@.with
	$(LINKER) with $@.with
	@echo "--- link log ($@) ---"
	- type $@.blink.log

$(DEMO_OUT_SELF2)/$(DEMO_SUITE): $(DEMO_OUT_SELF2)/$(DEMO_SUITE).o $(CRT_OBJS_BASE) $(CRT_IEEE)
	-delete $@.with QUIET
	-delete $@.blink.log QUIET
	@echo from $(CRT_START) + >$@.with
	@echo $(CRT_DIR)/ac_crt.o $(CRT_DIR)/ac_lvos.o $(CRT_DIR)/ac_lmath.o $(CRT_DIR)/ac_llmath.o $(CRT_DIR)/ac_fdopen.o $(CRT_DIR)/ac_fdtopen.o $< >>$@.with
	@echo library $(CRT_IEEE) + $(word 1,$(LIBS)) >>$@.with
	@echo "to $@" >>$@.with
	@echo ver $@.blink.log >>$@.with
	$(LINKER) with $@.with
	@echo "--- link log ($@) ---"
	- type $@.blink.log

demo-ac: cclib-crt $(DEMO_ASM_AC) $(DEMO_OUT_AC)/$(DEMO_SUITE) demo-cli-ac
	@echo "--- unittest-ac OK; run $(DEMO_OUT_AC)/$(DEMO_SUITE) ---"

demo-self: cclib-crt $(DEMO_ASM_SELF) $(DEMO_OUT_SELF)/$(DEMO_SUITE) demo-cli-self
	@echo "--- unittest-self OK; run $(DEMO_OUT_SELF)/$(DEMO_SUITE) ---"

demo-self2: cclib-crt $(DEMO_ASM_SELF2) $(DEMO_OUT_SELF2)/$(DEMO_SUITE) demo-cli-self2
	@echo "--- unittest-self2 OK; run $(DEMO_OUT_SELF2)/$(DEMO_SUITE) ---"

demo: demo-ac demo-self demo-self2
	@echo "--- unittest suite built for $(ACC), $(ACSELF_CC), $(BIN_SELF) ---"

unittest-ac: demo-ac
unittest-self: demo-self
unittest-self2: demo-self2
unittest: demo

demo-run-ac: demo-ac
	$(DEMO_OUT_AC)/$(DEMO_SUITE)

demo-run-self: demo-self
	$(DEMO_OUT_SELF)/$(DEMO_SUITE)

demo-run-self2: demo-self2
	$(DEMO_OUT_SELF2)/$(DEMO_SUITE)

# --- AC command-line option smoke (see unittest/cli_opts.txt) ---
CLI_PROBE   = $(DEMO_DIR)/cli_probe.c
CLI_MIN     = $(DEMO_DIR)/cli_min.c
CLI_INCDIR  = $(DEMO_DIR)/cli_inc

demo-cli-ac: CLI_CC=$(ACC)
demo-cli-ac: CLI_DIR=$(DEMO_OUT_AC)/cli
demo-cli-ac: demo-cli-body

demo-cli-self: CLI_CC=$(ACSELF_CC)
demo-cli-self: CLI_DIR=$(DEMO_OUT_SELF)/cli
demo-cli-self: demo-cli-body

demo-cli-self2: CLI_CC=$(BIN_SELF)
demo-cli-self2: CLI_DIR=$(DEMO_OUT_SELF2)/cli
demo-cli-self2: demo-cli-body

demo-cli: demo-cli-ac demo-cli-self demo-cli-self2
	@echo "--- unittest-cli OK for $(ACC), $(ACSELF_CC), $(BIN_SELF) ---"

unittest-cli-ac: demo-cli-ac
unittest-cli-self: demo-cli-self
unittest-cli-self2: demo-cli-self2
unittest-cli: demo-cli

demo-cli-body:
	@echo "--- CLI option smoke with $(CLI_CC) -> $(CLI_DIR) ---"
	-makedir unittest-out
	-makedir $(CLI_DIR)
	@echo "  -c -o -q -D -I"
	$(CLI_CC) -q -c -o $(CLI_DIR)/probe.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -D/-U"
	$(CLI_CC) -q -c -o $(CLI_DIR)/probe_u.s -DCLI_MUST_BE_SET=42 -DCLI_MUST_BE_UNDEF=1 -UCLI_MUST_BE_UNDEF -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -a -b -g -l -r -S (on cli_probe)"
	$(CLI_CC) -q -c -a -b -g -l -r -S -o $(CLI_DIR)/probe_flags.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -n (optimize off; uses cli_min -- #if compares break under -n)"
	$(CLI_CC) -q -c -n -o $(CLI_DIR)/min_n.s $(CLI_MIN)
	@echo "  -f gcc|sasc|pdc and -f 5"
	$(CLI_CC) -q -c -f gcc -o $(CLI_DIR)/probe_fgcc.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c -f sasc -o $(CLI_DIR)/probe_fsasc.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c -f pdc -o $(CLI_DIR)/probe_fpdc.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c -f 5 -o $(CLI_DIR)/probe_fp.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -W column|no-column|error|no-error"
	$(CLI_CC) -q -c -W column -o $(CLI_DIR)/probe_wcol.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c -W no-column -o $(CLI_DIR)/probe_wnocol.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c -W error -o $(CLI_DIR)/probe_werr.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c -W no-error -o $(CLI_DIR)/probe_wnoerr.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  errorrexx / noerrorrexx (SAS/C ERRORREXX; a clean probe never starts acmsg)"
	$(CLI_CC) -q -c errorrexx -o $(CLI_DIR)/probe_errrexx.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c ERRREXX -o $(CLI_DIR)/probe_errrexx2.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CLI_CC) -q -c errorrexx noerrorrexx -o $(CLI_DIR)/probe_noerrrexx.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -E (preprocess-only flag accepted)"
	$(CLI_CC) -q -E -c -o $(CLI_DIR)/probe_E.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -P 0 (precomp enable)"
	$(CLI_CC) -q -c -P 0 -o $(CLI_DIR)/probe_P.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -L (not implemented message)"
	$(CLI_CC) -q -c -L ignored -o $(CLI_DIR)/probe_L.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "  -s (strip toggle; documented unimplemented)"
	$(CLI_CC) -q -c -s -o $(CLI_DIR)/probe_s.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	@echo "--- CLI option smoke OK ($(CLI_CC)) ---"

demo-compile-ac: $(DEMO_ASM_AC)
	@echo "--- demo-compile-ac OK ---"

demo-compile-self: $(DEMO_ASM_SELF)
	@echo "--- demo-compile-self OK ---"

demo-compile-self2: $(DEMO_ASM_SELF2)
	@echo "--- demo-compile-self2 OK ---"

demo-fail-ac:
	-makedir unittest-out
	-makedir $(DEMO_OUT_AC)
	-delete $(DEMO_OUT_AC)/test_static_assert_fail.s QUIET
	-$(ACC) $(ACFLAGS) -q -c -o $(DEMO_OUT_AC)/test_static_assert_fail.s $(DEMO_DIR)/test_static_assert_fail.c
	@echo "--- expect-fail $(ACC): confirm static_assert error above ---"

demo-fail-self:
	-makedir unittest-out
	-makedir $(DEMO_OUT_SELF)
	-delete $(DEMO_OUT_SELF)/test_static_assert_fail.s QUIET
	-$(ACSELF_CC) $(ACFLAGS) -q -c -o $(DEMO_OUT_SELF)/test_static_assert_fail.s $(DEMO_DIR)/test_static_assert_fail.c
	@echo "--- expect-fail $(ACSELF_CC): confirm static_assert error above ---"

demo-fail-self2:
	-makedir unittest-out
	-makedir $(DEMO_OUT_SELF2)
	-delete $(DEMO_OUT_SELF2)/test_static_assert_fail.s QUIET
	-$(BIN_SELF) $(ACFLAGS) -q -c -o $(DEMO_OUT_SELF2)/test_static_assert_fail.s $(DEMO_DIR)/test_static_assert_fail.c
	@echo "--- expect-fail $(BIN_SELF): confirm static_assert error above ---"

unittest-fail-ac: demo-fail-ac
unittest-fail-self: demo-fail-self
unittest-fail-self2: demo-fail-self2

clean-demo clean-unittest:
	-delete unittest-out ALL QUIET
	-delete demo-out ALL QUIET

report-ac: bootstrap-ac
	@echo "--- $(ACC) bootstrap report ($(OUTDIR_AC)) ---"
	-list $(OUTDIR_AC)/#?.s
	@echo "--- expected $(words $(CSOURCES)) modules ---"

report-self: bootstrap-self
	@echo "--- $(ACSELF_CC) bootstrap report ($(OUTDIR_SELF)) ---"
	-list $(OUTDIR_SELF)/#?.s
	@echo "--- expected $(words $(CSOURCES)) modules ---"

clean-hello-dos:
	-delete $(HELLO_S) QUIET
	-delete $(HELLO_O) QUIET
	-delete $(HELLO_WITH) QUIET
	-delete $(HELLO_LOG) QUIET
	-delete $(HELLO_CLOG) QUIET
	-delete $(HELLO_BIN) QUIET
	-delete hello_dos.lis QUIET

clean-ac:
	-delete $(OUTDIR_AC)/#?.s ALL QUIET
	-delete $(OUTDIR_AC)/#?.o ALL QUIET
	-delete $(LINKWITH_AC) QUIET
	-delete $(LINKLOG_AC) QUIET
	-delete $(BIN_AC) QUIET

clean-self:
	-delete $(OUTDIR_SELF)/#?.s ALL QUIET
	-delete $(OUTDIR_SELF)/#?.o ALL QUIET
	-delete $(LINKWITH_SELF) QUIET
	-delete $(LINKLOG_SELF) QUIET
	-delete $(BIN_SELF) QUIET

clean-cclib-crt:
	-delete $(CRT_DIR)/ac_start.o QUIET
	-delete $(CRT_DIR)/ac_crt.o QUIET
	-delete $(CRT_DIR)/ac_crt.s QUIET
	-delete $(CRT_DIR)/ac_lvos.o QUIET
	-delete $(CRT_DIR)/ac_lmath.o QUIET
	-delete $(CRT_DIR)/ac_llmath.o QUIET
	-delete $(CRT_DIR)/ac_fdopen.o QUIET
	-delete $(CRT_DIR)/ac_fdtopen.o QUIET
	-delete $(CRT_DIR)/ac_math0.o QUIET
	-delete $(CRT_DIR)/ac_math0.s QUIET
	-delete $(CRT_DIR)/ac_ieee#?.o QUIET
	-delete $(CRT_DIR)/ac_string.o QUIET
	-delete $(CRT_DIR)/ac_cswitch.o QUIET
	-delete $(CRT_DIR)/ac_ieeec.s QUIET
	-delete $(CRT_DIR)/ac_complex.s QUIET
	-delete $(CRT_DIR)/ac_ieee.lib QUIET

clean: clean-ac clean-self clean-hello-dos clean-cclib-crt clean-demo
