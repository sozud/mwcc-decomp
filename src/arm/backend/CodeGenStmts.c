// mwccarm b137's CodeGenStmts.c (0x4FFA70..0x5005F0): instruction selection for statements.
// CodeGen_GenStatements walks the function's statements (after ExpandIR) and emits generic PCode;
// expressions go through the ENode handlers of CodeGenExprs.c (GEN_EXPR).
#include "arm/CodeGenExprs.h"
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"

extern void b137_func_004F9090(void* sourcepos); // the source position of the code that follows
extern Statement* b137_data_0063A89C; // the statement being generated
extern UInt8 b137_data_0063D775; // the optimization level
extern Boolean b137_data_0063D7CB;
extern Object* cnar_func;
extern void func_00461D60(Object* func, UInt32* regs); // RegClasses.c: the registers it writes
extern SInt32 b137_func_004FA4F0(
    void* actions
); // the registers the exception actions use (Exceptions.c)
extern void b137_func_004FA630(void* actions, PCodeArg* arg); // their operands (Exceptions.c)
extern void b137_func_004FAA60(
    PCode* pcode, void* actions
); // the call's exception actions (Exceptions.c)
extern Boolean b137_data_0063D763; // exception tables
extern SInt32 n_scratch_registers[RegClassMax];
extern SInt32 scratch_registers[RegClassMax][16];
extern void switch_code(SInt32 reg, Boolean isunsigned, void* switchinfo); // Switch.c
extern void b137_func_005263C0(Statement* stmt); // an asm statement (InlineAsmARM.c)
extern UInt32 b137_data_005E7770[]; // no argument registers

// the condition after swapping the compared operands (0x5EB7CC; PCodeExpandARM.c uses it too)
const UInt8 swapped_cond[16] = {
    COND_EQ,
    COND_NE,
    COND_LS,
    COND_HI,
    0,
    0,
    0,
    0,
    COND_LO,
    COND_HS,
    COND_LE,
    COND_GT,
    COND_LT,
    COND_GE,
    0,
    0
};

// 0x4FFA70: an unconditional branch, then a new block
void branch_always(PCodeLabel* label) {
    emitpcode(PC_BRA, label);
    pcbranch(pclastblock, label, 0);
    makepcblock();
}

// 0x4FFAA0: compare a register with an immediate and branch
void branch_cond_imm(SInt32 reg, UInt8 cond, SInt32 value, PCodeLabel* label) {
    PCodeLabel* fallthrough = makepclabel();
    emitpcode(PC_IBCONDI, reg, cond, value, label);
    pcbranch(pclastblock, label, 0);
    pcbranch(pclastblock, fallthrough, 0);
    makepcblock();
    pclabel(pclastblock, fallthrough);
}

// 0x4FFB00: compare two registers and branch
static void branch_cond(SInt32 reg1, UInt8 cond, SInt32 reg2, PCodeLabel* label) {
    PCodeLabel* fallthrough = makepclabel();
    emitpcode(PC_IBCOND, reg1, cond, reg2, label);
    pcbranch(pclastblock, label, 0);
    pcbranch(pclastblock, fallthrough, 0);
    makepcblock();
    pclabel(pclastblock, fallthrough);
}

// 0x4FFB60: compare a register pair with a 64-bit constant and branch
static void branch_cond_imm64(SInt32 hi, SInt32 lo, UInt8 cond, CInt64* value, PCodeLabel* label) {
    PCodeLabel* fallthrough = makepclabel();
    emitpcode(PC_LBCONDI, hi, lo, cond, value, label);
    pcbranch(pclastblock, label, 0);
    pcbranch(pclastblock, fallthrough, 0);
    makepcblock();
    pclabel(pclastblock, fallthrough);
}

// 0x4FFBC0: compare two register pairs and branch
static void branch_cond64(
    SInt32 hi1, SInt32 lo1, UInt8 cond, SInt32 hi2, SInt32 lo2, PCodeLabel* label
) {
    PCodeLabel* fallthrough = makepclabel();
    emitpcode(PC_LBCOND, hi1, lo1, cond, hi2, lo2, label);
    pcbranch(pclastblock, label, 0);
    pcbranch(pclastblock, fallthrough, 0);
    makepcblock();
    pclabel(pclastblock, fallthrough);
}

// 0x4FFC30: a call's register operands after its own: every scratch register, written, and read
// as well when it carries an argument (then ip for a Thumb call through it, and the registers of
// the exception actions)
// also InlineAsmARM.c's (0x526380)
void call_register_operands(Object* func, PCode* pcode, UInt32* regmask) {
    PCodeArg* arg;
    UInt32 regs[1];
    Boolean via_ip;
    char rclass;
    SInt32 i;
    SInt32 reg;

    via_ip = copts.thumb ? (regmask[0] & 0x1000) != 0 : 0;
    if (func) {
        func_00461D60(func, regs);
    }
    arg = &pcode->args[3];
    for (rclass = 0; rclass < 1; rclass++) {
        for (i = 0; i < n_scratch_registers[rclass]; i++, arg++) {
            reg = scratch_registers[rclass][i];
            arg->kind = 0;
            arg->arg = rclass;
            arg->data.reg.reg = reg;
            arg->data.reg.effect = 0;
            arg->data.reg.effect |= 2;
            if (regmask[rclass] & (1 << reg)) {
                arg->data.reg.effect |= 1;
            }
        }
    }
    if (via_ip) {
        arg->kind = 0;
        arg->arg = 0;
        arg->data.reg.reg = 12;
        arg->data.reg.effect = 1;
        arg++;
    }
    if (b137_data_0063D763 && b137_data_0063A89C) {
        b137_func_004FA630(b137_data_0063A89C->dobjstack, arg);
    }
}

// 0x4FFD40: a call of func (or of the address in reg); regmask: the argument registers
void branch_subroutine(Object* func, SInt32 reg, UInt32* regmask, Boolean flag) {
    PCode* pcode;
    Boolean via_ip;
    SInt32 nactions;

    via_ip = copts.thumb ? (regmask[0] & 0x1000) != 0 : 0;
    nactions = 0;
    if (b137_data_0063D763 && b137_data_0063A89C) {
        nactions = b137_func_004FA4F0(b137_data_0063A89C->dobjstack);
    }
    if (func) {
        pcode = makepcode(PC_CALL, n_scratch_registers[0] + nactions + via_ip, NULL, func);
    } else {
        pcode = makepcode(PC_CALLX, n_scratch_registers[0] + nactions, reg);
    }
    call_register_operands(func, pcode, regmask);
    appendpcode(pclastblock, pcode);
    if (flag) {
        setpcodeflags(0x100000);
    }
    if (b137_data_0063D763 && b137_data_0063A89C) {
        b137_func_004FAA60(pcode, b137_data_0063A89C->dobjstack);
    }
}

// 0x4FFE20: a new statement: its loop weight; a new block for a labelled line or a long block
static void newstatement(UInt16 value) {
    pcloopweight = value;
    if (pclastblock->pcodeCount == 0) {
        pclastblock->loopWeight = value;
    }
    if (b137_data_0063D7CB && pclastblock->pcodeCount > 0 && b137_data_0063D775 <= 1) {
        pcnewlabelhere();
    }
    if (pclastblock->pcodeCount > 100) {
        pcnewlabelhere();
    }
}

// 0x4FFE80
static void expressionstatement(ENode* expr) {
    GEN_EXPR(expr);
}

// 0x4FFEA0
static void labelstatement(CLabel* label) {
    if (!label->pclabel) {
        CError_Internal("CodeGenStmts.c", 305);
    }
    if (!label->pclabel->resolved) {
        pclabelhere(label->pclabel);
    }
}

// 0x4FFEE0
static void gotostatement(CLabel* label) {
    if (!label->pclabel) {
        CError_Internal("CodeGenStmts.c", 318);
    }
    branch_always(label->pclabel);
}

// 0x4FFF10: branch to label if the comparison is (iftrue) or is not true
static void conditionalstatement(ENode* expr, CLabel* label, Boolean iftrue) {
    PCodeLabel* target;
    ENode* left;
    ENode* right;
    Type* type;
    UInt8 cond;

    makepclabel();
    target = label->pclabel;
    left = expr->data.diadic.left;
    right = expr->data.diadic.right;
    type = left->rtype;
    if (!target) {
        CError_Internal("CodeGenStmts.c", 339);
    }
    switch (expr->type) {
        case EEQU:
            cond = COND_EQ;
            break;
        case ENOTEQU:
            cond = COND_NE;
            break;
        case ELESS:
            cond = is_unsigned(type) ? COND_LO : COND_LT;
            break;
        case EGREATER:
            cond = is_unsigned(type) ? COND_HI : COND_GT;
            break;
        case ELESSEQU:
            cond = is_unsigned(type) ? COND_LS : COND_LE;
            break;
        case EGREATEREQU:
            cond = is_unsigned(type) ? COND_HS : COND_GE;
            break;
        default:
            CError_Internal("CodeGenStmts.c", 347);
    }
    if (!iftrue) {
        cond ^= 1; // the ARM conditions come in opposite pairs
    }

    if (type->size <= 4) {
        if (right->type == EINTCONST) {
            GEN_EXPR(left);
            branch_cond_imm(left->reg, cond, CInt64_GetULong(&right->data.intval), target);
        } else if (left->type == EINTCONST) {
            GEN_EXPR(right);
            branch_cond_imm(
                right->reg, swapped_cond[cond], CInt64_GetULong(&left->data.intval), target
            );
        } else {
            GEN_EXPR(left);
            GEN_EXPR(right);
            branch_cond(left->reg, cond, right->reg, target);
        }
    } else if (right->type == EINTCONST) {
        GEN_EXPR(left);
        if (copts.littleendian) {
            branch_cond_imm64(left->regHi, left->reg, cond, &right->data.intval, target);
        } else {
            branch_cond_imm64(left->reg, left->regHi, cond, &right->data.intval, target);
        }
    } else if (left->type == EINTCONST) {
        GEN_EXPR(right);
        if (copts.littleendian) {
            branch_cond_imm64(
                right->regHi, right->reg, swapped_cond[cond], &left->data.intval, target
            );
        } else {
            branch_cond_imm64(
                right->reg, right->regHi, swapped_cond[cond], &left->data.intval, target
            );
        }
    } else {
        GEN_EXPR(left);
        GEN_EXPR(right);
        if (copts.littleendian) {
            branch_cond64(left->regHi, left->reg, cond, right->regHi, right->reg, target);
        } else {
            branch_cond64(left->reg, left->regHi, cond, right->reg, right->regHi, target);
        }
    }
}

// 0x500260
static void switchstatement(ENode* expr, void* info) {
    Type* type = expr->rtype;
    if (type->size > 4) {
        CError_Internal("CodeGenStmts.c", 410);
    }
    if (type->size < 4) {
        CError_Internal("CodeGenStmts.c", 411);
    }
    GEN_EXPR(expr);
    switch_code(expr->reg, is_unsigned(type), info);
}

// 0x5002D0: the value into the return register(s), then a branch to the return unless it is last
static void returnstatement(ENode* expr, CLabel* returnlabel, Boolean islast) {
    Type* type;

    if (expr) {
        type = expr->rtype;
        // a value in registers: scalars, and aggregates of up to 4 bytes
        if (type->type == TYPEINT ||
            type->type == TYPEFLOAT ||
            type->type == TYPEENUM ||
            type->type == TYPEPOINTER ||
            (type->type == TYPEMEMBERPOINTER && type->size == 4) ||
            ((type->type == TYPESTRUCT || type->type == TYPECLASS || type->type == TYPEARRAY) &&
             type->size <= 4)) {
            GEN_EXPR(expr);
            if (type->size == 8) {
                if (expr->reg) {
                    emitpcode(PC_ICOPY, 0, expr->reg);
                }
                setpcodeflags(0x800000);
                if (expr->regHi != 1) {
                    emitpcode(PC_ICOPY, 1, expr->regHi);
                    setpcodeflags(0x800000);
                }
            } else if (expr->reg) {
                emitpcode(PC_ICOPY, 0, expr->reg);
                setpcodeflags(0x800000);
            }
        }
    }
    if (!islast) {
        if (!returnlabel->pclabel) {
            CError_Internal("CodeGenStmts.c", 469);
        }
        branch_always(returnlabel->pclabel);
    }
}

// 0x5003D0: keep the stack pointer in the catch object
static void begincatch(Object* obj) {
    emitpcode(PC_ISTWD, 13, obj, 0x14);
    setpcodeflags(0x100);
}

// 0x500400: restore the stack pointer from the catch object
static void endcatch(Object* obj) {
    emitpcode(PC_ILDWD, 13, obj, 0x14);
    setpcodeflags(0x100);
}

// 0x500430: the catch object's destructor
static void endcatchdtor(Object* obj) {
    emitpcode(PC_ILDA, 0, obj, 0);
    branch_subroutine(cnar_func, 0, b137_data_005E7770, 0);
}

// 0x500460
void CodeGen_GenStatements(Statement* stmt, CLabel* returnlabel) {
    if (stmt->type != ST_NOP) {
        CError_Internal("CodeGenStmts.c", 533);
    }
    for (b137_data_0063A89C = stmt = stmt->next; stmt; b137_data_0063A89C = stmt = stmt->next) {
        b137_func_004F9090(&stmt->sourcefilepath); // the 0xC-byte source position at +0x16
        switch (stmt->type) {
            case ST_NOP:
                break;
            case ST_ASM:
                newstatement(stmt->value);
                b137_func_005263C0(stmt);
                break;
            case ST_BEGINCATCH:
                begincatch(stmt->expr->data.objref);
                break;
            case ST_ENDCATCHDTOR:
                endcatchdtor(stmt->expr->data.objref);
            case ST_ENDCATCH:
                endcatch(stmt->expr->data.objref);
                break;
            case ST_EXPRESSION:
                newstatement(stmt->value);
                expressionstatement(stmt->expr);
                break;
            case ST_IFGOTO:
                newstatement(stmt->value);
                conditionalstatement(stmt->expr, stmt->label, 1);
                break;
            case ST_IFNGOTO:
                newstatement(stmt->value);
                conditionalstatement(stmt->expr, stmt->label, 0);
                break;
            case ST_GOTO:
                newstatement(stmt->value);
                gotostatement(stmt->label);
                break;
            case ST_LABEL:
                labelstatement(stmt->label);
                break;
            case ST_RETURN:
                newstatement(stmt->value);
                returnstatement(stmt->expr, returnlabel, stmt->next == NULL);
                break;
            case ST_SWITCH:
                newstatement(stmt->value);
                switchstatement(stmt->expr, stmt->label);
                break;
            default:
                CError_Internal("CodeGenStmts.c", 579);
        }
    }
    b137_data_0063A89C = NULL;
    b137_func_004F9090(NULL);
}
