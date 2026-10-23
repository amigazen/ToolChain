/*
 * Exercise SAS/C parameters=register / both against keywords.
 * Compiled three ways from unittest/Makefile check-regargs.
 */

int
add(int a, int b)
{
    return a + b;
}

__stdargs int
sub(int a, int b)
{
    return a - b;
}

__regargs int
mul(int a, int b)
{
    return a * b;
}

int
more(int a, int b, int c)
{
    return a + b + c;
}

int
main(int argc, char **argv)
{
    int             x;

    x = add(1, 2);
    x += sub(5, 3);
    x += mul(3, 4);
    x += more(1, 2, 3);
    return x + argc;
}
