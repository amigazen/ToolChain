/*
 * aclib/exit.c - exit, _Exit, atexit, abort.
 */
#include "aclib.h"
#include <stdlib.h>
#include <signal.h>

#define ATEXIT_MAX 32

static void (*atexit_fn[ATEXIT_MAX])(void);
static int atexit_n;

void (*__ac_stdio_exit)(void);
void (*__ac_mem_exit)(void);

int atexit(void (*fn)(void))
{
    if (atexit_n >= ATEXIT_MAX)
        return -1;
    atexit_fn[atexit_n++] = fn;
    return 0;
}

void exit(int rc)
{
    while (atexit_n > 0)
        (*atexit_fn[--atexit_n])();
    if (__ac_stdio_exit != NULL)
        (*__ac_stdio_exit)();
    _Exit(rc);
}

/* No atexit functions and no stdio flush; memory still goes back. */
void _Exit(int rc)
{
    if (__ac_mem_exit != NULL)
        (*__ac_mem_exit)();
    __ac_final(rc);
}
