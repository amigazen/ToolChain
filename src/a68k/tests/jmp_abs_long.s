; JMP/JSR absolute long: do not silently shorten to Abs.W
; Assemble with: a68k tests/jmp_abs_long.s
;
; Bare jmp $0 and jmp (0).l / 0.l must all emit 4EF9 + long zero.
; Explicit Abs.W remains available via .w if wanted.

	SECTION	1,CODE

_start:
	jmp	$00000000
	jmp	(0).l
	jmp	0.l
	jsr	$00000000
	jmp	0.w

	END
