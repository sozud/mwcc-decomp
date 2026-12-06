#ifndef ARM_PCODEINFO_H
#define ARM_PCODEINFO_H

#include "arm/Opcodes.h"
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// b137 builds with 2-byte packing (MWCC_ARM: the PSP 3.0.1 headers' natural alignment does not apply)
#pragma pack(push, 2)

// one PCode opcode: opcodeinfo[op] (0x5E7774, 28 bytes each)
typedef struct OpcodeInfo {
    const char* name; // +0x00 mnemonic; %s takes the condition (condnames)
    const char* format; // +0x04 operand format ("=Rd,Rn,s")
    SInt32 maxOperands; // +0x08 operands the format can produce
    SInt32 size; // +0x0C bytes it assembles to: 4 (ARM), 2 (Thumb), 8 (a pair)
    UInt32 insn; // +0x10 encoding with the operand fields zero
    UInt32 flags; // +0x14 fIsBranch, ...
    UInt32 flags2; // +0x18 fCanSetCC, ...
} OpcodeInfo;

#pragma pack(pop)

// OpcodeInfo.flags (as the PowerPC back end names the same bits; others stay unnamed)
enum {
    fIsBranch = 1,
    fIsRead = 2,
    fIsWrite = 4,
    fIsCall = 8,
    fIsMove = 0x10,
    fCommutative = 0x2000
};

// OpcodeInfo.flags2: PCodeInfo.c's flag names, in order from the top bit
enum {
    fCanSetCC = 0x80000000,
    fHasCond = 0x40000000,
    fByte = 0x20000000,
    fHalf = 0x10000000,
    fWord = 0x08000000
};

// ARM condition codes (condnames, 0x5EB78C: "eq" ... "le", "" for always, "nv")
typedef enum ARMCond {
    COND_EQ,
    COND_NE,
    COND_HS,
    COND_LO,
    COND_MI,
    COND_PL,
    COND_VS,
    COND_VC,
    COND_HI,
    COND_LS,
    COND_GE,
    COND_LT,
    COND_GT,
    COND_LE,
    COND_AL,
    COND_NV
} ARMCond;

extern OpcodeInfo opcodeinfo[OPCODE_MAX];

#ifdef __cplusplus
}
#endif

// the branch target helpers (0x501BE0..0x501CC0)
extern PCodeArg* pcode_branchtarget(PCode* pcode);
extern void pcode_setbranchtarget(PCode* pcode, PCodeLabel* label);
extern PCode* pcode_makebranch(PCodeLabel* label);
extern Boolean pcode_hasbranchtarget(PCode* pcode);

#endif
