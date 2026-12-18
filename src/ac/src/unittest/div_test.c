/*
 * div_test.c - div()/ldiv() return structs; checks the struct-return
 * convention against both runtimes.  cclib.library's div/ldiv take the
 * result pointer first, which is the SAS/C hidden-pointer layout.
 *
 * Build and run (AC: assigned):
 *   AC LINK -o div_ac div_test.c           (ac.lib)
 *   AC LINK CCLIB -o div_cc div_test.c     (cclib.library)
 *   div_ac
 *   div_cc
 * Both print:
 *   div(17,5) = 3 2
 *   div(-17,5) = -3 -2
 *   ldiv(-100,7) = -14 -2
 *   ldiv(2000000000,3) = 666666666 2
 *   ok
 */
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    div_t d1 = div(17, 5);
    div_t d2 = div(-17, 5);
    ldiv_t l1 = ldiv(-100L, 7L);
    ldiv_t l2 = ldiv(2000000000L, 3L);
    int ok;

    printf("div(17,5) = %d %d\n", d1.quot, d1.rem);
    printf("div(-17,5) = %d %d\n", d2.quot, d2.rem);
    printf("ldiv(-100,7) = %ld %ld\n", l1.quot, l1.rem);
    printf("ldiv(2000000000,3) = %ld %ld\n", l2.quot, l2.rem);
    ok = d1.quot == 3 && d1.rem == 2 && d2.quot == -3 && d2.rem == -2
        && l1.quot == -14 && l1.rem == -2
        && l2.quot == 666666666L && l2.rem == 2;
    printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 10;
}
