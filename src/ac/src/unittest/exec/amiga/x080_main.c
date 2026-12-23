/* x080_main.c - prints the result of x080_test.s on a 68080. */
#include <stdio.h>

extern long x080_run(void);

static const char *const names[16] = {
    "addiw.l reg", "addiw.l $8001", "addiw.l mem", "cmpiw.l eq",
    "cmpiw.l ne", "cmpiw.l signed", "moviw.l reg", "moviw.l mem",
    "movs.b (a0)+", "movs.w reg", "movz.b mem", "movz.w d(An)",
    "extub.l", "extuw.l", "dbra.l", "dbra.w"
};

int main(void)
{
    long r = x080_run();
    int i;

    for (i = 0; i < 16; i++)
        printf("%s: %s\n", (r >> i) & 1 ? "FAIL" : "PASS", names[i]);
    printf("%s: 68080 integer extensions, %d checks\n", r ? "FAIL" : "PASS", 16);
    return r ? 10 : 0;
}
