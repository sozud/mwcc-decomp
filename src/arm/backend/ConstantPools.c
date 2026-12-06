// mwccarm b137's ConstantPools.c (0x514AE0..0x5159F0): literal pools.
//
// Before assembly, every literal load (ldconst, ldr =x, lda: OpcodeInfo.flags2 0x800000) gets an
// entry in a pool: a block of dcd words placed after a block that ends in an unconditional branch,
// or after a branch made around it once the pool's first user would go out of reach (4 KB in ARM,
// 1 KB in Thumb, less a margin of 0x60). In ARM, a load reuses an equal entry of the open pool or
// of a placed pool that is still in reach (0xFA0 bytes back). Then each load becomes a pc-relative
// ldr from its entry, and in Thumb conditional branches out of range go through an island or are
// split; Thumb pools are word aligned with nops.
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "compiler/CError.h"
#include "compiler/CMangler.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"

#pragma pack(push, 2)

typedef struct PoolUse {
    struct PoolUse* next;
    PCode* pcode; // the literal load
} PoolUse; // 8

typedef struct PoolEntry {
    struct PoolEntry* next; // +0x00
    PoolUse* uses; // +0x04
    PCode* dcd; // +0x08: the word, once placed
    Object* obj; // +0x0C
    SInt32 offset; // +0x10: the value, or the offset from obj
    PCodeLabel* label; // +0x14
} PoolEntry; // 0x18

typedef struct ConstantPool {
    struct ConstantPool* next; // +0x00: the placed pools, last placed first
    PoolEntry* entries; // +0x04
    PoolEntry* lastentry; // +0x08
    PCode* first; // +0x0C: the first load from it
    PCode* last; // +0x10: the last load from it
    SInt32 size; // +0x14
    PCodeBlock* block; // +0x18: where it is placed
} ConstantPool; // 0x1C

#pragma pack(pop)

extern UInt8 b137_func_004EAB20(Object* obj); // the section class of a data object
extern Boolean is_const_object(Object* obj);
extern SInt32 b137_func_00502360(PCodeBlock* block, SInt32 size); // pads a block with nops
extern void b137_func_00505330(char* name, char* title); // lists the PCode
extern Boolean b137_data_0063D59C; // list the PCode after each pass
extern Object* b137_data_0063A7B0; // the function being generated
extern SInt32 objgen_sbreg; // the static base register

ConstantPool* constantpools; // 0x627E10

// how far back an ARM load reaches a placed pool's entry, and the margin left before a pool's
// first user goes out of reach: b131 and b136 reach 0xFC0 back with a margin of 0x40
#if ARM_BEFORE(137)
#define POOL_REACH 0xFC0
#define POOL_MARGIN 0x40
#else
#define POOL_REACH 0xFA0
#define POOL_MARGIN 0x60
#endif

// 0x514AE0: an object whose literal is never shared
static Boolean is_unshared(Object* obj) {
    if (obj && b137_func_004EAB20(obj) == 2) {
        return 1;
    }
    return 0;
}

// 0x514B00: estimated offsets, with a far Thumb branch counted as a bl
static void estimate_offsets(void) {
    PCodeBlock* block;
    PCode* pcode;
    SInt32 offset;
    SInt32 align;

    offset = 0;
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->align && (block->flags & 0x400)) {
            align = 1 << block->align;
            offset += ((align + offset - 1) & ~(align - 1)) - offset;
        }
        block->codeOffset = offset;
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            pcode->offset = offset;
            switch (pcode->op) {
                case PC_T_B_2:
                    offset += opcodeinfo[PC_T_BL].size;
                    break;
                case PC_T_B:
                    offset += opcodeinfo[PC_T_B].size + opcodeinfo[PC_T_BL].size;
                    break;
                default:
                    offset += opcodeinfo[pcode->op].size;
                    break;
            }
        }
    }
}

// 0x514BB0
static ConstantPool* new_pool(void) {
    ConstantPool* pool;

    pool = lalloc(sizeof(ConstantPool));
    memclrw(pool, sizeof(ConstantPool));
    return pool;
}

// 0x514BD0: a literal load uses an entry of pool (an equal one, or a new one)
static void add_to_pool(
    PCode* pcode, PCodeLabel* label, Object* obj, SInt32 offset, ConstantPool* pool
) {
    PoolEntry* entry;
    PoolUse* use;

    if (is_unshared(obj)) {
        entry = NULL;
    } else {
        for (entry = pool->entries; entry; entry = entry->next) {
            if (entry->obj == obj && entry->offset == offset && entry->label == label) {
                break;
            }
        }
    }
    if (!entry) {
        entry = lalloc(sizeof(PoolEntry));
        memclrw(entry, sizeof(PoolEntry));
        entry->label = label;
        entry->obj = obj;
        entry->offset = offset;
        if (pool->lastentry) {
            pool->lastentry->next = entry;
        } else {
            pool->entries = entry;
        }
        pool->lastentry = entry;
        pool->size += 4;
    }
    use = lalloc(sizeof(PoolUse));
    memclrw(use, sizeof(PoolUse));
    use->pcode = pcode;
    use->next = entry->uses;
    entry->uses = use;
    if (!pool->first) {
        pool->first = pcode;
    }
    pool->last = pcode;
}

// 0x514CB0: the pool's words in a new block after block
static void place_pool(ConstantPool* pool, PCodeBlock* block) {
    PCodeBlock* poolblock;
    PoolEntry* entry;

    poolblock = galloc(sizeof(PCodeBlock));
    memclrw(poolblock, sizeof(PCodeBlock));
    poolblock->blockIndex = pcblockcount++;
    poolblock->flags |= 0x100;
    poolblock->prevBlock = block;
    poolblock->nextBlock = block->nextBlock;
    if (poolblock->nextBlock) {
        poolblock->nextBlock->prevBlock = poolblock;
    }
    block->nextBlock = poolblock;
    if (block == pclastblock) {
        pclastblock = poolblock;
    }
    for (entry = pool->entries; entry; entry = entry->next) {
        entry->dcd =
            makepcode(copts.thumb ? PC_T_DCD : PC_DCD, entry->label, entry->obj, entry->offset);
        appendpcode(poolblock, entry->dcd);
    }
    pool->block = poolblock;
    pool->next = constantpools;
    constantpools = pool;
    if ((poolblock = poolblock->nextBlock)) {
        pool->block->codeOffset = poolblock->codeOffset;
    }
}

// 0x514D70: a new labelled block after block
static PCodeBlock* new_block_after(PCodeBlock* block) {
    PCodeBlock* newblock;

    newblock = galloc(sizeof(PCodeBlock));
    memclrw(newblock, sizeof(PCodeBlock));
    newblock->blockIndex = pcblockcount++;
    pclabel(newblock, makepclabel());
    newblock->prevBlock = block;
    newblock->nextBlock = block->nextBlock;
    if (block->nextBlock) {
        block->nextBlock->prevBlock = newblock;
    }
    block->nextBlock = newblock;
    return newblock;
}

// 0x514DC0: the instructions after pcode into a new block (NULL when pcode ends its block)
static PCodeBlock* split_block_after(PCode* pcode) {
    PCodeBlock* block;
    PCodeBlock* newblock;
    PCode* p;

    block = pcode->block;
    newblock = new_block_after(block);
    if (pclastblock == block) {
        pclastblock = newblock;
    }
    if (pcode == block->lastPCode) {
        return NULL;
    }
    newblock->firstPCode = pcode->nextPCode;
    newblock->lastPCode = block->lastPCode;
    block->lastPCode = pcode;
    pcode->nextPCode->prevPCode = NULL;
    pcode->nextPCode = NULL;
    for (p = newblock->firstPCode; p; p = p->nextPCode) {
        p->block = newblock;
        block->pcodeCount--;
        newblock->pcodeCount++;
    }
    return newblock;
}

// 0x514E30: a branch after pcode over the room a pool will take; returns pcode's block
static PCodeBlock* branch_around_pool(PCode* pcode) {
    PCodeLabel* label;
    PCodeBlock* rest;

    label = makepclabel();
    rest = split_block_after(pcode);
    pclabel(pcode->block->nextBlock, label);
    emitpcodeafter(pcode, copts.thumb ? PC_T_B_2 : PC_B, label);
    if (rest) {
        if (!rest->firstPCode) {
            CError_Internal("ConstantPools.c", 370);
        }
        rest->codeOffset = rest->firstPCode->offset;
    }
    return pcode->block;
}

// 0x514EB0: use an equal entry of pool, if it has one
static Boolean share_entry(
    PCode* pcode, PCodeLabel* label, Object* obj, SInt32 offset, ConstantPool* pool
) {
    PoolEntry* entry;

    if (is_unshared(obj) == 1) {
        return 0;
    }
    for (entry = pool->entries; entry; entry = entry->next) {
        if (entry->obj == obj && entry->offset == offset && entry->label == label) {
            add_to_pool(pcode, label, obj, offset, pool);
            return 1;
        }
    }
    return 0;
}

// 0x514F20: use an equal entry of a placed pool still in reach
static Boolean share_placed_entry(
    PCode* pcode, PCodeLabel* label, Object* obj, SInt32 offset, ConstantPool* current
) {
    SInt32 before;
    ConstantPool* pool;

    if (is_unshared(obj) == 1) {
        return 0;
    }
    before = current ? current->size : 0;
    for (pool = constantpools; pool; pool = pool->next) {
        if (pcode->offset + (copts.thumb ? 4 : 8) -
                (pool->block->codeOffset - pool->size - before) >=
            POOL_REACH) {
            break;
        }
        if (share_entry(pcode, label, obj, offset, pool)) {
            return 1;
        }
        before += pool->size + 4;
    }
    return 0;
}

// 0x514FD0: the pools of the function's literal loads
static void collect_pools(void) {
    PCodeBlock* block;
    PCode* pcode;
    ConstantPool* pool;
    PCodeBlock* after;
    PCodeLabel* label;
    Object* obj;
    SInt32 offset;

    pool = NULL;
    after = NULL;
    estimate_offsets();
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pool &&
                pcode->offset - (pool->first->offset + (copts.thumb ? 4 : 8)) >=
                    (copts.thumb ? 0x3FC : 0x1000) - POOL_MARGIN) {
                if (!after ||
                    pool->last->offset + pool->size + (copts.thumb ? 4 : 8) - after->codeOffset >=
                        POOL_REACH) {
                    after = branch_around_pool(pool->last);
                    block = pcode->block;
                }
                place_pool(pool, after);
                pool = NULL;
            }
            if (!(pcode->flags & PCODE_FLAGS2(0x800000)) &&
                pcode->op != PC_LDCONST &&
                pcode->op != PC_T_LDCONST) {
                continue;
            }
            if (pcode->args[1].kind == 4) {
                label = NULL;
                obj = pcode->args[1].data.mem.obj;
                offset = pcode->args[1].data.mem.offset;
            } else if (pcode->args[1].kind == 6) {
                label = pcode->args[1].data.label.label;
                if (!PCODE_LABEL_OBJ(&pcode->args[1])) {
                    CError_Internal("ConstantPools.c", 536);
                }
                obj = PCODE_LABEL_OBJ(&pcode->args[1]);
                offset = 0;
            } else {
                obj = NULL;
                label = NULL;
                offset = pcode->args[1].data.imm.value;
            }
            if (!copts.thumb && pool && share_entry(pcode, label, obj, offset, pool)) {
                continue;
            }
            if (!copts.thumb &&
                constantpools &&
                share_placed_entry(pcode, label, obj, offset, pool)) {
                after = NULL;
                continue;
            }
            if (!pool) {
                pool = new_pool();
                after = NULL;
            }
            add_to_pool(pcode, label, obj, offset, pool);
            if (copts.thumb) {
                after = NULL;
            }
        }
        pcode = block->lastPCode;
        if ((pcode && ((pcode->op == PC_B && pcode->cond == COND_AL) || pcode->op == PC_T_B_2)) ||
            (block->flags & 0x112)) {
            after = block;
        }
    }
    if (pool) {
        place_pool(pool, pclastblock);
    }
}

// 0x515250: each literal load into a pc-relative ldr from its word
static void resolve_pool_loads(void) {
    ConstantPool* pool;
    PoolEntry* entry;
    PoolUse* use;
    PCode* pcode;
    PCode* p;
    PCode* dcd;
    SInt32 reg;
    SInt32 disp;
    SInt32 n;
    SInt32 i;

    assignpcodeoffsets();
    for (pool = constantpools; pool; pool = pool->next) {
        for (entry = pool->entries; entry; entry = entry->next) {
            for (use = entry->uses; use; use = use->next) {
                pcode = use->pcode;
                reg = pcode->args[0].data.reg.reg;
                disp = entry->dcd->offset - ((pcode->offset & ~3) + (copts.thumb ? 4 : 8));
                if (disp & 3) {
                    CError_Internal("ConstantPools.c", 620);
                }
                if (copts.thumb) {
                    if (disp >= 0x3FC && b137_data_0063D59C) {
                        b137_func_00505330(
                            CMangler_GetLinkName(b137_data_0063A7B0)->name, "AFTER POOLS PLACED"
                        );
                    }
                    if (disp < 0 || disp >= 0x3FC) {
                        CError_Internal("ConstantPools.c", 625);
                    }
                    emitpcodebefore(pcode, PC_T_LDR_7, reg, 0, disp);
                } else {
                    if ((disp <= -0x1000 || disp >= 0x1000) && b137_data_0063D59C) {
                        b137_func_00505330(
                            CMangler_GetLinkName(b137_data_0063A7B0)->name, "AFTER POOLS PLACED"
                        );
                    }
                    if (disp <= -0x1000 || disp >= 0x1000) {
                        CError_Internal("ConstantPools.c", 632);
                    }
                    emitpcodebefore(pcode, PC_LDR, reg, 0xC, 15, 0, disp);
                    if (pcode->cond != COND_AL) {
                        pcode->prevPCode->cond = pcode->cond;
                        pcode->prevPCode->flags |= 0x400;
                        pcode->prevPCode->flags &= ~0x4010;
                    }
                }
                // a position-independent address: the word is relative to the add of pc
                dcd = entry->dcd;
                if (dcd->args[0].kind == 4 && b137_func_004EAB20(dcd->args[0].data.mem.obj) == 2) {
                    p = pcode;
                    if (p->nextPCode) {
                        do {
                            p = p->nextPCode;
                            if (p->args[0].data.reg.reg == pcode->args[0].data.reg.reg) {
                                n = p->argCount;
                                i = 1;
                                if (n > 1) {
                                    for (; i < n; i++) {
                                        if (p->args[i].data.reg.reg == 15) {
                                            break;
                                        }
                                    }
                                }
                                if (p->args[i].data.reg.reg == 15) {
                                    break;
                                }
                            }
                        } while (p->nextPCode);
                    }
                    dcd->args[0].data.mem.offset +=
                        dcd->offset - (p->offset + (copts.thumb ? 4 : 8));
                }
                deletepcode(pcode);
            }
        }
    }
}

// 0x515500: Thumb: word-align the pools and the aligned blocks with nops
static void align_thumb_blocks(void) {
    PCodeBlock* block;
    PCodeBlock* b;
    PCode* first;
    SInt32 delta;
    SInt32 align;

    assignpcodeoffsets();
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        delta = 0;
        if ((block->flags & 0x1000) && (block->codeOffset & 3)) {
            if (block->prevBlock) {
                appendpcode(block->prevBlock, makepcode(PC_T_NOP));
                block->codeOffset += 2;
                delta = 2;
            }
        } else if (block->align && (block->flags & 0x400)) {
            align = 1 << block->align;
            delta += b137_func_00502360(
                block->prevBlock,
                ((align + block->codeOffset - 1) & ~(align - 1)) - block->codeOffset
            );
        } else if ((block->flags & 0x100) && (first = block->firstPCode)) {
            if (first->op == PC_T_NOP) {
                if (!(block->codeOffset & 3)) {
                    deletepcode(first);
                    delta = -2;
                }
            } else if (block->codeOffset & 3) {
                emitpcodebefore(first, PC_T_NOP);
                delta = 2;
            }
        }
        if (delta) {
            for (b = block->nextBlock; b; b = b->nextBlock) {
                b->codeOffset += delta;
            }
        }
    }
    assignpcodeoffsets();
}

// 0x515620: Thumb: branches out of range. A far b becomes a bl; a conditional branch goes through
// a b to the same label within reach, or is inverted over a new b to its target.
static void fix_thumb_branches(void) {
    Boolean changed;
    PCodeBlock* block;
    PCodeBlock* b;
    PCode* pcode;
    PCode* first;
    PCodeLabel* label;
    SInt32 from;
    SInt32 disp;

    do {
        changed = 0;
        align_thumb_blocks();
        for (block = pclastblock; block; block = block->prevBlock) {
            if (block->flags & 0x100) {
                continue;
            }
            if (block->flags & 0x10) {
                for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
                    if (pcode->op == PC_T_B_2) {
                        disp = pcode->args[0].data.label.label->block->codeOffset -
                            (pcode->offset + 4);
                        if (disp < -0x800 || disp > 0x7FE) {
                            CError_Internal("ConstantPools.c", 799);
                        }
                    }
                }
                continue;
            }
            if (!(pcode = block->lastPCode)) {
                continue;
            }
            if (pcode->op == PC_T_B_2 && pcode->args[0].kind == 6) {
                label = pcode->args[0].data.label.label;
                disp = label->block->codeOffset - (pcode->offset + 4);
                if (disp >= -0x800 && disp <= 0x7FE) {
                    continue;
                }
                emitpcodebefore(pcode, PC_T_BL, 0, label, 0);
                deletepcode(pcode);
                changed = 1;
                continue;
            }
            if (pcode->op != PC_T_B) {
                continue;
            }
            label = pcode->args[0].data.label.label;
            from = pcode->offset + 4;
            disp = label->block->codeOffset - from;
            if (disp > 0xFE) {
                for (b = pcode->block->nextBlock; b; b = b->nextBlock) {
                    first = b->firstPCode;
                    if (first &&
                        first->op == PC_T_B_2 &&
                        first->args[0].data.label.label == label &&
                        b->labels) {
                        if (b->codeOffset - from < 0xFE) {
                            pcode->args[0].data.label.label = b->labels;
                        } else {
                            b = NULL;
                        }
                        break;
                    }
                }
                if (b) {
                    continue;
                }
            }
            if (disp >= -0x100 && disp <= 0xFE) {
                continue;
            }
            if (pcode->nextPCode || !block->nextBlock) {
                CError_Internal("ConstantPools.c", 833);
            }
            emitpcodeafter(pcode, PC_T_B_2, label);
            if (!block->nextBlock->labels) {
                CError_Internal("ConstantPools.c", 835);
            }
            pcode->args[0].data.label.label = block->nextBlock->labels;
            pcode->cond ^= 1;
            split_block_after(pcode);
            b = pcode->block->nextBlock;
            b->codeOffset = b->nextBlock->codeOffset;
            b = pcode->block->nextBlock;
            b->firstPCode->offset = b->codeOffset;
            changed = 1;
        }
    } while (changed);
}

// 0x515860: the constant pools of the function
void b137_func_00515860(void) {
    constantpools = NULL;
    collect_pools();
    if (copts.thumb) {
        fix_thumb_branches();
    }
    resolve_pool_loads();
    if (constantpools && b137_data_0063D59C) {
        b137_func_00505330(
            CMangler_GetLinkName(b137_data_0063A7B0)->name, "AFTER CONSTANT POOLING"
        );
    }
}

// 0x5158C0: an address load (lda) of a data object made position independent: plus the static
// base (PID) or pc (PIC)
void b137_func_005158C0(PCode* pcode) {
    Object* obj;
    SInt32 reg;

    obj = pcode->args[1].data.mem.obj;
    reg = pcode->args[0].data.reg.reg;
    switch (pcode->op) {
        case PC_LDA:
            if (!is_const_object(obj) &&
                obj->datatype == DDATA &&
                ((copts.PID && !copts.pace_native_object) || copts.pace_native_object)) {
                emitpcodeafter(pcode, PC_ADD, reg, reg, 2, objgen_sbreg);
            }
            if (obj->datatype == DFUNC || obj->datatype == DVFUNC || is_const_object(obj)) {
                if (copts.PIC) {
                    emitpcodeafter(pcode, PC_ADD, reg, reg, 2, 15);
                }
            }
            break;
        case PC_T_LDA:
            if (!is_const_object(obj) &&
                obj->datatype == DDATA &&
                ((copts.PID && !copts.pace_native_object) || copts.pace_native_object)) {
                emitpcodeafter(pcode, PC_T_ADD_7, reg, objgen_sbreg);
            }
            if (obj->datatype == DFUNC || obj->datatype == DVFUNC || is_const_object(obj)) {
                if (copts.PIC) {
                    emitpcodeafter(pcode, PC_T_ADD_7, reg, 15);
                }
            }
            break;
        default:
            CError_Internal("ConstantPools.c", 915);
            break;
    }
}
