// mwccarm b137's CodeGenExprs.c (0x4F6430..0x4F7A00): instruction selection for expressions.
// After ExpandIR only a few ENode kinds reach the code generator; each has a handler in
// gen_expr_handlers (filled by CodeGen_InitExprHandlers), which emits generic PCode and leaves
// the value's virtual register in ENode.reg (regHi: the high word of a 64-bit value).
// Comparisons are not values here: CodeGenStmts.c's conditional statement branches on them.
#include "arm/CodeGenExprs.h"
#include "arm/PCode.h"
#include "arm/Runtime.h"
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/enode.h"
#include "compiler/types.h"
#include "compiler/CMachine.h"
#include "compiler/objects.h"
#include <string.h>

CodeGenExprHandler gen_expr_handlers[0x75];

// not written yet (b137 addresses)
extern void b137_func_004F6840(ENode* expr); // EVECASS
extern void b137_func_004F67A0(ENode* expr); // EVECINDIRECT
extern void b137_func_004F6FE0(ENode* expr); // EVECADD
extern void b137_func_004F7080(ENode* expr); // EVECSUB
extern void b137_func_004F7370(ENode* expr); // EVECAND
extern void b137_func_004F73E0(ENode* expr); // EVECOR
extern void b137_func_004F7450(ENode* expr); // EVECXOR
extern UInt32 b137_data_0063D58A; // copts +0x10: the processor features (0x20000000: ARMv5TE)

// 0x4F6430
static void gen_illegal(ENode* expr) {
    CError_Internal("CodeGenExprs.c", 38);
}

// 0x4F6440: an integer constant (a 64-bit one into a pair, low word first in memory order)
static void gen_intconst(ENode* expr) {
    if (expr->rtype->size > 4) {
        expr->reg = ALLOC_REG();
        expr->regHi = ALLOC_REG();
        if (copts.littleendian) {
            emitpcode(PC_ILDC, expr->reg, CInt64_GetULong(&expr->data.intval));
            emitpcode(PC_ILDC, expr->regHi, CInt64_GetHi(&expr->data.intval));
        } else {
            emitpcode(PC_ILDC, expr->regHi, CInt64_GetULong(&expr->data.intval));
            emitpcode(PC_ILDC, expr->reg, CInt64_GetHi(&expr->data.intval));
        }
    } else {
        expr->reg = ALLOC_REG();
        emitpcode(PC_ILDC, expr->reg, CInt64_GetULong(&expr->data.intval));
    }
}

// 0x4F6510: a float constant, its bits in an integer register (a double's in a pair, its low
// word first in memory order)
static void gen_floatconst(ENode* expr) {
    UInt32 words[2];
    float f;

    if (expr->rtype->size == 4) {
        f = expr->data.floatval.data.value;
        memcpy(&words[0], &f, 4);
        expr->reg = ALLOC_REG();
        emitpcode(PC_ILDC, expr->reg, words[0]);
    } else {
        memcpy(words, &expr->data.floatval.data.value, 8); // the host's order: the low word first
        expr->reg = ALLOC_REG();
        expr->regHi = ALLOC_REG();
        if (copts.littleendian) {
            emitpcode(PC_ILDC, expr->reg, words[0]);
            emitpcode(PC_ILDC, expr->regHi, words[1]);
        } else {
            emitpcode(PC_ILDC, expr->reg, words[1]);
            emitpcode(PC_ILDC, expr->regHi, words[0]);
        }
    }
}

// 0x4F65D0: an object's address (plus an offset when flag 0x200 is set)
static void gen_objref(ENode* expr) {
    Object* obj = expr->data.addr.objref;
    SInt32 offset = (expr->flags & 0x200) ? expr->data.addr.offset : 0;
    expr->reg = ALLOC_REG();
    emitpcode(PC_ILDA, expr->reg, obj, offset);
}

// 0x4F6770: a local that lives in a register
int is_register_variable(Object* obj) {
    VarInfo* vi = (obj->datatype == DLOCAL) ? obj->u.var.info : NULL;
    return vi && (vi->flags & 2);
}

// 0x4F6610: a load: from a register variable, else through its address
static void gen_indirect(ENode* expr) {
    ENode* addr = expr->data.monadic;
    Type* type = expr->rtype;
    CGLocation loc;
    VarInfo* vi;
    UInt32 flags;
    SInt32 i;

    if (addr->type == EOBJREF && is_register_variable(addr->data.objref)) {
        vi = addr->data.objref->u.var.info;
        expr->reg = vi->reg;
        if (type->size == 8) {
            expr->regHi = vi->regHi;
        }
        return;
    }
    gen_address(addr, &loc);
    switch (type->size) {
        case 1:
        case 2:
        case 3:
        case 4:
            expr->reg = gen_load(&loc, type, gen_access_flags(expr));
            break;
        case 8:
            gen_load64(&expr->reg, &expr->regHi, &loc, type, gen_access_flags(expr));
            break;
        default:
            // an aggregate is not loaded, unless it is volatile: then every byte of it is read
            if (!(gen_access_flags(expr) & ACCESS_VOLATILE)) {
                break;
            }
            flags = gen_access_flags(expr);
            loc_flatten(&loc);
            for (i = 0; i + 4 <= type->size; i += 4, loc.offset += 4) {
                expr->reg = gen_load(&loc, (Type*)&stunsignedlong, flags);
            }
            for (; i + 2 <= type->size; i += 2, loc.offset += 2) {
                expr->reg = gen_load(&loc, (Type*)&stunsignedshort, flags);
            }
            for (; i < type->size; i++, loc.offset++) {
                expr->reg = gen_load(&loc, (Type*)&stunsignedchar, flags);
            }
            break;
    }
}

// 0x4F6960: a store
static void gen_assign(ENode* expr) {
    ENode* target = expr->data.diadic.left;
    ENode* value = expr->data.diadic.right;
    Type* type = expr->rtype;
    ENode* addr;
    ENode* src;
    Type* vtype;
    VarInfo* vi;
    CGLocation loc;
    SInt32 reg;

    if (target->type != EINDIRECT) {
        CError_Internal("CodeGenExprs.c", 278);
    }
    addr = target->data.monadic;

    // aggregates: a block move
    if (type->type == TYPEARRAY ||
        type->type == TYPESTRUCT ||
        type->type == TYPECLASS ||
        (type->type == TYPEMEMBERPOINTER && type->size == 8)) {
        gen_address(addr, &loc);
        gen_struct_store(&loc, value, type, gen_access_flags(expr));
        return;
    }

    // a 64-bit integer copied from memory to memory: ldmia and stmia through two registers
    if ((type->type == TYPEINT ||
         type->type == TYPEENUM ||
         type->type == TYPEPOINTER ||
         (type->type == TYPEMEMBERPOINTER && type->size == 4)) &&
        type->size == 8 &&
        value->type == EINDIRECT) {
        src = value->data.monadic;
        if (!(addr->type == EOBJREF && is_register_variable(addr->data.objref)) &&
            !(src->type == EOBJREF && is_register_variable(src->data.objref))) {
            gen_address(src, &loc);
            reg = loc_to_register(&loc);
            gen_ldm_stm(PC_ILDM, reg, 0xC, gen_access_flags(src), loc.obj);
            gen_address(addr, &loc);
            reg = loc_to_register(&loc);
            gen_ldm_stm(PC_ISTM, reg, 0xC, gen_access_flags(addr), loc.obj);
            return;
        }
    }

    GEN_EXPR(value);
    if (addr->type == EOBJREF && is_register_variable(addr->data.objref)) {
        vi = addr->data.objref->u.var.info;
        vtype = value->rtype;
        // an integer loaded from memory of another integer type: extended first
        if ((type->type == TYPEINT || type->type == TYPEENUM) &&
            value->type == EINDIRECT &&
            (vtype->type == TYPEINT || vtype->type == TYPEENUM) &&
            type != vtype) {
            if (type->size == 8) {
                if (vtype->size < 8) {
                    if (copts.littleendian) {
                        gen_extend64(&value->reg, &value->regHi, value->reg, vtype);
                    } else {
                        gen_extend64(&value->regHi, &value->reg, value->reg, vtype);
                    }
                }
            } else {
                value->reg = gen_extend(value->reg, type);
            }
        }
        if (value->reg != vi->reg) {
            emitpcode(PC_ICOPY, vi->reg, value->reg);
        }
        if (type->size == 8 && value->regHi != vi->regHi) {
            emitpcode(PC_ICOPY, vi->regHi, value->regHi);
        }
        return;
    }
    gen_address(addr, &loc);
    if (type->size == 8) {
        gen_store64(value->reg, value->regHi, &loc, type, gen_access_flags(expr));
    } else {
        gen_store(value->reg, &loc, type, gen_access_flags(expr));
    }
}

// whether a type's values live in one GPR or a pair
#define IS_INTEGRAL(type) \
    ((type)->type == TYPEINT || \
     (type)->type == TYPEENUM || \
     (type)->type == TYPEPOINTER || \
     ((type)->type == TYPEMEMBERPOINTER && (type)->size == 4))

// 0x4F6EB0
static void gen_add(ENode* expr) {
    Type* type = expr->rtype;
    if (!IS_INTEGRAL(type)) {
        CError_Internal("CodeGenExprs.c", 495);
        return;
    }
    if (type->size > 4) {
        gen_binary_op64(expr, PC_LADD, PC_LADDI, PC_LADDI);
        return;
    }
    gen_binary_op(expr, PC_IADD, PC_IADDI, PC_IADDI);
    if (type->size < 4) {
        expr->reg = gen_extend(expr->reg, type);
    }
}

// 0x4F6C40: a conversion between integers (pointers convert as unsigned long)
static void gen_typcon(ENode* expr) {
    ENode* operand = expr->data.monadic;
    Type* to = expr->rtype;
    Type* from = operand->rtype;

    GEN_EXPR(operand);
    if (to->type == TYPEVOID) {
        return;
    }
    if (to->type == TYPEPOINTER) {
        to = (Type*)&stunsignedlong;
    }
    if (from->type == TYPEPOINTER) {
        from = (Type*)&stunsignedlong;
    }
    if ((from->type != TYPEINT && from->type != TYPEENUM) ||
        (to->type != TYPEINT && to->type != TYPEENUM)) {
        CError_Internal("CodeGenExprs.c", 395);
    }
    if (to->size == 8) {
        if (from->size == 8) {
            expr->reg = operand->reg;
            expr->regHi = operand->regHi;
        } else if (copts.littleendian) {
            gen_extend64(&expr->reg, &expr->regHi, operand->reg, from);
        } else {
            gen_extend64(&expr->regHi, &expr->reg, operand->reg, from);
        }
        return;
    }
    if (!copts.littleendian && from->size >= 8) {
        expr->reg = operand->regHi;
    } else {
        expr->reg = operand->reg;
    }
    if (to->size == 4) {
        return;
    }
    if (to->size == from->size && is_unsigned(to) == is_unsigned(from)) {
        return;
    }
    // a byte into a halfword needs no extension when the byte is unsigned or both are signed
    if (from->size == 1 && to->size == 2) {
        if (is_unsigned(from) || !is_unsigned(to)) {
            return;
        }
    }
    expr->reg = gen_extend(expr->reg, to);
}

// 0x4F6E10
static void gen_monmin(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 455);
        return;
    }
    if (type->size <= 4) {
        gen_unary_op(expr, PC_INEG);
    } else {
        gen_unary_op64(expr, PC_LNEG);
    }
}

// 0x4F6E60
static void gen_binnot(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 468);
    }
    if (type->size > 4) {
        gen_unary_op64(expr, PC_LNOT);
    } else {
        gen_unary_op(expr, PC_INOT);
    }
}

// 0x4F7000
static void gen_sub(ENode* expr) {
    Type* type = expr->rtype;
    if (!IS_INTEGRAL(type)) {
        CError_Internal("CodeGenExprs.c", 556);
        return;
    }
    if (type->size > 4) {
        gen_binary_op64(expr, PC_LSUB, PC_LSUBI, PC_NOP);
        return;
    }
    gen_binary_op(expr, PC_ISUB, PC_ISUBI, PC_IRSUBI);
    if (type->size < 4) {
        expr->reg = gen_extend(expr->reg, type);
    }
}

#define IS_SHORT_TYPE(type) (TYPE_INTEGRAL(type)->integral == IT_SHORT)
// ARM mode on a v5TE processor: smulbb multiplies two halfwords
#define HAS_SMULBB() (!copts.thumb && (b137_data_0063D58A & 0x20000000))

// 0x4F70A0
static void gen_mul(ENode* expr) {
    Type* type = expr->rtype;
    ENode* left = expr->data.diadic.left;
    ENode* right = expr->data.diadic.right;
    Boolean mul16;

    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 630);
        return;
    }
    if (type->size > 4) {
        gen_binary_op64(expr, PC_LMUL, PC_LMULI, PC_LMULI);
        return;
    }
    mul16 = 0;
    if (left->type == ETYPCON) {
        left = left->data.monadic;
    }
    if (right->type == ETYPCON) {
        right = right->data.monadic;
    }
    if (IS_SHORT_TYPE(right->rtype) &&
        IS_SHORT_TYPE(left->rtype) &&
        right->type != EINTCONST &&
        left->type != EINTCONST &&
        HAS_SMULBB()) {
        mul16 = 1;
    }
    if (left->type == EINTCONST &&
        CInt64_IsInRange(left->data.intval, 2) &&
        IS_SHORT_TYPE(right->rtype) &&
        HAS_SMULBB()) {
        mul16 = 1;
    }
    if (right->type == EINTCONST &&
        CInt64_IsInRange(right->data.intval, 2) &&
        IS_SHORT_TYPE(left->rtype) &&
        HAS_SMULBB()) {
        mul16 = 1;
    }
    if (mul16) {
#if ARM_BEFORE(136)
        // b131 (0x4F6F7B): an operand cast twice multiplies the integer inside both casts
        if (ENODE_IS(left, ETYPCON) &&
            (left->data.monadic->rtype->type == TYPEINT ||
             left->data.monadic->rtype->type == TYPEENUM)) {
            expr->data.diadic.left = left->data.monadic;
        }
        if (ENODE_IS(right, ETYPCON) &&
            (right->data.monadic->rtype->type == TYPEINT ||
             right->data.monadic->rtype->type == TYPEENUM)) {
            expr->data.diadic.right = right->data.monadic;
        }
#endif
        gen_binary_op(expr, PC_IMUL16, PC_IMUL16_2, PC_IMUL16_2);
    } else {
        gen_binary_op(expr, PC_IMUL, PC_IMULI, PC_IMULI);
    }
}

// 0x4F7220: a 64-bit division is a runtime call by now (ExpandIR)
static void gen_div(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 654);
        return;
    }
    if (type->size > 4) {
        CError_Internal("CodeGenExprs.c", 651);
    } else if (is_unsigned(type)) {
        gen_binary_op(expr, PC_IDIVU, PC_IDIVUI, PC_NOP);
    } else {
        gen_binary_op(expr, PC_IDIV, PC_IDIVI, PC_NOP);
    }
}

// 0x4F72A0
static void gen_mod(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 678);
        return;
    }
    if (type->size > 4) {
        CError_Internal("CodeGenExprs.c", 675);
    } else if (is_unsigned(type)) {
        gen_binary_op(expr, PC_IREMU, PC_IREMUI, PC_NOP);
    } else {
        gen_binary_op(expr, PC_IREM, PC_IREMI, PC_NOP);
    }
}

// 0x4F7320, 0x4F7390, 0x4F7400
static void gen_and(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 691);
    }
    if (type->size > 4) {
        gen_binary_op64(expr, PC_LAND, PC_LANDI, PC_LANDI);
    } else {
        gen_binary_op(expr, PC_IAND, PC_IANDI, PC_IANDI);
    }
}

static void gen_or(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 718);
    }
    if (type->size > 4) {
        gen_binary_op64(expr, PC_LOR, PC_LORI, PC_LORI);
    } else {
        gen_binary_op(expr, PC_IOR, PC_IORI, PC_IORI);
    }
}

static void gen_xor(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 745);
    }
    if (type->size > 4) {
        gen_binary_op64(expr, PC_LXOR, PC_LXORI, PC_LXORI);
    } else {
        gen_binary_op(expr, PC_IXOR, PC_IXORI, PC_IXORI);
    }
}

// a shift: by a constant (opi) or a register (op); 64-bit values shift as a pair
static void gen_shift(ENode* expr, short op, short opi, short lop, short lopi) {
    ENode* left = expr->data.diadic.left;
    ENode* right = expr->data.diadic.right;

    if (expr->rtype->size <= 4) {
        expr->reg = ALLOC_REG();
        if (right->type == EINTCONST) {
            GEN_EXPR(left);
            emitpcode(opi, expr->reg, left->reg, CInt64_GetULong(&right->data.intval));
        } else {
            GEN_EXPR(left);
            GEN_EXPR(right);
            emitpcode(op, expr->reg, left->reg, right->reg);
        }
        return;
    }
    expr->reg = ALLOC_REG();
    expr->regHi = ALLOC_REG();
    if (right->type == EINTCONST) {
        GEN_EXPR(left);
        if (copts.littleendian) {
            emitpcode(
                lopi,
                expr->regHi,
                expr->reg,
                left->regHi,
                left->reg,
                CInt64_GetULong(&right->data.intval)
            );
        } else {
            emitpcode(
                lopi,
                expr->reg,
                expr->regHi,
                left->reg,
                left->regHi,
                CInt64_GetULong(&right->data.intval)
            );
        }
    } else {
        GEN_EXPR(left);
        GEN_EXPR(right);
        if (copts.littleendian) {
            emitpcode(lop, expr->regHi, expr->reg, left->regHi, left->reg, right->reg);
        } else {
            emitpcode(lop, expr->reg, expr->regHi, left->reg, left->regHi, right->reg);
        }
    }
}

// 0x4F7470
static void gen_shl(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 774);
    }
    gen_shift(expr, PC_ISHL, PC_ISHLI, PC_LSHL, PC_LSHLI);
}

// 0x4F7610: logical for unsigned values, arithmetic for signed ones
static void gen_shr(ENode* expr) {
    Type* type = expr->rtype;
    if (type->type != TYPEINT && type->type != TYPEENUM) {
        CError_Internal("CodeGenExprs.c", 820);
    }
    if (is_unsigned(type)) {
        gen_shift(expr, PC_ISHR, PC_ISHRI, PC_LSHR, PC_LSHRI);
    } else {
        gen_shift(expr, PC_ISHRA, PC_ISHRAI, PC_LSHRA, PC_LSHRAI);
    }
}

// 0x4F7870: a call (CodeGenCalls.c), or a runtime routine's (Runtime.c)
static void gen_call(ENode* expr) {
    if (CodeGen_IsRuntimeCall(expr)) {
        CodeGen_GenRuntimeCall(expr);
    } else {
        gen_funccall(expr);
    }
}

// 0x4F78A0
void CodeGen_InitExprHandlers(void) {
    UInt8 i;

    for (i = 0; i < 0x75; i++) {
        gen_expr_handlers[i] = gen_illegal;
    }
    gen_expr_handlers[EINTCONST] = gen_intconst;
    gen_expr_handlers[EFLOATCONST] = gen_floatconst;
    gen_expr_handlers[EOBJREF] = gen_objref;
    gen_expr_handlers[EINDIRECT] = gen_indirect;
    gen_expr_handlers[EASS] = gen_assign;
    gen_expr_handlers[ETYPCON] = gen_typcon;
    gen_expr_handlers[EMONMIN] = gen_monmin;
    gen_expr_handlers[EBINNOT] = gen_binnot;
    gen_expr_handlers[EADD] = gen_add;
    gen_expr_handlers[ESUB] = gen_sub;
    gen_expr_handlers[EMUL] = gen_mul;
    gen_expr_handlers[EDIV] = gen_div;
    gen_expr_handlers[EMODULO] = gen_mod;
    gen_expr_handlers[EAND] = gen_and;
    gen_expr_handlers[EOR] = gen_or;
    gen_expr_handlers[EXOR] = gen_xor;
    gen_expr_handlers[ESHL] = gen_shl;
    gen_expr_handlers[ESHR] = gen_shr;
    gen_expr_handlers[EFUNCCALL] = gen_call;
    gen_expr_handlers[EVECASS] = b137_func_004F6840;
    gen_expr_handlers[EVECINDIRECT] = b137_func_004F67A0;
    gen_expr_handlers[EVECADD] = b137_func_004F6FE0;
    gen_expr_handlers[EVECSUB] = b137_func_004F7080;
    gen_expr_handlers[EVECMUL] = gen_mul;
    gen_expr_handlers[EVECDIV] = gen_div;
    gen_expr_handlers[EVECMODULO] = gen_mod;
    gen_expr_handlers[EVECAND] = b137_func_004F7370;
    gen_expr_handlers[EVECOR] = b137_func_004F73E0;
    gen_expr_handlers[EVECXOR] = b137_func_004F7450;
    gen_expr_handlers[EVECSHL] = gen_shl;
    gen_expr_handlers[EVECSHR] = gen_shr;
}
