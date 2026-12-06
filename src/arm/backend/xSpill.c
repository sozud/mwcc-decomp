// mwccarm b137's xSpill.c (0x592710..0x593730): spill costs and spill code for the register
// coloring (Coloring.c).
//
// estimatespillcosts weighs each virtual register by its uses and definitions (by loop weight, or
// 1 when optimizing for size) and the registers live across what kills them; registers used in one
// block only, at a definition read before the next use or a use not redefined, are marked so
// spilling them gains nothing (IGNode flag 0x80). insertspillcode gives every spilled register a
// stack slot (StackFrame.c's assign_spill_location), then walks each block backwards: a definition
// stores a fresh temporary after it, a use loads one before the first use that follows a store or
// a kill; registers defined by one rematerializable instruction are recomputed instead.
#include "arm/InterferenceGraph.h"
#include "arm/Opcodes.h"
#include "arm/PCodeInfo.h"
#include "arm/PCode.h"
#include "arm/StackFrame.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/CodeGen.h"
#include "compiler/CompilerTools.h"
#include "compiler/Registers.h"
#include "compiler/objects.h"
#include "compiler/CMachine.h"

// b137's IGNode fields at +0x10.. (unk10 in arm/InterferenceGraph.h)
#define IG_USES(node) ((node)->unk10[0]) // weighted uses and kills across
#define IG_DEFS(node) ((node)->unk10[1]) // weighted definitions
#define IG_COPIES(node) ((node)->unk10[2]) // copies from or to it
#define IG_BLOCK(node) (*(PCodeBlock**)&(node)->unk1C[0]) // the first block using it
#define IG_DEFARG(node) (*(PCodeArg**)&(node)->unk1C[1]) // its first definition
#define IG_USEARG(node) (*(PCodeArg**)&(node)->unk1C[2]) // its last use

typedef struct SpillStats {
    SInt32 loads, stores, s8, loadweight, storeweight, s14;
} SpillStats;

extern SpillStats spillstats; // Coloring.c
extern SInt32 used_virtual_registers[RegClassMax];
extern int b137_func_004F9680(Object* obj); // the local is an incoming argument
extern int func_00461F50(void); // the scratch registers of every class

// 0x526D50..0x526F80 (b137, no file name; next to RegisterInfo.c): the spill code. A register
// pair's second half (node flag 0x10) is the word at offset 4; a Thumb variable spilled into a
// high register (VarInfo flag 0x40) has the register as its offset.

// 0x526D50: Thumb: the store of reg into the node's spill location
static PCode* thumb_spill_store(short reg, IGNode* node) {
    SInt32 offset = (node->flags & 0x10) ? 4 : 0;
    Object* obj = node->object;

    if (obj->u.var.info->flags & 0x40) {
        return makepcode(PC_T_MOV_3, obj->u.var.offset, reg);
    }
    if (uses_frame_pointer) {
        return makepcode(PC_T_STR, reg, frame_pointer, obj, offset);
    }
    return makepcode(PC_T_STR_4, reg, obj, offset);
}

// 0x526DE0: the load of reg from the node's spill location
static PCode* spill_load(PCode* pcode, short reg, IGNode* node) {
    SInt32 offset = (node->flags & 0x10) ? 4 : 0;
    Object* obj = node->object;

    if (copts.thumb) {
        if (obj->u.var.info->flags & 0x40) {
            return makepcode(PC_T_MOV_3, reg, obj->u.var.offset);
        }
        if (uses_frame_pointer) {
            return makepcode(PC_T_LDR_4, reg, frame_pointer, obj, offset);
        }
        return makepcode(PC_T_LDR_9, reg, obj, offset);
    }
    return makepcode(PC_LDR, reg, 12, frame_pointer, obj, offset);
}

// 0x526E90: the store of reg into the node's spill location; in ARM code it takes pcode's
// condition
static PCode* spill_store(PCode* pcode, short reg, IGNode* node) {
    SInt32 offset = (node->flags & 0x10) ? 4 : 0;
    PCode* store;

    if (copts.thumb) {
        return thumb_spill_store(reg, node);
    }
    store = makepcode(PC_STR, reg, 12, frame_pointer, node->object, offset);
    if (pcode->cond != COND_AL) {
        store->cond = pcode->cond;
        store->flags |= 0x400;
        store->flags &= ~0x4010;
    }
    return store;
}

// 0x526F10: a reload before pcode
static void insert_reload(PCode* pcode, short reg, IGNode* node) {
    insertpcodebefore(pcode, spill_load(pcode, reg, node));
}

// 0x526F40: a store before or after pcode
static void insert_store(PCode* pcode, Boolean before, short reg, IGNode* node) {
    PCode* store = spill_store(pcode, reg, node);
    if (before) {
        insertpcodebefore(pcode, store);
    } else {
        insertpcodeafter(pcode, store);
    }
}

// 0x526F80: the type of a spill slot
static Type* spill_slot_type(IGNode* node) {
    return TYPE(&stunsignedlong);
}

// 0x592710..0x592800: xSpill.c's own copies of the sparse set (InterferenceGraph.c's sparseset_*)
static void spillset_init(SparseSet* set, UInt32 size) {
    set->size = size;
    set->count = 0;
    set->dense = oalloc(size * sizeof(UInt32));
    set->sparse = oalloc(size * sizeof(UInt32));
}

static void spillset_clear(SparseSet* set) {
    set->count = 0;
}

static int spillset_member(SparseSet* set, UInt32 x) {
    UInt32 i = set->sparse[x];
    return i < set->count && set->dense[i] == x;
}

static void spillset_add(SparseSet* set, UInt32 x) {
    UInt32 i = set->sparse[x];
    UInt32 n = set->count;

    if (i < n && set->dense[i] == x) {
        return;
    }
    set->sparse[x] = n;
    set->dense[n] = x;
    set->count = n + 1;
}

static void spillset_remove(SparseSet* set, UInt32 x) {
    UInt32 i = set->sparse[x];
    UInt32 n = set->count;
    UInt32 last;

    if (i < n && set->dense[i] == x) {
        last = set->dense[--n];
        set->count = n;
        set->dense[i] = last;
        set->sparse[last] = i;
    }
}

// 0x592810: the registers used in one block only, and there their first definition (effect 0x100)
// and last use (effect 0x200)
static void mark_local_registers(void) {
    RegClass rclass;
    SInt32 i;
    IGNode* node;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* arg;
    SInt32 n;

    rclass = coloring_class;
    for (i = 0; i < used_virtual_registers[rclass]; i++) {
        node = &interferencegraph[i];
        node->flags |= 0x100;
        IG_BLOCK(node) = NULL;
        IG_DEFARG(node) = NULL;
        IG_USEARG(node) = NULL;
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (n = pcode->argCount, arg = pcode->args; n--; arg++) {
                if (arg->kind == 0 && arg->arg == coloring_class) {
                    node = &interferencegraph[arg->data.reg.reg];
                    if (!IG_BLOCK(node)) {
                        IG_BLOCK(node) = block;
                    } else if (IG_BLOCK(node) != block) {
                        node->flags &= ~0x100;
                    }
                    if ((arg->data.reg.effect & 2) && !IG_DEFARG(node)) {
                        IG_DEFARG(node) = arg;
                    }
                    if (arg->data.reg.effect & 1) {
                        IG_USEARG(node) = arg;
                    }
                }
            }
        }
    }
    for (i = 0; i < used_virtual_registers[rclass]; i++) {
        node = &interferencegraph[i];
        if (node->flags & 0x100) {
            if (IG_DEFARG(node)) {
                IG_DEFARG(node)->data.reg.effect |= 0x100;
            }
            if (IG_USEARG(node)) {
                IG_USEARG(node)->data.reg.effect |= 0x200;
            }
        }
    }
}

// 0x592950: the spill cost of every virtual register of the class being colored
void estimatespillcosts(void) {
    SparseSet live;
    SparseSet local;
    SInt32 n;
    SInt32 i;
    IGNode* node;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* arg;
    SInt32 count;
    SInt32 weight;
    SInt32 r;
    UInt32 j;

    n = used_virtual_registers[coloring_class];
    spillset_init(&live, n);
    spillset_init(&local, n);
    for (i = 0; i < n; i++) {
        node = &interferencegraph[i];
        IG_USES(node) = 0;
        IG_DEFS(node) = 0;
        IG_COPIES(node) = 0;
        node->flags &= ~0x480;
    }
    mark_local_registers();
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        weight = copts.optimizesize ? 1 : block->loopWeight;
        spillset_clear(&local);
        spillset_clear(&live);
        for (pcode = block->lastPCode; pcode; pcode = pcode->prevPCode) {
            if ((pcode->flags & fIsMove) && pcode->args[1].arg == coloring_class) {
                IG_COPIES(&interferencegraph[pcode->args[1].data.reg.reg])++;
                IG_COPIES(&interferencegraph[pcode->args[0].data.reg.reg])++;
            }
            for (count = pcode->argCount, arg = pcode->args; count--; arg++) {
                if (arg->kind == 0 && arg->arg == coloring_class && (arg->data.reg.effect & 2)) {
                    r = arg->data.reg.reg;
                    node = &interferencegraph[r];
#if ARM_SINCE(131) // b114 and b126 (0x5920A0) do not mark a conditional instruction's registers
                    if ((pcode->flags & PCODE_FLAGS2(fHasCond)) && pcode->cond != COND_AL) {
                        node->flags |= 0x400;
                    }
#endif
                    if (arg->data.reg.effect & 0x10) {
                        node->flags |= 0x400;
                    }
                    if (arg->data.reg.effect & 0x40) {
                        node->flags |= 0x80;
                    }
                    if (spillset_member(&live, r)) {
                        spillset_remove(&live, r);
                    }
                    if ((arg->data.reg.effect & 0x100) && spillset_member(&local, r)) {
                        node->flags |= 0x80;
                        spillset_remove(&local, r);
                    }
                    IG_DEFS(node) += weight;
                }
            }
            for (count = pcode->argCount, arg = pcode->args; count--; arg++) {
                if (arg->kind == 0 && arg->arg == coloring_class && (arg->data.reg.effect & 4)) {
                    for (j = 0; j < live.count; j++) {
                        IG_USES(&interferencegraph[live.dense[j]]) += weight;
                    }
                    spillset_clear(&live);
                    spillset_clear(&local);
                }
            }
            for (count = pcode->argCount, arg = pcode->args; count--; arg++) {
                if (arg->kind == 0 && arg->arg == coloring_class && (arg->data.reg.effect & 1)) {
                    r = arg->data.reg.reg;
                    node = &interferencegraph[r];
#if ARM_SINCE(131) // b114 and b126 (0x5920A0) do not mark a conditional instruction's registers
                    if ((pcode->flags & PCODE_FLAGS2(fHasCond)) && pcode->cond != COND_AL) {
                        node->flags |= 0x400;
                    }
#endif
                    if (arg->data.reg.effect & 0x10) {
                        node->flags |= 0x400;
                    }
                    if (arg->data.reg.effect & 0x40) {
                        node->flags |= 0x80;
                    }
                    if (arg->data.reg.effect & 0x200) {
                        spillset_add(&local, r);
                    }
                    spillset_add(&live, r);
                }
            }
        }
        for (j = 0; j < live.count; j++) {
            IG_USES(&interferencegraph[live.dense[j]]) += weight;
        }
    }
    for (i = 0; i < n; i++) {
        node = &interferencegraph[i];
        if (node->def) {
            node->cost = IG_USES(node) - IG_DEFS(node);
        } else if (node->flags & 0x8000) {
            node->cost = IG_USES(node) * 2 - 1;
        } else {
            node->cost = IG_USES(node) * 2 + IG_DEFS(node);
        }
        node->cost -= IG_COPIES(node);
    }
}

// 0x592F00
static Object* makespilltemporary(Type* type) {
    Object* obj;

    obj = lalloc(sizeof(Object));
    memclrw(obj, sizeof(Object));
    obj->otype = OT_OBJECT;
    obj->name = CParser_GetUniqueName();
    obj->type = type;
    obj->datatype = DLOCAL;
    obj->u.var.info = CodeGen_GetNewVarInfo();
    return obj;
}

// 0x592F40: a copy of the register's only definition, into reg
static PCode* rematerialize_spilled_register(short reg, IGNode* node) {
    PCode* pcode;

    pcode = copypcode(node->def);
    if (pcode->args[0].kind != 0) {
        CError_Internal("xSpill.c", 320);
    }
    pcode->args[0].data.reg.reg = reg;
    return pcode;
}

// 0x592F80: a call's implicit operands lose the spilled registers
static void spillcall(PCode* pcode) {
    SInt32 n;
    SInt32 i;
    PCodeArg* src;
    PCodeArg* dst;

    n = pcode->argCount;
    i = func_00461F50() + 2;
    dst = src = &pcode->args[i];
    for (; i < n; i++, src++) {
        if (src->kind == 0 &&
            src->arg == coloring_class &&
            (interferencegraph[src->data.reg.reg].flags & 1)) {
            pcode->argCount--;
        } else {
            *dst++ = *src;
        }
    }
}

// 0x593020: a home for every spilled register: none when it is rematerialized, else a stack slot
// (a register pair's halves share one) or, in Thumb, r12 or lr
static void assign_spill_locations(void) {
    UInt32 n;
    UInt32 i;
    IGNode* node;
    Object* obj;
    Type* type;
    Type* slot;

    n = used_virtual_registers[coloring_class];
    find_high_register_spills();
    for (i = n_real_registers[coloring_class]; i < n; i++) {
        node = &interferencegraph[i];
        if (!(node->flags & 1)) {
            continue;
        }
        if (node->def) {
            if (node->object) {
                node->object->u.var.info->used = 0;
            }
        } else if (node->flags & 0x20) {
            if (!b137_func_004F9680(node->object)) {
                assign_spill_location(node->object);
            }
            interferencegraph[i + 1].flags |= 1;
        } else if (node->flags & 0x10) {
            if (!(interferencegraph[i - 1].flags & 1)) {
                interferencegraph[i - 1].flags |= 1;
                if (!b137_func_004F9680(node->object)) {
                    assign_spill_location(node->object);
                }
            }
        } else if (node->object) {
            if (!b137_func_004F9680(node->object)) {
                obj = node->object;
                if (obj->u.var.info->flags & 0x10) {
                    type = obj->type;
                    slot = spill_slot_type(node);
                    if (type->size < slot->size) {
                        obj->type = slot;
                        assign_spill_location(obj);
                        obj->type = type;
                        obj->u.var.info->flags |= 8;
                        continue;
                    }
                }
                assign_spill_location(obj);
            }
        } else {
            node->object = makespilltemporary(spill_slot_type(node));
            assign_spill_location(node->object);
        }
    }
}

// 0x5931B0: the reloads (or rematerializations) waiting in set, before their uses
static void insert_reloads(SparseSet* set, PCode** uses, short* temps, PCodeBlock* block) {
    UInt32 r;
    UInt32 i;
    IGNode* node;

    for (i = 0; i < set->count; i++) {
        r = set->dense[i];
        node = &interferencegraph[r];
        if (node->def) {
            insertpcodebefore(uses[r], rematerialize_spilled_register(temps[r], node));
        } else {
            insert_reload(uses[r], temps[r], node);
            spillstats.loads++;
            spillstats.loadweight += block->loopWeight * 2;
        }
        temps[r] = 0;
        uses[r] = NULL;
    }
    spillset_clear(set);
}

// 0x593260: the spill code of the registers the coloring could not color
void insertspillcode(void) {
    Boolean reload;
    SInt32 n;
    SparseSet pending;
    PCode** uses;
    short* temps;
    SInt32 i;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* arg;
    SInt32 count;
    SInt32 r;
    IGNode* node;

    reload = 0;
    n = used_virtual_registers[coloring_class];
    assign_spill_locations();
    spillset_init(&pending, n);
    uses = oalloc(n * sizeof(PCode*));
    for (i = 0; i < n; i++) {
        uses[i] = NULL;
    }
    temps = oalloc(n * sizeof(short));
    for (i = 0; i < n; i++) {
        temps[i] = 0;
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        spillset_clear(&pending);
        for (pcode = block->lastPCode; pcode; pcode = pcode->prevPCode) {
            if (pcode->flags & fIsCall) {
                spillcall(pcode);
            }
            for (count = pcode->argCount, arg = pcode->args; count--; arg++) {
                if (arg->kind == 0 &&
                    arg->arg == coloring_class &&
                    (arg->data.reg.effect & 2) &&
                    (interferencegraph[arg->data.reg.reg].flags & 1)) {
                    r = arg->data.reg.reg;
                    node = &interferencegraph[r];
                    if (node->def || (pcode->flags & 0x8000)) {
                        deletepcode(pcode);
                        continue;
                    }
                    if (spillset_member(&pending, r) && pcode->cond == COND_AL) {
                        spillset_remove(&pending, r);
                    }
                    if (!temps[r]) {
                        temps[r] = used_virtual_registers[coloring_class]++;
                    }
                    insert_store(pcode, 0, temps[r], node);
                    spillstats.stores++;
                    spillstats.storeweight += block->loopWeight;
                    if (!(arg->data.reg.effect & 1)) {
                        arg->data.reg.reg = temps[r];
                        arg->data.reg.effect |= 0x40;
                        if (pcode->cond == COND_AL) {
                            temps[r] = 0;
                            uses[r] = NULL;
                        }
                    }
                }
            }
            for (count = pcode->argCount, arg = pcode->args; count--; arg++) {
                if (arg->kind == 0 && arg->arg == coloring_class && (arg->data.reg.effect & 4)) {
                    reload = 1;
                }
            }
            for (count = pcode->argCount, arg = pcode->args; count--; arg++) {
                if (arg->kind == 0 &&
                    arg->arg == coloring_class &&
                    (arg->data.reg.effect & 1) &&
                    (interferencegraph[arg->data.reg.reg].flags & 1) &&
                    !temps[arg->data.reg.reg]) {
                    reload = 1;
                }
            }
            if (reload) {
                insert_reloads(&pending, uses, temps, block);
            }
            for (count = pcode->argCount, arg = pcode->args; count--; arg++) {
                if (arg->kind == 0 &&
                    arg->arg == coloring_class &&
                    (arg->data.reg.effect & 1) &&
                    (interferencegraph[arg->data.reg.reg].flags & 1)) {
                    r = arg->data.reg.reg;
                    if (!temps[r]) {
                        temps[r] = used_virtual_registers[coloring_class]++;
                    }
                    arg->data.reg.reg = temps[r];
                    uses[r] = pcode;
                    spillset_add(&pending, r);
                    arg->data.reg.effect |= 0x40;
                }
            }
        }
        insert_reloads(&pending, uses, temps, block);
    }
}
