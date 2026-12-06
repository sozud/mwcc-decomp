// mwccarm b137's branch optimizations (0x502420..0x503EC0; no assert names the file). Written so far:
// the folding of the soft-float comparisons, which runs at every optimization level
// (b137_func_00503D70): a call of a comparison routine (_feq, _dls, ...) leaves the condition codes
// set, so `call _fXX; cmp r0, #0; beq/bne L` becomes `call _fXX; b<cond> L`.
// The optimizing passes follow mergeadjacentblocks (branchoptimizations, 0x503D90).
#include "arm/PCode.h"
#include "arm/Opcodes.h"
#include "arm/PCodeInfo.h"
#include "compiler/CMangler.h"
#include "compiler/objects.h"
#include <string.h>
extern Boolean canmergeblocks(PCodeBlock* from, PCodeBlock* to); // PCode.c
extern void mergeblocks(PCodeBlock* from, PCodeBlock* to);

extern Boolean b137_data_0063D594; // Thumb

// 0x5039C0: does the call go to a comparison routine, and which condition does it leave set?
static Boolean compare_routine_cond(PCode* call, UInt8* cond) {
    PCodeArg op;
    Boolean result;
    char* name;

    op = call->args[0];
    result = 0;
    if (op.kind == 4) {
        name = op.data.mem.obj->name->name;
        if (!strcmp(name, "_feq") || !strcmp(name, "_deq")) {
            result = 1;
            *cond = COND_EQ;
        } else if (!strcmp(name, "_fneq") || !strcmp(name, "_dneq")) {
            result = 1;
            *cond = COND_NE;
        } else if (!strcmp(name, "_fgeq") || !strcmp(name, "_dgeq")) {
            result = 1;
            *cond = COND_HS;
        } else if (!strcmp(name, "_fgr") || !strcmp(name, "_dgr")) {
            result = 1;
            *cond = COND_HI;
        } else if (!strcmp(name, "_fleq") || !strcmp(name, "_dleq")) {
            result = 1;
            *cond = COND_LS;
        } else if (!strcmp(name, "_fls") || !strcmp(name, "_dls")) {
            result = 1;
            *cond = COND_LO;
        }
    }
    return result;
}

// the first instruction after pcode, the last of its block: in the next block that has one
static inline PCode* next_instruction(PCodeBlock* block, PCode* pcode) {
    PCodeBlock* succ;
    PCode* next;

    if (block->lastPCode != pcode) {
        return pcode->nextPCode;
    }
    succ = block->successors->block;
    next = NULL;
    while (succ && !next) {
        if (!(next = succ->firstPCode)) {
            succ = succ->successors->block;
        }
    }
    return next;
}

// the branch on `cmp r0, #0` after the call takes the routine's condition (beq: its negation, which
// it returns)
static inline Boolean fold_branch(PCode* cmp, PCode* branch, UInt8 cond) {
    Boolean negate;

    negate = 0;
    if (branch->cond == COND_EQ) {
        negate = 1;
    }
    deletepcode(cmp);
    if (negate) {
        switch (cond) {
            case COND_EQ:
                branch->cond = COND_NE;
                break;
            case COND_NE:
                branch->cond = COND_EQ;
                break;
            case COND_HS:
                branch->cond = COND_LO;
                break;
            case COND_LO:
                branch->cond = COND_HS;
                break;
            case COND_HI:
                branch->cond = COND_LS;
                break;
            case COND_LS:
                branch->cond = COND_HI;
                break;
        }
    } else {
        branch->cond = cond;
    }
    return negate;
}

// 0x503B30: ARM
static void fold_compare_calls(void) {
    PCodeBlock* block;
    PCode* pcode;
    PCode* cmp;
    PCode* branch;
    UInt8 cond;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->op != PC_CALL_2 || !compare_routine_cond(pcode, &cond)) {
                continue;
            }
            cmp = next_instruction(block, pcode);
            if (!cmp ||
                cmp->op != PC_CMP ||
                cmp->args[0].kind != 0 ||
                cmp->args[0].data.reg.reg != 0) {
                continue;
            }
            branch = cmp->nextPCode;
            if (!branch || branch->op != PC_B) {
                continue;
            }
            if (branch->cond != COND_EQ && branch->cond != COND_NE) {
                continue;
            }
            fold_branch(cmp, branch, cond);
        }
    }
}

// 0x503C40: Thumb; anything but a beq or bne after the cmp, or a bne folded, ends the block's scan
static void fold_compare_calls_thumb(void) {
    PCodeBlock* block;
    PCode* pcode;
    PCode* cmp;
    PCode* branch;
    UInt8 cond;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->op != PC_T_CALL || !compare_routine_cond(pcode, &cond)) {
                continue;
            }
            cmp = next_instruction(block, pcode);
            if (!cmp ||
                cmp->op != PC_T_CMP ||
                cmp->args[0].kind != 0 ||
                cmp->args[0].data.reg.reg != 0) {
                continue;
            }
            branch = cmp->nextPCode;
            if (!branch) {
                continue;
            }
            if (branch->op != PC_T_B || (branch->cond != COND_EQ && branch->cond != COND_NE)) {
                break;
            }
            if (!fold_branch(cmp, branch, cond)) {
                break;
            }
        }
    }
}

// 0x503D70
void b137_func_00503D70(void) {
    if (b137_data_0063D594) {
        fold_compare_calls_thumb();
    } else {
        fold_compare_calls();
    }
}

extern Boolean b137_data_00616B20; // the flow graph changed

// 0x502420 (optimization level 2 and up, after instruction selection): a block joins the one before
// it when nothing branches into it, neither is special, the two hold fewer than 100 instructions
// together and they want the same alignment
void mergeadjacentblocks(void) {
    PCodeBlock* block;
    PCodeBlock* prev;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if ((prev = block->prevBlock) &&
            canmergeblocks(prev, block) &&
            !(prev->flags & 0x111) &&
            !(block->flags & 0x112) &&
            block->pcodeCount + prev->pcodeCount < 100 &&
            prev->align == block->align) {
            mergeblocks(prev, block);
            b137_data_00616B20 = 1;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// The branch optimizations of optimizing compiles (0x502400..0x503880, 0x503D90): conditional
// execution in place of short branches over code, head and tail merging, dead and empty blocks,
// branch chains, and branches to the epilogue replaced by a copy of it.

extern Boolean b137_data_0063D776; // copts.optimizesize (longer conditional runs)
extern UInt8 b137_data_0063D775; // the optimization level
extern Boolean b137_data_0063D595; // copts: no branch-to-epilogue copies
extern Boolean b137_data_0063D59C; // print the PCode after each pass
extern Object* b137_data_0063A7B0; // the function being compiled
extern PCodeBlock* b137_data_0063A728; // the epilogue block
extern void b137_func_00505330(char* name, char* title); // lists the PCode (PCodeListing)

extern int is_location_independent(PCode* pcode); // PCodeInfo.c
extern int defined_between(PCode* a, PCode* b, PCodeArg* reg); // Peephole.c
extern int used_between(PCode* a, PCode* b, PCodeArg* reg); // Peephole.c

#define ISCONDBRANCH(pc) (((pc)->op == PC_B && (pc)->cond != COND_AL) || (pc)->op == PC_T_B)
#define ISUNCONDBRANCH(pc) (((pc)->op == PC_B && (pc)->cond == COND_AL) || (pc)->op == PC_T_B_2)
#define BRANCHTARGET(pc) ((pc)->args[0].data.label.label->block)

static void listblocks(char* title) {
    b137_func_00505330(CMangler_GetLinkName(b137_data_0063A7B0)->name, title);
}

// 0x502400: the most instructions a block may have to be conditionally executed
static int maxconditionalinstructions(void) {
    return b137_data_0063D776 ? 5 : 3;
}

// 0x5024A0: block ends with a conditional branch over its only successor-to-be (then)
static Boolean isifthen(PCodeBlock* block, PCodeBlock** thenblock) {
    PCode* branch;
    PCodeBlock* target;
    PCodeBlock* next;
    PCLink* link;

    branch = block->lastPCode;
    if (!ISCONDBRANCH(branch)) {
        return 0;
    }
    target = BRANCHTARGET(branch);
    next = block->nextBlock;
    if (!(link = next->predecessors) || link->nextPred || link->from != block) {
        return 0;
    }
    if (next->nextBlock == target) {
        link = next->successors;
        if (!link || !link->nextLink) {
            *thenblock = next;
            return 1;
        }
        return 0;
    }
    link = next->successors;
    if (link && !link->nextLink && link->block == target) {
        *thenblock = next;
        return 1;
    }
    return 0;
}

// 0x502530: block ends with a conditional branch between two blocks that join again
static Boolean isifthenelse(PCodeBlock* block, PCodeBlock** thenblock, PCodeBlock** elseblock) {
    PCode* branch;
    PCodeBlock* next;
    PCodeBlock* target;
    PCodeBlock* join;
    PCLink* link;

    branch = block->lastPCode;
    if (!ISCONDBRANCH(branch)) {
        return 0;
    }
    next = block->nextBlock;
    target = BRANCHTARGET(branch);
    if (!(link = next->predecessors) || link->nextPred || link->from != block) {
        return 0;
    }
    if (!(link = next->successors) || link->nextLink) {
        return 0;
    }
    join = link->block;
    if (!(link = target->predecessors) || link->nextPred || link->from != block) {
        return 0;
    }
    if (!(link = target->successors) || link->nextLink || link->block != join) {
        return 0;
    }
    *thenblock = next;
    *elseblock = target;
    return 1;
}

// 0x5025F0: every instruction of the block can take a condition
static Boolean canconditionalize(PCodeBlock* block, Boolean unused) {
    PCode* pcode;
    UInt32 flags;
    UInt32 flags2;

    for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
        flags = pcode->flags;
        flags2 = pcode->flags >> 32;
        if (flags & fIsBranch) {
            return 1;
        }
        if ((UInt16)(pcode->op - PC_CMN) <= 1) {
            if (pcode->cond != COND_AL) {
                return 0;
            }
            if (pcode->nextPCode && !(pcode->nextPCode->flags & 0x400)) {
                return 0;
            }
        } else if (flags & 0x600) {
            return 0;
        }
        if ((flags & fIsCall) && pcode->nextPCode) {
            return 0;
        }
        if (!(flags2 & fHasCond)) {
            return 0;
        }
    }
    return 1;
}

// 0x502670: the block's instructions move before its predecessor's branch, under its condition
// (sense) or the opposite one
static void conditionalize(PCodeBlock* block, Boolean sense) {
    PCode* branch;
    PCode* pcode;
    PCode* next;
    UInt8 cond;
    UInt8 inverse;

    branch = block->predecessors->from->lastPCode;
    cond = branch->cond;
    inverse = cond ^ 1;
    for (pcode = block->firstPCode; pcode && !(pcode->flags & fIsBranch); pcode = next) {
        next = pcode->nextPCode;
        deletepcode(pcode);
        insertpcodebefore(branch, pcode);
        pcode->cond = sense ? cond : inverse;
        pcode->flags |= 0x400;
        pcode->flags &= ~(UInt64)0x4010;
    }
}

// 0x5026E0: a chain of conditional branches to the same place, each over a short block, made
// conditional from the first
static void conditionalizechain(PCodeBlock* block, PCodeBlock* target) {
    PCLink* link;
    PCodeBlock* pred;
    PCLink* succ;
    PCode* branch;
    PCodeBlock* branchtarget;
    PCodeBlock* fallthrough;

    if (!(link = block->predecessors) || link->nextPred) {
        return;
    }
    pred = link->from;
    if (!(succ = pred->successors) || !succ->nextLink || succ->nextLink->nextLink) {
        return;
    }
    branch = pred->lastPCode;
    if (!ISCONDBRANCH(branch)) {
        return;
    }
    branchtarget = BRANCHTARGET(branch);
    fallthrough = succ->block;
    if (branchtarget == fallthrough) {
        fallthrough = succ->nextLink->block;
    }
    if (fallthrough != block) {
        return;
    }
    if (!(branchtarget == target && block->lastPCode->cond == branch->cond)) {
        if (branchtarget != block->nextBlock) {
            return;
        }
        if (block->lastPCode->cond != (branch->cond ^ 1)) {
            return;
        }
    }
    conditionalizechain(pred, branchtarget);
    if (block->pcodeCount - 1 > maxconditionalinstructions()) {
        return;
    }
    if (!canconditionalize(block, 1)) {
        return;
    }
    conditionalize(block, 0);
    pred = block->predecessors->from;
    deletepcode(pred->lastPCode);
    unlinkblocks(pred, branchtarget);
    mergeblocks(pred, block);
}

// 0x502800: a short loop body that branches back to its test
static void conditionalizeloop(PCodeBlock* block) {
    PCLink* succ;
    PCode* branch;
    PCodeBlock* next;
    PCLink* pred;
    PCLink* nextsucc;

    if (!(succ = block->successors) || !succ->nextLink || succ->nextLink->nextLink) {
        return;
    }
    branch = block->lastPCode;
    if (!ISCONDBRANCH(branch)) {
        return;
    }
    next = block->nextBlock;
    if (BRANCHTARGET(branch) != next->nextBlock) {
        return;
    }
    if (!(pred = next->predecessors) || pred->nextPred) {
        return;
    }
    if (!(nextsucc = next->successors) || nextsucc->nextLink) {
        return;
    }
    if (pred->from != block || nextsucc->block != block) {
        return;
    }
    if (next->pcodeCount > (b137_data_0063D776 ? 20 : 4)) {
        return;
    }
    if (canconditionalize(next, 1)) {
        conditionalize(next, 0);
    }
}

// 0x5028C0
static Boolean isemptyblock(PCodeBlock* block) {
    return block->pcodeCount == 0;
}

// 0x5028D0: an empty block goes: its predecessors go to its successor, which takes its labels
static void removeemptyblock(PCodeBlock* block) {
    PCodeBlock* succ;
    PCLink* link;
    PCodeBlock* from;
    PCodeLabel* label;

    succ = block->successors ? block->successors->block : NULL;
    if (succ) {
        unlinkblocks(block, succ);
    }
    for (link = block->predecessors; link; link = link->nextPred) {
        from = link->from;
        unlinkblocks(from, block);
        if (succ) {
            linkblocks(from, succ);
        }
    }
    if (succ) {
        while ((label = block->labels)) {
            block->labels = label->nextLabel;
            label->block = succ;
            label->nextLabel = succ->labels;
            succ->labels = label;
        }
    }
    deleteblock(block);
}

// 0x502970: an unreachable block goes, and the blocks only it reached
static void removeunreachable(PCodeBlock* block) {
    PCLink* link;

    for (link = block->successors; link; link = link->nextLink) {
        unlinkblocks(block, link->block);
    }
    deleteblock(block);
    for (link = block->successors; link; link = link->nextLink) {
        if (!link->block->predecessors) {
            removeunreachable(link->block);
        }
    }
}

// 0x5029D0: a copy of the epilogue before the branch to it, under its condition
static void copyepilogue(PCode* branch) {
    PCode* pcode;
    PCode* copy;

    for (pcode = b137_data_0063A728->firstPCode; pcode; pcode = pcode->nextPCode) {
        copy = copypcode(pcode);
        insertpcodebefore(branch, copy);
        if (ISCONDBRANCH(branch)) {
            copy->cond = branch->cond;
            copy->flags |= 0x400;
            copy->flags &= ~(UInt64)0x4010;
        }
    }
}

// 0x502A30
static void deadblocks(void) {
    PCodeBlock* block;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (isemptyblock(block) && !(block->flags & 2)) {
            removeemptyblock(block);
            b137_data_00616B20 = 1;
        } else if (block != pcbasicblocks &&
                   !block->predecessors &&
                   !(block->flags & 0x180) &&
                   block->pcodeCount != 0) {
            removeunreachable(block);
            b137_data_00616B20 = 1;
        }
    }
}

// 0x502AA0: the instruction reads the register
static int readsregister(PCode* pcode, PCodeArg* reg) {
    PCodeArg* op;
    int i;

    for (i = pcode->argCount, op = pcode->args; i--; op++) {
        if (op->kind == reg->kind &&
            op->data.reg.reg == reg->data.reg.reg &&
            op->arg == reg->arg &&
            (op->data.reg.effect & 1)) {
            return 1;
        }
    }
    return 0;
}

// 0x502B00: the same instruction (registers and immediates only)
static Boolean samepcode(PCode* a, PCode* b) {
    int i;
    UInt8 kind;

    if (((UInt32)a->flags | (UInt32)b->flags) & 0x189) {
        return 0;
    }
    if (a->op != b->op || a->cond != b->cond || a->unk2B != b->unk2B) {
        return 0;
    }
    for (i = a->argCount - 1; i >= 0; i--) {
        kind = a->args[i].kind;
        if (kind == 0 && b->args[i].kind == 0) {
            if (a->args[i].data.reg.reg != b->args[i].data.reg.reg) {
                return 0;
            }
        } else if (kind == 2 && b->args[i].kind == 2) {
            if (a->args[i].data.imm.value != b->args[i].data.imm.value) {
                return 0;
            }
        } else {
            return 0;
        }
    }
    return 1;
}

// 0x502BD0: the instructions two blocks end with alike move into their successor
static void mergetails(PCodeBlock* block1, PCodeBlock* block2) {
    PCode* pc2;
    PCode* pc1;
    PCode* prev2;
    PCode* prev1;

    pc2 = block2->lastPCode;
    pc1 = block1->lastPCode;
    if (!pc2 || !pc1) {
        return;
    }
    if (block1->loopWeight != block2->loopWeight) {
        return;
    }
    if (block1->loopWeight != block2->successors->block->loopWeight) {
        return;
    }
    if (ISUNCONDBRANCH(pc2)) {
        pc2 = pc2->prevPCode;
    }
    if (ISUNCONDBRANCH(pc1)) {
        pc1 = pc1->prevPCode;
    }
    while (pc2 && pc1) {
        prev2 = pc2->prevPCode;
        prev1 = pc1->prevPCode;
        if (!samepcode(pc1, pc2)) {
            return;
        }
        deletepcode(pc2);
        deletepcode(pc1);
        prependpcode(block2->successors->block, pc2);
        pc2 = prev2;
        pc1 = prev1;
    }
}

// 0x502CA0: the instruction writes the register
static int writesregister(PCode* pcode, PCodeArg* reg) {
    PCodeArg* op;
    int i;

    for (i = pcode->argCount, op = pcode->args; i--; op++) {
        if (op->kind == reg->kind &&
            op->data.reg.reg == reg->data.reg.reg &&
            op->arg == reg->arg &&
            (op->data.reg.effect & 2)) {
            return 1;
        }
    }
    return 0;
}

// an instruction marked 0x200 from `from` up to `to`
static inline Boolean hasflag200(PCode* from, PCode* to) {
    PCode* pcode;

    for (pcode = from; pcode != to; pcode = pcode->nextPCode) {
        if (pcode->flags & 0x200) {
            return 1;
        }
    }
    return 0;
}

// 0x502D00: the instructions a block ends with that its only predecessor also ends with go
static void mergewithpredecessor(PCodeBlock* block) {
    PCode* pcode;
    PCode* predpc;
    PCode* prev;
    PCode* predprev;
    PCode* p;
    PCodeArg* op;
    UInt32 flags;
    int i;

    pcode = block->lastPCode;
    predpc = block->predecessors->from->lastPCode;
    if (!pcode || !predpc) {
        return;
    }
    if (ISCONDBRANCH(pcode)) {
        pcode = pcode->prevPCode;
    }
    if (ISCONDBRANCH(predpc)) {
        predpc = predpc->prevPCode;
    }
    while (pcode && predpc) {
        prev = pcode->prevPCode;
        predprev = predpc->prevPCode;
        if (!samepcode(predpc, pcode)) {
            return;
        }
        flags = pcode->flags;
        if (flags & 0x200) {
            for (p = pcode->nextPCode; p; p = p->nextPCode) {
                if (p->flags & 0x400) {
                    if (hasflag200(block->firstPCode, pcode) ||
                        hasflag200(predpc->nextPCode, NULL)) {
                        return;
                    }
                    break;
                }
                if (p->flags & 0x200) {
                    break;
                }
            }
        }
        if ((flags & 0x400) || (flags & 0x200)) {
            if (hasflag200(block->firstPCode, pcode) || hasflag200(predpc->nextPCode, NULL)) {
                return;
            }
        }
        for (i = pcode->argCount - 1; i >= 0; i--) {
            op = &pcode->args[i];
            if (op->kind == 0) {
                if (pcode != block->firstPCode) {
                    if (writesregister(block->firstPCode, op) ||
                        defined_between(pcode, block->firstPCode, op)) {
                        return;
                    }
                }
                p = block->predecessors->from->lastPCode;
                if (predpc != p && defined_between(p, predpc, op)) {
                    return;
                }
                if ((op->data.reg.effect & 2) && readsregister(pcode, op)) {
                    return;
                }
            } else if (op->kind != 2) {
                return;
            }
        }
        deletepcode(pcode);
        pcode = prev;
        predpc = predprev;
    }
}

// 0x502F80: the instruction can move to the start of its block
static Boolean canhoist(PCode* pcode, PCodeBlock* block) {
    PCodeArg* op;
    int i;

    if (pcode->flags & 0x80) {
        return 0;
    }
    if (!is_location_independent(pcode)) {
        return 0;
    }
    for (i = pcode->argCount - 1; i >= 0; i--) {
        op = &pcode->args[i];
        if (op->kind == 0 && pcode != block->firstPCode) {
            if (defined_between(pcode, block->firstPCode, op)) {
                return 0;
            }
            if (op->data.reg.effect & 2) {
                if (readsregister(block->firstPCode, op) ||
                    used_between(pcode, block->firstPCode, op) ||
                    writesregister(block->firstPCode, op)) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

// may not move before a conditional branch marked 0x400
static inline Boolean blockedbybranch(PCode* pcode, PCode* branch) {
    return (pcode->flags & 0x200) && branch && (branch->flags & 0x400);
}

// 0x503060: the instructions both successors start with (or can start with) move into the block
static void hoistcommon(PCodeBlock* block, PCodeBlock* a, PCodeBlock* b) {
    PCode* branch;
    PCode* pa;
    PCode* pb;

    branch = NULL;
#if ARM_SINCE(126) // b114 (0x504F00) does not test the block's 0x10 flag
    if (block->flags & 0x10) {
        return;
    }
#endif
    if (block->lastPCode && (block->lastPCode->flags & fIsBranch)) {
        branch = block->lastPCode;
    }
    pa = a->firstPCode;
    pb = b->firstPCode;
    while (pa &&
           pb &&
           samepcode(pa, pb) &&
           !(pa->flags & 0x800) &&
           !(pb->flags & 0x800) &&
           !blockedbybranch(pa, branch)) {
        deletepcode(pa);
        deletepcode(pb);
        if (branch) {
            insertpcodebefore(branch, pa);
        } else {
            appendpcode(block, pa);
        }
        pa = pa->nextPCode;
        pb = pb->nextPCode;
    }
    for (pa = a->firstPCode; pa; pa = pa->nextPCode) {
        if (canhoist(pa, a) && !(pa->flags & 0x800) && !blockedbybranch(pa, branch)) {
            for (pb = b->firstPCode; pb; pb = pb->nextPCode) {
                if (!(pb->flags & 0x800) &&
                    !blockedbybranch(pb, branch) &&
                    samepcode(pa, pb) &&
                    canhoist(pb, b)) {
                    deletepcode(pa);
                    deletepcode(pb);
                    if (branch) {
                        insertpcodebefore(branch, pa);
                    } else {
                        appendpcode(block, pa);
                    }
                }
            }
        }
    }
}

// 0x5031E0: short blocks branched over run conditionally instead
static void conditionalexecution(void) {
    PCodeBlock* block;
    PCodeBlock* thenblock;
    PCodeBlock* elseblock;

    for (block = pclastblock; block; block = block->prevBlock) {
        if ((block->flags & 0x180) || block->pcodeCount == 0 || isemptyblock(block)) {
            continue;
        }
        if (isifthenelse(block, &thenblock, &elseblock)) {
            conditionalizechain(block, BRANCHTARGET(block->lastPCode));
            if (thenblock->pcodeCount <= maxconditionalinstructions() &&
                canconditionalize(thenblock, 1)) {
                conditionalize(thenblock, 0);
                b137_data_00616B20 = 1;
            }
            if (elseblock->pcodeCount <= maxconditionalinstructions() &&
                canconditionalize(elseblock, 0)) {
                conditionalize(elseblock, 1);
                b137_data_00616B20 = 1;
            }
        } else if (isifthen(block, &thenblock)) {
            conditionalizechain(block, BRANCHTARGET(block->lastPCode));
            if (thenblock->pcodeCount <= maxconditionalinstructions() &&
                canconditionalize(thenblock, 1)) {
                conditionalize(thenblock, 0);
                b137_data_00616B20 = 1;
            } else {
                conditionalizeloop(block);
            }
        } else if (ISCONDBRANCH(block->lastPCode)) {
            conditionalizechain(block, BRANCHTARGET(block->lastPCode));
        }
    }
}

// 0x503380: head and tail merging
static void headtailmerge(void) {
    PCodeBlock* block;
    PCodeBlock* next;
    PCode* last;
    PCLink* pred;
    PCLink* succ;
    PCLink* nextpred;
    PCLink* nextsucc;
    PCLink* joinpreds;
    PCodeBlock* a;
    PCodeBlock* b;

    for (block = pclastblock; block; block = block->prevBlock) {
        if ((block->flags & 0x180) || block->pcodeCount == 0) {
            continue;
        }
        last = block->lastPCode;
        next = block->nextBlock;
        if (last &&
            next &&
            ISUNCONDBRANCH(last) &&
            (pred = block->predecessors) &&
            !pred->nextPred &&
            (succ = block->successors) &&
            !succ->nextLink &&
            (nextpred = next->predecessors) &&
            !nextpred->nextPred &&
            (nextsucc = next->successors) &&
            !nextsucc->nextLink &&
            pred->from == nextpred->from &&
            succ->block == nextsucc->block &&
            (joinpreds = succ->block->predecessors) &&
            joinpreds->nextPred &&
            !joinpreds->nextPred->nextPred) {
            mergetails(block, next);
        }
        if ((succ = block->successors) && succ->nextLink && !succ->nextLink->nextLink) {
            a = succ->block;
            b = succ->nextLink->block;
            if (a->predecessors &&
                !a->predecessors->nextPred &&
                b->predecessors &&
                !b->predecessors->nextPred &&
                block->loopWeight == a->loopWeight &&
                block->loopWeight == b->loopWeight) {
                hoistcommon(block, a, b);
            }
        }
        if (block->predecessors && !block->predecessors->nextPred) {
            mergewithpredecessor(block);
        }
    }
}

// 0x5034C0: a branch to the next block goes; so does one over a block that branches to the same
// place
static void removebranchestonext(void) {
    PCodeBlock* block;
    PCodeBlock* target;
    PCodeBlock* next;
    PCode* branch;
    PCode* nextlast;

    for (block = pclastblock; block; block = block->prevBlock) {
        if (block->flags & 0x10) {
            continue;
        }
        if (!(branch = block->lastPCode) || !(branch->flags & fIsBranch)) {
            continue;
        }
        target = BRANCHTARGET(branch);
        next = block->nextBlock;
        if (target == next) {
            deletepcode(branch);
            if (isemptyblock(block)) {
                removeemptyblock(block);
            }
            b137_data_00616B20 = 1;
        } else if (next &&
                   next->pcodeCount == 1 &&
                   (nextlast = next->lastPCode, ISUNCONDBRANCH(nextlast)) &&
                   !(nextlast->flags & fIsCall) &&
                   BRANCHTARGET(nextlast) == target) {
            unlinkblocks(block, target);
            linkblocks(block, next);
            deletepcode(branch);
            if (isemptyblock(block)) {
                removeemptyblock(block);
            }
            b137_data_00616B20 = 1;
        }
    }
}

// 0x5035B0: a switch's jump table block (add pc, pc, rN lsl #2; nop)
static Boolean isjumptableblock(PCodeBlock* block) {
    PCode* first;

    if (!(block->flags & 0x10)) {
        return 0;
    }
    if (block->pcodeCount < 2) {
        return 0;
    }
    first = block->firstPCode;
    if (first->op != PC_ADD) {
        return 0;
    }
    if (first->cond != COND_AL) {
        return 0;
    }
    if (first->unk2B != 3) {
        return 0;
    }
    if (first->args[0].data.reg.reg != 15) {
        return 0;
    }
    if (first->args[1].data.reg.reg != 15) {
        return 0;
    }
    if (first->args[3].data.imm.value != 2) {
        return 0;
    }
    return first->nextPCode->op == PC_NOP_2;
}

// 0x503630: conditional branches over a branch inverted, branches to branches retargeted
static void optimizebranches(void) {
    PCodeBlock* block;
    PCodeBlock* target;
    PCodeBlock* next;
    PCode* branch;
    PCode* nextlast;
    PCode* targetlast;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if ((block->flags & 0x180) || block->pcodeCount == 0 || (block->flags & 0x10)) {
            continue;
        }
        if (!(branch = block->lastPCode) || !(branch->flags & fIsBranch)) {
            continue;
        }
        target = BRANCHTARGET(branch);
        if (ISCONDBRANCH(branch) &&
            (next = block->nextBlock) &&
            next->nextBlock &&
            target == next->nextBlock &&
            next->pcodeCount == 1 &&
            (nextlast = next->lastPCode, ISUNCONDBRANCH(nextlast)) &&
            next->predecessors &&
            !next->predecessors->nextPred) {
            unlinkblocks(block, target);
            linkblocks(block, BRANCHTARGET(block->nextBlock->lastPCode));
            branch->cond ^= 1;
            branch->args[0].data.label.label =
                block->nextBlock->lastPCode->args[0].data.label.label;
            next = block->nextBlock;
            unlinkblocks(next, BRANCHTARGET(next->lastPCode));
            linkblocks(block->nextBlock, block->nextBlock->nextBlock);
            deletepcode(block->nextBlock->lastPCode);
            b137_data_00616B20 = 1;
        } else if (ISCONDBRANCH(branch) && isjumptableblock(block->nextBlock)) {
            unlinkblocks(block, target);
            linkblocks(block, block->nextBlock);
            deletepcode(branch);
            block->nextBlock->firstPCode->cond = branch->cond ^ 1;
            block->nextBlock->firstPCode->flags |= 0x400;
            block->nextBlock->firstPCode->flags &= ~(UInt64)0x4010;
            deletepcode(block->nextBlock->firstPCode->nextPCode);
            emitpcodeafter(block->nextBlock->firstPCode, PC_B, branch->args[0].data.label.label);
            linkblocks(block->nextBlock, target);
        } else if (target->pcodeCount == 1 &&
                   (targetlast = target->lastPCode, ISUNCONDBRANCH(targetlast)) &&
                   targetlast->args[0].kind == 6 &&
                   targetlast->args[0].data.label.label->block != target) {
            branch->args[0].data.label.label = targetlast->args[0].data.label.label;
            unlinkblocks(block, target);
            linkblocks(block, BRANCHTARGET(target->lastPCode));
            b137_data_00616B20 = 1;
        }
    }
}

// 0x503880: a branch to the epilogue becomes a copy of it
static void branchtoepilogue(void) {
    PCodeBlock* block;
    PCode* pcode;
    PCode* last;
    Boolean copied;

    for (block = pclastblock; block; block = block->prevBlock) {
        if ((block->flags & 0x180) || block->pcodeCount == 0) {
            continue;
        }
        if (block->flags & 0x10) {
            if (b137_data_0063A728->pcodeCount != 1) {
                continue;
            }
            copied = 0;
            for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
                if (ISUNCONDBRANCH(pcode) && BRANCHTARGET(pcode) == b137_data_0063A728) {
                    copyepilogue(pcode);
                    deletepcode(pcode);
                    b137_data_00616B20 = 1;
                    copied = 1;
                }
            }
            if (copied) {
                unlinkblocks(block, b137_data_0063A728);
            }
        } else if ((last = block->lastPCode) &&
                   (last->flags & fIsBranch) &&
                   BRANCHTARGET(last) == b137_data_0063A728 &&
                   (b137_data_0063A728->pcodeCount == 1 || !b137_data_0063D776) &&
                   (ISUNCONDBRANCH(last) || !b137_data_0063D594)) {
            copyepilogue(last);
            deletepcode(last);
            unlinkblocks(block, b137_data_0063A728);
            b137_data_00616B20 = 1;
        }
    }
}

// 0x503D90
void branchoptimizations(void) {
    if (b137_data_0063D775 > 1 && !b137_data_0063D594) {
        deadblocks();
        if (b137_data_0063D775 > 1) {
            mergeadjacentblocks();
        }
        headtailmerge();
        conditionalexecution();
        if (b137_data_0063D59C) {
            listblocks("AFTER CONDITIONAL OPTIMIZATION");
        } else {
            assignpcodeoffsets();
        }
    }
    do {
        b137_data_00616B20 = 0;
        deadblocks();
        if (b137_data_0063D775 > 1) {
            mergeadjacentblocks();
        }
        removebranchestonext();
        optimizebranches();
    } while (b137_data_00616B20);
    if (b137_data_0063D59C) {
        listblocks("AFTER BRANCH OPTIMIZATION");
    }
    headtailmerge();
    if (b137_data_0063D59C) {
        listblocks("AFTER HEAD TAIL MERGE OPTIMIZATION");
    }
    if (b137_data_0063D775 > 0 && !b137_data_0063D595) {
        branchtoepilogue();
        if (b137_data_0063D59C) {
            listblocks("AFTER BRANCH-TO-EPILOGUE OPTIMIZATION");
        }
    }
}
