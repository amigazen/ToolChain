#include <stdio.h>
typedef unsigned long long U; typedef unsigned char B; typedef unsigned short H;
void c_asg(B*p,U v){*p=v;} void c_shr(B*p,U v){*p=v>>8;} void c_cast(B*p,U v){*p=(B)v;} void c_castshr(B*p,U v){*p=(B)(v>>8);}
void h_asg(H*p,U v){*p=v;} void h_shr(H*p,U v){*p=v>>8;} void i_asg(unsigned*p,U v){*p=v;} void i_shr(unsigned*p,U v){*p=v>>8;}
int c_ret(U v){B b=v; return b;} int c_ret2(U v){return (B)(v>>8);} B c_ret3(U v){return v;} int c_or(U v){return (B)v|1;}
int arg(B b){return b;} int c_arg(U v){return arg(v);} int c_and(U v){return v&0xff;} void c_mem(B*p,U*q){*p=*q;}  void c_plus(B*p,U a,U b){*p=a+b;} struct Q {unsigned a:8,b:8;}; void bf(struct Q*s,U v){s->a=v;} void bf_(void){}
int main(void){U v=0x1122334455667788ULL,w=v;B b;H h;unsigned i; struct Q s;
#define T(n,f,x) f; printf("%s %x\n",n,(unsigned)x)
T("c_asg",c_asg(&b,v),b);T("c_shr",c_shr(&b,v),b);T("c_cast",c_cast(&b,v),b);T("c_castshr",c_castshr(&b,v),b);T("h_asg",h_asg(&h,v),h);T("h_shr",h_shr(&h,v),h);T("i_asg",i_asg(&i,v),i);T("i_shr",i_shr(&i,v),i);
T("init",0,c_ret(v));T("ret2",0,c_ret2(v));T("ret3",0,c_ret3(v));T("or",0,c_or(v));T("arg",0,c_arg(v));T("and",0,c_and(v));T("mem",c_mem(&b,&w),b);b=0;T("plus",c_plus(&b,v,1),b);T("bf",bf((void*)&s,v),s.a);return 0;}
