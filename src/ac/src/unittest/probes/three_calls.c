#include <stdio.h>
double f(double a){return a+1;} double x(double a){return f(a)+f(a*2)+f(a*3);} double y(double a){return f(a)*(f(a*2)-f(a*3)*f(4));} int main(void){printf("%g %g\n",x(1),y(1));return 0;}
