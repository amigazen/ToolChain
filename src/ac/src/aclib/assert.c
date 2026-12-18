/*
 * aclib/assert.c - the failed assert() message, then abort().
 */
#include <stdio.h>
#include <stdlib.h>

void __ac_assert(const char *expr, const char *file, int line)
{
    fprintf(stderr, "Assertion failed: %s, file %s, line %d\n", expr, file, line);
    abort();
}
