#include <stdio.h>
#include <stdbool.h>
struct S{bool f;}; void a(struct S*s,int v){s->f=v;} int b(int v){bool x=v; return x;} bool c(int v){return v;}   void g(struct S*s,int v){s->f=v&256;}
int main(void){struct S s; a(&s,256);printf("%d ",s.f);a(&s,2);printf("%d ",s.f); printf("%d %d ",b(256),c(256));  g(&s,256);printf("%d\n",s.f);return 0;}
