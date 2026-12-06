#ifndef ARM_PCODE_H
#define ARM_PCODE_H

#include "arm/PCodeInfo.h"
#include "compiler/common.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// mwccarm b137's instructions, blocks and control-flow edges (PCode.c). The shapes are 3.0.1's
// (psp/BE.h MPCode and friends; PCode.c's pclabel and findlink are byte for byte mwccpsp's) with the
// operand of the PowerPC back end (kind, register class, data) grown to 14 bytes, 64-bit flags
// (OpcodeInfo.flags and flags2), a condition and the byte offset of each instruction.
typedef unsigned long long UInt64;

#pragma pack(push, 2)

typedef struct PCodeArg {
    UInt8 kind; // +0x00: 4 memory, 6 label, 8 unused (copypcode)
    RegClass arg; // +0x01: register class
    union {
        struct {
            UInt16 effect;
            SInt16 reg;
        } reg;
        struct {
            SInt32 value;
            struct Object* obj;
        } imm;
        struct {
            SInt32 offset;
            struct Object* obj;
        } mem;
        struct {
            struct PCodeLabel* label;
#ifdef __LP64__
            struct Object* obj; // the original's +6 (imm.obj) is this label's high half here
#endif
        } label;
        UInt8 placeholder[12];
    } data; // +0x02
} PCodeArg; // 0x0E

// a label operand's function (a switch table entry's, an inline asm label's): the original keeps
// it after the 4-byte label (+6, where imm.obj is)
#ifdef __LP64__
#define PCODE_LABEL_OBJ(arg) ((arg)->data.label.obj)
#else
#define PCODE_LABEL_OBJ(arg) ((arg)->data.imm.obj)
#endif

typedef struct PCode {
    struct PCode* nextPCode; // +0x00
    struct PCode* prevPCode; // +0x04
    struct PCodeBlock* block; // +0x08
    UInt64 flags; // +0x0C: OpcodeInfo.flags (low word) and flags2 (high word), then more
    SInt32 useID; // +0x14
    SInt32 defID; // +0x18
    struct Alias* alias; // +0x1C
    struct SourcePos* srcpos; // +0x20: where it comes from (a neighbour's on insertion)
    SInt32 offset; // +0x24: byte offset in the function
    SInt16 op; // +0x28
    UInt8 cond; // +0x2A: ARMCond (COND_AL when made)
    UInt8 unk2B; // +0x2B
    SInt16 argCount; // +0x2C
    PCodeArg args[1]; // +0x2E
} PCode;

// bytes for an instruction with n operands (0x2E + n * 0x0E)
#define PCODE_SIZE(n) (offsetof(PCode, args) + (n) * sizeof(PCodeArg))

// a control-flow edge, also chained in a hash table on (from, to)
typedef struct PCLink {
    struct PCLink* hashnext; // +0x00
    struct PCLink* nextLink; // +0x04: next successor edge of `from`
    struct PCLink* nextPred; // +0x08: next predecessor edge of `block`
    struct PCodeBlock* from; // +0x0C
    struct PCodeBlock* block; // +0x10: the destination
    SInt32 index; // +0x14
    UInt16 hash; // +0x18
    UInt16 flags; // +0x1A
} PCLink; // 0x1C

typedef struct PCodeLabel {
    struct PCodeLabel* nextLabel; // +0x00: next label of the block
    struct PCodeBlock* block; // +0x04: or, unresolved, the pending branches
    UInt16 resolved; // +0x08
    UInt16 index; // +0x0A
} PCodeLabel; // 0x0C

// a branch to a label that has no block yet
typedef struct PCPendingBranch {
    struct PCPendingBranch* next;
    struct PCodeBlock* from;
    UInt16 flags;
} PCPendingBranch; // 0x0A

typedef struct PCodeBlock {
    struct PCodeBlock* nextBlock; // +0x00
    struct PCodeBlock* prevBlock; // +0x04
    PCodeLabel* labels; // +0x08
    PCLink* predecessors; // +0x0C
    PCLink* successors; // +0x10
    PCode* firstPCode; // +0x14
    PCode* lastPCode; // +0x18
    SInt32 blockIndex; // +0x1C
    SInt32 codeOffset; // +0x20
    SInt32 loopWeight; // +0x24
    SInt16 pcodeCount; // +0x28
    UInt16 flags; // +0x2A: fVisited 4, 8 cleared whenever the code changes, fDeleted 0x20
    UInt8 align; // +0x2C: log2 of the alignment (flag 0x400)
    UInt8 unk2D;
} PCodeBlock; // 0x2E

#pragma pack(pop)

// an OpcodeInfo.flags2 bit (fCanSetCC, fByte, ...) in PCode.flags
#define PCODE_FLAGS2(f) ((UInt64)(f) << 32)
// flags2 0x04000000: a doubleword load or store (lLDD, ldrd)
#define fDouble 0x04000000

enum {
    fIsProlog = 1,
    fIsEpilogue = 2,
    fVisited = 4,
    fDeleted = 0x20
};

extern PCodeBlock* pcbasicblocks;
extern PCodeBlock* pclastblock;
extern SInt32 pcblockcount;
extern SInt32 pcloopweight;
extern PCodeBlock** depthfirstordering;

extern void initpcode(void);
extern PCode* makepcode(VarArgShort op, ...);
extern PCode* emitpcode(VarArgShort op, ...);
extern PCode* emitpcodebefore(PCode* anchor, VarArgShort op, ...);
extern PCode* emitpcodeafter(PCode* anchor, VarArgShort op, ...);
extern PCode* copypcode(PCode* pcode);
extern PCodeLabel* makepclabel(void);
extern PCodeBlock* makepcblock(void);
extern void pclabel(PCodeBlock* block, PCodeLabel* label);
extern void pcbranch(PCodeBlock* block, PCodeLabel* label, UInt16 flags);
extern void pclabelhere(PCodeLabel* label);
extern void pcnewlabelhere(void);
extern void deleteblock(PCodeBlock* block);
extern void deleteunreachableblocks(void);
extern void appendpcode(PCodeBlock* block, PCode* pcode);
extern void deletepcode(PCode* pcode);
extern void insertpcodebefore(PCode* anchor, PCode* pcode);
extern void prependpcode(PCodeBlock* block, PCode* pcode);
extern void insertpcodeafter(PCode* anchor, PCode* pcode);
extern void setpcodeflags(UInt64 flags);
extern SInt32 assignpcodeoffsets(void);
extern void computedepthfirstordering(void);
extern PCodeBlock* insertblockbefore(PCodeBlock* block);
extern PCLink* linkblocks(PCodeBlock* from, PCodeBlock* to);
extern void unlinkblocks(PCodeBlock* from, PCodeBlock* to);

#ifdef __cplusplus
}
#endif

#endif
