*
* crt/ac_lvos.s - stack-callable thunks to cclib.library LVOs
*
* AC emits jsr _fopen etc.  cclib is a shared library (register LVOs).
* These wrappers adapt the C stack face to the LVO register face.
* Offsets match SDK/cclib.library Include_H/inline/cclib.h (V4).
*
* Requires _CCLibBase from crt/ac_crt.c (OpenLibrary before any LVO use).
* Assemble with A68k; link with CRT objects.
*

	SECTION	1,CODE

	XREF	_CCLibBase

*
* void ac_call0(void *fn) - call a void(void) through a pointer.
* AC cannot parse void (*f)(void); use this trampoline instead.
*
	XDEF	_ac_call0
_ac_call0:
	move.l	4(A7),A0
	jsr	(A0)
	rts

*
* task_UserData *GetSTDIO(void)  LVO -36
*
	XDEF	_GetSTDIO
_GetSTDIO:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	_CCLibBase,A6
	jsr	-36(A6)
	move.l	(A7)+,A6
	rts

*
* void ClearSTDIO(void)  LVO -42
*
	XDEF	_ClearSTDIO
_ClearSTDIO:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	_CCLibBase,A6
	jsr	-42(A6)
	move.l	(A7)+,A6
	rts

*
* long SetupSTDIO(stdin_p, stdout_p, stderr_p, errno_p, blocksize_p,
*                 type_p, mathbase, alen, aptr, wbm, exitfunc)
* LVO -66  (a0..a5, d0..d4)
*
* Save A4/A5 (and D2-D4/A2-A3/A6) around the LVO: AC may use A5 as FP.
* movem saves 8 longs (D2-D4 + A2-A6); first arg is therefore at 36(A7),
* not 32 (32 is the return address).  Wrong offsets crash inside cclib.
*
	XDEF	_SetupSTDIO
_SetupSTDIO:
	movem.l	D2-D4/A2-A6,-(A7)
* After 8 longs saved: 0(A7)..31 = regs, 32 = rts, 36 = first C arg
	move.l	36(A7),A0
	move.l	40(A7),A1
	move.l	44(A7),A2
	move.l	48(A7),A3
	move.l	52(A7),A4
	move.l	56(A7),A5
	move.l	60(A7),D0
	move.l	64(A7),D1
	move.l	68(A7),D2
	move.l	72(A7),D3
	move.l	76(A7),D4
	move.l	_CCLibBase,A6
	jsr	-66(A6)
	movem.l	(A7)+,D2-D4/A2-A6
	rts

* FILE *fopen(name, mode)  LVO -144  a0=name a1=mode
	XDEF	_fopen
_fopen:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	_CCLibBase,A6
	jsr	-144(A6)
	move.l	(A7)+,A6
	rts

* int fclose(stream)  LVO -156  a0=stream
	XDEF	_fclose
_fclose:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	_CCLibBase,A6
	jsr	-156(A6)
	move.l	(A7)+,A6
	rts

* int fputc(c, stream)  LVO -204  d0=c a0=stream
	XDEF	_fputc
_fputc:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),D0
	move.l	12(A7),A0
	move.l	_CCLibBase,A6
	jsr	-204(A6)
	move.l	(A7)+,A6
	rts

* size_t fwrite(ptr, size, n, stream)  LVO -252  a0=ptr d0=size d1=n a1=stream
	XDEF	_fwrite
_fwrite:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),D0
	move.l	16(A7),D1
	move.l	20(A7),A1
	move.l	_CCLibBase,A6
	jsr	-252(A6)
	move.l	(A7)+,A6
	rts

* size_t fread(ptr, size, n, stream)  LVO -288  a0=ptr d0=size d1=n a1=stream
	XDEF	_fread
_fread:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),D0
	move.l	16(A7),D1
	move.l	20(A7),A1
	move.l	_CCLibBase,A6
	jsr	-288(A6)
	move.l	(A7)+,A6
	rts

* char *fgets(s, n, stream)  LVO -300  a0=s d0=n a1=stream
	XDEF	_fgets
_fgets:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),D0
	move.l	16(A7),A1
	move.l	_CCLibBase,A6
	jsr	-300(A6)
	move.l	(A7)+,A6
	rts

* int fputs(s, stream)  LVO -306  a0=s a1=stream
	XDEF	_fputs
_fputs:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	_CCLibBase,A6
	jsr	-306(A6)
	move.l	(A7)+,A6
	rts

*
* Tagcall stubs: cclib printf/fprintf smash A2 and A5 (AC CSE parks
* &_bench_dbg / &_stdout in A2; A5 is the frame).  Save the full
* Amiga preserved set D2-D7/A2-A6 (11 longs).  After movem:
* 0..43 = regs, 44 = rts, 48 = arg0, 52 = arg1, 56 = first vararg.
*
* int fprintf(stream, fmt, ...)  tagcall LVO -330  a0=stream a1=fmt a2=&args
	XDEF	_fprintf
_fprintf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	move.l	52(A7),A1
	lea	56(A7),A2
	move.l	_CCLibBase,A6
	jsr	-330(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int sprintf(s, fmt, ...)  tagcall LVO -342  a0=s a1=fmt a2=&args
	XDEF	_sprintf
_sprintf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	move.l	52(A7),A1
	lea	56(A7),A2
	move.l	_CCLibBase,A6
	jsr	-342(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int snprintf(s, n, fmt, ...)  LVO -996 (vsnprintf)  a0=s d0=n a1=fmt a2=&args
	XDEF	_snprintf
_snprintf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	move.l	52(A7),D0
	move.l	56(A7),A1
	lea	60(A7),A2
	move.l	_CCLibBase,A6
	jsr	-996(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int vsnprintf(s, n, fmt, ap)  LVO -996  a0=s d0=n a1=fmt a2=ap
	XDEF	_vsnprintf
_vsnprintf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	move.l	52(A7),D0
	move.l	56(A7),A1
	move.l	60(A7),A2
	move.l	_CCLibBase,A6
	jsr	-996(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int vsprintf(s, fmt, ap)  LVO -750  a0=s a1=fmt a2=ap
	XDEF	_vsprintf
_vsprintf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	move.l	52(A7),A1
	move.l	56(A7),A2
	move.l	_CCLibBase,A6
	jsr	-750(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int vfprintf(fp, fmt, ap)  LVO -744  a0=fp a1=fmt a2=ap
	XDEF	_vfprintf
_vfprintf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	move.l	52(A7),A1
	move.l	56(A7),A2
	move.l	_CCLibBase,A6
	jsr	-744(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int vprintf(fmt, ap)  LVO -738  a0=fmt a1=ap
	XDEF	_vprintf
_vprintf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	move.l	52(A7),A1
	move.l	_CCLibBase,A6
	jsr	-738(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int printf(fmt, ...)  tagcall LVO -318  a0=fmt a1=&args
	XDEF	_printf
	XDEF	___builtin_printf
_printf:
___builtin_printf:
	movem.l	D2-D7/A2-A6,-(A7)
	move.l	48(A7),A0
	lea	52(A7),A1
	move.l	_CCLibBase,A6
	jsr	-318(A6)
	movem.l	(A7)+,D2-D7/A2-A6
	rts

* int fseek(stream, offset, whence)  LVO -264  a0=stream d0=offset d1=whence
	XDEF	_fseek
_fseek:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),D0
	move.l	16(A7),D1
	move.l	_CCLibBase,A6
	jsr	-264(A6)
	move.l	(A7)+,A6
	rts

* int fflush(stream)  LVO -276  a0=stream
	XDEF	_fflush
_fflush:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	_CCLibBase,A6
	jsr	-276(A6)
	move.l	(A7)+,A6
	rts

* void *malloc(size)  LVO -384  d0=size
	XDEF	_malloc
_malloc:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),D0
	move.l	_CCLibBase,A6
	jsr	-384(A6)
	move.l	(A7)+,A6
	rts

* void *calloc(nelem, elsize)  LVO -390  d0=nelem d1=elsize
	XDEF	_calloc
_calloc:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),D0
	move.l	12(A7),D1
	move.l	_CCLibBase,A6
	jsr	-390(A6)
	move.l	(A7)+,A6
	rts

* void *realloc(ptr, size)  LVO -396  a0=ptr d0=size
	XDEF	_realloc
_realloc:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),D0
	move.l	_CCLibBase,A6
	jsr	-396(A6)
	move.l	(A7)+,A6
	rts

* void free(ptr)  LVO -402  a0=ptr
	XDEF	_free
_free:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	_CCLibBase,A6
	jsr	-402(A6)
	move.l	(A7)+,A6
	rts

* int atoi(s)  LVO -486  a0=s
	XDEF	_atoi
_atoi:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	_CCLibBase,A6
	jsr	-486(A6)
	move.l	(A7)+,A6
	rts

* void *memcpy(dst, src, n)  LVO -552  a0=dst a1=src d0=n
	XDEF	_memcpy
	XDEF	___builtin_memcpy
_memcpy:
___builtin_memcpy:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	16(A7),D0
	move.l	_CCLibBase,A6
	jsr	-552(A6)
	move.l	(A7)+,A6
	rts

* void *memmove(dst, src, n)  LVO -918 (V4)  a0=dst a1=src d0=n
	XDEF	_memmove
_memmove:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	16(A7),D0
	move.l	_CCLibBase,A6
	jsr	-918(A6)
	move.l	(A7)+,A6
	rts

* int memcmp(b1, b2, n)  LVO -546  a0=b1 a1=b2 d0=n  (A6 saved: callee-saved)
	XDEF	_memcmp
_memcmp:
	move.l	A6,-(A7)
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	16(A7),D0
	move.l	_CCLibBase,A6
	jsr	-546(A6)
	move.l	(A7)+,A6
	rts

* void *memset(b, c, n)  LVO -558  a0=b d0=c d1=n
	XDEF	_memset
	XDEF	___builtin_memset
_memset:
___builtin_memset:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),D0
	move.l	16(A7),D1
	move.l	_CCLibBase,A6
	jsr	-558(A6)
	move.l	(A7)+,A6
	rts

* char *strcat(dst, src)  LVO -594  a0=dst a1=src
	XDEF	_strcat
_strcat:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	_CCLibBase,A6
	jsr	-594(A6)
	move.l	(A7)+,A6
	rts

* char *strchr(s, c)  LVO -600  a0=s d0=c
	XDEF	_strchr
_strchr:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),D0
	move.l	_CCLibBase,A6
	jsr	-600(A6)
	move.l	(A7)+,A6
	rts

* int strcmp(s1, s2)  LVO -606  a0=s1 a1=s2
	XDEF	_strcmp
	XDEF	___builtin_strcmp
_strcmp:
___builtin_strcmp:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	_CCLibBase,A6
	jsr	-606(A6)
	move.l	(A7)+,A6
	rts

* char *strcpy(dst, src)  LVO -612  a0=dst a1=src
	XDEF	_strcpy
	XDEF	___builtin_strcpy
_strcpy:
___builtin_strcpy:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	_CCLibBase,A6
	jsr	-612(A6)
	move.l	(A7)+,A6
	rts

* size_t strlen(s)  LVO -624  a0=s
	XDEF	_strlen
_strlen:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	_CCLibBase,A6
	jsr	-624(A6)
	move.l	(A7)+,A6
	rts

* int strncmp(s1, s2, n)  LVO -642  a0=s1 a1=s2 d0=n
	XDEF	_strncmp
_strncmp:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	16(A7),D0
	move.l	_CCLibBase,A6
	jsr	-642(A6)
	move.l	(A7)+,A6
	rts

* char *strncpy(dst, src, n)  LVO -648  a0=dst a1=src d0=n
	XDEF	_strncpy
_strncpy:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	16(A7),D0
	move.l	_CCLibBase,A6
	jsr	-648(A6)
	move.l	(A7)+,A6
	rts

* char *strstr(haystack, needle)  LVO -672  a0=haystack a1=needle
	XDEF	_strstr
_strstr:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	8(A7),A0
	move.l	12(A7),A1
	move.l	_CCLibBase,A6
	jsr	-672(A6)
	move.l	(A7)+,A6
	rts

*
* STRPTR GetArgStr(void)  dos.library LVO -534 (V36+)
*
* SDK amiga.lib here is 1.x-era and has no _GetArgStr stub; provide one.
* Requires _DOSBase already opened (ac_crt_entry).
*
	XREF	_DOSBase
	XDEF	_GetArgStr
_GetArgStr:
	move.l	A6,-(A7)		; A6 is callee-saved
	move.l	_DOSBase,A6
	jsr	-534(A6)
	move.l	(A7)+,A6
	rts

* .cswitch moved to crt/ac_cswitch.s (in ac_ieee.lib) so code that does
* not use cclib, such as a shared library, can link it.

*
* div_t div(int n, int d) / ldiv_t ldiv(long n, long d)   LVO -1086/-1092
* SAS/C struct return: the caller pushes the result pointer last, so it
* is the first stack word, and expects it back in D0.  The LVOs take it
* in A0 (a0,d0,d1).  Hand-written (not cclibstubs/) for the D0 return.
*
	XDEF	_div
_div:
	movem.l	d2-d7/a2-a6,-(a7)
	move.l	48(a7),a0
	move.l	52(a7),d0
	move.l	56(a7),d1
	move.l	_CCLibBase,a6
	jsr	-1086(a6)
	movem.l	(a7)+,d2-d7/a2-a6
	move.l	4(a7),d0
	rts

	XDEF	_ldiv
_ldiv:
	movem.l	d2-d7/a2-a6,-(a7)
	move.l	48(a7),a0
	move.l	52(a7),d0
	move.l	56(a7),d1
	move.l	_CCLibBase,a6
	jsr	-1092(a6)
	movem.l	(a7)+,d2-d7/a2-a6
	move.l	4(a7),d0
	rts

	END
