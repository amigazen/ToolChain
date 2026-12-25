/*
 * A one-digit libcall mask ("0") means no arguments, result in D0.
 * AC used to drop such a call entirely (quickjs.library's
 * QJS_NewRuntime 1e 0); it must still emit jsr -30(A6).
 */
struct Library;
struct Library *QB;
void *F0(void);
#pragma libcall QB F0 1e 0

long
call_f0(void)
{
    return (long) F0();
}
