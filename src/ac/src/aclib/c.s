*
* aclib/c.s - program entry for ac.lib (AC:lib/c.o).  Must be the first
* object on the link line: AmigaDOS starts a program at its first byte.
*
* A0/D0 hold the CLI argument line and its length.  The registers the
* caller expects kept are saved here, and __ac_unwind (exit) restores
* the stack to this point, so exit() works from any depth.
*
* As SAS/C's c.o does, a program that defines "long __stack = N;" runs
* on a stack of at least N bytes: when less than that is left below the
* stack pointer, a block of N bytes is allocated and StackSwap moves to
* it before main(), and back (and the block freed) at exit.  ac.lib's
* stack.o defines __stack as 0 for programs that do not.
*
_LVOFindTask	equ	-294
_LVOAllocMem	equ	-198
_LVOFreeMem	equ	-210
_LVOStackSwap	equ	-732
tc_SPLower	equ	58

	SECTION	ac_start,CODE

	XREF	___ac_start
	XREF	___stack
	XDEF	___ac_unwind

start:
	movem.l	d2-d7/a2-a6,-(a7)
	move.l	d0,d2			; argument length
	move.l	a0,a2			; argument line
	move.l	___stack,d3
	beq.s	run
	addq.l	#3,d3			; a whole number of longwords
	and.w	#-4,d3
	move.l	4.w,a6
	sub.l	a1,a1
	jsr	_LVOFindTask(a6)
	move.l	d0,a0
	move.l	a7,d0
	sub.l	tc_SPLower(a0),d0	; stack left below SP
	cmp.l	d3,d0
	bhs.s	run			; enough already
	move.l	d3,d0
	moveq	#0,d1			; MEMF_ANY
	jsr	_LVOAllocMem(a6)
	tst.l	d0
	beq.s	run			; no memory: carry on as we are
	lea	stackswap,a0
	move.l	d0,(a0)			; stk_Lower
	move.l	d0,stackmem
	move.l	d3,stacksize
	add.l	d3,d0
	move.l	d0,4(a0)		; stk_Upper
	move.l	d0,8(a0)		; stk_Pointer
	jsr	_LVOStackSwap(a6)
run:
	move.l	a7,___ac_exitsp
	move.l	d2,-(a7)
	move.l	a2,-(a7)
	jsr	___ac_start
	bra.s	unwind
* __ac_unwind(rc): pop back to the frame start made, return rc
___ac_unwind:
	move.l	4(a7),d0
unwind:
	move.l	___ac_exitsp,a7
	move.l	stackmem,d1
	beq.s	done
	move.l	d0,d2			; keep rc
	move.l	4.w,a6
	lea	stackswap,a0
	jsr	_LVOStackSwap(a6)	; back to the Shell's stack
	move.l	stackmem,a1
	move.l	stacksize,d0
	jsr	_LVOFreeMem(a6)
	clr.l	stackmem
	move.l	d2,d0
done:
	movem.l	(a7)+,d2-d7/a2-a6
	rts

	SECTION	ac_startbss,BSS
	XDEF	___ac_exitsp
___ac_exitsp:
	ds.l	1
stackswap:
	ds.l	3			; struct StackSwapStruct
stackmem:
	ds.l	1
stacksize:
	ds.l	1

	END
