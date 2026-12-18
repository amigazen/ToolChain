*
* exec_support.s - stand-ins for the CRT entry points the run-time
* library glue calls (crt/ac_ieee*.s).  scripts/m68k_exec.py links it
* with the tests; the real atexit/exit are in crt/ac_crt.c.  memcpy
* and memset are byte loops for the calls __builtin_memcpy/_memset
* do not expand (exec_builtin.c); cclib has the real ones.
*
* AllocVec trampolines live in emu_alloc.s (linked with this file from
* crt_objects()) so TLS builds that bring their own memcpy stay clean.
*
	SECTION	1,CODE

	XDEF	_atexit
	XDEF	_exit
	XDEF	_memcpy
	XDEF	_memset

_atexit:
	moveq	#0,D0
	rts

_exit:
	illegal

* void *memcpy(void *d, const void *s, size_t n)
_memcpy:
	movea.l	4(A7),A0
	movea.l	8(A7),A1
	move.l	12(A7),D1
	move.l	A0,D0
	bra.s	.mc2
.mc1	move.b	(A1)+,(A0)+
.mc2	subq.l	#1,D1
	bcc.s	.mc1
	rts

* void *memset(void *d, int c, size_t n)
_memset:
	movea.l	4(A7),A0
	move.l	12(A7),D1
	move.l	A0,D0
	bra.s	.ms2
.ms1	move.b	11(A7),(A0)+
.ms2	subq.l	#1,D1
	bcc.s	.ms1
	rts

	END
