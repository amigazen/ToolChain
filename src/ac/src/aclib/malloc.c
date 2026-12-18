/*
 * aclib/malloc.c - malloc, calloc, realloc, free on an exec memory pool
 * (OS 3.0+), which exit() deletes as a whole.
 *
 * Each block has a 4-byte size word in front of it.  Blocks of 4 KB and
 * more get their own puddle (the pool's threshold), so big buffers go
 * straight back to the system when freed.
 */
#include "aclib.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static void *pool;

static void mem_exit(void)
{
    if (pool != NULL)
        DeletePool(pool);
    pool = NULL;
}

void *malloc(size_t n)
{
    unsigned long  *p;

    if (pool == NULL) {
        pool = CreatePool(0L, 16384L, 4096L);
        if (pool == NULL) {
            errno = ENOMEM;
            return NULL;
        }
        __ac_mem_exit = mem_exit;
    }
    if (n == 0)
        n = 1;
    if (n > 0x7FFFFFF0UL || (p = (unsigned long *) AllocPooled(pool, n + 4)) == NULL) {
        errno = ENOMEM;
        return NULL;
    }
    *p = n;
    return p + 1;
}

void free(void *v)
{
    unsigned long  *p;

    if (v == NULL)
        return;
    p = (unsigned long *) v - 1;
    FreePooled(pool, p, *p + 4);
}

void *calloc(size_t n, size_t size)
{
    void           *p;
    unsigned long   t;

    t = (unsigned long) n * size;
    if (size != 0 && t / size != n) {
        errno = ENOMEM;
        return NULL;
    }
    p = malloc(t);
    if (p != NULL)
        memset(p, 0, t);
    return p;
}

void *realloc(void *v, size_t n)
{
    void           *p;
    unsigned long   old;

    if (v == NULL)
        return malloc(n);
    if (n == 0) {
        free(v);
        return NULL;
    }
    old = ((unsigned long *) v)[-1];
    if (n <= old && n + 64 > old)
        return v;               /* shrinking a little: keep it */
    p = malloc(n);
    if (p != NULL) {
        memcpy(p, v, old < n ? old : n);
        free(v);
    }
    return p;
}
