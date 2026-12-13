* gcc_shim.s - lets scripts/bench_gcc.py run a gcc-built Benchwork load
* file (benchwork-000 / benchwork-020, with its symbols) on m68krun.
*
*   gs_setup(struct bench *) / gs_run(struct bench *) call the struct's
*   setup and run (offsets 8 and 12); gs_run returns the check value, or
*   $dead0000 when run() fails.
*   gs_alloc / gs_zalloc / gs_calloc / gs_free: a bump heap at $400000,
*   jumped to from gcc's bench_alloc, malloc, calloc and free (patched by
*   bench_gcc.py), since there is no AmigaOS to AllocVec from.
* 68000 code, so one object serves both CPUs.
	SECTION	shim,CODE
	XDEF	_gs_setup
	XDEF	_gs_run
	XDEF	_gs_alloc
	XDEF	_gs_zalloc
	XDEF	_gs_free
	XDEF	_gs_calloc
* gs_setup(struct bench *): returns setup() result
_gs_setup:
	move.l	4(a7),a0
	move.l	8(a0),a0
	movem.l	d2-d7/a2-a6,-(a7)
	jsr	(a0)
	movem.l	(a7)+,d2-d7/a2-a6
	rts
* gs_run(struct bench *): returns check value or $dead0000
_gs_run:
	move.l	4(a7),a0
	move.l	12(a0),a0
	movem.l	d2-d7/a2-a6,-(a7)
	clr.l	-(a7)
	pea	(a7)
	jsr	(a0)
	addq.l	#4,a7
	move.l	(a7)+,d1
	tst.b	d0
	bne.s	.ok
	move.l	#$dead0000,d1
.ok	move.l	d1,d0
	movem.l	(a7)+,d2-d7/a2-a6
	rts
* bump allocator: size at 4(a7)
_gs_alloc:
	move.l	4(a7),d0
	addq.l	#7,d0
	and.w	#$fff8,d0
	move.l	heap,a0
	add.l	d0,heap
	move.l	a0,d0
	rts
* zalloc(opaque, items, size)
_gs_zalloc:
	move.l	8(a7),d0
	move.l	12(a7),d1
	bsr	mul32
	move.l	d0,4(a7)
	bra.s	_gs_alloc
_gs_calloc:
	move.l	4(a7),d0
	move.l	8(a7),d1
	bsr	mul32
	addq.l	#7,d0
	and.w	#$fff8,d0
	move.l	heap,a1
	add.l	d0,heap
	move.l	a1,a0
	lsr.l	#2,d0
	bra.s	.c2
.c1	clr.l	(a1)+
.c2	dbra	d0,.c1
	move.l	a0,d0
	rts
_gs_free:
	rts
* d0 = d0 * d1 (low 32 bits), 68000; uses a0
mul32:
	move.l	d2,a0
	move.l	d0,d2
	moveq	#0,d0
.m1	tst.l	d1
	beq.s	.m3
	lsr.l	#1,d1
	bcc.s	.m2
	add.l	d2,d0
.m2	add.l	d2,d2
	bra.s	.m1
.m3	move.l	a0,d2
	rts
	SECTION	shimd,DATA
heap	dc.l	$400000
	END
