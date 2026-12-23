#include <stdio.h>
#include <stdbool.h>
typedef unsigned long long U; typedef long long L; typedef unsigned char B; typedef unsigned short H; typedef signed char C;
struct S{B b;H h;C c;short s;bool f;};
struct S g(U v){struct S s={v>>8,v,v>>16,v>>4,v}; return s;}
void asg(struct S*s,U v){s->b=v;s->h=v>>8;s->c=v;s->s=v>>32;s->f=v;}
int bl(L v){bool b=v; return b;} int nb(L v){return !v;} int tern(L v,int c){B b=c?v:v>>8; return b;}
int sw(L v){H h; h=v*3; return h;} int nar(L*p,int i){short a[4]; a[i]=p[i]; return a[i];} int par(H h,B b){return h*2+b;}
int cl(L v){return par(v>>4,v);} int inl(L v){B b[2]={(B)v,(B)(v>>8)}; return b[0]*256+b[1];} int neg(L v){C c=-v; return c;} int dv(L v){H h=v/3; return h;}
int md(L v){B h=v%10; return h;} int ch(L v){B a;H b; a=b=v; return a+b;}
int main(void){ U v=0x1122334455667788ULL,z=0x0000000100000000ULL; L q[4]={1,-2,0x12345,4}; struct S s=g(v);
printf("a %x %x %x %x %x\n",s.b,s.h,s.c&255,s.s&65535,s.f); asg(&s,v); printf("b %x %x %x %x %x\n",s.b,s.h,s.c&255,s.s&65535,s.f);
printf("c %d %d %d %d\n",bl(z),bl(0),nb(z),nb(0)); printf("d %x %x %x\n",tern(v,1),tern(v,0),sw(v)); printf("e %d %d %d\n",nar(q,1),nar(q,2),cl(v)); printf("f %d %d %d %d %d\n",inl(v),neg(5),dv(1000),md(1237),ch(v)); return 0;}
