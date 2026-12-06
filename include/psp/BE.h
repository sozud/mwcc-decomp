#include "compiler/mwcc_core.h"
#ifndef PSP_BE_H
#define PSP_BE_H

#include "compiler/common.h"
#if MWCC_OLD
#include "psp/OpcodesB52.h"
#endif
#include <stddef.h>
#include "psp/ObjGen.h"

// MIPS backend records of mwccpsp 3.0.1, modelled as far as the decompiled
// code reads them.

// The register classes. 3.0.1 loops over them with a variable of this
// minimal enum type, which is a signed byte because of the -1 member; that
// is why such loops keep their entry test.
typedef enum RegClass301 {
    RC301_NONE = -1,
    RC301_GPR,
    RC301_FPR,
    RC301_HILO,
    RC301_CLASS3,
    RC301_CLASS4,
    RC301_CLASS5,
    RC301_CLASS6,
    RC301_MAX
} RegClass301;

// 1 << n as x86 computes it (the count taken mod 32; register masks shift by
// VFPU register numbers up to 127)
#if MWCC_OLD
#include <stdio.h>
#include <stdlib.h>
#define BE_TRACE(args) \
    do { \
        if (getenv("MWCCPSP_TRACE")) { \
            fprintf args; \
        } \
    } while (0)

// TRACE_PCODE(label): every block's instructions after a pass (BETrace.c)
extern void BE_TracePCode(char* label);
#define TRACE_PCODE(label) BE_TracePCode(label)

// 1 << n as x86 computes it (the count taken mod 32; register masks shift by
// VFPU register numbers up to 127)
#endif
#if MWCCPSP_NATIVE
#define BIT32(n) (1 << ((n) & 31))
#define SHR32(x, n) ((x) >> ((n) & 31))
#else
#define BIT32(n) (1 << (n))
#define SHR32(x, n) ((x) >> (n))
#endif

// An integer field that also holds pointers: 32 bits in 3.0.1, pointer-sized
// natively (the matching build's code is the same either way)
#if MWCCPSP_NATIVE
typedef long PtrInt;
#else
typedef SInt32 PtrInt;
#endif

// the opcode parameter of mips.c's instruction makers: b95's are int (they pass a UInt16 opcode
// on without extending it; the other units' declarations keep UInt16), b119's UInt16
#if PS2_BEFORE(103)
typedef int MipsOp;
#else
typedef UInt16 MipsOp;
#endif
// vformatpcode's (func_00490400) opcode: signed in b95
#if PS2_BEFORE(103)
typedef SInt16 FormatOp;
#else
typedef UInt16 FormatOp;
#endif

// number of back-end opcodes (data_006115F8[]): mwccps2 b210 has fewer
// (no VFPU); BE_EncodeAll compares against 0x40A where mwccpsp has 0x518
// 2.3.3 numbers its opcodes on its own (tools/mwccps2/b233/re/gen_op233.py pairs its table, built
// at 0x48A600, with ours by name): ours less nop.bl (0xBB), less 0x28 numbers ours leaves free at
// 0x126..0x14D, less two macros (l.s 0x461, s.s 0x484). OP233(n) is 2.3.3's number for our n; an
// opcode 2.3.3 lacks gets a number outside its range. The matching build writes every opcode literal
// with it (PS2_OP, OPC, MACRO_OP); the native keeps our numbering and table (and translates for its
// scheduler through op233_of[], src/psp/backend/OpMap233.c).
#if OLD_IS(OLD_233) && !MWCCPSP_NATIVE
#define B233_OPS 1
#define OP233(n) \
    ((n) < 0xBB         ? (n) \
         : (n) == 0xBB  ? 0x7E00 + (n) \
         : (n) < 0x14E  ? (n) - 1 \
         : (n) < 0x40A  ? (n) - 0x29 \
         : (n) < 0x461  ? (n) - 0x4D \
         : (n) == 0x461 ? 0x7E00 + (n) \
         : (n) < 0x484  ? (n) - 0x4E \
         : (n) == 0x484 ? 0x7E00 + (n) \
         : (n) < 0x4AF  ? (n) - 0x4F \
                        : (n))
#else
#define B233_OPS 0
#endif
#if B233_OPS
#define BE_NUM_OPCODES 0x3BD // 2.3.3: its macros start here (0x48A550's first)
#elif PS2_BEFORE(95)
#define BE_NUM_OPCODES 0x3BD // b87: 0x36 fewer than b95 (OpcodeTablePS2B87.c)
#elif PS2_BEFORE(103)
#define BE_NUM_OPCODES 0x3F3 // b95: 0x16 fewer than b103/b119 (OpcodeTablePS2B95.c)
#elif PS2_BEFORE(120)
#define BE_NUM_OPCODES 0x409 // b119 has no nop.bl (0xBB)
#elif MWCCPS2
#define BE_NUM_OPCODES 0x40A
#else
#define BE_NUM_OPCODES 0x518
#endif
// b119 has no nop.bl (b145/b210 0xBB): every real opcode above it is one
// lower; tools/mwccps2/re/b119_ops.py writes such literals as PS2_OP(n)
#if PS2_BEFORE(103)
// b95 (tools/mwccps2/b95/re/opnames.py): b119's numbers below 0x3E5 stay; b119's 0x3E5..0x408
// are empty slots (nothing defines them in any PS2 build), where b95 defines madd .. wait
// (0x3E5..0x3EE), so they map to unique numbers no opcode has; from 0x409 on b95 is 0x16 lower
#define PS2_OP_B119_B95(m) ((m) < 0x3E5 ? (m) : (m) >= 0x409 ? (m) - 0x16 : 0x7E00 + (m))
#if PS2_BEFORE(95)
// b87 (tools/mwccps2/b87/opnames.py): b95's numbers below 0x125 stay; b95's empty slots
// 0x125..0x14C are gone, so 0x14D..0x3E4 sit 40 lower; b87 has none of b95's madd .. wait
// (0x3E5..0x3EE) nor the empty slots up to 0x3F2 (they map to unique numbers no opcode has), and
// from 0x3F3 (the macros) on b87 is 0x36 lower
#define PS2_OP_B95(m) \
    ((m) < 0x125       ? (m) \
         : (m) < 0x14D ? 0x7C00 + (m) \
         : (m) < 0x3E5 ? (m) - 40 \
         : (m) < 0x3F3 ? 0x7D00 + (m) \
                       : (m) - 0x36)
#define PS2_OP_B119(m) PS2_OP_B95(PS2_OP_B119_B95(m))
#else
#define PS2_OP_B95(m) (m)
#define PS2_OP_B119(m) PS2_OP_B119_B95(m)
#endif
#define PS2_OP(n) PS2_OP_B119((n) > 0xBB ? (n) - 1 : (n))
#elif PS2_BEFORE(120)
#define PS2_OP_B119(m) (m)
#define PS2_OP(n) ((n) > 0xBB ? (n) - 1 : (n))
#elif B233_OPS
#define PS2_OP(n) OP233(n)
#else
#define PS2_OP(n) (n)
#endif
// OPC(x): an opcode literal in this tree's numbering, written as the build numbers it
#if B233_OPS
#undef OPC
#define OPC(x) OP233(x)
#elif !defined(OPC)
#define OPC(x) (x)
#endif
// macro opcodes are numbered right after the real ones (mwccpsp's 0x518+k is
// mwccps2's 0x40A+k); tools/mwccps2/re/macro_ops.py writes them this way
#if B233_OPS
#define MACRO_OP(k) \
    (((k) >= 0x9B && (k) <= 0xA2) ? 0x7F00 + (k) : OP233(0x40A + (k) - ((k) >= 0xA3 ? 8 : 0)))
#elif MWCCPS2
// b210 lacks mwccpsp's eight VFPU load/store macros 0x9B..0xA2 (lv.s ..
// lvi.s), so .start (0xA3) and everything after it come 8 earlier
// b210 has no VFPU macros (mwccpsp 0x9B..0xA2): they map outside the opcode
// range (unique case labels that never match); later macros sit 8 lower
#define MACRO_OP(k) \
    (((k) >= 0x9B && (k) <= 0xA2) ? 0x7F00 + (k) : BE_NUM_OPCODES + (k) - ((k) >= 0xA3 ? 8 : 0))
#else
#define MACRO_OP(k) (BE_NUM_OPCODES + (k))
#endif
// entries in the opcode table (real + macro): b210 0x4AF, mwccpsp 0x5C5
// (regressvaluestate's bound); the last macros count from the end
#if B233_OPS
#define BE_NUM_OPDEFS 0x460 // 2.3.3 (LocalCSE's opvalue[], killallCSEs' bound)
#elif PS2_BEFORE(95)
#define BE_NUM_OPDEFS 0x462 // b87 (0x36 fewer than b95)
#elif PS2_BEFORE(103)
#define BE_NUM_OPDEFS 0x498 // b95 (the initializer's memset: 0x3720 words)
#elif PS2_BEFORE(120)
#define BE_NUM_OPDEFS 0x4AE
#elif MWCCPS2
#define BE_NUM_OPDEFS 0x4AF
#else
#define BE_NUM_OPDEFS 0x5C5
#endif

// registers per class in the register tables (data_0060EF70[class][...]):
// mwccpsp sizes them for the VFPU's 128; mwccps2 b210 indexes rows of 32
// (func_00462090: shl 5 where mwccpsp has shl 7)
#if MWCCPS2
#define BE_MAX_CLASS_REGS 32
#else
#define BE_MAX_CLASS_REGS 128
#endif

// An instruction operand. A constant is a CInt64 {hi, lo} in value/value2.
// 3.0.1 also keeps pointers in them: a label in value (kind 6), the object of
// a memory operand or the peephole's defining instruction in value2. The
// native build gives the pointers their own fields (value/value2 keep a
// truncated copy, so tests and comparisons behave as before); use the MOP_
// macros, which are the old accesses in the matching build.
// MWCCPS2_B233_OPS301: a side build with 3.0.1's operand (source-only tests)
#if OLD_IS(OLD_233) && !MWCCPS2_B233_OPS301
// 2.3.3 (as b69, whose LocalCSE.c reads it so): kind, class, then a union at
// +2 (a register's flags +2 and number +4, an immediate or label word +2, a
// memory operand's offset +2 and object +6, a 64-bit constant {hi, lo} +2)
// and a word at +0xA: 0xE bytes (func_00461E40 0x494280 steps by 0xE and
// reads kind +0, class +1, flags +2, reg +4). value/value2 are the word and
// the constant's low half / the object, so 3.0.1's names still apply; flags
// overlap value
#pragma pack(push, 2)
typedef struct MOperand {
    UInt8 kind;
    char rclass;
    union {
        struct {
            UInt16 flags;
            SInt16 reg;
        };
        struct {
            SInt32 value;
            union {
                SInt32 value2;
                SInt32 value_mid[1]; // b210's 128-bit low word: the low half here
            };
        };
        void* ptr;
    };
    SInt32 unk0C; // +0xA
} MOperand;
#pragma pack(pop)
#else
typedef struct MOperand {
    UInt8 kind; // 0 register, 2 immediate, 4, 6 label
    char rclass; // register operands: class (signed in 3.0.1)
    UInt16 flags; // 0x4000: second register of a pair; 0x100/0x200/0x400 select a variant
    union {
        SInt32 value; // immediate (a constant's high word)
        SInt16 reg; // register number
#if !MWCCPSP_NATIVE
        void* ptr; // kind 6: the label (MPCodeLabel*)
#endif
    };
#if OLD_IS(OLD_233)
    // OPS301 side build: 2.3.3's CInt64 is 64-bit, so a constant's low word
    // is value2 (value_mid[0], as in the 0xE layout; value_mid[1] is unk0C)
    union {
        struct {
            SInt32 value2;
            SInt32 unk0C;
        };
        SInt32 value_mid[2];
    };
#else
    SInt32 value2; // a constant's low word; memory operands: the object
    SInt32 unk0C;
#endif
#if MWCCPS2 && !OLD_IS(OLD_233)
    // mwccps2 b210: 128-bit constants; the operand is 0x18 bytes (a block's
    // operands step by 0x18: func_0048FAE0) and value2 stays at +8
    // (func_00490400). What the two extra words hold is unverified.
    SInt32 value_mid[2];
#endif
#if MWCCPSP_NATIVE
    void* ptr; // kind 6: the label
    void* obj; // the object (kind 4) or defining instruction
#endif
} MOperand; // 0x10
#endif

#if MWCCPSP_NATIVE
#define MOP_OBJ(op) ((op).obj)
#define MOP_SETOBJ(op, o) ((op).obj = (void*)(o), (op).value2 = (SInt32)(long)(o))
#define MOP_SETLABEL(op, l) ((op).ptr = (void*)(l), (op).value = (SInt32)(long)(l))
#else
#define MOP_OBJ(op) ((void*)(op).value2)
#define MOP_SETOBJ(op, o) ((op).value2 = (SInt32)(o))
#define MOP_SETLABEL(op, l) ((op).ptr = (void*)(l))
#endif

// A value for the code generator: a register, a memory location or a
// constant (VReg.c; 2.4.7's Operand).
#if OLD_IS(OLD_233)
#pragma pack(push, 2)
#endif
typedef struct VOperand {
    UInt8 kind; // 0 integer register, 1 FP register, 2/4 memory, 3 constant, 5 coprocessor 2
    UInt8 pad01;
    UInt16 reg; // +0x02
    UInt16 regHi; // +0x04: second register of a pair
    UInt8 pad06[2];
    SInt32 offset; // +0x08
    CInt64 imm; // +0x0C
    PtrInt object; // +0x14: Object*
    PtrInt unk18; // +0x18: bitfield type (TypeBitfield*)
    UInt32 flags; // +0x1C: 0x80 must be loaded
#if OLD_IS(OLD_233)
    SInt16 sel; // 2.3.3: the operand is 0x22 bytes (func_004C3BA0 0x4935D0 clears and copies 0x22)
#elif MWCCPS2
    SInt32 sel; // b210 +0x28: __sel's element (n + 1) / 0 for __fixed__8x8_vector
#else
    UInt8 pad20[4];
#endif
} VOperand; // 0x24
#if OLD_IS(OLD_233)
#pragma pack(pop)
#endif

typedef struct MPCode {
    struct MPCode* next;
    struct MPCode* prev; // +0x04
    struct MPCodeBlock* block; // +0x08
    UInt32 flags; // +0x0C; 0x4000000: target is one instruction further;
#if MWCC_OLD_LATE
    // 0x100000: alignment directive; 0x40000000: emit last in block
    SInt32 useID; // +0x10: the first of its uses (UseDefChains)
    SInt32 defID; // +0x14: the first of its definitions
#endif
#if !MWCC_OLD
    // 0x100000: alignment directive; 0x40000000: emit last in block
    SInt32 useID; // +0x10: the first of its uses (UseDefChains)
    SInt32 defID; // +0x14: the first of its definitions
#endif
    struct Alias* alias; // +0x18: memory operand's alias
    SInt32 offset; // +0x1C: byte offset in the function
    SInt32 unk20; // +0x20: copied from the neighbour on insertion
    SInt32 unk24; // +0x24: likewise
    UInt16 op; // +0x28
    SInt16 argcount; // +0x2A
#if !MWCC_OLD
    UInt8 unk2C[4];
    UInt32 word; // +0x30: the encoded instruction
#endif
#if !MWCC_OLD_LATE
    struct Object* relobj; // +0x34: object a relocation refers to
#endif
#if MWCC_OLD
    UInt32 word; // +0x28
#if MWCC_OLD_LATE
    struct Object* relobj; // +0x34: object a relocation refers to
#endif
#endif
    SInt32 unk38; // +0x38: relocation kind (1, 5 hi, 6 lo, 7/8 $gp, ...)
    struct MPCode* pair; // +0x3C: the lui of a hi/lo pair
    MOperand args[1]; // +0x40
} MPCode;

// bytes for an instruction with n operands (0x40 + n * 0x10 in 3.0.1)
#define PCODE_SIZE(n) (offsetof(MPCode, args) + (n) * sizeof(MOperand))

// A control-flow edge; edges are also chained in a hash table on
// (from, to) (PCode.c).
typedef struct MPBlockLink {
    struct MPBlockLink* hashnext; // +0x00
    struct MPBlockLink* next; // +0x04: next successor edge of `from`
    struct MPBlockLink* nextpred; // +0x08: next predecessor edge of `block`
    struct MPCodeBlock* from; // +0x0C
    struct MPCodeBlock* block; // +0x10: the destination
    SInt32 index; // +0x14
    UInt16 hash; // +0x18
    UInt16 flags; // +0x1A
} MPBlockLink; // 0x1C

typedef struct MPCodeLabel {
    struct MPCodeLabel* next; // +0x00: next label of the block
    struct MPCodeBlock* block; // +0x04: or, unresolved, the pending branches
    UInt16 resolved; // +0x08
    UInt16 index; // +0x0A
} MPCodeLabel; // 0x0C

// A branch to a label that has no block yet.
typedef struct MPPendingBranch {
    struct MPPendingBranch* next;
    struct MPCodeBlock* from;
    UInt16 flags;
} MPPendingBranch; // 0x0C

typedef struct MPCodeBlock {
    struct MPCodeBlock* next;
    struct MPCodeBlock* prev; // +0x04
    MPCodeLabel* labels; // +0x08
    MPBlockLink* predecessors; // +0x0C
    MPBlockLink* successors; // +0x10
    MPCode* first; // +0x14
    MPCode* last; // +0x18
    SInt32 number; // +0x1C
    SInt32 unk20; // +0x20: -1 when made
    SInt32 codeoffset; // +0x24
    SInt32 weight; // +0x28: loop-nesting weight
    SInt16 pcodecount; // +0x2C
    UInt16 flags2E; // +0x2E: 8 cleared whenever the code changes
} MPCodeBlock;

extern MPCodeBlock* data_00624FD0; // pcbasicblocks: blocks of the function being emitted
extern MPCodeBlock* data_006246B4; // pclastblock
extern SInt32 data_00624D40; // pcblockcount
extern SInt32 data_0062478C; // pcloopweight
extern MPCodeBlock** data_00625418; // depthfirstordering

// PCode.c
extern void initpcode(void);
extern MPCode* makepcode(VarArgShort op, ...);
extern void emitpcode(VarArgShort op, ...);
extern MPCode* copypcode(MPCode* pc);
extern MPCodeLabel* makepclabel(void);
extern MPCodeBlock* makepcblock(void);
extern void pclabel(MPCodeBlock* block, MPCodeLabel* label);
extern void pcbranch(MPCodeBlock* block, MPCodeLabel* label, UInt16 flags);
extern void deleteblock(MPCodeBlock* block);
extern void deleteunreachableblocks(void);
extern void appendpcode(MPCodeBlock* block, MPCode* pc);
extern void deletepcode(MPCode* pc);
extern void insertpcodebefore(MPCode* anchor, MPCode* pc);
extern void insertpcodeafter(MPCode* anchor, MPCode* pc);
extern void setpcodeflags(UInt32 flags);
extern void computedepthfirstordering(void);
extern MPBlockLink* linkblocks(MPCodeBlock* from, MPCodeBlock* to);
extern void unlinkblocks(MPCodeBlock* from, MPCodeBlock* to);

typedef struct BlockLiveness {
    UInt32* use; // read before written in the block
    UInt32* def; // written in the block
    UInt32* livein;
    UInt32* liveout; // +0x0C
} BlockLiveness; // 0x10

typedef struct ClassLiveness {
    SInt32 n; // registers in the class
    BlockLiveness* blocks; // by MPCodeBlock.number
    UInt32* current; // scratch: live set while walking a block
} ClassLiveness; // 0x0C

extern ClassLiveness data_0062541C[7];

#if MWCC_OLD_011126_LINE
// 011126 0x57AB9C (CodeGen.c): the quadword-class locals and quadword-class pointer locals
// that func_00438160 gives a VU0 (class 5) register, each with its own VarInfo
typedef struct B011126QuadLocal {
    struct B011126QuadLocal* next;
    VarInfo* vi;
    Object* obj;
} B011126QuadLocal;
extern B011126QuadLocal* b011126_quadlocals;
extern SInt16 b011126_QuadLocalReg(Object* obj); // 011126 0x499360
extern Boolean b011126_IsQuadwordClassPointerLocal(Object* obj); // 011126 0x499320
#endif

#endif
