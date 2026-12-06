#include "compiler/mwcc_core.h"
// mwccarm b137's InlineAsmARM.c (0x521D60..0x5263C0): the ARM half of the inline assembler. It
// scans an asm statement's directives and instructions into records (ARMInlineAsm) by the opcode
// table's operand formats, and turns each record into PCode when the function is generated. Its
// set-up (0x522050) fills the mnemonic table (InlineAsmTables.c) and the register names. Also here:
// the asm function's driver (b137's Assembler, 0x4F3FD0, FuncLevelAsm) and its cleanup (0x4F40F0).
#include "arm/CMiddleLayer.h"
#include "arm/CodeGen.h"
#include "arm/InlineAsmARM.h"
#include "arm/ObjGen.h"
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "arm/DWARF2.h"
// compiler/InlineAsm.h (through InlineAsmRegisters.h) includes the PowerPC's compiler/PCodeInfo.h,
// whose OpcodeInfo clashes with the ARM one; nothing it declares is needed here
#define COMPILER_PCODEINFO_H
#include "compiler/InlineAsmRegisters.h"
#include "compiler/InlineAsm.h"
#include "compiler/Alias.h"
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CompilerTools.h"
#include "compiler/Registers.h"
#include "compiler/objects.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include <ctype.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int is_rotated_imm8(UInt32 value);
extern int ispowerof2(SInt32 value);
extern char* opcodename(SInt16 op, UInt8 cond);
extern void pcsetmemoperand(PCode* pcode, PCodeArg* arg, Object* obj, SInt32 offset);
extern void pclabel(PCodeBlock* block, PCodeLabel* label);
extern SInt32 b137_func_004F3FA0(Object* obj); // StackFrame.c: a local's register, or -1
extern Boolean b137_func_00449950(struct SourcePos* pos); // CParser_IsPosSet
extern void b137_func_004F9090(struct SourcePos* pos); // PCode.c: the position of what follows
extern void b137_func_00521D00(short code, ...); // BackEndErrors.c: a back end error
extern void* b137_func_004E5910(void); // GCCInlineAsm.c: the operand of a %n (not decompiled)
extern void call_register_operands(Object* func, PCode* pcode, UInt32* regmask); // CodeGenStmts.c
extern Boolean CPrep_SetInAssembler(Boolean on);
extern void ExpandIR_Dump(Statement* stmt, Object* func);
extern Object* b137_data_0063A7B0; // the function being generated
extern Boolean b137_data_0063D59B; // PCode is allocated with lalloc
extern Boolean b137_data_0063D59C; // the IR dump
extern Boolean b137_data_006463A3; // fatal errors: no more data is emitted
extern UInt8 b137_data_006463A5;
extern struct CodeGenFunction b137_data_0063D3DE;

extern int backtracking; // InlineAsm.c
extern jmp_buf backtrack;

SInt32 b137_data_0063BB88; // the asm function's .frame directive (nothing reads it)
SInt32 b137_data_0063A710; // the asm function's .param size (nothing reads it)
static char mnemonic_buffer[16]; // 0x627ED0
static SInt32 current_opcode; // 0x627EE4: the opcode the format interpreter is filling
static SInt32 replacement_opcode; // 0x627EE0: the opcode an immediate's complement makes it, or -1

typedef struct CondSuffix {
    char* suffix;
    SInt32 cond;
} CondSuffix;

// 0x5EDA56: the condition suffixes of an ARM instruction ("" is AL)
static CondSuffix arm_suffixes[] = {{"eq", 0},  {"ne", 1},  {"hs", 2},  {"lo", 3},  {"mi", 4},
                                    {"pl", 5},  {"vs", 6},  {"vc", 7},  {"hi", 8},  {"ls", 9},
                                    {"ge", 10}, {"lt", 11}, {"gt", 12}, {"le", 13}, {"al", 14},
                                    {"nv", 15}, {"cc", 3},  {"cs", 2},  {"", 14},   {NULL, 0}};

// 0x5EDAF6: those of a Thumb instruction (a conditional branch)
static CondSuffix thumb_suffixes[] = {
    {"eq", 0},
    {"ne", 1},
    {"hs", 2},
    {"lo", 3},
    {"mi", 4},
    {"pl", 5},
    {"vs", 6},
    {"vc", 7},
    {"hi", 8},
    {"ls", 9},
    {"ge", 10},
    {"lt", 11},
    {"gt", 12},
    {"le", 13},
    {"cc", 3},
    {"cs", 2},
    {NULL, 0}
};

// 0x5EDE82, 0x5EDE87: the addressing mode of a shifted register operand, by shift (LSL, LSR,
// ASR, ROR) and amount: an immediate, or a register
static const UInt8 shift_imm_modes[5] = {0, 3, 5, 7, 9};
static const UInt8 shift_reg_modes[5] = {0, 4, 6, 8, 10};
// 0x5EDE8C: a word offset's scaled register mode, by sign and shift
static const UInt8 offset_shift_modes[10] = {0, 15, 17, 19, 21, 0, 16, 18, 20, 22};

static const char end_of_format[2] = {0, 0}; // 0x5EDA51

static void gcc_operand_unported(void) {
    b137_func_004E5910();
    CError_Internal("InlineAsmARM.c", 0);
}

// the register test of 0x521E60, 0x5232D0 and 0x5233D0: an integer, float, enum or pointer of up
// to a word, or a 4-byte member pointer
static Boolean register_type(Type* type) {
    switch (type->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEENUM:
        case TYPEPOINTER:
            return type->size <= 4;
        case TYPEMEMBERPOINTER:
            return type->size == 4;
    }
    return FALSE;
}

// 0x521D60: a shift's name: 1 LSL, 2 LSR, 3 ASR, 4 ROR, 5 RRX, or 0
static UInt8 shift_kind(char* name) {
    if (!strcmp(name, "LSL")) {
        return 1;
    }
    if (!strcmp(name, "LSR")) {
        return 2;
    }
    if (!strcmp(name, "ASR")) {
        return 3;
    }
    if (!strcmp(name, "ROR")) {
        return 4;
    }
    if (!strcmp(name, "RRX")) {
        return 5;
    }
    if (!strcmp(name, "lsl")) {
        return 1;
    }
    if (!strcmp(name, "lsr")) {
        return 2;
    }
    if (!strcmp(name, "asr")) {
        return 3;
    }
    if (!strcmp(name, "ror")) {
        return 4;
    }
    if (!strcmp(name, "rrx")) {
        return 5;
    }
    return 0;
}

// 0x521E60: the register variables (arguments, then locals) are register names
static void insert_register_variables(void) {
    ObjectList* list;
    Object* obj;

    for (list = arguments; list; list = list->next) {
        obj = list->object;
        if (obj->sclass == TK_REGISTER && register_type(obj->type)) {
            InlineAsm_InsertRegister(obj->name->name, 0, 0, obj);
        }
    }
    for (list = locals; list; list = list->next) {
        obj = list->object;
        if (obj->sclass == TK_REGISTER && register_type(obj->type)) {
            InlineAsm_InsertRegister(obj->name->name, 0, 0, obj);
        }
    }
}

// 0x521F20: the mnemonics of opcodes first..last; a conditional one is entered with each suffix
static void insert_mnemonics(SInt16 first, SInt16 last) {
    SInt16 op;
    CondSuffix* s;

    for (op = first; op <= last; op++) {
        if (opcodeinfo[op].flags2 & 0x40000000) {
            for (s = copts.thumb ? thumb_suffixes : arm_suffixes; s->suffix; s++) {
                snprintf(mnemonic_buffer, sizeof(mnemonic_buffer), opcodeinfo[op].name, s->suffix);
                InlineAsm_InsertMnemonicCond(mnemonic_buffer, op, s->cond, 0);
            }
        } else {
            InlineAsm_InsertMnemonic((char*)opcodeinfo[op].name, op);
        }
    }
}

static void insert_registers(char** names, int count, RegClass rclass) {
    int i;

    for (i = 0; i < count; i++) {
        InlineAsm_InsertRegister(names[i], rclass, i, NULL);
    }
}

static char* names_r[16] = {
    "r0",
    "r1",
    "r2",
    "r3",
    "r4",
    "r5",
    "r6",
    "r7",
    "r8",
    "r9",
    "r10",
    "r11",
    "r12",
    "r13",
    "r14",
    "r15"
};
static char* names_R[16] = {
    "R0",
    "R1",
    "R2",
    "R3",
    "R4",
    "R5",
    "R6",
    "R7",
    "R8",
    "R9",
    "R10",
    "R11",
    "R12",
    "R13",
    "R14",
    "R15"
};
static char* names_apcs[16] = {
    "a1", "a2", "a3", "a4", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8", "ip", "sp", "lr", "pc"
};
static char* names_APCS[16] = {
    "A1", "A2", "A3", "A4", "V1", "V2", "V3", "V4", "V5", "V6", "V7", "V8", "IP", "SP", "LR", "PC"
};
static char* names_c[16] = {
    "c0",
    "c1",
    "c2",
    "c3",
    "c4",
    "c5",
    "c6",
    "c7",
    "c8",
    "c9",
    "c10",
    "c11",
    "c12",
    "c13",
    "c14",
    "c15"
};
static char* names_d[16] = {
    "d0",
    "d1",
    "d2",
    "d3",
    "d4",
    "d5",
    "d6",
    "d7",
    "d8",
    "d9",
    "d10",
    "d11",
    "d12",
    "d13",
    "d14",
    "d15"
};
static char* names_s[32] = {"s0",  "s1",  "s2",  "s3",  "s4",  "s5",  "s6",  "s7",
                            "s8",  "s9",  "s10", "s11", "s12", "s13", "s14", "s15",
                            "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23",
                            "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31"};
static char* names_acc[8] = {"acc0", "acc1", "acc2", "acc3", "acc4", "acc5", "acc6", "acc7"};

// 0x522050: the assembler set up for a statement or function: the mnemonics of the target's
// instruction sets, and the register names
void InlineAsm_InitializeARM(void) {
    volatileasm = TRUE;
    CError_Init();
    InlineAsm_InitMnemonics();
    if (copts.thumb) {
        insert_mnemonics(0x1C9, 0x21C);
        if (copts.processorfeatures & 0x40000000) {
            insert_mnemonics(0x21D, 0x21F);
        }
        if (copts.processorfeatures & 0x8000000) {
            insert_mnemonics(0x220, 0x228);
        }
    } else {
        insert_mnemonics(0x6B, 0xFD);
        if (copts.processorfeatures & 0x40000000) {
            insert_mnemonics(0xFE, 0x108);
        }
        if (copts.processorfeatures & 0x8000000) {
            insert_mnemonics(0x109, 0x173);
        }
        if ((UInt8)(copts.fpu - 2) <= 1) {
            insert_mnemonics(0x174, 0x1C4);
        }
        if (copts.fpu == 3) {
            insert_mnemonics(0x1C5, 0x1C8);
        }
        if (copts.processorfeatures & 0x20000000) {
            insert_mnemonics(0x229, 0x241);
        }
        if (copts.processorfeatures & 0x10000000) {
            insert_mnemonics(0x242, 0x249);
        }
    }

    InlineAsm_InitializeRegisters();
    insert_registers(names_r, 16, 0);
    insert_registers(names_R, 16, 0);
    insert_registers(names_apcs, 16, 0);
    insert_registers(names_APCS, 16, 0);
    InlineAsm_InsertRegister("sb", 0, copts.pace_native_object ? 10 : 9, NULL);
    InlineAsm_InsertRegister("SB", 0, copts.pace_native_object ? 10 : 9, NULL);
    InlineAsm_InsertRegister("cpsr", (RegClass)-1, 0, NULL);
    InlineAsm_InsertRegister("spsr", (RegClass)-1, 1, NULL);
    InlineAsm_InsertRegister("CPSR", (RegClass)-1, 0, NULL);
    InlineAsm_InsertRegister("SPSR", (RegClass)-1, 1, NULL);
    insert_registers(names_c, 16, (RegClass)-1);
    insert_registers(names_d, 16, (RegClass)-1);
    insert_registers(names_s, 32, (RegClass)-1);
    InlineAsm_InsertRegister("FPSID", (RegClass)-1, 0, NULL);
    InlineAsm_InsertRegister("FPSCR", (RegClass)-1, 1, NULL);
    InlineAsm_InsertRegister("FPEXC", (RegClass)-1, 8, NULL);
    InlineAsm_InsertRegister("fpsid", (RegClass)-1, 0, NULL);
    InlineAsm_InsertRegister("fpscr", (RegClass)-1, 1, NULL);
    InlineAsm_InsertRegister("fpexc", (RegClass)-1, 8, NULL);
    if (copts.processorfeatures & 0x10000000) {
        insert_registers(names_acc, 8, (RegClass)-1);
    }
    insert_register_variables();
}

static void set_imm(ARMAsmOperand* op, SInt32 value) {
    op->type = ARMAsmOpnd_Imm;
    CInt64_SetLong(&op->u.imm, value);
}

static SInt32 get_imm(ARMAsmOperand* op) {
    return CInt64_GetULong(&op->u.imm);
}

// 0x522D00: the record of an .align directive
static ARMInlineAsm* make_align(SInt32 n) {
    ARMInlineAsm* ia = galloc(ARMINLINEASM_SIZE(1));

    memclrw(ia, ARMINLINEASM_SIZE(1));
    ia->opcode = 1;
    ia->directive = 1;
    ia->argcount = 1;
    ia->args[0].type = ARMAsmOpnd_Imm;
    CInt64_SetLong(&ia->args[0].u.imm, n);
    return ia;
}

// 0x522D40: a directive: .frame, .param, .volatile, .nonvolatile, .align, .scheduling on/off
void InlineAsm_ScanDirective(void) {
    char* name;
    SInt32 n;
    Statement* stmt;

    tk = InlineAsm_Lex();
    if (tk != TK_IDENTIFIER) {
        InlineAsm_SyntaxError(ERR_IDENTIFIER_EXPECTED);
    }
    name = tkidentifier->name;
    if (!strcmp(name, "frame")) {
        tk = InlineAsm_Lex();
        b137_data_0063BB88 = 1;
    } else if (!strcmp(name, "param")) {
        tk = InlineAsm_Lex();
        n = (InlineAsm_ConstantExpression() + 3) & ~3;
        if (n < 0 || n > 0x7FFF) {
            CError_Error(ERR_NUMBER_OUT_RANGE);
        } else if (n > b137_data_0063A710) {
            b137_data_0063A710 = n;
        }
    } else if (!strcmp(name, "volatile")) {
        tk = InlineAsm_Lex();
        volatileasm = TRUE;
    } else if (!strcmp(name, "nonvolatile")) {
        tk = InlineAsm_Lex();
        volatileasm = FALSE;
    } else if (!strcmp(name, "align")) {
        tk = InlineAsm_Lex();
        n = InlineAsm_ConstantExpression();
        if ((n != 1 && !ispowerof2(n)) || n <= 0 || n > 0x2000) {
            CError_Error(ERR_NUMBER_OUT_RANGE);
        }
        CPrep_GetFileOffsetInfo2(&cparser_fileoffset, &sourceoffset, &sourcefilepath);
        stmt = CFunc_AppendStatement(ST_ASM);
        stmt->expr = NULL;
        stmt->expr = (ENode*)make_align(n);
    } else if (!strcmp(name, "scheduling")) {
        tk = InlineAsm_Lex();
        if (tk == TK_IDENTIFIER) {
            if (!strcmp(tkidentifier->name, "on")) {
                volatileasm = FALSE;
            } else if (!strcmp(tkidentifier->name, "off")) {
                volatileasm = TRUE;
            } else {
                CError_Error(ERR_ILLEGAL_OPERAND);
            }
        } else {
            CError_Error(ERR_ILLEGAL_OPERAND);
        }
        tk = InlineAsm_Lex();
    } else {
        CError_Error(ERR_UNKNOWN_ASSEMBLER_INSTRUCTION_MNEMONIC);
    }
}

// 0x522F60: a constant in min..max, a multiple of align
static void imm_operand(ARMAsmOperand* op, SInt32 min, SInt32 max, SInt32 align) {
    SInt32 value;

    if (InlineAsm_gccmode_arm && tk == '%') {
        gcc_operand_unported();
    }
    value = InlineAsm_ConstantExpression();
    if (value < min || value > max || ((align - 1) & value)) {
        CError_Error(ERR_NUMBER_OUT_RANGE);
    }
    set_imm(op, value);
}

// x86's rotate as b137 computes it: the shift counts are taken mod 32
static UInt32 rotate_right(UInt32 value, UInt32 rot) {
    return (value >> (rot & 31)) | (value << ((32 - rot) & 31));
}

// 0x522FF0: a data processing immediate: an 8-bit value rotated by an even amount ("v" or "v, rot");
// one that can't be is complemented or negated with the opposite opcode (mov/mvn, and/bic,
// add/sub, cmp/cmn)
static void rotated_imm_operand(ARMAsmOperand* op) {
    UInt32 value;
    UInt32 rot;

    value = InlineAsm_ConstantExpression();
    if (tk == ',') {
        if (value & 0xFFFFFF00) {
            CError_Error(ERR_NUMBER_OUT_RANGE);
        }
        tk = InlineAsm_Lex();
        rot = InlineAsm_ConstantExpression();
        if ((rot & 1) || rot > 30) {
            CError_Error(ERR_NUMBER_OUT_RANGE);
        }
        value = rotate_right(value, rot);
    }

    if (!is_rotated_imm8(value)) {
        switch (current_opcode) {
            case 0x6F:
            case 0x70:
            case 0x72:
            case 0x73:
                value = ~value;
                if (!is_rotated_imm8(value)) {
                    CError_Error(ERR_NUMBER_OUT_RANGE);
                } else if (current_opcode == 0x6F) {
                    replacement_opcode = 0x72;
                } else if (current_opcode == 0x70) {
                    replacement_opcode = 0x73;
                } else if (current_opcode == 0x72) {
                    replacement_opcode = 0x6F;
                } else {
                    replacement_opcode = 0x70;
                }
                break;
            case 0x6D:
            case 0x6E:
            case 0xF3:
            case 0xF4:
                value = -value;
                if (!is_rotated_imm8(value)) {
                    CError_Error(ERR_NUMBER_OUT_RANGE);
                } else if (current_opcode == 0x6D) {
                    replacement_opcode = 0xF3;
                } else if (current_opcode == 0x6E) {
                    replacement_opcode = 0xF4;
                } else if (current_opcode == 0xF3) {
                    replacement_opcode = 0x6D;
                } else {
                    replacement_opcode = 0x6E;
                }
                break;
            default:
                CError_Error(ERR_NUMBER_OUT_RANGE);
                break;
        }
    }
    set_imm(op, value);
}

// 0x523170: an object (sym, sym.member, sym+n, sym-n) or, if allowed, a label
static Boolean symbol_operand(ARMAsmOperand* op, Boolean allowLabel) {
    IALookupResult result;

    if (tk != TK_IDENTIFIER || !InlineAsm_LookupSymbol(tkidentifier, &result)) {
        return FALSE;
    }

    if (result.object) {
        op->type = (result.object->datatype == DLOCAL) ? ARMAsmOpnd_LocalObj : ARMAsmOpnd_GlobalObj;
        op->u.obj.obj = result.object;
        op->u.obj.offset = 0;
        tk = InlineAsm_Lex();
        if (tk == '.') {
            op->u.obj.offset += InlineAsm_StructMemberOffset(result.object->type);
        }
        if (tk == '+') {
            tk = InlineAsm_Lex();
            op->u.obj.offset += InlineAsm_ConstantExpression();
        } else if (tk == '-') {
            tk = InlineAsm_Lex();
            op->u.obj.offset -= InlineAsm_ConstantExpression();
        }
        return TRUE;
    }

    if (!result.label) {
        return FALSE;
    }
    if (!allowLabel) {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        return FALSE;
    }
    op->type = ARMAsmOpnd_Lab;
    op->u.lab.label = result.label;
    tk = InlineAsm_Lex();
    return TRUE;
}

// 0x523280: an offset: a local's address, a small data object's, or a constant
static void offset_operand(ARMAsmOperand* op, SInt32 min, SInt32 max, SInt32 align) {
    if (symbol_operand(op, FALSE)) {
        if (op->u.obj.obj->datatype != DLOCAL && ObjGen_GetObjectReloc(op->u.obj.obj) != 4) {
            InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        }
    } else {
        imm_operand(op, min, max, align);
    }
}

// 0x5232D0: the local or argument named by the current token becomes a register name
static void make_register_variable(Object* obj) {
    if (obj->name != tkidentifier) {
        return;
    }
    if (obj->u.var.info->noregister || is_volatile_object(obj)) {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        return;
    }
    if (register_type(obj->type)) {
        obj->u.var.info->flags |= 0x40;
        InlineAsm_InsertRegister(obj->name->name, 0, 0, obj);
    }
}

// 0x523350: a register of the class, numbered min..max (or a register variable)
static void register_operand_plain(
    ARMAsmOperand* op, char rclass, SInt32 min, SInt32 max, SInt32 effect
) {
    IARegister* reg;

    if (tk == TK_IDENTIFIER &&
        (reg = InlineAsm_LookupRegister(tkidentifier->name)) &&
        (signed char)reg->rclass == rclass &&
        (reg->object || (reg->num >= min && reg->num <= max))) {
        op->type = ARMAsmOpnd_Reg;
        op->u.reg.object = reg->object;
        op->u.reg.num = reg->num;
        op->u.reg.effect = effect;
    } else {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
}

// 0x5233D0: a register of the class, numbered min..max, or a local or argument, which then stays
// in a register
static void register_operand(
    ARMAsmOperand* op, char rclass, SInt32 min, SInt32 max, SInt32 effect
) {
    IARegister* reg;
    ObjectList* list;
    Object* obj;

    if (tk == TK_IDENTIFIER && !InlineAsm_LookupRegister(tkidentifier->name)) {
        for (list = locals; list; list = list->next) {
            make_register_variable(list->object);
        }
        for (list = arguments; list; list = list->next) {
            make_register_variable(list->object);
        }
    }

    if (tk == TK_IDENTIFIER &&
        (reg = InlineAsm_LookupRegister(tkidentifier->name)) &&
        (signed char)reg->rclass == rclass &&
        (reg->object || (reg->num >= min && reg->num <= max))) {
        op->type = ARMAsmOpnd_Reg;
        op->u.reg.object = reg->object;
        op->u.reg.num = reg->num;
        op->u.reg.effect = effect;
        op->u.reg.rclass = rclass;
        if ((obj = reg->object)) {
            if (obj->u.var.info->noregister ||
                is_volatile_object(obj) ||
                !register_type(obj->type)) {
                InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
            }
            obj->flags |= 1;
            obj->u.var.info->flags |= 0x40;
        }
    } else if (tk == '%' && InlineAsm_gccmode_arm) {
        gcc_operand_unported();
    } else {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
}

// 0x523620: exactly the register numbered num (pc, sp or lr)
static void fixed_register_operand(ARMAsmOperand* op, char rclass, SInt32 num, SInt32 effect) {
    IARegister* reg;

    if (tk == TK_IDENTIFIER &&
        (reg = InlineAsm_LookupRegister(tkidentifier->name)) &&
        (signed char)reg->rclass == rclass &&
        !reg->object &&
        reg->num == num) {
        op->type = ARMAsmOpnd_Reg;
        op->u.reg.object = NULL;
        op->u.reg.num = reg->num;
        op->u.reg.effect = effect;
    } else {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
}

// 0x5236B0: the fields of an msr's status register (CPSR_cxsf, CPSR_flg, ...): c 1, x 2, s 4, f 8
static SInt32 psr_fields(void) {
    char* p;
    SInt32 fields;

    if (strlen(tkidentifier->name) <= 4) {
        return 9;
    }
    if (tkidentifier->name[4] != '_') {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    p = tkidentifier->name + 5;
    if (!strcmp(p, "all") || !strcmp(p, "ALL")) {
        return 9;
    }
    if (!strcmp(p, "flg") || !strcmp(p, "FLG")) {
        return 8;
    }
    if (!strcmp(p, "ctl") || !strcmp(p, "CTL")) {
        return 1;
    }
    fields = 0;
    for (; *p; p++) {
        switch (*p) {
            case 'C':
            case 'c':
                fields |= 1;
                break;
            case 'X':
            case 'x':
                fields |= 2;
                break;
            case 'S':
            case 's':
                fields |= 4;
                break;
            case 'F':
            case 'f':
                fields |= 8;
                break;
            default:
                InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                break;
        }
    }
    return fields;
}

// 0x5237F0: the interrupt flags of a cps (a, i, f), placed for the first form (flag) or the second
static SInt32 interrupt_flags(Boolean flag) {
    char* p;
    SInt32 shift;
    SInt32 mask;

    shift = flag ? 0 : 6;
    if (strlen(tkidentifier->name) > 3) {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        return 0;
    }
    mask = 0;
    for (p = tkidentifier->name; *p; p++) {
        switch (*p) {
            case 'A':
            case 'a':
                mask |= 4 << shift;
                break;
            case 'I':
            case 'i':
                mask |= 2 << shift;
                break;
            case 'F':
            case 'f':
                mask |= 1 << shift;
                break;
            default:
                InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                break;
        }
    }
    tk = InlineAsm_Lex();
    return mask;
}

// 0x5238B0: a status register (CPSR, SPSR, with fields): the register operand; returns the fields
static SInt32 psr_operand(ARMAsmOperand* op, SInt32 effect) {
    char* name = tkidentifier->name;
    SInt32 which;
    SInt32 fields;
    IARegister* reg;

    if (!strncmp(name, "CPSR", 4) || !strncmp(name, "cpsr", 4)) {
        which = 0;
    } else if (!strncmp(name, "SPSR", 4) || !strncmp(name, "spsr", 4)) {
        which = 1;
    } else {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        which = 0;
    }
    fields = psr_fields();
    if (tk == TK_IDENTIFIER &&
        (reg = InlineAsm_LookupRegister(which ? "SPSR" : "CPSR")) &&
        (signed char)reg->rclass == -1 &&
        !reg->object &&
        reg->num == which) {
        op->type = ARMAsmOpnd_Reg;
        op->u.reg.object = NULL;
        op->u.reg.num = reg->num;
        op->u.reg.effect = effect;
    } else {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
    return fields;
}

// 0x5239C0: one register of a register list, as the opcode takes them
static void list_register_operand(SInt16 opcode, ARMAsmOperand* op, SInt32 effect) {
    if ((opcode >= 0x6B && opcode <= 0x173) || (opcode >= 0x1C9 && opcode <= 0x228)) {
        register_operand(op, 0, 0, 15, effect);
        if (!op->u.reg.object && op->u.reg.num >= 8) {
            if (opcode == 0x1E9 || opcode == 0x20B) {
                InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
            } else if (opcode == 0x208) {
                if (op->u.reg.num != 14) {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
            } else if (opcode == 0x207) {
                if (op->u.reg.num != 15) {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
            }
        }
        return;
    }
    switch (opcode) {
        case 0x18B:
        case 0x18C:
        case 0x18D:
        case 0x18E:
        case 0x1B4:
        case 0x1B5:
        case 0x1B6:
        case 0x1B7:
        case 0x1C7:
        case 0x1C8:
            register_operand(op, -1, 0, 31, effect & ~3);
            break;
        case 0x187:
        case 0x188:
        case 0x189:
        case 0x18A:
        case 0x18F:
        case 0x190:
        case 0x191:
        case 0x192:
        case 0x1B0:
        case 0x1B1:
        case 0x1B2:
        case 0x1B3:
        case 0x1B8:
        case 0x1B9:
        case 0x1BA:
        case 0x1BB:
        case 0x1C5:
        case 0x1C6:
            register_operand(op, -1, 0, 15, effect & ~3);
            break;
        default:
            CError_Internal("InlineAsmARM.c", 0x44B);
            break;
    }
}

static Boolean vfp_list_opcode(SInt16 opcode) {
    return (opcode >= 0x174 && opcode <= 0x1C4) || (opcode >= 0x1C5 && opcode <= 0x1C8);
}

// 0x523AA0: a register list {r0, r2-r5}: the registers named (a range's inner ones after its
// end), then zero constants up to max; a VFP list's registers must be consecutive
static void register_list_operand(SInt16 opcode, ARMAsmOperand* op, SInt32 max, SInt32 effect) {
    SInt32 n;
    SInt32 i;
    SInt32 num;
    SInt32 end;
    SInt32 count;
    UInt32 mask;
    UInt32 bit;
    UInt32 want;

    n = 0;
    if (tk != '{') {
        InlineAsm_SyntaxError(ERR_LBRACE_EXPECTED);
    }
    tk = InlineAsm_Lex();
    while (tk != '}' && tk != TK_EOL && tk) {
        list_register_operand(opcode, op, effect);
        op++;
        n++;
        if (tk == '-') {
            tk = InlineAsm_Lex();
            list_register_operand(opcode, op, effect);
            op++;
            n++;
            if (op[-1].u.reg.object || op[-2].u.reg.object) {
                InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
            }
            if (op[-1].u.reg.num <= op[-2].u.reg.num) {
                InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
            }
            end = op[-1].u.reg.num;
            for (num = op[-2].u.reg.num + 1; num < end; num++) {
                op->type = ARMAsmOpnd_Reg;
                op->u.reg.object = NULL;
                op->u.reg.num = num;
                op->u.reg.effect = vfp_list_opcode(opcode) ? (effect & ~3) : effect;
                op++;
                n++;
            }
        }
        if (tk == '}' || tk == TK_EOL || !tk) {
            break;
        }
        if (tk != ',') {
            InlineAsm_SyntaxError(ERR_COMMA_EXPECTED);
        }
        tk = InlineAsm_Lex();
    }
    if (tk != '}') {
        InlineAsm_SyntaxError(ERR_RBRACE_EXPECTED);
    }
    tk = InlineAsm_Lex();

    if (vfp_list_opcode(opcode)) {
        mask = 0;
        count = 0;
        for (i = 1; i <= n; i++) {
            bit = 1u << (op[-i].u.reg.num & 31);
            if (!(mask & bit)) {
                count++;
            }
            mask |= bit;
        }
        if (opcode >= 0x1C5 && opcode <= 0x1C8 && count != 2) {
            InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        }
        want = 0;
        for (i = 0; i < count; i++) {
            want = (want << 1) | 1;
        }
        if (!mask) {
            // b137 shifts an empty list's mask forever
            CError_Internal("InlineAsmARM.c", 0x4B0);
        }
        while (!(mask & 1)) {
            mask >>= 1;
        }
        if (want != mask) {
            InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        }
    }

    while (n <= max) {
        set_imm(op, 0);
        n++;
        op++;
    }
}

// 0x523DB0: a branch target: a label (declared if new), or a function
static void label_operand(ARMAsmOperand* op, const char* fmt) {
    IALookupResult result;

    if (tk != TK_IDENTIFIER) {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        return;
    }
    if (!InlineAsm_LookupSymbol(tkidentifier, &result)) {
        result.label = InlineAsm_DeclareLabel(tkidentifier);
    }
    if (result.label) {
        op->type = ARMAsmOpnd_Lab;
        op->u.lab.label = result.label;
    } else if (isdigit(*fmt) && *fmt != '1') {
        CError_Error(ERR_ILLEGAL_OPERAND);
    } else if (result.object && result.object->datatype == DFUNC) {
        op->type = ARMAsmOpnd_GlobalObj;
        op->u.obj.obj = result.object;
        op->u.obj.offset = 0;
    } else {
        CError_Error(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
}

// 0x523E70: a shifter operand (#imm, Rm, Rm shift #n, Rm shift Rs, Rm RRX): its addressing mode,
// and in *n how many operands it took
static UInt8 shifter_operand(ARMAsmOperand* op, SInt32* n) {
    UInt8 shift;
    Boolean is32;

    is32 = FALSE;
    if (tk == '#') {
        tk = InlineAsm_Lex();
        rotated_imm_operand(op);
        *n = 1;
        return 1;
    }
    if (tk == TK_INTCONST || (tk == '-' && lookahead() == TK_INTCONST)) {
        rotated_imm_operand(op);
        *n = 1;
        return 1;
    }

    register_operand(op, 0, 0, 15, 1);
    if (tk != ',') {
        *n = 1;
        return 2;
    }
    tk = InlineAsm_Lex();
    if (tk != TK_IDENTIFIER || !(shift = shift_kind(tkidentifier->name))) {
        shift = 0;
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
    if (shift == 5) {
        *n = 1;
        return 0xB;
    }
    if (tk == '#' || tk == TK_INTCONST || (tk == '-' && lookahead() == TK_INTCONST)) {
        if (tk == '#') {
            tk = InlineAsm_Lex();
        }
        if (shift == 2 || shift == 3) {
            // LSR and ASR take 32, kept as 0
            imm_operand(op + 1, 1, 32, 1);
            if (get_imm(op + 1) == 32) {
                CInt64_SetLong(&op[1].u.imm, 0);
                is32 = TRUE;
            }
        } else {
            imm_operand(op + 1, 0, 31, 1);
        }
        if (CInt64_IsZero(&op[1].u.imm) && !is32) {
            InlineAsm_SyntaxError(0x156);
        }
        *n = 2;
        return shift_imm_modes[shift];
    }
    register_operand(op + 1, 0, 0, 15, 1);
    *n = 2;
    return shift_reg_modes[shift];
}

// 0x5240F0: a word load or store's offset (#imm, +/-Rm, +/-Rm shift #n, +/-Rm RRX)
static UInt8 word_offset_operand(ARMAsmOperand* op, SInt32* n) {
    Boolean neg;
    UInt8 shift;

    neg = FALSE;
    if (tk == '#') {
        tk = InlineAsm_Lex();
        offset_operand(op, -0xFFF, 0xFFF, 1);
        *n = 1;
        return 0xC;
    }
    if (tk == TK_INTCONST || (tk == '-' && lookahead() == TK_INTCONST)) {
        offset_operand(op, -0xFFF, 0xFFF, 1);
        *n = 1;
        return 0xC;
    }
    if (tk == '-') {
        neg = TRUE;
        tk = InlineAsm_Lex();
    } else if (tk == '+') {
        tk = InlineAsm_Lex();
    }
    register_operand(op, 0, 0, 15, 1);
    if (tk != ',') {
        *n = 1;
        return neg ? 0xE : 0xD;
    }
    tk = InlineAsm_Lex();
    if (tk != TK_IDENTIFIER || !(shift = shift_kind(tkidentifier->name))) {
        shift = 0;
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
    if (shift == 5) {
        *n = 1;
        return neg ? 0x18 : 0x17;
    }
    if (tk == '#') {
        tk = InlineAsm_Lex();
    }
    imm_operand(op + 1, 0, 31, 1);
    *n = 2;
    return offset_shift_modes[neg * 5 + shift];
}

// 0x5242A0: a halfword load or store's offset (#imm, +/-Rm)
static UInt8 halfword_offset_operand(ARMAsmOperand* op, SInt32* n) {
    Boolean neg;

    neg = FALSE;
    if (tk == '#') {
        tk = InlineAsm_Lex();
        offset_operand(op, -0xFF, 0xFF, 1);
        *n = 1;
        return 0xC;
    }
    if (tk == TK_INTCONST || (tk == '-' && lookahead() == TK_INTCONST)) {
        offset_operand(op, -0xFF, 0xFF, 1);
        *n = 1;
        return 0xC;
    }
    if (tk == '-') {
        neg = TRUE;
        tk = InlineAsm_Lex();
    } else if (tk == '+') {
        tk = InlineAsm_Lex();
    }
    register_operand(op, 0, 0, 15, 1);
    *n = 1;
    return neg ? 0xE : 0xD;
}

// 0x524390: a coprocessor load or store's offset (#imm, a multiple of 4, or {option})
static UInt8 coprocessor_offset_operand(ARMAsmOperand* op, SInt32* n) {
    if (tk == '#') {
        tk = InlineAsm_Lex();
        offset_operand(op, -0x3FF, 0x3FF, 4);
        *n = 1;
        return 0xC;
    }
    if (tk == TK_INTCONST || (tk == '-' && lookahead() == TK_INTCONST)) {
        offset_operand(op, -0x3FF, 0x3FF, 4);
        *n = 1;
        return 0xC;
    }
    if (tk != '{') {
        InlineAsm_SyntaxError(ERR_LBRACE_EXPECTED);
    }
    tk = InlineAsm_Lex();
    imm_operand(op, 0, 0xFF, 1);
    if (tk != '}') {
        InlineAsm_SyntaxError(ERR_RBRACE_EXPECTED);
    }
    tk = InlineAsm_Lex();
    *n = 1;
    return 0x33;
}

static UInt8 offset_by_kind(char kind, ARMAsmOperand* op, SInt32* n) {
    switch (kind) {
        case '2':
        case 'l':
            return word_offset_operand(op, n);
        case '5':
            return coprocessor_offset_operand(op, n);
        default:
            return halfword_offset_operand(op, n);
    }
}

// 0x524480: a load or store's address ([Rn], [Rn, off], [Rn, off]!, [Rn], off) by kind: '2' and
// 'l' (no writeback) a word's, '5' a coprocessor's, '3' and 'p' (no pre-index) a halfword's
static UInt8 address_operand(char kind, ARMAsmOperand* op, SInt32* n) {
    SInt32 sub;
    UInt8 mode;

    sub = 0;
    mode = 0;
    if (tk != '[') {
        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
    }
    tk = InlineAsm_Lex();
    register_operand(op, 0, 0, 15, 1);
    if (tk == ']') {
        tk = InlineAsm_Lex();
        if (tk != ',') {
            op->u.reg.effect = 1;
            op[1].type = ARMAsmOpnd_Imm;
            CInt64_SetLong(&op[1].u.imm, 0);
            *n = 2;
            return 0xC;
        }
        tk = InlineAsm_Lex();
        if (kind == 'l') {
            // b137 goes on with a mode and count it never set
            InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
            CError_Internal("InlineAsmARM.c", 0x5E0);
        } else {
            mode = offset_by_kind(kind, op + 1, &sub);
        }
        if (mode != 0x33) {
            mode += 0x1A;
        }
    } else {
        if (kind == 'p') {
            InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
        }
        if (tk != ',') {
            InlineAsm_SyntaxError(ERR_COMMA_EXPECTED);
        }
        tk = InlineAsm_Lex();
        mode = offset_by_kind(kind, op + 1, &sub);
        if (tk != ']') {
            InlineAsm_SyntaxError(ERR_RBRACKET_EXPECTED);
        }
        tk = InlineAsm_Lex();
        if (tk == '!') {
            tk = InlineAsm_Lex();
            if (kind == 'l') {
                InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
            } else {
                mode += 0xD;
            }
        }
    }
    op->u.reg.effect = (mode >= 0x19) ? 3 : 1;
    *n = sub + 1;
    return mode;
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return c - 'A' + 10;
}

// 0x524670: one instruction scanned by the operand format of the mnemonic's idx-th opcode
static ARMInlineAsm* scan_operands(ARMAsmMnemonic* m, SInt32 idx) {
    SInt16 opcode;
    OpcodeInfo* info;
    ARMInlineAsm* ia;
    ARMAsmOperand* op;
    const char* fmt;
    SInt32 effect;
    SInt32 psr;
    SInt32 n;
    SInt32 v;
    UInt8 mode;
    CInt64 limit;

    opcode = m->opcodes[idx];
    info = &opcodeinfo[opcode];
    // b137 allocates maxOperands; a register list writes one operand past its count
    ia = lalloc(ARMINLINEASM_SIZE(info->maxOperands + 2));
    memclrw(ia, ARMINLINEASM_SIZE(info->maxOperands + 2));
    ia->opcode = opcode;
    ia->cond = m->conds[idx];
    ia->addrmode = m->flags[idx];
    ia->directive = 0;
    ia->argcount = 0;
    psr = 0;
    current_opcode = opcode;
    replacement_opcode = -1;
    effect = 1;
    op = ia->args;

    for (fmt = info->format; *fmt; fmt++) {
        memset(op, 0, sizeof(ARMAsmOperand));
        switch (*fmt) {
            case '#':
                fmt++;
                break;
            case ';':
                fmt = end_of_format;
                break;
            case ',':
                if (tk != ',') {
                    InlineAsm_SyntaxError(ERR_COMMA_EXPECTED);
                }
                tk = InlineAsm_Lex();
                break;
            case 'M':
                // a token, as two hex digits
                v = (hex_digit(fmt[1]) << 4) + hex_digit(fmt[2]);
                fmt += 2;
                if (tk != (signed char)v) {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                tk = InlineAsm_Lex();
                break;
            case '[':
                if (tk != '[') {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                tk = InlineAsm_Lex();
                break;
            case ']':
                if (tk != ']') {
                    InlineAsm_SyntaxError(ERR_RBRACKET_EXPECTED);
                }
                tk = InlineAsm_Lex();
                break;
            case '!':
                if (tk != '!') {
                    InlineAsm_SyntaxError(ERR_UNEXPECTED_TOKEN);
                }
                tk = InlineAsm_Lex();
                break;
            case '^':
                if (tk != '^') {
                    InlineAsm_SyntaxError(ERR_UNEXPECTED_TOKEN);
                }
                tk = InlineAsm_Lex();
                break;
            case '=':
                effect = 2;
                break;
            case '+':
                effect = 3;
                break;
            case 'C':
                fmt++;
                register_operand(op, -1, 0, 15, effect & ~3);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'A':
                if (!(copts.processorfeatures & 0x10000000)) {
                    CError_Internal("InlineAsmARM.c", 0x6BE);
                }
                fmt++;
                register_operand_plain(op, -1, 0, 0, effect);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'D':
                fmt++;
                register_operand(op, -1, 0, 15, effect & ~3);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'S':
                fmt++;
                register_operand(op, -1, 0, 31, effect & ~3);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'R':
            case 'h':
                fmt++;
                register_operand(op, 0, 0, 15, effect);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'r':
                fmt++;
                register_operand(op, 0, 0, 7, effect);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'H':
                register_operand(op, 0, 0, 15, effect);
                ia->argcount++;
                tk = InlineAsm_Lex();
                register_operand(op + 1, 0, 0, 15, effect);
                ia->argcount++;
                op += 2;
                effect = 1;
                break;
            case 'X':
                // an even register and the next one
                register_operand(op, 0, 0, 14, effect);
                if (op->u.reg.object || (op->u.reg.num % 2) != 0) {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                ia->argcount++;
                op[1].type = ARMAsmOpnd_Reg;
                op[1].u.reg.object = NULL;
                op[1].u.reg.num = op->u.reg.num + 1;
                op[1].u.reg.effect = effect;
                ia->argcount++;
                op += 2;
                effect = 1;
                break;
            case 'P':
                fixed_register_operand(op, 0, 15, effect);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'T':
                fixed_register_operand(op, 0, 13, effect);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'L':
                fixed_register_operand(op, 0, 14, effect);
                ia->argcount++;
                op++;
                break;
            case 'Y':
                fmt++;
                psr = psr_operand(op, effect);
                if (*fmt == 'C' && op->u.reg.num != 0) {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'y':
                fmt++;
                register_operand(op, -1, 0, 8, effect);
                ia->argcount++;
                op++;
                effect = 1;
                break;
            case 'f':
                set_imm(op, psr);
                psr = 0;
                ia->argcount++;
                op++;
                break;
            case 'J':
            case 'Q':
            case 'q':
                if (*fmt == 'J') {
                    fmt++;
                }
                if (*fmt == 'q') {
                    n = 9;
                } else if (*fmt == '0' || *fmt == '3') {
                    n = 0x20;
                } else {
                    n = 0x10;
                }
                register_list_operand(ia->opcode, op, n, effect);
                ia->argcount += n;
                op += n;
                effect = 1;
                break;
            case 'i':
                if (tk != (fmt[1] == '=' ? '=' : '#')) {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                tk = InlineAsm_Lex();
                switch (fmt[1]) {
                    case '0':
                        rotated_imm_operand(op);
                        fmt++;
                        break;
                    case '1':
                        switch (ia->opcode) {
                            case 0x14B:
                                imm_operand(op, 1, 32, 1);
                                break;
                            case 0x14C:
                                imm_operand(op, 1, 16, 1);
                                break;
                            case 0x169:
                                imm_operand(op, 1, 0x1F, 1);
                                break;
                            case 0x16A:
                                imm_operand(op, 1, 0xF, 1);
                                break;
                            default:
                                CError_Internal("InlineAsmARM.c", 0x75C);
                                break;
                        }
                        fmt++;
                        break;
                    case '3':
                        imm_operand(op, 0, 7, 1);
                        fmt++;
                        break;
                    case '4':
                    case '5':
                        imm_operand(op, 0, 31, 1);
                        fmt++;
                        break;
                    case '6':
                        imm_operand(op, 0, 0x3F, 2);
                        fmt++;
                        break;
                    case '7':
                        imm_operand(op, 0, 0x7F, 4);
                        fmt++;
                        break;
                    case '8':
                        imm_operand(op, 0, 0xFF, 1);
                        fmt++;
                        break;
                    case '9':
                        imm_operand(op, 0, 0x200, 4);
                        fmt++;
                        break;
                    default:
                        if (fmt[1] == '=') {
                            fmt++;
                        }
                        imm_operand(op, (SInt32)0x80000000, 0x7FFFFFFF, 1);
                        break;
                }
                ia->argcount++;
                op++;
                break;
            case 'n':
                // a coprocessor, p0..p15 (b137 reads the name after the next token is read)
                if (tkidentifier->name[0] != 'p' && tkidentifier->name[0] != 'P') {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                tk = InlineAsm_Lex();
                op->type = ARMAsmOpnd_Imm;
                CInt64_SetLong(&op->u.imm, strtol(tkidentifier->name + 1, NULL, 10));
                CInt64_SetLong(&limit, 0);
                if (CInt64_Less(op->u.imm, limit)) {
                    InlineAsm_SyntaxError(ERR_NUMBER_OUT_RANGE);
                }
                CInt64_SetLong(&limit, 15);
                if (CInt64_Greater(op->u.imm, limit)) {
                    InlineAsm_SyntaxError(ERR_NUMBER_OUT_RANGE);
                }
                ia->argcount++;
                op++;
                break;
            case 'o':
                switch (fmt[1]) {
                    case '1':
                        imm_operand(op, 0, 15, 1);
                        fmt++;
                        break;
                    case '2':
                    case '3':
                        imm_operand(op, 0, 7, 1);
                        fmt++;
                        break;
                    default:
                        CError_Internal("InlineAsmARM.c", 0x78D);
                        break;
                }
                ia->argcount++;
                op++;
                break;
            case 'b':
                if (fmt[1] == '8') {
                    imm_operand(op, 0, 0xFF, 1);
                    fmt++;
                } else {
                    imm_operand(op, 0, 0xFFFF, 1);
                }
                ia->argcount++;
                op++;
                break;
            case 'v':
                if (fmt[1] == '8') {
                    imm_operand(op, 0, 0xFF, 1);
                    fmt++;
                } else {
                    imm_operand(op, 0, 0xFFFFFF, 1);
                }
                ia->argcount++;
                op++;
                break;
            case 'l':
                if (fmt[1] == '=') {
                    if (tk != '=') {
                        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                    }
                    fmt++;
                    tk = InlineAsm_Lex();
                }
                if (isdigit(fmt[1])) {
                    fmt++;
                }
                label_operand(op, fmt);
                ia->argcount++;
                op++;
                break;
            case 'a':
                if (!symbol_operand(op, FALSE)) {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                ia->argcount++;
                op++;
                break;
            case 'x':
                if (!symbol_operand(op, TRUE)) {
                    imm_operand(op, (SInt32)0x80000000, 0x7FFFFFFF, 1);
                }
                ia->argcount++;
                op++;
                break;
            case 'd':
                if (isdigit(fmt[1])) {
                    fmt++;
                }
                if (tk != '#') {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                tk = InlineAsm_Lex();
                offset_operand(op, 0, 0x3FF, 4);
                ia->argcount++;
                op++;
                break;
            case 'm':
                if (fmt[1] != '1' && fmt[1] != '2') {
                    CError_Internal("InlineAsmARM.c", 0x7C6);
                }
                v = interrupt_flags(fmt[1] == '2');
                fmt++;
                set_imm(op, v);
                psr = 0;
                ia->argcount++;
                op++;
                break;
            case 's':
            case 't':
                mode = shifter_operand(op, &n);
                ia->addrmode = mode;
                ia->argcount += n;
                if (*fmt == 't') {
                    // a rotation of 8, 16 or 24
                    if (ia->addrmode != 9 && ia->addrmode != 2) {
                        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                    } else if (ia->addrmode == 9) {
                        v = get_imm(op + 1);
                        if (v != 8 && v != 16 && v != 24) {
                            InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                        }
                    }
                } else if (ia->opcode == 0x112) {
                    if (ia->addrmode != 3 && ia->addrmode != 2) {
                        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                    }
                } else if (ia->opcode == 0x113) {
                    if (ia->addrmode != 7 && ia->addrmode != 2) {
                        InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                    }
                }
                op += n;
                break;
            case '2':
            case '3':
            case '5':
            case 'p':
                if (*fmt == '2' && fmt[1] == 'l') {
                    fmt++;
                }
                ia->addrmode = address_operand(*fmt, op, &n);
                ia->argcount += n;
                op += n;
                break;
            case 'F':
                // b137 tests the base register's operand for the zero option
                mode = address_operand('5', op, &n);
                ia->addrmode = mode;
                if (mode == 0xC ||
                    (mode == 0x33 && op->type == ARMAsmOpnd_Imm && CInt64_IsZero(&op->u.imm))) {
                    ia->argcount += n;
                    op += n;
                } else {
                    InlineAsm_SyntaxError(ERR_ILLEGAL_OPERAND);
                }
                break;
            default:
                CError_Internal("InlineAsmARM.c", 0x802);
                break;
        }
    }

    switch (opcode) {
        case 0xA6:
            ia->opcode = 0x80;
            break;
        case 0xA7:
            ia->opcode = 0x81;
            break;
        case 0xA8:
            ia->opcode = 0x82;
            break;
        case 0x1EA:
            ia->opcode = 0x1E6;
            break;
        case 0x1EB:
            ia->opcode = 0x1E7;
            break;
        case 0x1EC:
            ia->opcode = 0x1E8;
            break;
        case 0x1EE:
        case 0x1F1:
        case 0x1F3:
        case 0x1F5:
        case 0x1F8:
        case 0x20D:
        case 0x210:
        case 0x212:
        case 0x215:
            // the form without an offset: the one before it, with offset 0
            ia->opcode--;
            set_imm(op, 0);
            ia->argcount++;
            break;
    }
    if (replacement_opcode != -1) {
        ia->opcode = replacement_opcode;
    }
    return ia;
}

// 0x525410: an instruction (after any labels): its record is the first of the mnemonic's opcodes
// whose format it fits; a syntax error tries the next (backtracking)
void InlineAsm_ScanInstruction(void) {
    Statement* stmt;
    ARMAsmMnemonic* m;
    volatile SInt32 idx;
    SInt32 state;

    while (!InlineAsm_LookupMnemonic(tkidentifier->name)) {
        InlineAsm_DefineLabelARM(tkidentifier);
        tk = InlineAsm_Lex();
        if (tk == ':') {
            tk = InlineAsm_Lex();
        } else if (tk == TK_EOL) {
            return;
        }
        break;
    }

    CPrep_GetFileOffsetInfo2(&cparser_fileoffset, &sourceoffset, &sourcefilepath);
    stmt = CFunc_AppendStatement(ST_ASM);
    if (InlineAsm_gccmode_arm) {
        scanner_set_comment_char('@', 1);
    }
    m = InlineAsm_LookupMnemonic(tkidentifier->name);
    if (!m) {
        CError_Error(ERR_UNKNOWN_ASSEMBLER_INSTRUCTION_MNEMONIC);
    }
    idx = 0;
    CPrep_TokenStreamGetState(&state);
    setjmp(backtrack);
    CPrep_TokenStreamSetState(&state);
    backtracking = (idx + 1 < m->count);
    tk = InlineAsm_Lex();
    stmt->expr = (ENode*)scan_operands(m, idx++);
    if (volatileasm) {
        ((ARMInlineAsm*)stmt->expr)->flags |= ARMAsmFlag_Volatile;
    }
    // b137 tests the number of opcodes tried, not an opcode
    if (idx == 0x74 || idx == 0x100 || idx == 0x1D7 || idx == 0x21F) {
        ((ARMInlineAsm*)stmt->expr)->flags |= ARMAsmFlag_Call;
        scanner_set_comment_char('@', 0);
    }
}

// 0x525570: an error at the statement's position
static void asm_error(TStreamPos* pos, short code, char* name) {
    if (pos) {
        CError_SetErrorToken(TSTREAM_POS_TOKEN(pos));
    }
    CError_Error(code, name);
}

// the register of a register operand: a register variable's is its local's (written back)
static SInt16 operand_register(ARMAsmOperand* op, TStreamPos* pos) {
    if (op->u.reg.object) {
        op->u.reg.num = b137_func_004F3FA0(op->u.reg.object);
        if (op->u.reg.num == -1) {
            asm_error(pos, ERR_COULD_NOT_ASSIGNED_REGISTER, op->u.reg.object->name->name);
        }
    }
    return op->u.reg.num;
}

static void make_reg_arg(PCodeArg* arg, UInt8 rclass, SInt16 reg, UInt16 effect) {
    arg->kind = 0;
    arg->arg = rclass;
    arg->data.reg.reg = reg;
    arg->data.reg.effect = effect;
}

static void make_imm_arg(PCodeArg* arg, ARMAsmOperand* op) {
    arg->kind = 2;
    arg->data.imm.value = CInt64_GetULong(&op->u.imm);
}

// with the function being generated after the label (+6, as a switch table entry's function):
// "ldr rN, =label" pools it, "dcd label" relocates by it
static void make_label_arg(PCodeArg* arg, ARMAsmOperand* op) {
    arg->kind = 6;
    arg->data.label.label = op->u.lab.label->pclabel;
    PCODE_LABEL_OBJ(arg) = b137_data_0063A7B0;
}

// 0x525590: the PCode of an instruction record, by the opcode's operand format
static PCode* make_pcode(ARMInlineAsm* ia, TStreamPos* pos) {
    OpcodeInfo* info;
    const char* fmt;
    Boolean no_sp;
    SInt32 extra;
    SInt32 n;
    PCode* pcode;
    PCodeArg* arg;
    ARMAsmOperand* op;
    SInt32 effect;
    SInt32 count;
    SInt32 i;
    UInt32 mask;
    UInt8 rclass;
    char c;

    info = &opcodeinfo[ia->opcode];
    fmt = info->format;
    no_sp = FALSE;
    extra = 0;
    if (*fmt == '#') {
        extra = n_scratch_registers[0];
        fmt++;
    }
    n = info->maxOperands + extra;
    pcode = !b137_data_0063D59B ? galloc(PCODE_SIZE(n)) : lalloc(PCODE_SIZE(n));
    memclrw(pcode, PCODE_SIZE(n));
    pcode->op = ia->opcode;
    pcode->cond = (UInt8)ia->cond;
    pcode->unk2B = (UInt8)ia->addrmode;
    pcode->flags = info->flags | ((UInt64)info->flags2 << 32);
    if (pcode->cond != 0xE) {
        pcode->flags |= 0x400;
    }
    if (info->flags & 0x40000) {
        pcode->alias = (struct Alias*)worst_case_ptr;
    } else {
        pcode->alias = NULL;
    }
    if (pos && b137_func_00449950((struct SourcePos*)pos)) {
        pcode->srcpos = (struct SourcePos*)DWARF2_InternPosition(pos);
    }

    arg = pcode->args;
    op = ia->args;
    while (*fmt) {
        effect = 1;
        if (*fmt == '=') {
            fmt++;
            effect = 2;
        } else if (*fmt == '+') {
            effect = 3;
            fmt++;
        }
        switch (*fmt++) {
            case 'M':
                fmt += 2;
                break;
            case ';':
                no_sp = TRUE;
                break;
            case ',':
            case '!':
            case '[':
            case ']':
            case '^':
                break;
            case 'C':
                fmt++;
                make_reg_arg(arg, 0xFF, op->u.reg.num, effect & ~3);
                arg++;
                op++;
                break;
            case 'A':
                if (!(copts.processorfeatures & 0x10000000)) {
                    CError_Internal("InlineAsmARM.c", 0x8FF);
                }
                fmt++;
                arg->kind = 1;
                arg->arg = 0xFF;
                arg->data.reg.reg = op->u.reg.num;
                if (arg->data.reg.reg != 0) {
                    CError_Internal("InlineAsmARM.c", 0x906);
                }
                arg->data.reg.effect = effect;
                arg++;
                op++;
                break;
            case 'D':
            case 'S':
                fmt++;
                make_reg_arg(arg, 0xFF, op->u.reg.num, effect & ~3);
                arg++;
                op++;
                break;
            case 'R':
            case 'h':
            case 'r':
                fmt++;
                make_reg_arg(arg, 0, operand_register(op, pos), effect);
                arg++;
                op++;
                break;
            case 'H':
                make_reg_arg(arg, 0, operand_register(op, pos), effect);
                make_reg_arg(arg + 1, 0, operand_register(op + 1, pos), effect);
                arg += 2;
                op += 2;
                break;
            case 'X':
                if (operand_register(op, pos) % 2 != 0) {
                    CError_Internal("InlineAsmARM.c", 0x941);
                }
                make_reg_arg(arg, 0, op->u.reg.num, effect);
                make_reg_arg(arg + 1, 0, operand_register(op + 1, pos), effect);
                if (op[1].u.reg.num != op->u.reg.num + 1) {
                    CError_Internal("InlineAsmARM.c", 0x94F);
                }
                arg += 2;
                op += 2;
                break;
            case 'L':
                make_reg_arg(arg, 0, 14, effect);
                arg++;
                break;
            case 'P':
                if (op->u.reg.num != 15) {
                    CError_Internal("InlineAsmARM.c", 0x95D);
                }
                make_reg_arg(arg, 0, 15, effect);
                arg++;
                op++;
                break;
            case 'T':
                if (!no_sp) {
                    if (op->u.reg.num != 13) {
                        CError_Internal("InlineAsmARM.c", 0x969);
                    }
                    op++;
                }
                make_reg_arg(arg, 0, 13, effect);
                arg++;
                break;
            case 'J':
            case 'Q':
            case 'q':
                count = 15;
                rclass = 0;
                if (fmt[-1] == 'q') {
                    count = 8;
                } else if (fmt[-1] == 'J') {
                    rclass = 0xFF;
                    if (*fmt == '0' || *fmt == '3') {
                        count = 0x1F;
                    }
                    fmt++;
                }
                mask = 0;
                for (i = 0; i <= count; i++, op++) {
                    if (op->type != ARMAsmOpnd_Reg) {
                        continue;
                    }
                    operand_register(op, pos);
                    if (op->u.reg.num >= n_real_registers[0]) {
                        op->u.reg.num = 0;
                        if (pos) {
                            CError_SetErrorToken(TSTREAM_POS_TOKEN(pos));
                        }
                        b137_func_00521D00(0x1D, "LDM/STM");
                    }
                    mask |= 1u << (op->u.reg.num & 31);
                }
                arg->kind = 2;
                arg->data.imm.value = mask;
                arg++;
                for (i = 0; i <= count; i++) {
                    if (mask & (1u << i)) {
                        make_reg_arg(arg, rclass, i, rclass == 0xFF ? (effect & ~3) : effect);
                        arg++;
                    }
                }
                break;
            case 'Y':
                c = *fmt++;
                if (c == 'C') {
                    if (op->u.reg.num != 0) {
                        CError_Internal("InlineAsmARM.c", 0x9C1);
                    }
                    arg->data.reg.reg = 0;
                } else {
                    if (op->u.reg.num != 1) {
                        CError_Internal("InlineAsmARM.c", 0x9C6);
                    }
                    arg->data.reg.reg = 1;
                }
                arg->kind = 1;
                arg->data.reg.effect = effect;
                arg++;
                op++;
                if (*fmt == 'f') {
                    fmt++;
                    make_imm_arg(arg, op);
                    arg++;
                    op++;
                }
                break;
            case 'y':
                fmt++;
                if (op->type != ARMAsmOpnd_Reg) {
                    CError_Internal("InlineAsmARM.c", 0x9D8);
                }
                arg->kind = 1;
                arg->arg = 1;
                arg->data.reg.reg = op->u.reg.num;
                arg->data.reg.effect = effect;
                arg++;
                op++;
                break;
            case 'b':
            case 'i':
            case 'm':
            case 'n':
            case 'o':
            case 'v':
                if (isdigit(*fmt) || *fmt == '=') {
                    fmt++;
                }
                make_imm_arg(arg, op);
                arg++;
                op++;
                break;
            case 'l':
                if (*fmt == '=') {
                    fmt++;
                }
                if (isdigit(*fmt)) {
                    fmt++;
                }
                if (op->type == ARMAsmOpnd_Lab) {
                    make_label_arg(arg, op);
                } else {
                    arg->kind = 4;
                    arg->data.mem.obj = op->u.obj.obj;
                    arg->data.mem.offset = op->u.obj.offset;
                }
                arg++;
                op++;
                break;
            case 'a':
                if (op->type != ARMAsmOpnd_GlobalObj && op->type != ARMAsmOpnd_LocalObj) {
                    CError_Internal("InlineAsmARM.c", 0xA04);
                }
                pcsetmemoperand(pcode, arg, op->u.obj.obj, op->u.obj.offset);
                arg++;
                op++;
                break;
            case 'x':
                if (op->type == ARMAsmOpnd_Lab) {
                    make_label_arg(arg, op);
                    arg++;
                    op++;
                    break;
                }
                // fall through
            case 'd':
                if (op->type == ARMAsmOpnd_GlobalObj || op->type == ARMAsmOpnd_LocalObj) {
                    pcsetmemoperand(pcode, arg, op->u.obj.obj, op->u.obj.offset);
                } else {
                    if (isdigit(*fmt)) {
                        fmt++;
                    }
                    make_imm_arg(arg, op);
                }
                arg++;
                op++;
                break;
            case 's':
            case 't':
                switch (pcode->unk2B) {
                    case 1:
                        make_imm_arg(arg, op);
                        arg++;
                        op++;
                        break;
                    case 2:
                    case 0xB:
                        make_reg_arg(arg, 0, operand_register(op, pos), 1);
                        arg++;
                        op++;
                        break;
                    case 3:
                    case 5:
                    case 7:
                    case 9:
                        make_reg_arg(arg, 0, operand_register(op, pos), 1);
                        make_imm_arg(arg + 1, op + 1);
                        arg += 2;
                        op += 2;
                        break;
                    case 4:
                    case 6:
                    case 8:
                    case 0xA:
                        make_reg_arg(arg, 0, operand_register(op, pos), 1);
                        make_reg_arg(arg + 1, 0, operand_register(op + 1, pos), 1);
                        arg += 2;
                        op += 2;
                        break;
                    default:
                        CError_Internal("InlineAsmARM.c", 0xA53);
                        break;
                }
                break;
            case '2':
            case '3':
            case '5':
            case 'F':
            case 'p':
                if (fmt[-1] == '2' && *fmt == 'l') {
                    fmt++;
                }
                switch (pcode->unk2B) {
                    case 0xC:
                    case 0x19:
                    case 0x26:
                        make_reg_arg(
                            arg, 0, operand_register(op, pos), pcode->unk2B >= 0x19 ? 3 : 1
                        );
                        if (op[1].type == ARMAsmOpnd_GlobalObj ||
                            op[1].type == ARMAsmOpnd_LocalObj) {
                            pcsetmemoperand(pcode, arg + 1, op[1].u.obj.obj, op[1].u.obj.offset);
                        } else {
                            make_imm_arg(arg + 1, op + 1);
                        }
                        arg += 2;
                        op += 2;
                        break;
                    case 0xD:
                    case 0xE:
                    case 0x17:
                    case 0x18:
                    case 0x1A:
                    case 0x1B:
                    case 0x24:
                    case 0x25:
                    case 0x27:
                    case 0x28:
                    case 0x31:
                    case 0x32:
                        make_reg_arg(
                            arg, 0, operand_register(op, pos), pcode->unk2B >= 0x19 ? 3 : 1
                        );
                        make_reg_arg(arg + 1, 0, operand_register(op + 1, pos), 1);
                        arg += 2;
                        op += 2;
                        break;
                    case 0xF:
                    case 0x10:
                    case 0x11:
                    case 0x12:
                    case 0x13:
                    case 0x14:
                    case 0x15:
                    case 0x16:
                    case 0x1C:
                    case 0x1D:
                    case 0x1E:
                    case 0x1F:
                    case 0x20:
                    case 0x21:
                    case 0x22:
                    case 0x23:
                    case 0x29:
                    case 0x2A:
                    case 0x2B:
                    case 0x2C:
                    case 0x2D:
                    case 0x2E:
                    case 0x2F:
                    case 0x30:
                        make_reg_arg(
                            arg, 0, operand_register(op, pos), pcode->unk2B >= 0x19 ? 3 : 1
                        );
                        make_reg_arg(arg + 1, 0, operand_register(op + 1, pos), 1);
                        make_imm_arg(arg + 2, op + 2);
                        arg += 3;
                        op += 3;
                        break;
                    case 0x33:
                        make_reg_arg(
                            arg, 0, operand_register(op, pos), pcode->unk2B >= 0x19 ? 3 : 1
                        );
                        if (op[1].type == ARMAsmOpnd_Imm) {
                            make_imm_arg(arg + 1, op + 1);
                        } else {
                            CError_Internal("InlineAsmARM.c", 0xAC8);
                        }
                        arg += 2;
                        op += 2;
                        break;
                    default:
                        CError_Internal("InlineAsmARM.c", 0xAD1);
                        break;
                }
                break;
            default:
                CError_Internal("InlineAsmARM.c", 0xAD7);
                break;
        }
    }

    if (extra) {
        pcode->argCount = n;
    } else {
        pcode->argCount = arg - pcode->args;
    }
    return pcode;
}

// 0x526380: a call's register operands (the arguments it reads, what it clobbers)
static void call_operands(ARMInlineAsm* ia, PCode* pcode) {
    UInt32 mask;
    Object* func;

    func = (ia->args[0].type == ARMAsmOpnd_GlobalObj) ? ia->args[0].u.obj.obj : NULL;
    mask = 0;
    mask |= 1;
    mask |= 2;
    mask |= 4;
    call_register_operands(func, pcode, &mask);
}

// 0x5263C0: an asm statement's code: a directive, or its instruction (a branch ends the block)
void b137_func_005263C0(Statement* stmt) {
    ARMInlineAsm* ia = (ARMInlineAsm*)stmt->expr;
    PCode* pcode;
    PCodeLabel* label;
    UInt32 flags;

    if (ia->directive & 1) {
        switch (ia->opcode) {
            case 1:
                // .align: a new block with the alignment
                if (ia->argcount != 1 || ia->args[0].type != ARMAsmOpnd_Imm) {
                    CError_Internal("InlineAsmARM.c", 0xB11);
                }
                pcnewlabelhere();
                pclastblock->align = getbit(CInt64_GetULong(&ia->args[0].u.imm));
                pclastblock->flags |= 0x480;
                break;
            default:
                CError_Internal("InlineAsmARM.c", 0xB1A);
                break;
        }
        return;
    }

    pcode = make_pcode(ia, (TStreamPos*)&stmt->sourcefilepath);
    appendpcode(pclastblock, pcode);
    if (ia->flags & ARMAsmFlag_Volatile) {
        setpcodeflags(0x100);
        pclastblock->flags |= 0x80;
    }
    flags = (UInt32)pcode->flags;
    if (!(flags & 1) && !((flags & 8) && pcode->args[0].kind == 6)) {
        if (flags & 8) {
            call_operands(ia, pcode);
        }
        return;
    }

    label = makepclabel();
    if (pcode->args[0].kind == 6) {
        pcbranch(pclastblock, pcode->args[0].data.label.label, 0);
    } else if (flags & 8) {
        call_operands(ia, pcode);
    }
    pcbranch(pclastblock, label, 0);
    makepcblock();
    pclabel(pclastblock, label);
}

void InlineAsm_TranslateStatement(Statement* stmt) {
    b137_func_005263C0(stmt);
}

// 0x526530: an instruction record's mnemonic
char* func_00481FE0(ARMInlineAsm* ia) {
    return opcodename(ia->opcode, ia->cond);
}

// 0x4F3FD0 (b137's FuncLevelAsm Assembler): an asm function's body assembled and generated, with
// the parser's function positions as CInline_GenFunc gives them (0x449860)
void Assembler(Object* func) {
    Statement* stmt;
    Boolean save;
    TStreamPos pos;
    TStreamPos flat;

    b137_data_006463A5 = 0;
    b137_data_0063BB88 = 0;
    b137_data_0063A710 = 0;
    if (curstmt->type == ST_NOP) {
        stmt = curstmt;
    } else {
        stmt = CFunc_InsertBeforeStatement(ST_NOP, curstmt);
    }
    b137_func_004F9090(NULL);
    cprep_eoltokens = TRUE;
    save = CPrep_SetInAssembler(TRUE);
    InlineAsm_ScanFunction('}');
    CPrep_SetInAssembler(save);
    cprep_eoltokens = FALSE;
    CPrep_GetSourcePos2(&pos, &flat); // 0x4F4046: into locals only (the parser's positions stay)
    CheckCLabels();
    if (b137_data_006463A3) {
        return;
    }
    if (b137_data_0063D59C) {
        ExpandIR_Dump(stmt, func);
    }
    memclrw(&b137_data_0063D3DE, sizeof(CodeGenFunction));
    b137_data_0063D3DE.func = func;
    b137_data_0063D3DE.arguments = arguments;
    b137_data_0063D3DE.locals = locals;
    b137_data_0063D3DE.stmts = stmt;
    b137_data_0063D3DE.oldStyleParameters = 0;
    b137_data_0063D3DE.callOnModuleBind = 0;
    CParser_SetFuncPositions(NULL, NULL, NULL); // 0x4F40B7
    CMiddleLayer_GenFunc(&b137_data_0063D3DE);
}

// 0x4F40F0 (b137's CleanupAssembler)
void b137_func_004F40F0(void) {
    InlineAsm_gccmode_arm = FALSE;
}
