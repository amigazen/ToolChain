/* PDC Compiler - A Freely Distributable C Compiler for the Amiga
 *                Based upon prior work by Matthew Brandt and Jeff Lydiatt.
 *
 * PDC Compiler release 3.3 Copyright (C) 1989 Paul Petersen and Lionel Hummel.
 * PDC Software Distribution (C) 1989 Lionel Hummel and Paul Petersen.
 *
 * This code is freely redistributable upon the conditions that this 
 * notice remains intact and that modified versions of this file not be 
 * distributed as part of the PDC Software Distribution without the express
 * consent of the copyright holders.
 *
 *------------------------------------------------------------------
 *
 * $Log:	SearchKW.c,v $
 * Revision 3.33  90/04/05  23:14:07  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:25:43  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * SearchKW.c
 * 
 * Pattern matches C-language keywords and generates tokens.  The lex'er.
 *
 * stype is int (not enum e_sym) so the static table matches Builtins.c's
 * aggregate-init path, which ac-self already compiles.
 * searchkw uses an inline linear scan (no cclib strcmp / safe_ldiv).
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

struct kwblk {
    char           *word;
    int             stype;  /* enum e_sym values */
};

static struct kwblk keywords[] = {
    {"_Alignas", kw_alignas},
    {"_Complex", kw_complex},
    {"__complex__", kw_complex},
    {"_Alignof", kw_alignof},
    {"_Bool", kw_bool},
    {"_Static_assert", kw_static_assert},
    {"__a0", kw_a0},
    {"__a1", kw_a1},
    {"__a2", kw_a2},
    {"__a3", kw_a3},
    {"__a4", kw_a4},
    {"__a5", kw_a5},
    {"__a6", kw_a6},
    {"__aligned", kw_aligned},
    {"__asm", kw_asm},
    {"__chip", kw_chip},
    {"__d0", kw_d0},
    {"__d1", kw_d1},
    {"__d2", kw_d2},
    {"__d3", kw_d3},
    {"__d4", kw_d4},
    {"__d5", kw_d5},
    {"__d6", kw_d6},
    {"__d7", kw_d7},
    {"__far", kw_far},
    {"__fast", kw_fast},
    {"__inline", kw_inline},
    /*
     * GCC spellings that are de facto standard C: the same keywords.
     * __extension__ is dropped in the scanner (GetSym.c).
     */
    {"__inline__", kw_inline},
    {"__typeof", kw_typeof},
    {"__typeof__", kw_typeof},
    {"typeof", kw_typeof},
    {"typeof_unqual", kw_typeof},
    {"__typeof_unqual__", kw_typeof},
    {"__volatile", kw_volatile},
    {"__volatile__", kw_volatile},
    {"__const", kw_const},
    {"__const__", kw_const},
    {"__restrict", kw_restrict},
    {"__restrict__", kw_restrict},
    {"__signed", kw_signed},
    {"__signed__", kw_signed},
    {"__alignof", kw_alignof},
    {"__alignof__", kw_alignof},
    {"_Noreturn", kw_noreturn},
    {"__interrupt", kw_interrupt},
    {"__near", kw_near},
    {"__regargs", kw_regargs},
    {"__saveds", kw_saveds},
    {"__stdargs", kw_stdargs},
    {"alignas", kw_alignas},
    {"alignof", kw_alignof},
    {"and", land},
    {"and_eq", asand},
    {"auto", kw_auto},
    {"bitand", sym_and},
    {"bitor", sym_or},
    {"bool", kw_bool},
    {"break", kw_break},
    {"case", kw_case},
    {"char", kw_char},
    {"compl", sym_compl},
    {"const", kw_const},
    {"continue", kw_continue},
    {"default", kw_default},
    {"defined", kw_defined},
    {"do", kw_do},
    {"double", kw_double},
    {"else", kw_else},
    {"enum", kw_enum},
    {"extern", kw_extern},
    {"false", kw_false},
    {"float", kw_float},
    {"for", kw_for},
    {"goto", kw_goto},
    {"if", kw_if},
    {"inline", kw_inline},
    {"int", kw_int},
    {"int16_t", kw_int16},
    {"int32_t", kw_int32},
    {"int64_t", kw_int64},
    {"int8_t", kw_int8},
    {"intmax_t", kw_intmax},
    {"intptr_t", kw_intptr},
    {"long", kw_long},
    {"mode_t", kw_mode_t},
    {"not", sym_not},
    {"not_eq", neq},
    {"nullptr", kw_nullptr},
    {"or", lor},
    {"or_eq", asor},
    {"off_t", kw_off_t},
    {"register", kw_register},
    {"restrict", kw_restrict},
    {"return", kw_return},
    {"short", kw_short},
    {"signed", kw_signed},
    {"sizeof", kw_sizeof},
    {"size_t", kw_size_t},
    {"static", kw_static},
    {"static_assert", kw_static_assert},
    {"ssize_t", kw_ssize_t},
    {"struct", kw_struct},
    {"switch", kw_switch},
    {"time_t", kw_time_t},
    {"true", kw_true},
    {"typedef", kw_typedef},
    {"uint16_t", kw_uint16},
    {"uint32_t", kw_uint32},
    {"uint64_t", kw_uint64},
    {"uint8_t", kw_uint8},
    {"uintmax_t", kw_uintmax},
    {"uintptr_t", kw_uintptr},
    {"union", kw_union},
    {"unsigned", kw_unsigned},
    {"void", kw_void},
    {"volatile", kw_volatile},
    {"while", kw_while},
    {"xor", lxor},
    {"xor_eq", aseor},
    {(char *) 0, 0}
};

/*
 * Inline string equality for keywords.  Do not call cclib strcmp here:
 * SAS/C-built ./ac inlines the compare in SearchKW; AC-generated
 * jsr -606(A6) plus safe_ldiv binary search left ac-self unable to
 * recognize typedef/void (Punctuation cascade on NDK types.h) while
 * ./ac still compiled the same headers.
 */
static int
kw_streq(a, b)
    char           *a;
    char           *b;
{
    if (a == NULL || b == NULL)
        return 0;
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

enum e_sym
searchkw()
{
    struct kwblk   *kwbp;

    /*
     * Linear scan.  ~95 keywords; avoids safe_ldiv mid-point math that
     * mis-binsearched under ac-self.
     */
    for (kwbp = keywords; kwbp->word != NULL; kwbp++) {
        if (kw_streq(lastid, kwbp->word))
            return (lastst = (enum e_sym) kwbp->stype);
    }
    return (lastst);
}
