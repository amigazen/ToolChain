*
* Assembler tests for 68020 MULU.L / MULS.L / DIVU.L / DIVS.L.
*
* A68k 3.01 remaps Size==Long + DivMul to 0x4C00 (mul) / 0x4C40 (div).
* Encodings below are the Motorola 68020 forms (32x32->32 and 32/32->32).
*
* Assemble on the Amiga:  A68k -i cpu020_muldiv.s
* Then confirm the CODE words match the DC.w oracles that follow each insn.
*
* Do not treat this file as 68000-legal; it is a later -cpu=68020 path.
*

	SECTION	1,CODE

	XDEF	_a68k_mulu_l
	XDEF	_a68k_muls_l
	XDEF	_a68k_divu_l
	XDEF	_a68k_divs_l

*
* mulu.l D1,D0
*   word0 = 0x4C00 | ea(D1) = 0x4C01
*   word1 = Dl<<12            = 0x0000   (D0)
*
_a68k_mulu_l:
	mulu.l	D1,D0
	DC.w	$4C01,$0000

*
* muls.l D1,D0
*   word0 = 0x4C01
*   word1 = 0x0800            (signed)
*
_a68k_muls_l:
	muls.l	D1,D0
	DC.w	$4C01,$0800

*
* divu.l D1,D0    32/32, quot in D0 (Dr==Dq so remainder is discarded)
*   word0 = 0x4C40 | ea(D1) = 0x4C41
*   word1 = Dq<<12 | Dq     = 0x0000
*
_a68k_divu_l:
	divu.l	D1,D0
	DC.w	$4C41,$0000

*
* divs.l D1,D0
*   word0 = 0x4C41
*   word1 = 0x0800
*
_a68k_divs_l:
	divs.l	D1,D0
	DC.w	$4C41,$0800

	END
