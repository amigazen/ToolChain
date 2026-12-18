/*
 * stddef.h - AC standard C header (C89 to C23).
 *
 * AC's one standard header set serves both runtimes: ac.lib (default)
 * and cclib.library (-cclib, which defines __CCLIB__).  The typedef
 * guards (__SIZE_T, ...) are cclib's, so its headers and these mix.
 */
#ifndef STDDEF_H
#define STDDEF_H 1

#ifndef __SIZE_T
#define __SIZE_T 1
typedef unsigned long size_t;
#endif
#ifndef __PTRDIFF_T
#define __PTRDIFF_T 1
typedef long ptrdiff_t;
#endif
#ifndef __WCHAR_T
#define __WCHAR_T
typedef unsigned int wchar_t;
#endif

/* C11: the type with the strictest alignment (68k: 2, 68020+: 4). */
#ifndef __MAX_ALIGN_T
#define __MAX_ALIGN_T 1
typedef double max_align_t;
#endif

#ifdef __CCLIB__
/* cclib's prototypes (clib/cclib_protos.h) take these from <stddef.h>. */
#ifndef __FPOS_T
#define __FPOS_T 1
typedef long fpos_t;
#endif
#ifndef __WINT_T
#define __WINT_T
typedef int wint_t;
#endif
#ifndef __TIME_T
#define __TIME_T 1
typedef long time_t;
#endif
#ifndef __CLOCK_T
#define __CLOCK_T 1
typedef long clock_t;
#endif
#endif
#ifndef NULL
#define NULL ((void *)0)
#endif
#ifndef offsetof
#define offsetof(type, member) ((size_t)&((type *)0)->member)
#endif

#endif /* STDDEF_H */
