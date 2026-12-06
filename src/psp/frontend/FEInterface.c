#include "compiler/mwcc_core.h"
// FEInterface.c (by the unit's asserts): the PSP target's optimizer switches
// on top of the level's defaults (0x439EA0)
#include "compiler/common.h"
#include "compiler/CParser.h"
#include <string.h>

extern void IRO_UpdateOptimizerOptions(void);

#if MWCC_OLD_LATE
// b52 0x43B980: the GC front end calls it as CodeGen_UpdateOptimizerOptions
// (MWC_main 0x41FD69/0x41FD73); after IRO_UpdateOptimizerOptions (0x4D53C0)
// it sets copts+0x0E4 (the tree's logopts, 3.0.1's unknownEE) at level 3,
// opt_movepostops (+0x0F9) and opt_pulloutconstants (+0x107)
#define func_00439EA0 CodeGen_UpdateOptimizerOptions

#endif
void func_00439EA0(void) {
#if MWCC_ARM
    // b137 0x473E10: empty (the panel code sets the optimizer options, 0x46B080)
}
#else
    IRO_UpdateOptimizerOptions();
#if MWCC_OLD_LATE
    copts.logopts = copts.optimizationlevel >= 3;
#else
    copts.opt_decomposeaggregates = copts.optimizationlevel >= 3;
#endif
#if PS2_BEFORE(198) || MWCC_OLD
#if !MWCC_OLD_LATE
    // b145 also sets copts+0x0EE (unnamed) at level 3 and leaves opt_repositioncode
    copts.unknownEE[0] = copts.optimizationlevel >= 3;
#endif
    copts.opt_movepostops = TRUE;
    copts.opt_pulloutconstants = TRUE;
#else
    copts.opt_movepostops = TRUE;
    copts.opt_pulloutconstants = TRUE;
    copts.opt_repositioncode = FALSE;
#endif
}
#endif

// The optimizer's hook table for this target (0x439E20). Hook 1 and 10 are
// the optimizer's own defaults.
#if MWCC_OLD_LATE
// b52's source-only link: the inline assembler keeps b69's opcode numbers
// (InlineAsmMIPS_ours.c), so asm effects read b69_asm_opcodes; the quadword
// class tests are psp/b69/FEInterface.c's (FEInterface_ours.c, also linked)
#define INLINEASM_OURS 1
#endif
#include "compiler/IrOptimizer.h"
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CMachine.h"
#include "compiler/CompilerTools.h"
#include "compiler/InlineAsmMIPS.h"
#include "compiler/objects.h"
#include "compiler/RegisterInfo.h"
#include "compiler/types.h"
#include "compiler/enode.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroLoopVector.h"
#include "compiler/IroUtil.h"
#include "psp/RegListQueries.h"
#include <stddef.h>

extern void func_00432420(void);
extern SInt32 func_0048FBE0(UInt16 op); // bytes an opcode loads or stores
extern void func_004C5940(SInt32 err, ...); // an inline assembler error
extern UInt8 data_00625FCF; // the previous asm instruction was a branch

#if !MWCC_OLD_LATE

// a variable that fits a register (an operand the optimizer can follow)
#endif
#define REGISTER_TYPE(t) \
    ((t)->type == TYPEINT || \
     (t)->type == TYPEENUM || \
     ((t)->type == TYPEMEMBERPOINTER && (t)->size == 4) || \
     (t)->type == TYPEFLOAT)
#if MWCCPS2
#define PS2_REGISTER_TYPE(t) \
    ((t)->type == TYPEINT || \
     (t)->type == TYPEENUM || \
     (t)->type == TYPEPOINTER || \
     ((t)->type == TYPEMEMBERPOINTER && (t)->size == 4) || \
     (t)->type == TYPEFLOAT || \
     ps2_IsQuadwordClass(t))
#endif

// effects->operands[n] for obj
#if MWCC_OLD_LATE
static void asm_operand(
    IROAsmEffects* effects, UInt8 type, Object* obj, SInt32 offset, SInt32 size
) {
#else
static void asm_operand(
    IROAsmEffects* effects, UInt8 type, Object* obj, SInt32 offset, SInt32 size
) {
#endif
    IROAsmOperand* o = &effects->operands[effects->numoperands];

    o->type = type;
    o->object = obj;
    o->offset = offset;
    o->size = size;
    effects->numoperands++;
}

// 0x439F30 (hook 4): what an inline asm instruction reads, writes and does
// to control flow, for the optimizer
static void func_00439F30(Statement* stmt, IROAsmEffects* effects) {
    MAsmInstruction* instr = (MAsmInstruction*)stmt->expr;
    OpcodeDef* def = &data_006115F8[instr->opcode];
    MAsmOperand* op;
    Object* obj;
    Type* type;
    IROAsmOperand* last;
    SInt32 i;

    effects->numoperands = 0;
    effects->numlabels = 0;
    effects->flag1 = 0;
    effects->flag2 = 0;
    effects->unmodeledControlFlow = 0;
    effects->mayThrow = 0;
    effects->optimizationBarrier = 0;
    effects->noFallthrough = 0;
    effects->reachBarrier = 0;
    effects->flag7 = 0;
    *(UInt8*)&effects->x8 = 0;

    if (instr->flags & 4) {
        effects->reachBarrier = 1;
#if MWCC_OLD_LATE
        // b52 (0x43B52A): such an instruction (a volatile asm) is also an
        // optimization barrier, so IRO_Linearize sets DisableDueToAsm
        effects->optimizationBarrier = 1;
#endif
    }
    if (def->flags & 0x100) {
        effects->reachBarrier = 1;
    }
    if (def->flags & 0x20) {
        if (def->flags & 2) {
            effects->flag1 = 1;
        }
        if (def->flags & 4) {
            effects->flag2 = 1;
        }
    }
    if (def->flags & 8) {
        effects->mayThrow = 1;
    }
    if (data_00625FCF == 1) {
        effects->reachBarrier = 1;
        data_00625FCF = 0;
    }
#if MWCC_OLD_LATE
    if (instr->opcode == 0x39 ||
        instr->opcode == 0x38A ||
        instr->opcode == 0x38B ||
#else
    if (instr->opcode == 0x39 ||
        instr->opcode == 0x38A ||
        instr->opcode == 0x38B ||
#endif
        (UInt32)(instr->opcode - 0x3A) <= 3) {
        effects->noFallthrough = 1;
        data_00625FCF = 1;
    }
    if (def->flags & 2) {
        effects->flag7 = 1;
    }

    for (i = 0, op = instr->ops; i < instr->nops; i++, op++) {
        switch (op->type) {
            case 0:
#if !MWCC_OLD_LATE
                if (def->flags & 2) {
                    effects->flag2 = 1;
                } else if (def->flags & 4) {
                    effects->flag1 = 1;
                }
#endif
                break;
            case 1: // a register variable
                if (!(obj = op->u.reg.object)) {
                    break;
                }
                if (op->effect & 1) {
                    type = obj->type;
#if MWCCPS2 // b210: pointers and quadword classes too
                    if (PS2_REGISTER_TYPE(type)) {
#else
                    if (REGISTER_TYPE(type)) {
#endif
#if MWCC_OLD_LATE
                        last = effects->numoperands ? &effects->operands[effects->numoperands - 1]
                                                    : NULL;
#else
                        last = effects->numoperands ? &effects->operands[effects->numoperands - 1]
                                                    : NULL;
#endif
                        if (last && last->object == obj && (last->type == 1 || last->type == 4)) {
                            last->type = 4;
                        } else {
#if MWCC_OLD_LATE
                            asm_operand(
                                effects, 0, op->u.reg.object, 0, op->u.reg.object->type->size
                            );
#else
                            asm_operand(
                                effects, 0, op->u.reg.object, 0, op->u.reg.object->type->size
                            );
#endif
                        }
                    } else {
                        effects->flag2 = 1;
                    }
                }
                if (op->effect & 2) {
                    obj = op->u.reg.object;
                    type = obj->type;
#if MWCCPS2
                    if (PS2_REGISTER_TYPE(type)) {
#else
                    if (REGISTER_TYPE(type) || type->type == TYPEPOINTER) {
#endif
#if MWCC_OLD_LATE
                        last = effects->numoperands ? &effects->operands[effects->numoperands - 1]
                                                    : NULL;
#else
                        last = effects->numoperands ? &effects->operands[effects->numoperands - 1]
                                                    : NULL;
#endif
                        if (last && last->object == obj && (last->type == 0 || last->type == 4)) {
                            last->type = 4;
                        } else {
                            asm_operand(effects, 1, op->u.reg.object, 0, obj->type->size);
                        }
                    } else {
                        effects->flag1 = 1;
                    }
                }
                break;
            case 2:
            case 3: // memory
                if (!op->u.obj.obj) {
                    break;
                }
                if (def->flags & 2) {
#if MWCC_OLD_LATE
                    asm_operand(
                        effects, 0, op->u.obj.obj, op->u.obj.offset, func_0048FBE0(instr->opcode)
                    );
#else
                    asm_operand(
                        effects, 0, op->u.obj.obj, op->u.obj.offset, func_0048FBE0(instr->opcode)
                    );
#endif
                }
                if (def->flags & 4) {
#if MWCC_OLD_LATE
                    asm_operand(
                        effects, 1, op->u.obj.obj, op->u.obj.offset, func_0048FBE0(instr->opcode)
                    );
#else
                    asm_operand(
                        effects, 1, op->u.obj.obj, op->u.obj.offset, func_0048FBE0(instr->opcode)
                    );
#endif
                }
                break;
            case 4:
                effects->labels[effects->numlabels++] = op->u.lab.label;
                break;
            case 5:
            case 6:
                op->u.reg.object = NULL;
                func_004C5940(0x1E);
                break;
            default:
                effects->flag2 = 1;
                effects->flag1 = 1;
                break;
        }
        CError_ASSERT(378, (UInt32)effects->numoperands <= 16);
        CError_ASSERT(381, (UInt32)effects->numlabels <= 16);
    }
    if ((def->flags & 9) && !effects->numlabels) {
        effects->unmodeledControlFlow = 1;
    }
}

// 0x43A3C0 (hook 5): in an asm statement, use the variable expr refers to
// in place of obj (copy propagation into inline assembly)
static void func_0043A3C0(Statement* stmt, Object* obj, ENode* expr) {
    MAsmInstruction* instr = (MAsmInstruction*)stmt->expr;
    Object* repl;
    Type* type;
    MAsmOperand* op;
    SInt32 i;

#if PS2_BEFORE(120) || MWCC_OLD
    // b52 (0x43B400) asks only for an object reference of the same kind;
    // b119 (0x43A090) propagates float variables too
    if (expr->type != EOBJREF) {
#else
    if (obj->type->type == TYPEFLOAT || expr->type != EOBJREF) {
#endif
        return;
    }
    repl = expr->data.objref;
#if !MWCC_OLD_LATE
    if (func_004C5A00(repl) || !Registers_GetVarInfo(repl)) {
        return;
    }
    if (Registers_GetVarInfo(repl) && Registers_GetVarInfo(repl)->noregister) {
        return;
    }
#endif
    if (obj->otype != repl->otype || obj->datatype != repl->datatype) {
        return;
    }
    for (i = 0, op = instr->ops; i < instr->nops; i++, op++) {
        switch (op->type) {
            case 1:
                if (op->u.reg.object != obj) {
                    break;
                }
                type = repl->type;
#if MWCC_OLD_LATE
                if (type->type == TYPEINT ||
                    type->type == TYPEENUM ||
                    type->type == TYPEPOINTER ||
#else
                if (type->type == TYPEINT ||
                    type->type == TYPEENUM ||
                    type->type == TYPEPOINTER ||
#endif
                    (type->type == TYPEMEMBERPOINTER && type->size == 4)) {
                    op->u.reg.object = repl;
                } else if (type->type == TYPEFLOAT && op->rclass == 1) {
                    op->u.reg.object = repl;
                }
                break;
            case 2:
            case 3:
                if (op->u.obj.obj == obj) {
                    op->u.obj.obj = repl;
                }
                break;
        }
    }
}

// 0x43A4E0 (hook 6): a copy of an asm statement and its instruction
static Statement* func_0043A4E0(Statement* stmt) {
    MAsmInstruction* instr;
    Statement* copy;
    SInt32 size;

    if (!stmt) {
        return NULL;
    }
    instr = (MAsmInstruction*)stmt->expr;
    copy = lalloc(sizeof(Statement));
    *copy = *stmt;
    size = offsetof(MAsmInstruction, ops) + instr->nops * sizeof(MAsmOperand);
    copy->expr = lalloc(size);
    memcpy(copy->expr, instr, size);
    return copy;
}

#if MWCCPS2
extern Boolean func_004B8980(Object* obj);

// b210 0x439CD0: quadword values are subable only with cse_vector_type; a
// read of a local that lives in a register only with that class's
// cse_hard_reg_* option (the class byte at VarInfo +0x2E)
#if PS2_BEFORE(119)
// b95: no cse_hard_reg_* options (COPTS_B119_FIELDS); the IRO hook is func_004C3EC0 itself
// (0x4CE080)
#define FE_Hook0 func_004C3EC0
#elif PS2_BEFORE(120)
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -27 // b119 asserts
// b119 (0x439AE0): no cse_vector_type and no quadword test, the tests as
// separate ifs
static Boolean FE_Hook0(IROLinear* linear) {
    IROLinear* x;
    ENode* node;
    Object* obj;
    VarInfo* vi;

    if (!func_004C3EC0(linear)) {
        return FALSE;
    }
    if (linear->nodetype != EINDIRECT) {
        return TRUE;
    }
    x = linear->u.monadic;
    if (!x) {
        CError_FATAL(567);
        return FALSE;
    }
    if (x->nodetype != EOBJREF || !(node = x->u.node)) {
        return TRUE;
    }
    if (node->type != EOBJREF || (obj = node->data.objref) == NULL) {
        return TRUE;
    }
    if (!func_004B8980(obj)) {
        return TRUE;
    }
    vi = Registers_GetVarInfo(obj);
    if (vi) {
        switch ((signed char)vi->unk24[2]) {
            case 0:
                return copts.cse_hard_reg_gpr;
            case 1:
                return copts.cse_hard_reg_fpr;
            case 5:
            case 6:
                return copts.cse_hard_reg_vu0;
            default:
                return copts.cse_hard_reg_special;
        }
    }
    return TRUE;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#elif MWCC_PS2
#undef CError_B151_SHIFT
#define CError_B151_SHIFT -6 // b151 asserts
// mwccps2 (b198 0x439CA0, b210): the tests folded into assignments, the special class
// as an if (the PS2 b198 decompilation's fn_00439CA0)
static Boolean FE_Hook0(IROLinear* linear) {
    IROLinear* x;
    Type* type;
    ENode* node;
    Object* obj;
    VarInfo* vi;

    if (!func_004C3EC0(linear)) {
        return FALSE;
    }
    if (!copts.cse_vector_type &&
        ((type = linear->rtype) == TYPE(&stint128) || ps2_IsQuadwordClass(type))) {
        return FALSE;
    }
    if (linear->nodetype != EINDIRECT) {
        return TRUE;
    }
    x = linear->u.monadic;
    if (!x) {
        CError_FATAL(567);
        return FALSE;
    }
    if (x->nodetype != EOBJREF || !(node = x->u.node)) {
        return TRUE;
    }
    if (node->type != EOBJREF || (obj = node->data.objref) == NULL) {
        return TRUE;
    }
    if (!func_004B8980(obj)) {
        return TRUE;
    }
    vi = Registers_GetVarInfo(obj);
    if (vi) {
        switch ((signed char)vi->unk24[2]) {
            case 0:
                return copts.cse_hard_reg_gpr;
            case 1:
                return copts.cse_hard_reg_fpr;
            case 5:
            case 6:
                return copts.cse_hard_reg_vu0;
            default:
                if (!copts.cse_hard_reg_special) {
                    return FALSE;
                }
                return TRUE;
        }
    }
    return TRUE;
}
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 0
#else
static Boolean FE_Hook0(IROLinear* linear) {
    IROLinear* x;
    ENode* node;
    Object* obj;
    VarInfo* vi;

    if (!func_004C3EC0(linear)) {
        return FALSE;
    }
#if MWCC_OLD_LATE
    if (!COPTS_X.cse_vector_type) {
#else
    if (!copts.cse_vector_type) {
#endif
        if (linear->rtype == TYPE(&stint128) || ps2_IsQuadwordClass(linear->rtype)) {
            return FALSE;
        }
    }
    if (linear->nodetype != EINDIRECT) {
        return TRUE;
    }
    x = linear->u.monadic;
    if (!x) {
        CError_FATAL(567);
        return FALSE;
    }
    if (x->nodetype != EOBJREF) {
        return TRUE;
    }
    node = x->u.node;
    if (!node || node->type != EOBJREF) {
        return TRUE;
    }
    obj = node->data.objref;
    if (!obj || !func_004B8980(obj)) {
        return TRUE;
    }
    vi = Registers_GetVarInfo(obj);
    if (!vi) {
        return TRUE;
    }
    switch ((signed char)vi->unk24[2]) {
        case 0:
#if MWCC_OLD_LATE
            return COPTS_X.cse_hard_reg_gpr;
#else
            return copts.cse_hard_reg_gpr;
#endif
        case 1:
#if MWCC_OLD_LATE
            return COPTS_X.cse_hard_reg_fpr;
#else
            return copts.cse_hard_reg_fpr;
#endif
        case 5:
        case 6:
#if MWCC_OLD_LATE
            return COPTS_X.cse_hard_reg_vu0;
#else
            return copts.cse_hard_reg_vu0;
#endif
        default:
#if MWCC_OLD_LATE
            return COPTS_X.cse_hard_reg_special != 0;
#else
            return copts.cse_hard_reg_special != 0;
#endif
    }
}
#endif
#else
static Boolean FE_Hook0(IROLinear* linear) {
    if (!func_004C3EC0(linear)) {
        return FALSE;
    }
    return TRUE;
}
#endif

static Boolean FE_Hook14(void) {
    return FALSE;
}

static Boolean FE_Hook12(void) {
    return FALSE;
}

static Boolean FE_Hook16(void) {
    return FALSE;
}

static Boolean FE_Hook3(void) {
    return FALSE;
}

#if MWCC_OLD_LATE
extern Boolean IRO_IsSubableExpression(IROLinear* nd);

#endif
void func_00439E20(void) {
    IROHooks hooks;

    memset(&hooks, 0, sizeof(hooks));
    hooks.hook14 = (IROHook)FE_Hook14;
    hooks.hook3 = (IROHook)FE_Hook3;
    hooks.hook12 = (IROHook)FE_Hook12;
#if MWCC_OLD_LATE
    // b52 0x43B9B0: hook0 is the optimizer's IRO_IsSubableExpression (0x4D58C0),
    // hook10 IroLoop.c's IsAssignmentReductionCandidate (0x4D5D60, static
    // there: 3.0.1's copy here), hook11 0x43ACA0 (CError_FATAL in CodeGen.c)
    hooks.hook0 = (IROHook)IRO_IsSubableExpression;
#else
    hooks.hook0 = (IROHook)FE_Hook0;
#endif
    hooks.isAddressMultiply = IRO_DefaultIsAddressMultiply;
    hooks.getAsmEffects = func_00439F30;
    hooks.hook5 = (IROHook)func_0043A3C0;
    hooks.hook6 = (IROHook)func_0043A4E0;
    hooks.hook10 = (IROHook)func_004C43C0;
    hooks.hook11 = (IROHook)func_00432420;
    hooks.hook16 = (IROHook)FE_Hook16;
    IRO_Setup(&hooks);
}
