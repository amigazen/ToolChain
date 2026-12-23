#include <stdio.h>
int f1(int j){j^=(j<<1)^(j<<2)^(j<<3)^(j<<4);return j;}
int f2(int j){j=(j^(j>>8)^99)&255;return j;}
int f3(int j){j^=(j<<1)^(j<<2);return j;}
int f4(int j){j^=(j<<1);return j;}
int f5(int j){return j^((j<<1)^(j<<2)^(j<<3)^(j<<4));}
int f6(int j){return (j<<1)^(j<<2)^(j<<3)^(j<<4);}
int f7(unsigned char*a,unsigned char*l,int i){int j=i?a[255-l[i]]:0;return j;}
int f8(int j){return (j^(j>>8)^99)&255;}
int f9(unsigned char*a,int i){int j=i?a[i]:0; j^=(j<<1)^(j<<2)^(j<<3)^(j<<4); return j;}
int f10(unsigned char*a,int i){int j=a[i]; j^=(j<<1)^(j<<4); return j;}
int f11(int i){int j=i?i&255:0; return j<<4;}
unsigned char a[16]={1,2,0x87,0xf5,200,255},l[16]={250,251,252,253};
int main(void){printf("%x %x %x %x %x %x\n",f1(0xf5),f2(0x1234),f3(0xf5),f4(0xf5),f5(0xf5),f6(0xf5));printf("%x %x %x %x %x %x\n",f7(a,l,1),f7(a,l,0),f8(0xf5a),f9(a,3),f10(a,3),f11(0xf5));return 0;}
