// mwccarm b137 Scheduler.c (0x4FE8B0..0x4FFA70): 3.0.1's list scheduler (src/psp/backend/Scheduler.c)
// over b137's PCode and its one register class. Each basic block's dependence graph is built from
// its last instruction back, then the instructions are taken again in order of readiness, the
// critical path, what they uncover and, while registers are still virtual, the register pressure.
// What is new:
//   - the machine model can set the latency of each edge (MachineInfo.edge_latency), and an edge
//     knows whether it waits for the instruction's result: its first register operand, or the
//     second register of a pair whose first is that operand (flag 0x20);
//   - two special registers (the flags and the Q flag) instead of 32;
//   - b137 inlines only what is declared inline, so the small helpers are called.
#include "arm/Liveness.h"
#include "arm/PCode.h"
#include "arm/Scheduler.h"
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"
#include "compiler/Registers.h"

typedef struct DGNode {
    struct DGNode* next;
    struct DGNode* prev;
    struct DGSuccessor* successors; // +0x08
    PCode* instr; // +0x0C
    UInt16 latency; // +0x10
    UInt16 kind; // +0x12: instrkind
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
} DGNodeList;

#define NSPECIAL 2

extern SInt32 used_virtual_registers[RegClassMax];
extern SInt32 n_real_registers[RegClassMax];
extern int available_registers(RegClass rclass);
extern int coloring;
extern void b137_func_00559C30(void); // Alias.c: the alias information of the memory accesses
extern Boolean b137_func_00559DC0(
    PCode* a, PCode* b
); // Alias.c: may a and b access the same memory?

// (b137 lays these out last first)
static DGNode* head;
static DGNodeList** register_uses[RegClassMax];
static DGNodeList** register_defs[RegClassMax];
static DGNodeList** special_uses;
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
static MachineInfo* MI;
static SInt32 live[RegClassMax]; // registers live per class
static SInt32 avail[RegClassMax]; // registers available per class
static SInt32* refcount[RegClassMax]; // uses left of each register in the block

#define DEDICATED(rclass, reg) \
    ((reg) < n_real_registers[(rclass)] && reg_state[(rclass)][(reg)] == 2)
#define BITSET(set, i) (((set)[(i) >> 5] >> ((i) & 31)) & 1)

// 0x4FE8B0: a dump of the graph, empty in b137
static void dumpdag(DGNode* nodes) {}

// 0x4FE8C0: the pressure at the block's start, and how often each register is used
static void initpressure(PCodeBlock* block) {
    RegClass rclass;
    SInt32 i;
    PCode* pc;
    PCodeArg* op;
    int n;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        avail[rclass] = available_registers(rclass);
        live[rclass] = 0;
        for (i = 0; i < used_virtual_registers[rclass]; i++) {
            if (BITSET(liveness[rclass].blocks[block->blockIndex].livein, i) &&
                !DEDICATED(rclass, i)) {
                live[rclass]++;
            }
        }
    }
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        refcount[rclass] = oalloc(sizeof(SInt32) * used_virtual_registers[rclass]);
        for (i = 0; i < used_virtual_registers[rclass]; i++) {
            refcount[rclass][i] =
                BITSET(liveness[rclass].blocks[block->blockIndex].liveout, i) ? 1 : 0;
        }
    }
    for (pc = block->firstPCode; pc; pc = pc->nextPCode) {
        for (op = pc->args, n = pc->argCount; n--; op++) {
            if (op->kind == 0 && (op->data.reg.effect & 1)) {
                refcount[op->arg][op->data.reg.reg]++;
            }
        }
    }
}

// 0x4FEA80: the pressure after the instruction issued
static void updatepressure(PCode* instr) {
    PCodeArg* op;
    int n;

    for (op = instr->args, n = instr->argCount; n--; op++) {
        if (op->kind == 0 &&
            (op->data.reg.effect & 1) &&
            !DEDICATED(op->arg, op->data.reg.reg) &&
            --refcount[op->arg][op->data.reg.reg] == 0) {
            live[op->arg]--;
        }
    }
    for (op = instr->args, n = instr->argCount; n--; op++) {
        if (op->kind == 0 &&
            (op->data.reg.effect & 2) &&
            !DEDICATED(op->arg, op->data.reg.reg) &&
            refcount[op->arg][op->data.reg.reg] &&
            !(op->data.reg.effect & 1)) {
            live[op->arg]++;
        }
    }
}

// 0x4FEB70: is some register class full?
static Boolean overpressure(void) {
    RegClass rclass;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        if (live[rclass] >= avail[rclass]) {
            return TRUE;
        }
    }
    return FALSE;
}

// 0x4FEBA0: how much issuing the instruction would raise the register pressure (lower is better)
static int pressurepriority(PCode* instr) {
    PCodeArg* op;
    UInt32 n;
    int count;
    int prio;
    SInt32 d;

    prio = 0x10;
    for (op = instr->args, n = instr->argCount; n--; op++) {
        if (op->kind == 0 && (op->data.reg.effect & 1)) {
            refcount[op->arg][op->data.reg.reg]--;
        }
    }
    count = instr->argCount;
    for (op = instr->args, n = count; n--; op++) {
        if (op->kind == 0 &&
            (op->data.reg.effect & 1) &&
            !DEDICATED(op->arg, op->data.reg.reg) &&
            refcount[op->arg][op->data.reg.reg] == 0) {
            d = live[op->arg] - avail[op->arg];
            prio--;
            d = (d < 1) ? 1 : d;
            prio -= d;
        }
    }
    for (op = instr->args, n = count; n--; op++) {
        if (op->kind == 0 &&
            (op->data.reg.effect & 2) &&
            !DEDICATED(op->arg, op->data.reg.reg) &&
            refcount[op->arg][op->data.reg.reg] &&
            !(op->data.reg.effect & 1)) {
            d = live[op->arg] - avail[op->arg];
            d = (d < 1) ? 1 : d;
            prio += d;
        }
    }
    for (op = instr->args, n = count; n--; op++) {
        if (op->kind == 0 && (op->data.reg.effect & 1)) {
            refcount[op->arg][op->data.reg.reg]++;
        }
    }
    return prio;
}

// 0x4FED60: the instruction's class: 0 a move, 3 a load, 1 no register result, 4 a result from no
// registers, 2 the rest
static UInt16 instrkind(PCode* instr) {
    PCodeArg* op;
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
    for (op = instr->args, n = instr->argCount; n--; op++) {
        if (op->kind == 0) {
            if (op->data.reg.effect & 2) {
                defs++;
            }
            if (op->data.reg.effect & 1) {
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

// 0x4FEDF0
static void initresources(void) {
    RegClass rclass;
    int i;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        register_uses[rclass] = oalloc(sizeof(DGNodeList*) * used_virtual_registers[rclass]);
        register_defs[rclass] = oalloc(sizeof(DGNodeList*) * used_virtual_registers[rclass]);
        for (i = 0; i < used_virtual_registers[rclass]; i++) {
            register_uses[rclass][i] = register_defs[rclass][i] = NULL;
        }
    }
    special_uses = oalloc(sizeof(DGNodeList*) * NSPECIAL);
    special_defs = oalloc(sizeof(DGNodeList*) * NSPECIAL);
    for (i = 0; i < NSPECIAL; i++) {
        special_uses[i] = special_defs[i] = NULL;
    }
    memory_uses = memory_defs = NULL;
    chain200 = chain400 = chain800 = NULL;
    side_effects = NULL;
    volatile_refs = NULL;
    criticalpath = 0;
}

// 0x4FEF20
static DGNode* makenode(PCode* instr) {
    DGNode* node;

    node = oalloc(sizeof(DGNode));
    node->next = NULL;
    node->prev = NULL;
    node->successors = NULL;
    node->instr = instr;
    node->latency = node->height = MI->latency(instr);
    node->kind = instrkind(instr);
    node->earliest = 0;
    node->latest = 0;
    node->predCount = 0;
    return node;
}

// 0x4FEF90
static void pushnode(DGNode* node) {
    if (head) {
        head->prev = node;
    }
    node->next = head;
    head = node;
}

// 0x4FEFC0
static void removenode(DGNode* node) {
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        head = node->next;
    }
    if (node->next) {
        node->next->prev = node->prev;
    }
}

// 0x4FEFF0
static void addtolist(DGNodeList** list, DGNode* node) {
    DGNodeList* entry;

    entry = oalloc(sizeof(DGNodeList));
    entry->node = node;
    entry->next = *list;
    *list = entry;
}

// 0x4FF010: the register's definition is now node
static void setdefinition(DGNodeList** list, DGNode* node) {
    if (*list) {
        (*list)->node = node;
    } else {
        addtolist(list, node);
    }
}

// 0x4FF030: b depends on a
static void addsuccessor(DGNode* a, DGNode* b, Boolean hasLatency, Boolean noLatency) {
    DGSuccessor* succ;
    UInt16 latency;

    if (MI->dependence) {
        MI->dependence(a->instr, b->instr);
    }
    if (MI->edge_latency) {
        latency = MI->edge_latency(a->instr, b->instr, a->latency, hasLatency, noLatency);
    } else {
        latency = a->latency;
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
    if (!hasLatency || noLatency) {
        latency = 0;
    }
    succ->latency = latency;
    b->predCount++;
    if (b->height + succ->latency > a->height) {
        a->height = b->height + succ->latency;
    }
}

// 0x4FF0F0: everything after node depends on it
static void serializeall(DGNode* node) {
    DGNode* n;

    for (n = head; n; n = n->next) {
        addsuccessor(node, n, FALSE, FALSE);
    }
}

// 0x4FF120
static void serializelist(DGNode* node, DGNodeList* list) {
    while (list) {
        if (list->node != node) {
            addsuccessor(node, list->node, FALSE, FALSE);
        }
        list = list->next;
    }
}

// 0x4FF150: hasResult: the instructions after node wait for this register (its result)
static void serializeregister(
    int special, DGNode* node, DGNodeList** defs, DGNodeList** uses, int isWrite, int hasResult
) {
    DGNodeList* list;

    if (isWrite) {
        for (list = *uses; list; list = list->next) {
            if (list->node != node) {
                addsuccessor(node, list->node, TRUE, !hasResult);
            }
        }
        for (list = *defs; list; list = list->next) {
            if (list->node != node) {
                addsuccessor(node, list->node, special || !MI->renames_registers, !hasResult);
            }
        }
        setdefinition(defs, node);
        *uses = NULL;
    } else {
        for (list = *defs; list; list = list->next) {
            if (list->node != node) {
                addsuccessor(node, list->node, special || !MI->renames_registers, !hasResult);
            }
        }
        addtolist(uses, node);
    }
}

// 0x4FF250
static void serialize_load(DGNode* node) {
    DGNodeList* list;

    for (list = memory_defs; list; list = list->next) {
        if (b137_func_00559DC0(node->instr, list->node->instr)) {
            addsuccessor(node, list->node, TRUE, FALSE);
        }
    }
    addtolist(&memory_uses, node);
}

// 0x4FF2B0
static void serialize_store(DGNode* node) {
    DGNodeList* list;

    for (list = memory_uses; list; list = list->next) {
        if (b137_func_00559DC0(node->instr, list->node->instr)) {
            addsuccessor(node, list->node, TRUE, FALSE);
        }
    }
    for (list = memory_defs; list; list = list->next) {
        if (b137_func_00559DC0(node->instr, list->node->instr)) {
            addsuccessor(node, list->node, TRUE, FALSE);
        }
    }
    addtolist(&memory_defs, node);
    if (node->instr->flags & 0x40000) {
        addtolist(&memory_uses, node);
    }
}

// 0x4FF360
static void findsuccessors(DGNode* node) {
    PCode* instr;
    PCodeArg* op;
    PCodeArg* first;
    int hasResult;
    int i;

    instr = node->instr;
    for (i = 0, op = instr->args; i < instr->argCount; i++, op++) {
        switch (op->kind) {
            case 0:
                if (op->data.reg.effect & 2) {
                    // the result: the first operand, or the second register of its pair
                    first = instr->args;
                    hasResult = first == op ||
                        ((first->data.reg.effect & 0x20) &&
                         op->data.reg.reg == first->data.reg.reg + 1);
                    serializeregister(
                        0,
                        node,
                        &register_defs[op->arg][op->data.reg.reg],
                        &register_uses[op->arg][op->data.reg.reg],
                        op->data.reg.effect & 2,
                        hasResult
                    );
                }
                break;
            case 1:
                serializeregister(
                    1,
                    node,
                    &special_defs[op->data.reg.reg],
                    &special_uses[op->data.reg.reg],
                    op->data.reg.effect & 2,
                    1
                );
                break;
            case 2:
            case 3:
            case 4:
            case 5:
            case 6:
            case 8:
                break;
            default:
                CError_Internal("Scheduler.c", 790);
        }
    }
    for (i = 0, op = instr->args; i < instr->argCount; i++, op++) {
        switch (op->kind) {
            case 0:
                if (op->data.reg.effect & 1) {
                    serializeregister(
                        0,
                        node,
                        &register_defs[op->arg][op->data.reg.reg],
                        &register_uses[op->arg][op->data.reg.reg],
                        op->data.reg.effect & 2,
                        0
                    );
                }
                break;
            case 1:
                serializeregister(
                    1,
                    node,
                    &special_defs[op->data.reg.reg],
                    &special_uses[op->data.reg.reg],
                    op->data.reg.effect & 2,
                    0
                );
                break;
            case 2:
            case 3:
            case 4:
            case 5:
            case 6:
            case 8:
                break;
            default:
                CError_Internal("Scheduler.c", 813);
        }
    }

    if (instr->flags & 0x20002) {
        serialize_load(node);
    } else if (instr->flags & 0x40004) {
        serialize_store(node);
    }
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
        serializeall(node);
        addtolist(&side_effects, node);
    }
    if (side_effects) {
        serializelist(node, side_effects);
    }
    if (!node->successors && defaultsuccessor) {
        addsuccessor(node, defaultsuccessor, FALSE, FALSE);
    }
    if (node->height > criticalpath) {
        criticalpath = node->height;
    }
}

// 0x4FF6A0
static void computelatest(void) {
    int path;
    DGNode* n;

    path = criticalpath;
    for (n = head; n; n = n->next) {
        n->latest = path - n->height;
    }
}

// 0x4FF6D0: the successors that issuing node makes ready
static int uncovers(DGNode* node) {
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

// 0x4FF700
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
        best = pressurepriority(node->instr);
        for (candidate = node->next; candidate; candidate = candidate->next) {
            if (candidate->predCount == 0 &&
                candidate->earliest <= counter &&
                MI->can_issue(candidate->instr) &&
                pressurepriority(candidate->instr) < best) {
                best = pressurepriority(candidate->instr);
                node = candidate;
            }
        }
        return node;
    }

    for (candidate = node->next; candidate; candidate = candidate->next) {
        if (candidate->predCount == 0 &&
            candidate->earliest <= counter &&
            MI->can_issue(candidate->instr) &&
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

// 0x4FF880: node issued at counter
static void releasesuccessors(DGNode* node, UInt16 counter) {
    DGSuccessor* succ;
    DGNode* n;

    for (succ = node->successors; succ; succ = succ->next) {
        n = succ->node;
        n->predCount--;
        if (n->earliest < counter + succ->latency) {
            n->earliest = counter + succ->latency;
        }
    }
}

// 0x4FF8C0
static void scheduleblock(PCodeBlock* block) {
    UInt16 counter;
    UInt16 i;
    DGNode* node;
    PCode* instr;

    MI->initialize();
    initresources();
    initpressure(block);
    defaultsuccessor = NULL;
    head = NULL;

    for (instr = block->lastPCode; instr; instr = instr->prevPCode) {
        node = makenode(instr);
        findsuccessors(node);
        if (instr->flags & 1) {
            defaultsuccessor = node;
        }
        pushnode(node);
    }

    computelatest();
    block->firstPCode = block->lastPCode = NULL;
    block->pcodeCount = 0;
    dumpdag(head);

    counter = 0;
    while (head) {
        for (i = 0; i < MI->issue_width; i++) {
            if (!head) {
                break;
            }
            node = selectinstruction(head, counter);
            if (!node) {
                break;
            }
            instr = node->instr;
            if (node->successors) {
                releasesuccessors(node, counter);
            }
            appendpcode(block, instr);
            MI->issue(instr);
            updatepressure(instr);
            removenode(node);
        }
        MI->advance_clock();
        counter++;
    }
}

// 0x4FFA20
void setmachineinfo(MachineInfo* mi) {
    MI = mi;
}

// 0x4FFA30
void scheduleinstructions(void) {
    PCodeBlock* block;

    b137_func_00559C30();
    compute_liveness();
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->pcodeCount >= 2 && !(block->flags & 0x11B)) {
            scheduleblock(block);
            block->flags |= 8;
        }
    }
    freeoheap();
}

#pragma pack(2) // b137 lays the statics out with this packing (criticalpath at +0x10, then +0x12)

extern MachineInfo machineARM7; // SchedulerARM7.c
extern MachineInfo machineARM9; // SchedulerARM9.c
extern MachineInfo machineArm11; // SchedulerArm11.c

// 0x5DF88E: the scheduling model of each processor (the -proc index), or none; index 28 is -proc v6
MachineInfo* b137_data_005DF88E[29] = {
    NULL,         NULL,         &machineARM7, NULL,         &machineARM9, &machineARM7,
    &machineARM7, &machineARM7, &machineARM7, &machineARM7, &machineARM9, &machineARM9,
    &machineARM9, &machineARM9, &machineARM9, &machineARM9, &machineARM9, &machineARM9,
    NULL,         NULL,         NULL,         &machineARM9, &machineARM9, NULL,
    NULL,         NULL,         NULL,         NULL,         &machineArm11
};
