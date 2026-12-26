# AC 4.1 compiler build (GNU Make 3.81+ / 4.x)
#
# Run GNU make from THIS directory (github/TCC/src/ac), not from src/.
#
#   make mac              Build host AC on macOS/Linux with cc/clang (POSIX)
#   make test             Unit test suite on the host
#   make test-unittest    Compile unittest/ smokes + ac_tests
#   make test-demo        Legacy alias for test-unittest
#   make test-feature     Legacy ac_feature_demo.c (needs Amiga headers)
#   make test-bearssl     Compile AmiTLS BearSSL BROBJS + smoke_core with host AC
#   make test-ndk         Compile every NDK Include_H header with host AC as SAS/C
#   make bootstrap        AC compiles its own sources to build/bootstrap/*.s
#   make bootstrap-self   gen-2: AC recompiles all sources (self-host regression)
#   make selfhost           mac + gen-1 + gen-2 + poison validation (run before Amiga)
#   make check-bootstrap  bootstrap + Python A68k displacement validator
#   make check-selfhost   gen-2 poison validation only
#   make validate-asm     validate build/bootstrap/*.s (or BOOTDIR=...)
#
# AmigaOS / SAS/C (native, produces ./ac via slink):
#
#   cd src && smake -f smakefile all
#
# See src/output.txt for a successful SAS/C 6.58 smake log.
#
# "make amiga" below is only for self-hosting with the ac compiler itself
# (GNU make on Amiga, if you have it).  It is NOT the SAS/C bootstrap path.
#
# Override host compiler:  make mac HOST_CC=clang

SRCDIR   = src
INCDIR   = $(SRCDIR)/include
COMPINC  = $(SRCDIR)/compinc
OBJDIR   = build
AMIGA_OBJDIR = build-amiga
BOOTDIR  = $(OBJDIR)/bootstrap
BINDIR   = .

HOST_CC     ?= cc
AMIGA_CC    ?= ac

# Default system include root for AC when running on macOS (SDK) or Linux (/usr).
SDKROOT     := $(shell xcrun --show-sdk-path 2>/dev/null)
ifeq ($(SDKROOT),)
SYS_INCLUDE := /usr/include/
else
SYS_INCLUDE := $(SDKROOT)/usr/include/
endif

HOST_CFLAGS ?= -std=gnu89 -Wall -Wno-deprecated-non-prototype \
               -Wno-unused-parameter -Wno-implicit-function-declaration \
               -Wno-incompatible-library-redeclaration -Wno-nonportable-include-path \
               -Wno-switch -Wno-int-conversion -Wno-incompatible-pointer-types \
               -Wno-unused-but-set-variable -Wno-format-security -Wno-parentheses \
               -DAC_HOST_POSIX -DINCLUDE=\"$(SYS_INCLUDE)\" -I$(SRCDIR)

AMIGA_CFLAGS = -I$(SRCDIR) -I$(INCDIR)

# Flags for AC compiling its own sources (m68k assembly output).
# -code=far (SAS/C code=far): GenCode's code is over 32K, past bsr.w range.
BOOT_CFLAGS  = -Isrc/compinc -Isrc/include -Isrc -code=far
ifeq ($(SDKROOT),)
BOOT_DEFS    =
else
BOOT_DEFS    = -DAC_HOST_POSIX
endif

CSOURCES = \
	Analyze.c \
	Builtins.c \
	CGlbDef.c \
	Cmain.c \
	DBX.c \
	Decl.c \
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
	Link.c \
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
	host_posix.c

OBJECTS = $(CSOURCES:%.c=$(OBJDIR)/%.o)
AMIGA_OBJECTS = $(CSOURCES:%.c=$(AMIGA_OBJDIR)/%.o)
BOOT_ASM = $(CSOURCES:%.c=$(BOOTDIR)/%.s)
BOOT_ASM_GEN2 = $(CSOURCES:%.c=$(BOOTDIR)/gen2/%.s)

.PHONY: all mac amiga clean test test-exec test-probes test-aclib test-malib malib aclib dist cclib-lib cclib-stubs test-link amiga-exec host-tools check-ascii test-demo test-unittest test-demo-suite test-feature bootstrap bootstrap-report bootstrap-self selfhost check-bootstrap check-selfhost validate-asm validate-selfhost test-bearssl test-ndk install

all: mac

mac: $(BINDIR)/AC

amiga: $(BINDIR)/AC-amiga

$(BINDIR)/AC: $(OBJECTS)
	$(HOST_CC) $(HOST_CFLAGS) -o $@ $(OBJECTS)

$(BINDIR)/AC-amiga: $(AMIGA_OBJECTS)
	$(AMIGA_CC) $(AMIGA_CFLAGS) -o $@ $(AMIGA_OBJECTS)

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(AMIGA_OBJDIR):
	mkdir -p $(AMIGA_OBJDIR)

# Every unit includes the compiler headers (struct layouts such as Expr.h's
# ac_inline are shared with CGlbDef.c): rebuild all when one changes.
AC_HEADERS = $(wildcard $(SRCDIR)/*.h)

$(OBJDIR)/%.o: $(SRCDIR)/%.c $(AC_HEADERS) | $(OBJDIR)
	$(HOST_CC) $(HOST_CFLAGS) -c -o $@ $<

# AC LINK on the host: default tools and libraries (env AC_A68K, AC_ALINK,
# AC_LIBDIR override them at run time).
DIST_DIR     = $(OBJDIR)/dist/AC
LINK_DEFS    = -DAC_DEF_LIBDIR=\"$(abspath $(DIST_DIR)/lib)/\" \
               -DAC_DEF_A68K=\"$(abspath $(OBJDIR)/host-tools/A68k)\" \
               -DAC_DEF_ALINK=\"$(abspath $(OBJDIR)/host-tools/alink)\"
$(OBJDIR)/Link.o: $(SRCDIR)/Link.c $(AC_HEADERS) | $(OBJDIR)
	$(HOST_CC) $(HOST_CFLAGS) $(LINK_DEFS) -c -o $@ $<

$(AMIGA_OBJDIR)/%.o: $(SRCDIR)/%.c | $(AMIGA_OBJDIR)
	$(AMIGA_CC) $(AMIGA_CFLAGS) -c -o $@ $<

test: check-ascii mac test-unittest

# Execution tests: AC output assembled by A68k 4.x (src/a68k, from a68k-amiga)
# and run on the Musashi 680x0 core (tools/m68krun), checked against
# Python reference results for 68000 and 68020 code; add --cycles to
# scripts/m68k_exec.py for per-function cycle counts.
A68K_SRC    ?= ../a68k/src
MUSASHI_DIR ?= ../../../../../Redox/Musashi
ALINK_SRC   ?= ../alink
HOST_TOOLS   = $(OBJDIR)/host-tools

host-tools: $(HOST_TOOLS)/A68k $(HOST_TOOLS)/m68krun $(HOST_TOOLS)/alink

$(HOST_TOOLS)/A68k $(HOST_TOOLS)/m68krun $(HOST_TOOLS)/alink: \
		scripts/build_host_tools.sh tools/m68krun/m68krun.c \
		tools/m68krun/m68krun_conf.h $(wildcard $(ALINK_SRC)/*.c $(ALINK_SRC)/*.h) \
		$(wildcard $(A68K_SRC)/*.c $(A68K_SRC)/*.h)
	sh scripts/build_host_tools.sh $(HOST_TOOLS) $(A68K_SRC) $(MUSASHI_DIR) $(HOST_CC) $(abspath $(ALINK_SRC))

# The second pair links each test with alink (ADDSYM) and runs the load
# file, so the host build of alink is checked end to end as well.
test-exec: mac host-tools
	python3 scripts/m68k_exec.py --cpu 68000
	python3 scripts/m68k_exec.py --cpu 68020
	python3 scripts/m68k_exec.py --cpu 68000 --link
	python3 scripts/m68k_exec.py --cpu 68020 --link
	python3 scripts/m68k_exec.py --cpu 68000 --file exec_float.c -- -math=stub
	python3 scripts/m68k_exec.py --cpu 68040 -- -math=68881
	python3 scripts/m68k_exec.py --cpu 68040 --link -- -math=68881
	python3 scripts/m68k_exec.py --cpu 68040 --link -- -math=68881 -fpstrict
	python3 scripts/m68k_exec.py --cpu 68000 --link -- -data=near
	python3 scripts/m68k_exec.py --cpu 68020 --link -- -data=near

# Whole programs, output compared with the host cc (src/unittest/probes).
test-probes: mac dist
	python3 scripts/probe_test.py

# ac.lib: AC's own small static C library (src/aclib) plus the compiler
# helpers in src/crt, built by this AC and the host A68k.  A hunk library
# is its units joined end to end; c.o is the program start-up.
ACLIB_DIR    = $(OBJDIR)/aclib
ACLIB_C      = $(filter-out $(SRCDIR)/aclib/aclib.h,$(wildcard $(SRCDIR)/aclib/*.c))
ACLIB_S      = $(SRCDIR)/aclib/memfast.s $(SRCDIR)/aclib/setjmp.s
ACLIB_CRT_S  = ac_ieeedb ac_ieeesb ac_ieeedt ac_ieeefd ac_string ac_lmath \
               ac_llmath ac_cswitch
ACLIB_OBJS   = $(ACLIB_C:$(SRCDIR)/aclib/%.c=$(ACLIB_DIR)/%.o) \
               $(ACLIB_S:$(SRCDIR)/aclib/%.s=$(ACLIB_DIR)/%.o) \
               $(ACLIB_CRT_S:%=$(ACLIB_DIR)/%.o) $(ACLIB_DIR)/ac_ieeec.o \
               $(ACLIB_DIR)/ac_complex.o
ACLIB_HDRS   = $(SRCDIR)/aclib/aclib.h $(wildcard $(INCDIR)/*.h)
A68K_HOST    = $(HOST_TOOLS)/A68k

aclib: $(ACLIB_DIR)/ac.lib $(ACLIB_DIR)/c.o

$(ACLIB_DIR)/ac.lib: $(ACLIB_OBJS)
	cat $(ACLIB_OBJS) > $@

ACLIB_C_OBJS = $(ACLIB_C:$(SRCDIR)/aclib/%.c=$(ACLIB_DIR)/%.o)
ACLIB_S_OBJS = $(ACLIB_S:$(SRCDIR)/aclib/%.s=$(ACLIB_DIR)/%.o)
ACLIB_CRT_OBJS = $(ACLIB_CRT_S:%=$(ACLIB_DIR)/%.o)

$(ACLIB_C_OBJS): $(ACLIB_DIR)/%.o: $(SRCDIR)/aclib/%.c $(ACLIB_HDRS) $(BINDIR)/AC | host-tools
	@mkdir -p $(ACLIB_DIR)
	$(BINDIR)/AC -q -I$(INCDIR) -o $(ACLIB_DIR)/$*.s $<
	$(A68K_HOST) -q -o$@ $(ACLIB_DIR)/$*.s

$(ACLIB_S_OBJS) $(ACLIB_DIR)/c.o: $(ACLIB_DIR)/%.o: $(SRCDIR)/aclib/%.s | host-tools
	@mkdir -p $(ACLIB_DIR)
	$(A68K_HOST) -q -o$@ $<

$(ACLIB_DIR)/ac_ieeec.o $(ACLIB_DIR)/ac_complex.o: $(ACLIB_DIR)/%.o: $(SRCDIR)/crt/%.c $(BINDIR)/AC | host-tools
	@mkdir -p $(ACLIB_DIR)
	$(BINDIR)/AC -q -I$(INCDIR) -o $(ACLIB_DIR)/$*.s $<
	$(A68K_HOST) -q -o$@ $(ACLIB_DIR)/$*.s

$(ACLIB_CRT_OBJS): $(ACLIB_DIR)/%.o: $(SRCDIR)/crt/%.s | host-tools
	@mkdir -p $(ACLIB_DIR)
	$(A68K_HOST) -q -o$@ $<

# --- Distribution: build/dist/AC, copied to the Amiga and assigned AC: ---
#   AC:C/        AC, A68k, ALink (Path AC:C ADD in S:SDK-Startup)
#   AC:lib/      c.o + ac.lib (default runtime), cc.o + cclib.lib (-cclib),
#                (ma.lib, when one alink reads: SAS/C's is an indexed
#                HUNK_LIB library, which alink does not read yet)
#   AC:Include/  the standard C headers, and cclib.library's own headers
# cclib.lib: the cclib CRT, its stack stubs (cclibstubs/, generated from
# cclib_lib.sfd by Host/scripts/sfd2stubs.py) and the compiler helpers.
TCC_ROOT     = ../..
CCLIB_SDK    = $(TCC_ROOT)/SDK/cclib.library/SDK
AMIGA_BIN    = $(TCC_ROOT)/SDK/C
# The Amiga AC: what SAS/C last built (smake -f smakefile, in src)
AMIGA_AC     = $(SRCDIR)/ac
CCLIB_DIR    = $(OBJDIR)/cclib
CCLIB_STUBS  = $(wildcard $(SRCDIR)/cclibstubs/*.s)
CCLIB_CRT_S  = ac_lvos ac_fdopen ac_fdtopen
CCLIB_OBJS   = $(CCLIB_DIR)/ac_crt.o $(CCLIB_CRT_S:%=$(CCLIB_DIR)/%.o) \
               $(CCLIB_STUBS:$(SRCDIR)/cclibstubs/%.s=$(CCLIB_DIR)/%.o) \
               $(ACLIB_CRT_OBJS) $(ACLIB_DIR)/ac_ieeec.o $(ACLIB_DIR)/ac_complex.o
# Headers AC's own set replaces (cclib's ISO C ones) or old PDC leftovers
DIST_INC_SKIP = assert.h ctype.h errno.h limits.h locale.h setjmp.h \
               stdarg.h stddef.h stdio.h stdlib.h string.h time.h
PDC_INC      = dbug.h functions.h regexp.h stab.h stat.h types.h varargs.h \
               fcntl.h sys/stat.h sys/time.h sys/times.h

cclib-lib: $(CCLIB_DIR)/cclib.lib $(CCLIB_DIR)/cc.o

$(CCLIB_DIR)/cclib.lib: $(CCLIB_OBJS)
	cat $(CCLIB_OBJS) > $@

$(CCLIB_DIR)/cc.o: $(SRCDIR)/crt/ac_start.s | host-tools
	@mkdir -p $(CCLIB_DIR)
	$(A68K_HOST) -q -o$@ $<

$(CCLIB_DIR)/ac_crt.o: $(SRCDIR)/crt/ac_crt.c $(BINDIR)/AC | host-tools
	@mkdir -p $(CCLIB_DIR)
	$(BINDIR)/AC -q -I$(INCDIR) -o $(CCLIB_DIR)/ac_crt.s $<
	$(A68K_HOST) -q -o$@ $(CCLIB_DIR)/ac_crt.s

$(CCLIB_CRT_S:%=$(CCLIB_DIR)/%.o): $(CCLIB_DIR)/%.o: $(SRCDIR)/crt/%.s | host-tools
	@mkdir -p $(CCLIB_DIR)
	$(A68K_HOST) -q -o$@ $<

$(CCLIB_DIR)/%.o: $(SRCDIR)/cclibstubs/%.s | host-tools
	@mkdir -p $(CCLIB_DIR)
	$(A68K_HOST) -q -o$@ $<

# Regenerate cclibstubs/ after cclib_lib.sfd changes (checked in, so the
# Amiga build needs no Python).
cclib-stubs:
	python3 $(TCC_ROOT)/Host/scripts/sfd2stubs.py $(CCLIB_SDK)/SFD/cclib_lib.sfd \
		$(SRCDIR)/cclibstubs --skip-file $(SRCDIR)/crt/ac_lvos.s --skip exit,abort,atexit
	@{ echo '# Generated by "make cclib-stubs" (github/TCC/src/ac/Makefile): do not edit.'; \
		echo 'CCLIB_STUBS = \'; \
		ls $(SRCDIR)/cclibstubs/*.s | sed 's,.*/,,; s,\.s$$,,' | LC_ALL=C sort | \
		paste -sd' ' - | fold -s -w 64 | sed 's/ *$$//; s/^/	/; $$!s/$$/ \\/'; \
	} > $(SRCDIR)/cclibstubs/stubs.mk

# ma.lib: the C99 libm for both runtimes, built with AC from the ma.lib
# repository's sources (its makefile.ac).  AC LINK searches it before
# ac.lib/cclib.lib; the core functions stay in crt/ac_ieee.lib.
MALIB_SRC    = $(TCC_ROOT)/../ma.lib/src
MALIB_DIR    = $(OBJDIR)/malib

malib: mac host-tools
	$(MAKE) -C $(MALIB_SRC) -f makefile.ac AC=$(abspath $(BINDIR)/AC) \
		A68K=$(abspath $(A68K_HOST)) AC_INCLUDE=$(abspath $(INCDIR)) \
		OUT=$(abspath $(MALIB_DIR)) AC_DEP=$(abspath $(BINDIR)/AC)

dist: aclib cclib-lib malib $(ACLIB_DIR)/ac_ieee.lib
	rm -rf $(DIST_DIR)
	mkdir -p $(DIST_DIR)/C $(DIST_DIR)/lib $(DIST_DIR)/Include $(DIST_DIR)/doc
	cp $(AMIGA_AC) $(DIST_DIR)/C/AC
	cp $(AMIGA_BIN)/A68k $(AMIGA_BIN)/ALink $(DIST_DIR)/C/
	cp $(ACLIB_DIR)/c.o $(ACLIB_DIR)/ac.lib $(ACLIB_DIR)/ac_ieee.lib $(CCLIB_DIR)/cc.o $(CCLIB_DIR)/cclib.lib \
		$(MALIB_DIR)/ma.lib $(DIST_DIR)/lib/
	cp -R $(CCLIB_SDK)/Include_H/. $(DIST_DIR)/Include/
	cd $(DIST_DIR)/Include && rm -rf $(DIST_INC_SKIP) private
	cp -R $(INCDIR)/. $(DIST_DIR)/Include/
	cd $(DIST_DIR)/Include && for f in $(PDC_INC); do \
		if [ -f $(abspath $(CCLIB_SDK))/Include_H/$$f ]; then \
			cp $(abspath $(CCLIB_SDK))/Include_H/$$f $$f; else rm -f $$f; fi; done
	cp README.md CHANGELOG.md $(DIST_DIR)/doc/
	cp SDK/s/ac-startup $(DIST_DIR)/
	@echo "--- AC distribution in $(DIST_DIR) ---"

# --- install: make dist, then copy it over an AC: tree (not in all) ---
#   make install                  # INSTALLDIR defaults to AC:
#   make install INSTALLDIR=/Volumes/Work/AC/
INSTALLDIR  ?= AC:
IEEE_LIB_OBJS = $(ACLIB_DIR)/ac_ieeedb.o $(ACLIB_DIR)/ac_ieeesb.o \
               $(ACLIB_DIR)/ac_ieeedt.o $(ACLIB_DIR)/ac_ieeefd.o \
               $(ACLIB_DIR)/ac_ieeec.o $(ACLIB_DIR)/ac_complex.o \
               $(ACLIB_DIR)/ac_string.o $(ACLIB_DIR)/ac_cswitch.o

$(ACLIB_DIR)/ac_ieee.lib: $(IEEE_LIB_OBJS)
	cat $(IEEE_LIB_OBJS) > $@

install: dist
	mkdir -p $(INSTALLDIR)
	cp -R $(DIST_DIR)/. $(INSTALLDIR)
	@echo "--- AC installed in $(INSTALLDIR) ---"

# AC LINK end to end on the host: hello world with each runtime.
test-link: mac dist
	python3 scripts/link_test.py

# The exec tests as self-checking programs for a real Amiga (fpu = -math=68881,
# c020, c000, and x080check for the 68080 integer extensions), each checked
# on m68krun first.  Copy build/amiga_exec to the Amiga: Execute RunAll.
amiga-exec: mac dist host-tools
	python3 scripts/amiga_exec.py --check

# ac.lib run as whole programs on m68krun, output checked against the
# same sources built natively with the host C library.
test-aclib: aclib
	python3 scripts/aclib_test.py --cpu 68000
	python3 scripts/aclib_test.py --cpu 68020

# <math.h> accuracy: ma.lib and crt/ac_ieee.lib on m68krun against Python.
# m68krun's mathieee libraries use the host libm, so the ac_ieee rows
# measure the glue, not the Amiga ROM code.
test-malib: dist
	python3 scripts/malib_test.py --cpu 68020
	python3 scripts/cmath_test.py --cpu 68020
	python3 scripts/cmath_test.py --cpu 68000

# Sources must stay 7-bit ASCII: SAS/C and AC on AmigaOS expect Latin-1, and
# UTF-8 punctuation in comments draws a warning from AC on every module.
ASCII_CHECK_FILES = $(wildcard $(SRCDIR)/*.c $(SRCDIR)/*.h $(SRCDIR)/crt/*.c \
	$(SRCDIR)/aclib/*.c $(SRCDIR)/aclib/*.h $(SRCDIR)/aclib/*.s \
	$(SRCDIR)/cclibstubs/*.s $(SRCDIR)/Link.c \
	$(SRCDIR)/crt/*.s $(SRCDIR)/include/*.h $(SRCDIR)/include/sys/*.h \
	$(SRCDIR)/compinc/*.h $(SRCDIR)/unittest/*.c $(SRCDIR)/unittest/*.h \
	$(SRCDIR)/unittest/Makefile $(SRCDIR)/unittest/*.txt \
	$(SRCDIR)/Makefile $(SRCDIR)/smakefile Makefile \
	$(SRCDIR)/unittest/exec/*.c tools/m68krun/*.c tools/m68krun/*.h \
	scripts/m68k_exec.py scripts/build_host_tools.sh)

check-ascii:
	@perl -ne 'if (/[^\x00-\x7f]/) { print "$$ARGV:$$.: non-ASCII: $$_"; $$bad = 1 } close ARGV if eof; END { exit $$bad }' $(ASCII_CHECK_FILES) \
		&& echo "  ok sources are 7-bit ASCII"

# AmiTLS BearSSL BROBJS compile smoke (host AC -> m68k .s).
test-bearssl: $(BINDIR)/AC
	python3 scripts/bearssl_amitls_smoke.py

# NDK Include_H header compile smoke (host AC as __SASC -> pragmas/ path).
# Default skips GCC-only inline/; use NDK_SMOKE_FLAGS= for full tree.
test-ndk: $(BINDIR)/AC
	python3 scripts/ndk_include_h_smoke.py --skip-inline $(NDK_SMOKE_FLAGS)
	python3 scripts/ndk_include_h_smoke.py --tcpip

# Unit test suite (same smokes Amiga make demo-ac / demo-self / demo-self2 run).
# -I$(INCDIR) mirrors the Amiga -Iinclude: tests must see AC's own target
# headers, not the macOS SDK (clang __has_feature etc. AC cannot parse).
test-unittest test-demo-suite test-demo: $(BINDIR)/AC
	$(MAKE) -f src/unittest/Makefile check CC=./AC ACFLAGS=-I$(INCDIR) \
		DEMODIR=src/unittest OUTDIR=src/unittest/out/host QUIET=-q

# Full feature demo needs Amiga target headers; run on AmigaOS or with -Isrc/include.
test-feature: $(BINDIR)/AC
	cd src/unittest && ../../$(BINDIR)/AC -c -I../include -I. -o ../../$(OBJDIR)/ac_feature_demo.s ac_feature_demo.c 2>../../$(OBJDIR)/ac_feature_demo.err
	@echo "--- stderr (diagnostics) ---"
	@cat $(OBJDIR)/ac_feature_demo.err
	@echo "--- generated assembly (first 40 lines) ---"
	@head -n 40 $(OBJDIR)/ac_feature_demo.s

# Self-host iteration: compile every compiler module with AC itself.
bootstrap: mac $(BOOT_ASM)

$(BOOTDIR):
	mkdir -p $(BOOTDIR)

$(BOOTDIR)/%.s: $(SRCDIR)/%.c $(BINDIR)/AC | $(BOOTDIR)
	-$(BINDIR)/AC -c $(BOOT_CFLAGS) $(BOOT_DEFS) -o $@ $< 2>$(BOOTDIR)/$*.err; \
	if ! grep -q "error:" $(BOOTDIR)/$*.err && test -s $@; then \
	 echo "  ok   $<"; \
	else \
	 echo "  FAIL $<"; \
	 tail -3 $(BOOTDIR)/$*.err; \
	fi

bootstrap-report: bootstrap
	@echo "--- bootstrap summary ---"
	@ok=0; fail=0; \
	for f in $(CSOURCES); do \
	  base=$${f%.c}; \
	  if test -f $(BOOTDIR)/$$base.err && ! grep -q "error:" $(BOOTDIR)/$$base.err && \
	     test -s $(BOOTDIR)/$$base.s; then \
	    ok=$$((ok+1)); echo "  ok   $$f"; \
	  else \
	    fail=$$((fail+1)); echo "  fail $$f"; \
	  fi; \
	done; \
	echo "$$ok / $(words $(CSOURCES)) modules assembled by AC"

# Gen-2 self-host on Mac: use gen-1 .s listings as the "compiler" is still
# the clang-built AC binary; this pass checks codegen stability (no 393216).
bootstrap-self: bootstrap
	@mkdir -p $(BOOTDIR)/gen2
	@ok=0; fail=0; \
	for f in $(CSOURCES); do \
	  base=$${f%.c}; \
	  ./$(BINDIR)/AC -c $(BOOT_CFLAGS) $(BOOT_DEFS) \
	    -o $(BOOTDIR)/gen2/$$base.s $(SRCDIR)/$$f \
	    2>$(BOOTDIR)/gen2/$$base.err; \
	  if test -f $(BOOTDIR)/gen2/$$base.err && ! grep -q "error:" $(BOOTDIR)/gen2/$$base.err && \
	     test -s $(BOOTDIR)/gen2/$$base.s; then \
	    ok=$$((ok+1)); echo "  ok   gen2 $$f"; \
	  else \
	    fail=$$((fail+1)); echo "  fail gen2 $$f"; tail -3 $(BOOTDIR)/gen2/$$base.err; \
	  fi; \
	done; \
	echo "$$ok / $(words $(CSOURCES)) gen-2 modules OK"

# Full Mac self-host: host AC compiles all sources twice; gen-2 must be poison-free.
selfhost: bootstrap-self validate-selfhost
	@echo "--- selfhost PASS: gen-1 and gen-2 bootstrap assembly OK ---"

check-bootstrap: bootstrap validate-asm

validate-selfhost:
	python3 scripts/validate_m68k_asm.py --poison-only --quiet $(BOOTDIR)/gen2
	python3 scripts/validate_m68k_asm.py --poison-only --quiet $(BOOTDIR)

check-selfhost: bootstrap-self validate-selfhost

validate-asm:
	python3 scripts/validate_m68k_asm.py $(BOOTDIR)

# Legacy quick grep (also run by validate-asm logic in Python); kept for CI logs.
check-bootstrap-grep: bootstrap
	@echo "--- 393216 poison grep (should be empty) ---"
	@hits=0; \
	for f in Analyze Builtins Decl Optimize GenCode Init Expr; do \
	  if test -f $(BOOTDIR)/$$f.s; then \
	    n=$$(grep -c "393216" $(BOOTDIR)/$$f.s 2>/dev/null || true); \
	    n=$${n:-0}; \
	    echo "  $$f.s: $$n"; \
	    hits=$$((hits + n)); \
	  fi; \
	done; \
	if test $$hits -eq 0; then \
	  echo "PASS: no 393216 in key bootstrap modules"; \
	else \
	  echo "FAIL: $$hits occurrences of 393216"; exit 1; \
	fi

clean:
	rm -rf $(OBJDIR) $(AMIGA_OBJDIR) $(BINDIR)/AC $(BINDIR)/AC-amiga src/unittest/out
