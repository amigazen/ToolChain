/*
 * assert.h - AC standard C header.  May be included more than once,
 * with and without NDEBUG.
 */
#undef assert
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
void __ac_assert(const char *expr, const char *file, int line);
#define assert(e) ((e) ? (void)0 : __ac_assert(#e, __FILE__, __LINE__))
#endif

#if !defined(static_assert) && !defined(__cplusplus)
#define static_assert _Static_assert
#endif
