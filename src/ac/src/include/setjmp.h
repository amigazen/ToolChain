/*
 * setjmp.h - AC standard C header: D2-D7, A2-A7 and the return PC.
 */
#ifndef SETJMP_H
#define SETJMP_H 1

typedef unsigned long jmp_buf[13];

int setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);

#endif /* SETJMP_H */
