*
* ac_fdtopen.s - CRT mathieeedoubtrans: one base + C _log/_exp/...
*
* Shipped math.lib XDEFs its own _MathIeeeDoubTransBase.  These XDEFs
* are linked before math.lib so Blink takes CRT's wrappers and CRT's
* cell (opened when _math=1).
*
* IEEEDPLog (and friends) clobber D2-D7.  run_all keeps the bench
* index in D3, so without a save only the first benchmark ran.
*
	SECTION	1,CODE

	XDEF	.FDTopen
	XDEF	_log
	XDEF	_exp
	XDEF	_pow
	XDEF	_sqrt
	XDEF	_sin
	XDEF	_cos
	XDEF	_tan
	XDEF	_asin
	XDEF	_acos
	XDEF	_atan
	XDEF	_sinh
	XDEF	_cosh
	XDEF	_tanh
	XDEF	_log10
	XREF	_MathIeeeDoubTransBase
	XREF	_SysBase

.FDTopen:
	movem.l	D0-D1/A0-A1/A6,-(A7)
	tst.l	_MathIeeeDoubTransBase
	bne.s	fdt_done
	move.l	_SysBase,A6
	lea	fdt_name,A1
	moveq	#0,D0
	jsr	-552(A6)
	move.l	D0,_MathIeeeDoubTransBase
fdt_done:
	movem.l	(A7)+,D0-D1/A0-A1/A6
	rts

*
* Stack: ret, double.  \1 is the LVO (e.g. -84).
* jsr d16(A6) keeps A6 as the library base (LVO slot is a JMP stub).
*
fdt1	MACRO
	movem.l	4(A7),D0-D1
	move.l	A6,-(A7)
	tst.l	_MathIeeeDoubTransBase
	bne.s	h\@
	movem.l	D0-D1,-(A7)
	bsr	.FDTopen
	movem.l	(A7)+,D0-D1
h\@:
	move.l	_MathIeeeDoubTransBase,A6
	beq.s	f\@
	movem.l	D2-D7/A2-A5,-(A7)
	jsr	\1(A6)
	movem.l	(A7)+,D2-D7/A2-A5
	move.l	(A7)+,A6
	rts
f\@:
	moveq	#0,D0
	moveq	#0,D1
	move.l	(A7)+,A6
	rts
	ENDM

_log:
	fdt1	-84
_exp:
	fdt1	-78
_sqrt:
	fdt1	-96
_sin:
	fdt1	-36
_cos:
	fdt1	-42
_tan:
	fdt1	-48
_asin:
	fdt1	-114
_acos:
	fdt1	-120
_atan:
	fdt1	-30
_sinh:
	fdt1	-60
_cosh:
	fdt1	-66
_tanh:
	fdt1	-72
_log10:
	fdt1	-126

_pow:
	tst.l	_MathIeeeDoubTransBase
	bne.s	pow_go
	bsr	.FDTopen
pow_go:
	movem.l	D2-D7/A2-A6,-(A7)
	movem.l	48(A7),D0-D3
	move.l	_MathIeeeDoubTransBase,A6
	beq.s	pow_out
	jsr	-90(A6)
pow_out:
	movem.l	(A7)+,D2-D7/A2-A6
	rts

	SECTION	2,DATA
fdt_name:
	DC.b	'mathieeedoubtrans.library',0
	CNOP	0,2

	END
