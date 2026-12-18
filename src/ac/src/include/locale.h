/*
 * locale.h - AC standard C header.  ac.lib knows only the "C" locale.
 */
#ifndef LOCALE_H
#define LOCALE_H 1

#include <stddef.h>

#ifndef CCLIB_LCONV_TYPE
#define CCLIB_LCONV_TYPE 1
struct lconv {
    char *decimal_point;
    char *thousands_sep;
    char *grouping;
    char *int_curr_symbol;
    char *currency_symbol;
    char *mon_decimal_point;
    char *mon_thousands_sep;
    char *mon_grouping;
    char *positive_sign;
    char *negative_sign;
    char int_frac_digits;
    char frac_digits;
    char p_cs_precedes;
    char p_sep_by_space;
    char n_cs_precedes;
    char n_sep_by_space;
    char p_sign_posn;
    char n_sign_posn;
};
#endif

#define LC_ALL      0
#define LC_COLLATE  1
#define LC_CTYPE    2
#define LC_MONETARY 3
#define LC_NUMERIC  4
#define LC_TIME     5

#ifdef __CCLIB__
#ifndef PROTO_CCLIB_H
#include <proto/cclib.h>
#endif
#else
char *setlocale(int category, const char *locale);
struct lconv *localeconv(void);
#endif

#endif /* LOCALE_H */
