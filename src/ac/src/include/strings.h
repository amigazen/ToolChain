/*
 * strings.h - POSIX/BSD string functions (ac.lib or cclib).
 */
#ifndef STRINGS_H
#define STRINGS_H 1

#include <string.h>

#ifndef __CCLIB__
int strcasecmp(const char *a, const char *b);
int strncasecmp(const char *a, const char *b, size_t n);
int stricmp(const char *a, const char *b);
int strnicmp(const char *a, const char *b, size_t n);
#endif

#endif /* STRINGS_H */
