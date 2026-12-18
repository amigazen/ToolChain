/*
 * aclib/rand.c - rand, srand (the C standard's example generator).
 */
#include <stdlib.h>

static unsigned long next = 1;

int rand(void)
{
    next = next * 1103515245UL + 12345UL;
    return (int) ((next >> 16) & 32767);
}

void srand(unsigned int seed)
{
    next = seed;
}
