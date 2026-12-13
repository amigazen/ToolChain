*
* crt/ac_llmath.s - 64-bit (long long) mul/div/mod for A68k + Blink
*
* Calling convention (GenCode gen_llhelper, gen_llasop):
*
*       pea     b               ; 8-byte operand, hi longword first
*       pea     a
*       pea     r               ; 8-byte result slot
*       jsr     .llmul          ; or .lldivs .lldivu .llmods .llmodu
*       lea     12(A7),A7
*
* On entry (after link A6):  8(A6)=r  12(A6)=a  16(A6)=b.
* Like crt/ac_lmath.s, every register is preserved: callers keep
* temporaries live across the call.
*
* Division follows C99: the quotient truncates toward zero and the
* remainder takes the sign of the dividend.  Division by zero does not
* trap (68000 divu would); the result is undefined, as in C.
*
* Shifts (GenCode ll_shift) take a 32-bit count instead of b:
*
*       move.l  n,-(A7)         ; count, used mod 64
*       pea     a
*       pea     r
*       jsr     .llshl          ; or .llshr (arithmetic) .llshru (logical)
*       lea     12(A7),A7
*
* 68000 only.  Assemble: A68k -ocrt/ac_llmath.o crt/ac_llmath.s
*

        SECTION 1,CODE

******************************************************************************
*
*       .llmul  64 x 64 -> low 64 bits (same for signed and unsigned)
*
*       a = ahi:alo, b = bhi:blo
*       r = alo*blo (full 64) + ((ahi*blo + alo*bhi) << 32)
*
******************************************************************************
        XDEF    .llmul
.llmul:
        link    A6,#0
        movem.l D0-D5/A0-A1,-(A7)
        move.l  12(A6),A0               ; a
        move.l  16(A6),A1               ; b
        move.l  4(A0),D0                ; alo
        move.l  4(A1),D1                ; blo
        move.l  (A0),D2                 ; ahi
        move.l  (A1),D3                 ; bhi

* Both high longwords zero (a 32x32 product, the bignum inner loop):
* no cross terms.
        moveq   #0,D4
        move.l  D2,D5
        or.l    D3,D5
        beq.s   LLmul_lo

* D4 = low32(ahi * blo)
        move.w  D2,D4
        mulu    D1,D4                   ; ahi.l * blo.l
        move.l  D1,D5
        swap    D5
        mulu    D2,D5                   ; ahi.l * blo.h
        swap    D2
        mulu    D1,D2                   ; ahi.h * blo.l
        add.w   D5,D2
        swap    D2
        clr.w   D2
        add.l   D2,D4

* D4 += low32(bhi * alo)
        move.w  D3,D5
        mulu    D0,D5                   ; bhi.l * alo.l
        add.l   D5,D4
        move.l  D0,D5
        swap    D5
        mulu    D3,D5                   ; bhi.l * alo.h
        swap    D3
        mulu    D0,D3                   ; bhi.h * alo.l
        add.w   D5,D3
        swap    D3
        clr.w   D3
        add.l   D3,D4                   ; D4 = cross term (high longword)

* D1:D2 = alo * blo (full 64-bit product)
LLmul_lo:
        move.w  D0,D2
        mulu    D1,D2                   ; p00 = a0*b0
        move.l  D1,D3
        swap    D3
        move.w  D0,D5
        mulu    D3,D5                   ; p01 = a0*b1
        swap    D0
        mulu    D0,D3                   ; p11 = a1*b1
        mulu    D1,D0                   ; p10 = a1*b0
        moveq   #0,D1
        add.l   D5,D0                   ; mid = p10 + p01 (33 bits)
        addx.l  D1,D1                   ; D1 = carry out of mid
        swap    D1                      ; carry is worth 2^48: << 16
        move.l  D0,D5
        swap    D5
        clr.w   D5                      ; D5 = mid.low16 << 16
        clr.w   D0
        swap    D0                      ; D0 = mid >> 16
        add.l   D0,D1
        add.l   D3,D1                   ; hi = p11 + mid>>16 + carry<<16
        add.l   D5,D2                   ; lo = p00 + mid.low16<<16
        moveq   #0,D0                   ; (moveq leaves X alone)
        addx.l  D0,D1                   ; carry from lo into hi
        add.l   D4,D1                   ; + cross term

        move.l  8(A6),A0
        move.l  D1,(A0)
        move.l  D2,4(A0)
        movem.l (A7)+,D0-D5/A0-A1
        unlk    A6
        rts

******************************************************************************
*
*       .lldivs .lldivu .llmods .llmodu   64 / 64 divide and remainder
*
*       D7 flags:  bit0 signed   bit1 want remainder
*                  bit2 negate quotient   bit3 negate remainder
*
******************************************************************************
        XDEF    .lldivs
.lldivs:
        link    A6,#0
        movem.l D0-D7/A0,-(A7)
        moveq   #1,D7
        bra.s   LLdiv

        XDEF    .lldivu
.lldivu:
        link    A6,#0
        movem.l D0-D7/A0,-(A7)
        moveq   #0,D7
        bra.s   LLdiv

        XDEF    .llmods
.llmods:
        link    A6,#0
        movem.l D0-D7/A0,-(A7)
        moveq   #3,D7
        bra.s   LLdiv

        XDEF    .llmodu
.llmodu:
        link    A6,#0
        movem.l D0-D7/A0,-(A7)
        moveq   #2,D7

LLdiv:
        move.l  12(A6),A0
        movem.l (A0),D0-D1              ; D0:D1 = dividend
        move.l  16(A6),A0
        movem.l (A0),D2-D3              ; D2:D3 = divisor
        btst    #0,D7
        beq.s   LLnosign
        tst.l   D0
        bpl.s   LLapos
        neg.l   D1
        negx.l  D0
        eori.b  #$0C,D7                 ; flips quotient and remainder sign
LLapos:
        tst.l   D2
        bpl.s   LLnosign
        neg.l   D3
        negx.l  D2
        eori.b  #$04,D7                 ; flips quotient sign
LLnosign:
        bsr.s   LLcore                  ; D0:D1 = quotient, D4:D5 = rem
        btst    #1,D7
        beq.s   LLquot
        move.l  D4,D0
        move.l  D5,D1
        btst    #3,D7
        bra.s   LLfix
LLquot:
        btst    #2,D7
LLfix:
        beq.s   LLstore
        neg.l   D1
        negx.l  D0
LLstore:
        move.l  8(A6),A0
        movem.l D0-D1,(A0)
        movem.l (A7)+,D0-D7/A0
        unlk    A6
        rts

* Unsigned core.  In: D0:D1 = N, D2:D3 = D.  Out: D0:D1 = Q, D4:D5 = R.
* Uses D6.
LLcore:
        moveq   #0,D4
        moveq   #0,D5
        tst.l   D2
        bne.s   LLslow
        move.l  D3,D6
        swap    D6
        tst.w   D6
        bne.s   LLslow                  ; divisor >= 65536
        tst.w   D3
        beq.s   LLslow                  ; divisor 0: no divu trap

* Divisor fits in 16 bits: four 32/16 divu steps, one per digit.
* Each partial dividend is (rem << 16) | digit with rem < divisor,
* so no quotient overflows 16 bits.
        move.l  D0,D6
        clr.w   D6
        swap    D6                      ; 0 : n3
        divu    D3,D6
        move.w  D6,D4                   ; q3
        move.w  D0,D6                   ; rem : n2
        divu    D3,D6
        swap    D4
        move.w  D6,D4                   ; D4 = q3:q2
        swap    D1
        move.w  D1,D6                   ; rem : n1
        divu    D3,D6
        move.w  D6,D5                   ; q1
        swap    D1
        move.w  D1,D6                   ; rem : n0
        divu    D3,D6
        swap    D5
        move.w  D6,D5                   ; D5 = q1:q0
        move.l  D4,D0
        move.l  D5,D1                   ; Q
        clr.w   D6
        swap    D6
        moveq   #0,D4
        move.l  D6,D5                   ; R
        rts

* General case: restoring shift-subtract, one quotient bit per step.
LLslow:
        moveq   #63,D6
        tst.l   D0
        bne.s   LLloop
        move.l  D1,D0                   ; high longword zero: the first 32
        moveq   #0,D1                   ; steps only shift, so skip them
        moveq   #31,D6
LLloop:
        add.l   D1,D1                   ; R:Q <<= 1
        addx.l  D0,D0
        addx.l  D5,D5
        addx.l  D4,D4                   ; R < 2^k after k steps: no carry
        sub.l   D3,D5
        subx.l  D2,D4
        bcs.s   LLrestore               ; R < D
        addq.l  #1,D1
        dbra    D6,LLloop
        rts
LLrestore:
        add.l   D3,D5
        addx.l  D2,D4
        dbra    D6,LLloop
        rts

******************************************************************************
*
*       .llshl .llshr .llshru   64-bit shifts by a variable count
*
*       On entry 8(A6)=r  12(A6)=a  16(A6)=count (mod 64).
*       n >= 32: move one longword across and shift it by n - 32.
*       n < 32:  hi:lo shifted with the bits crossing the middle
*                moved by a second shift of 32 - n.
*
******************************************************************************
        XDEF    .llshl
.llshl:
        link    A6,#0
        movem.l D0-D4/A0,-(A7)
        bsr     LLsharg
        cmp.w   #32,D2
        blt.s   LLshl1
        move.l  D1,D0
        moveq   #0,D1
        sub.w   #32,D2
        lsl.l   D2,D0
        bra.s   LLshst
LLshl1:
        tst.w   D2
        beq.s   LLshst
        moveq   #32,D4
        sub.w   D2,D4
        move.l  D1,D3
        lsr.l   D4,D3                   ; bits that cross into hi
        lsl.l   D2,D0
        or.l    D3,D0
        lsl.l   D2,D1
        bra.s   LLshst

        XDEF    .llshr
.llshr:
        link    A6,#0
        movem.l D0-D4/A0,-(A7)
        bsr     LLsharg
        cmp.w   #32,D2
        blt.s   LLshr1
        move.l  D0,D1
        add.l   D0,D0
        subx.l  D0,D0                   ; hi = sign fill
        sub.w   #32,D2
        asr.l   D2,D1
        bra.s   LLshst
LLshr1:
        tst.w   D2
        beq.s   LLshst
        moveq   #32,D4
        sub.w   D2,D4
        move.l  D0,D3
        lsl.l   D4,D3                   ; bits that cross into lo
        asr.l   D2,D0
        lsr.l   D2,D1
        or.l    D3,D1
        bra.s   LLshst

        XDEF    .llshru
.llshru:
        link    A6,#0
        movem.l D0-D4/A0,-(A7)
        bsr     LLsharg
        cmp.w   #32,D2
        blt.s   LLshu1
        move.l  D0,D1
        moveq   #0,D0
        sub.w   #32,D2
        lsr.l   D2,D1
        bra.s   LLshst
LLshu1:
        tst.w   D2
        beq.s   LLshst
        moveq   #32,D4
        sub.w   D2,D4
        move.l  D0,D3
        lsl.l   D4,D3
        lsr.l   D2,D0
        lsr.l   D2,D1
        or.l    D3,D1

LLshst:
        move.l  8(A6),A0
        movem.l D0-D1,(A0)
        movem.l (A7)+,D0-D4/A0
        unlk    A6
        rts

* D0:D1 = a, D2.w = count mod 64.
LLsharg:
        move.l  12(A6),A0
        movem.l (A0),D0-D1
        move.l  16(A6),D2
        and.w   #63,D2
        rts

        END
