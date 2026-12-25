# AC unit tests
#
# Host (Mac/Linux) -- from github/TCC/src/ac:
#   make test
#   make -f src/unittest/Makefile check CC=./AC \
#     DEMODIR=src/unittest OUTDIR=src/unittest/out/host
#
# Amiga -- from src/:
#   make demo-self2          (unittest-self2 alias)
#   unittest-out/ac-self2/ac_tests
#
# Classic Amiga ccx samples (append, hello, ...): make classic

CC       ?= ./AC
ACFLAGS  ?=
DEMODIR  ?= .
OUTDIR   ?= $(DEMODIR)/out/host
QUIET    ?= -q
CLI_DIR  ?= $(OUTDIR)/cli
CLI_PROBE ?= $(DEMODIR)/cli_probe.c
CLI_MIN ?= $(DEMODIR)/cli_min.c
CLI_INCDIR ?= $(DEMODIR)/cli_inc

PASS_TESTS = \
	test_align \
	test_binlit \
	test_bss_arrays \
	test_ac_debug_brace \
	test_param_addr \
	test_live_param \
	test_lmath_helper \
	test_typedef_array \
	test_fp_assign \
	test_large_frame \
	test_line_comments \
	test_cclib_syntax \
	test_static_assert \
	test_types_suffixes \
	test_c89_pp_cond \
	test_c89_pp_unsigned \
	test_c89_stringize \
	test_c89_token_paste \
	test_c89_typedefs \
	test_c89_qualifiers \
	test_calling_conventions \
	test_sasc_pragmas \
	test_sasc_bench_compat \
	test_memory_sections \
	test_interrupt \
	test_c23_types \
	test_posix_types \
	test_saveds \
	test_bearssl_patterns \
	ac_tests

FAIL_SRC = $(DEMODIR)/test_static_assert_fail.c
FAIL_OUT = $(OUTDIR)/test_static_assert_fail.s
PASS_ASM = $(PASS_TESTS:%=$(OUTDIR)/%.s)
BSS_ASM = $(OUTDIR)/test_bss_arrays.s
FRAME_ASM = $(OUTDIR)/test_large_frame.s

CLASSIC_EXECS = append args date fahr hello null sizeofs Pi Savage Sieve

.PHONY: all check check-pass check-fail check-cli check-bss check-frame \
	check-live-param check-lmath-helper check-regargs dirs clean help \
	classic classic-clean

all: check

help:
	@echo "Host suite: make check / check-cli CC=./AC"
	@echo "Amiga: cd src && make demo-self2 / unittest-self2"
	@echo "Classic Amiga ccx samples: make classic"

dirs:
	mkdir -p $(OUTDIR)

LIVE_ASM = $(OUTDIR)/test_live_param.s

check: check-pass check-bss check-frame check-live-param check-lmath-helper \
	check-fail check-cli check-regargs check-memkw check-libcall-nomask check-frame-share
	@echo "--- unittest OK with $(CC) -> $(OUTDIR) ---"

check-pass: dirs $(PASS_ASM)
	@echo "--- $(CC): pass tests compiled ---"

# Confirm global arrays emit count*elemsize BSS, not bare count.
check-bss: $(BSS_ASM)
	@echo "  check DS.b sizes in test_bss_arrays.s"
	@grep -q 'DS\.b[[:space:]]*40' $(BSS_ASM) || (echo "FAIL: expected DS.b 40 for int[10]/ptr[10]"; exit 1)
	@grep -q 'DS\.b[[:space:]]*20' $(BSS_ASM) || (echo "FAIL: expected DS.b 20 for long[5]"; exit 1)
	@grep -q 'DS\.b[[:space:]]*16' $(BSS_ASM) || (echo "FAIL: expected DS.b 16 for short[8]/char[16]/intptr[4]"; exit 1)
	@echo "  ok test_bss_arrays DS.b sizes"

# Frames >32K: link #0 plus suba.l #size,A7 (not a truncated link #d16).
check-frame: $(FRAME_ASM)
	@echo "  check large-frame prologue in test_large_frame.s"
	@grep -Eqi '(suba(\.l)?|sub\.l)[[:space:]]+#[0-9]+,A7' $(FRAME_ASM) \
		|| (echo "FAIL: expected suba/sub.l #N,A7 for frame >32K"; exit 1)
	@grep -Eiq 'link[[:space:]]+A[0-7],#0([^0-9]|$$)' $(FRAME_ASM) \
		|| grep -Eiq 'link[[:space:]]+A[0-7],#\+?0([^0-9]|$$)' $(FRAME_ASM) \
		|| (echo "FAIL: expected link An,#0 for frame >32K"; exit 1)
	@echo "  ok test_large_frame prologue"

# argc/argv stay on the frame; CSE must not cache 8(A5) in D3-D7.
check-live-param: $(LIVE_ASM)
	@echo "  check count_args reloads 8(A5)"
	@test `grep -c '8(A5)' $(LIVE_ASM)` -ge 2 \
		|| (echo "FAIL: expected 8(A5) reloads of argc in count_args"; exit 1)
	@echo "  ok test_live_param 8(A5) reloads"

# Helper jsr must pop TOS into a frame slot before temp_data can spill D0.
LMATH_ASM = $(OUTDIR)/test_lmath_helper.s
LMATH_CHECK = $(DEMODIR)/check_lmath_helper.py

check-lmath-helper: $(LMATH_ASM)
	@echo "  check helper pop after jsr .ldivs/.lmuls"
	python3 $(LMATH_CHECK) $(LMATH_ASM)
	@echo "  ok test_lmath_helper helper pops"

$(OUTDIR)/%.s: $(DEMODIR)/%.c
	@echo "  $(CC) $<"
	$(CC) $(ACFLAGS) $(QUIET) -c -o $@ $<

check-fail: dirs
	@echo "  $(CC) expect-fail test_static_assert_fail"
	@rm -f $(FAIL_OUT)
	@if $(CC) $(ACFLAGS) $(QUIET) -c -o $(FAIL_OUT) $(FAIL_SRC); then \
	  echo "  FAIL test_static_assert_fail (should have been rejected)"; \
	  exit 1; \
	else \
	  echo "  ok test_static_assert_fail (rejected as expected)"; \
	fi

check-cli: dirs
	@echo "--- CLI option smoke with $(CC) ---"
	mkdir -p $(CLI_DIR)
	$(CC) $(QUIET) -c -o $(CLI_DIR)/probe.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -o $(CLI_DIR)/probe_u.s -DCLI_MUST_BE_SET=42 -DCLI_MUST_BE_UNDEF=1 -UCLI_MUST_BE_UNDEF -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -a -b -g -l -r -S -o $(CLI_DIR)/probe_flags.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -n -o $(CLI_DIR)/min_n.s $(CLI_MIN)
	$(CC) $(QUIET) -c -f gcc -o $(CLI_DIR)/probe_fgcc.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -f sasc -o $(CLI_DIR)/probe_fsasc.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -f pdc -o $(CLI_DIR)/probe_fpdc.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -f 5 -o $(CLI_DIR)/probe_fp.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -W column -o $(CLI_DIR)/probe_wcol.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -W no-column -o $(CLI_DIR)/probe_wnocol.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -W error -o $(CLI_DIR)/probe_werr.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -W no-error -o $(CLI_DIR)/probe_wnoerr.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -E -c -o $(CLI_DIR)/probe_E.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -P 0 -o $(CLI_DIR)/probe_P.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -L ignored -o $(CLI_DIR)/probe_L.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -s -o $(CLI_DIR)/probe_s.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c -rr -o $(CLI_DIR)/probe_rr.s $(DEMODIR)/test_parms_modes.c
	$(CC) $(QUIET) -c -rb -o $(CLI_DIR)/probe_rb.s $(DEMODIR)/test_parms_modes.c
	$(CC) $(QUIET) -c -parms=register -o $(CLI_DIR)/probe_parmsr.s $(DEMODIR)/test_parms_modes.c
	$(CC) $(QUIET) -c -parms=both -o $(CLI_DIR)/probe_parmsb.s $(DEMODIR)/test_parms_modes.c
	$(CC) $(QUIET) -c errorrexx -o $(CLI_DIR)/probe_errrexx.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c ERRREXX -o $(CLI_DIR)/probe_errrexx2.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	$(CC) $(QUIET) -c errorrexx noerrorrexx -o $(CLI_DIR)/probe_noerrrexx.s -DCLI_MUST_BE_SET=42 -I$(CLI_INCDIR) $(CLI_PROBE)
	- $(CC) -?
	@echo "--- CLI option smoke OK ---"

# SAS/C @name vs _name, register spills, parms=both stub.
CCONV_ASM = $(OUTDIR)/test_calling_conventions.s
PARMS_STACK = $(OUTDIR)/test_parms_modes.s
PARMS_REG = $(OUTDIR)/test_parms_register.s
PARMS_BOTH = $(OUTDIR)/test_parms_both.s

MEMKW_ASM = $(OUTDIR)/test_memkw.s

$(MEMKW_ASM): $(DEMODIR)/test_memkw.c
	@mkdir -p $(OUTDIR)
	$(CC) $(QUIET) -c -data=near -o $@ $(DEMODIR)/test_memkw.c

# __chip/__fast/__far data in their own hunks, addressed absolutely; the
# keyword marks a copy of a typedef/struct type; __interrupt sets CC.
SHARE_ASM = $(OUTDIR)/test_frame_share.s

$(SHARE_ASM): $(DEMODIR)/test_frame_share.c
	@mkdir -p $(OUTDIR)
	$(CC) $(QUIET) -c -o $@ $(DEMODIR)/test_frame_share.c

# Sibling blocks and per-statement struct temporaries share frame space.
check-frame-share: $(SHARE_ASM)
	@echo "  check frame space shared between blocks and statements"
	@test `grep -c 'link[[:space:]]*A5,#-16$$' $(SHARE_ASM)` -eq 3 \
		|| (echo "FAIL: frame space not shared"; grep 'link' $(SHARE_ASM); exit 1)
	@echo "  ok frame sharing"

NOMASK_ASM = $(OUTDIR)/test_libcall_nomask.s

$(NOMASK_ASM): $(DEMODIR)/test_libcall_nomask.c
	@mkdir -p $(OUTDIR)
	$(CC) $(QUIET) -c -o $@ $(DEMODIR)/test_libcall_nomask.c

# A one-digit libcall mask ("1e 0") is a no-argument call, not dropped.
check-libcall-nomask: $(NOMASK_ASM)
	@echo "  check libcall with one-digit mask"
	@grep -Eq 'jsr[[:space:]]+-30\(A6\)' $(NOMASK_ASM) \
		|| (echo "FAIL: libcall with mask 0 not emitted"; exit 1)
	@echo "  ok libcall one-digit mask"

check-memkw: $(MEMKW_ASM)
	@echo "  check SAS/C __chip / __fast / __far / __interrupt"
	@awk '/SECTION/{s=$$0} /^_mk_chip:|^_mk_attr:|^_mk_img:/{if (s !~ /DATA,CHIP/) {print "FAIL: " $$0 " not in chip data"; exit 1}}' $(MEMKW_ASM)
	@awk '/SECTION/{s=$$0} /^_mk_chipbss:/{if (s !~ /BSS,CHIP/) {print "FAIL: chip bss"; exit 1}}' $(MEMKW_ASM)
	@awk '/SECTION/{s=$$0} /^_mk_fast:/{if (s !~ /DATA,FAST/) {print "FAIL: fast data"; exit 1}}' $(MEMKW_ASM)
	@awk '/SECTION/{s=$$0} /^_mk_plain:|^_mk_img2:/{if (s ~ /CHIP/) {print "FAIL: " $$0 " wrongly chip (typedef/struct marked)"; exit 1}}' $(MEMKW_ASM)
	@if grep -Eq '_mk_(chip|attr|fast|far|chipbss|img)\(A4\)' $(MEMKW_ASM); then \
		echo "FAIL: chip/fast/far data addressed A4-relative"; exit 1; fi
	@awk '/^_mk_server:/{f=1} f&&/rts/{if (p !~ /tst.l[[:space:]]*D0/) {print "FAIL: __interrupt without tst.l D0"; exit 1}; f=0} {p=$$0}' $(MEMKW_ASM)
	@echo "  ok SAS/C memory keywords"

check-regargs: $(CCONV_ASM)
	@echo "  check SAS/C __regargs @name / __stdargs _name"
	@grep -q 'XDEF[[:space:]]*@regargs_func' $(CCONV_ASM) \
		|| (echo "FAIL: expected XDEF @regargs_func"; exit 1)
	@grep -q 'XDEF[[:space:]]*_stdargs_func' $(CCONV_ASM) \
		|| (echo "FAIL: expected XDEF _stdargs_func"; exit 1)
	@grep -q 'XDEF[[:space:]]*_main' $(CCONV_ASM) \
		|| (echo "FAIL: expected XDEF _main"; exit 1)
	@if grep -q 'XDEF[[:space:]]*@main' $(CCONV_ASM); then \
		echo "FAIL: main must stay _main"; exit 1; \
	fi
	@echo "  $(CC) test_parms_modes.c (stack / register / both)"
	$(CC) $(ACFLAGS) $(QUIET) -c -o $(PARMS_STACK) $(DEMODIR)/test_parms_modes.c
	$(CC) $(ACFLAGS) $(QUIET) -c -parms=register -o $(PARMS_REG) $(DEMODIR)/test_parms_modes.c
	$(CC) $(ACFLAGS) $(QUIET) -c -parms=both -o $(PARMS_BOTH) $(DEMODIR)/test_parms_modes.c
	@grep -q 'XDEF[[:space:]]*_add' $(PARMS_STACK) \
		|| (echo "FAIL: default add should be _add"; exit 1)
	@grep -q 'XDEF[[:space:]]*@mul' $(PARMS_STACK) \
		|| (echo "FAIL: __regargs mul should be @mul"; exit 1)
	@grep -q 'XDEF[[:space:]]*@add' $(PARMS_REG) \
		|| (echo "FAIL: parms=register add should be @add"; exit 1)
	@grep -q 'XDEF[[:space:]]*_sub' $(PARMS_REG) \
		|| (echo "FAIL: __stdargs sub should stay _sub"; exit 1)
	@grep -q 'XDEF[[:space:]]*_main' $(PARMS_REG) \
		|| (echo "FAIL: main stays _main under parms=register"; exit 1)
	@if grep -q 'XDEF[[:space:]]*@main' $(PARMS_REG); then \
		echo "FAIL: @main must not be emitted"; exit 1; \
	fi
	@grep -q 'XDEF[[:space:]]*@add' $(PARMS_BOTH) \
		|| (echo "FAIL: parms=both should XDEF @add"; exit 1)
	@grep -q 'XDEF[[:space:]]*_add' $(PARMS_BOTH) \
		|| (echo "FAIL: parms=both should XDEF _add stub"; exit 1)
	@grep -q '^_add:' $(PARMS_BOTH) \
		|| (echo "FAIL: parms=both missing _add stub label"; exit 1)
	@grep -q '^@add:' $(PARMS_BOTH) \
		|| (echo "FAIL: parms=both missing @add body label"; exit 1)
	@echo "  ok SAS/C register-argument names"

# Legacy Amiga ccx sample programs (run on Amiga with ccx in PATH).
classic: $(CLASSIC_EXECS)

append: append.c
	ccx append.c

args: args.c
	ccx args.c

date: date.c
	ccx date.c

fahr: fahr.c
	ccx -lmath fahr.c

hello: hello.c
	ccx hello.c

null: null.c
	ccx null.c

sizeofs: sizeofs.c
	ccx sizeofs.c

Pi: Pi.c
	ccx -lmath Pi.c

Savage: Savage.c
	ccx -lmath Savage.c

Sieve: Sieve.c
	ccx Sieve.c

classic-clean:
	-delete (append|args|date|fahr|hello|null|sizeofs|Pi|Savage|Sieve)

clean:
	rm -rf $(OUTDIR)
	-rm -f args.o
