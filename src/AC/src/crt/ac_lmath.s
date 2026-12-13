*
* crt/ac_lmath.s - 32-bit integer mul/div/mod for A68k + Blink
*
* 68000 divu/divs are 32/16 and overflow (guru) when the quotient does
* not fit in 16 bits.  C long divide must go through these helpers.
* Stack convention matches GenCode call_library: push divisor, push
* dividend, jsr, pop result, addq #4,A7.
*
* From ac.lib LibSrc/SysIO/lib.asm (PDC).  Assemble: A68k -ocrt/ac_lmath.o
*

	SECTION	1,CODE

*****************************************************************************
* How to to long multiplication with a sixteen bit multiply:
* - Handle special cases
*   - Guaranteed < 32 bits (two shorts)
*   - Guaranteed overflow (both > 16 bits)
* - Perform as if with sixteen bit "digits":
*                      u1         l1                    H(X) = High word of X
*                    x u2         l2                     L(X) = Low word of X
*              ---------------------
*              L(l2 * u1) L(l2 * l1)
*              H(l2 * l1)                       (carry the 2^16's place)
*              L(u2 * l1)
*   H(u2 * l1)                                  (carry the 2^32's place)
*   --------------------------------
*   If the third column is greater than zero, or the total of the second column
*   is greater than 2^16, then there is an overflow condition.
*****************************************************************************
*
*       .lmuls .lmulu   32-bit multiply, stack arguments
*
*       4(A7) = a, 8(A7) = b on entry; the low 32 bits of a*b replace a.
*       Every register is preserved (GenCode uses these when D0/D1 hold
*       live values).  The work is .rmulu's, fast paths included.
*
*****************************************************************************
               XDEF    .lmuls
               XDEF    .lmulu
.lmuls:
.lmulu:
               movem.l D0-D1,-(A7)
               movem.l 12(A7),D0-D1    ; a, b
               bsr     .rmulu
               move.l  D0,12(A7)
               movem.l (A7)+,D0-D1
               rts

******************************************************************************
*
*       .ldivs .ldivu .lmods .lmodu   32-bit divide and remainder
*
*       Stack on entry (after link A6):  8(A6) = dividend, 12(A6) = divisor.
*       The result replaces the dividend at 8(A6).  Every register is
*       preserved.  C99 rules: quotients truncate toward zero and the
*       remainder takes the sign of the dividend.  A zero divisor traps
*       (divu), as the 68000 does.
*
*       All four share one unsigned core:
*         divisor < 65536:  two 32/16 divu steps (quotient digit by digit)
*         divisor >= 65536: the quotient fits in 16 bits, so 16 steps of
*                           shift-and-subtract finish it
*
******************************************************************************

               XDEF    .ldivu
               XDEF    .lmodu
               XDEF    .ldivs
               XDEF    .lmods
.ldivu:
               movem.l D0-D1,-(A7)
               movem.l 12(A7),D0-D1    ; dividend, divisor
               bsr     .rdivu
               bra.s   LSdone
.lmodu:
               movem.l D0-D1,-(A7)
               movem.l 12(A7),D0-D1
               bsr     .rmodu
               bra.s   LSdone
.ldivs:
               movem.l D0-D1,-(A7)
               movem.l 12(A7),D0-D1
               bsr     .rdivs
               bra.s   LSdone
.lmods:
               movem.l D0-D1,-(A7)
               movem.l 12(A7),D0-D1
               bsr     .rmods
LSdone:
               move.l  D0,12(A7)
               movem.l (A7)+,D0-D1
               rts

*****************************************************************************
* Register entry points (GenCode gen_lmath_helper): D0 op D1 -> D0.
* Only D0/D1 change; no frame, no stack arguments.  The low 32 bits of a
* product are the same signed or unsigned, so .rmuls is .rmulu.
*****************************************************************************

               XDEF    .rdivu
.rdivu:
               move.l  D2,-(A7)
               move.l  D1,D2
               swap    D2
               tst.w   D2
               bne.s   LRdu1           ; divisor >= 65536
               move.l  D0,D2
               divu    D1,D2
               bvs.s   LRdu1           ; quotient > 65535
               moveq   #0,D0
               move.w  D2,D0
               move.l  (A7)+,D2
               rts
LRdu1:
               move.l  (A7)+,D2
               movem.l D2-D3,-(A7)
               bsr     LQcore
               movem.l (A7)+,D2-D3
               rts

               XDEF    .rmodu
.rmodu:
               move.l  D2,-(A7)
               move.l  D1,D2
               swap    D2
               tst.w   D2
               bne.s   LRmu1
               move.l  D0,D2
               divu    D1,D2
               bvs.s   LRmu1
               swap    D2              ; remainder
               moveq   #0,D0
               move.w  D2,D0
               move.l  (A7)+,D2
               rts
LRmu1:
               move.l  (A7)+,D2
               movem.l D2-D3,-(A7)
               bsr     LQcore
               move.l  D1,D0
               movem.l (A7)+,D2-D3
               rts

               XDEF    .rdivs
.rdivs:
               move.l  D2,-(A7)
               move.w  D1,D2
               ext.l   D2
               cmp.l   D1,D2
               bne.s   LRds0           ; divisor outside -32768..32767
               move.l  D0,D2
               divs    D1,D2
               bvs.s   LRds0           ; quotient outside 16 bits
               move.w  D2,D0
               ext.l   D0
               move.l  (A7)+,D2
               rts
LRds0:
               move.l  (A7)+,D2
               movem.l D2-D4,-(A7)
               move.l  D0,D4
               eor.l   D1,D4           ; D4 < 0: quotient is negative
               tst.l   D0
               bpl.s   LRds1
               neg.l   D0
LRds1:
               tst.l   D1
               bpl.s   LRds2
               neg.l   D1
LRds2:
               bsr     LQcore
               tst.l   D4
               bpl.s   LRds3
               neg.l   D0
LRds3:
               movem.l (A7)+,D2-D4
               rts

               XDEF    .rmods
.rmods:
               move.l  D2,-(A7)
               move.w  D1,D2
               ext.l   D2
               cmp.l   D1,D2
               bne.s   LRms0
               move.l  D0,D2
               divs    D1,D2
               bvs.s   LRms0
               swap    D2              ; remainder, sign of the dividend
               move.w  D2,D0
               ext.l   D0
               move.l  (A7)+,D2
               rts
LRms0:
               move.l  (A7)+,D2
               movem.l D2-D4,-(A7)
               move.l  D0,D4           ; D4 < 0: remainder is negative
               bpl.s   LRms1
               neg.l   D0
LRms1:
               tst.l   D1
               bpl.s   LRms2
               neg.l   D1
LRms2:
               bsr     LQcore
               move.l  D1,D0
               tst.l   D4
               bpl.s   LRms3
               neg.l   D0
LRms3:
               movem.l (A7)+,D2-D4
               rts

               XDEF    .rmuls
               XDEF    .rmulu
.rmuls:
.rmulu:
               move.l  D2,-(A7)
               move.w  D0,D2
               ext.l   D2
               cmp.l   D0,D2
               bne.s   LRm0            ; a outside -32768..32767
               move.w  D1,D2
               ext.l   D2
               cmp.l   D1,D2
               bne.s   LRm0
               muls    D1,D0           ; exact, so right signed or not
               move.l  (A7)+,D2
               rts
LRm0:
               move.l  D0,D2
               swap    D2              ; a.hi
               tst.w   D2
               bne.s   LRm1
               move.l  D1,D2
               swap    D2              ; b.hi
               tst.w   D2
               bne.s   LRm2
               mulu    D1,D0           ; both fit 16 bits
               move.l  (A7)+,D2
               rts
LRm1:
               mulu    D1,D2           ; a.hi * b.lo
               move.l  D3,-(A7)
               move.l  D1,D3
               swap    D3
               mulu    D0,D3           ; b.hi * a.lo
               add.w   D3,D2
               move.l  (A7)+,D3
               swap    D2
               clr.w   D2
               mulu    D1,D0           ; a.lo * b.lo
               add.l   D2,D0
               move.l  (A7)+,D2
               rts
LRm2:
               mulu    D0,D2           ; b.hi * a.lo  (a.hi is 0)
               swap    D2
               clr.w   D2
               mulu    D1,D0
               add.l   D2,D0
               move.l  (A7)+,D2
               rts

* Unsigned core.  In: D0 = N, D1 = D.  Out: D0 = N / D, D1 = N % D.
* Uses D2, D3.  (-2^31 arrives as $80000000, which is right unsigned.)
LQcore:
               move.l  D1,D2
               swap    D2
               tst.w   D2
               bne.s   LQbig           ; divisor >= 65536
               move.l  D0,D2
               clr.w   D2
               swap    D2              ; 0 : N.hi
               divu    D1,D2           ; r1 : q1
               move.w  D2,D3           ; q1
               move.w  D0,D2           ; r1 : N.lo  (r1 < D: no overflow)
               divu    D1,D2           ; r : q0
               swap    D3
               move.w  D2,D3           ; q1 : q0
               move.l  D3,D0
               clr.w   D2
               swap    D2
               move.l  D2,D1           ; r
               rts
LQbig:
               move.l  D0,D3
               clr.w   D3
               swap    D3              ; R = N >> 16 (< D)
               swap    D0
               clr.w   D0              ; N.lo waits in the high word
               moveq   #15,D2
LQloop:
               add.l   D0,D0           ; R:Q <<= 1
               addx.l  D3,D3
               bcs.s   LQsub           ; R overflowed 32 bits: R > D
               cmp.l   D1,D3
               bcs.s   LQnext          ; R < D
LQsub:
               sub.l   D1,D3
               addq.w  #1,D0
LQnext:
               dbra    D2,LQloop
               move.l  D3,D1           ; D0 = Q (high word shifted out)
               rts

               END
