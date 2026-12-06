#ifndef ARM_INLINEASMARM_H
#define ARM_INLINEASMARM_H

#include "compiler/common.h"
#include "compiler/CInt64.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)

// b137's assembler statement: what InlineAsmARM.c's format interpreter (0x524670) makes of one
// instruction or directive, kept in an ST_ASM statement's expr. b137 lays it out in 0x10 bytes and
// 0xE per operand (opcode +0, cond +4, addressing mode +8, directive +0xC, flags +0xD, argcount
// +0xE, operands +0x10); the native keeps its own layout and reports the pointers in it by offsetof
// (InlineAsm_GetObjectRefs)
enum {
    ARMAsmOpnd_Imm = 1, // a constant
    ARMAsmOpnd_Reg = 2, // a register, or a register variable (object)
    ARMAsmOpnd_GlobalObj = 3, // an object's address, with an offset
    ARMAsmOpnd_LocalObj = 4, // a local object's address, with an offset
    ARMAsmOpnd_Lab = 5, // a label
    ARMAsmOpnd_LabDiff = 6 // the difference of two labels, with an offset
};

typedef struct ARMAsmOperand {
    UInt8 type; // +0x0: ARMAsmOpnd_
    UInt8 negated; // +0x1
    union {
        CInt64 imm; // +0x2
        struct {
            SInt32 num; // +0x2
            struct Object* object; // +0x6: the register variable
            SInt16 effect; // +0xA: 1 read, 2 written
            SInt16 rclass; // +0xC: -1: a special or coprocessor register
        } reg;
        struct {
            SInt32 offset; // +0x2
            struct Object* obj; // +0x6
        } obj;
        struct {
            struct CLabel* label; // +0x2
        } lab;
        struct {
            struct CLabel* label1; // +0x2
            struct CLabel* label2; // +0x6
            SInt32 offset; // +0xA
        } labdiff;
    } u;
} ARMAsmOperand;

typedef struct ARMInlineAsm {
    SInt32 opcode; // +0x0: the PCode opcode (1 for the .align directive)
    SInt32 cond; // +0x4: ARMCond
    SInt32 addrmode; // +0x8: the PCode's addressing mode (PCode.unk2B)
    UInt8 directive; // +0xC
    UInt8 flags; // +0xD: ARMAsmFlag_
    SInt16 argcount; // +0xE
    ARMAsmOperand args[1]; // +0x10
} ARMInlineAsm;

#pragma pack(pop)

#define ARMINLINEASM_SIZE(n) \
    ((SInt32)((size_t)&((ARMInlineAsm*)0)->args[0] + (n) * sizeof(ARMAsmOperand)))

enum {
    ARMAsmFlag_Volatile = 0x40,
    ARMAsmFlag_Call = 0x80
};

// InlineAsm.c (0x4E1340..0x4E2460)
extern UInt8 volatileasm; // 0x5ED9E0
extern Boolean InlineAsm_gccmode_arm; // 0x6464AA
extern void InlineAsm_Assemble(Boolean gccmode, Boolean isvolatile);
extern short InlineAsm_Lex(void);
extern CInt64 InlineAsm_Int64Expression(void);
extern SInt32 InlineAsm_ConstantExpression(void);
extern void InlineAsm_ScanFunction(volatile short endToken);
extern void InlineAsm_DefineLabelARM(HashNameNode* name);

// InlineAsmTables.c (0x595D60..0x596000): the mnemonics, by name, with the opcodes each can be
typedef struct ARMAsmMnemonic {
    struct ARMAsmMnemonic* next;
    char* name;
    SInt32 cap;
    SInt32 count;
    SInt32* opcodes;
    SInt32* conds;
    SInt32* flags;
} ARMAsmMnemonic;

extern void InlineAsm_InitMnemonics(void);
extern void InlineAsm_InsertMnemonic(char* name, SInt32 opcode);
extern void InlineAsm_InsertMnemonicCond(char* name, SInt32 opcode, SInt32 cond, SInt32 flag);
extern ARMAsmMnemonic* InlineAsm_LookupMnemonic(char* name);

// InlineAsmARM.c (0x521D60..0x5263C0)
extern void InlineAsm_InitializeARM(void);
extern void InlineAsm_ScanDirective(void);
extern void InlineAsm_ScanInstruction(void);
extern void InlineAsm_TranslateStatement(Statement* stmt);
extern char* func_00481FE0(ARMInlineAsm* ia); // 0x526530: the record's mnemonic
extern void Assembler(Object* func); // 0x4F3FD0: an asm function

#ifdef __cplusplus
}
#endif

#endif
