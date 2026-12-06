#include "arm/InterferenceGraph.h"
#include "arm/CodeGen.h"
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"
#include "arm/Liveness.h"
#include "compiler/CFunc.h"
#include "compiler/CParser.h"
#include "compiler/Registers.h"
#include "compiler/objects.h"

extern SInt32 used_virtual_registers[RegClassMax];
extern SInt32 n_real_registers[RegClassMax];
SInt16* coalesced; // each node's representative after coalescing

extern void b137_func_004F8260(RegClass rclass); // LiveRegisters.c: the class's liveness
extern Boolean b137_data_0063D58D; // copts +0x13
extern SInt32 n_scratch_registers[RegClassMax];
extern SInt32 scratch_registers[RegClassMax][RegisterMax];
extern Boolean b137_data_0063D5A2; // nonzero: register pairs are colored together
extern int b137_data_0063A0B4; // nonzero: generic PCode (before expansion)
extern Boolean b137_data_0063D594;
extern UInt8 reg_state[RegClassMax][RegisterMax];
SparseSet callregs; // registers passed to calls (build_edges): never coalesced away

extern void b137_func_005270B0(void); // empty in b137
extern int is_location_independent(PCode* pcode); // PCodeInfo.c

// b137 reads a local's VarInfo in place
#define LOCAL_VARINFO(obj) ((obj)->datatype == DLOCAL ? (obj)->u.var.info : NULL)

// mwccarm b137 InterferenceGraph.c (0x50A060..): 3.0.1's interference graph (src/psp/backend/
// Coloring.c, func_004B46E0 and the functions around it) over b137's 0x36-byte nodes.

IGNode* interferencegraph;
IGEdge* igedges[0x4000];

#define EDGE_HASH(lo, hi) (((((hi) - 1) * (hi)) >> 1) + (lo)) & 0x3FFF

// a set of node numbers with constant-time membership (dense values, sparse positions)
void sparseset_init(SparseSet* set, UInt32 size) {
    set->size = size;
    set->count = 0;
    set->dense = oalloc(size * sizeof(UInt32));
    set->sparse = oalloc(size * sizeof(UInt32));
}

void sparseset_clear(SparseSet* set) {
    set->count = 0;
}

// the set of the n bits of bv that are set
void sparseset_from_bitvector(SparseSet* set, UInt32 n, UInt32* bv) {
    UInt32 i;

    set->count = 0;
    for (i = 0; i < n; i++) {
        if ((bv[i >> 5] >> (i & 31)) & 1) {
            set->sparse[i] = set->count;
            set->dense[set->count] = i;
            set->count++;
        }
    }
}

int sparseset_member(SparseSet* set, UInt32 x) {
    UInt32 idx = set->sparse[x];

    return idx < set->count && set->dense[idx] == x;
}

void sparseset_add(SparseSet* set, UInt32 x) {
    UInt32 idx = set->sparse[x];
    UInt32 count = set->count;

    if (idx < count && set->dense[idx] == x) {
        return;
    }
    set->sparse[x] = count;
    set->dense[count] = x;
    set->count = count + 1;
}

void sparseset_remove(SparseSet* set, UInt32 x) {
    UInt32 idx = set->sparse[x];
    UInt32 count = set->count;
    UInt32 last;

    if (idx < count && set->dense[idx] == x) {
        last = set->dense[--count];
        set->count = count;
        set->dense[idx] = last;
        set->sparse[last] = idx;
    }
}

// add an interference edge between nodes a and b (once)
void makeinterfere(UInt32 a, UInt32 b) {
    IGEdge* e;
    IGNode* na;
    IGNode* nb;
    UInt32 h;

    if (a < b) {
        h = EDGE_HASH(a, b);
        for (e = igedges[h]; e; e = e->hashnext) {
            if (e->lo == a && e->hi == b) {
                return;
            }
        }
        na = &interferencegraph[a];
        nb = &interferencegraph[b];
        e = oalloc(sizeof(IGEdge));
        e->hashnext = igedges[h];
        igedges[h] = e;
        e->next_lo = na->edges;
        na->edges = e;
        e->next_hi = nb->edges;
        nb->edges = e;
        e->lo = a;
        e->hi = b;
        na->nedges++;
        nb->nedges++;
        na->degree++;
        nb->degree++;
        if ((na->flags & 0x200) || (nb->flags & 0x200)) {
            na->degree++;
            nb->degree++;
        }
    } else if (a > b) {
        h = EDGE_HASH(b, a);
        for (e = igedges[h]; e; e = e->hashnext) {
            if (e->hi == a && e->lo == b) {
                return;
            }
        }
        na = &interferencegraph[a];
        nb = &interferencegraph[b];
        e = oalloc(sizeof(IGEdge));
        e->hashnext = igedges[h];
        igedges[h] = e;
        e->next_lo = nb->edges;
        nb->edges = e;
        e->next_hi = na->edges;
        na->edges = e;
        e->lo = b;
        e->hi = a;
        na->nedges++;
        nb->nedges++;
        na->degree++;
        nb->degree++;
        if ((na->flags & 0x200) || (nb->flags & 0x200)) {
            na->degree++;
            nb->degree++;
        }
    }
}

// do nodes a and b interfere?
int interferes(UInt32 a, UInt32 b) {
    IGEdge* e;

    if (a < b) {
        for (e = igedges[EDGE_HASH(a, b)]; e; e = e->hashnext) {
            if (e->lo == a && e->hi == b) {
                return 1;
            }
        }
    } else if (a > b) {
        for (e = igedges[EDGE_HASH(b, a)]; e; e = e->hashnext) {
            if (e->hi == a && e->lo == b) {
                return 1;
            }
        }
    }
    return 0;
}

// allocate and reset the nodes of the class being colored; clear the edge table
void allocate_nodes(void) {
    UInt32 n;
    UInt32 i;
    IGNode* node;

    n = used_virtual_registers[coloring_class];
    interferencegraph = oalloc(n * sizeof(IGNode));
    for (i = 0; i < n; i++) {
        node = &interferencegraph[i];
        node->next = NULL;
        node->object = NULL;
        node->def = NULL;
        node->cost = 0;
        node->index = i;
        node->color = -1;
        node->flags = 0;
        node->degree = 0;
        node->nedges = 0;
        node->edges = NULL;
    }
    for (i = 0; i < 0x4000; i++) {
        igedges[i] = NULL;
    }
}

// flag the nodes of register pairs (operand effect 0x20); a pair's node must only appear as a pair
void mark_register_pairs(void) {
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    SInt32 k;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 && op->arg == coloring_class && (op->data.reg.effect & 0x20)) {
                    interferencegraph[op->data.reg.reg].flags |= 0x200;
                }
            }
        }
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 &&
                    op->arg == coloring_class &&
                    op->data.reg.reg >= n_real_registers[op->arg] &&
                    (interferencegraph[op->data.reg.reg].flags & 0x200) &&
                    !(op->data.reg.effect & 0x20)) {
                    CError_Internal("InterferenceGraph.c", 239);
                }
            }
        }
    }
}

// build the interference edges of the class being colored from its liveness, walking each block
// backwards with a sparse set of live registers; b137 adds edges that keep the operands of some
// instructions apart (long arithmetic, multiplies whose destination must differ from a source)
void build_edges(void) {
    UInt32 n;
    UInt32 nreal;
    UInt32 i;
    UInt32 j;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    SInt32 k;
    SparseSet live;

#define R(x) (pcode->args[x].data.reg.reg)
    n = used_virtual_registers[coloring_class];
    nreal = n_real_registers[coloring_class];
    if (b137_data_0063D5A2) {
        mark_register_pairs();
    }
    sparseset_init(&callregs, n);
    sparseset_clear(&callregs);
    for (i = 0; i < nreal; i++) {
        for (j = 0; j < nreal; j++) {
            if (i != j) {
                makeinterfere(i, j);
            }
        }
    }

    b137_func_004F8260(coloring_class);
    sparseset_init(&live, n);
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        sparseset_from_bitvector(
            &live, n, liveness[coloring_class].blocks[block->blockIndex].liveout
        );
        for (pcode = block->lastPCode; pcode; pcode = pcode->prevPCode) {
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 && op->arg == coloring_class && (op->data.reg.effect & 2)) {
                    for (j = 0; j < live.count; j++) {
                        if (!(pcode->flags & fIsMove) || R(1) != live.dense[j]) {
                            makeinterfere(op->data.reg.reg, live.dense[j]);
                        }
                    }
                }
            }
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 &&
                    op->arg == coloring_class &&
                    (op->data.reg.effect & 2)
#if ARM_SINCE(136) // b131 (0x50A73F) ends the life of a register its instruction also reads
                    && !(op->data.reg.effect & 1)
#endif
                    ) {
                    sparseset_remove(&live, op->data.reg.reg);
                }
            }
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 && op->arg == coloring_class && (op->data.reg.effect & 1)) {
                    if (!sparseset_member(&live, op->data.reg.reg)) {
                        op->data.reg.effect |= 4; // not live below: last use
                    }
                    sparseset_add(&live, op->data.reg.reg);
                }
            }

            switch (pcode->op) {
                case PC_IMUL:
                    if (copts.thumb && !(b137_data_0063D58D & 8)) {
                        makeinterfere(R(0), R(1));
                    }
                    break;
                case PC_ISHL:
                case PC_ISHR:
                case PC_ISHRA:
                    if (copts.thumb) {
                        makeinterfere(R(0), R(2));
                    }
                    break;
                case PC_LADD:
                case PC_LSUB:
                    makeinterfere(R(1), R(4));
                case PC_LADDI:
                case PC_LSUBI:
                    makeinterfere(R(1), R(2));
                    break;
                case PC_LAND:
                case PC_LOR:
                case PC_LXOR:
                    makeinterfere(R(0), R(5));
                case PC_LANDI:
                case PC_LORI:
                case PC_LXORI:
                    makeinterfere(R(0), R(3));
                    break;
                case PC_LSHL:
                case PC_LSHLI:
                    makeinterfere(R(0), R(3));
                    makeinterfere(R(1), R(3));
                    break;
                case PC_LSHRI:
                    makeinterfere(R(0), R(3));
                case PC_LSHR:
                    makeinterfere(R(0), R(2));
                    makeinterfere(R(1), R(2));
                    break;
                case PC_LSHRA:
                case PC_LSHRAI:
                    makeinterfere(R(0), R(2));
                    makeinterfere(R(1), R(2));
                    break;
                case PC_LNEG:
                    makeinterfere(R(1), R(2));
                    break;
                case PC_LNOT:
                    makeinterfere(R(0), R(3));
                    break;
                case PC_MLA:
                case PC_MUL:
                case PC_MULS:
                case PC_T_MUL:
                    if (!(b137_data_0063D58D & 8)) {
                        makeinterfere(R(0), R(1));
                    }
                    break;
                case PC_SMLAL:
                case PC_SMULL:
                case PC_UMLAL:
                case PC_UMULL:
                    makeinterfere(R(0), R(1));
                    makeinterfere(R(0), R(2));
                    makeinterfere(R(1), R(2));
                    break;
                case PC_SWP:
                case PC_SWPB:
                    makeinterfere(R(0), R(2));
                    makeinterfere(R(1), R(2));
                    break;
                case PC_CALL_3:
                    makeinterfere(R(0), 14);
                    break;
                case PC_SMLALD:
                case PC_SMLALDX:
                case PC_SMLSLD:
                case PC_SMLSLDX:
                case PC_UMAAL:
                case PC_SMLALBB:
                case PC_SMLALBT:
                case PC_SMLALTB:
                case PC_SMLALTT:
                    makeinterfere(R(0), R(1));
                    break;
                case PC_MRRC2:
                    makeinterfere(R(2), R(3));
                    break;
                case PC_T_MOV:
                    if ((pcode->flags & 0x800) &&
                        pcode->nextPCode &&
                        (pcode->nextPCode->flags & 0x400)) {
                        makeinterfere(R(0), R(1));
                    }
                    break;
            }

            if (pcode->flags & fIsCall) {
                for (i = 0, op = pcode->args; i < (UInt32)pcode->argCount; i++, op++) {
                    if (op->kind == 0 && (op->data.reg.effect & 8) && op->arg == coloring_class) {
                        interferencegraph[op->data.reg.reg].flags |= 0x800;
                        for (j = 0; j < n_scratch_registers[coloring_class]; j++) {
                            makeinterfere(op->data.reg.reg, scratch_registers[coloring_class][j]);
                        }
                        sparseset_add(&callregs, op->data.reg.reg);
                    }
                }
            }
        }
    }
#undef R
}

// every node its own representative
void init_coalesced(void) {
    UInt32 n;
    UInt32 i;

    n = used_virtual_registers[coloring_class];
    coalesced = lalloc(n * sizeof(SInt16));
    for (i = 0; i < n; i++) {
        coalesced[i] = i;
    }
}

// the representative of a coalesced node
SInt16 coalesce_find(SInt16 r) {
    if ((UInt32)r > used_virtual_registers[coloring_class]) {
        CError_Internal("InterferenceGraph.c", 412);
    }
    while (r != coalesced[r]) {
        r = coalesced[r];
    }
    return r;
}

// after coalescing: flag merged nodes, color the ones merged into a physical register, give a
// representative its members' variable, and mark variables whose node absorbed others
void mark_coalesced(void) {
    UInt32 n;
    UInt32 i;
    int r;
    IGNode* node;

    n = used_virtual_registers[coloring_class];
    for (i = 0; i < n; i++) {
        node = &interferencegraph[i];
        if (i != coalesced[i]) {
            node->flags |= 4;
            r = coalesce_find(i);
            interferencegraph[r].flags |= 8;
            if ((UInt32)r < n_real_registers[coloring_class]) {
                node->color = r;
            }
            if (node->object && !interferencegraph[r].object) {
                interferencegraph[r].object = node->object;
            }
        }
    }
    for (i = 0; i < n; i++) {
        node = &interferencegraph[i];
        if (node->object && (node->flags & 8) && node->object->datatype == DLOCAL) {
            node->object->u.var.info->flags |= 0x10;
        }
    }
}

// merge the operands of register copies that do not interfere; returns nonzero if anything was
// merged
// 0x526F90 (its unit is not known): in Thumb, a real register is not merged with a virtual one
// that has 8 neighbours of degree 8 or more
Boolean thumb_nocoalesce(SInt16 a, SInt16 b) {
    IGNode* node;
    IGEdge* e;
    int lo;
    int hi;
    int count;

    count = 0;
    lo = (b < a) ? b : a;
    hi = (b > a) ? b : a;
    if (lo >= n_real_registers[coloring_class]) {
        return 0;
    }
    node = &interferencegraph[hi];
    for (e = node->edges; e; e = (node->index < e->hi) ? e->next_lo : e->next_hi) {
        count += interferencegraph[(node->index < e->hi) ? e->hi : e->lo].degree >= 8;
        if (count == 8) {
            return 1;
        }
    }
    return 0;
}

int coalesce_copies(void) {
    int changed = 0;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    SInt32 k;
    SInt16 src;
    SInt16 dst;
    SInt16 keep;
    SInt16 gone;
    IGNode* node;
    IGEdge* e;
    SInt32 nreal;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (!(pcode->flags & fIsMove) || pcode->args[1].arg != coloring_class) {
                continue;
            }
            src = coalesce_find(pcode->args[1].data.reg.reg);
            dst = coalesce_find(pcode->args[0].data.reg.reg);
            if (src == dst) {
                deletepcode(pcode);
                continue;
            }
            if (interferes(src, dst)) {
                continue;
            }
            if (b137_data_0063D5A2) {
                if (src < n_real_registers[coloring_class] &&
                    (interferencegraph[dst].flags & 0x200) &&
                    interferes(src + 1, dst)) {
                    continue;
                }
                if (dst < n_real_registers[coloring_class] &&
                    (interferencegraph[src].flags & 0x200) &&
                    interferes(dst + 1, src)) {
                    continue;
                }
            }
            nreal = n_real_registers[coloring_class];
            if (src < nreal && reg_state[coloring_class][src] == RegState_Reserved) {
                continue;
            }
            if (dst < nreal && reg_state[coloring_class][dst] == RegState_Reserved) {
                continue;
            }
            if (b137_data_0063A0B4 && (src < nreal || dst < nreal)) {
                continue;
            }
            if (b137_data_0063D594 && thumb_nocoalesce(src, dst)) {
                continue;
            }
            keep = (dst < src) ? dst : src;
            gone = (dst > src) ? dst : src;
            if (sparseset_member(&callregs, gone)) {
                continue;
            }
            coalesced[gone] = keep;
            node = &interferencegraph[gone];
            for (e = node->edges; e; e = (node->index < e->hi) ? e->next_lo : e->next_hi) {
                makeinterfere(keep, (node->index < e->hi) ? e->hi : e->lo);
            }
            if (b137_data_0063D5A2 &&
                keep < n_real_registers[coloring_class] &&
                (node->flags & 0x200)) {
                for (e = node->edges; e; e = (node->index < e->hi) ? e->next_lo : e->next_hi) {
                    makeinterfere(keep + 1, (node->index < e->hi) ? e->hi : e->lo);
                }
            }
            deletepcode(pcode);
            changed = 1;
        }
    }

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (k = pcode->argCount, op = pcode->args; k--; op++) {
                if (op->kind == 0 &&
                    op->arg == coloring_class &&
                    op->data.reg.reg != coalesced[op->data.reg.reg]) {
                    op->data.reg.reg = coalesce_find(op->data.reg.reg);
                    if (op->data.reg.effect & 0x20) {
                        op++;
                        k--;
                        op->data.reg.reg = op[-1].data.reg.reg + 1;
                    }
                }
            }
        }
    }
    return changed;
}

// physical registers color themselves; attach register variables (and both halves of a pair) to
// their nodes
void attach_nodes(void) {
    ObjectList* list;
    Object* obj;
    VarInfo* vi;
    RegVarEntry* e;
    UInt32 i;

    for (i = 0; i < n_real_registers[coloring_class]; i++) {
        interferencegraph[i].color = i;
    }
    for (list = arguments; list; list = list->next) {
        obj = list->object;
        vi = LOCAL_VARINFO(obj);
        if ((vi->flags & VarInfoFlag_InReg) && vi->rclass == coloring_class) {
            interferencegraph[vi->reg].object = obj;
            if (vi->flags & VarInfoFlag_RegPair) {
                interferencegraph[vi->reg].flags |= 0x20;
                interferencegraph[vi->regHi].object = obj;
                interferencegraph[vi->regHi].flags |= 0x10;
            }
        }
    }
    for (list = locals; list; list = list->next) {
        obj = list->object;
        vi = LOCAL_VARINFO(obj);
        if ((vi->flags & VarInfoFlag_InReg) && vi->rclass == coloring_class) {
            interferencegraph[vi->reg].object = obj;
            if (vi->flags & VarInfoFlag_RegPair) {
                interferencegraph[vi->reg].flags |= 0x20;
                interferencegraph[vi->regHi].object = obj;
                interferencegraph[vi->regHi].flags |= 0x10;
            }
        }
    }
    b137_func_005270B0();
    for (e = b137_data_0063A814; e; e = e->next) {
        if (coloring_class == e->rclass) {
            vi = LOCAL_VARINFO(e->object);
            if (vi->flags & VarInfoFlag_InReg) {
                interferencegraph[vi->reg].object = e->object;
            }
            if (vi->flags & VarInfoFlag_RegPair) {
                // b137 gives the high half the last local of the loop above
                interferencegraph[vi->reg].flags |= 0x20;
                interferencegraph[vi->regHi].object = obj;
                interferencegraph[vi->regHi].flags |= 0x10;
            }
        }
    }
}

// record each virtual register's single defining instruction, if it can be rematerialized
void find_definitions(void) {
    UInt32 i;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    UInt32 n;
    IGNode* node;

    n = used_virtual_registers[coloring_class];
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->lastPCode; pcode; pcode = pcode->prevPCode) {
            for (i = pcode->argCount, op = pcode->args; i--; op++) {
                if (op->kind == 0 &&
                    op->arg == coloring_class &&
                    (op->data.reg.effect & 2) &&
                    op->data.reg.reg >= n_real_registers[coloring_class]) {
                    node = &interferencegraph[op->data.reg.reg];
                    if (node->flags & 0x30) {
                        continue;
                    }
                    if (op->data.reg.effect & 0x20) {
                        i--;
                        op++;
                        continue;
                    }
                    if (!(node->flags & 0x40) && !(node->flags & 0x800)) {
                        if (!node->def) {
                            node->def = pcode;
                        } else {
                            node->def = NULL;
                            node->flags |= 0x40;
                        }
                    }
                }
            }
        }
    }
    for (i = 0; i < n; i++) {
        node = &interferencegraph[i];
        if (node->def && !is_location_independent(node->def)) {
            node->def = NULL;
        }
    }
}

// build the interference graph of the class being colored
void build_interference_graph(void) {
    init_coalesced();
    do {
        freeoheap();
        allocate_nodes();
        build_edges();
    } while (coalesce_copies());
    attach_nodes();
    mark_coalesced();
    find_definitions();
}

// coalesce copies in every register class
void coalesce_all_classes(void) {
    for (coloring_class = 0; coloring_class < RegClassMax; coloring_class++) {
        if (used_virtual_registers[coloring_class] == n_real_registers[coloring_class]) {
            continue;
        }
        init_coalesced();
        do {
            freeoheap();
            allocate_nodes();
            build_edges();
        } while (coalesce_copies());
        attach_nodes();
        mark_coalesced();
        freeoheap();
    }
}
