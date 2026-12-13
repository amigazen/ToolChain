/* stdbool.h - Boolean type and values (C99 / C23) */

#ifndef __STDBOOL_H
#define __STDBOOL_H

/*
 * AC treats bool, true, and false as built-in keywords (C23-style).
 * #define true/false is accepted (lastid is the macro name after searchkw)
 * so Dhrystone and SAS/C compiler.h compile; after the define, uses expand
 * to 1/0 as those sources expect.
 *
 * C99 programs that only #include <stdbool.h> still see true/false/bool
 * via the keywords.  __bool_true_false_are_defined remains for feature tests.
 */
#define __bool_true_false_are_defined 1

#endif /* __STDBOOL_H */
