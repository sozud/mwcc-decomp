#include "arm/PCode.h"
#include "arm/DWARF2.h"
#include <stdarg.h>
#include "compiler/Alias.h"
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"

// mwccarm b137 PCode.c (0x4F8320..0x4F90E0): instruction lists, basic blocks and the control-flow
// graph. 3.0.1's PCode.c (src/psp/backend/PCode.c) in source order, with the allocations moved to
// the global heap when b137_data_0063D59B is clear and a source position on every instruction.

extern int b137_data_0063A89C; // nonzero: instructions take the current source position
extern struct SourcePos* b137_data_0063A1E4; // the current source position
extern Boolean b137_data_0063D59B; // nonzero: PCode in the local heap (lalloc), else galloc
extern PCodeBlock* b137_data_0063A728; // the block whose code mergeblocks marks (0x80)
extern Boolean b137_func_00449950(struct SourcePos* pos); // pos && pos's first word
extern Boolean b137_func_004D4570(
    struct SourcePos* a, struct SourcePos* b
); // the same file and offset
extern PCode* vformatpcode(VarArgShort op, va_list args);
extern SInt32 b137_func_00502360(PCodeBlock* block, SInt32 bytes); // pad a block's end
extern PCodeArg* b137_func_00501BE0(PCode* pcode); // a branch's target operand

#define PCODE_ALLOC(size) (!b137_data_0063D59B ? galloc(size) : lalloc(size))
#define EDGE_HASH(from, to) ((((from)->blockIndex << 8) ^ (to)->blockIndex) % 0x7CD)

PCodeBlock* pcbasicblocks;
PCodeBlock* pclastblock;
SInt32 pcblockcount;
SInt32 pcloopweight;
PCodeBlock** depthfirstordering;
static SInt32 pcedgecount;
static SInt32 dfoindex;
static UInt16 pclabelcount;
static PCLink* pcedges[0x7CD];

static void setsourcepos(PCode* pcode) {
    if (!b137_data_0063A89C || !b137_func_00449950(b137_data_0063A1E4)) {
        pcode->srcpos = NULL;
    } else {
        pcode->srcpos = b137_data_0063A1E4;
    }
}

static void initsourcepos(PCode* pcode) {
    if (!pcode->srcpos) {
        setsourcepos(pcode);
    }
}

static void inheritsourcepos(PCode* pcode, PCode* anchor) {
    initsourcepos(pcode);
    if (!b137_func_00449950(pcode->srcpos)) {
        pcode->srcpos = anchor->srcpos;
    }
}

void initpcode(void) {
    int i;

    for (i = 0; i < 0x7CD; i++) {
        pcedges[i] = NULL;
    }
    pcbasicblocks = pclastblock = NULL;
    pclabelcount = pcblockcount = pcedgecount = 0;
    pcloopweight = 1;
    b137_data_0063A1E4 = NULL;
    initialize_aliases();
}

PCode* makepcode(VarArgShort op, ...) {
    PCode* pcode;
    va_list list;

    va_start(list, op);
    pcode = vformatpcode(op, list);
    initsourcepos(pcode);
    return pcode;
}

PCode* emitpcode(VarArgShort op, ...) {
    PCode* pcode;
    va_list list;

    va_start(list, op);
    pcode = vformatpcode(op, list);
    initsourcepos(pcode);
    appendpcode(pclastblock, pcode);
    return pcode;
}

PCode* emitpcodebefore(PCode* anchor, VarArgShort op, ...) {
    PCode* pcode;
    va_list list;

    va_start(list, op);
    pcode = vformatpcode(op, list);
    initsourcepos(pcode);
    insertpcodebefore(anchor, pcode);
    return pcode;
}

PCode* emitpcodeafter(PCode* anchor, VarArgShort op, ...) {
    PCode* pcode;
    va_list list;

    va_start(list, op);
    pcode = vformatpcode(op, list);
    inheritsourcepos(pcode, anchor);
    insertpcodeafter(anchor, pcode);
    return pcode;
}

typedef struct PCodeHead {
    UInt8 bytes[offsetof(PCode, args)];
} PCodeHead; // an instruction without its operands

PCode* copypcode(PCode* pcode) {
    PCode* copy;
    int extra = 0;
    int i;

    if (pcode->argCount < 0) {
        extra = -pcode->argCount;
    }
    copy = PCODE_ALLOC(PCODE_SIZE(pcode->argCount + extra));
    memclrw(copy, PCODE_SIZE(pcode->argCount + extra));
    *(PCodeHead*)copy = *(PCodeHead*)pcode;
    for (i = 0; i < pcode->argCount; i++) {
        copy->args[i] = pcode->args[i];
    }
    while (extra) {
        copy->args[pcode->argCount + extra - 1].kind = 8;
        extra--;
    }
    return copy;
}

PCodeLabel* makepclabel(void) {
    PCodeLabel* label;

    label = PCODE_ALLOC(sizeof(PCodeLabel));
    memclrw(label, sizeof(PCodeLabel));
    label->index = pclabelcount++;
    return label;
}

PCodeBlock* makepcblock(void) {
    PCodeBlock* block;

    block = PCODE_ALLOC(sizeof(PCodeBlock));
    memclrw(block, sizeof(PCodeBlock));
    block->loopWeight = pcloopweight;
    block->blockIndex = pcblockcount++;
    if (pclastblock) {
        pclastblock->nextBlock = block;
        block->prevBlock = pclastblock;
    } else {
        pcbasicblocks = block;
    }
    pclastblock = block;
    return block;
}

void pclabel(PCodeBlock* block, PCodeLabel* label) {
    PCPendingBranch* p;

    for (p = (PCPendingBranch*)label->block; p; p = p->next) {
        linkblocks(p->from, block)->flags |= p->flags;
    }
    label->block = block;
    label->resolved = 1;
    label->nextLabel = block->labels;
    block->labels = label;
}

void pcbranch(PCodeBlock* block, PCodeLabel* label, UInt16 flags) {
    PCPendingBranch* p;

    if (label->resolved) {
        linkblocks(block, label->block)->flags |= flags;
    } else {
        p = lalloc(sizeof(PCPendingBranch));
        memclrw(p, sizeof(PCPendingBranch));
        p->from = block;
        p->flags = flags;
        p->next = (PCPendingBranch*)label->block;
        label->block = (PCodeBlock*)p;
    }
}

// place a label: the current block ends (falling through to it) unless it is still empty
void pclabelhere(PCodeLabel* label) {
    if (pclastblock->pcodeCount) {
        pcbranch(pclastblock, label, 0);
        makepcblock();
    }
    pclabel(pclastblock, label);
}

void pcnewlabelhere(void) {
    pclabelhere(makepclabel());
}

void deleteblock(PCodeBlock* block) {
    if (block->prevBlock) {
        block->prevBlock->nextBlock = block->nextBlock;
    } else {
        pcbasicblocks = block->nextBlock;
    }
    if (block->nextBlock) {
        block->nextBlock->prevBlock = block->prevBlock;
    } else {
        pclastblock = block->prevBlock;
    }
    block->flags |= fDeleted;
}

void deleteunreachableblocks(void) {
    PCodeBlock* block;

    computedepthfirstordering();
    for (block = pcbasicblocks->nextBlock; block; block = block->nextBlock) {
        if (!(block->flags & fVisited) && !(block->flags & 0x190)) {
            deleteblock(block);
        }
    }
}

void appendpcode(PCodeBlock* block, PCode* pcode) {
    if (block->firstPCode) {
        pcode->nextPCode = NULL;
        pcode->prevPCode = block->lastPCode;
        block->lastPCode->nextPCode = pcode;
        block->lastPCode = pcode;
    } else {
        block->firstPCode = block->lastPCode = pcode;
        pcode->nextPCode = pcode->prevPCode = NULL;
    }
    pcode->block = block;
    block->pcodeCount++;
}

void deletepcode(PCode* pcode) {
    PCodeBlock* block = pcode->block;

    if (pcode->prevPCode) {
        pcode->prevPCode->nextPCode = pcode->nextPCode;
    } else {
        block->firstPCode = pcode->nextPCode;
    }
    if (pcode->nextPCode) {
        pcode->nextPCode->prevPCode = pcode->prevPCode;
    } else {
        block->lastPCode = pcode->prevPCode;
    }
    pcode->block = NULL;
    block->pcodeCount--;
    block->flags &= ~8;
}

void insertpcodebefore(PCode* anchor, PCode* pcode) {
    PCodeBlock* block = anchor->block;

    if (anchor->prevPCode) {
        anchor->prevPCode->nextPCode = pcode;
    } else {
        block->firstPCode = pcode;
    }
    pcode->nextPCode = anchor;
    pcode->prevPCode = anchor->prevPCode;
    anchor->prevPCode = pcode;
    inheritsourcepos(pcode, anchor);
    pcode->block = block;
    block->pcodeCount++;
    block->flags &= ~8;
}

void prependpcode(PCodeBlock* block, PCode* pcode) {
    if (block->firstPCode) {
        insertpcodebefore(block->firstPCode, pcode);
    } else {
        appendpcode(block, pcode);
    }
}

void insertpcodeafter(PCode* anchor, PCode* pcode) {
    PCodeBlock* block = anchor->block;

    if (anchor->nextPCode) {
        anchor->nextPCode->prevPCode = pcode;
    } else {
        block->lastPCode = pcode;
    }
    pcode->prevPCode = anchor;
    pcode->nextPCode = anchor->nextPCode;
    anchor->nextPCode = pcode;
    inheritsourcepos(pcode, anchor);
    pcode->block = block;
    block->pcodeCount++;
    block->flags &= ~8;
}

void setpcodeflags(UInt64 flags) {
    pclastblock->lastPCode->flags |= flags;
    if (flags & 0x100) {
        pclastblock->lastPCode->flags &= ~0x6010;
    }
}

// the byte offset of every block and instruction, padding the blocks that want an alignment
SInt32 assignpcodeoffsets(void) {
    PCodeBlock* block;
    PCode* pcode;
    SInt32 offset = 0;
    SInt32 align;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->align && (block->flags & 0x400)) {
            align = 1 << block->align;
            offset += b137_func_00502360(
                block->prevBlock, ((offset + align - 1) & ~(align - 1)) - offset
            );
        }
        block->codeOffset = offset;
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            pcode->offset = offset;
            offset += opcodeinfo[pcode->op].size;
        }
    }
    return offset;
}

typedef struct DFSEntry {
    PCodeBlock* block;
    PCLink* link; // next successor to visit
} DFSEntry;

// order the blocks by reverse postorder of a depth-first walk from the entry
void computedepthfirstordering(void) {
    PCodeBlock* block;
    PCLink* link;
    DFSEntry* stack;
    SInt32 sp;

    depthfirstordering = lalloc(sizeof(PCodeBlock*) * pcblockcount);
    memclrw(depthfirstordering, sizeof(PCodeBlock*) * pcblockcount);
    dfoindex = pcblockcount;
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        block->flags &= ~fVisited;
    }
    stack = oalloc(sizeof(DFSEntry) * pcblockcount);
    sp = 0;
    pcbasicblocks->flags |= fVisited;
    stack[sp].block = pcbasicblocks;
    stack[sp].link = pcbasicblocks->successors;
    sp++;
    while (sp) {
        if ((link = stack[sp - 1].link)) {
            stack[sp - 1].link = link->nextLink;
            block = link->block;
            if (!(block->flags & fVisited)) {
                block->flags |= fVisited;
                stack[sp].block = block;
                stack[sp].link = block->successors;
                sp++;
            }
        } else {
            block = stack[--sp].block;
            depthfirstordering[--dfoindex] = block;
        }
    }
    while (dfoindex) {
        depthfirstordering[--dfoindex] = NULL;
    }
}

// a new block, with a label, before block
PCodeBlock* insertblockbefore(PCodeBlock* block) {
    PCodeBlock* newblock;

    newblock = PCODE_ALLOC(sizeof(PCodeBlock));
    memclrw(newblock, sizeof(PCodeBlock));
    newblock->blockIndex = pcblockcount++;
    newblock->loopWeight = block->loopWeight;
    pclabel(newblock, makepclabel());
    newblock->nextBlock = block;
    newblock->prevBlock = block->prevBlock;
    block->prevBlock->nextBlock = newblock;
    block->prevBlock = newblock;
    return newblock;
}

// whether `to` can be merged into `from`: it follows `from`, is `from`'s only successor, has no
// other predecessor, and `from` ends in no call nor in a branch elsewhere
Boolean canmergeblocks(PCodeBlock* from, PCodeBlock* to) {
    PCode* last;
    PCodeArg* target;

    if (from->nextBlock != to) {
        return 0;
    }
    if (!from->successors || from->successors->nextLink) {
        return 0;
    }
    if (!to->predecessors || to->predecessors->nextPred) {
        return 0;
    }
    if (from->successors->block != to) {
        return 0;
    }
    last = from->lastPCode;
    if (!last) {
        return 1;
    }
    if (last->flags & fIsCall) {
        return 0;
    }
    if (last->flags & 0x180) {
        return 0;
    }
    if ((last->flags & 0x181) != fIsBranch) {
        return 1;
    }
    target = b137_func_00501BE0(last);
    if (target && target->kind == 6) {
        if (target->data.label.label && target->data.label.label->block == to) {
            return 1;
        }
        return 0;
    }
    return 0;
}

// merge `to` into `from`, dropping `from`'s branch
void mergeblocks(PCodeBlock* from, PCodeBlock* to) {
    PCode* pcode;
    PCode* next;
    PCodeArg* target;
    PCLink* link;
    PCodeBlock* succ;

    if (!canmergeblocks(from, to)) {
        CError_Internal("PCode.c", 990);
    }
    if (from->lastPCode && (from->lastPCode->flags & 0x181) == fIsBranch) {
        target = b137_func_00501BE0(from->lastPCode);
        if (target && target->kind == 6) {
            if (target->data.label.label && target->data.label.label->block == to) {
                deletepcode(from->lastPCode);
            } else {
                CError_Internal("PCode.c", 1001);
            }
        } else {
            from->lastPCode->flags |= 0x100;
        }
    }
    for (pcode = to->firstPCode; pcode; pcode = next) {
        next = pcode->nextPCode;
        deletepcode(pcode);
        appendpcode(from, pcode);
        if (to == b137_data_0063A728) {
            from->lastPCode->flags |= 0x80;
        }
    }
    if (to == b137_data_0063A728) {
        return;
    }
    for (link = to->successors; link; link = link->nextLink) {
        succ = link->block;
        linkblocks(from, succ);
        unlinkblocks(to, succ);
    }
    unlinkblocks(from, to);
    deleteblock(to);
}

static PCLink* findlink(PCodeBlock* from, PCodeBlock* to) {
    PCLink* link;

    for (link = pcedges[EDGE_HASH(from, to)]; link; link = link->hashnext) {
        if (link->from == from && link->block == to) {
            return link;
        }
    }
    return NULL;
}

PCLink* linkblocks(PCodeBlock* from, PCodeBlock* to) {
    int h = EDGE_HASH(from, to);
    PCLink* link;

    for (link = pcedges[h]; link; link = link->hashnext) {
        if (link->from == from && link->block == to) {
            return link;
        }
    }
    link = PCODE_ALLOC(sizeof(PCLink));
    memclrw(link, sizeof(PCLink));
    link->from = from;
    link->block = to;
    link->index = pcedgecount++;
    link->hash = h;
    link->hashnext = pcedges[h];
    pcedges[h] = link;
    link->nextLink = from->successors;
    from->successors = link;
    link->nextPred = to->predecessors;
    to->predecessors = link;
    return link;
}

void unlinkblocks(PCodeBlock* from, PCodeBlock* to) {
    PCLink* link;
    PCLink** pp;

    link = findlink(from, to);
    if (!link) {
        CError_Internal("PCode.c", 1119);
    }
    for (pp = &to->predecessors; *pp != link; pp = &(*pp)->nextPred) {}
    *pp = link->nextPred;
    for (pp = &from->successors; *pp != link; pp = &(*pp)->nextLink) {}
    *pp = link->nextLink;
    for (pp = &pcedges[link->hash]; *pp != link; pp = &(*pp)->hashnext) {}
    *pp = link->hashnext;
}

// 0x4F9090: the source position of the instructions made next (interned once per position; NULL
// or an empty position: none)
void b137_func_004F9090(struct SourcePos* pos) {
    if (b137_func_00449950(pos)) {
        if (b137_func_004D4570(pos, b137_data_0063A1E4)) {
            return;
        }
        pos = (struct SourcePos*)DWARF2_InternPosition((TStreamPos*)pos);
    }
    b137_data_0063A1E4 = b137_func_00449950(pos) ? pos : NULL;
}
