*
* Apollo 68080 integer extensions (A68k 4.x, -c68080 / MACHINE 68080).
*
* Expected bytes follow each line as "; =HEX", checked by hand against
* the bit layouts in AC68080PRM.pdf.  Core requirements (PRM): MOVIW and
* MOVZ 12870+, MOVS loads 12860+; earlier cores may hang on them.
* Run:  python3 tests/check_listing.py tests/cpu080_int.s
*
	MACHINE	68080
	SECTION	code,CODE
top:
	addiw.l	#$8001,d0              ; =06C08001
	addiw.l	#-4,8(a0)              ; =06E8FFFC0008
	cmpiw.l	#100,d3                ; =4E030064
	cmpiw.l	#-1,(a1)+              ; =4E19FFFF
	moviw.l	#$8123,d0              ; =303D8123
	moviw.l	#1,(a2)                ; =34BD0001
	moviw.l	#-2,4(a3)              ; =377DFFFE0004
	movs.b	(a0)+,d1                ; =0E181014
	movs.w	d0,d1                   ; =0E401014
	movz.b	(a0),d2                 ; =0E102016
	movz.w	6(a1),d7                ; =0E6970160006
	movz.w	d3,(a4)                 ; =0E543816
	extub.l	d0                     ; =4BC0
	extuw.l	d5                     ; =4DC5
	dbra.l	d7,top                  ; =51CFFFC5
	dbf	d6,top                     ; =51CEFFC0
	rts                            ; =4E75
* MOVEM lists are not AMMX En-Em ranges in 68080 mode
	movem.l	d2-d7/a2,-(a7)          ; =48E73F20
	movem.l	d0-d3,-(a7)             ; =48E7F000
	movem.l	(a7)+,d2-d7/a2          ; =4CDF04FC
	END
