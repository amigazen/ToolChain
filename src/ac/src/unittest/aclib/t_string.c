/* ac.lib test: <string.h>, <strings.h>, <ctype.h>. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>

static int sgn(int v) { return v < 0 ? -1 : v > 0; }

int main(void)
{
    char a[64], b[64], *p, *save;
    int c, bits;
    static const char text[] = "the quick brown fox jumps";

    strcpy(a, "hello");
    strcat(a, ", world");
    printf("%s %lu\n", a, (unsigned long) strlen(a));
    strncpy(b, "abc", 6);
    printf("%d %d %d\n", b[3], b[4], b[5]);
    strncat(a, "!!!!", 2);
    printf("%s\n", a);
    printf("%d %d %d %d\n", sgn(strcmp("abc", "abd")), sgn(strcmp("b", "a")), sgn(strncmp("abcx", "abcy", 3)), sgn(memcmp("\x80", "\x01", 1)));
    printf("%s %s %s\n", strchr(text, 'q'), strrchr(text, 'o'), strstr(text, "fox"));
    printf("%d %d\n", strchr(text, 'z') == NULL, strstr(text, "cat") == NULL);
    printf("%lu %lu %s\n", (unsigned long) strspn("aabbcd", "ab"), (unsigned long) strcspn("hello world", " "), strpbrk(text, "xyz"));
    strcpy(a, "a,b,,c");
    for (p = strtok(a, ","); p != NULL; p = strtok(NULL, ","))
        printf("<%s>", p);
    printf("\n");
    strcpy(a, "1 2 3");
    for (p = strtok_r(a, " ", &save); p != NULL; p = strtok_r(NULL, " ", &save))
        printf("{%s}", p);
    printf("\n");
    memset(b, 'x', 10);
    b[10] = 0;
    memmove(b + 2, b, 5);
    memcpy(b, "0123", 4);
    printf("%s\n", b);
    p = strdup("duplicate");
    printf("%s %d\n", p, strcasecmp("HeLLo", "hello"));
    free(p);
    printf("%d %d\n", sgn(strncasecmp("ABCD", "abcz", 3)), sgn(strcasecmp("a", "B")));
    printf("%p\n", memchr("abc", 'd', 3));
    bits = 0;
    for (c = -1; c < 128; c++) {
        bits = bits * 31 + (isalpha(c) != 0) + 2 * (isdigit(c) != 0)
             + 4 * (isspace(c) != 0) + 8 * (ispunct(c) != 0)
             + 16 * (iscntrl(c) != 0) + 32 * (isprint(c) != 0)
             + 64 * (isgraph(c) != 0) + 128 * (isxdigit(c) != 0)
             + 256 * (isupper(c) != 0) + 512 * (islower(c) != 0)
             + 1024 * (isalnum(c) != 0);
        bits ^= toupper(c) * 7 + tolower(c);
    }
    printf("ctype %d\n", bits);
    return 0;
}
