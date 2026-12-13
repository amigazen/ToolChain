/*
 * host_posix.h - detect a POSIX-capable host when building or running AC.
 *
 * AC_HOST_POSIX is defined for macOS, Linux, and other UNIX hosts where the
 * compiler itself is built with a normal ISO C library.  It is not defined
 * when building the AC executable on AmigaOS with the Amiga toolchain.
 *
 * Target Amiga code generation (680x0 assembler, SAS/C pragmas) is unchanged.
 */

#ifndef AC_HOST_POSIX_H
#define AC_HOST_POSIX_H

#ifndef AC_HOST_POSIX
#if defined(__unix__) || defined(__unix) || defined(_POSIX_VERSION) || defined(_XOPEN_VERSION) || defined(__APPLE__) || defined(__MACH__)
#define AC_HOST_POSIX 1
#endif
#endif

/*
 * Path buffers for infile/outfile/-I names.  Classic Amiga kept these at 40,
 * but an AmigaDOS path runs to 255 characters: at 40, the .lis name of
 * MBEDTLS:tf-psa-crypto/core/psa_crypto.c ran into outfile and the .s was
 * written as "s".  Copies go through set_path() (Cmain.c), which stops on
 * a name too long instead of overrunning.
 */
#ifndef AC_PATHMAX
#ifdef AC_HOST_POSIX
#define AC_PATHMAX 512
#else
#define AC_PATHMAX 256
#endif
#endif

#ifdef AC_HOST_POSIX
void open_stdio(void);
void close_stdio(void);
#endif

#endif /* AC_HOST_POSIX_H */
