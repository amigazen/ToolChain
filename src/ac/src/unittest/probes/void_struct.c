/* a struct or union may be cast to void, and is still evaluated */
#include <stdio.h>
struct S { int a, b; };
static int calls;
struct S g(void) { struct S r; r.a = 1; r.b = 2; calls++; return r; }
int main(void) { struct S s; struct S *p = &s; s.a = 0; (void) s; (void) *p; (void) g(); (void) (s = g()); printf("%d %d\n", calls, s.b); return 0; }
