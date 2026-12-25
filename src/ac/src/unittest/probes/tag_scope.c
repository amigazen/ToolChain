/* a struct tag defined in a block hides the file-scope one there only */
#include <stdio.h>
struct S { int a; };
int main(void)
{
    struct S outer;
    int n1 = (int) sizeof outer, n2;
    {
        struct S { char b[10]; } inner;
        inner.b[9] = 7;
        n2 = (int) sizeof inner + inner.b[9];
    }
    outer.a = 5;
    printf("%d %d %d %d\n", n1, n2, (int) sizeof(struct S), outer.a);
    return 0;
}
