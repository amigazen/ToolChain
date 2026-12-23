*
* aclib/memfast.s - the standard names for the fast block and string
* helpers in crt/ac_string.s (same stack arguments, result in D0).
*
	SECTION	ac_memfast,CODE

	XREF	___ac_memcpy,___ac_memmove,___ac_memset,___ac_memcmp
	XREF	___ac_strcpy,___ac_strcmp,___ac_strlen
	XDEF	_memcpy,_memmove,_memset,_memcmp,_strcpy,_strcmp,_strlen

_memcpy:	jmp	___ac_memcpy
_memmove:	jmp	___ac_memmove
_memset:	jmp	___ac_memset
_memcmp:	jmp	___ac_memcmp
_strcpy:	jmp	___ac_strcpy
_strcmp:	jmp	___ac_strcmp
_strlen:	jmp	___ac_strlen

	END
