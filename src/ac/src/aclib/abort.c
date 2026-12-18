/*
 * aclib/abort.c - abort: SIGABRT, then end the program without
 * flushing stdio (C: "abnormal termination").
 */
#include "aclib.h"
#include <stdlib.h>
#include <signal.h>

void abort(void)
{
    raise(SIGABRT);
    _Exit(20);
}
