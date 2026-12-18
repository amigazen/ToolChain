*
* emu_alloc.s - call m68krun's fake AllocVec/FreeVec/AvailMem through
* SysBase at absolute 4.  Kept apart from exec_support.s so TLS tests
* that also link ac_string / atls_mbedtls_libc do not get a duplicate
* _memcpy.
*
	SECTION	1,CODE

	XDEF	_emu_AllocVec
	XDEF	_emu_FreeVec
	XDEF	_emu_AvailMem

* void *emu_AllocVec(unsigned long size, unsigned long flags)
_emu_AllocVec:
	move.l	A6,-(A7)
	move.l	8(A7),D0
	move.l	12(A7),D1
	move.l	4.w,A6
	jsr	-684(A6)
	move.l	(A7)+,A6
	rts

* void emu_FreeVec(void *p)
_emu_FreeVec:
	move.l	A6,-(A7)
	move.l	8(A7),A1
	move.l	4.w,A6
	jsr	-690(A6)
	move.l	(A7)+,A6
	rts

* unsigned long emu_AvailMem(unsigned long flags)
_emu_AvailMem:
	move.l	A6,-(A7)
	move.l	8(A7),D1
	move.l	4.w,A6
	jsr	-216(A6)
	move.l	(A7)+,A6
	rts

	END
