*
* crt/ac_cswitch.s - AC switch-table dispatcher, a unit of crt/ac_ieee.lib.
*
* Kept apart from crt/ac_lvos.s (cclib thunks) so that code which does not
* use cclib.library, such as a shared library built with AC, can link it.
* Changes only D1, A0 and A1.
*

	SECTION	1,CODE

*
* .cswitch - AC switch-table dispatcher (was in ac.lib SysIO/lib.asm)
*
* Table after return address:
*   long label, case  (repeated)
*   long 0, default
* Case value in D0.
*
	XDEF	.cswitch
.cswitch:
	move.l	(A7)+,A0
Lac_csw1:
	move.l	(A0)+,A1
	move.l	A1,D1
	beq.s	Lac_csw2
	cmp.l	(A0)+,D0
	bne.s	Lac_csw1
	jmp	(A1)
Lac_csw2:
	move.l	(A0),A0
	jmp	(A0)

	END
