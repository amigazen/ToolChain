/*------------------------------------------------------------------*/
/*								    */
/*			MC68000 Cross Assembler			    */
/*								    */
/*            68881/68882 FPU support - December 2026		    */
/*								    */
/*   FPU opcodes assemble with -c68881/-c68882 or MACHINE 68881/   */
/*   68882 on a 68020 or later, and always in 68080 mode.	    */
/*   Coprocessor id 1: word0 = $F200 | <ea>, word1 = command.	    */
/*   Encodings follow the MC68881/MC68882 User's Manual.	    */
/*								    */
/*   Supported: FMOVE (FPn, <ea>, FPCR/FPSR/FPIAR), FMOVEM (data    */
/*   and control lists), the general arithmetic and transcendental */
/*   ops, the 68040 FS / FD rounding forms, FTST, FBcc, FScc, FNOP. */
/*   Not supported: FMOVECR, FSINCOS, FDBcc, FTRAPcc, FSAVE,	    */
/*   FRESTORE, dynamic (Dn) FMOVEM lists, and .D/.X/.P immediates. */
/*								    */
/*------------------------------------------------------------------*/

#include "A68kdef.h"
#include "A68kglb.h"

/* Static helpers - prototypes required by SAS/C Warning 161. */
static void FpuErr (int loc, int code);
static int FpuFmt (void);
static int FpuEA (struct OpConfig *eap, int fmt, int alter, int allowAn);
static int FpuReverse8 (int mask);
static int FpuDyadic (int opmode);
static int FpuParseReg (char *s, int *n);
static void FpuFinish (unsigned int w0, unsigned int w1);

/*
 * FPU instructions are accepted with -c68881 / MACHINE 68881 (or 68882)
 * on a 68020 or later, and always in 68080 mode (built-in FPU).  A 68040
 * does not imply one: the 68LC040 and 68EC040 have none.
 */
int FpuEnabled ()
{
    if (CpuType >= 68080)
	return (TRUE);
    return ((FpuType != 0) && (CpuType >= 68020));
}

/* Report an error once (pass 2 only). */
static void FpuErr (loc, code)
int loc, code;
{
    if (Pass2)
	Error (loc, code);
}

/* Source format field from the size suffix: L S X P W D B. */
static int FpuFmt ()
{
    switch (SizeChar) {
	case 'L': return (0);
	case 'S': return (1);
	case 'X': return (2);
	case 'P': return (3);
	case 'W': return (4);
	case 'D': return (5);
	case 'B': return (6);
    }
    return (2);			/* Motorola default is .X */
}

/* Mirror an 8-bit register mask (FP0 in bit 7 <-> bit 0). */
static int FpuReverse8 (mask)
int mask;
{
    int i, r;

    r = 0;
    for (i = 0; i < 8; i++)
	if (mask & (1 << i))
	    r |= 1 << (7 - i);
    return (r);
}

/* Dyadic opmodes need two operands; monadic ones may use one FPn. */
static int FpuDyadic (opmode)
int opmode;
{
    opmode &= 0x7F;
    if ((opmode >= 0x20) && (opmode <= 0x28))
	return (TRUE);
    if (opmode == 0x38)
	return (TRUE);			/* FCMP */
    if ((opmode >= 0x60) && (opmode <= 0x6F))
	return (TRUE);			/* FSDIV .. FDSUB */
    return (FALSE);
}

/*
 * Encode the single <ea> of an FPU instruction: returns the 6-bit
 * mode/register field, leaves the extension in ObjSrc/nS and, in
 * pass 2, records a relocation for it (it follows the 2 op words).
 * "alter" rejects PC-relative and immediate; "allowAn" admits An.
 */
static int FpuEA (eap, fmt, alter, allowAn)
struct OpConfig *eap;
int fmt, alter, allowAn;
{
    int bits;
    long templong;

    nS = 0;
    switch (eap->Mode) {
	case DReg:
	    /* Dn holds at most 32 bits: no .X/.P/.D. */
	    if ((fmt == 2) || (fmt == 3) || (fmt == 5))
		FpuErr (eap->Loc, SizeErr);
	    return (eap->Rn & 7);
	case ARDir:
	    if (!allowAn)
		FpuErr (eap->Loc, ModeErr);
	    return (0x08 | (eap->Rn & 7));
	case ARInd:
	case ARPost:
	case ARPre:
	case ARDisp:
	case ARDisX:
	    bits = ((eap->Mode - 1) << 3) | (eap->Rn & 7);
	    break;
	case AbsW:
	case AbsL:
	    bits = 0x38 | (eap->Mode - AbsW);
	    break;
	case PCDisp:
	case PCDisX:
	case Imm:
	    if (alter) {
		FpuErr (eap->Loc, ModeErr);
		return (0);
	    }
	    if ((eap->Mode == Imm) && ((fmt == 2) || (fmt == 3) || (fmt == 5))) {
		FpuErr (eap->Loc, SizeErr);	/* No 64/96-bit immediates */
		return (0);
	    }
	    bits = 0x38 | (eap->Mode - AbsW);
	    break;
	default:
	    FpuErr (eap->Loc, ModeErr);
	    return (0);
    }

    OperExt (eap);			/* Range checks, index word */
    nS = GetInstModeSize (eap->Mode);
    ObjSrc = eap->Value;
    if ((eap->Mode == Imm) && (Size == Byte))
	ObjSrc &= 0xFF;

    if (Pass2 && (nS != 0) && (eap->Hunk != ABSHUNK)) {
	if ((eap->Mode == AbsL) || (eap->Mode == AbsW)
	|| (eap->Mode == ARDisp) || (eap->Mode == PCDisp)
	|| (eap->Mode == Imm)) {
	    templong = AddrCnt + 4;
	    PutRel (templong, eap->Hunk, eap->DRel ? DRelW : nS);
	}
	if ((eap->Mode == ARDisX) || (eap->Mode == PCDisX)) {
	    templong = AddrCnt + 5;
	    PutRel (templong, eap->Hunk, 1);
	}
    }
    return (bits);
}

/* Opcode word + command word, then the <ea> extension (nS bytes). */
static void FpuFinish (w0, w1)
unsigned int w0, w1;
{
    ObjOp = (((long) w0) << 16) | ((long) w1 & 0xFFFFL);
    nO = 4;
    nOx = nD = nX = 0;
    InstSize = 4 + nS;
    AddrAdv = InstSize;
}

/* "FPn" at s: returns chars used (3) and sets *n, or 0. */
static int FpuParseReg (s, n)
char *s;
int *n;
{
    if ((s[0] == 'F') && (s[1] == 'P') && (s[2] >= '0') && (s[2] <= '7')) {
	*n = s[2] - '0';
	return (3);
    }
    return (0);
}

/*
 * Called by GetOperand for FPU instructions with the upper-cased
 * operand.  Recognises FPn, FPCR/FPSR/FPIAR and lists such as
 * FP0-FP3/FP7 or FPCR/FPSR.  Returns FALSE to let GetOperand parse
 * an ordinary <ea>.
 */
int FpuParseOperand (uc, op)
char *uc;
struct OpConfig *op;
{
    char *s;
    int data, ctl, n, m, k, i, count;

    data = ctl = count = 0;
    s = uc;
    for (;;) {
	if (strncmp (s, "FPIAR", 5) == 0) {
	    ctl |= 1;
	    s += 5;
	} else if (strncmp (s, "FPCR", 4) == 0) {
	    ctl |= 4;
	    s += 4;
	} else if (strncmp (s, "FPSR", 4) == 0) {
	    ctl |= 2;
	    s += 4;
	} else if ((k = FpuParseReg (s, &n)) != 0) {
	    s += k;
	    m = n;
	    if (*s == '-') {
		if ((k = FpuParseReg (s + 1, &m)) == 0)
		    return (FALSE);
		s += 1 + k;
		if (m < n) {
		    i = m;
		    m = n;
		    n = i;
		}
	    }
	    for (i = n; i <= m; i++)
		data |= 1 << i;
	} else {
	    return (FALSE);		/* Not an FPU register operand */
	}
	count++;
	if (*s == '/') {
	    s++;
	    continue;
	}
	if (*s != '\0')
	    return (FALSE);
	break;
    }

    op->Hunk = ABSHUNK;
    if (data && ctl) {
	FpuErr (op->Loc, OperErr);	/* Can't mix FPn and FPcr */
	op->Mode = FPList;
	op->Value = data;
    } else if (ctl) {
	op->Mode = FPCtl;
	op->Value = ctl;
    } else if ((count == 1) && (strchr (uc, '-') == NULL)) {
	op->Mode = FPReg;
	for (i = 0; i < 8; i++)
	    if (data == (1 << i))
		op->Rn = i;
    } else {
	op->Mode = FPList;
	op->Value = data;
    }
    return (TRUE);
}

void GenFPU (dummy)
int dummy;
{
    unsigned int w0, w1;
    int fmt, opmode, mask, ctl;
    long disp;

    (void) dummy;
    w0 = 0xF200;
    w1 = 0;
    nS = nD = nX = nOx = 0;
    fmt = FpuFmt ();
    opmode = Op & 0x7F;

    if (!FpuEnabled ()) {
	FpuErr (OpLoc, NeedFPU);
	return;
    }

    switch (AdrModeA) {

    case FPU_NOP:			/* FNOP = FBF.W *+2 */
	FpuFinish (0xF280, 0x0000);
	return;

    case FPU_BCC:			/* FBcc.W / FBcc.L <label> */
	if (Src.Mode == Null)
	    FpuErr (OpLoc + strlen (OpCode), OperErr);
	nS = (SizeChar == 'L') ? 4 : 2;
	disp = Src.Value - (AddrCnt + 2);
	if (Pass2) {
	    if (Src.Hunk != CurrHunk)
		Error (SrcLoc, RelErr);	/* Branch must stay in section */
	    else if (Src.Value & 1)
		Error (SrcLoc, AlignErr);
	    else if ((nS == 2) && ((disp < -32768L) || (disp > 32767L)))
		Error (SrcLoc, BraErr);
	}
	ObjOp = (long) (((nS == 4) ? 0xF2C0 : 0xF280) | (Op & 0x3F));
	ObjSrc = disp;
	nO = 2;
	nOx = nD = nX = 0;
	InstSize = 2 + nS;
	AddrAdv = InstSize;
	return;

    case FPU_SCC:			/* FScc <ea> (byte) */
	w0 = 0xF240 | FpuEA (&Src, 6, TRUE, FALSE);
	FpuFinish (w0, (unsigned int) (Op & 0x3F));
	return;

    case FPU_TST:			/* FTST <ea> / FTST FPn */
	if (Src.Mode == FPReg)
	    w1 = (Src.Rn << 10) | 0x3A;
	else {
	    w0 |= FpuEA (&Src, fmt, FALSE, FALSE);
	    w1 = 0x4000 | (fmt << 10) | 0x3A;
	}
	if (Dest.Mode != Null)
	    FpuErr (DestLoc, OperErr);
	FpuFinish (w0, w1);
	return;

    case FPU_MOVE:
	if ((Src.Mode == FPCtl) || (Dest.Mode == FPCtl)) {
	    /* FMOVE.L FPcr,<ea> / <ea>,FPcr: exactly one register. */
	    ctl = (Src.Mode == FPCtl) ? Src.Value : Dest.Value;
	    if ((opmode != 0) || ((ctl != 1) && (ctl != 2) && (ctl != 4))
	    || (Src.Mode == Dest.Mode)) {
		FpuErr (OpLoc, ModeErr);
		return;
	    }
	    if (Src.Mode == FPCtl) {
		w0 |= FpuEA (&Dest, 0, TRUE, ctl == 1);
		w1 = 0xA000 | (ctl << 10);
	    } else {
		w0 |= FpuEA (&Src, 0, FALSE, ctl == 1);
		w1 = 0x8000 | (ctl << 10);
	    }
	    FpuFinish (w0, w1);
	    return;
	}
	if ((Src.Mode == FPReg) && (Dest.Mode != FPReg)) {
	    /* FMOVE FPn,<ea> (no FS/FD forms) */
	    if ((opmode != 0) || (Dest.Mode == Null)) {
		FpuErr (DestLoc, ModeErr);
		return;
	    }
	    w0 |= FpuEA (&Dest, fmt, TRUE, FALSE);
	    w1 = 0x6000 | (fmt << 10) | (Src.Rn << 7);
	    FpuFinish (w0, w1);
	    return;
	}
	/* Otherwise it is a general op: FPm,FPn or <ea>,FPn. */
	/* FALLTHROUGH */

    case FPU_GEN:
	if (Src.Mode == FPReg) {
	    if (Dest.Mode == FPReg)
		w1 = (Src.Rn << 10) | (Dest.Rn << 7) | opmode;
	    else if ((Dest.Mode == Null) && !FpuDyadic (opmode)
	    && (AdrModeA == FPU_GEN))
		w1 = (Src.Rn << 10) | (Src.Rn << 7) | opmode;
	    else {
		FpuErr (DestLoc, ModeErr);
		return;
	    }
	} else {
	    if (Dest.Mode != FPReg) {
		FpuErr (DestLoc, ModeErr);
		return;
	    }
	    w0 |= FpuEA (&Src, fmt, FALSE, FALSE);
	    w1 = 0x4000 | (fmt << 10) | (Dest.Rn << 7) | opmode;
	}
	FpuFinish (w0, w1);
	return;

    case FPU_MOVEM:
	if (Src.Mode == FPCtl) {		/* FMOVEM.L FPcr list,<ea> */
	    w0 |= FpuEA (&Dest, 0, TRUE, Src.Value == 1);
	    w1 = 0xA000 | (Src.Value << 10);
	} else if (Dest.Mode == FPCtl) {	/* FMOVEM.L <ea>,FPcr list */
	    if ((Src.Mode == Imm) && (Dest.Value & (Dest.Value - 1)))
		FpuErr (SrcLoc, ModeErr);	/* One immediate only */
	    w0 |= FpuEA (&Src, 0, FALSE, Dest.Value == 1);
	    w1 = 0x8000 | (Dest.Value << 10);
	} else if ((Src.Mode == FPList) || (Src.Mode == FPReg)) {
	    mask = (Src.Mode == FPReg) ? (1 << Src.Rn) : (int) Src.Value;
	    if (Dest.Mode == ARPre) {		/* bit n = FPn */
		w1 = 0xE000 | mask;
	    } else if ((Dest.Mode == ARInd) || (Dest.Mode == ARDisp)
	    || (Dest.Mode == ARDisX) || (Dest.Mode == AbsW)
	    || (Dest.Mode == AbsL)) {		/* bit 7 = FP0 */
		w1 = 0xF000 | FpuReverse8 (mask);
	    } else {
		FpuErr (DestLoc, ModeErr);
		return;
	    }
	    w0 |= FpuEA (&Dest, 2, TRUE, FALSE);
	} else if ((Dest.Mode == FPList) || (Dest.Mode == FPReg)) {
	    mask = (Dest.Mode == FPReg) ? (1 << Dest.Rn) : (int) Dest.Value;
	    if ((Src.Mode == ARPre) || (Src.Mode == Imm)
	    || (Src.Mode == DReg) || (Src.Mode == ARDir)) {
		FpuErr (SrcLoc, ModeErr);
		return;
	    }
	    w0 |= FpuEA (&Src, 2, FALSE, FALSE);
	    w1 = 0xD000 | FpuReverse8 (mask);
	} else {
	    FpuErr (SrcLoc, ModeErr);
	    return;
	}
	FpuFinish (w0, w1);
	return;
    }
    FpuErr (OpLoc, ModeErr);
}

/*------------------------------------------------------------------*/
/*								    */
/*   Apollo 68080 integer extensions (CPU 68080 only), from the     */
/*   AC68080 programmer's reference.  They share the FPU layout:    */
/*   opcode word, one more word, then the <ea> extension.	    */
/*								    */
/*     ADDIW.L #<w>,<ea>   $06C0|ea, w     (core: all V4)	    */
/*     CMPIW.L #<w>,<ea>   $4E00|ea, w				    */
/*     MOVIW.L #<w>,<ea>   $303D|dst<<6, w  (core 12870+)	    */
/*     MOVS.B/W <ea>,Dn    $0E00|sz<<6|ea, Dn<<12|$14 (12860+)	    */
/*     MOVZ.B/W <ea>,Dn    $0E00|sz<<6|ea, Dn<<12|$16 (12870+)	    */
/*     MOVS/MOVZ Dn,<ea>   as above with bit 11 set in word 2	    */
/*     EXTUB.L / EXTUW.L Dn  $4BC0|Dn / $4DC0|Dn		    */
/*								    */
/*   DBcc.L (long counter) is handled with DBcc in Codegen.c.	    */
/*   The B/E bank extensions (A/B fields) are not supported.	    */
/*								    */
/*------------------------------------------------------------------*/

static int X80Imm (struct OpConfig *imm);

/* Word immediate for ADDIW/CMPIW/MOVIW: absolute, -32768..65535. */
static int X80Imm (imm)
struct OpConfig *imm;
{
    if (imm->Mode != Imm) {
	FpuErr (imm->Loc, ModeErr);
	return (0);
    }
    if (imm->Hunk != ABSHUNK)
	FpuErr (imm->Loc, RelErr);
    else if ((imm->Value < -32768L) || (imm->Value > 65535L))
	FpuErr (imm->Loc, SizeErr);
    return ((int) (imm->Value & 0xFFFF));
}

void Gen080 (dummy)
int dummy;
{
    unsigned int w0, w1;
    int bits;

    (void) dummy;
    nS = nD = nX = nOx = 0;

    if (CpuType < 68080) {
	FpuErr (OpLoc, Need080);
	return;
    }
    if ((AdrModeA != X80_MOVX) && (SizeChar != 0) && (SizeChar != 'L'))
	FpuErr (OpLoc + strlen (OpCode), SizeErr);

    switch (AdrModeA) {

    case X80_IMMW:			/* ADDIW.L / CMPIW.L */
	w1 = X80Imm (&Src);
	Size = Long;
	if (Dest.Mode == ARDir) {
	    FpuErr (DestLoc, ModeErr);
	    return;
	}
	/* ADDIW writes its <ea>; CMPIW may read PC-relative. */
	w0 = Op | FpuEA (&Dest, 0, Op == 0x06C0, FALSE);
	FpuFinish (w0, w1);
	return;

    case X80_MOVIW:			/* MOVIW.L #<w>,<ea> */
	w1 = X80Imm (&Src);
	Size = Long;
	if (Dest.Mode == ARDir) {
	    FpuErr (DestLoc, ModeErr);
	    return;
	}
	bits = FpuEA (&Dest, 0, TRUE, FALSE);
	/* MOVE-style destination: register in 11-9, mode in 8-6. */
	w0 = 0x303D | ((bits & 7) << 9) | (((bits >> 3) & 7) << 6);
	FpuFinish (w0, w1);
	return;

    case X80_MOVX:			/* MOVS / MOVZ .B or .W */
	if ((SizeChar != 'B') && (SizeChar != 'W')) {
	    FpuErr (OpLoc + strlen (OpCode), SizeErr);
	    return;
	}
	w0 = 0x0E00 | ((SizeChar == 'W') ? 0x0040 : 0);
	if (Dest.Mode == DReg) {		/* <ea>,Dn: extend into Dn */
	    if (Src.Mode == ARDir) {
		FpuErr (SrcLoc, ModeErr);
		return;
	    }
	    w0 |= FpuEA (&Src, 0, FALSE, FALSE);
	    w1 = (Dest.Rn << 12) | Op;
	} else if (Src.Mode == DReg) {		/* Dn,<ea>: store extended */
	    if (Dest.Mode == ARDir) {
		FpuErr (DestLoc, ModeErr);
		return;
	    }
	    Size = Long;
	    w0 |= FpuEA (&Dest, 0, TRUE, FALSE);
	    w1 = (Src.Rn << 12) | 0x0800 | Op;
	} else {
	    FpuErr (SrcLoc, ModeErr);
	    return;
	}
	FpuFinish (w0, w1);
	return;

    case X80_EXTU:			/* EXTUB.L / EXTUW.L Dn */
	if ((Src.Mode != DReg) || (Dest.Mode != Null)) {
	    FpuErr (SrcLoc, ModeErr);
	    return;
	}
	ObjOp = (long) (Op | Src.Rn);
	nO = 2;
	InstSize = AddrAdv = 2;
	return;
    }
    FpuErr (OpLoc, ModeErr);
}
