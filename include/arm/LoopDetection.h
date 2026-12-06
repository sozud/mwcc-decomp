#include "compiler/mwcc_core.h"
#ifndef ARM_LOOPDETECTION_H
#define ARM_LOOPDETECTION_H

// mwccarm b137: the back end's loop tree (LoopDetection.c, 0x505340..0x506510). It is 3.0.1's
// (src/psp/backend/LoopDetection301.c) over b137's PCode, with two more block sets per loop, a
// preheader made for every loop and a single exit target where the loop allows one.

#include "arm/PCode.h"

#pragma pack(push, 2)

typedef struct LoopBlockList {
    struct LoopBlockList* next;
    PCodeBlock* block;
} LoopBlockList;

typedef struct LoopBlockSet {
    SInt32 count;
    LoopBlockList* list;
    UInt32* vec; // by block number
} LoopBlockSet;

enum {
    LOOP_LOOP = 0, // a natural loop
    LOOP_BLOCK = 1, // a block directly in a loop (or in the function)
    LOOP_ROOT = 2 // the whole function
};

// flags
enum {
    LOOP_NOEXITS = 1,
    LOOP_STRAIGHT = 4, // every block but the header has one predecessor and one successor
    LOOP_HASCALL = 0x20, // a PCode with flag 8
    LOOP_FLAG100 = 0x40, // a PCode with flag 0x100
    LOOP_FLAG200 = 0x80 // a block with flag 0x200
};

// lalloc'd, 0x92 bytes
typedef struct Loop {
    UInt8 kind; // +0x00
    UInt8 flags; // +0x01
    SInt16 id; // +0x02
    struct Loop* parent; // +0x04
    struct Loop* next; // +0x08: next sibling
    struct Loop* children; // +0x0C
    PCodeBlock* header; // +0x10: the loop header, or the block
    PCodeBlock* preheader; // +0x14
    SInt32 unk18;
    PCodeBlock* exittarget; // +0x1C: the one block the loop leaves to (made by 0x505FE0), or none
    LoopBlockSet blocks; // +0x20
    LoopBlockSet exits; // +0x2C: member blocks with a successor outside
    LoopBlockSet domexits; // +0x38: members that dominate every exit
    LoopBlockSet domlatches; // +0x44: members that dominate every back edge's source
    SInt32 weight; // +0x50: the header's loop weight
    SInt32 pcodecount; // +0x54
    SInt32 unk58; // -1 (analyzeloop)
    UInt8 unk5C[0x0A];
    UInt8 unk66;
    UInt8 unk67[7];
    UInt8 unk6E;
    UInt8 unk6F[7];
    UInt8 unk76;
    UInt8 unk77[7];
    UInt8 unk7E;
    UInt8 unk7F[0x13];
} Loop; // 0x92

#pragma pack(pop)

extern Loop* loopsinflowgraph;

extern void addblocktoloop(Loop* loop, PCodeBlock* block);
extern void computedominators(void);
extern void initblockset(LoopBlockSet* set);
extern void addblock(LoopBlockSet* set, PCodeBlock* block);
extern void removeblock(LoopBlockSet* set, PCodeBlock* block);
extern void insertpreheader(Loop* loop);
extern void walkloops(void (*func)(Loop*));
extern Boolean blockdominates(PCodeBlock* a, PCodeBlock* b);
extern Loop* findloopsinflowgraph(Boolean leaves);
extern void analyzeloop(Loop* loop);
extern void analyzeloopsinflowgraph(void);

#endif
