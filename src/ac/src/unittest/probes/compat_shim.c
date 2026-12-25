/* another compiler's shim: macros named __attribute__ and __extension__,
   and the program's own __builtin_ fallbacks (QuickJS amiga_compat.h) */
#include <stdio.h>
#ifdef __AC__     /* the host cc will not take these */
#define __attribute__(x)
#define __attribute(x)
#define __extension__
static int __builtin_clz(unsigned int x)
{
    int n = 0;
    if (!x)
        return 32;
    while (!(x & 0x80000000u)) { x <<= 1; n++; }
    return n;
}
int __builtin_ctz(unsigned int x)
{
    int n = 0;
    if (!x)
        return 32;
    while (!(x & 1)) { x >>= 1; n++; }
    return n;
}
#endif
static int twice(int x) __attribute__((const));
static int twice(int x) { return __extension__ (x * 2); }
int main(void)
{
    /* caf\351 in Latin-1; a UTF-8 dash in a comment: — */
    printf("%d %d %d %d\n", __builtin_clz(1), __builtin_clz(0x80000000u),
           __builtin_ctz(8), twice(21));
    return 0;
}
