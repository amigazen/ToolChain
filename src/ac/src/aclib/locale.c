/*
 * aclib/locale.c - setlocale, localeconv: the "C" locale only.
 */
#include <locale.h>
#include <string.h>
#include <limits.h>

char *setlocale(int category, const char *name)
{
    if (category < LC_ALL || category > LC_TIME)
        return NULL;
    if (name == NULL || name[0] == '\0' || strcmp(name, "C") == 0
        || strcmp(name, "POSIX") == 0)
        return "C";
    return NULL;
}

struct lconv *localeconv(void)
{
    static struct lconv c = {
        ".", "", "", "", "", "", "", "", "", "",
        CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX,
        CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX
    };

    return &c;
}
