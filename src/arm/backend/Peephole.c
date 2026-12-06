// mwccarm b137's peephole framework (0x50B800..0x50BC40; the unit's name is not known): mwccpsp
// 3.0.1's (src/psp/backend/Peephole.c) over b137's PCode and its one register class.
//
// CodeGen_Generator runs it with optimization after coalescing, after the expansion into ARM or
// Thumb instructions, and after coloring. Each pass installs the patterns (PeepholePatterns.c,
// which picks them by the instruction set and the processor), computes the liveness, then for
// every block with instructions (not the prologue or epilogue: flags 0x180) finds the defining
// instruction of every register use and runs the patterns from the last instruction back until
// none applies. A pattern returns 1 when it changed the code; if it deleted the instruction the
// walk goes on before it, else its patterns run again.
#include "arm/Liveness.h"
#include "arm/Peephole.h"
#include "compiler/CompilerTools.h"

extern SInt32 used_virtual_registers[RegClassMax];
extern void b137_func_00559C30(void); // Alias.c: gathers the alias information

PCode* peephole_nodef; // stands for "defined before the block"
static PCode** defininginstruction[RegClassMax]; // per class and register
static PeepholeFunc* patterns[OPCODE_MAX]; // per opcode

// 0x50B800: the tables of defining instructions
static void init_defining_instructions(void) {
    RegClass rclass;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        defininginstruction[rclass] = oalloc(used_virtual_registers[rclass] * sizeof(PCode*));
    }
    peephole_nodef = makepcode(PC_NOP);
}

// 0x50B850: every register use in the block learns its defining instruction
static void find_defining_instructions(PCodeBlock* block) {
    RegClass rclass;
    int i;
    int n;
    PCode** defs;
    PCode* nodef;
    PCode* pc;
    PCodeArg* op;

    nodef = peephole_nodef;
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        n = used_virtual_registers[rclass];
        defs = defininginstruction[rclass];
        for (i = 0; i < n; i++) {
            defs[i] = nodef;
        }
    }
    for (pc = block->firstPCode; pc; pc = pc->nextPCode) {
        n = pc->argCount;
        for (i = 0, op = pc->args; i < n; i++, op++) {
            if (op->kind == 0 && (op->data.reg.effect & 1)) {
                DEFPCODE(&pc->args[i]) = defininginstruction[op->arg][op->data.reg.reg];
            }
        }
        for (i = 0, op = pc->args; i < n; i++, op++) {
            if (op->kind == 0 && (op->data.reg.effect & 2)) {
                defininginstruction[op->arg][op->data.reg.reg] = pc;
            }
        }
    }
}

// 0x50B980: is the register defined by an instruction after b and before a?
int defined_between(PCode* a, PCode* b, PCodeArg* reg) {
    PCode* pc;
    PCodeArg* op;
    int n;

    for (pc = a->prevPCode; pc != b; pc = pc->prevPCode) {
        for (op = pc->args, n = pc->argCount; n--; op++) {
            if (op->kind == reg->kind &&
                op->data.reg.reg == reg->data.reg.reg &&
                op->arg == reg->arg &&
                (op->data.reg.effect & 2)) {
                return 1;
            }
        }
    }
    return 0;
}

// 0x50B9F0: ... used by one? (b may be before the block: then up to its start)
int used_between(PCode* a, PCode* b, PCodeArg* reg) {
    PCode* pc;
    PCodeArg* op;
    int n;

    for (pc = a->prevPCode; pc && pc != b; pc = pc->prevPCode) {
        for (op = pc->args, n = pc->argCount; n--; op++) {
            if (op->kind == reg->kind &&
                op->data.reg.reg == reg->data.reg.reg &&
                op->arg == reg->arg &&
                (op->data.reg.effect & 1)) {
                return 1;
            }
        }
    }
    return 0;
}

// 0x50BA70: the nearest instruction before pc that sets the condition codes (flag 0x200)
PCode* prev_flag_setter(PCode* pc) {
    PCode* p;

    for (p = pc->prevPCode; p; p = p->prevPCode) {
        if (p->flags & 0x200) {
            return p;
        }
    }
    return NULL;
}

// 0x50BAA0: runs the patterns over a block, last instruction first; a dead instruction is deleted
static int peephole_block(PCodeBlock* block) {
    PeepholeFunc* p;
    PCode* pc;
    int changed;

    changed = 0;
    init_live_registers(block);
    for (pc = block->lastPCode; pc; pc = pc->prevPCode) {
        if (pc->block) {
            if (!dead_pcode(pc)) {
                for (p = patterns[pc->op]; p;) {
                    if (p->func(pc)) {
                        changed = 1;
                        if (!pc->block) {
                            break;
                        }
                        p = patterns[pc->op];
                    } else {
                        p = p->next;
                    }
                }
                if (pc->block) {
                    update_live_registers(pc);
                }
            } else {
                deletepcode(pc);
            }
        }
    }
    return changed;
}

// 0x50BB30
void install_pattern(SInt16 op, PeepholePattern func) {
    PeepholeFunc* p;

    p = oalloc(sizeof(PeepholeFunc));
    p->func = func;
    p->next = patterns[op];
    patterns[op] = p;
}

// 0x50BB60: the peephole pass
void peephole(Object* func) {
    int i;
    PCodeBlock* block;

    b137_func_00559C30();
    init_defining_instructions();
    for (i = 0; i < OPCODE_MAX; i++) {
        patterns[i] = NULL;
    }
    install_peephole_patterns();
    compute_liveness();
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (!(block->flags & 0x180) && block->pcodeCount) {
            do {
                find_defining_instructions(block);
            } while (peephole_block(block));
        }
    }
    freeoheap();
}
