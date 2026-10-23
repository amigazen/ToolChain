/*
 * A parameter used after a later sizeof/arithmetic must still be the
 * parameter.  CSE used to keep argc in D6 and then reuse D6, so the
 * loop bound became NBENCHES and argv[i] walked onto NULL.
 */
int
count_args(argc, argv)
    int             argc;
    char          **argv;
{
    int             i;
    int             n;
    char          **p;

    p = 0;
    n = (int) sizeof(*p);
    n = n + 16;
    (void) n;
    i = 1;
    while (i < argc) {
        if (argv[i] == 0)
            return -1;
        i = i + 1;
    }
    return argc;
}

int
main(argc, argv)
    int             argc;
    char          **argv;
{
    if (count_args(argc, argv) != argc)
        return 1;
    return 0;
}
