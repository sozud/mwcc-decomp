// mwccarm b137 CopyPropagation.c's framework (0x591390..0x591F50): 3.0.1's propagateinstructions
// (src/psp/backend/CopyPropagation301.c) over b137's PCode. A candidate also reaches the uses of the
// base register it writes back (a load or store with writeback, 0x591F50) or of every register an
// LDM loads; in the local mode, branches are skipped.
#include "arm/CopyPropagation.h"
#include "compiler/BitVectors.h"
#include "compiler/CompilerTools.h"

CPPropInfo* propinfo; // 0x63A6E4

static PropIsCandidate is_candidate; // 0x62F998
static PropToUse propagatestouse; // 0x62F99C
static PropFinish propagateandfinish; // 0x62F9A0
static SInt32 cp_mask; // 0x62F9A4
int propagated_instructions; // 0x63A198
int recursive_propagation; // 0x63A87C
int number_of_candidates; // 0x63A7AC
Candidate* Candidates; // 0x63BB08
static int* ncandidatesinblock; // 0x63CF7C
static int* firstcandidateinblock; // 0x63A7F4

#define SETBIT(bit, vec) ((vec)[(bit) >> 5] |= 1 << ((bit) & 31))
#define CLEARBIT(bit, vec) ((vec)[(bit) >> 5] &= ~(1 << ((bit) & 31)))
#define GETBIT(bit, vec) (((vec)[(bit) >> 5] >> ((bit) & 31)) & 1)

// 0x591390
static void precomputecandidatecounts(void) {
    PCodeBlock* block;
    PCode* pcode;
    int count;

    ncandidatesinblock = oalloc(sizeof(int) * pcblockcount);
    firstcandidateinblock = oalloc(sizeof(int) * pcblockcount);
    number_of_candidates = 0;
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        firstcandidateinblock[block->blockIndex] = number_of_candidates;
        count = 0;
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (is_candidate(pcode)) {
                number_of_candidates++;
                count++;
            }
        }
        ncandidatesinblock[block->blockIndex] = count;
    }
}

// 0x591F50: a load or store that writes its base register back (a pre- or post-indexed mode, or
// one of these opcodes)
int writesbackbase(PCode* pcode) {
    int op;

    if (!(pcode->flags & 6)) {
        return 0;
    }
    if (pcode->unk2B >= 0x19 && pcode->unk2B <= 0x32) {
        return 1;
    }
    op = pcode->op;
    if ((op >= 0x85 && op <= 0xA2 && ((op - 0x85) & 3) < 2) ||
        (op >= 0xCE && op <= 0xEB && ((op - 0xCE) & 3) < 2) ||
        (op >= 0x187 && op <= 0x190 && ((op - 0x187) & 3) < 2) ||
        (op >= 0x1B0 && op <= 0x1B9 && ((op - 0x1B0) & 3) < 2) ||
        op == 0x1E9 ||
        op == 0x20B) {
        return 1;
    }
    return 0;
}

static void addusesof(Candidate* candidate, int rclass, int reg, UInt32* vec) {
    RegUseOrDef* list;
    RegUseOrDef* newlist;

    for (list = reg_Uses[rclass][reg]; list; list = list->next) {
        if (GETBIT(list->id, vec)) {
            newlist = oalloc(sizeof(RegUseOrDef));
            newlist->id = list->id;
            newlist->next = candidate->list;
            candidate->list = newlist;
        }
    }
}

// 0x591440: each candidate's uses (those it reaches: live after it)
static void computecandidatelist(void) {
    PCodeBlock* block;
    PCode* pcode;
    UseOrDef* def;
    UseOrDef* use;
    RegUseOrDef* list;
    Candidate* candidate;
    UInt32* vec;
    UInt32 mask;
    int defID;
    int useID;
    int r;

    Candidates = oalloc(sizeof(Candidate) * number_of_candidates);
    vec = oalloc(4 * ((number_of_Uses + 31) >> 5));
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (!ncandidatesinblock[block->blockIndex]) {
            continue;
        }
        bitvectorcopy(vec, usedefinfo[block->blockIndex].useout, number_of_Uses);
        candidate = &Candidates
                        [firstcandidateinblock[block->blockIndex] +
                         ncandidatesinblock[block->blockIndex] - 1];
        for (pcode = block->lastPCode; pcode; pcode = pcode->prevPCode) {
            if (!pcode->argCount) {
                continue;
            }
            if (is_candidate(pcode)) {
                candidate->pcode = pcode;
                candidate->list = NULL;
                addusesof(candidate, pcode->args[0].arg, pcode->args[0].data.reg.reg, vec);
                if (writesbackbase(pcode)) {
                    if (pcode->args[1].kind == 2 && (pcode->flags & 2)) {
                        mask = pcode->args[1].data.imm.value;
                        for (r = 0; r < 16; r++) {
                            if (mask & (1 << r)) {
                                addusesof(candidate, 0, r, vec);
                            }
                        }
                    } else {
                        addusesof(candidate, pcode->args[1].arg, pcode->args[1].data.reg.reg, vec);
                    }
                }
                candidate--;
            }
            for (def = &Defs[defID = pcode->defID]; defID < number_of_Defs && def->pcode == pcode;
                 def++, defID++) {
                if (def->kind == 0) {
                    for (list = reg_Uses[def->arg][def->u.reg]; list; list = list->next) {
                        CLEARBIT(list->id, vec);
                    }
                }
            }
            for (use = &Uses[useID = pcode->useID]; useID < number_of_Uses && use->pcode == pcode;
                 use++, useID++) {
                if (use->kind == 0) {
                    SETBIT(useID, vec);
                }
            }
        }
    }
}

// 0x591770
static void allocatepropinfo(void) {
    CPPropInfo* info;
    int i;

    propinfo = oalloc(sizeof(CPPropInfo) * pcblockcount);
    for (i = 0, info = propinfo; i < pcblockcount; i++, info++) {
        info->gen = oalloc(4 * ((number_of_candidates + 31) >> 5));
        info->kill = oalloc(4 * ((number_of_candidates + 31) >> 5));
        info->in = oalloc(4 * ((number_of_candidates + 31) >> 5));
        info->out = oalloc(4 * ((number_of_candidates + 31) >> 5));
    }
}

// 0x591820: each block's candidates (gen) and those its writes kill (local: of class 0 only, and
// branches are skipped)
static void computelocalpropinfo(Boolean localflag) {
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    PCodeArg* cop;
    CPPropInfo* info;
    PCode* cand;
    int index;
    int i;
    int c;
    int j;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        info = &propinfo[block->blockIndex];
        bitvectorinitialize(info->gen, number_of_candidates, 0);
        bitvectorinitialize(info->kill, number_of_candidates, 0);
        index = firstcandidateinblock[block->blockIndex];
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (localflag && (pcode->flags & 1)) {
                continue;
            }
            if (!pcode->argCount) {
                continue;
            }
            for (i = pcode->argCount, op = pcode->args; i--; op++) {
                if (op->kind != 0 || (localflag && op->arg != 0) || !(op->data.reg.effect & 2)) {
                    continue;
                }
                for (c = 0; c < number_of_candidates; c++) {
                    cand = Candidates[c].pcode;
                    for (j = 0, cop = cand->args; j < cand->argCount; j++, cop++) {
                        if (cop->kind == 0 && (localflag ? cop->arg == 0 : cop->arg == op->arg)) {
                            if (cop->data.reg.reg == op->data.reg.reg) {
                                if (cand->block == block) {
                                    CLEARBIT(c, info->gen);
                                } else {
                                    SETBIT(c, info->kill);
                                }
                                break;
                            }
                        } else if (!localflag && j == 0) {
                            break;
                        }
                    }
                }
            }
            if (is_candidate(pcode)) {
                SETBIT(index, info->gen);
                index++;
            }
        }
    }
}

// 0x591BC0: the candidates available on entry to each block (forward, intersecting)
static void computeglobalpropinfo(void) {
    CPPropInfo* info;
    PCodeBlock* block;
    PCLink* preds;
    UInt32* kill;
    UInt32* out;
    UInt32* in;
    UInt32* gen;
    UInt32 val;
    int bitvecsize;
    int changed;
    int i;
    int j;

    bitvecsize = (number_of_candidates + 31) >> 5;
    info = &propinfo[pcbasicblocks->blockIndex];
    bitvectorinitialize(info->in, number_of_candidates, 0);
    bitvectorcopy(info->out, info->gen, number_of_candidates);
    for (block = pcbasicblocks->nextBlock; block; block = block->nextBlock) {
        info = &propinfo[block->blockIndex];
        out = info->out;
        kill = info->kill;
        for (i = 0; i < bitvecsize; i++) {
            *out++ = ~*kill++;
        }
    }
    do {
        changed = 0;
        for (i = 0; i < pcblockcount; i++) {
            if (!(block = depthfirstordering[i])) {
                continue;
            }
            info = &propinfo[block->blockIndex];
            if ((preds = block->predecessors)) {
                bitvectorcopy(
                    info->in, propinfo[preds->from->blockIndex].out, number_of_candidates
                );
                for (preds = preds->nextPred; preds; preds = preds->nextPred) {
                    bitvectorintersect(
                        info->in, propinfo[preds->from->blockIndex].out, number_of_candidates
                    );
                }
            }
            out = info->out;
            in = info->in;
            gen = info->gen;
            kill = info->kill;
            for (j = 0; j < bitvecsize; j++) {
                val = *gen | (*in & ~*kill);
                if (val != *out) {
                    *out = val;
                    changed = 1;
                }
                gen++;
                in++;
                out++;
                kill++;
            }
        }
    } while (changed);
}

// 0x591DD0: a candidate goes when no flag forbids it and it propagates to all its uses
static int canpropagate(int id) {
    RegUseOrDef* list;
    PCode* pcode = Candidates[id].pcode;

    if (cp_mask && (pcode->flags & (UInt64)(long long)cp_mask)) {
        return 0;
    }
    for (list = Candidates[id].list; list; list = list->next) {
        if (!propagatestouse(id, list->id)) {
            return 0;
        }
    }
    return 1;
}

// 0x591E40
static void propagatecandidates(void) {
    int i;

    for (i = 0; i < number_of_candidates; i++) {
        if (canpropagate(i)) {
            propagateandfinish(i);
        }
    }
}

// 0x591E80
void propagateinstructions(Object* proc, Propagation* config, int passCount, Boolean localflag) {
    is_candidate = config->iscandidate;
    propagatestouse = config->touse;
    propagateandfinish = config->finish;
    cp_mask = config->candmask;
    propagated_instructions = 0;
    while (1) {
        recursive_propagation = 0;
        precomputecandidatecounts();
        if (number_of_candidates <= 0) {
            freeoheap();
            if (config->computesUseDefChains) {
                computeusedefchains(0);
            }
            return;
        }
        computeusedefchains(0);
        computecandidatelist();
        allocatepropinfo();
        computelocalpropinfo(localflag);
        computedepthfirstordering();
        computeglobalpropinfo();
        propagatecandidates();
        if (--passCount == 0 || !recursive_propagation) {
            break;
        }
        freeoheap();
    }
    if (!config->computesUseDefChains) {
        freeoheap();
    }
}
