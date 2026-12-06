#ifndef ARM_PEEPHOLE_H
#define ARM_PEEPHOLE_H

// mwccarm b137's peephole (Peephole.c, 0x50B800..0x50BC40; the patterns in PeepholePatterns.c).
// The framework is mwccpsp 3.0.1's (src/psp/backend/Peephole.c) over b137's PCode: a list of
// patterns per opcode, run over each block from its last instruction back, every register use
// knowing the instruction that defines it in the block.
#include "arm/PCode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*PeepholePattern)(PCode* pc);

typedef struct PeepholeFunc {
    struct PeepholeFunc* next;
    PeepholePattern func;
} PeepholeFunc;

// the instruction that defines a register operand in the block, set on the operand by the
// driver (the data after its register number), or peephole_nodef: defined before the block
#define DEFPCODE(op) (*(PCode**)&(op)->data.imm.obj)

extern PCode* peephole_nodef;

extern void install_pattern(SInt16 op, PeepholePattern func);
extern int defined_between(PCode* a, PCode* b, PCodeArg* reg);
extern int used_between(PCode* a, PCode* b, PCodeArg* reg);
extern PCode* prev_flag_setter(PCode* pc);
extern void peephole(Object* func);

// PeepholePatterns.c: installs the patterns
extern void install_peephole_patterns(void);

#ifdef __cplusplus
}
#endif

#endif
