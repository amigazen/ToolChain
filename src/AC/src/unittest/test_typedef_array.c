/*
 * A prototype parameter of a typedef'd array must not smash the typedef.
 * After `void takes(Str s)`, a local Str still has to be an array (pea
 * of the frame slot), not an uninitialized pointer (move.l n(A5)).
 */
typedef char Str[8];

void takes(s)
    Str s;
{
    (void)s;
}

void uses(void)
{
    Str local;

    local[0] = 'A';
    local[1] = '\0';
    takes(local);
}
