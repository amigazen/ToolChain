* hb_exit.s - exit() and atexit() for scripts/bench_host.py (m68krun)
	SECTION	1,CODE
	XDEF	_atexit
	XDEF	_exit
_atexit:
	moveq	#0,D0
	rts
_exit:
	illegal

* hb_panic - hb_cclib.c's stand-in for cclib's panic (code 20)
	XDEF	_hb_panic
_hb_panic:
	illegal

* .cswitch comes from crt/ac_cswitch.s (mx.IEEE_UNITS).
	END
