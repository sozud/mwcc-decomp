#include "compiler/mwcc_core.h"
// mwccpsp 3.0.1 Scheduler.c (0x4B5210..0x4B63A0): list scheduling of each
// basic block, as in 2.4.7, with three 3.0.1 additions: an instruction class
// (DGNode.kind) that breaks ties instead of the opcode rank, extra
// serialization chains for the HI/LO-style special registers and for three
// instruction flags, and register pressure: while registers are still
// virtual, the pressure of every class is tracked as instructions issue,
// and when some class is full the instruction that frees the most is taken.
// The machine model (latencies, issue rules) is still the original code.
#include "compiler/common.h"
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"
#include "psp/BE.h"
#if OLD_IS(OLD_233)
#include "compiler/objects.h"
#include "compiler/types.h"
#endif
#include "psp/Liveness.h"
#include "compiler/Registers.h"
#if MWCC_OLD || (MWCCPS2 && MWCCPSP_NATIVE)
#include <stdio.h>
#include <stdlib.h>
#include "compiler/InlineAsmMIPS.h"
#endif

#if MWCC_OLD || (MWCCPS2 && MWCCPSP_NATIVE)
#pragma pack(push, 2)
typedef struct DumpAlias {
    void* next;
    void* hashNext;
    void* children;
    void* parents;
    void* object;
    SInt32 offset;
    SInt32 size;
    int valuenumber;
    void* valuepcode;
    UInt32* membervec;
    int index;
    unsigned char type; // AliasType is one byte here (short enums)
} DumpAlias;
#pragma pack(pop)

#endif
typedef struct DGNode {
    struct DGNode* next;
    struct DGNode* prev;
    struct DGSuccessor* successors;
    MPCode* instr;
    UInt16 latency; // +0x10
    UInt16 kind; // +0x12: func_004B5EA0
    UInt16 earliest; // +0x14
    UInt16 latest; // +0x16
    UInt16 height; // +0x18
    short predCount; // +0x1A
} DGNode; // 0x1C

typedef struct DGSuccessor {
    struct DGSuccessor* next;
    DGNode* node;
    UInt16 latency;
} DGSuccessor; // 0xC

typedef struct DGNodeList {
    struct DGNodeList* next;
    DGNode* node;
#if OLD_IS(OLD_233)
    void* obj; // +0x8: a memory instruction's object (2.3.3's MPCode +0x10)
#endif
} DGNodeList;

typedef struct MachineInfo {
    int issue_width; // +0x00
    int renames_registers; // +0x04
    int (*latency)(MPCode* instr); // +0x08
    void (*initialize)(void); // +0x0C
    int (*can_issue)(MPCode* instr); // +0x10
    void (*issue)(MPCode* instr); // +0x14
    void (*advance_clock)(void); // +0x18
    void (*dependence)(MPCode* a, MPCode* b); // +0x1C: told of each new edge (may be NULL)
} MachineInfo;

extern SInt32 data_00625A98[7]; // next virtual register of each class
extern SInt32 data_00624744[7]; // first virtual register of the class (after the physical ones)
extern UInt8 data_0060FEE8[7][BE_MAX_CLASS_REGS]; // physical register use (2: dedicated)
extern MPCodeBlock* data_00624FD0; // pcbasicblocks
extern SInt32 func_00462160(char rclass); // registers available in the class
extern void gather_alias_info(void);
extern Boolean may_alias(MPCode* a, MPCode* b);

#if MWCC_OLD_LATE
// b52 (0x59D190..0x59D24E): MI between refcount and criticalpath, packed to 2
// bytes (Pro 6 lays statics out with the packing in force at the end of the file)
#else
static MachineInfo* MI;
#endif
static DGNode* head;
static DGNodeList** register_uses[7];
static DGNodeList** register_defs[7];
static DGNodeList** special_uses; // 32 special registers (kind 1 operands)
static DGNodeList** special_defs;
static DGNodeList* memory_uses;
static DGNodeList* memory_defs;
static DGNodeList* chain200; // instructions flagged 0x200, 0x400, 0x800 are kept in order
static DGNodeList* chain400;
static DGNodeList* chain800;
static DGNodeList* side_effects;
static DGNodeList* volatile_refs;
static DGNode* defaultsuccessor;
static UInt16 criticalpath;
#if MWCC_OLD_LATE
static MachineInfo* MI;
#else
static SInt32* refcount[7]; // uses left of each register in the block
static SInt32 avail[7]; // registers available per class
#endif
static SInt32 live[7]; // registers live per class
#if MWCC_OLD_LATE
static SInt32 avail[7]; // registers available per class
static SInt32* refcount[7]; // uses left of each register in the block (b52 0x59D190: func_004B60F0)
#endif

#define DEDICATED(rclass, reg) \
    ((reg) < data_00624744[(rclass)] && data_0060FEE8[(rclass)][(reg)] == 2)
#define BITSET(set, i) (SHR32((set)[(i) >> 5], (i)) & 1)

static void addsuccessor(DGNode* a, DGNode* b, Boolean hasLatency);
static void findsuccessors(DGNode* node);
static DGNode* selectinstruction(DGNode* nodes, UInt16 counter);
static void initresources(void);
static UInt16 func_004B5EA0(MPCode* instr);
static int func_004B5F30(MPCode* instr);
static void func_004B60F0(MPCode* instr);
static void func_004B61E0(MPCodeBlock* block);
static void scheduleblock(MPCodeBlock* block);
#if OLD_IS(OLD_233)
static Object* b233_memobject(MPCode* instr);
#endif

void func_004B5210(void) {
    MPCodeBlock* block;

#if MWCC_OLD
    if (getenv("MWCCPS2_SCHEDDUMP")) {
        fprintf(stderr, "SCHED\n");
    }
#endif
    gather_alias_info();
    func_004C34A0();
    for (block = data_00624FD0; block; block = block->next) {
#if MWCC_OLD
        // b69 (0x4AE360) skips only blocks flagged 2 or 8
        if (block->pcodecount >= 2 && !(block->flags2E & 2) && !(block->flags2E & 8)) {
#else
        if (block->pcodecount >= 2 && !(block->flags2E & 0x11B)) {
#endif
            scheduleblock(block);
            block->flags2E |= 8;
        }
    }
    freeoheap();
}

void func_004B5250(MachineInfo* mi) {
    MI = mi;
}

#if MWCCPS2 && MWCCPSP_NATIVE
// MWCCPS2_SCHEDDUMP: each block's dependence graph and the order instructions are taken in
static int sched_dump(void) {
    static int on = -1;
    if (on < 0) {
        on = getenv("MWCCPS2_SCHEDDUMP") != NULL;
    }
    return on;
}
#endif

static void scheduleblock(MPCodeBlock* block) {
    UInt16 counter;
    UInt16 i;
    DGNode* node;
    DGNode* n;
    DGSuccessor* succ;
    MPCode* instr;

    MI->initialize();
#if MWCC_OLD_EARLY
    {
        static int opdumped;
        if (!opdumped && getenv("MWCCPS2_OPDUMP")) {
            // the opcode table's scheduling fields and the model's latency of
            // each opcode (compare b69's table at 0x56E958)
            MPCode* fake = calloc(1, sizeof(MPCode) + 16 * sizeof(MOperand));
            int op;
            opdumped = 1;
            for (op = 0; op < 0x5C5; op++) {
                fake->op = op;
                fake->flags = 0;
                fprintf(
                    stderr,
                    "OP %03x f%08x g%08x u%08x lat%d\n",
                    op,
                    (unsigned)data_006115F8[op].flags,
                    (unsigned)data_006115F8[op].flags2,
                    (unsigned)data_006115F8[op].unk28,
                    MI->latency(fake)
                );
            }
            free(fake);
        }
    }
#endif
    initresources();
    func_004B61E0(block);
    defaultsuccessor = NULL;
    head = NULL;

    for (instr = block->last; instr; instr = instr->prev) {
        node = oalloc(sizeof(DGNode));
        node->next = NULL;
        node->prev = NULL;
        node->successors = NULL;
        node->instr = instr;
        node->latency = node->height = MI->latency(instr);
        node->kind = func_004B5EA0(instr);
        node->earliest = 0;
        node->latest = 0;
        node->predCount = 0;
#if MWCCPSP_NATIVE && OLD_IS(OLD_233)
        if (getenv("MWCCPS2_SCHEDCMP")) {
            // as /work/b233tmp/me3/sched.gdb prints 2.3.3's (0x4A7C60)
            extern const UInt16 op233_of[];
            Object* o = b233_memobject(instr);
            if (instr == block->last) {
                fprintf(stderr, "BLOCK\n");
            }
            fprintf(
                stderr,
                "op %x f %x obj %s\n",
                op233_of[instr->op],
                (unsigned)(instr->flags & ~0x2000000),
                (instr->flags & 0x60006) && o && o->name ? o->name->name : "0"
            );
        }
#endif
        findsuccessors(node);
        if (instr->flags & 1) {
            defaultsuccessor = node;
        }
        if (head) {
            head->prev = node;
        }
        node->next = head;
        head = node;
    }

    for (n = head; n; n = n->next) {
        n->latest = criticalpath - n->height;
    }
#if MWCC_OLD_EARLY || (MWCCPS2 && MWCCPSP_NATIVE)
    if (getenv("MWCCPS2_SCHEDDUMP")) {
#endif

#if MWCC_OLD_EARLY || (MWCCPS2 && MWCCPSP_NATIVE)
        // hybrid's at b69 0x4AE2A0)
        int cnt = 0;
        int k;
        DGNode* m;
        for (n = head; n; n = n->next) {
            cnt++;
        }
        fprintf(stderr, "BLOCK %d\n", cnt);
#if MWCCPS2 && MWCCPSP_NATIVE
        fprintf(stderr, " pressure%d", (int)coloring);
        for (k = 0; k < 7; k++) {
            fprintf(stderr, " c%d:%d/%d", k, (int)live[k], (int)avail[k]);
        }
        fprintf(stderr, "\n");
#endif
        for (n = head, k = 0; n; n = n->next, k++) {
            fprintf(
                stderr,
                " %d op%03x f%08x lat%d k%d h%d L%d p%d |",
                k,
                n->instr->op,
                (unsigned)(n->instr->flags & 0x3fffffff & ~0x2000000),
                n->latency,
                n->kind,
                n->height,
                n->latest,
                n->predCount
            );
            {
                int q;
                for (q = 0; q < n->instr->argcount; q++) {
                    MOperand* o = &n->instr->args[q];
                    if (o->kind <= 1) {
                        fprintf(
                            stderr,
                            " %c%d:%d/%x",
                            o->kind ? 's' : 'r',
                            o->rclass,
                            o->reg,
                            o->flags & 3
                        );
                    }
                }
            }
            if (n->instr->flags & 0x60006) {
                DumpAlias* al = (DumpAlias*)n->instr->alias;
#if OLD_IS(OLD_233)
                if (n->instr->argcount > 1) {
                    Object* o =
                        n->instr->args[1].kind == 4 ? (Object*)MOP_OBJ(n->instr->args[1]) : NULL;
                    fprintf(
                        stderr,
                        " K%d:%s",
                        n->instr->args[1].kind,
                        o && o->name ? o->name->name : "-"
                    );
                }
#endif
                if (al) {
#if OLD_IS(OLD_233)
                    Object* ao = (Object*)al->object;
                    fprintf(stderr, " ao:%s", ao && ao->name ? ao->name->name : "-");
#endif
                    fprintf(
                        stderr,
                        " A%d/%d/%d/%d",
                        (int)al->type,
                        (int)al->offset,
                        (int)al->size,
                        (int)al->index
                    );
                } else {
                    fprintf(stderr, " A-");
                }
            }
            for (succ = n->successors; succ; succ = succ->next) {
                int j = 0;
                for (m = head; m && m != succ->node; m = m->next) {
                    j++;
                }
                fprintf(stderr, " %d:%d", m ? j : -1, succ->latency);
            }
            fprintf(stderr, "\n");
        }
    }

#endif
    block->first = block->last = NULL;
    block->pcodecount = 0;

    counter = 0;
    while (head) {
        for (i = 0; i < MI->issue_width; i++) {
            if (!head) {
                break;
            }
            node = selectinstruction(head, counter);
#if MWCCPS2 && MWCCPSP_NATIVE
            if (node && sched_dump()) {
                fprintf(
                    stderr,
                    "AP %x %x %x\n",
                    node->instr->op,
                    node->instr->argcount > 0 ? node->instr->args[0].reg : 0,
                    node->instr->argcount > 1 ? node->instr->args[1].reg : 0
                );
                for (n = head; n; n = n->next) {
                    fprintf(stderr, "  prio op%03x %d\n", n->instr->op, func_004B5F30(n->instr));
                }
            }
#endif
            if (!node) {
                break;
            }
            instr = node->instr;
            if (node->successors) {
                for (succ = node->successors; succ; succ = succ->next) {
                    succ->node->predCount--;
                    if (succ->node->earliest < counter + succ->latency) {
                        succ->node->earliest = counter + succ->latency;
                    }
                }
            }
            appendpcode(block, instr);
            MI->issue(instr);
            func_004B60F0(instr);
            if (node->prev) {
                node->prev->next = node->next;
            } else {
                head = node->next;
            }
            if (node->next) {
                node->next->prev = node->prev;
            }
        }
        MI->advance_clock();
        counter++;
    }
}

// is some register class full?
static inline Boolean overpressure(void) {
    RegClass301 rclass;

    for (rclass = 0; rclass < RC301_MAX; rclass++) {
        if (live[rclass] >= avail[rclass]) {
            return TRUE;
        }
    }
    return FALSE;
}

static inline int uncovers(DGNode* node) {
    DGSuccessor* succ;
    int count;

    count = 0;
    for (succ = node->successors; succ; succ = succ->next) {
        if (succ->node->predCount == 1) {
            count++;
        }
    }
    return count;
}

static DGNode* selectinstruction(DGNode* nodes, UInt16 counter) {
    DGNode* node;
    DGNode* candidate;
    int nodeUncovers;
    int candidateUncovers;
    int best;

    node = nodes;
    while (node) {
        if (node->predCount == 0 && node->earliest <= counter && MI->can_issue(node->instr)) {
            break;
        }
        node = node->next;
    }

    if (!node) {
        return NULL;
    }

    if (coloring && overpressure()) {
        // the instruction that frees the most registers
        best = func_004B5F30(node->instr);
        for (candidate = node->next; candidate; candidate = candidate->next) {
#if MWCC_OLD
            if (candidate->predCount == 0 &&
                candidate->earliest <= counter &&
                MI->can_issue(candidate->instr) &&
#else
            if (candidate->predCount == 0 &&
                candidate->earliest <= counter &&
                MI->can_issue(candidate->instr) &&
#endif
                func_004B5F30(candidate->instr) < best) {
                best = func_004B5F30(candidate->instr);
                node = candidate;
            }
        }
        return node;
    }

    for (candidate = node->next; candidate; candidate = candidate->next) {
#if MWCC_OLD
        if (candidate->predCount == 0 &&
            candidate->earliest <= counter &&
            MI->can_issue(candidate->instr) &&
#else
        if (candidate->predCount == 0 &&
            candidate->earliest <= counter &&
            MI->can_issue(candidate->instr) &&
#endif
            (node->latest > counter || candidate->latest <= counter)) {
            if (node->latest > counter && candidate->latest <= counter) {
                node = candidate;
                continue;
            }

            candidateUncovers = uncovers(candidate);
            nodeUncovers = uncovers(node);
            if (nodeUncovers > candidateUncovers) {
                continue;
            }
            if (nodeUncovers < candidateUncovers) {
                node = candidate;
                continue;
            }

            if (node->height > candidate->height) {
                continue;
            }
            if (node->height < candidate->height) {
                node = candidate;
                continue;
            }

            if (coloring) {
                if (node->kind < candidate->kind) {
                    continue;
                }
                if (node->kind > candidate->kind) {
                    node = candidate;
                }
            }
        }
    }

    return node;
}

static inline void addtolist(DGNodeList** list, DGNode* node) {
    DGNodeList* entry = oalloc(sizeof(DGNodeList));
    entry->node = node;
#if OLD_IS(OLD_233)
    entry->obj = NULL;
#endif
    entry->next = *list;
    *list = entry;
}

#if OLD_IS(OLD_233)
// 2.3.3's memory dependences (0x4A7F30, 0x4A8020): no alias analysis, only
// the instruction's object. Two plain accesses conflict when they name the
// same object (or neither names one); an access through a pointer (flag
// 0x20) conflicts with every access to no object or to an object that may
// be aliased (0x432F50)
// 2.3.3's MPCode +0x10: the object of the memory operand the instruction
// was made from (the 3.0.1 alias analysis may have widened our alias to a
// set without one: rgb[i] = ...)
static Object* b233_memobject(MPCode* instr) {
    if (instr->argcount > 1 && instr->args[1].kind == 4) {
        return (Object*)MOP_OBJ(instr->args[1]);
    }
    return NULL;
}

// 0x432F50
static Boolean b233_mayalias(Object* obj) {
    Type* type;
    VarInfo* info;

    if (!obj || (obj->datatype != DDATA && obj->datatype != DLOCAL)) {
        return FALSE;
    }
    // +0x24: a local's VarInfo (a data object's first value word, 0 here)
    info = obj->datatype == DLOCAL ? obj->u.var.info : NULL;
#if MWCCPSP_NATIVE
    {
        // Classification aid (native only): 2.3.3 (0x432F6E..0x432F80) reads
        // +0x24 of a data object too; for a pooled float constant that is
        // its Float pointer, and the byte it tests (+0x22) lies past the
        // 8-byte Float, in whatever was allocated next (heap residue).
        // MWCCPS2_B233_FLOATRES names a file of "constant byte" lines
        // recorded from the original; a listed constant takes that byte.
        extern int b233_floatres(Object * obj);
        int b = b233_floatres(obj);
        if (b == 0) {
            goto typetest;
        }
        if (b > 0) {
            return TRUE;
        }
    }
#endif
    if (!info || info->noregister) {
        return TRUE;
    }
#if MWCCPSP_NATIVE
typetest:
#endif
    if (!(type = obj->type)) {
        return FALSE;
    }
    return type->type == TYPEARRAY ||
        type->type == TYPESTRUCT ||
        type->type == TYPECLASS ||
        (type->type == TYPEMEMBERPOINTER && type->size == 12);
}

static inline void addtolist_obj(DGNodeList** list, DGNode* node, void* obj) {
    DGNodeList* entry = oalloc(sizeof(DGNodeList));
    entry->node = node;
    entry->obj = obj;
    entry->next = *list;
    *list = entry;
}

static void b233_serializememory(DGNode* node) {
    MPCode* instr = node->instr;
    DGNodeList* list;
    Object* obj;

    if (instr->flags & 0x20) {
        // 0x4A8020
        if (instr->flags & 0x40004) {
            for (list = memory_uses; list; list = list->next) {
                if (!list->obj || b233_mayalias(list->obj)) {
                    addsuccessor(node, list->node, TRUE);
                }
            }
            for (list = memory_defs; list; list = list->next) {
                if (!list->obj || b233_mayalias(list->obj)) {
                    addsuccessor(node, list->node, TRUE);
                }
            }
            addtolist_obj(&memory_defs, node, NULL);
            if (instr->flags & 0x40000) {
                addtolist_obj(&memory_uses, node, NULL);
            }
        } else {
            for (list = memory_defs; list; list = list->next) {
                if (!list->obj || b233_mayalias(list->obj)) {
                    addsuccessor(node, list->node, TRUE);
                }
            }
            addtolist_obj(&memory_uses, node, NULL);
        }
        return;
    }

    // 0x4A7F30
    obj = b233_memobject(instr);
    if (instr->flags & 0x40004) {
        for (list = memory_uses; list; list = list->next) {
            if (list->obj == obj || (!list->obj && b233_mayalias(obj))) {
                addsuccessor(node, list->node, TRUE);
            }
        }
        for (list = memory_defs; list; list = list->next) {
            if (list->obj == obj || (!list->obj && b233_mayalias(obj))) {
                addsuccessor(node, list->node, TRUE);
            }
        }
        addtolist_obj(&memory_defs, node, obj);
        if (instr->flags & 0x40000) {
            addtolist_obj(&memory_uses, node, obj);
        }
    } else {
        for (list = memory_defs; list; list = list->next) {
            if (list->obj == obj || (!list->obj && b233_mayalias(obj))) {
                addsuccessor(node, list->node, TRUE);
            }
        }
        addtolist_obj(&memory_uses, node, obj);
    }
}
#endif

static inline void serializelist(DGNode* node, DGNodeList* list) {
    while (list) {
        if (list->node != node) {
            addsuccessor(node, list->node, FALSE);
        }
        list = list->next;
    }
}

static void serialize_store(DGNode* node);
#if MWCC_OLD
static void serializeregister(
    int special, DGNode* node, DGNodeList** defs, DGNodeList** uses, int isWrite
);
#else
static void serializeregister(
    int special, DGNode* node, DGNodeList** defs, DGNodeList** uses, int isWrite
);
#endif

static void findsuccessors(DGNode* node) {
    MPCode* instr;
    MOperand* op;
    int i;
    DGNodeList* list;
    DGNode* n;

    instr = node->instr;
#if OLD_IS(OLD_233)
    // 2.3.3 (0x4A8100): one pass over the operands, uses and definitions alike
    for (i = 0, op = instr->args; i < instr->argcount; i++, op++) {
        switch (op->kind) {
            case 0:
                if (op->flags & 3) {
                    serializeregister(
                        0,
                        node,
                        &register_defs[op->rclass][op->reg],
                        &register_uses[op->rclass][op->reg],
                        op->flags & 2
                    );
                }
                break;
            case 1:
                serializeregister(
                    1, node, &special_defs[op->reg], &special_uses[op->reg], op->flags & 2
                );
                break;
            case 2:
            case 3:
            case 4:
            case 5:
            case 6:
            case 7:
                break;
            default:
                CError_FATAL(704);
        }
    }
    if (instr->flags & 0x60006) {
        b233_serializememory(node);
    }
    if (0) {
#endif
        for (i = 0, op = instr->args; i < instr->argcount; i++, op++) {
            switch (op->kind) {
                case 0:
                    if (op->flags & 2) {
                        serializeregister(
#if MWCC_OLD
                            0,
                            node,
                            &register_defs[op->rclass][op->reg],
                            &register_uses[op->rclass][op->reg],
#else
                        0,
                        node,
                        &register_defs[op->rclass][op->reg],
                        &register_uses[op->rclass][op->reg],
#endif
                            op->flags & 2
                        );
                    }
                    break;
                case 1:
#if MWCC_OLD
                    serializeregister(
                        1, node, &special_defs[op->reg], &special_uses[op->reg], op->flags & 2
                    );
#else
                serializeregister(
                    1, node, &special_defs[op->reg], &special_uses[op->reg], op->flags & 2
                );
#endif
                    break;
                case 2:
                case 3:
                case 4:
                case 5:
                case 6:
                case 7:
                    break;
                default:
                    CError_FATAL(771);
            }
        }
        for (i = 0, op = instr->args; i < instr->argcount; i++, op++) {
            switch (op->kind) {
                case 0:
                    if (op->flags & 1) {
                        serializeregister(
#if MWCC_OLD
                            0,
                            node,
                            &register_defs[op->rclass][op->reg],
                            &register_uses[op->rclass][op->reg],
#else
                        0,
                        node,
                        &register_defs[op->rclass][op->reg],
                        &register_uses[op->rclass][op->reg],
#endif
                            op->flags & 2
                        );
                    }
                    break;
                case 1:
#if MWCC_OLD
                    serializeregister(
                        1, node, &special_defs[op->reg], &special_uses[op->reg], op->flags & 2
                    );
#else
                serializeregister(
                    1, node, &special_defs[op->reg], &special_uses[op->reg], op->flags & 2
                );
#endif
                    break;
                case 2:
                case 3:
                case 4:
                case 5:
                case 6:
                case 7:
                    break;
                default:
                    CError_FATAL(794);
            }
        }

        if (instr->flags & 0x20002) {
            for (list = memory_defs; list; list = list->next) {
                if (may_alias(node->instr, list->node->instr)) {
                    addsuccessor(node, list->node, TRUE);
                }
            }
            addtolist(&memory_uses, node);
        } else if (instr->flags & 0x40004) {
            serialize_store(node);
        }
#if OLD_IS(OLD_233)
    }
#endif

    if (instr->flags & 0x80) {
        serializelist(node, volatile_refs);
        addtolist(&volatile_refs, node);
    }
    if (instr->flags & 0x200) {
        serializelist(node, chain800);
        addtolist(&chain200, node);
    }
    if (instr->flags & 0x400) {
        serializelist(node, chain200);
        addtolist(&chain400, node);
    }
    if (instr->flags & 0x800) {
        serializelist(node, chain400);
        addtolist(&chain800, node);
    }
    if (instr->flags & 0x100108) {
        for (n = head; n; n = n->next) {
            addsuccessor(node, n, FALSE);
        }
        addtolist(&side_effects, node);
    }
    if (side_effects) {
        serializelist(node, side_effects);
    }
    if (!node->successors && defaultsuccessor) {
        addsuccessor(node, defaultsuccessor, FALSE);
    }
    if (node->height > criticalpath) {
        criticalpath = node->height;
    }
}

static void serialize_store(DGNode* node) {
    DGNodeList* list;

    for (list = memory_uses; list; list = list->next) {
        if (may_alias(node->instr, list->node->instr)) {
            addsuccessor(node, list->node, TRUE);
        }
    }
    for (list = memory_defs; list; list = list->next) {
        if (may_alias(node->instr, list->node->instr)) {
            addsuccessor(node, list->node, TRUE);
        }
    }
    addtolist(&memory_defs, node);
    if (node->instr->flags & 0x40000) {
        addtolist(&memory_uses, node);
    }
}

#if MWCC_OLD
static void serializeregister(
    int special, DGNode* node, DGNodeList** defs, DGNodeList** uses, int isWrite
) {
#else
static void serializeregister(
    int special, DGNode* node, DGNodeList** defs, DGNodeList** uses, int isWrite
) {
#endif
    DGNodeList* list;

    if (isWrite) {
        for (list = *uses; list; list = list->next) {
            if (list->node != node) {
                addsuccessor(node, list->node, TRUE);
            }
        }
        for (list = *defs; list; list = list->next) {
            if (list->node != node) {
                addsuccessor(node, list->node, special || !MI->renames_registers);
            }
        }
#if OLD_IS(OLD_233)
        // 2.3.3 (0x4A7E50): the definition joins the list, which (like the
        // uses) is never cut back
        addtolist(defs, node);
#else
        if (*defs) {
            (*defs)->node = node;
        } else {
            addtolist(defs, node);
        }
        *uses = NULL;
#endif
    } else {
        for (list = *defs; list; list = list->next) {
            if (list->node != node) {
                addsuccessor(node, list->node, special || !MI->renames_registers);
            }
        }
        addtolist(uses, node);
    }
}

static void addsuccessor(DGNode* a, DGNode* b, Boolean hasLatency) {
    DGSuccessor* succ;

    if (MI->dependence) {
        MI->dependence(a->instr, b->instr);
    }
    for (succ = a->successors; succ; succ = succ->next) {
        if (succ->node == b) {
            return;
        }
    }
    succ = oalloc(sizeof(DGSuccessor));
    succ->node = b;
    succ->next = a->successors;
    a->successors = succ;
    succ->latency = hasLatency ? a->latency : 0;
    b->predCount++;
    if (b->height + succ->latency > a->height) {
        a->height = b->height + succ->latency;
    }
}

static void initresources(void) {
    RegClass301 rclass;
    int i;

    for (rclass = 0; rclass < 7; rclass++) {
        register_uses[rclass] = oalloc(sizeof(DGNodeList*) * data_00625A98[rclass]);
        register_defs[rclass] = oalloc(sizeof(DGNodeList*) * data_00625A98[rclass]);
        for (i = 0; i < data_00625A98[rclass]; i++) {
            register_uses[rclass][i] = register_defs[rclass][i] = NULL;
        }
    }
    special_uses = oalloc(sizeof(DGNodeList*) * 32);
    special_defs = oalloc(sizeof(DGNodeList*) * 32);
    for (i = 0; i < 32; i++) {
        special_uses[i] = special_defs[i] = NULL;
    }
    memory_uses = memory_defs = NULL;
    chain200 = chain400 = chain800 = NULL;
    side_effects = NULL;
    volatile_refs = NULL;
    criticalpath = 0;
}

// the instruction's class: 0 a move, 3 a load, 1 no register result, 4 a
// result from no registers, 2 the rest
static UInt16 func_004B5EA0(MPCode* instr) {
    MOperand* op;
    int n;
    int defs;
    int uses;

    if (instr->flags & 0x10) {
        return 0;
    }
    if (instr->flags & 2) {
        return 3;
    }
    defs = uses = 0;
    for (op = instr->args, n = instr->argcount; n--; op++) {
        if (op->kind == 0) {
            if (op->flags & 2) {
                defs++;
            }
            if (op->flags & 1) {
                uses++;
            }
        }
    }
    if (!defs) {
        return 1;
    }
    if (!uses) {
        return 4;
    }
    return 2;
}

// how much issuing the instruction would raise the register pressure
// (lower is better)
static int func_004B5F30(MPCode* instr) {
    MOperand* op;
    UInt32 n;
    int count;
    int prio;
    SInt32 d;

#if OLD_IS(OLD_233)
    // 2.3.3 (0x4A7880): one point per register freed or made live, no
    // register-pressure weighting
    prio = 0;
    for (op = instr->args, n = instr->argcount; n--; op++) {
        if (op->kind == 0 && (op->flags & 1)) {
            refcount[op->rclass][op->reg]--;
        }
    }
    count = instr->argcount;
    for (op = instr->args, n = count; n--; op++) {
        if (op->kind == 0 &&
            (op->flags & 1) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg] == 0) {
            prio--;
        }
    }
    for (op = instr->args, n = count; n--; op++) {
        if (op->kind == 0 &&
            (op->flags & 2) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg]) {
            prio++;
        }
    }
    for (op = instr->args, n = count; n--; op++) {
        if (op->kind == 0 && (op->flags & 1)) {
            refcount[op->rclass][op->reg]++;
        }
    }
    return prio;
#endif
    prio = 0x10;
    for (op = instr->args, n = instr->argcount; n--; op++) {
        if (op->kind == 0 && (op->flags & 1)) {
            refcount[op->rclass][op->reg]--;
        }
    }
    count = instr->argcount;
    for (op = instr->args, n = count; n--; op++) {
#if MWCC_OLD
        if (op->kind == 0 &&
            (op->flags & 1) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg] == 0) {
#else
        if (op->kind == 0 &&
            (op->flags & 1) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg] == 0) {
#endif
            d = live[op->rclass] - avail[op->rclass];
            prio--;
            d = (d <= 1) ? 1 : d;
            prio -= d;
        }
    }
    for (op = instr->args, n = count; n--; op++) {
#if MWCC_OLD
        if (op->kind == 0 &&
            (op->flags & 2) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg] &&
#else
        if (op->kind == 0 &&
            (op->flags & 2) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg] &&
#endif
            !(op->flags & 1)) {
            d = live[op->rclass] - avail[op->rclass];
            d = (d <= 1) ? 1 : d;
            prio += d;
        }
    }
    for (op = instr->args, n = count; n--; op++) {
        if (op->kind == 0 && (op->flags & 1)) {
            refcount[op->rclass][op->reg]++;
        }
    }
    return prio;
}

// the pressure after the instruction issued
static void func_004B60F0(MPCode* instr) {
    MOperand* op;
    int n;

    for (op = instr->args, n = instr->argcount; n--; op++) {
#if MWCC_OLD
        if (op->kind == 0 &&
            (op->flags & 1) &&
            !DEDICATED(op->rclass, op->reg) &&
#else
        if (op->kind == 0 &&
            (op->flags & 1) &&
            !DEDICATED(op->rclass, op->reg) &&
#endif
            --refcount[op->rclass][op->reg] == 0) {
            live[op->rclass]--;
        }
    }
    for (op = instr->args, n = instr->argcount; n--; op++) {
#if OLD_IS(OLD_233) // 2.3.3 (0x4A7770) counts a use-and-def operand too
        if (op->kind == 0 &&
            (op->flags & 2) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg]) {
#elif MWCC_OLD
        if (op->kind == 0 &&
            (op->flags & 2) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg] &&
#else
        if (op->kind == 0 &&
            (op->flags & 2) &&
            !DEDICATED(op->rclass, op->reg) &&
            refcount[op->rclass][op->reg] &&
#endif
#if !OLD_IS(OLD_233)
            !(op->flags & 1)) {
#endif
                live[op->rclass]++;
            }
        }
    }

    // the pressure at the block's start, and how often each register is used
    static void func_004B61E0(MPCodeBlock * block) {
        RegClass301 rclass;
        SInt32 i;
        MPCode* pc;
        MOperand* op;
        int n;

        for (rclass = 0; rclass < 7; rclass++) {
            avail[rclass] = func_00462160(rclass);
            live[rclass] = 0;
            for (i = 0; i < data_00625A98[rclass]; i++) {
#if MWCC_OLD
                if (BITSET(data_0062541C[rclass].blocks[block->number].livein, i) &&
                    !DEDICATED(rclass, i)) {
#else
            if (BITSET(data_0062541C[rclass].blocks[block->number].livein, i) &&
                !DEDICATED(rclass, i)) {
#endif
                    live[rclass]++;
                }
            }
        }
        for (rclass = 0; rclass < 7; rclass++) {
            refcount[rclass] = oalloc(sizeof(SInt32) * data_00625A98[rclass]);
            for (i = 0; i < data_00625A98[rclass]; i++) {
#if MWCC_OLD
                refcount[rclass][i] =
                    BITSET(data_0062541C[rclass].blocks[block->number].liveout, i) ? 1 : 0;
#else
            refcount[rclass][i] =
                BITSET(data_0062541C[rclass].blocks[block->number].liveout, i) ? 1 : 0;
#endif
            }
        }
        for (pc = block->first; pc; pc = pc->next) {
            for (op = pc->args, n = pc->argcount; n--; op++) {
                if (op->kind == 0 && (op->flags & 1)) {
                    refcount[op->rclass][op->reg]++;
                }
            }
        }
    }
#if MWCC_OLD_LATE

#pragma pack(2) // see the statics above
#endif
