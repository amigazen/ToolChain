*
* crt/ac_string.s - block move and string helpers that AC calls in place of
* memcpy, memmove, memset, memcmp, strcpy, strcmp and strlen when it cannot expand
* the call inline (Builtins.c try_expand_memop).  They are part of
* crt/ac_ieee.lib, which every AC program links, so the call does not go
* through cclib.library: the library call costs an LVO jump and its
* argument checks (TypeOfMem) on every copy.
*
* C calling convention: arguments on the stack, result in D0.  Only D0, D1,
* A0 and A1 change, as for AC's other helpers.  68000-safe: words and longs
* are moved only between even addresses, unless exec says the processor is a
* 68020 or later.
*
* Assemble: A68k -ocrt/ac_string.o crt/ac_string.s
*

	SECTION	1,CODE

*****************************************************************************
* void *__ac_memcpy(void *dst, const void *src, size_t n)
*****************************************************************************
	XDEF	___ac_memcpy
___ac_memcpy:
	move.l	4(A7),A0
	move.l	8(A7),A1
	move.l	12(A7),D0
	bsr	acm_fwd
	move.l	4(A7),D0
	rts

*****************************************************************************
* void *__ac_memmove(void *dst, const void *src, size_t n)
* Forward unless dst lies inside [src, src+n); then backward from the end.
*****************************************************************************
	XDEF	___ac_memmove
___ac_memmove:
	move.l	4(A7),A0
	move.l	8(A7),A1
	move.l	12(A7),D0
	cmp.l	A1,A0
	bls.s	acmm_fwd		; dst <= src: forward is safe
	move.l	A1,D1
	add.l	D0,D1
	cmp.l	D1,A0
	bcc.s	acmm_fwd		; dst >= src+n: no overlap
	add.l	D0,A0
	add.l	D0,A1
	bsr	acm_bwd
	move.l	4(A7),D0
	rts
acmm_fwd:
	bsr	acm_fwd
	move.l	4(A7),D0
	rts

*
* acm_fwd: copy D0 bytes from (A1)+ to (A0)+.  Changes D0/D1/A0/A1.
*
acm_fwd:
	moveq	#16,D1
	cmp.l	D1,D0
	bcs.s	acf_bytes		; short: bytes (also covers n == 0)
	move.w	A0,D1
	btst	#0,D1
	beq.s	acf_deven
	move.w	A1,D1
	btst	#0,D1
	beq.w	acf_odd			; parities differ
	move.b	(A1)+,(A0)+		; both odd: one byte makes both even
	subq.l	#1,D0
	bra.s	acf_even
acf_deven:
	move.w	A1,D1
	btst	#0,D1
	bne.w	acf_odd
acf_even:
	move.l	D0,D1
	lsr.l	#5,D1			; 32-byte blocks
	beq.s	acf_tail
	subq.l	#1,D1
acf_blk:
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	dbra	D1,acf_blk
	clr.w	D1
	subq.l	#1,D1
	bcc.s	acf_blk
acf_tail:
	btst	#4,D0
	beq.s	acf_t8
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
acf_t8:
	btst	#3,D0
	beq.s	acf_t4
	move.l	(A1)+,(A0)+
	move.l	(A1)+,(A0)+
acf_t4:
	btst	#2,D0
	beq.s	acf_t2
	move.l	(A1)+,(A0)+
acf_t2:
	btst	#1,D0
	beq.s	acf_t1
	move.w	(A1)+,(A0)+
acf_t1:
	btst	#0,D0
	beq.s	acf_done
	move.b	(A1)+,(A0)+
acf_done:
	rts
acf_bytes:
	subq.l	#1,D0
	bcs.s	acf_done		; n == 0
acf_bl:
	move.b	(A1)+,(A0)+
	dbra	D0,acf_bl
	clr.w	D0
	subq.l	#1,D0
	bcc.s	acf_bl
	rts

*
* One address is odd: longs on a 68020 or later, which reads them anywhere
* (written to even addresses), else bytes, 16 at a time.
*
acf_odd:
	move.l	A1,-(A7)
	move.l	4.W,A1
	btst	#1,297(A1)		; AttnFlags: AFB_68020
	movea.l	(A7)+,A1		; keeps the flags
	beq.s	acf_ub
	move.w	A0,D1
	btst	#0,D1
	beq.s	acf_even
	move.b	(A1)+,(A0)+
	subq.l	#1,D0
	bra.w	acf_even
acf_ub:
	move.l	D0,D1
	lsr.l	#4,D1
	subq.l	#1,D1
acf_ubl:
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	move.b	(A1)+,(A0)+
	dbra	D1,acf_ubl
	clr.w	D1
	subq.l	#1,D1
	bcc.s	acf_ubl
	moveq	#15,D1
	and.l	D1,D0
	bra.w	acf_bytes

*
* acm_bwd: copy D0 bytes from -(A1) to -(A0) (A0/A1 point past the ends).
*
acm_bwd:
	moveq	#16,D1
	cmp.l	D1,D0
	bcs.s	acb_bytes
	move.w	A0,D1
	btst	#0,D1
	beq.s	acb_deven
	move.w	A1,D1
	btst	#0,D1
	beq.w	acb_odd
	move.b	-(A1),-(A0)
	subq.l	#1,D0
	bra.w	acb_even
acb_deven:
	move.w	A1,D1
	btst	#0,D1
	bne.w	acb_odd
acb_even:
	move.l	D0,D1
	lsr.l	#5,D1
	beq.s	acb_tail
	subq.l	#1,D1
acb_blk:
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	dbra	D1,acb_blk
	clr.w	D1
	subq.l	#1,D1
	bcc.s	acb_blk
acb_tail:
	btst	#4,D0
	beq.s	acb_t8
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
acb_t8:
	btst	#3,D0
	beq.s	acb_t4
	move.l	-(A1),-(A0)
	move.l	-(A1),-(A0)
acb_t4:
	btst	#2,D0
	beq.s	acb_t2
	move.l	-(A1),-(A0)
acb_t2:
	btst	#1,D0
	beq.s	acb_t1
	move.w	-(A1),-(A0)
acb_t1:
	btst	#0,D0
	beq.s	acb_done
	move.b	-(A1),-(A0)
acb_done:
	rts
acb_bytes:
	subq.l	#1,D0
	bcs.s	acb_done
acb_bl:
	move.b	-(A1),-(A0)
	dbra	D0,acb_bl
	clr.w	D0
	subq.l	#1,D0
	bcc.s	acb_bl
	rts

*
* One address is odd: longs on a 68020 or later, which reads them anywhere
* (written to even addresses), else bytes, 16 at a time.
*
acb_odd:
	move.l	A1,-(A7)
	move.l	4.W,A1
	btst	#1,297(A1)		; AttnFlags: AFB_68020
	movea.l	(A7)+,A1		; keeps the flags
	beq.s	acb_ub
	move.w	A0,D1
	btst	#0,D1
	beq.s	acb_even
	move.b	-(A1),-(A0)
	subq.l	#1,D0
	bra.w	acb_even
acb_ub:
	move.l	D0,D1
	lsr.l	#4,D1
	subq.l	#1,D1
acb_ubl:
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	move.b	-(A1),-(A0)
	dbra	D1,acb_ubl
	clr.w	D1
	subq.l	#1,D1
	bcc.s	acb_ubl
	moveq	#15,D1
	and.l	D1,D0
	bra.w	acb_bytes

*****************************************************************************
* void *__ac_memset(void *dst, int c, size_t n)
*****************************************************************************
	XDEF	___ac_memset
___ac_memset:
	move.l	4(A7),A0
	moveq	#0,D1
	move.b	11(A7),D1		; the low byte of c
	move.l	D1,D0
	lsl.w	#8,D0
	or.w	D0,D1			; ..cc
	move.w	D1,D0
	swap	D1
	move.w	D0,D1			; cccc
	move.l	12(A7),D0
	cmp.l	#16,D0
	bcs.s	acs_bytes		; short: bytes (also covers n == 0)
	exg	D0,A0
	btst	#0,D0
	exg	D0,A0
	beq.s	acs_even
	move.b	D1,(A0)+		; odd start: one byte
	subq.l	#1,D0
acs_even:
	move.l	D0,A1			; keep n for the tail
	lsr.l	#5,D0
	beq.s	acs_tail
	subq.l	#1,D0
acs_blk:
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	dbra	D0,acs_blk
	clr.w	D0
	subq.l	#1,D0
	bcc.s	acs_blk
acs_tail:
	move.l	A1,D0
	btst	#4,D0
	beq.s	acs_t8
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
	move.l	D1,(A0)+
acs_t8:
	btst	#3,D0
	beq.s	acs_t4
	move.l	D1,(A0)+
	move.l	D1,(A0)+
acs_t4:
	btst	#2,D0
	beq.s	acs_t2
	move.l	D1,(A0)+
acs_t2:
	btst	#1,D0
	beq.s	acs_t1
	move.w	D1,(A0)+
acs_t1:
	btst	#0,D0
	beq.s	acs_done
	move.b	D1,(A0)+
acs_done:
	move.l	4(A7),D0
	rts
acs_bytes:
	subq.l	#1,D0
	bcs.s	acs_done
acs_bl:
	move.b	D1,(A0)+
	dbra	D0,acs_bl
	clr.w	D0
	subq.l	#1,D0
	bcc.s	acs_bl
	bra.s	acs_done

*****************************************************************************
* char *__ac_strcpy(char *dst, const char *src)
*****************************************************************************
	XDEF	___ac_strcpy
___ac_strcpy:
	move.l	4(A7),A0
	move.l	8(A7),A1
	move.l	A0,D0
acp_l:
	move.b	(A1)+,(A0)+
	bne.s	acp_l
	rts

*****************************************************************************
* int __ac_strcmp(const char *a, const char *b)
* The difference of the first differing bytes as unsigned char.
*****************************************************************************
	XDEF	___ac_strcmp
___ac_strcmp:
	move.l	4(A7),A0
	move.l	8(A7),A1
* Both even: compare a longword at a time (legal on the 68000 at even
* addresses).  Equal longwords holding a zero byte end the strings:
* (x - $01010101) & ~x & $80808080 is non-zero exactly then.  On a
* difference, back up and let the byte loop find it.
	move.l	A0,D0
	move.l	A1,D1
	or.b	D1,D0
	btst	#0,D0
	bne.s	acc_l
acc_w:
	move.l	(A0)+,D0
	cmp.l	(A1)+,D0
	bne.s	acc_back
	move.l	D0,D1
	sub.l	#$01010101,D1
	not.l	D0
	and.l	D0,D1
	and.l	#$80808080,D1
	beq.s	acc_w
	moveq	#0,D0
	rts
acc_back:
	subq.l	#4,A0
	subq.l	#4,A1
acc_l:
	move.b	(A0)+,D0
	cmp.b	(A1)+,D0
	bne.s	acc_ne
	tst.b	D0
	bne.s	acc_l
	moveq	#0,D0
	rts
acc_ne:
	and.l	#$FF,D0
	moveq	#0,D1
	move.b	-(A1),D1
	sub.l	D1,D0
	rts

*****************************************************************************
* int __ac_memcmp(const void *a, const void *b, size_t n)
* The difference of the first differing bytes as unsigned char, 0 if none.
* Pointers of the same parity: one leading byte if both are odd, then a
* longword at a time (even addresses, so 68000-safe); on a difference back
* up and let the byte loop find it, which also gives the right sign.
*****************************************************************************
	XDEF	___ac_memcmp
___ac_memcmp:
	move.l	4(A7),A0
	move.l	8(A7),A1
	move.l	12(A7),D1
	beq.s	acmc_eq
	move.l	A0,D0
	btst	#0,D0
	beq.s	acmc_ae
	move.l	A1,D0
	btst	#0,D0
	beq.s	acmc_b			; parities differ: bytes
	move.b	(A0)+,D0		; both odd: one byte, then both even
	cmp.b	(A1)+,D0
	bne.s	acmc_ne
	subq.l	#1,D1
	beq.s	acmc_eq
	bra.s	acmc_al
acmc_ae:
	move.l	A1,D0
	btst	#0,D0
	bne.s	acmc_b
acmc_al:
	subq.l	#4,D1			; D1 = bytes left - 4
	bcs.s	acmc_tail
acmc_w:
	move.l	(A0)+,D0
	cmp.l	(A1)+,D0
	bne.s	acmc_back
	subq.l	#4,D1
	bcc.s	acmc_w
acmc_tail:
	addq.l	#4,D1			; 0-3 bytes left
	beq.s	acmc_eq
	bra.s	acmc_b
acmc_back:
	subq.l	#4,A0
	subq.l	#4,A1
	moveq	#4,D1
acmc_b:
	move.b	(A0)+,D0
	cmp.b	(A1)+,D0
	bne.s	acmc_ne
	subq.l	#1,D1
	bne.s	acmc_b
acmc_eq:
	moveq	#0,D0
	rts
acmc_ne:
	and.l	#$FF,D0
	moveq	#0,D1
	move.b	-(A1),D1
	sub.l	D1,D0
	rts

*****************************************************************************
* size_t __ac_strlen(const char *s)
*****************************************************************************
	XDEF	___ac_strlen
___ac_strlen:
	move.l	4(A7),A0
	move.l	A0,D0
acl_l:
	tst.b	(A0)+
	bne.s	acl_l
	sub.l	D0,A0
	move.l	A0,D0
	subq.l	#1,D0
	rts

	END
