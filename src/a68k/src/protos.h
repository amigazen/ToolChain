/*------------------------------------------------------------------*/
/*								    */
/*		Forward declarations for all A68k functions	    */
/*								    */
/*   Always provides ANSI prototypes so SAS/C and other compilers   */
/*   do not warn about missing prototypes.			    */
/*								    */
/*------------------------------------------------------------------*/

#ifndef A68K_PROTOS_H
#define A68K_PROTOS_H

/* Included from A68kglb.h after struct fs / OpConfig / SymTab are defined. */

/*----- A68kmain.c -----*/
void main(int argc, char **argv);
int getfilename(char *name, char *arg, char *desc, int needit);
int checkswitch(char *sw, char *name);
void defaultfile(char *name, char *ext);
int checkdupfile(char *name1, char *desc1, char *name2, char *desc2);
void startpass(char pchar, long maxheap2);
void quit_cleanup(char *s);

/*----- Adirect.c -----*/
int ObjDir(int dummy);
void DoSection(char *name, int nameloc, char *type, int typeloc,
	       char *flags, int flagloc);

/*----- Codegen.c -----*/
void GetObjectCode(int dummy);
void PackFwdBranch(int dummy);
int GetInstModeSize(int Mode);

/*----- Fpu.c -----*/
void GenFPU(int dummy);
int FpuEnabled(void);
int FpuParseOperand(char *ucoper, struct OpConfig *op);
void Gen080(int dummy);

/*----- Ammx.c -----*/
void GenAMMX(int dummy);
int AmmxDataIndex(char *name);
int AmmxAddrIndex(char *name, int *is_b);

/*----- Opcodes.c -----*/
int Instructions(int loc);

/*----- Operands.c -----*/
int GetArgs(char *name);
void EffAdr(struct OpConfig *EA, int Bad);
void OperExt(struct OpConfig *EA);
int bfEncode(char *bfDef);
void GetOperand(char *oper, struct OpConfig *op, int pcconv);
int GetMultReg(char *oper, int loc);
int GetAReg(char *op, int len, int loc);
int IsRegister(char *op, int len);

/*----- Symtab.c -----*/
int OpenIncl(char *name, char *dirlist);
int fncopy(char *name, char *arg, char *desc);
int LineParts(int dummy);
void GetMacLine(int dummy);
int GetLine(int dummy);
void SubArgs(int dummy);
void GetParts(int dummy);
void ShowFile(int newline);
void ShowLine(int i);
char *GetField(char *s, char *d);
long GetValue(char *operand, int loc);
void CondCalc(int newprec);
int IsOperator(char *o);
long CalcValue(char *operand, int loc);
void AddSymTab(char *label, long value, long hunk, int line, int flags);
char *AddName(char *name, int macflag);
int ReadSymTab(char *label);
struct SymTab **HashIt(char *label);
struct SymTab *NextSym(struct SymTab *sym);
void AddRef(int linenum);
int CountNest(char *s);
void Heap2Space(int n);
void ParseSpace(int n);

/*----- A68kmisc.c -----*/
long AddrBndW(long v);
long AddrBndL(long v);
void WriteListLine(struct fs *f);
void WriteSymTab(struct fs *f);
void CheckPage(struct fs *f, int xhdr);
void StartSrec(struct fs *f, char *idntname);
void WriteSrecLine(struct fs *f);
void AppendSdata(long Data, int n);
void FixOrg(int dummy);
void DumpSdata(struct fs *f);
void PutRel(long addr, long hunk, int size);
void DumpRel(struct fs *f);
void DbgSetFile(char *name);
void DbgAddLine(long line);
void DbgFlush(struct fs *f);
void EndSdata(struct fs *f, long addr);
void DumpName(struct fs *f, char *name, long flags);
void LongPut(struct fs *f, long data, int length);
int xopen(char *name, struct fs *f, char *desc);
void xputs(struct fs *f, char *s);
void xputl(struct fs *f, long data);
void xputc(char bval, struct fs *f);
void xclose(struct fs *f);
void xwrite(struct fs *f);
void Error(int pos, int errornum);
void DisplayLine(int dummy);

/*----- wb_parse.c -----*/
void _wb_parse(void);

#endif /* A68K_PROTOS_H */
