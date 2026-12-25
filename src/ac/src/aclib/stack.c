/*
 * aclib/stack.c - the default __stack (no stack of its own: 0).
 *
 * SAS/C: a program that defines "long __stack = N;" gets a stack of at
 * least N bytes; c.s moves to one with StackSwap when the Shell's is
 * smaller.  This module is linked only when the program does not.
 */
#include "aclib.h"

unsigned long __stack = 0;
