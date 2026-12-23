#include <stdio.h>
#include <string.h>
int g(const int*p){return *p;} void fr(void*a){void*v; memcpy(&v,a,sizeof(v)); memcpy(a,&(void*){NULL},sizeof(v));}
int f(int x){return g(&(int){x+1});} int f0(void){return g(&(int){0});} int h(int x){int y=(int){x}; return y;} struct P{int a,b;}; int k(int x){struct P*p=&(struct P){x,x+2}; return p->a*10+p->b;}
int main(void){void*q=(void*)&q; fr(&q); printf("%d %d %d %d %d\n",q==NULL,f(4),f0(),h(9),k(3)); return 0;}
