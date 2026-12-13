/*
 * inttypes.h - format macros for the stdint.h types (C99 7.8).
 *
 * AC on the Amiga: int is 32 bits, long is 32 bits, long long is 64 bits.
 * int8_t/int16_t print as int after default promotion; int32_t is long.
 */

#ifndef __INTTYPES_H
#define __INTTYPES_H

#include <stdint.h>

#define PRId8       "d"
#define PRId16      "d"
#define PRId32      "ld"
#define PRId64      "lld"
#define PRIi8       "i"
#define PRIi16      "i"
#define PRIi32      "li"
#define PRIi64      "lli"
#define PRIu8       "u"
#define PRIu16      "u"
#define PRIu32      "lu"
#define PRIu64      "llu"
#define PRIo8       "o"
#define PRIo16      "o"
#define PRIo32      "lo"
#define PRIo64      "llo"
#define PRIx8       "x"
#define PRIx16      "x"
#define PRIx32      "lx"
#define PRIx64      "llx"
#define PRIX8       "X"
#define PRIX16      "X"
#define PRIX32      "lX"
#define PRIX64      "llX"

#define PRIdLEAST8  PRId8
#define PRIdLEAST16 PRId16
#define PRIdLEAST32 PRId32
#define PRIdLEAST64 PRId64
#define PRIuLEAST8  PRIu8
#define PRIuLEAST16 PRIu16
#define PRIuLEAST32 PRIu32
#define PRIuLEAST64 PRIu64
#define PRIxLEAST8  PRIx8
#define PRIxLEAST16 PRIx16
#define PRIxLEAST32 PRIx32
#define PRIxLEAST64 PRIx64

#define PRIdMAX     "lld"
#define PRIiMAX     "lli"
#define PRIuMAX     "llu"
#define PRIoMAX     "llo"
#define PRIxMAX     "llx"
#define PRIXMAX     "llX"
#define PRIdPTR     "ld"
#define PRIiPTR     "li"
#define PRIuPTR     "lu"
#define PRIxPTR     "lx"
#define PRIXPTR     "lX"

#define SCNd8       "hhd"
#define SCNd16      "hd"
#define SCNd32      "ld"
#define SCNd64      "lld"
#define SCNi8       "hhi"
#define SCNi16      "hi"
#define SCNi32      "li"
#define SCNi64      "lli"
#define SCNu8       "hhu"
#define SCNu16      "hu"
#define SCNu32      "lu"
#define SCNu64      "llu"
#define SCNx8       "hhx"
#define SCNx16      "hx"
#define SCNx32      "lx"
#define SCNx64      "llx"
#define SCNdMAX     "lld"
#define SCNuMAX     "llu"
#define SCNxMAX     "llx"
#define SCNdPTR     "ld"
#define SCNuPTR     "lu"
#define SCNxPTR     "lx"

typedef struct {
    intmax_t        quot;
    intmax_t        rem;
} imaxdiv_t;

#endif /* __INTTYPES_H */
