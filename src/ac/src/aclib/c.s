*
* aclib/c.s - program entry for ac.lib (AC:lib/c.o).  Must be the first
* object on the link line: AmigaDOS starts a program at its first byte.
*
* A0/D0 hold the CLI argument line and its length.  The registers the
* caller expects kept are saved here, and __ac_unwind (exit) restores
* the stack to this point, so exit() works from any depth.
*
	SECTION	ac_start,CODE

	XREF	___ac_start
	XDEF	___ac_unwind

start:
	movem.l	d2-d7/a2-a6,-(a7)
	move.l	a7,___ac_exitsp
	move.l	d0,-(a7)
	move.l	a0,-(a7)
	jsr	___ac_start
	bra.s	unwind
* __ac_unwind(rc): pop back to the frame start made, return rc
___ac_unwind:
	move.l	4(a7),d0
unwind:
	move.l	___ac_exitsp,a7
	movem.l	(a7)+,d2-d7/a2-a6
	rts

	SECTION	ac_startbss,BSS
	XDEF	___ac_exitsp
___ac_exitsp:
	ds.l	1

	END
