// mwccpsp 3.0.1: the MIPS back end's loop detection (0x54A9E0..0x54B9B0).
// 2.4.7's LoopDetection.c finds loops the same way (dominators, back edges,
// natural loops, preheaders), but 3.0.1 keeps them in its own tree of
// Loop301 nodes, numbers them, and records per-class register pressure.
#include "compiler/common.h"
#include "compiler/BitVectors.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "psp/BE.h"
#include "psp/Liveness.h"
#include "psp/Loop301.h"
#if MWCC_CORE == MWCC_CORE_B233
#include <string.h>
#endif

extern SInt32 data_00624D40; // pcblockcount
extern SInt32 func_00462160(char rclass);
extern MPCodeBlock* func_0046F660(MPCodeBlock* from, MPCodeBlock* to);
extern void func_004AFFC0(); // listing hook

Loop301* data_006258BC; // the loop forest
SInt32 data_00624BA8; // loops numbered so far
SInt32 data_00607668; // bits in a block set (3 * pcblockcount)
MPCodeBlock** data_0060766C; // findnaturalloop's stack
SInt32 data_00607670; // loop headers found
BlockList301* data_00607674; // loop headers
UInt32** data_00607678; // dominators, by block number
RegPressure301 data_00624E04[7];

#define GETBIT(vec, n) (((vec)[(n) >> 5] >> ((n) & 31)) & 1)
#define SETBIT(vec, n) ((vec)[(n) >> 5] |= 1u << ((n) & 31))
#define CLRBIT(vec, n) ((vec)[(n) >> 5] &= ~(1u << ((n) & 31)))
#define VECBYTES(n) (4 * (((n) + 31) >> 5))

#define NEWLOOP(loop, k) \
    (loop) = lalloc(sizeof(Loop301)); \
    memclrw((loop), sizeof(Loop301)); \
    (loop)->kind = (k); \
    (loop)->id = data_00624BA8++

static void initblockset(BlockSet301* set) {
    set->count = 0;
    set->list = NULL;
    bitvectorinitialize(set->vec = lalloc(4 * ((data_00607668 + 31) >> 5)), data_00607668, 0);
}

static void addblock(BlockSet301* set, MPCodeBlock* block) {
    BlockList301* bl;

    if (!bitvectorgetbit(block->number, set->vec)) {
        set->count++;
        bl = lalloc(sizeof(BlockList301));
        bl->block = block;
        bl->next = set->list;
        set->list = bl;
        bitvectorsetbit(block->number, set->vec);
    }
}

static Boolean isexit(Loop301* loop, MPCodeBlock* block) {
    MPBlockLink* link;
    MPCodeBlock* succ;

    for (link = block->successors; link && (succ = link->block, 1); link = link->next) {
        if (!bitvectorgetbit(succ->number, loop->blocks.vec)) {
            return 1;
        }
    }
    return 0;
}

// 0x54AD40
static void walkloop(Loop301* loop, void (*func)(Loop301*), Boolean preorder) {
    Loop301* child;

    switch (loop->kind) {
        case LOOP301_LOOP:
        case LOOP301_ROOT:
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
        case LOOP301_BLOCK:
            func(loop);
            break;
    }
}

// 0x54AD10
void func_0054AD10(void (*func)(Loop301*)) {
    Loop301* loop;

    for (loop = data_006258BC; loop; loop = loop->next) {
        walkloop(loop, func, 0);
    }
}

// 0x54B8A0: steps the live sets back over pc.
#if MWCCPS2 && !MWCC_CORE && !MWCCPSP_NATIVE
// mwccps2 (b198 0x55D890, b210): the bit operations written out with the class as a
// signed byte (the PS2 b198 decompilation's); they rely on x86 masking the shift count,
// so the native keeps the bit macros
static void stepback(MPCode* pc) {
    MOperand* op;
    SInt32 n;

    op = pc->args;
    n = pc->argcount;
    while (n--) {
        if (op->kind == 0 && (op->flags & 2)) {
            if ((data_0062541C[(SInt8)op->rclass].current[op->reg >> 5] >> op->reg) & 1) {
                data_00624E04[(SInt8)op->rclass].count--;
            }
            data_0062541C[(SInt8)op->rclass].current[op->reg >> 5] &= ~(1u << (op->reg & 31));
        }
        op++;
    }
    op = pc->args;
    n = pc->argcount;
    while (n--) {
        if (op->kind == 0 && (op->flags & 1)) {
            if (!((data_0062541C[(SInt8)op->rclass].current[op->reg >> 5] >> op->reg) & 1)) {
                data_00624E04[(SInt8)op->rclass].count++;
            }
            data_0062541C[(SInt8)op->rclass].current[op->reg >> 5] |= 1u << op->reg;
        }
        op++;
    }
}
#else
static void stepback(MPCode* pc) {
    MOperand* op;
    int n;
    UInt32* live;

    for (n = pc->argcount, op = pc->args; n; n--, op++) {
        if (op->kind == 0 && (op->flags & 2)) {
            live = data_0062541C[op->rclass].current;
            if (GETBIT(live, op->reg)) {
                data_00624E04[op->rclass].count--;
            }
            CLRBIT(live, op->reg);
        }
    }
    for (n = pc->argcount, op = pc->args; n; n--, op++) {
        if (op->kind == 0 && (op->flags & 1)) {
            live = data_0062541C[op->rclass].current;
            if (!GETBIT(live, op->reg)) {
                data_00624E04[op->rclass].count++;
            }
            SETBIT(live, op->reg);
        }
    }
}
#endif

// 0x54B760: the register pressure of every block
static void computepressure(void) {
    RegClass301 rclass;
    MPCodeBlock* block;
    MPCode* pc;

    for (rclass = 0; rclass < RC301_MAX; rclass++) {
        data_00624E04[rclass].perblock = oalloc(data_00624D40 * sizeof(SInt32));
        data_00624E04[rclass].avail = func_00462160(rclass);
    }
    for (block = data_00624FD0; block; block = block->next) {
        func_004C3460(block);
        for (rclass = 0; rclass < RC301_MAX; rclass++) {
            data_00624E04[rclass].count =
                bitvectorcount(data_0062541C[rclass].current, data_0062541C[rclass].n);
        }
        for (rclass = 0; rclass < RC301_MAX; rclass++) {
            data_00624E04[rclass].perblock[block->number] = data_00624E04[rclass].count;
        }
        for (pc = block->last; pc; pc = pc->prev) {
            stepback(pc);
            for (rclass = 0; rclass < RC301_MAX; rclass++) {
                if ((UInt32)data_00624E04[rclass].perblock[block->number] <
                    (UInt32)data_00624E04[rclass].count) {
                    data_00624E04[rclass].perblock[block->number] = data_00624E04[rclass].count;
                }
            }
        }
    }
}

// 0x54AAD0
static void looppressure(Loop301* loop) {
    RegClass301 rclass;
    BlockList301* bl;
    SInt32 v;

    switch (loop->kind) {
        case LOOP301_BLOCK:
            for (rclass = 0; rclass < RC301_MAX; rclass++) {
                loop->pressure[rclass] = data_00624E04[rclass].perblock[loop->header->number];
            }
            break;
        case LOOP301_LOOP:
        case LOOP301_ROOT:
            for (rclass = 0; rclass < RC301_MAX; rclass++) {
                loop->pressure[rclass] = 0;
            }
            for (bl = loop->blocks.list; bl; bl = bl->next) {
                for (rclass = 0; rclass < RC301_MAX; rclass++) {
                    v = data_00624E04[rclass].perblock[bl->block->number];
                    if ((UInt32)v > (UInt32)loop->pressure[rclass]) {
                        loop->pressure[rclass] = v;
                    }
                }
            }
            break;
    }
}

// 0x54AAB0
void func_0054AAB0(void) {
    computepressure();
    func_0054AD10(looppressure);
}

#if MWCCPS2
// compiler/optimizer/LoopDetection.c defines these names too; unique names
// let config/replace.txt (base names) list this unit's copies
#define computedominators computedominators301
#define findloopheaders findloopheaders301
#define addlooptolist addlooptolist301
#endif
// 0x54B5B0: computedominators
static void computedominators(void) {
    SInt32 n;
    SInt32 i;
    int changed;
    UInt32* vec;
    MPCodeBlock* block;
    MPBlockLink* link;

    n = data_00624D40;
    data_00607678 = oalloc(n * sizeof(UInt32*));
    for (i = 0; i < data_00624D40; i++) {
        data_00607678[i] = oalloc(VECBYTES(n));
#if MWCC_CORE == MWCC_CORE_B233 && MWCCPSP_NATIVE
        // a deleted block can stay in a predecessor list (2.3.3 keeps stale
        // predecessors); its vector, never initialized, is old oheap content
        // in the original and was ASLR-dependent here. All ones (no
        // constraint) measures best: 5 functions more than zero
        memset(data_00607678[i], 0xFF, VECBYTES(n));
#endif
    }
    vec = oalloc(VECBYTES(n));
    bitvectorinitialize(data_00607678[data_00624FD0->number], n, 0);
    data_00607678[data_00624FD0->number][0] |= 1;
    for (block = data_00624FD0->next; block; block = block->next) {
        bitvectorinitialize(data_00607678[block->number], n, 0xFFFFFFFF);
    }
    computedepthfirstordering();
    do {
        changed = 0;
        for (i = 0; i < data_00624D40; i++) {
            block = data_00625418[i];
            if (!block || block->number == data_00624FD0->number) {
                continue;
            }
            link = block->predecessors;
            bitvectorcopy(vec, data_00607678[link->from->number], n);
            for (link = link->nextpred; link; link = link->nextpred) {
                bitvectorintersect(vec, data_00607678[link->from->number], n);
            }
            SETBIT(vec, block->number);
            if (bitvectorchanged(data_00607678[block->number], vec, n)) {
                changed = 1;
            }
        }
    } while (changed);
}

// 0x54B520: findloopheaders
static BlockList301* findloopheaders(void) {
    MPCodeBlock* block;
    MPCodeBlock* pred;
    MPBlockLink* link;
    BlockList301* bl;

    data_00607674 = NULL;
    data_00607670 = 0;
    for (block = data_00624FD0->next; block; block = block->next) {
        for (link = block->predecessors; link && (pred = link->from, 1); link = link->nextpred) {
            if (bitvectorgetbit(block->number, data_00607678[pred->number])) {
                bl = oalloc(sizeof(BlockList301));
                bl->block = block;
                bl->next = data_00607674;
                data_00607674 = bl;
                data_00607670++;
                break;
            }
        }
    }
    return data_00607674;
}

#if MWCCPS2
// compiler/optimizer/LoopDetection.c has a findnaturalloop too; a unique
// name lets config/replace.txt (base names) list this one
#define findnaturalloop findnaturalloop301
#endif
// 0x54B2E0: findnaturalloop
static void findnaturalloop(Loop301* loop) {
    int sp;
    MPCodeBlock* header;
    MPCodeBlock* block;
    MPBlockLink* link;
    BlockList301* bl;

    sp = 0;
    addblock(&loop->blocks, loop->header);
    for (link = loop->header->predecessors; link && (block = link->from, 1);
         link = link->nextpred) {
        header = loop->header;
        if (bitvectorgetbit(header->number, data_00607678[block->number]) && block != header) {
            addblock(&loop->blocks, block);
            data_0060766C[sp++] = block;
        }
    }
    while (sp) {
        block = data_0060766C[--sp];
        for (link = block->predecessors; link && (block = link->from, 1); link = link->nextpred) {
            if (!bitvectorgetbit(block->number, loop->blocks.vec)) {
                addblock(&loop->blocks, block);
                data_0060766C[sp++] = block;
            }
        }
    }
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        if (isexit(loop, bl->block)) {
            addblock(&loop->exits, bl->block);
        }
    }
    if (loop->exits.count == 0) {
        loop->flags |= 1;
    }
}

// 0x54B250: addlooptolist
static void addlooptolist(Loop301* loop, Loop301** list) {
    Loop301** scan;
    Loop301* l;

    scan = list;
    for (l = *scan; l; l = *scan) {
        if (GETBIT(l->blocks.vec, loop->header->number)) {
            loop->parent = l;
            addlooptolist(loop, &l->children);
            return;
        }
        if (GETBIT(loop->blocks.vec, l->header->number)) {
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

// 0x54B150: the loop's preheader, made when its single outside predecessor
// falls through into the header.
static void insertpreheader(Loop301* loop) {
    MPCodeBlock* block;
    MPCodeBlock* header;
    MPBlockLink* link;
    MPBlockLink* succ;
    MPCodeBlock* pre;
    Loop301* p;

    pre = NULL;
    header = loop->header;
    for (link = header->predecessors; link && (block = link->from, 1); link = link->nextpred) {
        if (!bitvectorgetbit(block->number, loop->blocks.vec)) {
            if (pre) {
                return;
            }
            pre = block;
        }
    }
    if (pre) {
        succ = pre->successors;
        if (!((succ && !succ->next) ||
              (succ && succ->next && !succ->next->next && pre->next == header))) {
            return;
        }
        if (pre->next == header) {
            pre = func_0046F660(pre, header);
            for (p = loop->parent; p; p = p->parent) {
                addblock(&p->blocks, pre);
            }
        }
    }
    loop->preheader = pre;
    if (!loop->children) {
        loop->flags |= 2;
    }
}

// 0x54B060: the root, holding every block
static void makeroot(void) {
    Loop301* child;
    MPCodeBlock* block;
    Loop301* root;

    NEWLOOP(root, LOOP301_ROOT);
    root->children = data_006258BC;
    data_006258BC = root;
    for (child = root->children; child; child = child->next) {
        child->parent = root;
    }
    initblockset(&root->blocks);
    for (block = data_00624FD0; block; block = block->next) {
        addblock(&root->blocks, block);
    }
}

// 0x54AF30: a LOOP301_BLOCK leaf for each block not in an inner loop
static void addblockleaves(Loop301* loop) {
    UInt32* vec;
    BlockList301* bl;
    Loop301* l;
    Loop301** tail;

    bitvectorinitialize(vec = oalloc(4 * ((data_00624D40 + 31) >> 5)), data_00624D40, 0);
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        bitvectorsetbit(bl->block->number, vec);
    }
    for (l = loop->children; l; l = l->next) {
        for (bl = l->blocks.list; bl; bl = bl->next) {
            bitvectorclearbit(bl->block->number, vec);
        }
    }
    for (tail = &loop->children; (l = *tail); tail = &l->next) {}
    for (bl = loop->blocks.list; bl; bl = bl->next) {
        if (bitvectorgetbit(bl->block->number, vec)) {
            NEWLOOP(l, LOOP301_BLOCK);
            l->header = bl->block;
            l->parent = loop;
            *tail = l;
            tail = &l->next;
        }
    }
}

static void findloops(void) {
    Loop301* loop;

    data_0060766C = oalloc(data_00624D40 * sizeof(MPCodeBlock*));
    for (; data_00607674; data_00607674 = data_00607674->next) {
        NEWLOOP(loop, LOOP301_LOOP);
        loop->header = data_00607674->block;
        initblockset(&loop->blocks);
        initblockset(&loop->exits);
        findnaturalloop(loop);
        addlooptolist(loop, &data_006258BC);
    }
}

// 0x54AB90: findloopsinflowgraph
Loop301* func_0054AB90(Boolean blocks) {
    data_006258BC = NULL;
    data_00624BA8 = 0;
    data_00607668 = data_00624D40 * 3;
    computedominators();
    if (findloopheaders()) {
        findloops();
        if (copts.debuglisting) {
            func_004AFFC0();
        }
        func_0054AD10(insertpreheader);
    }
    if (blocks) {
        makeroot();
        func_0054AD10(addblockleaves);
    }
    freeoheap();
    return data_006258BC;
}
