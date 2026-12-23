/* a register parameter that is only tested: the flags its entry copy set */
#include <stdio.h>
typedef struct { int x[40]; unsigned char zeroes[128]; unsigned char can_pns[128]; } T;
static inline int pb(T *sce, int w, int g)
{
    return (!g || !sce->zeroes[w*16+g-1] || !sce->can_pns[w*16+g-1]) ? 9 : 5;
}
T a;
int main(void)
{
    int m, g, t = 0;
    for (m = 0; m < 4; m++) for (g = 0; g < 3; g++) {
        a.zeroes[0] = a.zeroes[1] = m & 1; a.can_pns[0] = a.can_pns[1] = m >> 1;
        t += pb(&a, 0, g);
        printf("%d %d %d\n", m, g, pb(&a, 0, g));
    }
    printf("%d\n", t);
    return 0;
}
