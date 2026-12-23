/*------------------------------------------------------------------*/
/*								    */
/*			MC68000 Cross Assembler			    */
/*								    */
/*		  Copyright 1985 by Brian R. Anderson		    */
/*								    */
/*                 Global variables - April 16, 1991		    */
/*								    */
/*   This program may be copied for personal, non-commercial use    */
/*   only, provided that the above copyright notice is included	    */
/*   on all copies of the source code.  Copying for any other use   */
/*   without the consent of the author is prohibited.		    */
/*								    */
/*------------------------------------------------------------------*/
/*								    */
/*		Originally published (in Modula-2) in		    */
/*	    Dr. Dobb's Journal, April, May, and June 1986.	    */
/*								    */
/*	 AmigaDOS conversion copyright 1991 by Charlie Gibbs.	    */
/*								    */
/*------------------------------------------------------------------*/

#ifdef PRIMARY
#define A68K_GLOBAL
#else
#define A68K_GLOBAL extern
#endif

A68K_GLOBAL char SourceFN[MAXFN];	/* Source file name */
A68K_GLOBAL char HeaderFN[MAXFN];	/* Header file name (-h) */
A68K_GLOBAL char SrecFN[MAXFN];	/* Object file name (-o) */
A68K_GLOBAL char InclList[MAXLINE];	/* List of directories to search (-i) */
A68K_GLOBAL char IdntName[MAXLINE];	/* Program unit name */

struct fs {
    int  fd;		/* File handle */
    char *Buf;		/* Pointer to buffer */
    char *Ptr;		/* Current position in buffer */
    char *Lim;		/* Logical end of buffer */
};
A68K_GLOBAL struct fs In;	/* Input file */
A68K_GLOBAL struct fs Eq;	/* Equate file */
A68K_GLOBAL struct fs List;	/* Listing file */
A68K_GLOBAL struct fs Srec;	/* Object file */

/*	Command-line options	*/

A68K_GLOBAL int DumpSym;	/* -d Dump the symbol table. */
A68K_GLOBAL char DumpSymList[MAXLINE];	/* -d selection list */
A68K_GLOBAL int FwdProc;	/* -f Special processing for forward references */
A68K_GLOBAL int GlobalXREF;	/* -g Make all unknown globals XREFed */
A68K_GLOBAL int SuppList;	/* (neither -l nor -x) Suppress listing file. */
A68K_GLOBAL long DataOffset;	/* -m Offset to small data base (normally 32767) */
A68K_GLOBAL int NoOpt;	/* -n Suppress all optimization. */
A68K_GLOBAL int LnMax;	/* -p Maximum number of lines per page */
A68K_GLOBAL int Quiet;	/* -q Line no. display interval (0 to suppress) */
A68K_GLOBAL int KeepTabs;	/* -t Keep tabs in the listing file. */
A68K_GLOBAL long HashSize;	/* -w Number of entries in the hash table */
A68K_GLOBAL int XrefList;	/* -x Produce a cross-reference listing. */
A68K_GLOBAL int HashStats;	/* -y Display hashing statistics. */
A68K_GLOBAL int DebugStart;	/* -z Debug display starts here. */
A68K_GLOBAL int DebugEnd;	/* -z Debug display ends here. */
A68K_GLOBAL int FpuType;	/* 68881/68882 when enabled (-c68881, MACHINE 68881), else 0 */
A68K_GLOBAL int CpuType;	/* Target CPU id (68000..68080); AMMX needs 68080 */

A68K_GLOBAL char TTLstring[MAXLINE];	/* Title string */

A68K_GLOBAL int  LabLine;		/* Last labeled line number */
A68K_GLOBAL int  LineCount;		/* Source line counter */
A68K_GLOBAL char Line[MAXLINE];	/* Current source line */
A68K_GLOBAL char Label[MAXLINE];	/* Instruction label */
A68K_GLOBAL char OpCode[MAXLINE];	/* Instruction mnemonic */
A68K_GLOBAL char SrcOp[MAXLINE];	/* First (source) operand */
A68K_GLOBAL char DestOp[MAXLINE];	/* Second (destination) operand */
A68K_GLOBAL char ThirdOp[MAXLINE];	/* Extra operand for CAS, CAS2, PACK, UNPK */
A68K_GLOBAL char FourthOp[MAXLINE];	/* Fourth operand (VPERM) */
A68K_GLOBAL int  LabLoc, OpLoc;	/* Label and mnemonic start here */
A68K_GLOBAL int  SrcLoc,
	    DestLoc,
	    ThirdLoc,
	    FourthLoc;		/* Operands start here. */
A68K_GLOBAL int  Dir, PrevDir;	/* Assembler directive */
A68K_GLOBAL int  NumSyms;		/* Number of symbols */
A68K_GLOBAL long ObjOp;		/* OpCode object code */
A68K_GLOBAL long ObjOpX;		/* OpCode extension object code */
A68K_GLOBAL long ObjSrc;		/* Source operand object code */
A68K_GLOBAL long ObjDest;		/* Destination operand object code */
A68K_GLOBAL char ObjString[MAXLINE];	/* String data */
A68K_GLOBAL int  nO, nOx, nS, nD, nX;	/* Length of above components */
A68K_GLOBAL int  PrntAddr;		/* Print AddrCnt on listing. */
A68K_GLOBAL int  MakeHunk;		/* We must make a hunk. */
A68K_GLOBAL int  ListOff;		/* NOLIST is supressing listing lines. */
A68K_GLOBAL int  LnCnt;		/* Number of lines on current page */
A68K_GLOBAL int  PgCnt;		/* Page number */
A68K_GLOBAL long Hunk2;		/* Hunk number (from GetValue) */
A68K_GLOBAL int  DefLine2;		/* Definition line number */
A68K_GLOBAL int  SingleFlag;		/* Expression consists of a single term. */
A68K_GLOBAL int  GotEqur;		/* We have register equates. */
A68K_GLOBAL int  SmallData;		/* Register for small data model (or -1) */
A68K_GLOBAL int  AnyNear;		/* We got at least one NEAR directive. */
A68K_GLOBAL int  FwdShort;		/* Forward reference could be made short. */

A68K_GLOBAL int  Pass2;	/* Pass 2 flag */
A68K_GLOBAL long AddrCnt;	/* Location counter */
A68K_GLOBAL long AddrAdv;	/* Bump AddrCnt by this much. */
A68K_GLOBAL long DupFact;	/* Duplication factor for DCB, 1 otherwise */
A68K_GLOBAL long OrgHigh;	/* Highest address reached if we ORG backwards */
A68K_GLOBAL long OrgSeek;	/* Return here in Srec if we ORG backwards. */
A68K_GLOBAL long EndAddr;	/* END statement transfer address */
A68K_GLOBAL long SectStart;	/* Current section (or portion) starts here. */
A68K_GLOBAL int  SectLine;	/* Line number where section started */
A68K_GLOBAL int  HunkSeq;	/* Hunk sequence number */
A68K_GLOBAL long HunkType;	/* Current hunk type */
A68K_GLOBAL long HunkFlags;	/* Hunk flags (MEMF_FAST or MEMF_CHIP) */
A68K_GLOBAL long CurrHunk;	/* Current hunk number */
A68K_GLOBAL long NextHunk;	/* Next available hunk number */
A68K_GLOBAL long LenPos;	/* Seek position of current hunk length */
A68K_GLOBAL char *LenPtr;	/* Pointer to length if in buffer, else NULL */
A68K_GLOBAL int  InclErrs;	/* Error processing INCLUDE statement(s) */
A68K_GLOBAL int  InnrFMac;	/* An inner file has been read by a user macro. */
A68K_GLOBAL int  OrgFlag;	/* ORG may require object file fixup. */
A68K_GLOBAL int  ROrgFlag;	/* ORG may require object file fixup. */

A68K_GLOBAL int  SFormat;	/* Generate S-record format. */
A68K_GLOBAL long StartAddr;	/* Address that record starts on */
A68K_GLOBAL long TempAddr;	/* Address of where we are now */

A68K_GLOBAL int  IncStart;	/* Start line number of skippable INCLUDE */
A68K_GLOBAL struct InFCtl *IncPtr;	/* Copy of InF for skippable INCLUDE */
struct SkipEnt {		/* Skippable INCLUDE description */
    struct SetFixup *Set1;	/*  Pointer to first SET fixup */
    int Start;			/*  Starting line number of INCLUDE */
    int Finish;			/*  Ending line number of INCLUDE */
    int MCount;			/*  Value of MacCount at end of INCLUDE */
};
struct SetFixup {		/* SET symbol fixup entry */
    struct SymTab *Sym;		/* Pointer to symbol table entry */
    long Val;			/* Fixup value */
    long Hunk;			/* Fixup hunk number */
};
A68K_GLOBAL struct SkipEnt *SkipLim;	/* Logical end of skippable INCLUDEs */
A68K_GLOBAL struct SkipEnt *SkipIdx;	/* Current skippable INCLUDE entry */
A68K_GLOBAL struct SetFixup *SetFixLim;	/* Next available SetFixup */

struct SymTab {				/* Symbol table */
    struct SymTab *Link;	/* Link to next entry in hash chain */
    char *Nam;	/* Pointer to symbol */
    long Val;	/* Value */
    long Hunk;	/* Hunk number (ORed with MEMF_CHIP or MEM_FAST
			if applicable SECTION
		   ~(pointer to symbol) if XREF
		   Pointer to macro text if MACRO		*/
    int  Defn;	/* Line number where defined */
    int  Flags;	/* Flags bits:	0 - XREF
				1 - XDEF
				2 - SET
				3 - MACRO (symbol is preceded by blank)
				4 - SECTION (name preceded by 2 blanks
					and 4-digit hex sequence number)
				5 - register name (EQUR)
				6 - register list (REG)
				7 - PUBLIC (XREF or XDEF will be set) */
    struct Ref *Ref1;	/* Pointer to first reference entry */
};
A68K_GLOBAL struct SymTab *SymStart;	/* The symbol table starts here. */
A68K_GLOBAL struct SymTab *SymLim;	/* The symbol table ends here. */
A68K_GLOBAL struct SymTab *SymCurr;	/* Start of current chunk of data */
A68K_GLOBAL struct SymTab *Sym;	/* ReadSymTab sets this up. */
A68K_GLOBAL struct SymTab *Sect;	/* Current section's entry */
A68K_GLOBAL struct SymTab *SymChunk;	/* Current symbol chunk for NextSym */
A68K_GLOBAL struct SymTab *SymChLim;	/* End of *SymChunk chunk */
A68K_GLOBAL struct SymTab **Hash;	/* Pointer to hash table */
A68K_GLOBAL struct SymTab **SymSort;	/* Symbol sort area */
A68K_GLOBAL int  *HashCount;		/* Hashing summary table */

struct NameChunk {		/* Chunk of labels or macro text */
    struct NameChunk *Link;	/* Link to the next chunk */
    char *Data[CHUNKSIZE-sizeof(struct NameChunk *)];	/* Data area */
};
A68K_GLOBAL struct NameChunk *NameStart;	/* Start of first name chunk */
A68K_GLOBAL char             *NameLim;	/* Next available name entry */
A68K_GLOBAL struct NameChunk *NameCurr;	/* Start of current name chunk */

struct Ref {			/* Reference entry */
    struct Ref *NextRef;	/* Pointer to next reference entry */
    int RefNum[MAXREF];		/* Reference line numbers */
};
A68K_GLOBAL struct Ref *RefLim;	/* Next available reference entry */

struct RelTab {			/* Relocation table entry */
    struct RelTab *Link;	/* Link to the next entry */
    long Offset;		/* Offset to relocatable value */
    long Hunk;			/* Hunk type to relocate relative to */
    int  Size;			/* Size of relocatable value */
};
A68K_GLOBAL struct RelTab *RelStart;	/* Relocation data starts here */
A68K_GLOBAL struct RelTab *RelLim;	/* Relocation data ends here */
A68K_GLOBAL struct RelTab *RelCurr;	/* Start of current chunk of data */
A68K_GLOBAL struct RelTab *RelLast;	/* Last relocation entry added */

struct TermStack {		/* Parser's term stack */
    long value;			/* Value */
    long hunk;			/* Hunk number */
    int  oploc;			/* Location in source statement */
    int  defline;		/* Line number where defined */
};
A68K_GLOBAL struct TermStack *Term;	/* Term stack pointer */

struct OpStack {		/* Parser's operator stack */
    char chr;			/* Operator character */
    int  prec;			/* Precedence */
};
A68K_GLOBAL struct OpStack *Ops;	/* Operator stack pointer */

A68K_GLOBAL char OpPrec[256];	/* Operator precedence look-up table */

A68K_GLOBAL int  InFNum;		/* Current input nesting level */
struct InFCtl {
    long Pos;			/* Current position in input */
    char *UPtr;			/* Current position in user macro or 0 */
    char *NPtr;			/* File name stack pointer */
    int  Line;			/* Current line number in this file */
    int  NArg;			/* Number of macro arguments or -1 */
    int  MCnt;			/* Macro expansion number (for \@) */
};
A68K_GLOBAL struct InFCtl *InF;	/* Macro/include file stack pointer */
A68K_GLOBAL struct InFCtl *LowInF;	/* "Low-water mark" for InF */
A68K_GLOBAL char *Heap2;		/* Secondary heap */
A68K_GLOBAL char *NextFNS;		/* Next input file path/name */
A68K_GLOBAL char *High2;		/* Secondary high-water mark */
A68K_GLOBAL char *Low2;		/* Low limit from top of heap */

A68K_GLOBAL int  OuterMac;		/* Level number of outermost macro */
A68K_GLOBAL int  MacCount;		/* Number of macros expanded */
A68K_GLOBAL int  SkipNest;		/* Skipped IF/ENDC nesting count */
A68K_GLOBAL char MacSize[2];		/* Macro call size ("B", "W", or "L") */

struct OpConfig {		/* Operand configuration */
    long Value;		/* Value */
    long Hunk;		/* Hunk number */
    int  Defn;		/* Line number where defined */
    int  Mode;		/* Addressing mode */
    int  Loc;		/* Location of operand on Line */
    int  Rn;		/* Register number */
    int  Rn2;		/* Second register number */
    int  Xn;		/* Index register number */
    int  Xsize;		/* Size of index */
    int  X;		/* Is index Data or Address reg? */
    int  bfCode;	/* Extension for BFxxxx instructions */
    int  Single; 	/* The operand is a single term. */
    int  Xscale;	/* Index scale value */
    int  IsBn;		/* Base address register is Bn (Apollo), not An */
    int  DRel;		/* sym(A4): small-data displacement (DREL16) */
};
A68K_GLOBAL struct OpConfig Src,
		       Dest,
		       Third,
		       Fourth;	/* Source / dest / extra operands */

A68K_GLOBAL int Size;	/* Size for OpCode */
A68K_GLOBAL int SizeChar;	/* Size suffix letter (B W L S D X P) or 0 */
A68K_GLOBAL int InstSize;	/* Size of instruction, including operands */
A68K_GLOBAL int AdrModeA;	/* Addressing modes for this instruction */
A68K_GLOBAL int AdrModeB;	/*                 ditto                 */
A68K_GLOBAL int AdrModeC;	/*                 ditto                 */
A68K_GLOBAL int Op;		/* Raw bit pattern for OpCode */

A68K_GLOBAL struct FwdBr {	/* Forward branch optimization candidates */
    long Loc;		/* Location of Bcc instruction */
    struct SymTab *FwdSym;	/* Pointer to target label entry */
    int  Line;		/* Line number (copied to FwdTable if OK) */
} FwdBranch[64];
A68K_GLOBAL struct FwdBr *FwdLim1;	/* Logical end of FwdBranch */
A68K_GLOBAL struct SymTab *FwdBranchFix[128]; /* Symbol table entries to fix */
A68K_GLOBAL struct SymTab **FwdFixLimit;	/* Logical end of fixup table */

struct FwdTable {
    struct FwdTable *Link;
    int FwdLine[(FWDSIZE-sizeof(struct FwdTable *)) / sizeof (int)];
};
A68K_GLOBAL struct FwdTable *FwdStart;	/* Start of first chunk */
A68K_GLOBAL int             *FwdLim2;	/* Next available entry */
A68K_GLOBAL struct FwdTable *FwdCurr;	/* Start of current chunk */
A68K_GLOBAL int             *FwdPtr;		/* Current position in pass 2 */

A68K_GLOBAL int ErrorCount;

/* Error message tables */
A68K_GLOBAL int ErrLim, ErrCode[ERRMAX], ErrPos[ERRMAX];

/* Prototypes after struct types are complete */
#include "protos.h"
