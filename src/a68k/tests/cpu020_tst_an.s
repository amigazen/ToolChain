*
* 68020 TST An / PC-relative modes.
*
* Assemble: A68k -c68020 tests/cpu020_tst_an.s
* Or:       A68k tests/cpu020_tst_an.s   (CPU directive below)
*
* Expect: no ModeErr; TST.L A0 encodes as 4A88.
*

	CPU	68020

	SECTION	1,CODE

	XDEF	_a68k_tst_an

_a68k_tst_an:
	tst.l	a0
	DC.w	$4A88			; TST.L A0
	tst.w	a1
	DC.w	$4A49			; TST.W A1
	rts

	END
