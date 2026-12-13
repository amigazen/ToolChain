/*
 * m68krun_conf.h - Musashi configuration for m68krun.
 *
 * Selected with -DMUSASHI_CNF='"m68krun_conf.h"' so the stock
 * m68kconf.h stays untouched: take its defaults, then enable the
 * per-instruction hook m68krun uses to stop at its sentinel addresses.
 */
#ifndef M68KRUN_CONF_H
#define M68KRUN_CONF_H

#include "m68kconf.h"

#undef  M68K_INSTRUCTION_HOOK
#define M68K_INSTRUCTION_HOOK       M68K_OPT_SPECIFY_HANDLER
#undef  M68K_INSTRUCTION_CALLBACK
#define M68K_INSTRUCTION_CALLBACK(pc) m68krun_instr_hook(pc)

void m68krun_instr_hook(unsigned int pc);

#endif
