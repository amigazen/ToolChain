/* a second definition of a complete struct or union tag (a program's own
   struct sockaddr, then the TCP/IP SDK's): SAS/C keeps the first */
#include <stdio.h>
struct sockaddr { unsigned char sa_len, sa_family; char sa_data[14]; };
union val { int l; char c[4]; };
#ifdef __AC__     /* the host cc rejects a redefinition */
struct sockaddr { unsigned char sa_len, sa_family; char sa_data[14]; };
union val { int l; char c[4]; };
#endif
int main(void)
{
    struct sockaddr sa;
    union val v;
    sa.sa_family = 2;
    v.l = 0x01020304;
    printf("%d %d %d %d\n", (int) sizeof sa, sa.sa_family, (int) sizeof v,
           v.c[0] + v.c[3] == 5);
    return 0;
}
