; Bare absolute size suffixes (Motorola / Devpac / PhxAss / vasm style)
; Assemble with: a68k tests/abs_size_suffix.s
;
; First three AbsExecBase forms must encode identical Abs.W ($xxx8 + $0004).
; Fourth form forces Abs.L ($xxx9 + $00000004).

	SECTION	1,CODE

_start:
	move.l	4.w,a6
	move.l	(4).w,a6
	move.l	$4.w,a6
	move.l	4.l,a6

	END
