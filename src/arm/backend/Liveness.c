#include "arm/Liveness.h"
#include "compiler/BitVectors.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"

extern int is_scratch_register(RegClass rclass, int reg); // Registers.c

// mwccarm b137 register liveness (0x4F7A00..0x4F8160): 3.0.1's (src/psp/backend/Liveness.c) over
// one register class and b137's PCode.

ClassLiveness liveness[RegClassMax];

extern SInt32 used_virtual_registers[RegClassMax];
extern PCodeBlock* b137_data_0063A728; // the epilogue? its chain's last block is the exit
ExitLiveList* exitlive; // registers live at function exit

// 0x4F7A00 (CodeGen.c): the registers live at the function's exit
void b137_func_004F7A00(ExitLiveList* list) {
    exitlive = list;
}

// the per-block sets of one register class, all clear
void allocate_liveness(char rclass) {
    BlockLiveness* bl;
    SInt32 i;
    SInt32 size;
    SInt32 n;

    n = used_virtual_registers[rclass];
    liveness[rclass].n = n;
    liveness[rclass].blocks = oalloc(pcblockcount * sizeof(BlockLiveness));
    size = ((UInt32)(n + 31) >> 5) * 4;
    liveness[rclass].current = oalloc(size);
    for (i = 0; i < pcblockcount; i++) {
        bl = &liveness[rclass].blocks[i];
        bitvectorinitialize(bl->use = oalloc(size), n, 0);
        bitvectorinitialize(bl->def = oalloc(size), n, 0);
        bitvectorinitialize(bl->livein = oalloc(size), n, 0);
        bitvectorinitialize(bl->liveout = oalloc(size), n, 0);
    }
}

// per-block use (read before written) and def (written before read) sets, for one register class
// or, with -1, all of them
void compute_use_def(char rclass) {
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    SInt32 k;
    BlockLiveness* bl;
    SInt32 reg;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 &&
                    (rclass == -1 || op->arg == rclass) &&
                    (op->data.reg.effect & 1)) {
                    reg = op->data.reg.reg;
                    bl = &liveness[op->arg].blocks[block->blockIndex];
                    if (!((bl->def[reg >> 5] >> (reg & 31)) & 1)) {
                        bl->use[reg >> 5] |= 1 << (reg & 31);
                    }
                }
            }
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 &&
                    (rclass == -1 || op->arg == rclass) &&
                    (op->data.reg.effect & 2)) {
                    reg = op->data.reg.reg;
                    bl = &liveness[op->arg].blocks[block->blockIndex];
                    if (!((bl->use[reg >> 5] >> (reg & 31)) & 1)) {
                        bl->def[reg >> 5] |= 1 << (reg & 31);
                    }
                }
            }
        }
    }
}

// solve liveness for one register class (backwards, to a fixed point)
void solve_liveness(char rclass) {
    SInt32 reg;
    ClassLiveness* cl;
    BlockLiveness* blocks;
    BlockLiveness* bl;
    UInt32 n;
    UInt32 words;
    UInt32 i;
    UInt32 w;
    SInt32 k;
    SInt32 changed;
    UInt32 v;
    PCodeBlock* block;
    PCLink* s;
    UInt32* in;
    UInt32* out;
    UInt32* use;
    UInt32* def;

    cl = &liveness[rclass];
    n = cl->n;
    blocks = cl->blocks;
    words = (n + 31) >> 5;
    do {
        changed = 0;
        for (i = pcblockcount; i;) {
            i--;
            block = depthfirstordering[i];
            if (!block) {
                continue;
            }
            bl = &blocks[block->blockIndex];
            if ((s = block->successors)) {
                bitvectorcopy(bl->liveout, blocks[s->block->blockIndex].livein, n);
                for (s = s->nextLink; s; s = s->nextLink) {
                    bitvectorunion(bl->liveout, blocks[s->block->blockIndex].livein, n);
                }
            } else {
                for (k = 0; k < exitlive->count; k++) {
                    if (rclass == exitlive->entries[k].rclass) {
                        reg = exitlive->entries[k].reg;
                        liveness[rclass].blocks[block->blockIndex].liveout[reg >> 5] |= 1 << reg;
                    }
                }
            }
            out = bl->liveout;
            in = bl->livein;
            use = bl->use;
            def = bl->def;
            for (w = 0; w < words; w++, in++, out++, use++, def++) {
                v = (~*def & *out) | *use;
                if (v != *in) {
                    *in = v;
                    changed = 1;
                }
            }
        }
    } while (changed);
}

typedef struct BlockFlagFlow {
    SInt32 gen; // a 0x400 instruction with no 0x200 before it
    SInt32 kill; // a 0x200 instruction with no 0x400 before it
    SInt32 in;
    SInt32 out;
} BlockFlagFlow;

// one-bit backward dataflow over the 0x400/0x200 instruction flags; marks blocks (0x40) and 0x200
// instructions (0x800) that can reach a 0x400 one
void compute_flag_flow(void) {
    BlockFlagFlow* info;
    BlockFlagFlow* bi;
    PCodeBlock* block;
    PCode* pcode;
    PCLink* s;
    SInt32 changed;
    UInt32 i;
    SInt32 v;
    SInt32 live;

    info = oalloc(pcblockcount * sizeof(BlockFlagFlow));
    memclrw(info, pcblockcount * sizeof(BlockFlagFlow));
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        bi = &info[block->blockIndex];
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if ((pcode->flags & 0x400) && !bi->kill) {
                bi->gen = 1;
            }
            if ((pcode->flags & 0x200) && !bi->gen) {
                bi->kill = 1;
            }
        }
    }

    do {
        changed = 0;
        i = pcblockcount;
        while (i) {
            i--;
            block = depthfirstordering[i];
            if (block) {
                bi = &info[block->blockIndex];
                s = block->successors;
                if (s) {
                    bi->out = info[s->block->blockIndex].in;
                    for (s = s->nextLink; s; s = s->nextLink) {
                        bi->out |= info[s->block->blockIndex].in;
                    }
                }
                v = ((bi->kill == 0) & bi->out) | bi->gen;
                if (v != bi->in) {
                    bi->in = v;
                    changed = 1;
                }
            }
        }
    } while (changed);

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        live = info[block->blockIndex].out;
        if (live) {
            block->flags |= 0x40;
        } else {
            block->flags &= ~0x40;
        }
        for (pcode = block->lastPCode; pcode; pcode = pcode->prevPCode) {
            if (pcode->flags & 0x200) {
                if (live) {
                    pcode->flags |= 0x800;
                } else {
                    pcode->flags &= ~0x800;
                }
                live = 0;
            }
            if (pcode->flags & 0x400) {
                live = 1;
            }
        }
    }
}

// compute use/def/live-in/live-out of every block for every register class
void compute_liveness(void) {
    RegClass rclass;
    PCodeBlock* block;
    SInt32 i;
    SInt32 reg;

    computedepthfirstordering();
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        allocate_liveness(rclass);
    }
    compute_use_def(-1);
    for (block = b137_data_0063A728; block->nextBlock; block = block->nextBlock) {}
    for (i = 0; i < exitlive->count; i++) {
        reg = exitlive->entries[i].reg;
        liveness[exitlive->entries[i].rclass].blocks[block->blockIndex].use[reg >> 5] |= 1 << reg;
    }
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        solve_liveness(rclass);
    }
    compute_flag_flow();
}

// start a backwards walk of a block: current = live-out
void init_live_registers(PCodeBlock* block) {
    RegClass rclass;
    ClassLiveness* cl;

    for (rclass = 0, cl = liveness; rclass < RegClassMax; rclass++, cl++) {
        bitvectorcopy(cl->current, cl->blocks[block->blockIndex].liveout, cl->n);
    }
}

// step the live sets backwards over pcode: kill its results, add its operands
void update_live_registers(PCode* pcode) {
    PCodeArg* op;
    SInt32 k;
    SInt32 rclass;
    SInt32 reg;

    for (op = pcode->args, k = pcode->argCount; k--; op++) {
        if (op->kind == 0 && (op->data.reg.effect & 2)) {
            reg = op->data.reg.reg;
            rclass = (SInt8)op->arg;
            liveness[rclass].current[reg >> 5] &= ~(1UL << (reg & 31));
        }
    }
    for (op = pcode->args, k = pcode->argCount; k--; op++) {
        if (op->kind == 0 && (op->data.reg.effect & 1)) {
            reg = op->data.reg.reg;
            rclass = (SInt8)op->arg;
            liveness[rclass].current[reg >> 5] |= 1UL << (reg & 31);
        }
    }
}

// 0x4F8160: an instruction none of whose results is live (and that has no other effect); one in
// an unreachable block is dead whatever it does not do
int dead_pcode(PCode* pcode) {
    PCodeArg* op;
    SInt32 k;
    SInt32 reg;

    if (pcode->flags & 0x14098D) {
        return 0;
    }
    if (!pcode->block) {
        CError_Internal("LiveRegisters.c", 553);
    }
    if (pcode->block->flags & 3) {
        return 0;
    }
    if (!pcode->block->predecessors) {
        return 1;
    }
    for (op = pcode->args, k = pcode->argCount; k--; op++) {
        if (op->kind == 0 && (op->data.reg.effect & 2)) {
            reg = op->data.reg.reg;
            if ((liveness[(SInt8)op->arg].current[reg >> 5] >> (reg & 31)) & 1) {
                return 0;
            }
            if (!is_scratch_register((SInt8)op->arg, reg) && copts.optimization_level <= 0) {
                return 0;
            }
        }
    }
    return 1;
}

// 0x4F8260 (build_interference_graph): compute_liveness for one register class
void b137_func_004F8260(char rclass) {
    PCodeBlock* block;
    SInt32 i;
    SInt32 reg;

    computedepthfirstordering();
    allocate_liveness(rclass);
    compute_use_def(rclass);
    for (block = b137_data_0063A728; block->nextBlock; block = block->nextBlock) {}
    for (i = 0; i < exitlive->count; i++) {
        if (rclass == exitlive->entries[i].rclass) {
            reg = exitlive->entries[i].reg;
            liveness[rclass].blocks[block->blockIndex].use[reg >> 5] |= 1 << reg;
        }
    }
    solve_liveness(rclass);
    compute_flag_flow();
}
