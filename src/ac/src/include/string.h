/*
 * string.h - AC standard C header (ac.lib by default, cclib with -cclib).
 */
#ifndef STRING_H
#define STRING_H 1

#include <stddef.h>

#ifdef __CCLIB__
#ifndef PROTO_CCLIB_H
#include <proto/cclib.h>
#endif
#else
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *s, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
void *memchr(const void *s, int c, size_t n);
void *memccpy(void *d, const void *s, int c, size_t n);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
char *strcat(char *d, const char *s);
char *strncat(char *d, const char *s, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
int strcoll(const char *a, const char *b);
size_t strxfrm(char *d, const char *s, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
size_t strcspn(const char *s, const char *reject);
size_t strspn(const char *s, const char *accept);
char *strpbrk(const char *s, const char *accept);
char *strstr(const char *s, const char *find);
char *strtok(char *s, const char *delim);
char *strtok_r(char *s, const char *delim, char **save);
size_t strlen(const char *s);
size_t strnlen(const char *s, size_t n);
char *strerror(int err);
char *strdup(const char *s);
char *strndup(const char *s, size_t n);
char *stpcpy(char *d, const char *s);
size_t strlcpy(char *d, const char *s, size_t n);
size_t strlcat(char *d, const char *s, size_t n);

#if defined(__AC__) && !defined(AC_NO_BUILTINS)
void *__builtin_memcpy(void *d, const void *s, size_t n);
void *__builtin_memset(void *s, int c, size_t n);
#define memcpy(d, s, n)     __builtin_memcpy((d), (s), (n))
#define memset(s, c, n)     __builtin_memset((s), (c), (n))
#endif
#endif /* __CCLIB__ */

#endif /* STRING_H */
