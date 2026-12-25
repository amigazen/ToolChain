/* an enum tag declared in a block hides the file-scope one there only */
#include <stdio.h>
enum E { A = 1, B };
int main(void)
{
    int inner;
    {
        enum E { C = 10, D } e = D;
        inner = (int) e;
    }
    {
        enum E x = B;
        printf("%d %d\n", inner, (int) x);
    }
    return 0;
}
