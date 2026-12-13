/*
 * test_c89_pp_unsigned.c - #if arithmetic follows C's unsigned rules
 * (compile-only).  A constant too big for long, or with a u suffix, is
 * unsigned long, and so is an operation with an unsigned operand.  With
 * signed-only 32-bit evaluation (the Amiga AC) 0xffff0000 was negative and
 * Mbed TLS's "#if PSA_CRYPTO_MAX_STORAGE_SIZE > 0xffff0000" fired #error.
 */
#if 0xffff0000 > 0
int ok1;
#else
#error "hex big should be unsigned, positive"
#endif
#if (32768 * 2) > 0xffff0000
#error "small > big unsigned"
#endif
#if -1 < 0
int ok2;
#else
#error "signed -1 < 0"
#endif
#if -1 > 0u
int ok3;
#else
#error "-1 > 0u (unsigned compare)"
#endif
#if 4294967295 != 0xffffffff
#error "decimal big unsigned"
#endif
#if (0xffffffff >> 31) != 1
#error "unsigned shift"
#endif
#if (-8 >> 1) != -4
#error "signed shift"
#endif
#if (0xfffffff0 / 16) != 0x0fffffff
#error "unsigned div"
#endif
#if (-7 / 2) != -3 || (-7 % 2) != -1
#error "signed div"
#endif
#if (1 ? -1 : 0u) < 0
#error "?: arms convert to unsigned"
#endif
#if ~0 != -1 || ~0u != 0xffffffff
#error "complement"
#endif
#if 0 || 0L || 0UL || 00
#error "zero forms"
#endif
#if 010 != 8 || 0x10 != 16 || 10u != 10
#error "bases"
#endif
#define BITS 8192
#define BYTES(b) (((b) + 7u) / 8u)
#if BYTES(BITS) > 0xffff0000
#error "mbedtls storage"
#endif
int done;
