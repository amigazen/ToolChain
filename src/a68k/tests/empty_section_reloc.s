; Empty section between two others: relocations must keep its hunk number
; Assemble with: a68k tests/empty_section_reloc.s
;
; Every SECTION directive starts its own hunk.  The empty CODE section
; (AC writes this shape, e.g. for StylusTracer/dr2d.c) used to be dropped
; from the object while pass 1 had already numbered it, so both RELOC32s
; to bss1 said hunk 4 in a unit of 4 hunks (ALink: "refers to hunk 4, but
; the unit has 4 hunks"); a relocation to a later hunk that did exist
; would silently point one hunk too far.
;
; Expected: hunks 0 DATA, 1 CODE (0 bytes), 2 DATA, 3 CODE, 4 BSS; both
; RELOC32 entries in hunks 0 and 2 refer to hunk 4.

	SECTION	2,DATA
dat1	DC.l	bss1
	SECTION	1,CODE
	SECTION	2,DATA
dat2	DC.l	bss1
	SECTION	1,CODE
	lea	dat1,a0
	rts
	SECTION	3,BSS
bss1	DS.l	1
	END
