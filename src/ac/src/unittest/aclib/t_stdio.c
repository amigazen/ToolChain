/* ac.lib test: files through <stdio.h>. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(void)
{
    FILE *f;
    char line[100], big[5000], *p;
    int c, i, n, x;
    long pos;
    double dv;

    f = fopen("t_stdio.tmp", "w");
    if (f == NULL) { printf("fopen w failed\n"); return 1; }
    for (i = 0; i < 5; i++)
        fprintf(f, "line %d: %s\n", i, "text");
    fputs("last", f);
    printf("ftell %ld\n", ftell(f));
    fclose(f);

    f = fopen("t_stdio.tmp", "r");
    while (fgets(line, sizeof line, f) != NULL)
        printf("got [%s]", line);
    printf("\neof %d err %d\n", feof(f) != 0, ferror(f) != 0);
    rewind(f);
    c = getc(f);
    ungetc(c, f);
    ungetc('Q', f);
    n = getc(f);
    printf("getc %c %c", c, n);
    printf(" %c\n", getc(f));
    fseek(f, -4L, SEEK_END);
    p = fgets(line, sizeof line, f);
    printf("tail [%s] pos %ld\n", p, ftell(f));
    fseek(f, 5L, SEEK_SET);
    fseek(f, 2L, SEEK_CUR);
    pos = ftell(f);
    printf("cur %ld [%c]\n", pos, getc(f));
    fclose(f);

    f = fopen("t_stdio.tmp", "a+");
    fputs("\nappended", f);
    fseek(f, 0L, SEEK_SET);
    n = 0;
    while ((c = getc(f)) != EOF)
        n++;
    printf("a+ size %d\n", n);
    fclose(f);

    for (i = 0; i < (int) sizeof big; i++)
        big[i] = (char) (i * 13 + 1);
    f = fopen("t_stdio.tmp", "wb");
    printf("fwrite %lu\n", (unsigned long) fwrite(big, 1, sizeof big, f));
    fclose(f);
    memset(big, 0, sizeof big);
    f = fopen("t_stdio.tmp", "rb");
    printf("fread %lu\n", (unsigned long) fread(big, 10, 300, f));
    printf("fread %lu\n", (unsigned long) fread(big + 3000, 1, 5000, f));
    for (i = 0, n = 0; i < (int) sizeof big; i++)
        n += big[i] == (char) (i * 13 + 1);
    printf("same %d eof %d\n", n, feof(f) != 0);
    fclose(f);

    f = fopen("t_stdio.tmp", "w+");
    fprintf(f, "12 0x1f 3.25 word rest\n");
    rewind(f);
    p = line;
    n = fscanf(f, "%d %i %lf %s", &x, &c, &dv, p);
    printf("fscanf %d: %d %d %.2f %s\n", n, x, c, dv, p);
    fclose(f);

    printf("rename %d\n", rename("t_stdio.tmp", "t_stdio.tm2"));
    printf("fopen old %d\n", fopen("t_stdio.tmp", "r") == NULL);
    n = remove("t_stdio.tm2");
    printf("remove %d %d\n", n, remove("t_stdio.tm2") != 0);

    f = tmpfile();
    fputs("temporary", f);
    rewind(f);
    printf("tmpfile [%s]\n", fgets(line, sizeof line, f));
    fclose(f);

    setvbuf(stdout, NULL, _IONBF, 0);
    printf("unbuffered %d\n", 1);
    fputs("to stdout\n", stdout);
    putchar('x');
    putchar('\n');
    return 0;
}
