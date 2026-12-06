#ifndef ARM_INTERFERENCEGRAPH_H
#define ARM_INTERFERENCEGRAPH_H

#include "arm/PCode.h"

#pragma pack(push, 2)

// an interference edge, chained in a hash table on (lo, hi) and in both nodes' lists
typedef struct IGEdge {
    struct IGEdge* hashnext; // +0x00
    struct IGEdge* next_lo; // +0x04: next edge of the lower-numbered end
    struct IGEdge* next_hi; // +0x08: next edge of the higher-numbered end
    SInt16 lo; // +0x0C
    SInt16 hi; // +0x0E
} IGEdge; // 0x10

// a node of the interference graph: 3.0.1's (src/psp/backend/Coloring.c) grown to 0x36 bytes
typedef struct IGNode {
    struct IGNode* next; // +0x00: coloring stack / candidate list
    struct Object* object; // +0x04: the variable, if any
    PCode* def; // +0x08: the only instruction defining it, if one
    SInt32 cost; // +0x0C: spill cost
    SInt32 unk10[3]; // +0x10: not set when made (b137 addition): xSpill.c's counts
    void* unk1C[3]; // +0x1C: and its block and instruction arguments
    SInt16 index; // +0x28
    SInt16 color; // +0x2A: register, or -1
    UInt16 flags; // +0x2C: 0x200 register pair
    SInt16 degree; // +0x2E
    SInt16 nedges; // +0x30
    IGEdge* edges; // +0x32
} IGNode; // 0x36

typedef struct SparseSet {
    UInt32 size; // +0x00
    UInt32 count; // +0x04
    UInt32* dense; // +0x08: the members
    UInt32* sparse; // +0x0C: each member's position in dense
} SparseSet; // 0x10

#pragma pack(pop)

extern IGNode* interferencegraph;
extern IGEdge* igedges[0x4000];
extern RegClass coloring_class; // the register class being colored

extern void sparseset_init(SparseSet* set, UInt32 size);
extern void sparseset_clear(SparseSet* set);
extern void sparseset_from_bitvector(SparseSet* set, UInt32 n, UInt32* bv);
extern int sparseset_member(SparseSet* set, UInt32 x);
extern void sparseset_add(SparseSet* set, UInt32 x);
extern void sparseset_remove(SparseSet* set, UInt32 x);
extern void makeinterfere(UInt32 a, UInt32 b);
extern void allocate_nodes(void);
extern void mark_register_pairs(void);
extern void build_edges(void);
extern void init_coalesced(void);
extern SInt16 coalesce_find(SInt16 r);
extern void mark_coalesced(void);
extern int coalesce_copies(void);
extern void attach_nodes(void);
extern void find_definitions(void);
extern void build_interference_graph(void);
extern void coalesce_all_classes(void);
extern int interferes(UInt32 a, UInt32 b);

#endif
