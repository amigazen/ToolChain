/*
 * memcpy must emit the pragma LVO, not jsr ___builtin_memcpy.
 * printf stays jsr _printf (CRT stub saves A2-A6; tagcall 9802 does not).
 */
#pragma libcall CCLibBase memcpy 228 09803
#pragma tagcall CCLibBase printf 13E 9802

void *memcpy(void *dst, const void *src, unsigned long n);
int printf(const char *fmt, ...);

void *
copy_msg(dst, src, n)
    void           *dst;
    const void     *src;
    unsigned long   n;
{
    printf("n=%lu\n", n);
    return memcpy(dst, src, n);
}
