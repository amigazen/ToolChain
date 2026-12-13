/*
 * test_c89_stringize.c - # stringize operator (compile-only).
 *
 * lha_glue STUB_* expands to a whole function.  The second stub must
 * still parse after funcbottom/release_local of the first.
 */
#define STR(x) #x
#define STUB_MSG(x) #x " is not built"
#define STUB_VOID(name) \
    void name(void) { stub_touch(#name " is not built"); }

static char *s = STR(hello);
static char *stub = STUB_MSG(encode_end_dyn);

static void
stub_touch(msg)
    char *msg;
{
    (void) msg;
}

STUB_VOID(encode_start_fix)
STUB_VOID(encode_end_dyn)
STUB_VOID(decode_start_fix)

int
main(void)
{
	/* "hello" is 6 bytes including NUL; touch s/stub so they are not unused.
	 * STR(__VERSION__) must prescan to "4", not the spelling __VERSION__.
	 */
	encode_start_fix();
	encode_end_dyn();
	decode_start_fix();
	return (int) sizeof(STR(ab)) - 3 + (s[0] - 'h') + (stub[0] - 'e')
	    + (STR(__VERSION__)[0] == '4' ? 0 : 1);
}
