/*------------------------------------------------------------------*/
/*								    */
/*			MC68000 Cross Assembler			    */
/*								    */
/*              Apollo 68080 / AMMX support - November 2026	    */
/*								    */
/*   AMMX opcodes assemble only when CpuType is 68080.		    */
/*   Encoding follows the Apollo AMMX programmer's reference and    */
/*   the public vasm Apollo tables (word1 = 0xFE00|A|B|D|VEA).	    */
/*								    */
/*------------------------------------------------------------------*/

#include "A68kdef.h"
#include "A68kglb.h"

/* Static helpers - prototypes required by SAS/C Warning 161. */
static void AmmxPutW (unsigned int w);
static void AmmxPutL (long v);
static int AmmxDataRegCode (struct OpConfig *op, int *bank);
static int AmmxEncodeVEA (struct OpConfig *vea, int allow_imm);
static void AmmxFinish (unsigned int word1, unsigned int word2);
static int AmmxParseRange2 (char *s, int loc, int *base_idx);
static int AmmxParsePair (char *s, int loc, int *base_idx);
static void AmmxIndexToOp (int idx, struct OpConfig *op);

/* Emit one big-endian word into ObjString. */
static void AmmxPutW (w)
unsigned int w;
{
    ObjString[nX++] = (char) ((w >> 8) & 0xFF);
    ObjString[nX++] = (char) (w & 0xFF);
}

/* Emit a 32-bit value as two words (high then low). */
static void AmmxPutL (v)
long v;
{
    AmmxPutW ((unsigned int) ((v >> 16) & 0xFFFFL));
    AmmxPutW ((unsigned int) (v & 0xFFFFL));
}

/*
 * Encode a Dn/En operand into the 4-bit REG field plus bank bit.
 * Returns -1 on error.
 */
static int AmmxDataRegCode (op, bank)
struct OpConfig *op;
int *bank;
{
    if (op->Mode == DReg) {
	*bank = 0;
	return (op->Rn & 7);
    }
    if (op->Mode == EReg) {
	if (op->Rn < 8) {
	    *bank = 0;
	    return ((op->Rn & 7) + 8);
	}
	if (op->Rn < 24) {
	    *bank = 1;
	    return (op->Rn - 8);
	}
    }
    if (op->Mode == EPair) {
	if ((op->Rn & 1) != 0)
	    return (-1);
	if (op->Rn < 8) {
	    *bank = 0;
	    return ((op->Rn & 7) + 8);
	}
	if (op->Rn < 24) {
	    *bank = 1;
	    return (op->Rn - 8);
	}
    }
    return (-1);
}

/*
 * Encode <VEA> into word1 mode/reg bits and A-bit; append extension
 * words to ObjString.  Returns mode|reg in low 6 bits, A bit in bit 8
 * of the returned value (bits matching word1 layout without FE prefix).
 */
static int AmmxEncodeVEA (vea, allow_imm)
struct OpConfig *vea;
int allow_imm;
{
    int a_bit;
    int mode_reg;
    long v;

    a_bit = 0;

    if (vea->Mode == DReg) {
	mode_reg = (0 << 3) | (vea->Rn & 7);	/* Dn */
    } else if (vea->Mode == EReg) {
	if (vea->Rn < 8) {
	    mode_reg = (1 << 3) | (vea->Rn & 7);	/* E0-E7 */
	} else if (vea->Rn < 16) {
	    a_bit = 1;
	    mode_reg = (0 << 3) | ((vea->Rn - 8) & 7);	/* E8-E15 */
	} else if (vea->Rn < 24) {
	    a_bit = 1;
	    mode_reg = (1 << 3) | ((vea->Rn - 16) & 7);	/* E16-E23 */
	} else {
	    Error (vea->Loc, ModeErr);
	    return (0);
	}
    } else if (vea->Mode == ARInd) {
	mode_reg = (2 << 3) | (vea->Rn & 7);
    } else if (vea->Mode == BRDir) {
	/* B-register as VEA is not a memory mode; treat like (Bn) base
	   only appears in An-style modes with A=1. */
	Error (vea->Loc, ModeErr);
	return (0);
    } else if (vea->Mode == ARPost) {
	mode_reg = (3 << 3) | (vea->Rn & 7);
    } else if (vea->Mode == ARPre) {
	mode_reg = (4 << 3) | (vea->Rn & 7);
    } else if (vea->Mode == ARDisp) {
	mode_reg = (5 << 3) | (vea->Rn & 7);
	AmmxPutW ((unsigned int) (vea->Value & 0xFFFFL));
    } else if (vea->Mode == ARDisX) {
	mode_reg = (6 << 3) | (vea->Rn & 7);
	v = vea->Value & 0x00FFL;
	v |= ((long) vea->Xn) << 12;
	if (vea->X == Areg)
	    v |= 0x8000L;
	if (vea->Xsize == Long)
	    v |= 0x0800L;
	if (vea->Xscale != 0)
	    v |= ((long) vea->Xscale) << 9;
	AmmxPutW ((unsigned int) (v & 0xFFFFL));
    } else if (vea->Mode == AbsW) {
	mode_reg = (7 << 3) | 0;
	AmmxPutW ((unsigned int) (vea->Value & 0xFFFFL));
    } else if (vea->Mode == AbsL) {
	mode_reg = (7 << 3) | 1;
	AmmxPutL (vea->Value);
    } else if (vea->Mode == PCDisp) {
	mode_reg = (7 << 3) | 2;
	AmmxPutW ((unsigned int) (vea->Value & 0xFFFFL));
    } else if (vea->Mode == PCDisX) {
	mode_reg = (7 << 3) | 3;
	v = vea->Value & 0x00FFL;
	v |= ((long) vea->Xn) << 12;
	if (vea->X == Areg)
	    v |= 0x8000L;
	if (vea->Xsize == Long)
	    v |= 0x0800L;
	if (vea->Xscale != 0)
	    v |= ((long) vea->Xscale) << 9;
	AmmxPutW ((unsigned int) (v & 0xFFFFL));
    } else if (vea->Mode == Imm) {
	if (!allow_imm) {
	    Error (vea->Loc, ModeErr);
	    return (0);
	}
	mode_reg = (7 << 3) | 4;
	/* .W selects the short splat immediate (A=1, one extension word). */
	if (Size == Word) {
	    a_bit = 1;
	    AmmxPutW ((unsigned int) (vea->Value & 0xFFFFL));
	} else {
	    /* Full 64-bit immediate: high long 0, low long = value.
	       (CalcValue is 32-bit-safe; .W splat covers repeated patterns.) */
	    AmmxPutL (0L);
	    AmmxPutL (vea->Value);
	}
    } else {
	Error (vea->Loc, ModeErr);
	return (0);
    }

    /* Bn base addressing sets the AMMX A selector bit. */
    if (vea->IsBn)
	a_bit = 1;

    return ((a_bit << 8) | mode_reg);
}

/* Build word1/word2 and publish via ObjOp / ObjString. */
static void AmmxFinish (word1, word2)
unsigned int word1;
unsigned int word2;
{
    ObjOp = (((long) word1) << 16) | ((long) word2 & 0xFFFFL);
    nO = 4;
    nOx = 0;
    nS = 0;
    nD = 0;
    InstSize = 4 + nX;
    AddrAdv = InstSize;
}

/* Convert register name to AMMX data-register index 0..31 (D0-7,E0-23). */
int AmmxDataIndex (name)
char *name;
{
    int n;
    char c0, c1;

    if (name == NULL || name[0] == '\0')
	return (-1);
    c0 = toupper (name[0]);
    c1 = toupper (name[1]);
    if (c0 == 'D' && name[1] >= '0' && name[1] <= '7' && name[2] == '\0')
	return (name[1] - '0');
    if (c0 == 'E') {
	if (c1 < '0' || c1 > '9')
	    return (-1);
	n = c1 - '0';
	if (name[2] >= '0' && name[2] <= '9') {
	    n = n * 10 + (name[2] - '0');
	    if (name[3] != '\0')
		return (-1);
	} else if (name[2] != '\0')
	    return (-1);
	if (n < 0 || n > 23)
	    return (-1);
	return (8 + n);
    }
    return (-1);
}

/* Convert An/Bn name; returns 0-7 and sets is_b. */
int AmmxAddrIndex (name, is_b)
char *name;
int *is_b;
{
    char c0;

    *is_b = 0;
    if (name == NULL || name[0] == '\0')
	return (-1);
    c0 = toupper (name[0]);
    if ((c0 == 'A' || c0 == 'B') && name[1] >= '0' && name[1] <= '7'
	&& name[2] == '\0') {
	*is_b = (c0 == 'B');
	return (name[1] - '0');
    }
    if (c0 == 'S' && toupper (name[1]) == 'P' && name[2] == '\0') {
	*is_b = 0;
	return (7);
    }
    return (-1);
}

static int AmmxParseRange2 (s, loc, base_idx)
char *s;
int loc;
int *base_idx;
{
    char left[32], right[32];
    char *p;
    int i, a, b;

    p = s;
    i = 0;
    while (*p && *p != '-' && i < 31) {
	left[i++] = (char) toupper ((unsigned char) *p);
	p++;
    }
    left[i] = '\0';
    if (*p != '-') {
	Error (loc, OperErr);
	return (-1);
    }
    p++;
    i = 0;
    while (*p && !isspace ((unsigned char) *p) && i < 31) {
	right[i++] = (char) toupper ((unsigned char) *p);
	p++;
    }
    right[i] = '\0';

    a = AmmxDataIndex (left);
    b = AmmxDataIndex (right);
    if (a < 0 || b < 0 || b != a + 3 || (a & 3) != 0) {
	Error (loc, OperErr);
	return (-1);
    }
    *base_idx = a;
    return (0);
}

static int AmmxParsePair (s, loc, base_idx)
char *s;
int loc;
int *base_idx;
{
    char left[32], right[32];
    char *p;
    int i, a, b;

    p = s;
    i = 0;
    while (*p && *p != ':' && i < 31) {
	left[i++] = (char) toupper ((unsigned char) *p);
	p++;
    }
    left[i] = '\0';
    if (*p != ':') {
	Error (loc, OperErr);
	return (-1);
    }
    p++;
    i = 0;
    while (*p && !isspace ((unsigned char) *p) && i < 31) {
	right[i++] = (char) toupper ((unsigned char) *p);
	p++;
    }
    right[i] = '\0';

    a = AmmxDataIndex (left);
    b = AmmxDataIndex (right);
    if (a < 0 || b != a + 1 || (a & 1) != 0) {
	Error (loc, OperErr);
	return (-1);
    }
    *base_idx = a;
    return (0);
}

/* Map AMMX data index 0..31 onto Mode/Rn in an OpConfig. */
static void AmmxIndexToOp (idx, op)
int idx;
struct OpConfig *op;
{
    if (idx < 8) {
	op->Mode = DReg;
	op->Rn = idx;
    } else {
	op->Mode = EReg;
	op->Rn = idx - 8;
    }
}

/*
 * Generate AMMX object code for the current instruction.
 * Op holds the second-word operation number; AdrModeA is the form.
 */
void GenAMMX (dummy)
int dummy;
{
    unsigned int word1;
    unsigned int word2;
    unsigned int opnum;
    int a_bit, b_bit, d_bit;
    int rb, rd, ra;
    int bank_b, bank_d, bank_a;
    int vea_bits;
    int src_idx, dst_idx;
    struct OpConfig *vea;
    struct OpConfig *rop_b;
    struct OpConfig *rop_d;
    long perm;

    (void) dummy;
    nX = 0;
    b_bit = d_bit = 0;
    bank_b = bank_d = bank_a = 0;
    rd = ra = 0;
    opnum = (unsigned int) (Op & 0xFFFF);

    if (CpuType < 68080) {
	Error (OpLoc, Need080);
	return;
    }

    switch (AdrModeA) {

    case AMMX_VEABD:
	/* <VEA>, Rb, Rd */
	vea = &Src;
	rop_b = &Dest;
	rop_d = &Third;
	vea_bits = AmmxEncodeVEA (vea, TRUE);
	a_bit = (vea_bits >> 8) & 1;
	rb = AmmxDataRegCode (rop_b, &bank_b);
	rd = AmmxDataRegCode (rop_d, &bank_d);
	if (rb < 0) {
	    Error (DestLoc, ModeErr);
	    return;
	}
	if (rd < 0) {
	    Error (ThirdLoc, ModeErr);
	    return;
	}
	b_bit = bank_b;
	d_bit = bank_d;
	word1 = 0xFE00 | (a_bit << 8) | (b_bit << 7) | (d_bit << 6)
		| (vea_bits & 0x3F);
	word2 = ((rb & 0xF) << 12) | ((rd & 0xF) << 8) | (opnum & 0xFF);
	AmmxFinish (word1, word2);
	break;

    case AMMX_LOAD:
	/* <VEA>, Rd  (Rb unused / zero) */
	vea = &Src;
	rop_d = &Dest;
	vea_bits = AmmxEncodeVEA (vea, TRUE);
	a_bit = (vea_bits >> 8) & 1;
	rd = AmmxDataRegCode (rop_d, &bank_d);
	if (rd < 0) {
	    Error (DestLoc, ModeErr);
	    return;
	}
	d_bit = bank_d;
	word1 = 0xFE00 | (a_bit << 8) | (d_bit << 6) | (vea_bits & 0x3F);
	word2 = ((rd & 0xF) << 8) | (opnum & 0xFFFF);
	AmmxFinish (word1, word2);
	break;

    case AMMX_STORE:
	/* Rb, <VEA> */
	rop_b = &Src;
	vea = &Dest;
	vea_bits = AmmxEncodeVEA (vea, FALSE);
	a_bit = (vea_bits >> 8) & 1;
	rb = AmmxDataRegCode (rop_b, &bank_b);
	if (rb < 0) {
	    Error (SrcLoc, ModeErr);
	    return;
	}
	b_bit = bank_b;
	word1 = 0xFE00 | (a_bit << 8) | (b_bit << 7) | (vea_bits & 0x3F);
	word2 = ((rb & 0xF) << 12) | (opnum & 0xFFFF);
	AmmxFinish (word1, word2);
	break;

    case AMMX_PACK:
	/* Ra, Rb, <VEA>  -- Ra in REG-B slot of some encodings is C2H=Ra,
	   A2M/AXD = Rb as REG-D, VEA = dest.  vasm: {C2H,A2M,SEA} */
	rop_b = &Src;		/* Ra -> encoded like REG-B (C2H) */
	rop_d = &Dest;		/* Rb -> REG-D */
	vea = &Third;
	vea_bits = AmmxEncodeVEA (vea, FALSE);
	a_bit = (vea_bits >> 8) & 1;
	rb = AmmxDataRegCode (rop_b, &bank_b);
	rd = AmmxDataRegCode (rop_d, &bank_d);
	if (rb < 0) {
	    Error (SrcLoc, ModeErr);
	    return;
	}
	if (rd < 0) {
	    Error (DestLoc, ModeErr);
	    return;
	}
	b_bit = bank_b;
	d_bit = bank_d;
	word1 = 0xFE00 | (a_bit << 8) | (b_bit << 7) | (d_bit << 6)
		| (vea_bits & 0x3F);
	word2 = ((rb & 0xF) << 12) | ((rd & 0xF) << 8) | (opnum & 0xFF);
	AmmxFinish (word1, word2);
	break;

    case AMMX_VPERM:
	/* #N, Ra, Rb, Rd - VEA bits forced to 111111; Ra in low nibble
	   of word2; permute constant follows as two words. */
	if (Src.Mode != Imm) {
	    Error (SrcLoc, ModeErr);
	    return;
	}
	ra = AmmxDataRegCode (&Dest, &bank_a);
	rb = AmmxDataRegCode (&Third, &bank_b);
	rd = AmmxDataRegCode (&Fourth, &bank_d);
	if (ra < 0) {
	    Error (DestLoc, ModeErr);
	    return;
	}
	if (rb < 0) {
	    Error (ThirdLoc, ModeErr);
	    return;
	}
	if (rd < 0) {
	    Error (FourthLoc, ModeErr);
	    return;
	}
	a_bit = bank_a;
	b_bit = bank_b;
	d_bit = bank_d;
	word1 = 0xFE00 | (a_bit << 8) | (b_bit << 7) | (d_bit << 6) | 0x3F;
	word2 = ((rb & 0xF) << 12) | ((rd & 0xF) << 8) | (ra & 0xF);
	perm = Src.Value;
	AmmxPutL (perm);
	AmmxFinish (word1, word2);
	break;

    case AMMX_TRANS:
	/* Src = Rn-Rn+3 (ERange), Dest = Rm:Rm+1 (EPair/DPair) */
	if (Src.Mode == ERange) {
	    AmmxIndexToOp (Src.Rn, &Src);
	} else if (AmmxParseRange2 (SrcOp, SrcLoc, &src_idx) < 0) {
	    return;
	} else {
	    AmmxIndexToOp (src_idx, &Src);
	}
	if (Dest.Mode == DPair) {
	    if ((Dest.Rn2 & 1) != 0 || Dest.Rn != Dest.Rn2 + 1) {
		Error (DestLoc, OperErr);
		return;
	    }
	    Dest.Mode = DReg;
	    Dest.Rn = Dest.Rn2;
	} else if (Dest.Mode != EPair) {
	    if (AmmxParsePair (DestOp, DestLoc, &dst_idx) < 0)
		return;
	    AmmxIndexToOp (dst_idx, &Dest);
	}
	/* Encode source base as VEA register, dest as REG-D. */
	vea_bits = AmmxEncodeVEA (&Src, FALSE);
	a_bit = (vea_bits >> 8) & 1;
	rd = AmmxDataRegCode (&Dest, &bank_d);
	if (rd < 0) {
	    Error (DestLoc, ModeErr);
	    return;
	}
	d_bit = bank_d;
	/* Source bank also reflected in A when E8+. */
	word1 = 0xFE00 | (a_bit << 8) | (d_bit << 6) | (vea_bits & 0x3F);
	word2 = ((rd & 0xF) << 8) | (opnum & 0xFF);
	AmmxFinish (word1, word2);
	break;

    case AMMX_BFLY:
	/* <VEA>, Rb, Rd:Rd+1 */
	vea = &Src;
	rop_b = &Dest;
	vea_bits = AmmxEncodeVEA (vea, TRUE);
	a_bit = (vea_bits >> 8) & 1;
	rb = AmmxDataRegCode (rop_b, &bank_b);
	if (rb < 0) {
	    Error (DestLoc, ModeErr);
	    return;
	}
	if (Third.Mode == DPair) {
	    if (Third.Rn2 != 0 || (Third.Rn & 1) != 0) {
		/* DPair stores Rn = second, Rn2 = first in existing parser;
		   normalise: require even first. */
	    }
	    /* Existing DPair: Rn2 = first Dn, Rn = second Dn */
	    if ((Third.Rn2 & 1) != 0 || Third.Rn != Third.Rn2 + 1) {
		Error (ThirdLoc, OperErr);
		return;
	    }
	    Dest.Mode = DReg;		/* reuse helper */
	    Dest.Rn = Third.Rn2;
	    rd = AmmxDataRegCode (&Dest, &bank_d);
	} else if (Third.Mode == EPair) {
	    if ((Third.Rn & 1) != 0) {
		Error (ThirdLoc, OperErr);
		return;
	    }
	    rd = AmmxDataRegCode (&Third, &bank_d);
	} else {
	    if (AmmxParsePair (ThirdOp, ThirdLoc, &dst_idx) < 0)
		return;
	    AmmxIndexToOp (dst_idx, &Third);
	    rd = AmmxDataRegCode (&Third, &bank_d);
	}
	if (rd < 0) {
	    Error (ThirdLoc, ModeErr);
	    return;
	}
	b_bit = bank_b;
	d_bit = bank_d;
	word1 = 0xFE00 | (a_bit << 8) | (b_bit << 7) | (d_bit << 6)
		| (vea_bits & 0x3F);
	word2 = ((rb & 0xF) << 12) | ((rd & 0xF) << 8) | (opnum & 0xFF);
	AmmxFinish (word1, word2);
	break;

    case AMMX_UNPACK:
	/* <VEA>, Rd:Rd+1 */
	vea = &Src;
	vea_bits = AmmxEncodeVEA (vea, FALSE);
	a_bit = (vea_bits >> 8) & 1;
	if (Dest.Mode == DPair) {
	    if ((Dest.Rn2 & 1) != 0 || Dest.Rn != Dest.Rn2 + 1) {
		Error (DestLoc, OperErr);
		return;
	    }
	    Src.Mode = DReg;
	    Src.Rn = Dest.Rn2;
	    rd = AmmxDataRegCode (&Src, &bank_d);
	} else if (Dest.Mode == EPair) {
	    rd = AmmxDataRegCode (&Dest, &bank_d);
	} else {
	    if (AmmxParsePair (DestOp, DestLoc, &dst_idx) < 0)
		return;
	    AmmxIndexToOp (dst_idx, &Dest);
	    rd = AmmxDataRegCode (&Dest, &bank_d);
	}
	if (rd < 0) {
	    Error (DestLoc, ModeErr);
	    return;
	}
	d_bit = bank_d;
	word1 = 0xFE00 | (a_bit << 8) | (d_bit << 6) | (vea_bits & 0x3F);
	word2 = ((rd & 0xF) << 8) | (opnum & 0xFF);
	AmmxFinish (word1, word2);
	break;

    case AMMX_BANK:
	/* BANK SrcA,SrcB,Size  -> 0x7100 | Size<<6 | SrcA<<2 | SrcB */
	{
	    long sa, sb, sz;
	    sa = GetValue (SrcOp, SrcLoc);
	    sb = GetValue (DestOp, DestLoc);
	    sz = GetValue (ThirdOp, ThirdLoc);
	    if (sa < 0 || sa > 3 || sb < 0 || sb > 3 || sz < 0 || sz > 3) {
		Error (SrcLoc, OperErr);
		return;
	    }
	    word1 = (unsigned int) (0x7100 | ((sz & 3) << 6)
				    | ((sa & 3) << 2) | (sb & 3));
	    ObjOp = (long) word1;
	    nO = 2;
	    nOx = nS = nD = nX = 0;
	    InstSize = 2;
	    AddrAdv = 2;
	}
	break;

    default:
	Error (OpLoc, NoCode);
	break;
    }
}
