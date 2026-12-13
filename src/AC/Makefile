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
	host_posix.c

OBJECTS = $(CSOURCES:%.c=$(OBJDIR)/%.o)
AMIGA_OBJECTS = $(CSOURCES:%.c=$(AMIGA_OBJDIR)/%.o)
BOOT_ASM = $(CSOURCES:%.c=$(BOOTDIR)/%.s)
BOOT_ASM_GEN2 = $(CSOURCES:%.c=$(BOOTDIR)/gen2/%.s)

.PHONY: all mac amiga clean test test-exec host-tools check-ascii test-demo test-unittest test-demo-suite test-feature bootstrap bootstrap-report bootstrap-self selfhost check-bootstrap check-selfhost validate-asm validate-selfhost test-bearssl test-ndk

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

$(AMIGA_OBJDIR)/%.o: $(SRCDIR)/%.c | $(AMIGA_OBJDIR)
	$(AMIGA_CC) $(AMIGA_CFLAGS) -c -o $@ $<

test: check-ascii mac test-unittest

# Execution tests: AC output assembled by the a68k-amiga assembler (4.x)
# and run on the Musashi 680x0 core (tools/m68krun), checked against
# Python reference results for 68000 and 68020 code; add --cycles to
# scripts/m68k_exec.py for per-function cycle counts.
A68K_SRC    ?= ../../../a68k-amiga/src
MUSASHI_DIR ?= ../../../../../Redox/Musashi
ALINK_SRC   ?= ../alink
HOST_TOOLS   = $(OBJDIR)/host-tools

host-tools: $(HOST_TOOLS)/A68k $(HOST_TOOLS)/m68krun $(HOST_TOOLS)/alink

$(HOST_TOOLS)/A68k $(HOST_TOOLS)/m68krun $(HOST_TOOLS)/alink: \
		scripts/build_host_tools.sh tools/m68krun/m68krun.c \
		tools/m68krun/m68krun_conf.h $(wildcard $(ALINK_SRC)/*.c $(ALINK_SRC)/*.h)
	sh scripts/build_host_tools.sh $(HOST_TOOLS) $(A68K_SRC) $(MUSASHI_DIR) $(HOST_CC) $(abspath $(ALINK_SRC))

# The second pair links each test with alink (ADDSYM) and runs the load
# file, so the host build of alink is checked end to end as well.
test-exec: mac host-tools
	python3 scripts/m68k_exec.py --cpu 68000
	python3 scripts/m68k_exec.py --cpu 68020
	python3 scripts/m68k_exec.py --cpu 68000 --link
	python3 scripts/m68k_exec.py --cpu 68020 --link
	python3 scripts/m68k_exec.py --cpu 68000 --file exec_float.c -- -math=stub
	python3 scripts/m68k_exec.py --cpu 68000 --link -- -data=near
	python3 scripts/m68k_exec.py --cpu 68020 --link -- -data=near

# Sources must stay 7-bit ASCII: SAS/C and AC on AmigaOS expect Latin-1, and
# UTF-8 punctuation in comments draws a warning from AC on every module.
ASCII_CHECK_FILES = $(wildcard $(SRCDIR)/*.c $(SRCDIR)/*.h $(SRCDIR)/crt/*.c \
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
