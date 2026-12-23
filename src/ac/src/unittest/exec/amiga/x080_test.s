* x080_test.s - run the Apollo 68080 integer extensions A68k encodes
* (a68k-amiga tests/cpu080_int.s) and check their results on hardware.
* long x080_run(void): returns 0, or bit n set for failing test n.
* Needs core 12870+ (MOVIW, MOVZ); older cores may hang.

        MACHINE 68080
        SECTION x080,CODE
        XDEF    _x080_run
_x080_run:
        movem.l d2-d7/a2,-(a7)
        moveq   #0,d6                   ; failure mask

* 0: addiw.l sign-extends the word: 5 + $FFFE = 3, upper word changes
        move.l  #$00010005,d0
        addiw.l #-2,d0
        cmp.l   #$00010003,d0
        beq.s   ok0
        bset    #0,d6
ok0:
* 1: addiw.l #$8001 adds -32767 as a long
        moveq   #0,d0
        addiw.l #$8001,d0
        cmp.l   #$FFFF8001,d0
        beq.s   ok1
        bset    #1,d6
ok1:
* 2: addiw.l to memory
        lea     buf,a0
        move.l  #$00020000,4(a0)
        addiw.l #-4,4(a0)
        cmp.l   #$0001FFFC,4(a0)
        beq.s   ok2
        bset    #2,d6
ok2:
* 3: cmpiw.l #-1 compares against $FFFFFFFF (equal)
        moveq   #-1,d3
        cmpiw.l #-1,d3
        beq.s   ok3
        bset    #3,d6
ok3:
* 4: cmpiw.l #-1 against $0000FFFF is not equal (a .w compare would be)
        move.l  #$0000FFFF,d3
        cmpiw.l #-1,d3
        bne.s   ok4
        bset    #4,d6
ok4:
* 5: cmpiw.l signed order: 100 > -5
        moveq   #100,d3
        cmpiw.l #-5,d3
        bgt.s   ok5
        bset    #5,d6
ok5:
* 6: moviw.l sign-extends to the whole register
        moveq   #0,d0
        moviw.l #$8123,d0
        cmp.l   #$FFFF8123,d0
        beq.s   ok6
        bset    #6,d6
ok6:
* 7: moviw.l to memory writes a long
        lea     buf,a2
        move.l  #$55555555,(a2)
        moviw.l #1,(a2)
        cmp.l   #1,(a2)
        beq.s   ok7
        bset    #7,d6
ok7:
* 8: movs.b (a0)+,d1 sign-extends a byte to a long, a0 += 1
        lea     bytes,a0
        moveq   #0,d1
        movs.b  (a0)+,d1
        cmp.l   #$FFFFFF80,d1
        bne.s   bad8
        cmpa.l  #bytes+1,a0
        beq.s   ok8
bad8:   bset    #8,d6
ok8:
* 9: movs.w d0,d1 sign-extends a word
        move.l  #$1234FFFE,d0
        movs.w  d0,d1
        cmp.l   #-2,d1
        beq.s   ok9
        bset    #9,d6
ok9:
* 10: movz.b zero-extends a byte
        lea     bytes,a0
        moveq   #-1,d2
        movz.b  (a0),d2
        cmp.l   #$80,d2
        beq.s   ok10
        bset    #10,d6
ok10:
* 11: movz.w d(An) zero-extends a word
        lea     bytes,a1
        moveq   #-1,d7
        movz.w  2(a1),d7
        cmp.l   #$FFFE,d7
        beq.s   ok11
        bset    #11,d6
ok11:
* 12: extub.l
        move.l  #$123456F0,d0
        extub.l d0
        cmp.l   #$F0,d0
        beq.s   ok12
        bset    #12,d6
ok12:
* 13: extuw.l
        move.l  #$1234F0F0,d5
        extuw.l d5
        cmp.l   #$F0F0,d5
        beq.s   ok13
        bset    #13,d6
ok13:
* 14: dbra.l counts the whole register: $10000 -> 65537 passes
        move.l  #$10000,d7
        moveq   #0,d0
loop14: addq.l  #1,d0
        dbra.l  d7,loop14
        cmp.l   #$10001,d0
        bne.s   bad14
        cmp.l   #-1,d7
        beq.s   ok14
bad14:  bset    #14,d6
ok14:
* 15: dbra (word) still counts the low word only: $10000 -> 1 pass
        move.l  #$10000,d7
        moveq   #0,d0
loop15: addq.l  #1,d0
        dbra    d7,loop15
        cmp.l   #1,d0
        bne.s   bad15
        cmp.l   #$1FFFF,d7
        beq.s   ok15
bad15:  bset    #15,d6
ok15:
        move.l  d6,d0
        movem.l (a7)+,d2-d7/a2
        rts

        SECTION x080d,DATA
bytes   dc.b    $80,$7F,$FF,$FE
        SECTION x080b,BSS
buf     ds.l    2
        END
