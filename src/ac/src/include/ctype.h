/*
 * ctype.h - AC standard C header.
 *
 * The classification macros index a 257-byte table at (c)+1, so EOF (-1)
 * works; the bits are cclib.library's.  ac.lib's table is __ctype,
 * cclib's (-cclib) is the pointer "type" it sets up at startup.
 */
#ifndef CTYPE_H
#define CTYPE_H 1

#ifdef __CCLIB__
extern char *type;
#define __CTYPE type
#ifndef PROTO_CCLIB_H
#include <proto/cclib.h>
#endif
#else
extern const unsigned char __ctype[];
#define __CTYPE __ctype
int isalnum(int c);
int isalpha(int c);
int isblank(int c);
int iscntrl(int c);
int isdigit(int c);
int isgraph(int c);
int islower(int c);
int isprint(int c);
int ispunct(int c);
int isspace(int c);
int isupper(int c);
int isxdigit(int c);
int tolower(int c);
int toupper(int c);
#endif

#define __CT_UPPER  0x01
#define __CT_LOWER  0x02
#define __CT_DIGIT  0x04
#define __CT_XDIGIT 0x08
#define __CT_SPACE  0x10
#define __CT_CNTRL  0x20
#define __CT_PUNCT  0x40
#define __CT_BLANK  0x80        /* the space character */

#define isalpha(c)  (__CTYPE[(c)+1] & 0x03)
#define isupper(c)  (__CTYPE[(c)+1] & 0x01)
#define islower(c)  (__CTYPE[(c)+1] & 0x02)
#define isdigit(c)  (__CTYPE[(c)+1] & 0x04)
#define isxdigit(c) (__CTYPE[(c)+1] & 0x08)
#define isalnum(c)  (__CTYPE[(c)+1] & 0x07)
#define isspace(c)  (__CTYPE[(c)+1] & 0x10)
#define ispunct(c)  (__CTYPE[(c)+1] & 0x40)
#define iscntrl(c)  (__CTYPE[(c)+1] & 0x20)
#define isprint(c)  (__CTYPE[(c)+1] & 0xc7)
#define isgraph(c)  (__CTYPE[(c)+1] & 0x47)
#define isblank(c)  ((c) == ' ' || (c) == '\t')
#define isascii(c)  (!((c) & ~0x7f))
#define toascii(c)  ((c) & 0x7f)
#define _tolower(c) ((c) | 0x20)
#define _toupper(c) ((c) & 0x5f)

#endif /* CTYPE_H */
