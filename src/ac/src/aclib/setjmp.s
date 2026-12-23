*
* aclib/setjmp.s - setjmp, longjmp.  jmp_buf: D2-D7, A2-A7, return PC.
*
	SECTION	ac_setjmp,CODE

	XDEF	_setjmp,_longjmp

_setjmp:
	move.l	4(a7),a0
	movem.l	d2-d7/a2-a7,(a0)
	move.l	(a7),48(a0)
	moveq	#0,d0
	rts

_longjmp:
	move.l	4(a7),a0
	move.l	8(a7),d0
	bne.s	.nz
	moveq	#1,d0
.nz:
	movem.l	(a0),d2-d7/a2-a7
	move.l	48(a0),(a7)
	rts

	END
