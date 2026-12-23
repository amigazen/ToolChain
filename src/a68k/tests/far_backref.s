; A reference to a label just out of PC-relative range in pass 1, which the
; branches shortened after it bring into range in pass 2.  It must keep its
; pass 1 size, or every later label gives a phase error.
	SECTION	code,CODE
Back:	rts				; =4E75
	DS.b	32760
	beq	Fwd			; =670A
	bne	Fwd			; =6608
	jsr	Back			; =4EB900000000
	nop				; =4E71
Fwd:	rts				; =4E75
	bra	Fwd			; =60FC
	END
