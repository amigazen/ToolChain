*
* ac_fdopen.s - .FDopen that updates CRT's _MathIeeeDoubBasBase.
*
* math.lib's .FDopen XDEFs its own copy of the base. Soft-float stubs
* XREF the symbol; with CRT defining it first they read CRT's cell, which
* stayed 0 so A6 = LVO only and the program hangs. Prefer this stub
* (linked before math.lib) so lazy open and CRT _math=1 share one base.
*
	SECTION	1,CODE

	XDEF	.FDopen
	XREF	_MathIeeeDoubBasBase
	XREF	_OpenLibrary

.FDopen:
	movem.l	D0-D1/A0-A1,-(A7)
	tst.l	_MathIeeeDoubBasBase
	bne.s	fd_done
	clr.l	-(A7)
	pea	fd_name
	jsr	_OpenLibrary
	addq.w	#8,A7
	move.l	D0,_MathIeeeDoubBasBase
fd_done:
	movem.l	(A7)+,D0-D1/A0-A1
	rts

	SECTION	2,DATA
fd_name:
	DC.b	'mathieeedoubbas.library',0
	CNOP	0,2

	END
