* ac_xcall.s - call a test function with its argument longs on the stack,
* with sentinel values in every callee-saved register (d2-d7/a2-a6), and
* report whether they and A7 survived.  C prototype in amiga_exec.h.

        SECTION ac_xcall,CODE
        XDEF    _ac_xcall
_ac_xcall:
        movem.l d2-d7/a2-a6,-(a7)       ; 44 bytes, return address at 44
        move.l  a7,xc_save
        move.l  48(a7),a0               ; fn
        move.l  52(a7),a1               ; args
        move.l  56(a7),d0               ; n
        move.l  60(a7),xc_out
        move.l  d0,d1
        lsl.l   #2,d1
        add.l   d1,a1
        bra.s   xc_next
xc_push:
        move.l  -(a1),-(a7)
xc_next:
        subq.l  #1,d0
        bpl.s   xc_push
        move.l  a7,xc_sp
        move.l  #$D2D2D202,d2
        move.l  #$D3D3D303,d3
        move.l  #$D4D4D404,d4
        move.l  #$D5D5D505,d5
        move.l  #$D6D6D606,d6
        move.l  #$D7D7D707,d7
        move.l  #$A2A2A202,a2
        move.l  #$A3A3A303,a3
        move.l  #$A4A4A404,a4
        move.l  #$A5A5A505,a5
        move.l  #$A6A6A606,a6
        jsr     (a0)
        move.l  xc_out,a0
        move.l  d0,(a0)+
        move.l  d1,(a0)
        moveq   #0,d0
        cmpa.l  xc_sp,a7
        beq.s   xc_spok
        moveq   #2,d0
xc_spok:
        cmp.l   #$D2D2D202,d2
        bne.s   xc_bad
        cmp.l   #$D3D3D303,d3
        bne.s   xc_bad
        cmp.l   #$D4D4D404,d4
        bne.s   xc_bad
        cmp.l   #$D5D5D505,d5
        bne.s   xc_bad
        cmp.l   #$D6D6D606,d6
        bne.s   xc_bad
        cmp.l   #$D7D7D707,d7
        bne.s   xc_bad
        cmpa.l  #$A2A2A202,a2
        bne.s   xc_bad
        cmpa.l  #$A3A3A303,a3
        bne.s   xc_bad
        cmpa.l  #$A4A4A404,a4
        bne.s   xc_bad
        cmpa.l  #$A5A5A505,a5
        bne.s   xc_bad
        cmpa.l  #$A6A6A606,a6
        beq.s   xc_done
xc_bad:
        or.w    #1,d0
xc_done:
        move.l  xc_save,a7
        movem.l (a7)+,d2-d7/a2-a6
        rts

        SECTION ac_xcall_bss,BSS
xc_save ds.l    1
xc_sp   ds.l    1
xc_out  ds.l    1
        END
