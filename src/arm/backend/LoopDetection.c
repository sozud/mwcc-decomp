// mwccarm b137: the back end's loop detection (LoopDetection.c and the part of LoopDetection301.c it
// links with, 0x505340..0x506510). 3.0.1's (src/psp/backend/LoopDetection301.c) over b137's PCode:
// - every loop gets a preheader, and the branches into its header from outside are retargeted to it
//   (insertpreheader);
// - a loop whose exits all lead to one block gets an exit block in front of it (setexittarget);
// - two more block sets: the members that dominate every exit and every back edge's source.
#include "compiler/mwcc_core.h"
#include "arm/LoopDetection.h"
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "compiler/BitVectors.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"

Loop* loopsinflowgraph; // 0x63CD34
static SInt32 loopcount; // 0x63A6F4: loops numbered so far
static UInt32** dominators; // 0x63CCF0: by block number
static SInt32 blocksetbits; // 0x617478: bits in a loop's block set
static PCodeBlock** blockstack; // 0x61747C: findnaturalloop's stack
static SInt32 headercount; // 0x617480
static LoopBlockList* headers; // 0x617484

#define VECBYTES(n) (4 * (((n) + 31) >> 5))

// 0x505340
void computedominators(void) {
    SInt32 n;
    SInt32 i;
    int changed;
    UInt32* vec;
    PCodeBlock* block;
    PCLink* link;

    n = pcblockcount;
    dominators = oalloc(n * sizeof(UInt32*));
    for (i = 0; i < pcblockcount; i++) {
        dominators[i] = oalloc(VECBYTES(n));
    }
    vec = oalloc(VECBYTES(n));
    bitvectorinitialize(dominators[pcbasicblocks->blockIndex], n, 0);
    dominators[pcbasicblocks->blockIndex][0] |= 1;
    for (block = pcbasicblocks->nextBlock; block; block = block->nextBlock) {
        bitvectorinitialize(dominators[block->blockIndex], n, 0xFFFFFFFF);
    }
    computedepthfirstordering();
    do {
        changed = 0;
        for (i = 0; i < pcblockcount; i++) {
            block = depthfirstordering[i];
            if (!block || block->blockIndex == pcbasicblocks->blockIndex) {
                continue;
            }
            link = block->predecessors;
            bitvectorcopy(vec, dominators[link->from->blockIndex], n);
            for (link = link->nextPred; link; link = link->nextPred) {
                bitvectorintersect(vec, dominators[link->from->blockIndex], n);
            }
            bitvectorsetbit(block->blockIndex, vec);
            if (bitvectorchanged(dominators[block->blockIndex], vec, n)) {
                changed = 1;
            }
        }
    } while (changed);
}

// 0x5054F0
static LoopBlockList* findloopheaders(void) {
    PCodeBlock* block;
    PCLink* link;
    LoopBlockList* bl;

    headers = NULL;
    headercount = 0;
    for (block = pcbasicblocks->nextBlock; block; block = block->nextBlock) {
        for (link = block->predecessors; link; link = link->nextPred) {
            if (bitvectorgetbit(block->blockIndex, dominators[link->from->blockIndex])) {
                break;
            }
        }
        if (link) {
            bl = oalloc(sizeof(LoopBlockList));
            bl->block = block;
            bl->next = headers;
            headers = bl;
            headercount++;
        }
    }
    return headers;
}

// 0x505590
void initblockset(LoopBlockSet* set) {
    set->count = 0;
    set->list = NULL;
    bitvectorinitialize(set->vec = lalloc(VECBYTES(blocksetbits)), blocksetbits, 0);
}

// 0x5055E0
void addblock(LoopBlockSet* set, PCodeBlock* block) {
    LoopBlockList* bl;

    if (!bitvectorgetbit(block->blockIndex, set->vec)) {
        set->count++;
        bl = lalloc(sizeof(LoopBlockList));
        bl->block = block;
        bl->next = set->list;
        set->list = bl;
        bitvectorsetbit(block->blockIndex, set->vec);
    }
}

// 0x505640
void removeblock(LoopBlockSet* set, PCodeBlock* block) {
    LoopBlockList** scan;

    if (bitvectorgetbit(block->blockIndex, set->vec)) {
        set->count--;
        bitvectorclearbit(block->blockIndex, set->vec);
        for (scan = &set->list; scan && *scan; scan = &(*scan)->next) {
            if ((*scan)->block == block) {
                *scan = (*scan)->next;
            }
        }
    }
}

// 0x5056B0
void addblocktoloop(Loop* loop, PCodeBlock* block) {
    addblock(&loop->blocks, block);
}

// 0x5056D0
static Boolean isexit(Loop* loop, PCodeBlock* block) {
    PCLink* link;

    for (link = block->successors; link; link = link->nextLink) {
        if (!bitvectorgetbit(link->block->blockIndex, loop->blocks.vec)) {
            return 1;
        }
    }
    return 0;
}

// 0x505720
static void findnaturalloop(Loop* loop) {
    int sp;
    PCodeBlock* header;
    PCodeBlock* block;
    PCLink* link;
    LoopBlockList* bl;
    LoopBlockList* bl2;

    sp = 0;
    addblock(&loop->blocks, loop->header);
    for (link = loop->header->predecessors; link; link = link->nextPred) {
        block = link->from;
        header = loop->header;
        if (bitvectorgetbit(header->blockIndex, dominators[block->blockIndex]) && block != header) {
            addblock(&loop->blocks, block);
            blockstack[sp++] = block;
        }
    }
    while (sp) {
        block = blockstack[--sp];
        for (link = block->predecessors; link; link = link->nextPred) {
            if (!bitvectorgetbit(link->from->blockIndex, loop->blocks.vec)) {
                addblock(&loop->blocks, link->from);
                blockstack[sp++] = link->from;
            }
        }
    }
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        if (isexit(loop, bl->block)) {
            addblock(&loop->exits, bl->block);
        }
    }
    // the members that dominate every exit
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        for (bl2 = loop->blocks.list; bl2; bl2 = bl2->next) {
            if (bitvectorgetbit(bl2->block->blockIndex, loop->exits.vec) &&
                !bitvectorgetbit(bl->block->blockIndex, dominators[bl2->block->blockIndex])) {
                break;
            }
        }
        if (!bl2) {
            addblock(&loop->domexits, bl->block);
        }
    }
    // the members that dominate every back edge's source
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        for (link = loop->header->predecessors; link; link = link->nextPred) {
            if (bitvectorgetbit(link->from->blockIndex, loop->blocks.vec) &&
                !bitvectorgetbit(bl->block->blockIndex, dominators[link->from->blockIndex])) {
                break;
            }
        }
        if (!link) {
            addblock(&loop->domlatches, bl->block);
        }
    }
    if (loop->exits.count == 0) {
        loop->flags |= LOOP_NOEXITS;
    }
}

// 0x505940
static void addlooptolist(Loop* loop, Loop** list) {
    Loop** scan;
    Loop* l;

    scan = list;
    for (l = *scan; l; l = *scan) {
        if (bitvectorgetbit(loop->header->blockIndex, l->blocks.vec)) {
            loop->parent = l;
            addlooptolist(loop, &l->children);
            return;
        }
        if (bitvectorgetbit(l->header->blockIndex, loop->blocks.vec)) {
            *scan = l->next;
            l->parent = loop;
            l->next = loop->children;
            loop->children = l;
        } else {
            scan = &l->next;
        }
    }
    loop->next = *list;
    *list = loop;
}

static Loop* newloop(UInt8 kind) {
    Loop* loop;

    loop = lalloc(sizeof(Loop));
    memclrw(loop, sizeof(Loop));
    loop->kind = kind;
    loop->id = loopcount++;
    return loop;
}

// 0x5059D0
static void findloops(void) {
    Loop* loop;

    blockstack = oalloc(pcblockcount * sizeof(PCodeBlock*));
    for (; headers; headers = headers->next) {
        loop = newloop(LOOP_LOOP);
        loop->header = headers->block;
        loop->weight = loop->header->loopWeight;
        initblockset(&loop->blocks);
        initblockset(&loop->exits);
        initblockset(&loop->domexits);
        initblockset(&loop->domlatches);
        findnaturalloop(loop);
        addlooptolist(loop, &loopsinflowgraph);
    }
}

// 0x505A90: a branch (or a switch's case) from `from` to `to` instead
static void retargetbranch(PCode* pcode, PCodeBlock* from, PCodeLabel* to) {
    PCodeArg* arg;

    arg = pcode_branchtarget(pcode);
    if (!arg) {
        CError_Internal("LoopDetection.c", 552);
    }
    if (arg->data.label.label->block == from) {
        pcode_setbranchtarget(pcode, to);
    }
}

// 0x586290: retargetbranch for a branch with a target (b137 keeps it, and two empty hooks
// beside it, apart from LoopDetection.c)
void loop_retargetbranch(PCode* pcode, PCodeBlock* from, PCodeLabel* to) {
    if (pcode_hasbranchtarget(pcode)) {
        retargetbranch(pcode, from, to);
    }
}

// the new block in each enclosing loop, and in its two dominance sets where `like` is
static void addblocktoparents(Loop* loop, PCodeBlock* block, PCodeBlock* like) {
    Loop* p;

    for (p = loop->parent; p; p = p->parent) {
        addblocktoloop(p, block);
        if (bitvectorgetbit(like->blockIndex, p->domexits.vec)) {
            addblock(&p->domexits, block);
        }
        if (bitvectorgetbit(like->blockIndex, p->domlatches.vec)) {
            addblock(&p->domlatches, block);
        }
    }
}

// 0x505AE0: the preheader, before the loop's first block, which every entry from outside goes
// through; a one-block loop that branches to itself also gets a block for its back edge
void insertpreheader(Loop* loop) {
    PCodeBlock* header;
    PCodeBlock* block;
    PCodeBlock* pre;
    PCodeBlock* back;
    PCLink* link;
    PCode* pcode;
    PCodeArg* arg;

    header = loop->header;
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (bitvectorgetbit(block->blockIndex, loop->blocks.vec)) {
            break;
        }
    }
    pre = insertblockbefore(block);
    loop->preheader = pre;
    if (!header->labels) {
        pclabel(header, makepclabel());
    }
    appendpcode(pre, pcode_makebranch(header->labels));
    pre->loopWeight = loop->parent ? loop->parent->weight : 1;
    for (link = header->predecessors; link; link = link->nextPred) {
        block = link->from;
        if (bitvectorgetbit(block->blockIndex, loop->blocks.vec)) {
            continue;
        }
        if (block->pcodeCount) {
            loop_retargetbranch(block->lastPCode, header, pre->labels);
            if (block->flags & 0x10) {
                for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
                    if (pcode_hasbranchtarget(pcode)) {
                        retargetbranch(pcode, header, pre->labels);
                    }
                }
            }
        }
        linkblocks(block, pre);
        unlinkblocks(block, header);
    }
    linkblocks(pre, header);
    if (header->pcodeCount) {
        arg = pcode_branchtarget(header->lastPCode);
        if (arg && arg->data.label.label->block == header) {
            back = insertblockbefore(header);
            back->loopWeight = loop->weight;
            unlinkblocks(header, header);
            linkblocks(header, back);
            linkblocks(back, header);
            arg->data.label.label = back->labels;
            addblocktoloop(loop, back);
            addblock(&loop->domlatches, back);
            addblocktoparents(loop, back, header);
        }
    }
    addblocktoparents(loop, pre, header);
}

// 0x505D90: the root, holding every block
static void makeroot(void) {
    Loop* root;
    Loop* child;
    PCodeBlock* block;

    root = newloop(LOOP_ROOT);
    root->children = loopsinflowgraph;
    loopsinflowgraph = root;
    for (child = root->children; child; child = child->next) {
        child->parent = root;
    }
    initblockset(&root->blocks);
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        addblock(&root->blocks, block);
    }
}

// 0x505E10: a LOOP_BLOCK leaf for each block not in an inner loop
static void addblockleaves(Loop* loop) {
    UInt32* vec;
    LoopBlockList* bl;
    Loop* l;
    Loop** tail;

    bitvectorinitialize(vec = oalloc(VECBYTES(pcblockcount)), pcblockcount, 0);
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        bitvectorsetbit(bl->block->blockIndex, vec);
    }
    for (l = loop->children; l; l = l->next) {
        for (bl = l->blocks.list; bl; bl = bl->next) {
            bitvectorclearbit(bl->block->blockIndex, vec);
        }
    }
    for (tail = &loop->children; *tail; tail = &(*tail)->next) {}
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        if (bitvectorgetbit(bl->block->blockIndex, vec)) {
            l = newloop(LOOP_BLOCK);
            l->header = bl->block;
            l->parent = loop;
            *tail = l;
            tail = &l->next;
        }
    }
}

// 0x505F40
static void walkloop(Loop* loop, void (*func)(Loop*), Boolean preorder) {
    Loop* child;

    switch (loop->kind) {
        case LOOP_LOOP:
        case LOOP_ROOT:
            if (preorder) {
                func(loop);
            }
            for (child = loop->children; child; child = child->next) {
                walkloop(child, func, preorder);
            }
            if (!preorder) {
                func(loop);
            }
            break;
        case LOOP_BLOCK:
            func(loop);
            break;
    }
}

// 0x505FB0
void walkloops(void (*func)(Loop*)) {
    Loop* loop;

    for (loop = loopsinflowgraph; loop; loop = loop->next) {
        walkloop(loop, func, 0);
    }
}

// 0x505FE0: a block before `before` through which the loop leaves for its exit target
static void insertexitblock(Loop* loop, PCodeBlock* before) {
    PCodeBlock* target;
    PCodeBlock* header;
    PCodeBlock* exit;
    PCodeBlock* block;
    PCLink* link;
    PCLink* succ;

    target = loop->exittarget;
    header = loop->header;
    if (!target) {
        return;
    }
    exit = insertblockbefore(before);
    exit->loopWeight = loop->parent ? loop->parent->weight : 1;
    for (link = target->predecessors; link; link = link->nextPred) {
        block = link->from;
        if (!bitvectorgetbit(block->blockIndex, loop->blocks.vec)) {
            continue;
        }
        if (block->pcodeCount) {
            if (block->lastPCode->flags & 1) {
                loop_retargetbranch(block->lastPCode, target, exit->labels);
            } else {
                succ = block->successors;
                if (succ && !succ->nextLink && succ->block != target) {
                    CError_Internal("LoopDetection.c", 868);
                }
            }
        }
        linkblocks(block, exit);
        unlinkblocks(block, target);
    }
    linkblocks(exit, target);
    loop->exittarget = exit;
    addblocktoparents(loop, exit, header);
}

// 0x506150: an enclosing loop has no exits
static int innoexitloop(Loop* loop) {
    Loop* l;

    if (!loop->parent) {
        return 0;
    }
    for (l = loop; l->parent; l = l->parent) {
        if (l->parent->exits.count == 0) {
            return 1;
        }
    }
    return 0;
}

// 0x506190: where every exit leads to one block, an exit block in front of it (right after the
// loop where the loop falls into it, else after the loop's last block that can take one)
static void setexittarget(Loop* loop) {
    LoopBlockList* bl;
    PCodeBlock* succ;
    PCodeBlock* block;
    PCodeBlock* after;
    PCLink* link;
    SInt32 count;
    SInt32 preds;

    loop->exittarget = NULL;
    count = 0;
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        if (!bitvectorgetbit(bl->block->blockIndex, loop->exits.vec)) {
            continue;
        }
        for (link = bl->block->successors; link; link = link->nextLink) {
            succ = link->block;
            if (bitvectorgetbit(succ->blockIndex, loop->blocks.vec)) {
                continue;
            }
            if (!loop->exittarget) {
                loop->exittarget = succ;
            } else if (loop->exittarget != succ) {
                loop->exittarget = NULL;
                return;
            }
            count++;
        }
    }
    if (!loop->exittarget) {
        return;
    }
    preds = 0;
    for (link = loop->exittarget->predecessors; link; link = link->nextPred) {
        preds++;
    }
    if (preds == count) {
        return;
    }
    if (loop->exittarget->prevBlock &&
        bitvectorgetbit(loop->exittarget->prevBlock->blockIndex, loop->blocks.vec)) {
        insertexitblock(loop, loop->exittarget);
        return;
    }
    after = NULL;
    for (block = pclastblock; block; block = block->prevBlock) {
        if (bitvectorgetbit(block->blockIndex, loop->blocks.vec)) {
            continue;
        }
        if (!innoexitloop(loop) || !bitvectorgetbit(block->blockIndex, loop->parent->blocks.vec)) {
            after = block;
            break;
        }
    }
    if (after && after->nextBlock) {
        insertexitblock(loop, after->nextBlock);
    } else {
        loop->exittarget = NULL;
    }
}

// 0x506320: the loops (with leaves: plus a LOOP_BLOCK leaf for each block and a root)
Loop* findloopsinflowgraph(Boolean leaves) {
    loopsinflowgraph = NULL;
    loopcount = 0;
    blocksetbits = pcblockcount * 3;
    computedominators();
    if (findloopheaders()) {
        blocksetbits += headercount * 5;
        findloops();
        walkloops(insertpreheader);
        walkloops(setexittarget);
    }
    if (leaves) {
        makeroot();
        walkloops(addblockleaves);
    }
    freeoheap();
    return loopsinflowgraph;
}

// 0x5063A0: a dominates b
Boolean blockdominates(PCodeBlock* a, PCodeBlock* b) {
    return bitvectorgetbit(a->blockIndex, dominators[b->blockIndex]);
}

// 0x586270, 0x586280: b137's hooks for a loop and each of its instructions; empty
void loop_analyzehook(Loop* loop) {}
void loop_analyzepcodehook(Loop* loop, PCode* pcode) {}

// 0x5063D0
void analyzeloop(Loop* loop) {
    LoopBlockList* bl;
    PCodeBlock* block;
    PCode* pcode;
    PCodeBlock* first;

    loop->pcodecount = 0;
    loop->flags = (loop->flags & 7) | LOOP_STRAIGHT;
    loop->unk66 = 0;
    loop->unk6E = 0;
    loop->unk76 = 0;
    loop->unk7E = 0;
    loop->unk58 = -1;
    loop_analyzehook(loop);
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        block = bl->block;
        loop->pcodecount += block->pcodeCount;
        if (block != loop->header &&
            !(block->successors &&
              !block->successors->nextLink &&
              block->predecessors &&
              !block->predecessors->nextPred)) {
            loop->flags &= ~LOOP_STRAIGHT;
        }
        if ((block->flags & 0x200) == 0x200) {
            loop->flags |= LOOP_FLAG200;
        }
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->flags & 8) {
                loop->flags |= LOOP_HASCALL;
            } else if (pcode->flags & 0x100) {
                loop->flags |= LOOP_FLAG100;
            }
            loop_analyzepcodehook(loop, pcode);
        }
    }
    // a loop with no call, not optimizing for size: its header aligned
    if (!copts.optimizesize &&
        ((loop->flags & LOOP_HASCALL) | 2) == 2 &&
        loop->preheader &&
        (first = loop->preheader->nextBlock)) {
        first->flags |= 0x400;
    }
}

// 0x5064C0
static void analyzeloops(Loop* loop) {
    for (; loop; loop = loop->next) {
        if (loop->children) {
            analyzeloops(loop->children);
        }
        analyzeloop(loop);
    }
}

// 0x5064F0
void analyzeloopsinflowgraph(void) {
    if (loopsinflowgraph) {
        analyzeloops(loopsinflowgraph);
    }
}
