*
* 68881/68882 FPU encodings (A68k 4.x: MACHINE 68020 + MACHINE 68881).
*
* Each instruction carries its expected bytes as "; =HEX" (the 6-byte
* external reference is zero until linked).  Checked by hand against the
* MC68881 User's Manual layouts, Musashi's disassembler (hdis -040) and
* gcc's FMOVEM mask order.  Run:  python3 tests/check_listing.py tests/cpu020_fpu.s
*
	MACHINE	68020
	MACHINE	68881
	SECTION	code,CODE
	XREF	_ext
start:
	fmove.d	(a0),fp0               ; =F2105400
	fmove.s	d1,fp2                 ; =F2014500
	fmove.l	#100,fp3               ; =F23C418000000064
	fmove.x	fp1,fp4                ; =F2000600
	fmove.d	fp5,-(sp)              ; =F2277680
	fmove.s	fp6,(a1)+              ; =F2196700
	fmove.l	fp7,d2                 ; =F2026380
	fmove.d	8(a5),fp1              ; =F22D54800008
	fmove.d	_ext,fp1               ; =F239548000000000
	fmove.d	cst(pc),fp2            ; =F23A550000AC
	fadd.d	(a0)+,fp0               ; =F2185422
	fadd.x	fp1,fp0                 ; =F2000422
	fsub.s	#$3f800000,fp1          ; =F23C44A83F800000
	fmul.l	d0,fp2                  ; =F2004123
	fdiv.w	#3,fp3                  ; =F23C51A00003
	fneg.x	fp0                     ; =F200001A
	fneg	fp1,fp2                   ; =F200051A
	fabs.x	fp3                     ; =F2000D98
	fsqrt.d	(a2),fp4               ; =F2125604
	fint.x	fp5                     ; =F2001681
	fintrz.x	fp5,fp6               ; =F2001703
	fcmp.d	(a0),fp0                ; =F2105438
	fcmp.x	fp1,fp2                 ; =F2000538
	ftst.x	fp0                     ; =F200003A
	ftst.s	d3                      ; =F203443A
	fsin.x	fp0                     ; =F200000E
	fetox.x	fp1,fp2                ; =F2000510
	fsadd.x	fp1,fp0                ; =F2000462
	fdmul.d	(a0),fp1               ; =F21054E7
	fsmove.d	(a0),fp7              ; =F21057C0
	fmove.l	fpcr,d0                ; =F200B000
	fmove.l	d1,fpcr                ; =F2019000
	fmove.l	fpsr,(a0)              ; =F210A800
	fmove.l	#0,fpsr                ; =F23C880000000000
	fmovem.x	fp2-fp7,-(sp)         ; =F227E0FC
	fmovem.x	(sp)+,fp2-fp7         ; =F21FD03F
	fmovem.x	fp0/fp3,(a0)          ; =F210F090
	fmovem.x	fp4,-(a7)             ; =F227E010
	fmovem.l	fpcr/fpsr,-(sp)       ; =F227B800
	fmovem.l	(sp)+,fpcr/fpsr       ; =F21F9800
	fbeq	start                     ; =F281FF48
	fbne.w	start                   ; =F28EFF44
	fbgt.l	start                   ; =F2D2FFFFFF40
	fbngt	fwd                      ; =F29D0016
	fbolt	fwd                      ; =F2840012
	fbra	fwd                       ; =F28F000E
	fseq	d0                        ; =F2400001
	fsnge	(a0)                     ; =F250001C
	fnop                           ; =F2800000
fwd:	rts                        ; =4E75
cst:	dc.l	$3ff00000,0
	END
