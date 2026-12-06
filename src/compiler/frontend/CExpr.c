#include "compiler/mwcc_core.h"
#include "compiler/CExpr.h"
#include "compiler/ub_probe.h"
#include "compiler/CABI.h"
#include "compiler/CClass.h"
#include "compiler/CDecl.h"
#include "compiler/CError.h"
#include "compiler/CException.h"
#include "compiler/CFunc.h"
#include "compiler/CInit.h"
#include "compiler/CInline.h"
#include "compiler/CInt64.h"
#include "compiler/CIRTransform.h"
#include "compiler/CMachine.h"
#include "compiler/CMangler.h"
#include "compiler/CObjC.h"
#include "compiler/CObjCModern.h"
#include "compiler/CodeGen.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CRTTI.h"
#include "compiler/CScope.h"
#include "compiler/CSOM.h"
#include "compiler/CTemplateNew.h"
#include "compiler/CTemplateTools.h"
#if MWCCPSP || MWCC_OLD_LATE
#include "compiler/CTemplateFunc.h"
#endif
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/PPCError.h"
#include "compiler/scopes.h"
#include "compiler/templates.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include <string.h>
#if OLD_IS(OLD_233) || MWCC_ARM
// 2.3.3 has no 128-bit check: its expressions never go through CodeGen_CheckExpr (which returns
// them as they are for it); mwccarm b137 has no CodeGen_CheckExpr either
#define CodeGen_CheckExpr(expr) (expr)
#endif

NameObjCheckCB name_obj_check;
Boolean disallowgreaterthan;

static ENode* makeaddnode(ENode* left, ENode* right);
#if MWCC_ARM
// b137: the arithmetic operators make their results unqualified (CExpr_UnaryFloatExpression,
// 0x4E38F0) whatever the type; <? and >? through CExpr_BinaryFloatExpression (0x4E3A30)
#define ARM_ARITH(e) CExpr_UnaryFloatExpression(e)
#define ARM_ARITH_BIN(e) CExpr_BinaryFloatExpression(e)
#else
#define ARM_ARITH(e) e
#define ARM_ARITH_BIN(e) e
#endif
static ENode* makesubnode(ENode* left, ENode* right);

ENode* CExpr_RewriteConst(ENode* expr) {
    Object* obj;

restart:
    if (ENODE_IS(expr, EINDIRECT) && ENODE_IS(expr->data.monadic, EOBJREF)) {
        obj = expr->data.monadic->data.objref;
        if (obj->datatype == DALIAS) {
            CExpr_AliasTransform(expr->data.monadic);
            goto restart;
        }

        if ((obj->qual & Q_INLINE_DATA) && expr->rtype == obj->type) {
            switch (expr->rtype->type) {
                case TYPEINT:
                case TYPEENUM:
                    expr->type = EINTCONST;
                    expr->data.intval = obj->u.data.u.intconst;
                    break;
                case TYPEPOINTER:
                    expr->type = EINTCONST;
                    expr->data.intval = obj->u.data.u.intconst;
#if MWCCPSP || MWCC_OLD_LATE
                    expr->rtype = TYPE(&stunsignedint);
#else
                    expr->rtype = TYPE(&stunsignedlong);
#endif
                    expr = makemonadicnode(expr, ETYPCON);
                    expr->rtype = obj->type;
                    break;
                case TYPEFLOAT:
                    expr->type = EFLOATCONST;
                    if (obj->u.data.u.floatconst) {
                        expr->data.floatval = *obj->u.data.u.floatconst;
                    } else {
                        expr->data.floatval =
                            CMach_CalcFloatConvertFromInt(TYPE(&stsignedlong), cint64_zero);
                    }
                    break;
                default:
#if MWCCPSP || MWCC_OLD_LATE
                    CError_FATAL(128);
#else
#if OLD_IS(OLD_233)
                    CError_FATAL(94);
#else
                    CError_FATAL(105);
#endif
#endif
            }
        }
    }

    return expr;
}

void optimizecomm(ENode* expr) {
    ENode* right;
    ENode* left;
#if MWCC_OLD
    ENode* b69_dead;
#endif

    right = expr->data.diadic.right;
    if (ENODE_IS(right, EINTCONST)) {
        return;
    }
    left = expr->data.diadic.left;
    if (ENODE_IS(left, EINTCONST)) {
swap:
#if MWCC_OLD
        b69_dead = right;
#endif
        expr->data.diadic.right = left;
        expr->data.diadic.left = right;
        return;
    }

    if (ENODE_IS(left, EFLOATCONST)) {
        return;
    }
    if (ENODE_IS(right, EFLOATCONST)) {
        goto swap;
    }

    if (expr->rtype->type > TYPEFLOAT) {
        return;
    }

    if (left->cost > right->cost) {
        goto swap;
    }
}

static void checkadditive(ENode* expr) {
    switch (expr->rtype->type) {
        case TYPEINT:
            if (expr->rtype == TYPE(&stbool)) {
                break;
            }
        case TYPEFLOAT:
            return;
        case TYPEENUM:
            if (copts.cplusplus) {
                break;
            }
            return;
        case TYPEPOINTER:
            if (TPTR_TARGET(expr->rtype)->size == 0) {
                CDecl_CompleteType(TPTR_TARGET(expr->rtype));
            }
            if (TPTR_TARGET(expr->rtype)->size == 0) {
                break;
            }
            return;
        case TYPEARRAY:
            if (ENODE_IS(expr, EOBJREF)) {
                return;
            }
        default:
            break;
    }

    CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, ENODE_QUALS(expr));
}

#if MWCC_ARM
static inline ENode* CExpr_PromoteTo(ENode* expr, Type* type);
#endif

static void CExpr_CompareConvert(ENode** leftp, char* opname, ENode** rightp, Boolean unused) {
    ENode* left;
    ENode* right;
    CInt64 val;

    left = *leftp;
    right = *rightp;

    switch (left->rtype->type) {
        case TYPEINT:
            break;
        case TYPEFLOAT:
            if (left->rtype == right->rtype) {
                return;
            }
#if MWCCPSP
            CEXPR_ARITHCONV(leftp, opname, rightp);
#else
            CExpr_ArithmeticConversion(leftp, rightp);
#endif
            return;
        case TYPEENUM:
            left->rtype = TYPE_ENUM(left->rtype)->enumtype;
            break;
        default:
            CError_Error(
                ERR_ILLEGAL_OPERANDS_TYPES,
                left->rtype,
                ENODE_QUALS(left),
                opname,
                right->rtype,
                ENODE_QUALS(right)
            );
            left = nullnode();
    }

    switch (right->rtype->type) {
        case TYPEINT:
            break;
        case TYPEFLOAT:
#if MWCCPSP
            CEXPR_ARITHCONV(leftp, opname, rightp);
#else
            CExpr_ArithmeticConversion(leftp, rightp);
#endif
            return;
        case TYPEENUM:
            right->rtype = TYPE_ENUM(right->rtype)->enumtype;
            break;
        default:
            CError_Error(
                ERR_ILLEGAL_OPERANDS_TYPES,
                left->rtype,
                ENODE_QUALS(left),
                opname,
                right->rtype,
                ENODE_QUALS(right)
            );
            right = nullnode();
    }

#if MWCC_OLD
    // b69 (0x466910): no comparison shortening (a u16 against a constant
    // stays an int compare: andi + slti, not sltiu)
    (void)val;
    *leftp = left;
    *rightp = right;
    CExpr_ArithmeticConversion(leftp, rightp);
    return;
#endif
#if MWCC_ARM
    // b137 (0x4CC8C0): the comparison is shortened to the narrower operand's type when the
    // other is a constant that fits it, through CExpr_PromoteTo
    if (left->rtype == right->rtype) {
        *leftp = left;
        *rightp = right;
        return;
    }

    if (left->rtype->size == right->rtype->size) {
        if (is_unsigned(left->rtype) == is_unsigned(right->rtype)) {
            if (IS_TYPE_INT(left->rtype) &&
                IS_TYPE_INT(right->rtype) &&
                TYPE_INTEGRAL(left->rtype)->integral > TYPE_INTEGRAL(right->rtype)->integral) {
                right = CExpr_PromoteTo(right, left->rtype);
            } else {
                left = CExpr_PromoteTo(left, right->rtype);
            }
            *leftp = left;
            *rightp = right;
            return;
        }
    } else {
        if (ENODE_IS(right, EINTCONST) &&
            left->rtype->size <= right->rtype->size &&
            (is_unsigned(left->rtype) == is_unsigned(right->rtype) || is_unsigned(left->rtype))) {
            val = CMach_CalcIntDiadic(left->rtype, right->data.intval, '+', cint64_zero);
            val = CMach_CalcIntDiadic(right->rtype, val, '+', cint64_zero);
            if (CInt64_Equal(val, right->data.intval)) {
                *leftp = left;
                *rightp = CExpr_PromoteTo(right, left->rtype);
                return;
            }
        }

        if (ENODE_IS(left, EINTCONST) &&
            left->rtype->size >= right->rtype->size &&
            (is_unsigned(left->rtype) == is_unsigned(right->rtype) || is_unsigned(right->rtype))) {
            val = CMach_CalcIntDiadic(right->rtype, left->data.intval, '+', cint64_zero);
            val = CMach_CalcIntDiadic(left->rtype, val, '+', cint64_zero);
            if (CInt64_Equal(val, left->data.intval)) {
                *leftp = CExpr_PromoteTo(left, right->rtype);
                *rightp = right;
                return;
            }
        }
    }

    *leftp = left;
    *rightp = right;
    CEXPR_ARITHCONV(leftp, opname, rightp);
#elif MWCCPSP
    // 3.0.1 (0x519ED0): straight to the usual arithmetic conversions
    *leftp = left;
    *rightp = right;
    CEXPR_ARITHCONV(leftp, opname, rightp);
#else
    if (left->rtype == right->rtype) {
        *leftp = left;
        *rightp = right;
        return;
    }

    if (left->rtype->size == right->rtype->size) {
        if (is_unsigned(left->rtype) == is_unsigned(right->rtype)) {
            left->rtype = right->rtype;
            *leftp = left;
            *rightp = right;
            return;
        }
    } else {
        if (ENODE_IS(right, EINTCONST) &&
            left->rtype->size <= right->rtype->size &&
            (is_unsigned(left->rtype) == is_unsigned(right->rtype) || is_unsigned(left->rtype))) {
            val = CMach_CalcIntDiadic(left->rtype, right->data.intval, '+', cint64_zero);
            val = CMach_CalcIntDiadic(right->rtype, val, '+', cint64_zero);
            if (CInt64_Equal(val, right->data.intval)) {
                right->rtype = left->rtype;
                *leftp = left;
                *rightp = right;
                return;
            }
        }

        if (ENODE_IS(left, EINTCONST) &&
            left->rtype->size >= right->rtype->size &&
            (is_unsigned(left->rtype) == is_unsigned(right->rtype) || is_unsigned(right->rtype))) {
            val = CMach_CalcIntDiadic(right->rtype, left->data.intval, '+', cint64_zero);
            val = CMach_CalcIntDiadic(left->rtype, val, '+', cint64_zero);
            if (CInt64_Equal(val, left->data.intval)) {
                left->rtype = right->rtype;
                *leftp = left;
                *rightp = right;
                return;
            }
        }
    }

    *leftp = left;
    *rightp = right;
    CExpr_ArithmeticConversion(leftp, rightp);
#endif
}

static ENode* CExpr_ConstResult(ENode* expr, SInt32 value) {
    ENode* constnode;

    if (IS_TYPE_FLOAT(expr->rtype)) {
        constnode = intconstnode(TYPE(&stsignedint), value);
        constnode->type = EFLOATCONST;
        constnode->data.floatval =
            CMach_CalcFloatConvertFromInt(TYPE(&stsignedint), constnode->data.intval);
        constnode->rtype = expr->rtype;
    } else {
        constnode = intconstnode(expr->rtype, value);
    }

    if (CInline_ExpressionHasSideEffect(expr)) {
#if MWCC_OLD
        expr = makediadicnode(expr, constnode, ECOMMA);
#else
        return makediadicnode(expr, constnode, ECOMMA);
#endif
    } else {
#if MWCC_OLD
        expr = constnode;
#else
        return constnode;
#endif
    }
#if MWCC_OLD
    return expr;
#endif
}

static ENode* makemultnode(ENode* left, ENode* right) {
#if MWCCPSP
    CEXPR_ARITHCONV(&left, "*", &right);
#else
    CExpr_ArithmeticConversion(&left, &right);
#endif
    if (iszero(left)) {
        return CExpr_ConstResult(right, 0);
    }
    if (iszero(right)) {
        return CExpr_ConstResult(left, 0);
    }

    if (CExpr_IsOne(right)) {
        return left;
    }
    if (CExpr_IsOne(left)) {
        return right;
    }

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '*', right->data.intval);
        return ARM_ARITH(left);
    }
    if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        left->data.floatval =
            CMach_CalcFloatDiadic(left->rtype, left->data.floatval, '*', right->data.floatval);
        return ARM_ARITH(left);
    }

    left = ARM_ARITH(makediadicnode(left, right, EMUL));
    optimizecomm(left);
    if (IS_TYPE_INT(left->rtype) && left->rtype->size > 2) {
        left->cost++;
        if (left->cost > 200) {
            left->cost = 200;
        }
    }

    if (IS_TYPE_FLOAT(left->rtype)) {
        left = CExpr_BinaryFloatExpression(left);
    }

    left = CodeGen_CheckExpr(left);
    return left;
}

static ENode* makedivnode(ENode* left, ENode* right, Boolean no_warning) {
#if MWCCPSP
    CEXPR_ARITHCONV(&left, "/", &right);
#else
    CExpr_ArithmeticConversion(&left, &right);
#endif
    if (iszero(right) && IS_TYPE_INT(right->rtype)) {
        if (!no_warning) {
            CError_Warning(ERR_DIVISION_BY_0);
        }
        return right;
    }

    if (CExpr_IsOne(right)) {
        return left;
    }

    if (iszero(left) && IS_TYPE_INT(left->rtype)) {
        return CExpr_ConstResult(right, 0);
    }

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '/', right->data.intval);
        return ARM_ARITH(left);
    }
    if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        left->data.floatval =
            CMach_CalcFloatDiadic(left->rtype, left->data.floatval, '/', right->data.floatval);
        return ARM_ARITH(left);
    }

    left = ARM_ARITH(makediadicnode(left, right, EDIV));
    if (IS_TYPE_FLOAT(left->rtype)) {
        left = CExpr_BinaryFloatExpression(left);
    }

    left = CodeGen_CheckExpr(left);
    return left;
}

static short canadd2(ENode* expr, CInt64 value) {
    Float inc;

    if (CInt64_IsZero(&value)) {
        return TRUE;
    }

    switch (expr->type) {
        case EINTCONST:
            expr->data.intval = CMach_CalcIntDiadic(expr->rtype, expr->data.intval, '+', value);
            return TRUE;
        case EFLOATCONST:
            inc = CMach_CalcFloatConvertFromInt(TYPE(&stsignedlong), value);
            expr->data.floatval = CMach_CalcFloatDiadic(expr->rtype, expr->data.floatval, '+', inc);
            return TRUE;
        case EADD:
            if (canadd2(expr->data.diadic.left, value)) {
                return TRUE;
            }
            if (canadd2(expr->data.diadic.right, value)) {
                return TRUE;
            }
            return FALSE;
        case ESUB:
            if (canadd2(expr->data.diadic.left, value)) {
                return TRUE;
            }
            if (canadd2(expr->data.diadic.right, CInt64_Neg(value))) {
                return TRUE;
            }
            return FALSE;
        case ETYPCON:
            if (IS_TYPE_POINTER_ONLY(expr->rtype) && ENODE_IS(expr->data.monadic, EINTCONST)) {
                expr->data.monadic->data.intval = CMach_CalcIntDiadic(
#if MWCCPSP && !MWCC_ARM // b137: unsigned long, as the GameCube compilers
                    TYPE(&stunsignedint), expr->data.monadic->data.intval, '+', value
#else
#if MWCC_OLD
                    TYPE(&stofsulong), expr->data.monadic->data.intval, '+', value
#else
                    TYPE(&stunsignedlong), expr->data.monadic->data.intval, '+', value
#endif
#endif
                );
                return TRUE;
            }
            return FALSE;
        default:
            return FALSE;
    }
}

short canadd(ENode* expr, SInt32 value) {
    CInt64 value64;
    CInt64_SetLong(&value64, value);
    return canadd2(expr, value64);
}

static ENode* addconst(ENode* expr, SInt32 value) {
    ENode* right;

    if (canadd(expr, value)) {
        return expr;
    }

    if (stsignedint.size < 4 && (value > 0x7FFF || value < -0x8000)) {
        right = intconstnode(TYPE(&stsignedlong), value);
    } else {
        right = intconstnode(TYPE(&stsignedint), value);
    }

#if MWCCPSP
    CEXPR_ARITHCONV(&expr, "+", &right);
#else
    CExpr_ArithmeticConversion(&expr, &right);
#endif
    expr = makediadicnode(expr, right, EADD);
    return expr;
}

#if MWCCPSP
//! @matching_workaround an inline function keeps the node in a second register
static inline ENode* CExpr_PromoteTo(ENode* expr, Type* type) {
    if (ENODE_IS(expr, EINTCONST)) {
        expr->data.intval = CExpr_IntConstConvert(type, expr->rtype, expr->data.intval);
    } else {
        expr = makemonadicnode(expr, ETYPCON);
    }
    expr->rtype = type;
    return expr;
}
#endif

static ENode* integralpointerpromote(ENode* expr) {
    Boolean uns;
    Type* type;

    if (!IS_TYPE_INT(expr->rtype)) {
        expr = forceintegral(expr);
    }

    if (expr->rtype->size != 4) {
#if MWCCPSP && !MWCC_ARM // b137: unsigned long, as the GameCube compilers
        type = TYPE(&stunsignedint); // 3.0.1 (0x5197A0)
#else
#if MWCC_OLD
        type = TYPE(&stofsulong);
#else
        type = TYPE(&stunsignedlong);
#endif
#endif
        if (is_unsigned(type) != (uns = is_unsigned(expr->rtype))) {
            if (uns) {
                if (stunsignedlong.size == 4) {
                    type = TYPE(&stunsignedlong);
                } else if (stunsignedint.size == 4) {
                    type = TYPE(&stunsignedint);
                } else {
#if MWCCPSP
                    CError_FATAL(539);
#else
                    CError_FATAL(480);
#endif
                }
            } else {
                if (stsignedlong.size == 4) {
                    type = TYPE(&stsignedlong);
                } else if (stsignedint.size == 4) {
                    type = TYPE(&stsignedint);
                } else {
#if MWCCPSP
                    CError_FATAL(545);
#else
                    CError_FATAL(486);
#endif
                }
            }
        }

#if MWCCPSP
        expr = CExpr_PromoteTo(expr, type);
#else
        if (ENODE_IS(expr, EINTCONST)) {
            expr->data.intval = CExpr_IntConstConvert(type, expr->rtype, expr->data.intval);
        } else {
            expr = makemonadicnode(expr, ETYPCON);
        }

        expr->rtype = type;
#endif
    }

    return expr;
}

#if MWCCPSP
// 3.0.1 (0x5196A0): the right side must be integral (else an operand-types
// error and a null node); the element size is always a signed int constant
static ENode* padd(ENode* left, ENode* right) {
    Type* innertype;
    SInt32 innersize;
    ENode* expr;

    if (IS_TYPE_INT(right->rtype) || IS_TYPE_ENUM(right->rtype)) {
        right = integralpointerpromote(right);
        innertype = TPTR_TARGET(left->rtype);
        innersize = innertype->size;
        if (innersize == 0) {
#if MWCC_ARM
            // b137 (0x4CCC90): a void or function pointer steps by 1 under -gccext, in C
            if (IS_TYPE_VOID(innertype) || IS_TYPE_FUNC(innertype)) {
                if (!copts.gcc_extensions || copts.cplusplus) {
                    goto error;
                }
                innersize = 1;
            } else {
#endif
                CDecl_CompleteType(innertype);
                innersize = innertype->size;
                if (innersize == 0) {
                    goto error;
                }
#if MWCC_ARM
            }
#endif
        }

        expr = makemultnode(right, intconstnode(CABI_PADD_SIZE_TYPE, innersize));

        if (ENODE_IS(expr, EINTCONST) && canadd2(left, expr->data.intval)) {
            return left;
        }

#if !MWCC_ARM // b137 (0x4CCD40): (p + c) + i stays as it is, the constant is not moved out
        if (ENODE_IS(left, EADD) && ENODE_IS(left->data.diadic.right, EINTCONST)) {
            left->data.diadic.left = makediadicnode(left->data.diadic.left, expr, EADD);
            return left;
        }
#endif

        expr = makediadicnode(left, expr, EADD);
        expr->rtype = left->rtype;
        expr->flags = left->flags;
        return expr;
    }

error:
    CError_Error(
        ERR_ILLEGAL_OPERANDS_TYPES,
        left->rtype,
        ENODE_QUALS(left),
        "+",
        right->rtype,
        ENODE_QUALS(right)
    );
    return nullnode();
}
#else
static ENode* padd(ENode* left, ENode* right) {
    Type* innertype;
    SInt32 innersize;
    ENode* expr;

    right = integralpointerpromote(right);
    innertype = TPTR_TARGET(left->rtype);
    innersize = innertype->size;
    if (innersize == 0) {
        CDecl_CompleteType(innertype);
        innersize = innertype->size;
        if (innersize == 0) {
            CError_Error(ERR_ILLEGAL_TYPE);
            return left;
        }
    }

    expr = makemultnode(
        right,
#if MWCC_OLD
        intconstnode((innersize > 0x7FFF) ? TYPE(&stofslong) : TYPE(&stsignedint), innersize)
#else
        intconstnode((innersize > 0x7FFF) ? TYPE(&stsignedlong) : TYPE(&stsignedint), innersize)
#endif
    );

    if (ENODE_IS(expr, EINTCONST) && canadd2(left, expr->data.intval)) {
        return left;
    }

    if (ENODE_IS(left, EADD) && ENODE_IS(left->data.diadic.right, EINTCONST)) {
        left->data.diadic.left = makediadicnode(left->data.diadic.left, expr, EADD);
        return left;
    }

    expr = makediadicnode(left, expr, EADD);
    expr->rtype = left->rtype;
    expr->flags = left->flags;
    return expr;
}
#endif

#if MWCCPSP
// 3.0.1 (0x5194A0): an incomplete element type or a right side that is
// neither a pointer nor integral is an operand-types error
static ENode* psub(ENode* left, ENode* right) {
    Type* innertype;
    SInt32 innersize;
    ENode* expr;

    if (IS_TYPE_POINTER_ONLY(right->rtype)) {
        innersize = TPTR_TARGET(left->rtype)->size;
#if MWCC_ARM
        // b137 (0x4CCE10): void pointers are a byte apart under -gccext, in C
        if (innersize == 0 && IS_TYPE_VOID(TPTR_TARGET(left->rtype))) {
            if (!copts.gcc_extensions || copts.cplusplus) {
                goto error;
            }
            innersize = 1;
        }
#endif
        if (innersize == 0) {
            CDecl_CompleteType(TPTR_TARGET(left->rtype));
            innersize = TPTR_TARGET(left->rtype)->size;
            if (innersize == 0) {
                goto error;
            }
        }

        if (!is_typeequal(left->rtype, right->rtype)) {
            CError_Error(
                ERR_TYPE_MISMATCH, left->rtype, ENODE_QUALS(left), right->rtype, ENODE_QUALS(right)
            );
            return left;
        }

        if (ENODE_IS(left, ETYPCON) &&
            ENODE_IS(left->data.monadic, EINTCONST) &&
            ENODE_IS(right, ETYPCON) &&
            ENODE_IS(right->data.monadic, EINTCONST)) {
            left->data.monadic->rtype = right->data.monadic->rtype = CABI_GetPtrDiffTType();
            expr = makesubnode(left->data.monadic, right->data.monadic);
            if (innersize > 1) {
                expr = makedivnode(expr, intconstnode(CABI_GetPtrDiffTType(), innersize), 11);
            }
            return expr;
        }

        expr = makediadicnode(left, right, ESUB);
        expr->rtype = CABI_GetPtrDiffTType();
        if (innersize > 1) {
            expr = makediadicnode(expr, intconstnode(CABI_GetPtrDiffTType(), innersize), EDIV);
        }
        return expr;
    }

    if (IS_TYPE_INT(right->rtype) || IS_TYPE_ENUM(right->rtype)) {
        right = integralpointerpromote(right);
        innertype = TPTR_TARGET(left->rtype);
        innersize = innertype->size;
        if (innersize == 0) {
#if MWCC_ARM
            // b137 (0x4CCC90): a void or function pointer steps by 1 under -gccext, in C
            if (IS_TYPE_VOID(innertype) || IS_TYPE_FUNC(innertype)) {
                if (!copts.gcc_extensions || copts.cplusplus) {
                    goto error;
                }
                innersize = 1;
            } else {
#endif
                CDecl_CompleteType(innertype);
                innersize = innertype->size;
                if (innersize == 0) {
                    goto error;
                }
#if MWCC_ARM
            }
#endif
        }

        expr = makemultnode(right, intconstnode(CABI_GetPtrDiffTType(), innersize));
        if (ENODE_IS(expr, EINTCONST) && canadd2(left, CInt64_Neg(expr->data.intval))) {
            return left;
        }

        expr = makediadicnode(left, expr, ESUB);
        expr->rtype = left->rtype;
        expr->flags = left->flags;
        return expr;
    }

error:
    CError_Error(
        ERR_ILLEGAL_OPERANDS_TYPES,
        left->rtype,
        ENODE_QUALS(left),
        "-",
        right->rtype,
        ENODE_QUALS(right)
    );
    return left;
}
#else
static ENode* psub(ENode* left, ENode* right) {
    Type* innertype;
    SInt32 innersize;
    ENode* expr;

    if (IS_TYPE_POINTER(right->rtype)) {
        innersize = TPTR_TARGET(left->rtype)->size;
        if (innersize == 0) {
            CDecl_CompleteType(TPTR_TARGET(left->rtype));
            innersize = TPTR_TARGET(left->rtype)->size;
            if (innersize == 0) {
                CError_Error(ERR_ILLEGAL_TYPE);
                return left;
            }
        }

        if (!is_typeequal(left->rtype, right->rtype)) {
            CError_Error(
                ERR_TYPE_MISMATCH, left->rtype, ENODE_QUALS(left), right->rtype, ENODE_QUALS(right)
            );
            return left;
        }

        if (ENODE_IS(left, ETYPCON) &&
            ENODE_IS(left->data.monadic, EINTCONST) &&
            ENODE_IS(right, ETYPCON) &&
            ENODE_IS(right->data.monadic, EINTCONST)) {
            left->data.monadic->rtype = right->data.monadic->rtype = CABI_GetPtrDiffTType();
            expr = makesubnode(left->data.monadic, right->data.monadic);
            if (innersize > 1) {
                expr = makedivnode(expr, intconstnode(CABI_GetPtrDiffTType(), innersize), 11);
            }
            return expr;
        }

        expr = makediadicnode(left, right, ESUB);
        expr->rtype = CABI_GetPtrDiffTType();
        if (innersize > 1) {
            expr = makediadicnode(expr, intconstnode(CABI_GetPtrDiffTType(), innersize), EDIV);
        }
        return expr;
    }

    right = integralpointerpromote(right);
    innertype = TPTR_TARGET(left->rtype);
    innersize = innertype->size;
    if (innersize == 0) {
        CDecl_CompleteType(innertype);
        innersize = innertype->size;
        if (innersize == 0) {
            CError_Error(ERR_ILLEGAL_TYPE);
            return left;
        }
    }

    expr = makemultnode(right, intconstnode(CABI_GetPtrDiffTType(), innersize));
    if (ENODE_IS(expr, EINTCONST) && canadd2(left, CInt64_Neg(expr->data.intval))) {
        return left;
    }

    expr = makediadicnode(left, expr, ESUB);
    expr->rtype = left->rtype;
    expr->flags = left->flags;
    return expr;
}
#endif

static ENode* makeaddnode(ENode* left, ENode* right) {
    if (IS_TYPE_POINTER(left->rtype)) {
        return padd(left, right);
    }
    if (IS_TYPE_POINTER(right->rtype)) {
        return padd(right, left);
    }

#if MWCCPSP
    CEXPR_ARITHCONV(&left, "+", &right);
#else
    CExpr_ArithmeticConversion(&left, &right);
#endif
    if (iszero(right)) {
        return left;
    }
    if (iszero(left)) {
        return right;
    }

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '+', right->data.intval);
        return ARM_ARITH(left);
    }
    if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        left->data.floatval =
            CMach_CalcFloatDiadic(left->rtype, left->data.floatval, '+', right->data.floatval);
        return ARM_ARITH(left);
    }

    if (ENODE_IS(left, EINTCONST) && canadd2(right, left->data.intval)) {
        return right;
    }
    if (ENODE_IS(right, EINTCONST) && canadd2(left, right->data.intval)) {
        return left;
    }

    left = ARM_ARITH(makediadicnode(left, right, EADD));
    optimizecomm(left);
    if (IS_TYPE_FLOAT(left->rtype)) {
        left = CExpr_BinaryFloatExpression(left);
    }
    left = CodeGen_CheckExpr(left);
    return left;
}

static ENode* makesubnode(ENode* left, ENode* right) {
    if (ENODE_IS(right, EINTCONST) && !is_unsigned(right->rtype) && !IS_TYPE_FLOAT(left->rtype)) {
        right->data.intval = CInt64_Neg(right->data.intval);
        return makeaddnode(left, right);
    }

#if MWCCPSP
    if (IS_TYPE_POINTER_ONLY(left->rtype)) {
#else
    if (IS_TYPE_POINTER(left->rtype)) {
#endif
        return psub(left, right);
    }

#if MWCCPSP
    CEXPR_ARITHCONV(&left, "-", &right);
#else
    CExpr_ArithmeticConversion(&left, &right);
#endif
    if (iszero(right)) {
        return left;
    }
    if (iszero(left)) {
        if (ENODE_IS(right, EINTCONST)) {
            right->data.intval = CInt64_Neg(right->data.intval);
            return ARM_ARITH(right);
        }
        if (ENODE_IS(right, EFLOATCONST)) {
            right->data.floatval = CMach_CalcFloatMonadic(right->rtype, '-', right->data.floatval);
            return ARM_ARITH(right);
        }
        return CExpr_UnaryFloatExpression(makemonadicnode(right, EMONMIN));
    }

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '-', right->data.intval);
        return ARM_ARITH(left);
    }
    if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        left->data.floatval =
            CMach_CalcFloatDiadic(left->rtype, left->data.floatval, '-', right->data.floatval);
        return ARM_ARITH(left);
    }

    if (ENODE_IS(right, EINTCONST) && canadd2(left, CInt64_Neg(right->data.intval))) {
        return left;
    }

    left = ARM_ARITH(makediadicnode(left, right, ESUB));
    if (IS_TYPE_FLOAT(left->rtype)) {
        left = CExpr_BinaryFloatExpression(left);
    }
    left = CodeGen_CheckExpr(left);
    return left;
}

ENode* checkreference(ENode* expr) {
#if MWCCPSP || MWCC_OLD_LATE
    if (IS_TYPE_REFERENCE(expr->rtype)) {
        expr = makemonadicnode(expr, EINDIRECT);
        expr->rtype = TPTR_TARGET(expr->rtype);
    }
    return expr;
#else
    if (!IS_TYPE_REFERENCE(expr->rtype)) {
        return expr;
    }

    expr = makemonadicnode(expr, EINDIRECT);
    expr->rtype = TPTR_TARGET(expr->rtype);
    return expr;
#endif
}

static ENode* pointer_generation2(ENode* expr) {
    switch (expr->type) {
        case EINDIRECT:
            switch (expr->rtype->type) {
                case TYPEARRAY:
                    switch (expr->data.monadic->type) {
                        case EPOSTINC:
                        case EPOSTDEC:
                        case EPREINC:
                        case EPREDEC:
                            expr->type = ETYPCON;
                            expr->rtype = CDecl_NewPointerType(TPTR_TARGET(expr->rtype));
                            return expr;
                        default:
                            expr->data.monadic->rtype =
                                CDecl_NewPointerType(TPTR_TARGET(expr->rtype));
                            expr->data.monadic->flags = expr->flags;
                            return expr->data.monadic;
                    }
                case TYPEFUNC:
                    expr = expr->data.monadic;
                    if (ENODE_IS(expr, EOBJREF) && expr->data.objref->datatype == DINLINEFUNC) {
                        CError_Error(ERR_ILLEGAL_USE_INLINE_FUNCTION);
                    }
                    return expr;
                default:
                    break;
            }
            break;
        default:
            break;
    }
    return expr;
}

ENode* pointer_generation(ENode* expr) {
    return CExpr_RewriteConst(pointer_generation2(expr));
}

ENode* CExpr_PointerGeneration(ENode* expr) {
    switch (expr->type) {
        case EINDIRECT:
            switch (expr->rtype->type) {
                case TYPEARRAY:
                    expr->data.monadic->rtype = CDecl_NewPointerType(TPTR_TARGET(expr->rtype));
                    return expr->data.monadic;
                case TYPEFUNC:
                    return expr->data.monadic;
                default:
                    break;
            }
        default:
            break;
    }
    return expr;
}

static void CExpr_ConstPointerCheck(ENode* expr, Type* type, short qual) {
#if MWCC_PS2_SHARED
    Type* exprtype;
    Type* b;
    Type* a;
    short exprqual;
#else
    Type* exprtype;
    Type* a;
    Type* b;
    short exprqual;
#endif

    exprtype = expr->rtype;
    if (IS_TYPE_POINTER_ONLY(type) && IS_TYPE_POINTER_ONLY(exprtype)) {
        exprqual = expr->flags;

        if (TPTR_TARGET(type) == &stvoid) {
            exprqual = CParser_GetCVTypeQualifiers(TPTR_TARGET(exprtype), exprqual);
        } else {
            a = TPTR_TARGET(type);
            b = TPTR_TARGET(exprtype);
            while (IS_TYPE_POINTER_ONLY(a) && IS_TYPE_POINTER_ONLY(b)) {
                if (CParser_IsMoreCVQualified(TPTR_QUAL(b), TPTR_QUAL(a))) {
                    CError_Warning(
                        ERR_ILLEGAL_IMPLICIT_CONST_VOLATILE_POINTER_CONVERSION,
                        expr->rtype,
                        ENODE_QUALS(expr),
                        type,
                        qual
                    );
                    return;
                }
                a = TPTR_TARGET(a);
                b = TPTR_TARGET(b);
            }
        }

        if (CParser_IsMoreCVQualified(exprqual, qual)) {
            CError_Warning(
                ERR_ILLEGAL_IMPLICIT_CONST_VOLATILE_POINTER_CONVERSION,
                expr->rtype,
                ENODE_QUALS(expr),
                type,
                (UInt32)qual
            );
        }
    }
}

ENode* oldassignmentpromotion(ENode* expr, Type* type, short qual, Boolean checkAccess) {
    Boolean is_ref;
    UInt32 ref_qual;
    SInt32 orig_qual;

    is_ref = FALSE;
    if (!IS_TYPE_MEMBERPOINTER(type)) {
        if (IS_TYPE_REFERENCE(type)) {
            if (ENODE_IS(expr, ECOND)) {
                expr = CExpr_LValue(expr, FALSE, FALSE);
            }
            expr = pointer_generation2(expr);
            ref_qual = CParser_GetCVTypeQualifiers(expr->rtype, expr->flags);
            is_ref = TRUE;
        } else {
            expr = pointer_generation(expr);
        }
    }

    if (ENODE_IS(expr, EMEMBER)) {
        expr = getpointertomemberfunc(expr, type, TRUE);
    }

    if (!is_ref) {
        CExpr_ConstPointerCheck(expr, type, qual);
    } else {
        CExpr_ConstPointerCheck(expr, TPTR_TARGET(type), qual);
    }

    if (!(assign_check(expr, type, orig_qual = qual, TRUE, FALSE, checkAccess))) {
        return expr;
    }

    if (is_ref) {
        if (temp_reference_init) {
            switch (TPTR_TARGET(type)->type) {
                case TYPEPOINTER:
                    qual = TPTR_QUAL(TPTR_TARGET(type));
                default:
                    break;
            }
            if (!(qual & Q_CONST)) {
                CError_Warning(ERR_NON_CONST_AMPERSAND_REFERENCE_INITIALIZED_TEMPORARY);
            }
        } else {
            if (ref_qual && ref_qual > CParser_GetCVTypeQualifiers(TPTR_TARGET(type), orig_qual)) {
                CError_Warning(ERR_ILLEGAL_CONST_VOLATILE_AMPERSAND_REFERENCE_INITIALIZATION);
            }
        }
    }

    return assign_node;
}

#if MWCCPSP
ENode* func_00518C10(
    ENode* objexpr, ENode* expr, TypeClass* tclass, void* qual, Boolean checkAccess, Boolean noconv
);

// a struct passed in a hidden argument: its address, or the address of a
// temporary copy
static inline ENode* argumentpromotion_hidden(ENode* expr, Type* type) {
    ENode* temp;
    ENode* tempcopy;
    ENode* indirect;
    ENode* result;

    if (ENODE_IS(expr, EINDIRECT)) {
        expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
        expr->data.monadic->flags = expr->flags;
        return expr->data.monadic;
    }
    temp = CExpr_NewETEMPNode(type, TRUE);
    tempcopy = CExpr_CopyENode(temp);
    indirect = makemonadicnode(temp, EINDIRECT);
    indirect->rtype = type;
    result = makediadicnode(indirect, expr, EASS);
    result = makediadicnode(result, tempcopy, ECOMMA);
    result->rtype = tempcopy->rtype;
    return result;
}

// 3.0.1 (0x518A30): class arguments are initialized through 0x518C10; a
// trivially copyable class of the same type is passed as is (or by address)
ENode* argumentpromotion(ENode* expr, Type* type, short qual, Boolean checkAccess) {
    if (IS_TYPE_CLASS(type)) {
        if (CClass_ReferenceArgument(TYPE_CLASS(type))) {
            return getnodeaddress(
                func_00518C10(
                    create_temp_node(type),
                    expr,
                    TYPE_CLASS(type),
                    (void*)(SInt32)qual,
                    checkAccess,
                    FALSE
                ),
                FALSE
            );
        }
        if (expr->rtype == type && CClass_IsTrivialCopyClass(TYPE_CLASS(type))) {
            if (CMach_PassResultInHiddenArg(type)) {
                return argumentpromotion_hidden(expr, type);
            }
            return expr;
        }
        expr = func_00518C10(
            create_temp_node(type), expr, TYPE_CLASS(type), (void*)(SInt32)qual, checkAccess, FALSE
        );
        if (CMach_PassResultInHiddenArg(type)) {
            expr = getnodeaddress(expr, FALSE);
        }
        return expr;
    }

    if (!CMach_PassResultInHiddenArg(type)) {
        return CExpr_AssignmentPromotion(expr, type, qual, checkAccess);
    }
    return argumentpromotion_hidden(CExpr_AssignmentPromotion(expr, type, qual, FALSE), type);
}
#else
ENode* argumentpromotion(ENode* expr, Type* type, short qual, Boolean checkAccess) {
    ENode* constructed;
    ENodeList* list;

    if (IS_TYPE_CLASS(type) && CClass_ReferenceArgument(TYPE_CLASS(type))) {
        if ((constructed = CExpr_IsTempConstruction(expr, type, NULL))) {
            return constructed;
        }

        list = lalloc(sizeof(ENodeList));
        list->next = NULL;
        list->node = expr;
        return getnodeaddress(
            CExpr_ConstructObject(
                TYPE_CLASS(type), create_temp_node(type), list, TRUE, TRUE, TRUE, TRUE, FALSE
            ),
            FALSE
        );
    }

    if (CMach_PassResultInHiddenArg(type)) {
        ENode* temp;
        ENode* tempcopy;
        ENode* indirect;
        ENode* result;

        expr = CExpr_AssignmentPromotion(expr, type, qual, FALSE);
#if MWCC_OLD
        // b69 0x467CFC, 2.3.3 0x46F3FC: an lvalue argument is passed by its address, without a copy
        if (ENODE_IS(expr, EINDIRECT)) {
            expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
            expr->data.monadic->flags = expr->flags;
            return expr->data.monadic;
        }
#endif
        temp = CExpr_NewETEMPNode(type, TRUE);
#if MWCC_OLD_LATE
        tempcopy = CExpr_CopyENode(temp);
#else
        tempcopy = lalloc(sizeof(ENode));
        *tempcopy = *temp;
#endif
        indirect = makemonadicnode(temp, EINDIRECT);
        indirect->rtype = type;
        result = makediadicnode(indirect, expr, EASS);
        result = makediadicnode(result, tempcopy, ECOMMA);
        result->rtype = tempcopy->rtype;
        return result;
    }

    return CExpr_AssignmentPromotion(expr, type, qual, checkAccess);
}
#endif

ENode* classargument(ENode* expr) {
    ENodeList* list;

    if (CClass_CopyConstructor(TYPE_CLASS(expr->rtype))) {
        list = lalloc(sizeof(ENodeList));
        list->next = NULL;
        list->node = expr;
        return CExpr_ConstructObject(
            TYPE_CLASS(expr->rtype),
            create_temp_node(expr->rtype),
            list,
            TRUE,
            TRUE,
            TRUE,
            TRUE,
            FALSE
        );
    }

    return expr;
}

ENodeList* CExpr_ScanExpressionList(Boolean is_parens) {
    ENodeList* list;
    ENodeList* current;

    if (is_parens && tk == ')') {
        return NULL;
    }

    list = current = lalloc(sizeof(ENodeList));

    while (1) {
        current->next = NULL;
        current->node = assignment_expression();
#if OLD_IS(OLD_233) // 2.3.3 (0x46F500) has no old_argmatch
        if (!ENODE_IS(current->node, EMEMBER)) {
#else
        if (copts.old_argmatch && !ENODE_IS(current->node, EMEMBER)) {
#endif
            current->node = pointer_generation(current->node);
        }

        if (is_parens) {
            if (tk == ')') {
                break;
            }
        } else {
            if (tk == ']') {
                break;
            }
        }

        if (tk != ',') {
            CError_ErrorSkip(ERR_COMMA_EXPECTED);
            break;
        }

        tk = lex();
        current->next = lalloc(sizeof(ENodeList));
        current = current->next;
    }

    return list;
}

static ENode* skipcommaexpr(ENode* expr) {
    while (ENODE_IS(expr, ECOMMA)) {
        expr = expr->data.diadic.right;
    }
    return expr;
}

ENode* CExpr_DoExplicitConversion(Type* type, UInt32 qual, ENodeList* list) {
    Object* obj;
    ENode* tempnode;

    if (!IS_TYPE_CLASS(type)) {
        if (!list) {
            return do_typecast(nullnode(), type, qual);
        }
        if (list->next) {
            CError_Error(ERR_MORE_THAN_ONE_EXPRESSION_NON_CLASS);
        }
        return do_typecast(pointer_generation(list->node), type, qual);
    }

    CDecl_CompleteType(type);
    if (!(TYPE_CLASS(type)->flags & CLASS_COMPLETED)) {
        CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, type, 0);
    }

    CanCreateObject(type);
#if MWCCPSP
    // 3.0.1: T() clears a temporary
    if (!list && CClass_IsPODClass(TYPE_CLASS(type))) {
        tempnode = makemonadicnode(
            funccallexpr(
                clear_func,
                create_temp_node(type),
                intconstnode(CABI_GetSizeTType(), type->size),
                NULL,
                NULL
            ),
            EINDIRECT
        );
        tempnode->rtype = type;
#if MWCC_ARM
        ENode_SetQuals(tempnode, qual);
#else
        tempnode->flags = qual & ENODE_FLAG_QUALS;
#endif
        return tempnode;
    }
#endif
#if OLD_IS(OLD_233)
    // 2.3.3 (0x46F5B0): T() of a POD class is constructed (not initialized)
    // like any other
    (void)obj;
#else
    if (!list && CClass_IsPODClass(TYPE_CLASS(type))) {
        obj = CParser_NewGlobalDataObject(NULL);
        obj->name = CParser_GetUniqueName();
        obj->nspace = cscope_root;
        obj->type = type;
        obj->qual = qual;
        obj->sclass = TK_STATIC;
        CInit_DeclareData(obj, NULL, NULL, type->size);

        tempnode = makemonadicnode(create_temp_node(type), EINDIRECT);
        tempnode->rtype = type;
#if MWCC_ARM
        ENode_SetQuals(tempnode, qual);
#else
        tempnode->flags = qual & ENODE_FLAG_QUALS;
#endif
        return makediadicnode(tempnode, create_objectnode(obj), EASS);
    }
#endif

    return CExpr_ConstructObject(
        TYPE_CLASS(type), create_temp_node(type), list, TRUE, TRUE, TRUE, TRUE, TRUE
    );
}

static ENode* CExpr_TemplArgDepCast(Type* type, UInt32 qual, ENodeList* args) {
    ENode* expr = CExpr_NewTemplDepENode(TDE_CAST);
    expr->data.templdep.u.cast.args = args;
    expr->data.templdep.u.cast.type = type;
    expr->data.templdep.u.cast.qual = qual;
    return expr;
}

static ENode* CExpr_ParseExplicitConversion(Type* type, UInt32 qual) {
    ENodeList* args;
    ENodeList* scan;

#if MWCCPSP
    if (IS_TEMPL_CLASS(type) && !CPARSER_CHECKTEMPLCLASSUSAGE((type), TRUE)) {
#else
    if (IS_TEMPL_CLASS(type) && !CParser_CheckTemplateClassUsage(TEMPL_CLASS(type), TRUE)) {
#endif
        type = TYPE(&stsignedint);
    }

    if (tk == '(') {
        tk = lex();
    } else {
        CError_Error(ERR_LPAREN_EXPECTED);
    }

    args = CExpr_ScanExpressionList(TRUE);
    if (tk != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return nullnode();
    }

    tk = lex();
    if (CTemplTool_IsTemplateArgumentDependentType(type)) {
        return CExpr_TemplArgDepCast(type, qual, args);
    }

    for (scan = args; scan; scan = scan->next) {
        if (CTemplTool_IsTemplateArgumentDependentExpression(scan->node)) {
            return CExpr_TemplArgDepCast(type, qual, args);
        }
    }

    return CExpr_DoExplicitConversion(type, qual, args);
}

static ENode* CExpr_MemberVarAccess(BClassList* path, ObjMemberVar* var, ENode* expr) {
    ENode* accessnode;
    BClassList* varpath;

    CError_ASSERT(1152, path);

    if (TYPE_CLASS(path->type)->sominfo) {
        return CSOM_MemberVarAccess(path, var, expr);
    }

    varpath = NULL;
    if (var->has_path) {
        varpath = OBJ_MEMBER_VAR_PATH(var)->path;
    }
    accessnode = CExpr_GetClassAccessNode(path, varpath, expr, NULL, var->access, TRUE);
    if (!accessnode) {
        return nullnode();
    }

    return CClass_AccessMember(accessnode, var->type, var->qual, var->offset);
}

static Boolean CExpr_IsTemplateFunc(Object* obj) {
    return IS_TEMPL_FUNC(obj->type);
}

static ENode* CExpr_ExplicitTemplateArgCheck(NameResult* pr) {
    NameSpaceObjectList* list;
    NameSpaceObjectList* newhead;
    NameSpaceObjectList* newlist;
    ENode* expr;

    if (pr->object) {
        if (pr->object->otype != OT_OBJECT || !CExpr_IsTemplateFunc(OBJECT(pr->object))) {
            return NULL;
        }

        list = lalloc(sizeof(NameSpaceObjectList));
        memclrw(list, sizeof(NameSpaceObjectList));
        list->object = pr->object;
    } else if (pr->objects) {
        for (list = pr->objects; list; list = list->next) {
            if (list->object->otype == OT_OBJECT && CExpr_IsTemplateFunc(OBJECT(list->object))) {
                newhead = newlist = galloc(sizeof(NameSpaceObjectList));
                *newlist = *list;
                newlist->next = NULL;
                while ((list = list->next)) {
                    if (list->object->otype == OT_OBJECT &&
                        CExpr_IsTemplateFunc(OBJECT(list->object))) {
                        newlist->next = galloc(sizeof(NameSpaceObjectList));
                        newlist = newlist->next;
                        *newlist = *list;
                        newlist->next = NULL;
                    }
                }
                list = newhead;
                break;
            }
        }
        if (!list) {
            return NULL;
        }
    } else {
        return NULL;
    }

    expr = CExpr_NewENode(EOBJLIST);
    expr->rtype = OBJECT(list->object)->type;
    expr->data.objlist.list = list;
    expr->data.objlist.templargs = CTempl_ParseUncheckTemplArgs(NULL, FALSE);

    tk = lex();
    return expr;
}

ENode* CExpr_MakeNameLookupResultExpr(NameResult* pr) {
    ENode* expr;

    if (pr->object) {
        switch (pr->object->otype) {
            case OT_OBJECT:
#if MWCCPSP
                CClass_CheckObjectAccess(NAMERESULT_PATH(pr), OBJECT(pr->object));
#else
                CClass_CheckObjectAccess(pr->basePath, OBJECT(pr->object));
#endif
                return create_objectnode(OBJECT(pr->object));
            case OT_ENUMCONST:
#if MWCCPSP
                CClass_CheckEnumAccess(NAMERESULT_PATH(pr), OBJ_ENUM_CONST(pr->object));
#else
                CClass_CheckEnumAccess(pr->basePath, OBJ_ENUM_CONST(pr->object));
#endif
#if MWCCPSP || MWCC_OLD_LATE
                expr = CExpr_NewENode(EINTCONST);
#else
                expr = lalloc(sizeof(ENode));
                expr->type = EINTCONST;
                expr->cost = 0;
                expr->flags = 0;
#endif
                expr->rtype = OBJ_ENUM_CONST(pr->object)->type;
                expr->data.intval = OBJ_ENUM_CONST(pr->object)->val;
                return expr;
            case OT_MEMBERVAR:
                CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                return nullnode();
            default:
                CError_FATAL(1268);
        }
    }

    if (pr->objects) {
        expr = CExpr_NewENode(EOBJLIST);
        expr->rtype = OBJECT(pr->objects->object)->type;
        expr->data.objlist.list = pr->objects;
        return expr;
    }

    CError_FATAL(1278);
    return NULL;
}

static Type* CExpr_NewPTMType(EMemberInfo* member, Object* obj) {
    TypeMemberPointer* ptm;
    TypeMemberFunc* tmethod;
    BClassList* path;

    ptm = galloc(sizeof(TypeMemberPointer));
    memclrw(ptm, sizeof(TypeMemberPointer));
    ptm->type = TYPEMEMBERPOINTER;

    if (member->list->object->otype == OT_MEMBERVAR) {
        path = member->path;
        while (path->next) {
            path = path->next;
        }
        ptm->size = 4;
        ptm->ty2 = path->type;
        ptm->ty1 = OBJ_MEMBER_VAR(member->list->object)->type;
    } else {
        if (!obj) {
            CError_ASSERT(1306, member->list->object->otype == OT_OBJECT);
            obj = OBJECT(member->list->object);
            CError_ASSERT(1308, IS_TYPE_FUNC(obj->type));
        }

        tmethod = galloc(sizeof(TypeMemberFunc));
        memclrw(tmethod, sizeof(TypeMemberFunc));
        *tmethod = *TYPE_METHOD(obj->type);

        CError_ASSERT(1312, tmethod->args);

        tmethod->args = tmethod->args->next;
        CDecl_MakePTMFuncType(TYPE_FUNC(tmethod));
        tmethod->flags &= ~FUNC_DEFINED;

        ptm->size = 12;
        ptm->ty2 = TYPE(tmethod->theclass);
        ptm->ty1 = TYPE(tmethod);
    }

    return TYPE(ptm);
}

static ENode* CExpr_ParseNameResultExpr(
    NameResult* pr, ENode* expr, Boolean isAddressOf, Boolean allowObjList
) {
    ENode* result;
    ENode* ta_expr;
    TemplateAction* act;
    EMemberInfo* member;
    NameSpaceObjectList* list;
    Object* obj;
    TypeFunc* tfunc;
    SInt32 val;
    TypeEnum* tenum;

    if (pr->type) {
        if (copts.cplusplus) {
            if (IS_TYPE_TEMPLATE(pr->type)) {
                if (TYPE_TEMPLATE(pr->type)->dtype == TEMPLDEP_ARGUMENT &&
                    TYPE_TEMPLATE(pr->type)->u.pid.type == TPT_NONTYPE) {
                    ta_expr = CExpr_NewTemplDepENode(TDE_PARAM);
                    ta_expr->data.templdep.u.pid = TYPE_TEMPLATE(pr->type)->u.pid;
                    tk = lex();
                    return ta_expr;
                }
                if (TYPE_TEMPLATE(pr->type)->dtype == TEMPLDEP_QUALNAME && !pr->is_type) {
                    ta_expr = CExpr_NewTemplDepENode(TDE_QUALNAME);
                    ta_expr->data.templdep.u.qual.type = TYPE_TEMPLATE(pr->type)->u.qual.type;
                    ta_expr->data.templdep.u.qual.name = TYPE_TEMPLATE(pr->type)->u.qual.name;
                    tk = lex();
                    return ta_expr;
                }
            }
            tk = lex();
            return CExpr_ParseExplicitConversion(pr->type, pr->qual);
        }
        CError_ErrorSkip(ERR_EXPRESSION_SYNTAX_ERROR);
        tk = lex();
        return nullnode();
    }

    if (pr->object) {
        switch (pr->object->otype) {
            case OT_OBJECT:
                if (OBJECT(pr->object)->nspace &&
                    OBJECT(pr->object)->nspace->theclass &&
                    (OBJECT(pr->object)->nspace->theclass->flags & CLASS_IS_TEMPL)) {
                    result = CExpr_NewTemplDepENode(TDE_OBJ);
                    result->data.templdep.u.obj = OBJECT(pr->object);
                    tk = lex();
                    return result;
                }
                if (!expr || !IS_TEMPL_FUNC(OBJECT(pr->object)->type)) {
                    if (!IS_TYPE_NONSTATIC_METHOD(OBJECT(pr->object)->type)) {
                        tk = lex();
                        if (tk == '<' && (ta_expr = CExpr_ExplicitTemplateArgCheck(pr))) {
                            return ta_expr;
                        }
                        if (OBJECT(pr->object)->datatype == DLOCAL &&
                            OBJECT(pr->object)->u.var.info->func != cscope_currentfunc) {
                            CError_Error(ERR_ILLEGAL_ACCESS_LOCAL_VARIABLE_FROM_OTHER);
                            return nullnode();
                        }
                        if (OBJECT(pr->object)->datatype == DEXPR) {
                            result =
                                CInline_CopyExpression(OBJECT(pr->object)->u.expr, CopyModeLocal);
                            if (IS_TYPE_POINTER_ONLY((Type*)(expr = (ENode*)result->rtype)) &&
                                ENODE_IS(result, EINTCONST)) {
                                result = makemonadicnode(result, ETYPCON);
                                result->data.monadic->rtype = TYPE(&stunsignedlong);
                            }
                            return result;
                        }
#if MWCCPSP
                        CClass_CheckObjectAccess(NAMERESULT_PATH(pr), OBJECT(pr->object));
#else
                        CClass_CheckObjectAccess(pr->basePath, OBJECT(pr->object));
#endif
                        if (tk == '(' &&
                            allowObjList &&
                            OBJECT(pr->object)->datatype == DFUNC &&
                            copts.cplusplus &&
                            !pr->is_qualified &&
                            !IS_TYPEFUNC_METHOD(TYPE_FUNC(OBJECT(pr->object)->type))) {
                            expr = CExpr_NewENode(EOBJLIST);
                            expr->rtype = OBJECT(pr->object)->type;
                            expr->data.objlist.list = galloc(sizeof(NameSpaceObjectList));
                            expr->data.objlist.list->next = pr->objects;
                            expr->data.objlist.list->object = pr->object;
                            expr->data.objlist.name = OBJECT(pr->object)->name;
                            return expr;
                        }

                        result = create_objectnode(OBJECT(pr->object));
#if OLD_IS(OLD_233)
                        // 2.3.3 (0x46FE60) drops the object expression of a
                        // static member access, side effects and all
                        expr = NULL;
#endif
                        if (expr) {
                            while (ENODE_IS(expr, EINDIRECT)) {
                                expr = expr->data.monadic;
                            }
                            switch (expr->type) {
                                case EINTCONST:
                                case EOBJREF:
#if !MWCCPSP // not a 3.0.1 node kind
                                case EOBJLIST:
#endif
                                    break;
                                default:
                                    result = makecommaexpression(expr, result);
                            }
                        }
                        return result;
                    }
                    if (CClass_IsDestructor(OBJECT(pr->object))) {
                        if ((tk = lex()) != '(') {
                            CError_Error(ERR_LPAREN_EXPECTED);
                            return nullnode();
                        }
                        if ((tk = lex()) != ')') {
                            CError_Error(ERR_RPAREN_EXPECTED);
                            return nullnode();
                        }
                        if (!expr &&
                            (!cscope_currentfunc ||
                             !cscope_currentclass ||
                             !cscope_is_member_func)) {
                            CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                            return nullnode();
                        }
                        if (pr->isambig) {
                            CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                        }

                        if ((expr = CExpr_GetClassAccessNode(
#if MWCCPSP
                                 NAMERESULT_PATH(pr),
#else
                                 pr->basePath,
#endif
                                 NULL,
                                 expr,
                                 OBJECT(pr->object),
                                 pr->object->access,
                                 TRUE
                             ))) {
                            tk = lex();
                            return CABI_DestroyObject(
                                OBJECT(pr->object),
                                expr->data.monadic,
                                CABIDestroyComplete,
                                pr->is_qualified,
                                FALSE
                            );
                        }
                    }
                }
                break;
            case OT_ENUMCONST:
#if MWCCPSP
                CClass_CheckEnumAccess(NAMERESULT_PATH(pr), OBJ_ENUM_CONST(pr->object));
#else
                CClass_CheckEnumAccess(pr->basePath, OBJ_ENUM_CONST(pr->object));
#endif
                if (CInt64_IsZero(&OBJ_ENUM_CONST(pr->object)->val) &&
                    IS_TYPE_ENUM(OBJ_ENUM_CONST(pr->object)->type) &&
                    (tenum = TYPE_ENUM(OBJ_ENUM_CONST(pr->object)->type))->nspace &&
                    tenum->nspace->theclass &&
                    (tenum->nspace->theclass->flags & CLASS_IS_TEMPL)) {
                    val = 0;
                    expr = NULL;
                    for (act = TEMPL_CLASS(tenum->nspace->theclass)->actions; act;
                         act = act->next) {
                        if (act->type == TAT_ENUMERATOR) {
                            if (act->u.enumerator.initexpr) {
                                expr = act->u.enumerator.initexpr;
                                val = 0;
                            } else {
                                val++;
                            }
                            if (act->u.enumerator.objenumconst == OBJ_ENUM_CONST(pr->object)) {
                                CError_ASSERT(1521, expr);
                                expr = CInline_CopyExpression(expr, CopyModeLocal);
                                if (val) {
                                    expr = makediadicnode(
                                        expr, intconstnode(TYPE(&stsignedlong), val), EADD
                                    );
                                }
                                tk = lex();
                                return expr;
                            }
                        }
                    }
                }
#if MWCCPSP || MWCC_OLD_LATE
                result = CExpr_NewENode(EINTCONST);
#else
                result = lalloc(sizeof(ENode));
                result->type = EINTCONST;
                result->cost = 0;
                result->flags = 0;
#endif
                result->rtype = OBJ_ENUM_CONST(pr->object)->type;
                result->data.intval = OBJ_ENUM_CONST(pr->object)->val;
                tk = lex();
                return result;
            case OT_MEMBERVAR:
                if (!isAddressOf || expr || !pr->is_qualified) {
                    if (pr->isambig) {
                        CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                    }
                    result = checkreference(
#if MWCCPSP
                        CExpr_MemberVarAccess(NAMERESULT_PATH(pr), OBJ_MEMBER_VAR(pr->object), expr)
#else
                        CExpr_MemberVarAccess(pr->basePath, OBJ_MEMBER_VAR(pr->object), expr)
#endif
                    );
                    tk = lex();
                    return result;
                }
                break;
            default:
                CError_FATAL(1552);
        }

        member = lalloc(sizeof(EMemberInfo));
        memclrw(member, sizeof(EMemberInfo));
#if MWCCPSP
        member->path = NAMERESULT_PATH(pr);
#else
        member->path = pr->basePath;
#endif
        member->expr = expr;
        member->is_qualified = pr->is_qualified;
        member->isambig = pr->isambig;
        if ((tk = lex()) == '<' && (ta_expr = CExpr_ExplicitTemplateArgCheck(pr))) {
            CError_ASSERT(1564, ENODE_IS(ta_expr, EOBJLIST));
            member->list = ta_expr->data.objlist.list;
            member->templargs = ta_expr->data.objlist.templargs;
        } else {
            member->list = galloc(sizeof(NameSpaceObjectList));
            member->list->next = NULL;
            member->list->object = pr->object;
        }

        result = CExpr_NewENode(EMEMBER);
        result->data.emember = member;
        result->rtype = &stvoid;
        return result;
    }

    if (pr->objects) {
        if ((tk = lex()) == '<' && (ta_expr = CExpr_ExplicitTemplateArgCheck(pr))) {
            CError_ASSERT(1591, ENODE_IS(ta_expr, EOBJLIST));
            for (list = ta_expr->data.objlist.list; list; list = list->next) {
                if (list->object->otype == OT_OBJECT &&
                    IS_TYPE_NONSTATIC_METHOD(OBJECT(list->object)->type)) {
                    member = lalloc(sizeof(EMemberInfo));
                    memclrw(member, sizeof(EMemberInfo));

#if MWCCPSP
                    member->path = NAMERESULT_PATH(pr);
#else
                    member->path = pr->basePath;
#endif
                    member->expr = expr;
                    member->list = ta_expr->data.objlist.list;
                    member->templargs = ta_expr->data.objlist.templargs;
                    member->is_qualified = pr->is_qualified;
                    member->isambig = pr->isambig;

                    result = CExpr_NewENode(EMEMBER);
                    result->data.emember = member;
                    result->rtype = &stvoid;
                    return result;
                }
            }
            return ta_expr;
        }

        for (list = pr->objects; list; list = list->next) {
            if (list->object->otype == OT_OBJECT &&
                IS_TYPE_NONSTATIC_METHOD(OBJECT(list->object)->type)) {
                member = lalloc(sizeof(EMemberInfo));
                memclrw(member, sizeof(EMemberInfo));

#if MWCCPSP
                member->path = NAMERESULT_PATH(pr);
#else
                member->path = pr->basePath;
#endif
                member->expr = expr;
                member->list = pr->objects;
                member->is_qualified = pr->is_qualified;
                member->isambig = pr->isambig;

                result = CExpr_NewENode(EMEMBER);
                result->data.emember = member;
                result->rtype = &stvoid;
                return result;
            }
        }

        if (tk == '<' && (ta_expr = CExpr_ExplicitTemplateArgCheck(pr))) {
            return ta_expr;
        }

        result = CExpr_NewENode(EOBJLIST);
        result->rtype = OBJECT(pr->objects->object)->type;
        result->data.objlist.list = pr->objects;
        if (tk == '(' &&
            copts.cplusplus &&
            allowObjList &&
            !pr->is_qualified &&
            pr->objects->object->otype == OT_OBJECT) {
            result->data.objlist.name = OBJECT(pr->objects->object)->name;
        }
        return result;
    }

    if (pr->name) {
        if (copts.cplusplus && allowObjList) {
            if (lookahead() == '(') {
                result = CExpr_NewENode(EOBJLIST);
                result->rtype = &stvoid;
                result->data.objlist.name = pr->name;
                tk = lex();
                return result;
            }
            CError_Error(ERR_UNDEFINED_IDENTIFIER, pr->name->name);
            tk = lex();
            return nullnode();
        }

        if (lookahead() != '(') {
            CError_Error(ERR_UNDEFINED_IDENTIFIER, pr->name->name);
            tk = lex();
            return nullnode();
        }

        if (copts.checkprotos) {
            CError_Error(ERR_FUNCTION_NO_PROTOTYPE);
        }

        tfunc = galloc(sizeof(TypeFunc));
        memclrw(tfunc, sizeof(TypeFunc));
        tfunc->type = TYPEFUNC;
        tfunc->functype = TYPE(&stsignedint);
        tfunc->args = &oldstyle;
        CDecl_SetFuncFlags(tfunc, 0);

        obj = CParser_NewFunctionObject(NULL);
        obj->name = pr->name;
        obj->sclass = TK_EXTERN;
        obj->nspace = cscope_root;
        obj->type = TYPE(tfunc);

        CScope_AddGlobalObject(obj);
        tk = lex();
        return create_objectrefnode(obj);
    }

    CError_FATAL(1711);
    return NULL;
}

static ENode* CExpr_ParseRotate(Boolean is_right) {
    ENode* expr1;
    ENode* expr2;

    if (lex() != '(') {
        CError_Error(ERR_LPAREN_EXPECTED);
        return nullnode();
    }

    tk = lex();
    expr1 = assignment_expression();

    if (tk != ',') {
        CError_Error(ERR_COMMA_EXPECTED);
        return nullnode();
    }

    tk = lex();
    expr2 = assignment_expression();

    if (tk != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return nullnode();
    }

    if (!IS_TYPE_INT(expr1->rtype)) {
        expr1 = forceintegral(expr1);
    }
    expr2 = integralpromote(expr2);

    tk = lex();
    if (iszero(expr1) || iszero(expr2)) {
        return expr1;
    }

    return makediadicnode(expr1, expr2, is_right ? EROTR : EROTL);
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (1)
#endif
static ENode* CExpr_ParseNextArg(void) {
    NameSpaceObjectList* list;
    NameResult pr;
    ENode* expr;
    SInt32 rounded_size;

    if ((tk = lex()) != '(') {
        CError_Error(ERR_LPAREN_EXPECTED);
        return nullnode();
    }
    if ((tk = lex()) != TK_IDENTIFIER) {
        CError_Error(ERR_IDENTIFIER_EXPECTED);
        return nullnode();
    }

    list = CScope_FindObjectList(&pr, tkidentifier);
    if (!list) {
        CError_Error(ERR_UNDEFINED_IDENTIFIER, tkidentifier->name);
        return nullnode();
    }

    if (list->object->otype != OT_OBJECT || OBJECT(list->object)->datatype != DLOCAL) {
        CError_Error(ERR_UNDEFINED_IDENTIFIER, tkidentifier->name);
        return nullnode();
    }

#if MWCC_OLD
    // b69 (0x468D70): a call to the runtime's __builtin_next_arg with the
    // parameter, returning void* (as 3.0.1); no CMach_RoundedSizeOf
    (void)rounded_size;
    expr = CExpr_NewENode(EFUNCCALL);
    expr->data.funccall.funcref = CExpr_MakeObjRefNode(rt_builtin_next_arg, TRUE);
    expr->data.funccall.args = lalloc(sizeof(ENodeList));
    memclrw(expr->data.funccall.args, sizeof(ENodeList));
    expr->data.funccall.args->node = CExpr_MakeObjRefNode(OBJECT(list->object), TRUE);
    expr->data.funccall.functype = &rt_func;
#else
    rounded_size = CMach_RoundedSizeOf(OBJECT(list->object));
    expr = CExpr_MakeObjRefNode(OBJECT(list->object), TRUE);
    expr = makediadicnode(expr, intconstnode(CABI_GetPtrDiffTType(), rounded_size), EADD);
#endif
    expr->rtype = TYPE(&void_ptr);

    if ((tk = lex()) != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return expr;
    } else {
        tk = lex();
        return expr;
    }
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

static ENode* CExpr_ParseVecStep(void) {
    ENode* expr;
    Type* type;
    SInt32 value;
    DeclInfo di;

    expr = intconstnode(TYPE(&stsignedint), 0);
    if ((tk = lex()) == '(') {
        if (tk == '(' && islookaheaddeclaration()) {
            tk = lex();
            memclrw(&di, sizeof(DeclInfo));
            CParser_GetDeclSpecs(&di, FALSE);
            scandeclarator(&di);
            if (di.name) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }

            if (tk != ')') {
                CError_ErrorSkip(ERR_RPAREN_EXPECTED);
            } else {
                tk = lex();
            }

            type = di.thetype;
            if (IS_TYPE_REFERENCE(type)) {
                type = TPTR_TARGET(type);
            }
        } else {
            expr = unary_expression();
            if (ENODE_IS(expr, EINDIRECT) && ENODE_IS(expr->data.monadic, EBITFIELD)) {
                CError_Error(ERR_ILLEGAL_OPERAND);
            }
            type = expr->rtype;
        }

        CDecl_CompleteType(type);
        if (IS_TYPE_VECTOR(type)) {
            switch (TYPE_STRUCT(type)->stype) {
                case STRUCT_VECTOR_UCHAR:
                case STRUCT_VECTOR_SCHAR:
                case STRUCT_VECTOR_BCHAR:
                    value = 16;
                    break;
                case STRUCT_VECTOR_USHORT:
                case STRUCT_VECTOR_SSHORT:
                case STRUCT_VECTOR_BSHORT:
                case STRUCT_VECTOR_PIXEL:
                    value = 8;
                    break;
                default:
                    value = 4;
            }
            expr = intconstnode(TYPE(&stsignedint), value);
        } else {
            PPCError_Error(PPCERR_ALTIVEC_INVALID_ARGUMENT, "vec_step", "vec_step", type, 0);
        }
    } else {
        CError_Error(ERR_LPAREN_EXPECTED);
    }

    return expr;
}

static SInt32 CExpr_BuiltInComputeAlign(Type* type) {
    return CMACH_TYPE_ALIGN(type);
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (625)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 635 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -631 // b137 asserts
#endif
static SInt32 CExpr_AtomTypeID(UInt8 integral) {
    switch (integral) {
        case IT_BOOL:
            return 1;
        case IT_CHAR:
            return 2;
        case IT_SCHAR:
            return 3;
        case IT_UCHAR:
            return 4;
        case IT_WCHAR_T:
            return 5;
        case IT_SHORT:
            return 6;
        case IT_USHORT:
            return 7;
        case IT_INT:
            return 8;
        case IT_UINT:
            return 9;
        case IT_LONG:
            return 10;
        case IT_ULONG:
            return 10;
        case IT_LONGLONG:
            return 12;
        case IT_ULONGLONG:
            return 13;
        case IT_FLOAT:
            return 14;
        case IT_SHORTDOUBLE:
            return 15;
        case IT_DOUBLE:
            return 16;
        case IT_LONGDOUBLE:
            return 17;
        case IT_17:
            return 32;
        case IT_18:
            return 33;
        case IT_VEC2X32FLOAT:
            return 34;
        case IT_20:
            return 35;
        case IT_21:
            return 36;
        case IT_22:
            return 37;
        case IT_23:
            return 38;
        case IT_24:
            return 39;
        default:
#if OLD_IS(OLD_233)
            CError_FATAL(1856);
#else
            CError_FATAL(1976);
#endif
            return 0;
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

static SInt32 CExpr_BuiltInComputeType(Type* type) {
    switch (type->type) {
        case TYPEINT:
            return 0x100 | CExpr_AtomTypeID(TYPE_INTEGRAL(type)->integral);
        case TYPEFLOAT:
            return 0x200 | CExpr_AtomTypeID(TYPE_INTEGRAL(type)->integral);
        case TYPEENUM:
            return 0x400 | (CExpr_BuiltInComputeType(TYPE_ENUM(type)->enumtype) & 0xFF);
        case TYPEPOINTER:
            return 0x800;
        case TYPEARRAY:
            return 0x1000;
        case TYPESTRUCT:
            return 0x2000;
        case TYPECLASS:
            return 0x2000;
        case TYPEMEMBERPOINTER:
            return 0x4000;
        case TYPEFUNC:
            return 0x8000;
        default:
            CError_Error(ERR_ILLEGAL_TYPE);
        case TYPEVOID:
            return 0;
    }
}

static SInt32 CExpr_BuiltInClassifyType(Type* type) {
    switch (type->type) {
        case TYPEVOID:
            return 0;
        case TYPEFUNC:
            return 10;
        case TYPEENUM:
            return 3;
        case TYPEINT:
            return 1;
        case TYPEFLOAT:
            return 8;
        case TYPEPOINTER:
        case TYPEMEMBERPOINTER:
            return 5;
        case TYPEARRAY:
            return 14;
        case TYPESTRUCT:
            return 12;
        case TYPECLASS:
            return 12;
        case TYPEBITFIELD:
            return -1;
        case TYPETEMPLATE:
            return -1;
        default:
            return -1;
    }
}

static SInt32 CExpr_BuiltInComputeVArgType(Type* type) {
    SInt32 result;

    switch (type->type) {
        case TYPESTRUCT:
            if (IS_TYPE_VECTOR(type)) {
                result = 4;
                break;
            }
        case TYPECLASS:
            result = 0;
            break;
        case TYPEFLOAT:
#if MWCCPSP
            if (COPTS_GONE(soft_float)) {
#else
#if MWCC_OLD
            if (COPTS_X.soft_float) {
#else
            if (copts.soft_float) {
#endif
#endif
                if (TYPE_INTEGRAL(type)->integral == IT_FLOAT) {
                    result = 1;
#if MWCCPSP
                } else if (COPTS_GONE(incompatible_sfpe_double_params)) {
#else
#if MWCC_OLD
                } else if (COPTS_X.incompatible_sfpe_double_params) {
#else
                } else if (copts.incompatible_sfpe_double_params) {
#endif
#endif
                    result = 4;
                } else {
                    result = 2;
                }
            } else {
                result = 3;
            }
            break;
        case TYPEINT:
        case TYPEENUM:
            if (TYPE_INTEGRAL(type)->integral == IT_LONGLONG ||
                TYPE_INTEGRAL(type)->integral == IT_ULONGLONG) {
                result = 2;
            } else {
                result = 1;
            }
            break;
        default:
            result = 1;
            break;
    }
    return result;
}

static Type* CExpr_ParseTypeExpression(Boolean* isZero) {
    ENode* expr;
    Type* type;
    DeclInfo di;

    if (isZero) {
        *isZero = FALSE;
    }
    tk = lex();
    if (tk == '(' && islookaheaddeclaration()) {
        tk = lex();
        memclrw(&di, sizeof(DeclInfo));
        CParser_GetDeclSpecs(&di, FALSE);
        scandeclarator(&di);
        if (di.name) {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
        }

        if (tk != ')') {
            CError_ErrorSkip(ERR_RPAREN_EXPECTED);
        } else {
            tk = lex();
        }

        type = di.thetype;
        if (IS_TYPE_REFERENCE(type)) {
            type = TPTR_TARGET(type);
        }
    } else {
        expr = unary_expression();
        if (ENODE_IS(expr, EINDIRECT) && ENODE_IS(expr->data.monadic, EBITFIELD)) {
            CError_Error(ERR_ILLEGAL_OPERAND);
        }

        if (isZero) {
            *isZero = ENODE_IS(expr, EINTCONST) && CInt64_IsZero(&expr->data.intval);
        }

        type = expr->rtype;
    }

    CDecl_CompleteType(type);
    return type;
}

static ENode* CExpr_ParseBuiltin(SInt32 (*parser)(Type*)) {
    ENode* expr;
    expr = intconstnode(TYPE(&stsignedint), 0);
    CInt64_SetLong(&expr->data.intval, parser(CExpr_ParseTypeExpression(NULL)));
    return expr;
}

static ENode* CExpr_ParseBuiltin_isintconst(void) {
    ENode* expr;
    expr = intconstnode(TYPE(&stsignedint), 0);

    tk = lex();
    if (tk != '(') {
        CError_ErrorSkip(ERR_DECLARATION_SYNTAX_ERROR);
    } else {
        tk = lex();
    }

    if (ENODE_IS(expression(), EINTCONST)) {
        CInt64_SetLong(&expr->data.intval, 1);
    }

    if (tk != ')') {
        CError_ErrorSkip(ERR_RPAREN_EXPECTED);
    } else {
        tk = lex();
    }

    return expr;
}

#if MWCC_OLD_LATE
extern ENode* CFunc_StatementExpression(void); // CFunc.c
#endif
#if MWCCPSP
extern SInt32 data_006247B8; // numbers strings in inline functions (reset by CParser_Setup)
static ENode* CExpr_ParseTypeOp(UInt8 kind);
extern ENode* func_00517250(void); // __builtin_next_arg
extern Object* data_00624720; // the __builtin_next_arg runtime function

// 3.0.1 (0x517250): __builtin_next_arg(parameter): a call to the runtime's
// __builtin_next_arg with the parameter, returning void*
ENode* func_00517250(void) {
    NameResult pr;
    ENode* call;
    NameSpaceObjectList* list;

    if ((tk = lex()) != '(') {
        CError_Error(ERR_LPAREN_EXPECTED);
        return nullnode();
    }
    if ((tk = lex()) != TK_IDENTIFIER) {
        CError_Error(ERR_IDENTIFIER_EXPECTED);
        return nullnode();
    }
    if (!(list = CScope_FindObjectList(&pr, tkidentifier))) {
        CError_Error(ERR_UNDEFINED_IDENTIFIER, tkidentifier->name);
        return nullnode();
    }
    if (list->object->otype != OT_OBJECT || OBJECT(list->object)->datatype != DLOCAL) {
        CError_Error(ERR_UNDEFINED_IDENTIFIER, tkidentifier->name);
        return nullnode();
    }

    call = CExpr_NewENode(EFUNCCALL);
    call->data.funccall.funcref = CExpr_MakeObjRefNode(data_00624720, 1);
    call->data.funccall.args = lalloc(sizeof(ENodeList));
    memclrw(call->data.funccall.args, sizeof(ENodeList));
    call->data.funccall.args->node = CExpr_MakeObjRefNode(OBJECT(list->object), 1);
    call->data.funccall.functype = &rt_func;
    call->rtype = TYPE(&void_ptr);
    if ((tk = lex()) != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return call;
    }
    tk = lex();
    return call;
}
extern ENode* func_00469000(void); // GCC statement expression ({ ... })

#if MWCCPS2
inline static ENode* s_expression301(void);
#endif
static ENode* CExpr_NameResultExpr(NameResult* pr, ENode* expr, Boolean isAddressOf);
ENode* CExpr_ObjAccessExpr(EObjAccess* acc, Boolean isAddressOf);

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
#if MWCC_ARM
extern ENode* func_00505D30(Type* type, UInt32 qual); // a compound literal (CInit.c 0x495F50)

// b137 0x4B18C0: (type){...}
static ENode* CExpr_CompoundLiteral(void) {
    DeclInfo di;
    ENode* expr;

    tk = lex();
    memclrw(&di, sizeof(DeclInfo));
    CParser_GetDeclSpecs(&di, FALSE);
    scandeclarator(&di);
    if (tk != ')') {
        CError_ErrorSkip(ERR_RPAREN_EXPECTED);
    } else {
        tk = lex();
    }
    if (di.name != NULL) {
        CError_Error(ERR_ILLEGAL_TYPE_CAST);
    }
    if (tk != '{') {
        CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
        return nullnode();
    }
    if (!(expr = func_00505D30(di.thetype, di.qual))) {
        return nullnode();
    }
    if (ENODE_IS(expr, EINDIRECT)) {
        ENode_AddFlags(expr, 0x8000);
    }
    return expr;
}
#endif

// 0x516530
static ENode* primary_expression(Boolean isAddressOf) {
    NameResult pr;
    ENode* expr;

    switch (tk) {
        case TK_TRUE:
            expr = CExpr_NewENode(EINTCONST);
            expr->rtype = TYPE(&stbool);
            CInt64_SetLong(&expr->data.intval, 1);
            tk = lex();
            return expr;
        case TK_FALSE:
            expr = CExpr_NewENode(EINTCONST);
            expr->rtype = TYPE(&stbool);
            CInt64_SetLong(&expr->data.intval, 0);
            tk = lex();
            return expr;
        case TK_INTCONST:
            expr = CExpr_NewENode(EINTCONST);
            expr->rtype = TYPE(atomtype());
            expr->data.intval = tkintconst;
            tk = lex();
            return expr;
        case TK_FLOATCONST:
            expr = CExpr_NewENode(EFLOATCONST);
            expr->rtype = TYPE(atomtype());
            expr->data.floatval = tkfloatconst;
            tk = lex();
            return expr;
        case TK_STRING:
            expr = CExpr_NewENode(ESTRINGCONST);
            expr->rtype =
                CDecl_NewArrayType(ispascalstring ? TYPE(&stunsignedchar) : TYPE(&stchar), tksize);
            expr->data.string.size = tksize;
            expr->data.string.data = tkstring;
            expr->data.string.ispascal = ispascalstring;
            if (cscope_currentfunc && !CParser_HasInternalLinkage(cscope_currentfunc)) {
                CError_ASSERT(3003, IS_TYPE_FUNC(cscope_currentfunc->type));
                if ((cscope_currentfunc->qual & Q_INLINE) ||
                    (TYPE_FUNC(cscope_currentfunc->type)->flags & FUNC_IS_TEMPL)) {
                    expr->data.string.inlineid = ++data_006247B8;
                }
            }
            if (copts.const_strings) {
                expr->flags = ENODE_FLAG_CONST;
            }
            expr = makemonadicnode(expr, EINDIRECT);
            expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
            tk = lex();
            return expr;
        case TK_STRING_WIDE:
            expr = CExpr_NewENode(ESTRINGCONST);
            expr->rtype = CDecl_NewArrayType(CParser_GetWCharType(), tksize);
            expr->data.string.size = tksize;
            expr->data.string.data = tkstring;
            expr->data.string.ispascal = ispascalstring;
            if (cscope_currentfunc && !CParser_HasInternalLinkage(cscope_currentfunc)) {
                CError_ASSERT(3003, IS_TYPE_FUNC(cscope_currentfunc->type));
                if ((cscope_currentfunc->qual & Q_INLINE) ||
                    (TYPE_FUNC(cscope_currentfunc->type)->flags & FUNC_IS_TEMPL)) {
                    expr->data.string.inlineid = ++data_006247B8;
                }
            }
            if (copts.const_strings) {
                expr->flags = ENODE_FLAG_CONST;
            }
            expr = makemonadicnode(expr, EINDIRECT);
            expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
            tk = lex();
            return expr;
        case TK_THIS:
        case TK_SELF:
            expr = CClass_CreateThisSelfExpr();
            if (!expr) {
                expr = nullnode();
            }
            tk = lex();
            return expr;
        case '(':
#if MWCC_ARM // b137 0x4B1C82: a compound literal (type){...} is a primary expression
            if ((copts.c9x || copts.gcc_extensions || !copts.ANSIstrict) &&
                islookaheaddeclaration()) {
                return CExpr_CompoundLiteral();
            }
#endif
            tk = lex();
            if (tk == '{') {
                if (copts.ANSIstrict && !copts.gcc_extensions) {
                    CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
                    return nullnode();
                }
                return func_00469000();
            }
#if MWCCPS2
            expr = s_expression301();
#else
            expr = s_expression();
#endif
            if (tk != ')') {
                CError_ErrorSkip(ERR_RPAREN_EXPECTED);
            } else {
                tk = lex();
            }
#if MWCC_ARM // b137 0x4B1FFC: only with -gccext, and the flag is 8
            if (ENODE_IS(expr, EASS) && copts.gcc_extensions) {
                ENode_AddFlags(expr, 8);
            }
#else
            if (ENODE_IS(expr, EASS)) {
                expr->flags |= ENODE_FLAG_PARENS;
            }
#endif
            return expr;
        case TK_IDENTIFIER:
            if (tkidentifier->name[0] == '_' && tkidentifier->name[1] == '_') {
                if (!strcmp(tkidentifier->name, "__builtin_align")) {
                    return CExpr_ParseTypeOp(3);
                }
                if (!strcmp(tkidentifier->name, "__builtin_type") ||
                    !strcmp(tkidentifier->name, "__builtin_ntype")) {
                    return CExpr_ParseTypeOp(4);
                }
                if (!strcmp(tkidentifier->name, "__builtin_vargtype")) {
                    return CExpr_ParseTypeOp(5);
                }
                if (!strcmp(tkidentifier->name, "__builtin_classify_type")) {
                    return CExpr_ParseTypeOp(6);
                }
                if (!strcmp(tkidentifier->name, "__builtin_next_arg")) {
                    return func_00517250();
                }
            }
        case '~':
        case TK_OPERATOR:
        case TK_INHERITED:
        case TK_COLON_COLON:
            if (CScope_ParseExprName(&pr)) {
                return CExpr_NameResultExpr(&pr, NULL, isAddressOf);
            }
            tk = lex();
            return nullnode();
    }

    CError_ErrorSkip(ERR_EXPRESSION_SYNTAX_ERROR);
    return nullnode();
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#else
static ENode* primary_expression(Boolean isAddressOf) {
    NameResult pr;
    ENode* expr;

    switch (tk) {
        case TK_TRUE:
#if MWCCPSP || MWCC_OLD_LATE
            expr = CExpr_NewENode(EINTCONST);
#else
            expr = lalloc(sizeof(ENode));
            expr->type = EINTCONST;
            expr->cost = 0;
            expr->flags = 0;
#endif
            expr->rtype = TYPE(&stbool);
            CInt64_SetULong(&expr->data.intval, 1);
            tk = lex();
            return expr;
        case TK_FALSE:
#if MWCCPSP || MWCC_OLD_LATE
            expr = CExpr_NewENode(EINTCONST);
#else
            expr = lalloc(sizeof(ENode));
            expr->type = EINTCONST;
            expr->cost = 0;
            expr->flags = 0;
#endif
            expr->rtype = TYPE(&stbool);
            CInt64_SetULong(&expr->data.intval, 0);
            tk = lex();
            return expr;
        case TK_INTCONST:
#if MWCC_OLD_LATE
            expr = CExpr_NewENode(EINTCONST);
#else
            expr = lalloc(sizeof(ENode));
#endif
#if MWCC_OLD
#if !MWCC_OLD_LATE
            // as TK_FLOATCONST below: promote() turns this node into a float
            // constant in place (a cast or an argument converted to float),
            // which keeps the hascall byte lalloc left; native takes b69's
            // usual 0
#if MWCCPSP_NATIVE
            expr->hascall = mwcc_ub_fill("hascall", 0);
#else
            expr->hascall = 0;
#endif
#endif
#endif
#if !MWCC_OLD_LATE
            expr->type = EINTCONST;
            expr->cost = 0;
            expr->flags = 0;
#endif
            expr->rtype = TYPE(atomtype());
            expr->data.intval = tkintconst;
            tk = lex();
            return expr;
        case TK_FLOATCONST:
            expr = lalloc(sizeof(ENode));
#if MWCC_OLD
            // b69 (0x469350) leaves this node's ignored/hascall bytes as lalloc
            // found them, and the back end's call_function (0x4A4063) evaluates
            // an argument whose hascall byte is set before the others; a float
            // constant keeps that byte (expand returns early for it). b69's
            // 32-bit arena reads 0 there for 508 of 587 float-constant arguments
            // in a corpus sample (ptrace at 0x4A4063); the native arena holds
            // other bytes, so native takes b69's usual value.
#if MWCCPSP_NATIVE
            expr->hascall = mwcc_ub_fill("hascall", 0);
#else
            expr->hascall = 0;
#endif
#endif
            expr->type = EFLOATCONST;
            expr->cost = 0;
            expr->flags = 0;
            expr->rtype = TYPE(atomtype());
            expr->data.floatval = tkfloatconst;
            tk = lex();
            return expr;
        case TK_STRING:
            expr = CExpr_NewENode(ESTRINGCONST);
            expr->rtype =
                CDecl_NewArrayType(ispascalstring ? TYPE(&stunsignedchar) : TYPE(&stchar), tksize);
            expr->data.string.size = tksize;
            expr->data.string.data = tkstring;
            expr->data.string.ispascal = ispascalstring;
            if (copts.const_strings) {
                expr->flags = ENODE_FLAG_CONST;
            }
            expr = makemonadicnode(expr, EINDIRECT);
            expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
            tk = lex();
            return expr;
        case TK_STRING_WIDE:
            expr = CExpr_NewENode(ESTRINGCONST);
            expr->rtype = CDecl_NewArrayType(CParser_GetWCharType(), tksize);
            expr->data.string.size = tksize;
            expr->data.string.data = tkstring;
            expr->data.string.ispascal = ispascalstring;
            if (copts.const_strings) {
                expr->flags = ENODE_FLAG_CONST;
            }
            expr = makemonadicnode(expr, EINDIRECT);
            expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
            tk = lex();
            return expr;
        case TK_THIS:
        case TK_SELF:
            expr = CClass_CreateThisSelfExpr();
            if (!expr) {
                expr = nullnode();
            }
            tk = lex();
            return expr;
        case TK_AT_SELECTOR:
            return CObjC_ParseSelectorExpression();
        case TK_AT_ENCODE:
            return CObjC_ParseEncodeExpression();
        case TK_AT_PROTOCOL:
            return CObjC_ParseProtocolExpression();
        case '@':
#if MWCC_OLD
            if (COPTS_X.objective_c) {
#else
            if (copts.objective_c) {
#endif
                return CObjC_ParseAtExpression();
            }
            break;
        case '(':
            tk = lex();
#if MWCC_OLD_LATE
            // GCC statement expression ({ ... }) (b52 0x47A3A0, as 3.0.1)
            if (tk == '{') {
                if (copts.ANSIstrict && !copts.gcc_extensions) {
                    CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
                    return nullnode();
                }
                return CFunc_StatementExpression();
            }
#endif
            expr = s_expression();
            if (tk != ')') {
                CError_ErrorSkip(ERR_RPAREN_EXPECTED);
            } else {
                tk = lex();
            }
            if (ENODE_IS(expr, EASS)) {
                expr->flags |= ENODE_FLAG_PARENS;
            }
            return expr;
        case '[':
#if MWCC_OLD
            if (COPTS_X.objective_c) {
#else
            if (copts.objective_c) {
#endif
                return CObjC_ParseMessageExpression();
            }
            break;
        case TK_IDENTIFIER:
            if (tkidentifier->name[0] == '_' && tkidentifier->name[1] == '_') {
                if (!strcmp(tkidentifier->name, "__builtin_align")) {
                    return CExpr_ParseBuiltin(CExpr_BuiltInComputeAlign);
                }
                if (!strcmp(tkidentifier->name, "__builtin_ntype")) {
                    return CExpr_ParseBuiltin(CExpr_BuiltInComputeType);
                }
                if (!strcmp(tkidentifier->name, "__builtin_type") ||
                    !strcmp(tkidentifier->name, "__builtin_vargtype")) {
                    return CExpr_ParseBuiltin(CExpr_BuiltInComputeVArgType);
                }
                if (!strcmp(tkidentifier->name, "__builtin_classify_type")) {
                    return CExpr_ParseBuiltin(CExpr_BuiltInClassifyType);
                }
                if (!strcmp(tkidentifier->name, "__builtin_next_arg")) {
                    return CExpr_ParseNextArg();
                }
            }
#if MWCC_OLD
            if (COPTS_X.altivec_model && !strcmp("vec_step", tkidentifier->name)) {
#else
            if (copts.altivec_model && !strcmp("vec_step", tkidentifier->name)) {
#endif
                return CExpr_ParseVecStep();
            }
            if (!strcmp("_INFO", tkidentifier->name) ||
                !strcmp("_var_arg_typeof", tkidentifier->name)) {
                return CExpr_ParseBuiltin(CExpr_BuiltInComputeVArgType);
            }
        case '~':
        case TK_OPERATOR:
        case TK_INHERITED:
        case TK_COLON_COLON:
            if (CScope_ParseExprName(&pr)) {
                return CExpr_ParseNameResultExpr(&pr, NULL, isAddressOf, TRUE);
            }
            tk = lex();
            return nullnode();
    }

    CError_ErrorSkip(ERR_EXPRESSION_SYNTAX_ERROR);
    return nullnode();
}
#endif
#if MWCCPSP

#endif
#if MWCCPSP
// 3.0.1 template-dependent node kinds used below (the numbering differs
// from 2.4.7's TemplDepSubType)
#define TDE301_PARAM 0
#define TDE301_QUALNAME 3
#define TDE301_QUALTEMPL 4
#define TDE301_OBJACCESS 5
#define TDE301_LOCAL 8
#define TDE301_ENUMVAL 0x10
// TypeTemplDep kind 7: an enumerator of a class template's enum
// (u: the enum, the enumerator's own initializer or NULL)
#define TEMPLDEP_ENUMVAL 7
#define TEMPLDEP_ENUMVAL_ENUM(tt) ((TypeEnum*)(tt)->u.array.type)
#define TEMPLDEP_ENUMVAL_INIT(tt) ((tt)->u.array.index)

typedef struct TDEEnumVal {
    ENode* expr; // the last explicit initializer + n
    TypeEnum* tenum;
    UInt32 qual;
} TDEEnumVal;

extern NameSpaceObjectList* CScope_CopyNameSpaceObjectList(
    NameSpaceObjectList* list, Boolean global
); // 0x4ED0D0
static void CExpr_ObjAccessUnalias(EObjAccess* acc);
static ENode* CExpr_MemberVarAccess301(
    ENode* expr, TypeClass* tclass, TypeClass* memberclass, ObjMemberVar* ivar
);
ENode* CExpr_ClassAccessNode301(
    ENode* expr,
    TypeClass* tclass,
    TypeClass* memberclass,
    Object* obj,
    ObjMemberVar* ivar,
    Boolean unused
);
extern ENode* func_004E23B0(
    TypeClass* tclass, TypeClass* memberclass, ObjMemberVar* ivar, ENode* expr
); // SOM member variable access
extern void func_00500ED0(
    void* a, void* b, void* c, AccessType access, void* obj, void* unk
); // CClass_CheckPathAccess

static NameSpaceObjectList* CExpr_DropTypeObjects(NameSpaceObjectList* list);

ENode* getpointertomemberfunc301(ENode* expr, Type* type, Boolean a, Boolean b, Boolean c);
// 0x516F40: __builtin_classify_type
static SInt32 func_00516F40(Type* type) {
    switch (type->type) {
        case TYPEVOID:
            return 0;
        case TYPEFUNC:
            return 10;
        case TYPEENUM:
            return 3;
        case TYPEINT:
            return 1;
        case TYPEFLOAT:
            return 8;
        case TYPEPOINTER:
        case TYPEMEMBERPOINTER:
            if (TPTR_TARGET(type)->type == TYPEFUNC) {
                return 12;
            }
            return 5;
        case TYPEARRAY:
            return 14;
        case TYPESTRUCT:
            return 12;
        case TYPECLASS:
            return 12;
        case TYPEBITFIELD:
            return -1;
        case TYPETEMPLATE:
            return -1;
        default:
            return -1;
    }
}
extern SInt32 func_00516FB0(Type* type); // __builtin_type / __builtin_ntype
extern void func_00464B40(Type* type);

// 0x516D60: the value of a type operator: 0 sizeof, 1 __alignof__, 3
// __builtin_align, 4 __builtin_type, 5 __builtin_vargtype, 6
// __builtin_classify_type; template-dependent operands make a dependent node
ENode* CExpr_TypeOpValue(UInt8 kind, Type* type, ENode* expr) {
    Type* rtype;
    ENode* result;
    SInt32 value;

    switch (kind) {
        case 0:
        case 1:
            rtype = CABI_GetSizeTType();
            break;
        case 2:
            rtype = NULL;
            break;
        case 3:
        case 4:
        case 5:
        case 6:
            rtype = TYPE(&stsignedint);
            break;
        default:
            CError_FATAL(2829);
    }

    if (expr) {
        if (CTemplTool_IsTemplDepExpr(expr)) {
            result = CExpr_NewTemplDepENode(TDE_SIZEOF);
            result->data.templdep.u.typeop.operand = expr;
            result->data.templdep.u.typeop.kind = kind;
            result->data.templdep.u.typeop.isexpr = TRUE;
            return result;
        }
        type = expr->rtype;
    }

    if (CTemplTool_IsTemplateArgumentDependentType(type)) {
        result = CExpr_NewTemplDepENode(TDE_SIZEOF);
        result->data.templdep.u.typeop.operand = type;
        result->data.templdep.u.typeop.kind = kind;
        result->data.templdep.u.typeop.isexpr = FALSE;
        return result;
    }

    CDecl_CompleteType(type);
    value = 0;
    switch (kind) {
        case 0:
            if (!type->size) {
                if (copts.gcc_extensions && (IS_TYPE_FUNC(type) || IS_TYPE_VOID(type))) {
                    value = 1;
                    break;
                }
                if (IS_TYPE_STRUCT(type) || IS_TYPE_CLASS(type)) {
                    CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, type, 0);
                } else {
                    CError_Error(ERR_ILLEGAL_TYPE);
                }
            }
            value = type->size;
            break;
        case 1:
            if (!type->size) {
                if (IS_TYPE_STRUCT(type) || IS_TYPE_CLASS(type)) {
                    CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, type, 0);
                } else {
                    CError_Error(ERR_ILLEGAL_TYPE);
                }
            }
            if (!(value = CMACH_TYPE_ALIGN(type))) {
                value = 1;
            }
            break;
        case 2:
            CError_FATAL(2897);
        case 3:
            value = CMACH_TYPE_ALIGN(type);
            break;
        case 4:
            value = func_00516FB0(type);
            break;
        case 5:
            switch (type->type) {
                case TYPEINT:
                case TYPEFLOAT:
                case TYPEENUM:
                case TYPEPOINTER:
                    break;
                default:
                    func_00464B40(type);
            }
            CError_FATAL(2912);
        case 6:
            value = func_00516F40(type);
            break;
        default:
            CError_FATAL(2919);
    }

    return intconstnode(rtype, value);
}

// 0x516C00: a type operator's operand, `(type-id)` or a unary expression
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -686 // b137 asserts
#endif
static ENode* CExpr_ParseTypeOp(UInt8 kind) {
    DeclInfo di;
    ENode* expr;
    Type* type;

    tk = lex();
    if (tk == '(' && islookaheaddeclaration()) {
        tk = lex();
        memclrw(&di, sizeof(DeclInfo));
        CParser_GetDeclSpecs(&di, FALSE);
        scandeclarator(&di);
#if MWCC_PS2_SHARED
        if (di.name != NULL) {
#else
        if (di.name) {
#endif
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
        }
        if (tk == ')') {
            tk = lex();
        } else {
            CError_ErrorSkip(ERR_RPAREN_EXPECTED);
        }
        type = di.thetype;
        if (IS_TYPE_REFERENCE(type)) {
            type = TPTR_TARGET(type);
        }
    } else {
        expr = unary_expression();
        if (CTemplTool_IsTemplDepExpr(expr)) {
            return CExpr_TypeOpValue(kind, NULL, expr);
        }
        if (ENODE_IS(expr, EOBJACCESS) && expr->data.objaccess.nonstatic) {
            expr = getpointertomemberfunc301(expr, NULL, FALSE, TRUE, FALSE);
        }
        if (ENODE_IS(expr, EINDIRECT) && ENODE_IS(expr->data.monadic, EBITFIELD)) {
            CError_Error(ERR_ILLEGAL_OPERAND);
        }
        if (kind == 2 && ENODE_IS(expr, EINTCONST) && CInt64_IsZero(&expr->data.intval)) {
            CError_FATAL(2967);
        }
        type = expr->rtype;
    }

    CDecl_CompleteType(type);
    return CExpr_TypeOpValue(kind, type, NULL);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

// 0x517440: the expression for a looked-up name (`expr`: the object of a
// member access)
static ENode* CExpr_NameResultExpr(NameResult* pr, ENode* expr, Boolean isAddressOf) {
    EObjAccess acc;
    NameSpaceObjectList* list;
    NameSpaceObjectList* templs;
    NameSpaceObjectList* copy;
    ENode* result;
    TypeTemplDep* tt;
    TypeTemplDep* inner;
    TypeFunc* tfunc;
    Object* obj;

    if (pr->type) {
        if (expr) {
            CError_Error(310);
        }
        if (!copts.cplusplus) {
            CError_ErrorSkip(ERR_EXPRESSION_SYNTAX_ERROR);
            tk = lex();
            return nullnode();
        }
        if (IS_TYPE_TEMPLATE(pr->type)) {
            tt = TYPE_TEMPLATE(pr->type);
            if (tt->dtype == TEMPLDEP_ARGUMENT && tt->u.pid.type == TPT_NONTYPE) {
                result = CExpr_NewTemplDepENode(TDE301_PARAM);
                result->data.templdep.u.pid = TYPE_TEMPLATE(pr->type)->u.pid;
                tk = lex();
                return result;
            }
            if (!pr->is_type) {
                if (tt->dtype == TEMPLDEP_QUALNAME) {
                    result = CExpr_NewTemplDepENode(TDE301_QUALNAME);
                    result->data.templdep.u.qual.type = TYPE_TEMPLATE(pr->type)->u.qual.type;
                    result->data.templdep.u.qual.name = TYPE_TEMPLATE(pr->type)->u.qual.name;
                    tk = lex();
                    return result;
                }
                if (tt->dtype == TEMPLDEP_QUALTEMPL) {
                    inner = tt->u.qualtempl.type;
                    CError_ASSERT(
                        2056, IS_TYPE_TEMPLATE(inner) && inner->dtype == TEMPLDEP_QUALNAME
                    );
                    result = CExpr_NewTemplDepENode(TDE301_QUALTEMPL);
                    result->data.templdep.u.qual.type =
                        TYPE_TEMPLATE(pr->type)->u.qualtempl.type->u.qual.type;
                    result->data.templdep.u.qual.name =
                        TYPE_TEMPLATE(pr->type)->u.qualtempl.type->u.qual.name;
                    ((TemplArg**)&result->data)[2] = TYPE_TEMPLATE(pr->type)->u.qualtempl.args;
                    tk = lex();
                    return result;
                }
            }
        }
        tk = lex();
        return CExpr_ParseExplicitConversion(pr->type, pr->qual);
    }

    CError_ASSERT(2077, !pr->object || (pr->objects && pr->objects->object == pr->object));

    if (pr->objects) {
        memclrw(&acc, sizeof(EObjAccess));
        acc.list = CExpr_DropTypeObjects(pr->objects);
        acc.tclass = (TypeClass*)pr->basePath; // 3.0.1: the class at +0x18, the path at +0x1C
        acc.memberclass = pr->memberclass;
        acc.templargs = NULL;
        acc.expr = expr;
        acc.name = NULL;
        acc.is_qualified = pr->is_qualified;
        acc.isambig = pr->isambig;

        obj = OBJECT(acc.list->object);
        if (obj->otype == OT_OBJECT && obj->datatype == DEXPR) {
            result = CInline_CopyExpression(obj->u.expr, CopyModeLocal);
            if (IS_TYPE_POINTER_ONLY(result->rtype) && ENODE_IS(result, EINTCONST)) {
                result = makemonadicnode(result, ETYPCON);
                result->data.monadic->rtype = TYPE(&stunsignedint);
            }
            tk = lex();
            return result;
        }

        tk = lex();
        if (tk == '<') {
            templs = NULL;
            for (list = pr->objects; list; list = list->next) {
                if (list->object->otype == OT_OBJECT && IS_TEMPL_FUNC(OBJECT(list->object)->type)) {
                    copy = lalloc(sizeof(NameSpaceObjectList));
                    *copy = *list;
                    copy->next = templs;
                    templs = copy;
                }
            }
            if (templs) {
                acc.list = templs;
                acc.templargs = CTempl_ParseUncheckTemplArgs(NULL, FALSE);
                tk = lex();
            }
        }

        for (list = pr->objects; list; list = list->next) {
            if (list->object->otype == OT_OBJECT &&
                IS_TYPE_NONSTATIC_METHOD(OBJECT(list->object)->type)) {
                acc.nonstatic = TRUE;
            }
        }

        if (tk == '(' && copts.cplusplus && !acc.is_qualified && !acc.nonstatic && !acc.templargs) {
            acc.name = OBJECT(acc.list->object)->name;
        }
        return CExpr_ObjAccessExpr(&acc, isAddressOf);
    }

    if (!pr->name) {
        if (pr->is_destructor) {
            CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
            tk = lex();
            return nullnode();
        }
        CError_FATAL(2091);
    }

    if (copts.cplusplus && !expr) {
        if (lookahead() == '(') {
            result = CExpr_NewENode(EOBJACCESS);
            result->rtype = &stvoid;
            result->data.objaccess.name = pr->name;
            tk = lex();
            return result;
        }
        CError_Error(ERR_UNDEFINED_IDENTIFIER, pr->name->name);
        tk = lex();
        return nullnode();
    }

    if (lookahead() != '(') {
        CError_Error(ERR_UNDEFINED_IDENTIFIER, pr->name->name);
        tk = lex();
        return nullnode();
    }

    if (copts.checkprotos) {
        CError_Error(ERR_FUNCTION_NO_PROTOTYPE);
    }

    tfunc = galloc(sizeof(TypeFunc));
    memclrw(tfunc, sizeof(TypeFunc));
    tfunc->type = TYPEFUNC;
    tfunc->functype = TYPE(&stsignedint);
    tfunc->args = &oldstyle;
    CDecl_SetFuncFlags(tfunc, 0);

    obj = CParser_NewFunctionObject(NULL);
    obj->name = pr->name;
    obj->sclass = TK_EXTERN;
    obj->nspace = cscope_root;
    obj->type = TYPE(tfunc);

    CScope_AddGlobalObject(obj);
    tk = lex();
    return create_objectrefnode(obj);
}

// 0x517910: an expression from an object access: a template-dependent
// node while anything about it depends on template arguments, an
// EOBJACCESS node while the call or address-of decides the function,
// otherwise the object, enumerator or member itself
ENode* CExpr_ObjAccessExpr(EObjAccess* acc, Boolean isAddressOf) {
    NameSpaceObjectList* list;
    ObjBase* ob;
    Object* obj;
    ObjEnumConst* ec;
    ObjEnumConst* scan;
    TemplArg* ta;
    TypeEnum* tenum;
    ENode* result;
    ENode* expr;
    ENode* base;
    SInt32 count;
    Boolean hasTemplFunc;

    hasTemplFunc = FALSE;
    for (list = acc->list; list; list = list->next) {
        obj = OBJECT(list->object);
        if (obj->otype != OT_OBJECT) {
            continue;
        }
        if (IS_TEMPL_FUNC(obj->type)) {
            hasTemplFunc = TRUE;
        }
        if (obj->nspace &&
            obj->nspace->theclass &&
            (obj->nspace->theclass->flags & CLASS_IS_TEMPL)) {
            goto templdep;
        }
        if (CTemplTool_IsTemplateArgumentDependentType(obj->type)) {
            if (obj->datatype == DLOCAL) {
                CError_ASSERT(1788, list == acc->list && !list->next);
                result = CExpr_NewTemplDepENode(TDE301_LOCAL);
                result->data.templdep.u.obj = obj;
                obj->flags |= 1;
                return result;
            }
            if (!IS_TYPE_FUNC(obj->type)) {
                goto templdep;
            }
            continue;
        }
        if (acc->tclass && (acc->tclass->flags & CLASS_IS_TEMPL)) {
            goto templdep;
        }
    }

    for (ta = acc->templargs; ta; ta = ta->next) {
        switch (ta->pid.type) {
            case TPT_TYPE:
                if (CTemplTool_IsTemplateArgumentDependentType(ta->data.typeparam.type)) {
                    goto templdep;
                }
                break;
            case TPT_TEMPLATE:
                if (!IS_TYPE_CLASS(ta->data.typeparam.type) &&
                    CTemplTool_IsTemplateArgumentDependentType(ta->data.typeparam.type)) {
                    goto templdep;
                }
                break;
            case TPT_NONTYPE:
                if (CTemplTool_IsTemplateArgumentDependentExpression(ta->data.paramdecl.expr)) {
                    goto templdep;
                }
                break;
            default:
                CError_FATAL(1828);
                goto templdep;
        }
    }

    ob = acc->list->object;
    if (ob->otype == OT_OBJECT && IS_TYPE_FUNC(OBJECT(ob)->type)) {
        if (hasTemplFunc ||
            acc->nonstatic ||
            acc->templargs ||
            acc->name ||
            (acc->list->next && acc->list->next->object->otype == OT_OBJECT)) {
            goto objaccess;
        }
    }

    if (ob->otype == OT_MEMBERVAR) {
        if (!acc->expr) {
            if (isAddressOf && acc->is_qualified) {
                acc->nonstatic = TRUE;
                goto objaccess;
            }
            if (!cscope_currentclass) {
                CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                return nullnode();
            }
            if (CTemplTool_IsTemplateArgumentDependentType(TYPE(cscope_currentclass))) {
                goto templdep;
            }
        } else if (CTemplTool_IsTemplateArgumentDependentExpression(acc->expr)) {
            goto templdep;
        }
        if (CTemplTool_IsTemplateArgumentDependentType(OBJ_MEMBER_VAR(acc->list->object)->type)) {
            goto templdep;
        }
    }

    CError_ASSERT(1878, !acc->templargs);
    list = acc->list;
    CError_ASSERT(1879, list);

    switch (list->object->otype) {
        case OT_OBJECT:
            if (list->next && list->next->object->otype == OT_OBJECT) {
                CError_FATAL(1884);
            }
            obj = OBJECT(list->object);
            switch (obj->datatype) {
                case DDATA:
                    if (obj->u.data.islocalstatic &&
                        cscope_currentfunc &&
                        cscope_currentfunc->nspace &&
                        cscope_currentfunc->nspace->theclass &&
                        (cscope_currentfunc->nspace->theclass->flags & 0x400)) {
                        obj->u.data.islocalstatic = FALSE;
                    }
                    break;
                case DLOCAL:
                    if (obj->u.var.info->func != cscope_currentfunc) {
                        CError_Error(ERR_ILLEGAL_ACCESS_LOCAL_VARIABLE_FROM_OTHER);
                        return nullnode();
                    }
                    return create_objectnode(obj);
                case DABSOLUTE:
                case DFUNC:
                case DVFUNC:
                case DINLINEFUNC:
                case DALIAS:
                    break;
                default:
                    CError_FATAL(1940);
                    return NULL;
            }
            result = create_objectnode(obj);
            if (acc->tclass) {
                func_00500ED0(NULL, acc->tclass, acc->memberclass, obj->access, obj, NULL);
            }
#if OLD_IS(OLD_233)
            // 2.3.3 drops the object expression of a static member access
            if (0) {
#else
            if ((expr = acc->expr)) {
#endif
                while (ENODE_IS(expr, EINDIRECT)) {
                    expr = expr->data.monadic;
                }
                switch (expr->type) {
                    case EINTCONST:
                    case EOBJREF:
                        break;
                    default:
                        result = makecommaexpression(expr, result);
                }
            }
            return result;

        case OT_ENUMCONST:
            ec = OBJ_ENUM_CONST(list->object);
            if (acc->tclass) {
                func_00500ED0(NULL, acc->tclass, acc->memberclass, ec->access, NULL, ec->name);
            }
            if (!IS_TYPE_TEMPLATE(ec->type)) {
                result = CExpr_NewENode(EINTCONST);
                result->rtype = OBJ_ENUM_CONST(list->object)->type;
                result->data.intval = OBJ_ENUM_CONST(list->object)->val;
                return result;
            }
            // an enumerator of a class template's enum: the last explicit
            // initializer before it plus the count since
            CError_ASSERT(1959, TYPE_TEMPLATE(ec->type)->dtype == TEMPLDEP_ENUMVAL);
            tenum = TEMPLDEP_ENUMVAL_ENUM(TYPE_TEMPLATE(OBJ_ENUM_CONST(list->object)->type));
            count = 0;
            base = NULL;
            for (scan = tenum->enumlist;; scan = scan->next) {
                CError_ASSERT(1963, scan);
                if (IS_TYPE_TEMPLATE(scan->type)) {
                    CError_ASSERT(1966, TYPE_TEMPLATE(scan->type)->dtype == TEMPLDEP_ENUMVAL);
                    if (TEMPLDEP_ENUMVAL_INIT(TYPE_TEMPLATE(scan->type))) {
                        count = 0;
                        base = TEMPLDEP_ENUMVAL_INIT(TYPE_TEMPLATE(scan->type));
                    } else {
                        count++;
                    }
                }
                if (scan == OBJ_ENUM_CONST(list->object)) {
                    break;
                }
            }
            CError_ASSERT(1976, base);
            base = CInline_CopyExpression(base, CopyModeLocal);
            if (count) {
                expr = makediadicnode(base, intconstnode(TYPE(&stsignedlong), count), EADD);
                base = CExpr_NewTemplDepENode(TDE301_ENUMVAL);
                ((TDEEnumVal*)&base->data)->expr = expr;
                ((TDEEnumVal*)&base->data)->tenum = tenum;
#if MWCC_ARM
                ((TDEEnumVal*)&base->data)->qual = ENODE_QUALS(expr);
#else
                ((TDEEnumVal*)&base->data)->qual = expr->flags & ENODE_FLAG_QUALS;
#endif
            }
            return base;

        case OT_MEMBERVAR:
            if (acc->isambig) {
                CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
            }
            CError_ASSERT(1999, acc->tclass && acc->memberclass);
            result = CExpr_MemberVarAccess301(
                acc->expr, acc->tclass, acc->memberclass, OBJ_MEMBER_VAR(list->object)
            );
            if (IS_TYPE_REFERENCE(result->rtype)) {
                result = makemonadicnode(result, EINDIRECT);
                result->rtype = TPTR_TARGET(result->rtype);
            }
            return result;

        default:
            CError_FATAL(2006);
            return NULL;
    }

objaccess:
    result = CExpr_NewENode(EOBJACCESS);
    result->rtype = &stvoid;
    result->data.objaccess = *acc;
    return result;

templdep:
    CExpr_ObjAccessUnalias(acc);
    result = CExpr_NewTemplDepENode(TDE301_OBJACCESS);
    result->data.objaccess = *acc;
    return result;
}

// 0x517F60: a template-dependent access to a lone block-scope alias
// (extern declaration) refers to the global itself
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -1195 // b137 asserts
#endif
static void CExpr_ObjAccessUnalias(EObjAccess* acc) {
#if MWCC_PS2_SHARED
    Object* obj;
    NameSpaceObjectList* list;
    NameSpaceObjectList* n;
#else
    NameSpaceObjectList* list;
    NameSpaceObjectList* n;
    Object* obj;
#endif

    for (list = acc->list; list; list = list->next) {
        obj = OBJECT(list->object);
        if (obj->otype == OT_OBJECT && obj->datatype == DALIAS) {
            CError_ASSERT(1734, obj->nspace);
            if (list == acc->list && !list->next && !obj->nspace->theclass) {
                n = galloc(sizeof(NameSpaceObjectList));
                n->next = NULL;
                n->object = OBJ_BASE(obj->u.alias.object);
                acc->list = n;
            }
            return;
        }
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

// 0x517FE0: a member named after `.` or `->` (`expr` is the object)
ENode* CExpr_MemberNameExpr(NameResult* pr, ENode* expr) {
    NameSpaceObjectList* list;
    ObjBase* ob;
    ENode* result;
    ENode* scan;

    if (pr->type) {
        CError_Error(310);
        return nullnode();
    }

    if ((ob = pr->object)) {
        switch (ob->otype) {
            case OT_OBJECT:
                if (!IS_TYPE_FUNC(OBJECT(ob)->type)) {
                    if (!CParser_IsDataObject(OBJECT(ob))) {
                        CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
                        return nullnode();
                    }
                } else if (!(TYPE_FUNC(OBJECT(ob)->type)->flags & FUNC_METHOD)) {
                    CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
                    return nullnode();
                } else if (!TYPE_METHOD(OBJECT(ob)->type)->is_static) {
                    goto member;
                }
                // a static member: the object expression only for its side effects
                if (pr->basePath) {
                    func_00500ED0(
                        NULL,
                        pr->basePath,
                        pr->memberclass,
                        OBJECT(pr->object)->access,
                        pr->object,
                        NULL
                    );
                }
                if ((scan = expr)) {
                    while (ENODE_IS(scan, EINDIRECT)) {
                        scan = scan->data.monadic;
                    }
                    switch (scan->type) {
                        case EINTCONST:
                        case EOBJREF:
                            break;
                        default:
                            goto member;
                    }
                }
                return create_objectnode(OBJECT(pr->object));
            case OT_ENUMCONST:
                if (pr->basePath) {
                    func_00500ED0(
                        NULL,
                        pr->basePath,
                        pr->memberclass,
                        OBJ_ENUM_CONST(ob)->access,
                        NULL,
                        OBJ_ENUM_CONST(ob)->name
                    );
                }
                result = CExpr_NewENode(EINTCONST);
                result->rtype = OBJ_ENUM_CONST(pr->object)->type;
                result->data.intval = OBJ_ENUM_CONST(pr->object)->val;
                return result;
            case OT_MEMBERVAR:
                if (pr->isambig) {
                    CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                }
                CError_ASSERT(1668, pr->basePath);
                result = CExpr_MemberVarAccess301(
                    expr, (TypeClass*)pr->basePath, pr->memberclass, OBJ_MEMBER_VAR(pr->object)
                );
                if (IS_TYPE_REFERENCE(result->rtype)) {
                    result = makemonadicnode(result, EINDIRECT);
                    result->rtype = TPTR_TARGET(result->rtype);
                }
                return result;
            default:
                CError_FATAL(1675);
        }
    }

    if (pr->objects) {
        result = CExpr_NewENode(EOBJACCESS);
        result->rtype = &stvoid;
        result->data.objaccess.tclass = (TypeClass*)pr->basePath;
        result->data.objaccess.memberclass = pr->memberclass;
        result->data.objaccess.expr = expr;
        result->data.objaccess.is_qualified = pr->is_qualified;
        result->data.objaccess.isambig = pr->isambig;
        result->data.objaccess.list = CExpr_DropTypeObjects(pr->objects);
        for (list = pr->objects; list; list = list->next) {
            if (list->object->otype == OT_OBJECT &&
                IS_TYPE_NONSTATIC_METHOD(OBJECT(list->object)->type)) {
                result->data.objaccess.nonstatic = TRUE;
                break;
            }
        }
        return result;
    }

    CError_ASSERT(1711, !pr->name);
    CError_FATAL(1713);
    return NULL;

member:
    result = CExpr_NewENode(EOBJACCESS);
    result->rtype = &stvoid;
    result->data.objaccess.tclass = (TypeClass*)pr->basePath;
    result->data.objaccess.memberclass = pr->memberclass;
    result->data.objaccess.expr = expr;
    result->data.objaccess.is_qualified = pr->is_qualified;
    result->data.objaccess.isambig = pr->isambig;
    result->data.objaccess.nonstatic = TRUE;
    result->data.objaccess.list = lalloc(sizeof(NameSpaceObjectList));
    result->data.objaccess.list->next = NULL;
    result->data.objaccess.list->object = pr->object;
    return result;
}

// 0x5183E0: the list without its types (a copy when there are any)
static NameSpaceObjectList* CExpr_DropTypeObjects(NameSpaceObjectList* list) {
    NameSpaceObjectList* scan;
    NameSpaceObjectList** link;

    for (scan = list; scan; scan = scan->next) {
        if (scan->object->otype == OT_TYPE || scan->object->otype == OT_TYPETAG) {
            scan = CScope_CopyNameSpaceObjectList(list, FALSE);
            link = &scan;
            while (*link) {
                if ((*link)->object->otype == OT_TYPE || (*link)->object->otype == OT_TYPETAG) {
                    *link = (*link)->next;
                } else {
                    link = &(*link)->next;
                }
            }
            if (scan) {
                return scan;
            }
            return list;
        }
    }
    return list;
}

#endif
#if MWCCPSP || MWCC_OLD_LATE
// 0x518C10: construct the object objexpr (of class tclass) from expr: a
// temporary constructed for it is built in place instead (b52 0x46C490: its
// 3.0.1 CInit calls it)
ENode* func_00518C10(
    ENode* objexpr, ENode* expr, TypeClass* tclass, void* qual, Boolean checkAccess, Boolean noconv
) {
    ENodeList* list;
    ENode* temp;
    Boolean convert;
    short depth;
    Boolean isambig;

    if (!noconv && TYPE(tclass) != expr->rtype) {
        convert = TRUE;
        if (IS_TYPE_CLASS(expr->rtype) &&
            CClass_GetBasePath(TYPE_CLASS(expr->rtype), tclass, &depth, &isambig)) {
            convert = FALSE;
        }
        if (convert) {
            expr = CExpr_Convert(expr, TYPE(tclass), 0, FALSE, checkAccess);
        }
    }
    list = lalloc(sizeof(ENodeList));
    list->next = NULL;
    list->node = expr;
    if (CExpr_IsTempConstruction(expr, TYPE(tclass), &temp) && ENODE_IS(temp, ETEMP)) {
        *temp = *objexpr;
        list->node = CExpr_CopyENode(expr);
        CExpr_ConstructObject(
            tclass, create_temp_node(TYPE(tclass)), list, TRUE, TRUE, TRUE, TRUE, noconv
        );
        return expr;
    }
    return CExpr_ConstructObject(tclass, objexpr, list, TRUE, TRUE, TRUE, TRUE, noconv);
}
#endif
#if MWCCPSP

// 0x518470: a data member through `expr` (or `this`), found in `tclass`
static ENode* CExpr_MemberVarAccess301(
    ENode* expr, TypeClass* tclass, TypeClass* memberclass, ObjMemberVar* ivar
) {
    TypeClass* objclass;

    if (expr) {
        if (IS_TYPE_CLASS(expr->rtype)) {
            objclass = TYPE_CLASS(expr->rtype);
        } else {
            CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
            return nullnode();
        }
    } else if ((objclass = cscope_currentclass) == NULL) {
        CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
        return nullnode();
    }

    func_00500ED0(objclass, tclass, memberclass, ivar->access, NULL, ivar->name);
    CError_ASSERT(1447, tclass);
    if (tclass->sominfo) {
        return func_004E23B0(objclass, memberclass, ivar, expr);
    }
    if (!(expr = CExpr_ClassAccessNode301(expr, tclass, memberclass, NULL, ivar, TRUE))) {
        return nullnode();
    }
    return CClass_AccessMember(expr, ivar->type, ivar->qual, ivar->offset);
}

// 3.0.1: a member of an anonymous union or struct: its class and the member
// it is reached through
typedef struct ObjMemberVarPath301 {
    ObjMemberVar base;
    TypeClass* tclass;
    ObjMemberVar* inner;
} ObjMemberVarPath301;

#if MWCCPSP_NATIVE
// native build: the class among tclass and its bases that declares the plain
// (pathless) member `name`
static TypeClass* CExpr_NativeMemberClass(TypeClass* tclass, HashNameNode* name) {
    ObjMemberVar* ivar;
    ClassList* base;
    TypeClass* found;

    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        if (ivar->name == name && !ivar->has_path) {
            return tclass;
        }
    }
    for (base = tclass->bases; base; base = base->next) {
        if ((found = CExpr_NativeMemberClass(base->base, name))) {
            return found;
        }
    }
    return NULL;
}
#endif

// 0x518550: the object expression (`this` without one) converted from its
// class to `tclass`, then to the class that declares the member
ENode* CExpr_ClassAccessNode301(
    ENode* expr,
    TypeClass* tclass,
    TypeClass* memberclass,
    Object* obj,
    ObjMemberVar* ivar,
    Boolean unused
) {
    TypeClass* objclass;
    ENode* result;

    CError_ASSERT(1311, tclass && memberclass);

    if (!expr) {
        if (!cscope_currentfunc ||
            !cscope_currentclass ||
            !cscope_is_member_func ||
            !(expr = CClass_CreateThisSelfExpr())) {
            CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
            return NULL;
        }
        objclass = cscope_currentclass;
    } else {
        if (!ENODE_IS(expr, EINDIRECT)) {
            expr = CExpr_LValue(expr, FALSE, FALSE);
            if (!ENODE_IS(expr, EINDIRECT)) {
                CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                return NULL;
            }
        }
        objclass = TYPE_CLASS(expr->rtype);
        CError_ASSERT(1340, IS_TYPE_CLASS(objclass));
        expr->data.monadic->flags = expr->flags;
        expr = expr->data.monadic;
        switch (expr->type) {
            case EPOSTINC:
            case EPOSTDEC:
            case EPREINC:
            case EPREDEC:
                expr = makemonadicnode(expr, ETYPCON);
                break;
        }
    }

    if (objclass != tclass) {
        expr = CClass_ClassPointerCast(expr, objclass, tclass, FALSE, TRUE, TRUE);
    }
    if (tclass != memberclass) {
        expr = CClass_ClassPointerCast(expr, tclass, memberclass, FALSE, TRUE, TRUE);
    }

#if MWCCPSP_NATIVE
    // native build: a member with a path comes from 2.4.7's CScope_AddUsingObject
    // (a using-declaration), not 3.0.1's class/inner pair; its BClassList is only
    // partly redone in a class template's instance, so the object is cast to the
    // base class that declares the member itself
    if (ivar && ivar->has_path) {
        TypeClass* declclass = CExpr_NativeMemberClass(memberclass, ivar->name);

        if (declclass && declclass != memberclass) {
            expr = CClass_ClassPointerCast(expr, memberclass, declclass, FALSE, TRUE, FALSE);
        }
    }
#else
    if (ivar) {
        while (ivar->has_path) {
            expr = CClass_ClassPointerCast(
                expr, memberclass, ((ObjMemberVarPath301*)ivar)->tclass, FALSE, TRUE, FALSE
            );
            memberclass = ((ObjMemberVarPath301*)ivar)->tclass;
            ivar = ((ObjMemberVarPath301*)ivar)->inner;
        }
    }
#endif

    if (obj) {
        while (obj->datatype == DALIAS) {
            obj = obj->u.alias.object;
            CError_ASSERT(1396, obj->nspace->theclass != NULL);
            expr = CClass_ClassPointerCast(
                expr, memberclass, obj->nspace->theclass, FALSE, TRUE, FALSE
            );
            memberclass = obj->nspace->theclass;
        }
    }

    result = makemonadicnode(expr, EINDIRECT);
    result->rtype = TYPE(memberclass);
    return result;
}
#endif

static ENode* CExpr_SimpleExplicitConversion(void) {
    DeclInfo di;

    memclrw(&di, sizeof(DeclInfo));

    if (!copts.cpp_extensions &&
        (int)tk != TK_UU_TYPEOF_UU &&
        (int)tk != TK_TYPENAME &&
        lookahead() != '(') {
        CError_Error(ERR_LPAREN_EXPECTED);
    }

    CParser_GetDeclSpecs(&di, FALSE);
    return CExpr_ParseExplicitConversion(di.thetype, di.qual);
}

static ENode* CExpr_NewPTMFCall(void) {
    tk = lex();
    CExpr_ScanExpressionList(TRUE);

    if (tk != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return nullnode();
    } else {
        CError_FATAL(2465);
        return nullnode();
    }
}

static ENode* call_ptmf(ENode* expr) {
    ENodeList* list;
    Type* rettype;
    ENodeList* args;
    Object* callobj;

    rettype = TYPE_FUNC(TPTR_TARGET(expr->data.mfpointer.mfpointer->rtype))->functype;
    tk = lex();
    args = CExpr_ScanExpressionList(TRUE);

    if (tk != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return nullnode();
    }

    if (CEXPR_RESULT_IN_MEMORY(rettype)) {
        callobj = rt_ptmf_scall4;
    } else {
        callobj = rt_ptmf_scall;
    }

    list = lalloc(sizeof(ENodeList));
    list->next = args;
    args = list;
    list->node = expr->data.mfpointer.accessnode->data.monadic;

    list = lalloc(sizeof(ENodeList));
    list->next = args;
    list->node = expr->data.mfpointer.mfpointer->data.monadic;

#if OLD_IS(OLD_233)
    if (!COPTS_T.old_argmatch) {
#else
    if (!copts.old_argmatch) {
#endif
        CError_ASSERT(2570, IS_TYPE_POINTER_ONLY(list->node->rtype));
        list->node->rtype = TYPE(&void_ptr);
    }

    expr = CExpr_GenericPtmfCall(
        callobj, TYPE_FUNC(TPTR_TARGET(expr->data.mfpointer.mfpointer->rtype)), list
    );
    tk = lex();
    return expr;
}

static ENode* CExpr_DummyDestr(ENode* expr) {
    DeclInfo di;
    SInt32 state;
    NameResult pr;
    NameSpace* nspace;

    CPrep_TokenStreamGetState(&state);
    nspace = cscope_current;
    if ((tk = lex()) == TK_COLON_COLON) {
        nspace = cscope_root;
        tk = lex();
    } else if (tk != '~' && tk != TK_IDENTIFIER && !((int)tk >= TK_AUTO && (int)tk <= TK_BYREF)) {
        CPrep_TokenStreamSetCurState(&state);
        return NULL;
    }

loop:
    if (tk == '~') {
        goto is_tilde;
    }
    if (tk == TK_IDENTIFIER) {
        if (CScope_FindTypeName(nspace, tkidentifier, &pr)) {
            tk = lex();
            if (pr.nspace) {
                if (tk == TK_COLON_COLON) {
                    tk = lex();
                    nspace = pr.nspace;
                    goto loop;
                }
            } else if (IS_TYPE_CLASS(pr.type) && tk == TK_COLON_COLON) {
                tk = lex();
                nspace = TYPE_CLASS(pr.type)->nspace;
                goto loop;
            } else {
                if (!is_typesame(pr.type, expr->rtype)) {
                    CError_Error(ERR_ILLEGAL_TYPE);
                }
                if (tk == TK_COLON_COLON &&
                    ((tk = lex()) == '~') &&
                    ((tk = lex()) == TK_IDENTIFIER)) {
parse_dtor:
                    if (CScope_FindTypeName(nspace, tkidentifier, &pr) && !pr.nspace) {
                        if (!is_typesame(pr.type, expr->rtype)) {
                            CError_Error(ERR_ILLEGAL_TYPE);
                        }
                        tk = lex();
                        goto parsed;
                    }
                }
            }
        }
    } else if ((int)tk >= TK_AUTO && (int)tk <= TK_BYREF) {
        memclrw(&di, sizeof(DeclInfo));
        CParser_GetDeclSpecs(&di, FALSE);
        if (di.storageclass || di.qual || !is_typesame(di.thetype, expr->rtype)) {
            CError_Error(ERR_ILLEGAL_TYPE);
        }
        if (tk == TK_COLON_COLON && ((tk = lex()) == '~')) {
is_tilde:
            if ((tk = lex()) == TK_IDENTIFIER) {
                goto parse_dtor;
            }
            memclrw(&di, sizeof(DeclInfo));
            CParser_GetDeclSpecs(&di, FALSE);
            if (di.storageclass || !is_typesame(di.thetype, expr->rtype)) {
                CError_Error(ERR_ILLEGAL_TYPE);
            }
            goto parsed;
        }
    }

    CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
    return NULL;

parsed:
    if (tk == '(') {
        if ((tk = lex()) != ')') {
            CError_Error(ERR_RPAREN_EXPECTED);
        } else {
            tk = lex();
        }
    } else {
        CError_Error(ERR_LPAREN_EXPECTED);
    }

#if OLD_IS(OLD_233)
    // 2.3.3 (0x470FAC): the object's EINDIRECT itself becomes the void cast
    // (of the address, not the object)
    CError_ASSERT(2482, ENODE_IS(expr, EINDIRECT));
    expr->type = ETYPCON;
#else
    expr = makemonadicnode(expr, ETYPCON);
#endif
    expr->rtype = &stvoid;
    return expr;
}

#if MWCCPSP || MWCC_OLD_LATE
extern ENode* func_00543CA0(void); // static_cast (CRTTI.c)
#endif
#if MWCCPSP
static ENode* CExpr_Subscript301(ENode* expr, ENode* index);
typedef struct CExprMemberQual CExprMemberQual;
static ENode* CExpr_MemberAccess301(ENode* expr, CExprMemberQual* mq, Boolean arrow);
static ENode* CExpr_PostIncrement301(ENode* expr);

extern ENode* func_005298D0(ENode* expr); // bool x++

// 0x515F00: x[i]
static ENode* CExpr_Subscript301(ENode* expr, ENode* index) {
    Conversion conv;
    ENode* result;

    if (CTemplTool_IsTemplDepExpr(expr) || CTemplTool_IsTemplDepExpr(index)) {
        result = CExpr_NewTemplDepENode(14);
        result->data.diadic.left = expr;
        result->data.diadic.right = index;
        return result;
    }
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    index = CExpr_RewriteConst(pointer_generation2(index));
    if (copts.cplusplus && CExpr_CheckOperator('[', expr, index, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
        expr = conv.left;
        CError_ASSERT(3439, expr);
        index = conv.right;
        CError_ASSERT(3440, index);
    }
    if (IS_TYPE_POINTER_ONLY(expr->rtype)) {
        result = padd(expr, index);
    } else if (IS_TYPE_POINTER_ONLY(index->rtype)) {
        result = padd(index, expr);
    } else {
        CError_Error(ERR_POINTER_ARRAY_REQUIRED);
        return nullnode();
    }
    if (IS_TYPE_POINTER_ONLY(result->rtype)) {
        result = makemonadicnode(result, EINDIRECT);
        result->rtype = TPTR_TARGET(result->rtype);
    }
    return result;
}

#pragma auto_inline off
// 0x516100: x++
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -2083 // b137 asserts
#endif
static ENode* CExpr_PostIncrement301(ENode* expr) {
    Conversion conv;
#if MWCC_PS2_SHARED
    ENode* e;
#endif

    if (CTemplTool_IsTemplDepExpr(expr)) {
        return CTempl_MakeTemplDepExpr(NULL, EPOSTINC, expr);
    }
#if MWCC_PS2_SHARED
    e = CExpr_RewriteConst(pointer_generation2(expr));
    expr = e;
    if (copts.cplusplus && CExpr_CheckOperator(TK_INCREMENT, e, nullnode(), &conv)) {
        expr = conv.expression;
        if (expr) {
            return expr;
        }
#else
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (copts.cplusplus && CExpr_CheckOperator(TK_INCREMENT, expr, nullnode(), &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#endif
        expr = conv.left;
        CError_ASSERT(3374, expr);
    }
    expr = CExpr_LValue(expr, TRUE, TRUE);
    if (expr->rtype == TYPE(&stbool)) {
        return func_005298D0(expr);
    }
    checkadditive(expr);
    return CodeGen_CheckExpr(makemonadicnode(expr, EPOSTINC));
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#pragma auto_inline reset

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
// 0x514990
static ENode* postfix_expression(Boolean isAddressOf) {
    DeclInfo di;
    ENode* expr;
    ENode* index;
    ENodeList* args;
    Conversion conv;

    if (copts.cplusplus) {
        switch (tk) {
            case TK_VOID:
            case TK_CHAR:
            case TK_SHORT:
            case TK_INT:
            case TK_LONG:
            case TK_FLOAT:
            case TK_DOUBLE:
            case TK_SIGNED:
            case TK_UNSIGNED:
            case TK_CUSTOM_TYPE_113:
            case TK_CUSTOM_TYPE_114:
            case TK_UU_FIXED_8X8_UU:
            case TK_CUSTOM_TYPE_116:
            case TK_CUSTOM_TYPE_117:
            case TK_CUSTOM_TYPE_118:
            case TK_CUSTOM_TYPE_119:
            case TK_CUSTOM_TYPE_11A:
            case TK_UU_TYPEOF_UU:
            case TK_BOOL:
            case TK_WCHAR_T:
            case TK_TYPENAME:
                // a functional cast: T(args)
                memclrw(&di, sizeof(DeclInfo));
                if (!copts.cpp_extensions &&
                    tk != TK_UU_TYPEOF_UU &&
                    tk != TK_TYPENAME &&
                    lookahead() != '(') {
                    CError_Error(ERR_LPAREN_EXPECTED);
                }
                CParser_GetDeclSpecs(&di, FALSE);
                expr = CExpr_ParseExplicitConversion(di.thetype, di.qual);
                break;
            case TK_CONST_CAST:
                expr = CRTTI_Parse_const_cast();
                break;
            case TK_DYNAMIC_CAST:
                expr = CRTTI_Parse_dynamic_cast();
                break;
            case TK_REINTERPRET_CAST:
                expr = CRTTI_Parse_reinterpret_cast();
                break;
            case TK_STATIC_CAST:
                expr = func_00543CA0();
                break;
            case TK_TYPEID:
                expr = CRTTI_ParseTypeID();
                break;
            default:
                expr = primary_expression(isAddressOf);
        }
    } else {
        expr = primary_expression(isAddressOf);
    }

    for (;;) {
        switch (tk) {
            case '[':
                tk = lex();
#if MWCCPS2 // b210 inlines it here too
                index = s_expression301();
#else
                index = s_expression();
#endif
                expr = CExpr_Subscript301(expr, CExpr_RewriteConst(pointer_generation2(index)));
                if (tk != ']') {
                    CError_ErrorSkip(ERR_RBRACKET_EXPECTED);
                } else {
                    tk = lex();
                }
                break;
            case '(':
                if (ENODE_IS(expr, EINDIRECT)) {
                    switch (expr->rtype->type) {
                        case TYPEFUNC:
                            expr = expr->data.monadic;
                            break;
                        case TYPEARRAY:
                            expr->data.monadic->rtype =
                                CDecl_NewPointerType(TPTR_TARGET(expr->rtype));
                            expr = expr->data.monadic;
                            break;
                    }
                }
                tk = lex();
                args = CExpr_ScanExpressionList(TRUE);
                if (tk != ')') {
                    CError_Error(ERR_RPAREN_EXPECTED);
                }
                expr = CExpr_MakeFunctionCall(expr, args);
                tk = lex();
                break;
            case '.':
                expr = CExpr_MemberAccess301(expr, NULL, FALSE);
                break;
            case TK_ARROW:
                expr = CExpr_MemberAccess301(expr, NULL, TRUE);
                break;
            case TK_INCREMENT:
                expr = CExpr_PostIncrement301(expr);
                tk = lex();
                break;
            case TK_DECREMENT:
                if (CTemplTool_IsTemplDepExpr(expr)) {
                    expr = CTempl_MakeTemplDepExpr(NULL, EPOSTDEC, expr);
                } else {
                    expr = CExpr_RewriteConst(pointer_generation2(expr));
                    if (copts.cplusplus &&
                        CExpr_CheckOperator(TK_DECREMENT, expr, nullnode(), &conv)) {
                        if (conv.expression) {
                            expr = conv.expression;
                            tk = lex();
                            break;
                        }
                        expr = conv.left;
                        CError_ASSERT(3403, expr);
                    }
                    expr = CExpr_LValue(expr, TRUE, TRUE);
                    checkadditive(expr);
                    expr = CodeGen_CheckExpr(makemonadicnode(expr, EPOSTDEC));
                }
                tk = lex();
                break;
            default:
                return expr;
        }
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

// 3.0.1: a member name parsed ahead (templates): qualifiers then the name
struct CExprMemberQual {
    struct CExprMemberQual* next;
    Type* type;
    void* unk8;
    UInt8 kind; // 2 ~T, 4 template keyword, 6 T::
};

typedef struct TypeList301 {
    struct TypeList301* next;
    Type* type;
} TypeList301;

extern CExprMemberQual* func_00515410(Boolean flag); // the member name after . or ->
extern ENode* func_005157E0(ENode* expr, CExprMemberQual* mq); // member access with a parsed name

// 0x514E00: x.m and x->m (operator-> chains, a class rvalue goes through
// a temporary)
static ENode* CExpr_MemberAccess301(ENode* expr, CExprMemberQual* mq, Boolean arrow) {
    NameResult pr;
    Conversion conv;
    TypeList301* seen;
    TypeList301* scan;
    StructMember* member;
    HashNameNode* name;
    ENode* result;
    ENode* temp;
    ENode* copy;
    Type* type;

    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (CTemplTool_IsTemplDepExpr(expr)) {
        goto templdep;
    }
    if (cscope_currentfunc) {
        CError_ASSERT(3908, IS_TYPE_FUNC(cscope_currentfunc->type));
        if (TYPE_FUNC(cscope_currentfunc->type)->flags & FUNC_IS_TEMPL) {
            goto templdep;
        }
    }

    if (arrow) {
        seen = NULL;
        while (IS_TYPE_CLASS(expr->rtype) && CExpr_CheckOperator(TK_ARROW, expr, NULL, &conv)) {
            for (scan = seen; scan; scan = scan->next) {
                if (scan->type == expr->rtype) {
                    CError_Error(309);
                    break;
                }
            }
            if (scan) {
                break;
            }
            scan = lalloc(sizeof(TypeList301));
            scan->type = expr->rtype;
            scan->next = seen;
            seen = scan;
            CError_ASSERT(3934, conv.expression);
            expr = CExpr_RewriteConst(pointer_generation2(conv.expression));
            if (CTemplTool_IsTemplDepExpr(expr)) {
                goto templdep;
            }
        }
        if (!IS_TYPE_POINTER_ONLY(expr->rtype)) {
            CError_ErrorSkip(ERR_POINTER_ARRAY_REQUIRED);
            return expr;
        }
        expr = makemonadicnode(expr, EINDIRECT);
        expr->rtype = TPTR_TARGET(expr->rtype);
    }

    if (ENODE_IS(expr, EFUNCCALL) &&
        (IS_TYPE_STRUCT(expr->rtype) || IS_TYPE_CLASS(expr->rtype)) &&
        !Type_RequiresMemoryReturn(expr->rtype)) {
        temp = CExpr_NewETEMPNode(expr->rtype, TRUE);
        copy = CExpr_CopyENode(temp);
        temp = makemonadicnode(temp, EINDIRECT);
        temp->rtype = expr->rtype;
        result = makediadicnode(makediadicnode(temp, expr, EASS), copy, ECOMMA);
        result->rtype = copy->rtype;
        result = makemonadicnode(result, EINDIRECT);
        result->rtype = expr->rtype;
        expr = result;
    }

    switch (expr->rtype->type) {
        case TYPECLASS:
            CDecl_CompleteType(expr->rtype);
            if (!(TYPE_CLASS(expr->rtype)->flags & CLASS_COMPLETED)) {
                CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, expr->rtype, 0);
            }
            if (mq) {
                return func_005157E0(expr, mq);
            }
            tk = lex();
            if (tk == TK_TEMPLATE) {
                tk = lex();
                if (tk != TK_IDENTIFIER) {
                    CError_Error(ERR_IDENTIFIER_EXPECTED);
                }
            }
            if (!CScope_ParseMemberName(TYPE_CLASS(expr->rtype), &pr, FALSE)) {
                return nullnode();
            }
            if (pr.is_destructor) {
                tk = lex();
                if (tk == '(') {
                    tk = lex();
                    if (tk != ')') {
                        CError_Error(ERR_RPAREN_EXPECTED);
                    } else {
                        tk = lex();
                    }
                } else {
                    CError_Error(ERR_LPAREN_EXPECTED);
                }
                result = makemonadicnode(expr, ETYPCON);
                result->rtype = &stvoid;
                return result;
            }
            result = CExpr_NameResultExpr(&pr, expr, FALSE);
            if (IS_TYPE_REFERENCE(result->rtype)) {
                result = makemonadicnode(result, EINDIRECT);
                result->rtype = TPTR_TARGET(result->rtype);
            }
            return result;

        case TYPESTRUCT:
            if (!ENODE_IS(expr, EINDIRECT)) {
                temp = CExpr_NewETEMPNode(expr->rtype, TRUE);
                copy = CExpr_CopyENode(temp);
                temp = makemonadicnode(temp, EINDIRECT);
                temp->rtype = expr->rtype;
                result = makediadicnode(makediadicnode(temp, expr, EASS), copy, ECOMMA);
                result->rtype = copy->rtype;
                result = makemonadicnode(result, EINDIRECT);
                result->rtype = expr->rtype;
                expr = result;
            }
            if (mq) {
                CError_Error(ERR_UNIMPLEMENTED_C_FEATURE);
                return nullnode();
            }
            tk = lex();
            if (tk != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return nullnode();
            }
            name = tkidentifier;
            tk = lex();
            if ((member = ismember(TYPE_STRUCT(expr->rtype), name))) {
                if (!IS_TYPE_POINTER_ONLY(expr->data.monadic->rtype)) {
                    CError_ErrorSkip(ERR_NOT_STRUCT_UNION_CLASS);
                    return nullnode();
                }
                result = CClass_AccessMember(expr, member->type, member->qual, member->offset);
                if (IS_TYPE_REFERENCE(result->rtype)) {
                    result = makemonadicnode(result, EINDIRECT);
                    result->rtype = TPTR_TARGET(result->rtype);
                }
                return result;
            }
            if (!expr->rtype->size) {
                CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, expr->rtype, 0);
            } else {
                CError_Error(294, name->name, expr->rtype, 0);
            }
            return nullnode();

        default:
            if (!mq) {
                if (copts.cplusplus && (result = CExpr_DummyDestr(expr))) {
                    return result;
                }
                CError_ErrorSkip(ERR_NOT_STRUCT_UNION_CLASS);
                return nullnode();
            }
            // a pseudo destructor call: x.T::~T()
            if (mq->kind == 4) {
                mq = mq->next;
                CError_ASSERT(4051, mq);
            }
            if (mq->kind == 6) {
                type = mq->type;
                mq = mq->next;
                CError_ASSERT(4056, mq);
            } else {
                type = NULL;
            }
            if (mq->kind == 2 && (!type || mq->type == type)) {
                result = makemonadicnode(expr, ETYPCON);
                result->rtype = &stvoid;
                return result;
            }
            CError_ErrorSkip(ERR_NOT_STRUCT_UNION_CLASS);
            return nullnode();
    }

templdep:
    result = CExpr_NewTemplDepENode(20);
    ((ENode**)&result->data)[0] = expr;
    ((UInt8*)&result->data)[8] = arrow;
    if (mq) {
        ((CExprMemberQual**)&result->data)[1] = mq;
    } else {
        tk = lex();
        ((CExprMemberQual**)&result->data)[1] = func_00515410(TRUE);
    }
    return result;
}
#else
static ENode* postfix_expression(Boolean isAddressOf) {
    Conversion conv;
    NameResult pr;
    ENode* expr;
    ENode* subexpr;
    ENode* temp;
    ENodeList* args;
    ENode* copy;
    ENode* tmp;
    StructMember* member;

    if (copts.cplusplus) {
        switch (tk) {
            case TK_VOID:
            case TK_CHAR:
            case TK_SHORT:
            case TK_INT:
            case TK_LONG:
            case TK_FLOAT:
            case TK_DOUBLE:
            case TK_SIGNED:
            case TK_UNSIGNED:
            case TK_CUSTOM_TYPE_113:
            case TK_CUSTOM_TYPE_114:
            case TK_UU_VEC2X32FLOAT_UU:
            case TK_CUSTOM_TYPE_116:
            case TK_CUSTOM_TYPE_117:
            case TK_CUSTOM_TYPE_118:
            case TK_CUSTOM_TYPE_119:
            case TK_CUSTOM_TYPE_11A:
            case TK_UU_TYPEOF_UU:
            case TK_BOOL:
            case TK_WCHAR_T:
            case TK_TYPENAME:
                expr = CExpr_SimpleExplicitConversion();
                break;
            default:
                expr = primary_expression(isAddressOf);
                break;
            case TK_CONST_CAST:
                expr = CRTTI_Parse_const_cast();
                break;
            case TK_DYNAMIC_CAST:
                expr = CRTTI_Parse_dynamic_cast();
                break;
            case TK_REINTERPRET_CAST:
                expr = CRTTI_Parse_reinterpret_cast();
                break;
            case TK_STATIC_CAST:
#if MWCC_OLD_LATE
                expr = func_00543CA0(); // 3.0.1's static_cast (CRTTI.c)
#else
                expr = CRTTI_Parse_static_cast();
#endif
                break;
            case TK_TYPEID:
                expr = CRTTI_ParseTypeID();
                break;
        }
    } else {
        expr = primary_expression(isAddressOf);
    }

loop:
    switch (tk) {
        case '[':
            expr = pointer_generation(expr);
            tk = lex();
            subexpr = expression();
            if (copts.cplusplus && CExpr_CheckOperator('[', expr, subexpr, &conv)) {
                if ((expr = conv.expression)) {
                    if (tk != ']') {
                        CError_ErrorSkip(ERR_RBRACKET_EXPECTED);
                    } else {
                        tk = lex();
                    }
                    goto loop;
                }

                CError_ASSERT(2755, expr = conv.left);
                CError_ASSERT(2756, subexpr = conv.right);
            }

            if (IS_TYPE_POINTER(expr->rtype)) {
                expr = padd(expr, subexpr);
            } else if (IS_TYPE_POINTER(subexpr->rtype)) {
                expr = padd(subexpr, expr);
            } else {
                CError_Error(ERR_POINTER_ARRAY_REQUIRED);
                goto dont_do_indirect;
            }
            expr = makemonadicnode(expr, EINDIRECT);
            expr->rtype = TPTR_TARGET(expr->rtype);
dont_do_indirect:
            if (tk != ']') {
                CError_ErrorSkip(ERR_RBRACKET_EXPECTED);
            } else {
                tk = lex();
            }
            goto loop;

        case '(':
            expr = CExpr_PointerGeneration(expr);
            if (copts.cplusplus) {
                if (CExpr_CheckOperator('(', expr, NULL, &conv)) {
                    CError_ASSERT(2777, expr = conv.expression);
                    goto loop;
                }
                if (ENODE_IS(expr, EMFPOINTER)) {
                    expr = checkreference(call_ptmf(expr));
                    goto loop;
                }
            }

            tk = lex();
            args = CExpr_ScanExpressionList(TRUE);
            if (tk != ')') {
                CError_Error(ERR_RPAREN_EXPECTED);
            }

            if (ENODE_IS(expr, ETEMPLDEP)) {
                tmp = CExpr_NewENode(EFUNCCALL);
                tmp->rtype = &sttemplexpr;
                tmp->data.funccall.funcref = expr;
                tmp->data.funccall.args = args;
                tmp->data.funccall.functype = &rt_func;
                tk = lex();
                expr = tmp;
            } else {
                expr = checkreference(CExpr_MakeFunctionCall(expr, args));
                tk = lex();
            }
            goto loop;

        case TK_ARROW:
            expr = pointer_generation(expr);
            if (copts.cplusplus) {
                while (IS_TYPE_CLASS(expr->rtype) &&
                       CExpr_CheckOperator(TK_ARROW, expr, NULL, &conv)) {
                    CError_ASSERT(2812, subexpr = conv.expression);
                    expr = pointer_generation(subexpr);
                }
            }

            if (!IS_TYPE_POINTER(expr->rtype)) {
                CError_ErrorSkip(ERR_POINTER_ARRAY_REQUIRED);
                return expr;
            }

#if MWCC_OLD
            if (copts.cplusplus && COPTS_X.objective_c && CObjC_IsType_id(expr->rtype)) {
#else
            if (copts.cplusplus && copts.objective_c && CObjC_IsType_id(expr->rtype)) {
#endif
                expr = makemonadicnode(expr, EINDIRECT);
                expr->rtype = TPTR_TARGET(expr->rtype);
                if ((subexpr = CObjC_CheckModernSendMessage(NULL, expr))) {
                    return subexpr;
                }
            } else {
                expr = makemonadicnode(expr, EINDIRECT);
                expr->rtype = TPTR_TARGET(expr->rtype);
            }
        case '.':
            expr = pointer_generation(expr);
            if (ENODE_IS(expr, EFUNCCALL) &&
                (IS_TYPE_CLASS(expr->rtype) || IS_TYPE_STRUCT(expr->rtype)) &&
                !CEXPR_RESULT_IN_MEMORY(expr->rtype)) {
                temp = CExpr_NewETEMPNode(expr->rtype, TRUE);
#if MWCC_OLD_LATE
                copy = CExpr_CopyENode(temp);
#else
                copy = lalloc(sizeof(ENode));
                *copy = *temp;
#endif

                tmp = makemonadicnode(temp, EINDIRECT);
                tmp->rtype = expr->rtype;

                tmp = makediadicnode(tmp, expr, EASS);
                tmp = makediadicnode(tmp, copy, ECOMMA);
                tmp->rtype = copy->rtype;

                tmp = makemonadicnode(tmp, EINDIRECT);
                tmp->rtype = expr->rtype;
                expr = tmp;
            }
            if (IS_TYPE_CLASS(expr->rtype)) {
                CDecl_CompleteType(expr->rtype);
#if MWCC_OLD
                if (B69_OBJCINFO(TYPE_CLASS(expr->rtype)) &&
#else
                if (TYPE_CLASS(expr->rtype)->objcinfo &&
#endif
                    copts.cplusplus &&
                    (subexpr = CObjC_CheckModernSendMessage(TYPE_CLASS(expr->rtype), expr))) {
                    return subexpr;
                }

                if (!(TYPE_CLASS(expr->rtype)->flags & CLASS_COMPLETED)) {
                    CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, expr->rtype, 0);
                }

                if ((tk = lex()) == TK_TEMPLATE && (tk = lex()) != TK_IDENTIFIER) {
                    CError_Error(ERR_IDENTIFIER_EXPECTED);
                }

                if (CScope_ParseMemberName(TYPE_CLASS(expr->rtype), &pr, FALSE)) {
                    if (pr.is_destructor) {
                        if ((tk = lex()) == '(') {
                            if ((tk = lex()) != ')') {
                                CError_Error(ERR_RPAREN_EXPECTED);
                            } else {
                                tk = lex();
                            }
                        } else {
                            CError_Error(ERR_LPAREN_EXPECTED);
                        }

                        expr = makemonadicnode(expr, ETYPCON);
                        expr->rtype = &stvoid;
                    } else {
                        expr = checkreference(CExpr_ParseNameResultExpr(&pr, expr, FALSE, FALSE));
                    }
                }
                goto loop;
            }
            if (!IS_TYPE_STRUCT(expr->rtype) || TYPE_STRUCT(expr->rtype)->stype > STRUCT_TYPE_MAX) {
                if (copts.cplusplus && (subexpr = CExpr_DummyDestr(expr))) {
                    return subexpr;
                }
                CError_ErrorSkip(ERR_NOT_STRUCT_UNION_CLASS);
                return expr;
            }
            if (!ENODE_IS(expr, EINDIRECT)) {
                subexpr = CExpr_NewETEMPNode(expr->rtype, TRUE);
#if MWCC_OLD_LATE
                copy = CExpr_CopyENode(subexpr);
#else
                copy = lalloc(sizeof(ENode));
                *copy = *subexpr;
#endif

                tmp = makemonadicnode(subexpr, EINDIRECT);
                tmp->rtype = expr->rtype;

                tmp = makediadicnode(tmp, expr, EASS);
                tmp = makediadicnode(tmp, copy, ECOMMA);
                tmp->rtype = copy->rtype;

                tmp = makemonadicnode(tmp, EINDIRECT);
                tmp->rtype = expr->rtype;
                expr = tmp;
            }
            if ((tk = lex()) != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return expr;
            }

            member = ismember(TYPE_STRUCT(expr->rtype), tkidentifier);
            if (!member) {
                if (!expr->rtype->size) {
                    CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, expr->rtype, 0);
                } else {
                    CError_Error(ERR_NOT_STRUCT_UNION_CLASS_MEMBER, tkidentifier->name);
                }
                return expr;
            }

            if (!IS_TYPE_POINTER(expr->data.monadic->rtype)) {
                CError_ErrorSkip(ERR_NOT_STRUCT_UNION_CLASS);
                return expr;
            }

            expr = checkreference(
                CClass_AccessMember(expr, member->type, member->qual, member->offset)
            );
            tk = lex();
            goto loop;

        case TK_INCREMENT:
            tmp = pointer_generation(expr);
            if (copts.cplusplus && CExpr_CheckOperator(TK_INCREMENT, tmp, nullnode(), &conv)) {
                if ((expr = conv.expression)) {
                    tk = lex();
                    goto loop;
                }
                CError_ASSERT(2954, tmp = conv.left);
            }
            tmp = CExpr_LValue(tmp, TRUE, TRUE);
            if (tmp->rtype == TYPE(&stbool)) {
                expr = CExpr_TempModifyExpr(tmp);
                tk = lex();
            } else {
                checkadditive(tmp);
                expr = CodeGen_CheckExpr(makemonadicnode(tmp, EPOSTINC));
                tk = lex();
            }
            goto loop;

        case TK_DECREMENT:
            tmp = pointer_generation(expr);
            if (copts.cplusplus && CExpr_CheckOperator(TK_DECREMENT, tmp, nullnode(), &conv)) {
                if ((expr = conv.expression)) {
                    tk = lex();
                    goto loop;
                }
                CError_ASSERT(2978, tmp = conv.left);
            }
            tmp = CExpr_LValue(tmp, TRUE, TRUE);
            checkadditive(tmp);
            expr = CodeGen_CheckExpr(makemonadicnode(tmp, EPOSTDEC));
            tk = lex();
            goto loop;
    }

    return expr;
}
#endif

static ENode* CExpr_ParseSizeof(void) {
    Type* type;
    ENode* expr;

    type = CExpr_ParseTypeExpression(NULL);
    if (IS_TYPE_CLASS(type) && TYPE_CLASS(type)->sominfo) {
        CError_Error(ERR_SIZEOF_NOT_SUPPORTED_SOM_CLASSES);
    }

    if (CTemplTool_IsTemplateArgumentDependentType(type)) {
        expr = CExpr_NewTemplDepENode(TDE_SIZEOF);
        expr->data.templdep.u.typeexpr.type = type;
        return expr;
    }

    if (type->size == 0) {
        if (copts.gcc_extensions && (IS_TYPE_FUNC(type) || IS_TYPE_VOID(type))) {
            return intconstnode(CABI_GetSizeTType(), 1);
        }

        if (IS_TYPE_CLASS(type) || IS_TYPE_STRUCT(type)) {
            CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, type, 0);
        } else {
            CError_Error(ERR_ILLEGAL_TYPE);
        }
    }

    return intconstnode(CABI_GetSizeTType(), type->size);
}

SInt32 scansizeof(void) {
    ENode* expr;

#if MWCCPSP
    expr = CExpr_ParseTypeOp(0); // 3.0.1
#else
    expr = CExpr_ParseSizeof();
#endif
    if (!ENODE_IS(expr, EINTCONST)) {
        CError_Error(ERR_UNIMPLEMENTED_C_FEATURE);
        return 0;
    }

    return CInt64_GetULong(&expr->data.intval);
}

static ENode* CExpr_ParseAlignof(void) {
    Type* type;
    ENode* expr;
    SInt16 align;

    type = CExpr_ParseTypeExpression(NULL);
    if (IS_TYPE_CLASS(type) && TYPE_CLASS(type)->sominfo) {
        CError_Error(ERR_ALIGNOF_NOT_SUPPORTED_SOM_CLASSES);
    }

    if (CTemplTool_IsTemplateArgumentDependentType(type)) {
        expr = CExpr_NewTemplDepENode(TDE_ALIGNOF);
        expr->data.templdep.u.typeexpr.type = type;
        return expr;
    }

    if (type->size == 0) {
        if (IS_TYPE_CLASS(type) || IS_TYPE_STRUCT(type)) {
            CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, type, 0);
        } else {
            CError_Error(ERR_ILLEGAL_TYPE);
        }
    }

    align = CMACH_TYPE_ALIGN(type);
    if (align == 0) {
        align = 1;
    }

    return intconstnode(CABI_GetSizeTType(), align);
}

SInt32 scanalignof(void) {
    ENode* expr;

    expr = CExpr_ParseAlignof();
    if (!ENODE_IS(expr, EINTCONST)) {
        CError_Error(ERR_UNIMPLEMENTED_C_FEATURE);
        return 0;
    }

    return CInt64_GetULong(&expr->data.intval);
}

static ENode* logicalexpression(ENode* expr) {
    if (copts.cplusplus && copts.booltruefalse) {
        expr->rtype = TYPE(&stbool);
#if MWCC_OLD
        return expr;
#else
    } else {
        expr->rtype = TYPE(&stsignedint);
#endif
    }
#if MWCC_OLD
    expr->rtype = TYPE(&stsignedint);
#endif
    return expr;
}

ENode* getnodeaddress(ENode* expr, Boolean isAddressOf) {
    ENode* result;
    Object* obj;

    if (!ENODE_IS(expr, EINDIRECT)) {
        expr = CExpr_LValue(expr, isAddressOf, isAddressOf);
        if (!ENODE_IS(expr, EINDIRECT)) {
            if (!isAddressOf) {
                CError_Error(ERR_NOT_LVALUE);
            }
            return nullnode();
        }
    } else {
        if (isAddressOf &&
            ENODE_IS(expr->data.monadic, EOBJREF) &&
            expr->data.monadic->data.objref->name == this_name_node &&
            cscope_currentfunc &&
            cscope_currentclass &&
            expr->data.monadic->data.objref == CClass_ThisSelfObject()) {
            CError_Error(ERR_ILLEGAL_USE_THIS);
        }
    }

#if MWCCPSP
    result = CEXPR_COPYENODE(expr);
#else
#if MWCC_OLD_LATE
    result = CExpr_CopyENode(expr);
#else
    result = lalloc(sizeof(ENode));
    *result = *expr;
#endif
#endif
restart:
    switch (result->data.monadic->type) {
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
            result->type = ETYPCON;
            if (IS_TYPE_POINTER_ONLY(result->rtype)) {
#if MWCC_ARM
                ENode_SetQuals(result, TPTR_QUAL(result->rtype));
#else
                result->flags = TPTR_QUAL(result->rtype) & ENODE_FLAG_QUALS;
#endif
            }
            result->rtype = CDecl_NewPointerType(result->rtype);
            return result;
        case EOBJREF:
            obj = result->data.monadic->data.objref;
            if (obj->datatype == DALIAS) {
                CExpr_AliasTransform(result->data.monadic);
                goto restart;
            }
            if (obj->datatype == DINLINEFUNC) {
                CError_Error(ERR_ILLEGAL_USE_INLINE_FUNCTION);
            }
            obj->flags |= OBJECT_REFERENCED;
            if (isAddressOf && !copts.cplusplus && obj->sclass == TK_REGISTER) {
                CError_Error(ERR_ILLEGAL_USE_REGISTER_VARIABLE);
            }
            break;
        case EFUNCCALL:
            if (isAddressOf &&
                !IS_TYPE_POINTER_ONLY(result->data.monadic->data.funccall.functype->functype)) {
                CError_Warning(ERR_NOT_LVALUE);
            }
            break;
        case EBITFIELD:
            CError_Error(ERR_ILLEGAL_OPERAND);
            return nullnode();
        default:
            break;
    }

    switch (result->rtype->type) {
        case TYPEPOINTER:
            result->data.monadic->rtype = CDecl_NewPointerType(result->rtype);
            result->data.monadic->flags = result->flags;
            break;
        default:
            result->data.monadic->rtype = CDecl_NewPointerType(result->rtype);
            result->data.monadic->flags = result->flags;
    }

    return result->data.monadic;
}

static ENode* CExpr_MakeStaticMemberList(NameSpaceObjectList* list) {
    NameSpaceObjectList* newlist;
    NameSpaceObjectList* n;
    ENode* result;

    newlist = NULL;
    while (list) {
        if (list->object->otype == OT_OBJECT && IS_TYPE_STATIC_METHOD(OBJECT(list->object)->type)) {
            n = galloc(sizeof(NameSpaceObjectList));
            *n = *list;
            n->next = newlist;
            newlist = n;
        }
        list = list->next;
    }

    if (!newlist) {
        CError_Warning(ERR_ILLEGAL_IMPLICIT_MEMBER_POINTER_CONVERSION);
        return nullnode();
    }

    result = CExpr_NewENode(EOBJLIST);
    result->rtype = OBJECT(newlist->object)->type;
    result->data.objlist.list = newlist;
    return result;
}

static ENode* CExpr_MakePTDM(ENode* expr) {
    ENode* result;

    CError_ASSERT(
        3416, ENODE_IS(expr, EMEMBER) && expr->data.emember->list->object->otype == OT_MEMBERVAR
    );

    result = nullnode();
    result->rtype = CExpr_NewPTMType(expr->data.emember, NULL);
    CInt64_SetLong(
        &result->data.intval, OBJ_MEMBER_VAR(expr->data.emember->list->object)->offset + 1
    );
    return result;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-2)
#endif
#if MWCCPSP
static ENode* CExpr_MemberFuncPointer(
    TypeClass* tclass,
    TypeClass* memberclass,
    NameSpaceObjectList* list,
    TemplArg* templargs,
    Type* type,
    Boolean unused,
    Boolean buildData,
    Boolean retry
);

ENode* getpointertomemberfunc301(ENode* expr, Type* type, Boolean a, Boolean b, Boolean c);
// 0x514200: a pointer to member from an EOBJACCESS node: a data member's
// offset + 1, or the member function chosen for `type`
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4091 // b137 asserts
#endif
ENode* getpointertomemberfunc301(ENode* expr, Type* type, Boolean a, Boolean b, Boolean c) {
    ObjMemberVar* ivar;
    TypeMemberPointer* tmptr;
    ENode* result;
    Type* ivartype;

    CError_ASSERT(4667, ENODE_IS(expr, EOBJACCESS));
    if (!expr->data.objaccess.nonstatic) {
        return expr;
    }
    CError_ASSERT(4669, expr->data.objaccess.list);

    if (!copts.cpp_extensions) {
        if (expr->data.objaccess.expr) {
            CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
        }
        if (!(expr->data.objaccess.addressTaken && expr->data.objaccess.is_qualified) &&
            type &&
            IS_TYPE_MEMBERPOINTER(type)) {
            CError_Warning(ERR_ILLEGAL_IMPLICIT_MEMBER_POINTER_CONVERSION);
        }
    }

    ivar = OBJ_MEMBER_VAR(expr->data.objaccess.list->object);
    if (ivar->otype == OT_MEMBERVAR) {
        func_00500ED0(
            expr->data.objaccess.tclass,
            expr->data.objaccess.tclass,
            expr->data.objaccess.memberclass,
            ivar->access,
            NULL,
            ivar->name
        );
        result = nullnode();
        ivartype = ivar->type;
        tmptr = galloc(sizeof(TypeMemberPointer));
        memclrw(tmptr, sizeof(TypeMemberPointer));
        tmptr->type = TYPEMEMBERPOINTER;
        tmptr->size = 4;
        tmptr->ty2 = TYPE(expr->data.objaccess.memberclass);
        tmptr->ty1 = ivartype;
        result->rtype = TYPE(tmptr);
#if MWCC_ARM
        ENode_SetQuals(result, ivar->qual);
#else
        result->flags = ivar->qual & ENODE_FLAG_QUALS;
#endif
        CInt64_SetLong(&result->data.intval, ivar->offset + 1);
        return result;
    }

    if (type && !IS_TYPE_MEMBERPOINTER(type)) {
        CError_Error(ERR_ILLEGAL_IMPLICIT_MEMBER_POINTER_CONVERSION);
        return nullnode();
    }
    return CExpr_MemberFuncPointer(
        expr->data.objaccess.tclass,
        expr->data.objaccess.memberclass,
        expr->data.objaccess.list,
        expr->data.objaccess.templargs,
        type,
        a,
        b,
        c
    );
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

// 0x514380: a pointer to member function: the function that fits `type`
// (a second pass ignores the exact type when `retry`), its data object
// {0, vtable index or -1, vtable offset or the function}
static ENode* CExpr_MemberFuncPointer(
    TypeClass* tclass,
    TypeClass* memberclass,
    NameSpaceObjectList* list,
    TemplArg* templargs,
    Type* type,
    Boolean unused,
    Boolean buildData,
    Boolean retry
) {
    NameSpaceObjectList* scan;
    TemplFuncInstance* inst;
    TypeMemberPointer* ptmtype;
    TypeMemberFunc* tmethod;
    TypeMemberFunc* method;
    OLinkList* olist;
    Object* obj;
    Object* cand;
    Object* dataobj;
    SInt32 data[3];
    Boolean exact;

    CError_ASSERT(4461, list->object->otype == OT_OBJECT);

    obj = NULL;
    if (!type) {
        if (list->next && list->next->object->otype != OT_OBJECT) {
            CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
            return nullnode();
        }
        obj = OBJECT(list->object);
        while (obj->datatype == DALIAS) {
            obj = obj->u.alias.object;
        }
        CError_ASSERT(4541, obj->otype == OT_OBJECT && IS_TYPE_NONSTATIC_METHOD(obj->type));
        if (TYPE_FUNC(obj->type)->flags & FUNC_IS_TEMPL) {
            CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
            return nullnode();
        }
        goto found;
    }

    exact = TRUE;
retry:
    for (scan = list; scan; scan = scan->next) {
        cand = OBJECT(scan->object);
        if (cand->otype != OT_OBJECT || !IS_TYPE_NONSTATIC_METHOD(cand->type)) {
            continue;
        }
        if (TYPE_FUNC(cand->type)->flags & FUNC_IS_TEMPL) {
            if (!obj &&
                CTempl_CanDeduceFunc(cand, TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1), templargs)) {
                inst = CTempl_DeduceFunc(
                    cand, TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1), templargs, NULL, FALSE
                );
                CError_ASSERT(4489, inst);
                cand = inst->object;
            } else {
                cand = NULL;
            }
        } else if (templargs) {
            cand = NULL;
        }
        if (!cand) {
            continue;
        }
        if (exact && !is_memberpointerequal(cand->type, TYPE_MEMBER_POINTER(type)->ty1)) {
            continue;
        }
        if (obj) {
            CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
            return nullnode();
        }
        obj = cand;
    }
    if (!obj && exact && retry) {
        exact = FALSE;
        goto retry;
    }

    if (!obj) {
        if (buildData) {
            CError_Error(ERR_ILLEGAL_TYPE);
        }
        return nullnode();
    }
    while (obj->datatype == DALIAS) {
        obj = obj->u.alias.object;
    }
    CError_ASSERT(4524, obj->otype == OT_OBJECT && IS_TYPE_NONSTATIC_METHOD(obj->type));

found:
    if (CClass_IsDestructor(obj)) {
        CError_Error(ERR_ILLEGAL_TYPE);
        return nullnode();
    }
    if (!copts.cpp_extensions) {
        func_00500ED0(tclass, tclass, memberclass, obj->access, obj, NULL);
    } else {
        func_00500ED0(
            NULL,
            TYPE_METHOD(obj->type)->theclass,
            TYPE_METHOD(obj->type)->theclass,
            obj->access,
            obj,
            NULL
        );
    }

    ptmtype = galloc(sizeof(TypeMemberPointer));
    memclrw(ptmtype, sizeof(TypeMemberPointer));
    ptmtype->type = TYPEMEMBERPOINTER;
    tmethod = galloc(sizeof(TypeMemberFunc));
    memclrw(tmethod, sizeof(TypeMemberFunc));
    *tmethod = *TYPE_METHOD(obj->type);
    CError_ASSERT(4614, tmethod->args);
    tmethod->args = tmethod->args->next;
    CDecl_MakePTMFuncType(TYPE_FUNC(tmethod));
    tmethod->flags &= ~FUNC_DEFINED;
    ptmtype->size = 12;
    ptmtype->ty2 = TYPE(tmethod->theclass);
    ptmtype->ty1 = TYPE(tmethod);

    method = TYPE_METHOD(obj->type);
    dataobj = CParser_NewGlobalDataObject(NULL);
    dataobj->name = CParser_GetUniqueName();
    dataobj->nspace = cscope_root;
    dataobj->type = TYPE(ptmtype);
    dataobj->sclass = TK_STATIC;
    if (buildData) {
        data[0] = 0;
        if (obj->datatype == DVFUNC) {
            data[1] = method->vtbl_index;
            data[2] = method->theclass->vtable->offset;
            olist = NULL;
        } else {
            data[1] = -1;
            data[2] = 0;
            olist = galloc(sizeof(OLinkList));
            olist->next = NULL;
            olist->obj = obj;
            olist->addend = 0;
            olist->offset = 8;
        }
        CInit_DeclareData(dataobj, data, olist, dataobj->type->size);
    }
    return create_objectnode(dataobj);
}
#endif
#if MWCCPSP

#endif
ENode* getpointertomemberfunc(ENode* expr, Type* type, Boolean buildData) {
    NameSpaceObjectList* list;
    Object* obj;
    Type* ptmtype;
    TypeMemberFunc* tmethod;
    OLinkList* olist;
    Object* dataobj;
    SInt32 data[3];

#if MWCCPSP
    CError_ASSERT(4667, ENODE_IS(expr, EMEMBER));
#else
    CError_ASSERT(3444, ENODE_IS(expr, EMEMBER));
#endif

    if (expr->data.emember->expr && !copts.cpp_extensions) {
        CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
    }

    if (!copts.cpp_extensions) {
        if (!(expr->data.emember->addressTaken && expr->data.emember->is_qualified)) {
            if (type && IS_TYPE_MEMBERPOINTER(type)) {
                CError_Warning(ERR_ILLEGAL_IMPLICIT_MEMBER_POINTER_CONVERSION);
            }
        }
    }

    if (expr->data.emember->list->next) {
        if (type) {
            if (IS_TYPE_MEMBERPOINTER(type)) {
                type = TYPE_MEMBER_POINTER(type)->ty1;
                for (list = expr->data.emember->list; list; list = list->next) {
                    if (list->object->otype == OT_OBJECT &&
                        is_memberpointerequal(OBJECT(list->object)->type, type)) {
                        obj = OBJECT(list->object);
                        break;
                    }
                }
                if (!list) {
                    CError_Error(ERR_ILLEGAL_TYPE);
                    return nullnode();
                }
            } else {
                return CExpr_MakeStaticMemberList(expr->data.emember->list);
            }
        } else {
            obj = OBJECT(expr->data.emember->list->object);
        }
    } else {
        obj = OBJECT(expr->data.emember->list->object);
    }

    while (obj->datatype == DALIAS) {
        obj = obj->u.alias.object;
    }

#if MWCCPSP
    CError_ASSERT(4669, obj->otype == OT_OBJECT && IS_TYPE_NONSTATIC_METHOD(obj->type));
#else
    CError_ASSERT(3505, obj->otype == OT_OBJECT && IS_TYPE_NONSTATIC_METHOD(obj->type));
#endif

    if (TYPE_FUNC(obj->type)->flags & FUNC_IS_TEMPL) {
        CError_Error(ERR_UNIMPLEMENTED_C_FEATURE);
    }

    ptmtype = CExpr_NewPTMType(expr->data.emember, obj);
    tmethod = TYPE_METHOD(obj->type);
    dataobj = CParser_NewGlobalDataObject(NULL);
    dataobj->name = CParser_GetUniqueName();
    dataobj->nspace = cscope_root;
    dataobj->type = ptmtype;
    dataobj->sclass = TK_STATIC;

    if (buildData) {
        data[0] = CTool_EndianConvertWord32(0);
        if (obj->datatype == DVFUNC) {
            olist = NULL;
            data[1] = CTool_EndianConvertWord32(tmethod->vtbl_index);
            data[2] = CTool_EndianConvertWord32(tmethod->theclass->vtable->offset);
        } else {
            data[1] = CTool_EndianConvertWord32(-1);
            data[2] = CTool_EndianConvertWord32(0);
            olist = galloc(sizeof(OLinkList));
            olist->next = NULL;
            olist->obj = obj;
            olist->addend = 0;
            olist->offset = 8;
        }
        CInit_DeclareData(dataobj, data, olist, dataobj->type->size);
    }

    return create_objectnode(dataobj);
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

static ENode* getpointertomember(ENode* expr) {
    CError_ASSERT(3556, ENODE_IS(expr, EMEMBER));

    if (expr->data.emember->expr) {
        CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
    }

    expr->data.emember->addressTaken = TRUE;
    if (!expr->data.emember->list->next) {
        if (expr->data.emember->list->object->otype == OT_MEMBERVAR) {
            return CExpr_MakePTDM(expr);
#if MWCC_OLD_LATE
        } else if (TRUE) {
            // b52 (0x4708D0): the member function stays an object access until
            // its conversion picks it (a match, then the conversion itself)
            return expr;
#endif
        } else {
            return getpointertomemberfunc(expr, NULL, TRUE);
        }
    }

    return expr;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-2)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -2179 // b137 asserts
#endif
ENode* CExpr_New_ELOGNOT_Node(ENode* input) {
#if MWCC_OLD
#define expr input
#else
    ENode* expr;
#endif
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(input)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(input->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(NULL, ELOGNOT, input);
    }

    expr = pointer_generation(input);
    if (copts.cplusplus && CExpr_CheckOperator('!', expr, NULL, &conv)) {
        if ((input = conv.expression)) {
            return input;
        }
        CError_ASSERT(3595, expr = conv.left);
    }

    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
        case TYPEARRAY:
            break;
        case TYPEENUM:
            expr = forceintegral(expr);
            break;
        case TYPEMEMBERPOINTER:
            expr = CExpr_ConvertToCondition(expr);
            break;
        default:
            CError_Error(ERR_ILLEGAL_OPERAND);
            return expr;
    }

    switch (expr->type) {
        case EINTCONST:
            expr->data.intval = CInt64_Not(expr->data.intval);
            break;
        case EFLOATCONST:
            expr->type = EINTCONST;
            CInt64_SetLong(&expr->data.intval, CMach_FloatIsZero(expr->data.floatval));
            break;
        default:
            expr = makemonadicnode(expr, ELOGNOT);
    }

#if MWCC_OLD
    expr = CodeGen_CheckExpr(expr);
    return logicalexpression(expr);
#else
    return logicalexpression(CodeGen_CheckExpr(expr));
#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD
#undef expr
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-2)
#endif
ENode* CExpr_New_EMONMIN_Node(ENode* input) {
#if MWCC_OLD
#define expr input
#else
    ENode* expr;
#endif
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(input)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(input->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(NULL, EMONMIN, input);
    }

    expr = pointer_generation(input);
    if (copts.cplusplus && CExpr_CheckOperator('-', expr, NULL, &conv)) {
        if ((input = conv.expression)) {
            return input;
        }
        CError_ASSERT(3654, expr = conv.left);
    }

    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEENUM:
            expr = integralpromote(expr);
            if (ENODE_IS(expr, EINTCONST)) {
                expr->data.intval = CMach_CalcIntMonadic(expr->rtype, '-', expr->data.intval);
                return expr;
            }
#if MWCC_OLD
            expr = makemonadicnode(expr, EMONMIN);
            expr = CodeGen_CheckExpr(expr);
            return expr;
#else
            return CodeGen_CheckExpr(ARM_ARITH(makemonadicnode(expr, EMONMIN)));
#endif
        case TYPEFLOAT:
            if (ENODE_IS(expr, EFLOATCONST)) {
                expr->data.floatval = CMach_CalcFloatMonadic(expr->rtype, '-', expr->data.floatval);
                return expr;
            }
#if MWCC_OLD
            expr = CExpr_UnaryFloatExpression(makemonadicnode(expr, EMONMIN));
            expr = CodeGen_CheckExpr(expr);
            return expr;
#else
            return CodeGen_CheckExpr(CExpr_UnaryFloatExpression(makemonadicnode(expr, EMONMIN)));
#endif
        default:
            CError_Error(ERR_ILLEGAL_OPERAND);
            return expr;
    }
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#undef expr
#endif

ENode* CExpr_New_EBINNOT_Node(ENode* input) {
    ENode* expr;
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(input)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(input->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(NULL, EBINNOT, input);
    }

    expr = pointer_generation(input);
    if (copts.cplusplus && CExpr_CheckOperator('~', expr, NULL, &conv)) {
        if ((input = conv.expression)) {
            return input;
        }
        CError_ASSERT(3704, expr = conv.left);
    }

    expr = integralpromote(expr);

    if (ENODE_IS(expr, EINTCONST)) {
        expr->data.intval = CMach_CalcIntMonadic(expr->rtype, '~', expr->data.intval);
        return expr;
    }
    expr = makemonadicnode(expr, EBINNOT);
    expr = CodeGen_CheckExpr(expr);
    return expr;
}

#if MWCCPSP
static ENode* pm_expression(
    void
); // 0x512B20: 3.0.1's cast_expression (the dyadic parser's operand)
static ENode* postfix_expression(Boolean isAddressOf);
static ENode* CExpr_PreIncrement301(ENode* expr);
static ENode* CExpr_AddressOf301(ENode* expr);
static ENode* CExpr_Deref301(ENode* expr);
static ENode* CExpr_UnaryPlus301(ENode* expr);
static ENode* CExpr_UnaryMinus301(ENode* expr);
static ENode* CExpr_BinNot301(ENode* expr);
static ENode* CExpr_LogNot301(ENode* expr);
ENode* func_0051F4D0(Boolean global); // delete

extern ENode* func_0051F530(
    ENode* expr, Boolean isGlobal, Boolean isArray
); // the delete expression

// 0x51F4D0: delete [[]] cast-expression
ENode* func_0051F4D0(Boolean isGlobal) {
    Boolean isArray;

    if ((tk = lex()) == '[') {
        if ((tk = lex()) != ']') {
            CError_Error(ERR_RBRACKET_EXPECTED);
        } else {
            tk = lex();
        }
        isArray = TRUE;
    } else {
        isArray = FALSE;
    }
    return func_0051F530(pm_expression(), isGlobal, isArray);
}

// 0x513B30: ++x
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3310 // b137 asserts
#endif
static ENode* CExpr_PreIncrement301(ENode* expr) {
    Conversion conv;
#if MWCC_PS2_SHARED
    ENode* e;
#endif
    ENode* one;

    if (CTemplTool_IsTemplDepExpr(expr)) {
        return CTempl_MakeTemplDepExpr(NULL, EPREINC, expr);
    }
#if MWCC_PS2_SHARED
    e = CExpr_RewriteConst(pointer_generation2(expr));
    expr = e;
    if (copts.cplusplus && CExpr_CheckOperator(TK_INCREMENT, e, NULL, &conv)) {
        expr = conv.expression;
        if (expr) {
            return expr;
        }
#else
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (copts.cplusplus && CExpr_CheckOperator(TK_INCREMENT, expr, NULL, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#endif
        expr = conv.left;
        CError_ASSERT(5004, expr);
    }
    expr = CExpr_LValue(expr, TRUE, TRUE);
    if (expr->rtype == TYPE(&stbool)) {
        one = nullnode();
        one->rtype = TYPE(&stbool);
        CInt64_SetLong(&one->data.intval, 1);
        return makediadicnode(expr, one, EASS);
    }
    checkadditive(expr);
    return CodeGen_CheckExpr(makemonadicnode(expr, EPREINC));
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#pragma auto_inline off
// 0x513C20: ~x
static ENode* CExpr_BinNot301(ENode* expr) {
    Conversion conv;
#if MWCC_PS2_SHARED
    ENode* e;
#endif

    if (CTemplTool_IsTemplDepExpr(expr)) {
        return CTempl_MakeTemplDepExpr(NULL, EBINNOT, expr);
    }
#if MWCC_PS2_SHARED
    e = CExpr_RewriteConst(pointer_generation2(expr));
    expr = e;
    if (copts.cplusplus && CExpr_CheckOperator('~', e, NULL, &conv)) {
        expr = conv.expression;
        if (expr) {
            return expr;
        }
#else
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (copts.cplusplus && CExpr_CheckOperator('~', expr, NULL, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#endif
        expr = conv.left;
        CError_ASSERT(4973, expr);
    }
    expr = integralpromote(expr);
    if (ENODE_IS(expr, EINTCONST)) {
        expr->data.intval = CMach_CalcIntMonadic(expr->rtype, '~', expr->data.intval);
        return expr;
    }
    return CodeGen_CheckExpr(makemonadicnode(expr, EBINNOT));
}
#pragma auto_inline reset

// 0x513CE0: &x (an EOBJACCESS stays one; its type decides later)
static ENode* CExpr_AddressOf301(ENode* expr) {
    Conversion conv;
    ENode* result;

    if (CTemplTool_IsTemplDepExpr(expr)) {
        result = CExpr_NewTemplDepENode(TDE_ADDRESS_OF);
        result->data.templdep.u.monadic = expr;
        return result;
    }
    if (copts.cplusplus && CExpr_CheckOperator('&', expr, NULL, &conv)) {
        CError_ASSERT(4943, conv.expression);
        return conv.expression;
    }
    if (copts.mpwc_relax &&
        !copts.cplusplus &&
        IS_TYPE_ARRAY(expr->rtype) &&
        ENODE_IS(expr, EINDIRECT)) {
        return CExpr_RewriteConst(pointer_generation2(expr));
    }
    if (ENODE_IS(expr, EOBJACCESS)) {
        return expr;
    }
    if (!CExpr_IsLValue(expr)) {
        CError_Warning(ERR_NOT_LVALUE);
    }
    return getnodeaddress(expr, TRUE);
}

// 0x513DB0: *x
static ENode* CExpr_Deref301(ENode* expr) {
    Conversion conv;
#if MWCC_PS2_SHARED
    ENode* e;
#endif
    ENode* result;

    if (CTemplTool_IsTemplDepExpr(expr)) {
        result = CExpr_NewTemplDepENode(TDE_DEREF);
        result->data.templdep.u.monadic = expr;
        return result;
    }
#if MWCC_PS2_SHARED
    e = CExpr_RewriteConst(pointer_generation2(expr));
    expr = e;
    if (copts.cplusplus && CExpr_CheckOperator('*', e, NULL, &conv)) {
        expr = conv.expression;
        if (expr) {
            return expr;
        }
#else
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (copts.cplusplus && CExpr_CheckOperator('*', expr, NULL, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#endif
        expr = conv.left;
        CError_ASSERT(4911, expr);
    }
    if (!IS_TYPE_POINTER_ONLY(expr->rtype)) {
        CError_Error(ERR_POINTER_ARRAY_REQUIRED);
        return expr;
    }
    expr = makemonadicnode(expr, EINDIRECT);
    expr->rtype = TPTR_TARGET(expr->rtype);
    CDecl_CompleteType(expr->rtype);
    return expr;
}

// 0x513E70: +x
static ENode* CExpr_UnaryPlus301(ENode* expr) {
    Conversion conv;
#if MWCC_PS2_SHARED
    ENode* e;
#endif
    ENode* result;

    if (CTemplTool_IsTemplDepExpr(expr)) {
        result = CExpr_NewTemplDepENode(TDE_UNARYPLUS);
        result->data.templdep.u.monadic = expr;
        return result;
    }
#if MWCC_PS2_SHARED
    e = CExpr_RewriteConst(pointer_generation2(expr));
    expr = e;
    if (copts.cplusplus && CExpr_CheckOperator('+', e, NULL, &conv)) {
        expr = conv.expression;
        if (expr) {
            return expr;
        }
#else
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (copts.cplusplus && CExpr_CheckOperator('+', expr, NULL, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#endif
        expr = conv.left;
        CError_ASSERT(4871, expr);
    }
    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEENUM:
            return integralpromote(expr);
        case TYPEFLOAT:
        case TYPEPOINTER:
        case TYPEARRAY:
            return expr;
        default:
#if MWCC_ARM
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, ENODE_QUALS(expr));
#else
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
            return expr;
    }
}

// 0x513F40: -x
static ENode* CExpr_UnaryMinus301(ENode* expr) {
    Conversion conv;
#if MWCC_PS2_SHARED
    ENode* e;
#endif

    if (CTemplTool_IsTemplDepExpr(expr)) {
        return CTempl_MakeTemplDepExpr(NULL, EMONMIN, expr);
    }
#if MWCC_PS2_SHARED
    e = CExpr_RewriteConst(pointer_generation2(expr));
    expr = e;
    if (copts.cplusplus && CExpr_CheckOperator('-', e, NULL, &conv)) {
        expr = conv.expression;
        if (expr) {
            return expr;
        }
#else
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (copts.cplusplus && CExpr_CheckOperator('-', expr, NULL, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#endif
        expr = conv.left;
        CError_ASSERT(4813, expr);
    }
    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEENUM:
            expr = integralpromote(expr);
            if (ENODE_IS(expr, EINTCONST)) {
                expr->data.intval = CMach_CalcIntMonadic(expr->rtype, '-', expr->data.intval);
                return expr;
            }
            return CodeGen_CheckExpr(makemonadicnode(expr, EMONMIN));
        case TYPEFLOAT:
            if (ENODE_IS(expr, EFLOATCONST)) {
                expr->data.floatval = CMach_CalcFloatMonadic(expr->rtype, '-', expr->data.floatval);
                return expr;
            }
            return CodeGen_CheckExpr(CExpr_UnaryFloatExpression(makemonadicnode(expr, EMONMIN)));
        default:
#if MWCC_ARM
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, ENODE_QUALS(expr));
#else
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
            return expr;
    }
}

// 0x514090: !x
static ENode* CExpr_LogNot301(ENode* expr) {
    Conversion conv;
#if MWCC_PS2_SHARED
    ENode* e;
#endif
    ENode* result;

    if (CTemplTool_IsTemplDepExpr(expr)) {
        return CTempl_MakeTemplDepExpr(NULL, ELOGNOT, expr);
    }
#if MWCC_PS2_SHARED
    e = CExpr_RewriteConst(pointer_generation2(expr));
    expr = e;
    if (copts.cplusplus && CExpr_CheckOperator('!', e, NULL, &conv)) {
        expr = conv.expression;
        if (expr) {
            return expr;
        }
#else
    expr = CExpr_RewriteConst(pointer_generation2(expr));
    if (copts.cplusplus && CExpr_CheckOperator('!', expr, NULL, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#endif
        expr = conv.left;
        CError_ASSERT(4754, expr);
    }
    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
        case TYPEARRAY:
            break;
        case TYPEENUM:
            expr = forceintegral(expr);
            break;
        case TYPEMEMBERPOINTER:
            expr = CExpr_ConvertToCondition(expr);
            break;
        default:
#if MWCC_ARM
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, ENODE_QUALS(expr));
#else
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
            return expr;
    }
    switch (expr->type) {
        case EINTCONST:
            expr->data.intval = CInt64_Not(expr->data.intval);
            break;
        case EFLOATCONST:
            expr->type = EINTCONST;
            CInt64_SetLong(&expr->data.intval, CMach_FloatIsZero(expr->data.floatval));
            break;
        default:
            expr = makemonadicnode(expr, ELOGNOT);
    }
    result = CodeGen_CheckExpr(expr);
    if (copts.cplusplus && copts.booltruefalse) {
        result->rtype = TYPE(&stbool);
    } else {
        result->rtype = TYPE(&stsignedint);
    }
    return result;
}

// 0x513730
ENode* unary_expression(void) {
    ENode* expr;
    Conversion conv;
#if MWCCPS2
    ENode* e;
#endif

    switch (tk) {
        case TK_COLON_COLON:
            switch (lookahead()) {
                case TK_DELETE:
                    tk = lex();
                    return func_0051F4D0(TRUE);
                case TK_NEW:
                    tk = lex();
                    return scannew(TRUE);
            }
            return postfix_expression(FALSE);
        case TK_NEW:
            return scannew(FALSE);
        case TK_DELETE:
            return func_0051F4D0(FALSE);
        case TK_INCREMENT:
            tk = lex();
            return CExpr_PreIncrement301(copts.cplusplus ? pm_expression() : unary_expression());
        case TK_DECREMENT:
            tk = lex();
            expr = copts.cplusplus ? pm_expression() : unary_expression();
            if (CTemplTool_IsTemplDepExpr(expr)) {
                return CTempl_MakeTemplDepExpr(NULL, EPREDEC, expr);
            }
#if MWCCPS2
            e = CExpr_RewriteConst(pointer_generation2(expr));
            expr = e;
            if (copts.cplusplus && CExpr_CheckOperator(TK_DECREMENT, e, NULL, &conv)) {
                expr = conv.expression;
                if (expr) {
                    return expr;
                }
#else
            expr = CExpr_RewriteConst(pointer_generation2(expr));
            if (copts.cplusplus && CExpr_CheckOperator(TK_DECREMENT, expr, NULL, &conv)) {
                if (conv.expression) {
                    return conv.expression;
                }
#endif
                expr = conv.left;
                CError_ASSERT(5040, expr);
            }
            expr = CExpr_LValue(expr, TRUE, TRUE);
            checkadditive(expr);
            return CodeGen_CheckExpr(makemonadicnode(expr, EPREDEC));
        case '&':
            tk = lex();
            if (!copts.cplusplus) {
                expr = pm_expression();
            } else if (tk == TK_IDENTIFIER || tk == TK_INHERITED || tk == TK_COLON_COLON) {
                expr = postfix_expression(TRUE);
                if (ENODE_IS(expr, EOBJACCESS) && expr->data.objaccess.nonstatic) {
                    expr->data.objaccess.addressTaken = TRUE;
                }
            } else {
                expr = pm_expression();
            }
            return CExpr_AddressOf301(expr);
        case '*':
            tk = lex();
            return CExpr_Deref301(pm_expression());
        case '+':
            tk = lex();
            return CExpr_UnaryPlus301(pm_expression());
        case '-':
            tk = lex();
            return CExpr_UnaryMinus301(pm_expression());
        case '~':
            tk = lex();
            return CExpr_BinNot301(pm_expression());
        case '!':
            tk = lex();
            return CExpr_LogNot301(pm_expression());
        case TK_SIZEOF:
            return CExpr_ParseTypeOp(0);
        case TK_UU_ALIGNOF_UU:
            return CExpr_ParseTypeOp(1);
        default:
            return postfix_expression(FALSE);
    }
}
#else
ENode* unary_expression(void) {
    ENode* expr;
    ENode* node;
    Conversion conv;

    switch (tk) {
        case TK_COLON_COLON:
            switch (lookahead()) {
                case TK_NEW:
                    tk = lex();
                    return scannew(TRUE);
                case TK_DELETE:
                    tk = lex();
                    return scandelete(TRUE);
            }
            return postfix_expression(FALSE);

        case TK_NEW:
            return scannew(FALSE);
        case TK_DELETE:
            return scandelete(FALSE);
        case TK_INCREMENT:
            tk = lex();
            if (copts.cplusplus) {
                expr = pointer_generation(cast_expression());
                if (CExpr_CheckOperator(TK_INCREMENT, expr, NULL, &conv)) {
                    if ((node = conv.expression)) {
                        return node;
                    }
                    CError_ASSERT(3750, expr = conv.left);
                }
            } else {
                expr = pointer_generation(unary_expression());
            }
            expr = CExpr_LValue(expr, TRUE, TRUE);
            if (expr->rtype == TYPE(&stbool)) {
                node = nullnode();
                node->rtype = TYPE(&stbool);
                CInt64_SetLong(&node->data.intval, 1);
                return makediadicnode(expr, node, EASS);
            } else {
                checkadditive(expr);
                return CodeGen_CheckExpr(makemonadicnode(expr, EPREINC));
            }
        case TK_DECREMENT:
            tk = lex();
            if (copts.cplusplus) {
                expr = pointer_generation(cast_expression());
                if (CExpr_CheckOperator(TK_DECREMENT, expr, NULL, &conv)) {
                    if ((node = conv.expression)) {
                        return node;
                    }
                    CError_ASSERT(3778, expr = conv.left);
                }
            } else {
                expr = pointer_generation(unary_expression());
            }
            expr = CExpr_LValue(expr, TRUE, TRUE);
            checkadditive(expr);
            return CodeGen_CheckExpr(makemonadicnode(expr, EPREDEC));

        case '&':
            if (copts.cplusplus) {
                switch ((tk = lex())) {
                    case TK_IDENTIFIER:
                    case TK_INHERITED:
                    case TK_COLON_COLON:
                        expr = postfix_expression(TRUE);
                        if (ENODE_IS(expr, EMEMBER)) {
                            return getpointertomember(expr);
                        }
                        break;
                    default:
                        expr = cast_expression();
                }

                if (CExpr_CheckOperator('&', expr, NULL, &conv)) {
                    CError_ASSERT(3811, conv.expression);
                    return conv.expression;
                }
            } else {
                tk = lex();
                expr = cast_expression();
            }

            if (copts.mpwc_relax &&
                !copts.cplusplus &&
                IS_TYPE_ARRAY(expr->rtype) &&
                ENODE_IS(expr, EINDIRECT)) {
                return pointer_generation(expr);
            }
            if (ENODE_IS(expr, EOBJLIST)) {
                return expr;
            }

            if (IS_TYPE_TEMPLDEPEXPR(expr->rtype)) {
                node = CExpr_NewTemplDepENode(TDE_ADDRESS_OF);
                node->data.templdep.u.monadic = expr;
                return node;
            }

            return getnodeaddress(expr, TRUE);

        case '*':
            tk = lex();
            expr = pointer_generation(cast_expression());
            if (copts.cplusplus && CExpr_CheckOperator('*', expr, NULL, &conv)) {
                if ((node = conv.expression)) {
                    return node;
                }
                CError_ASSERT(3842, expr = conv.left);
            }

            if (!IS_TYPE_POINTER(expr->rtype)) {
                CError_Error(ERR_POINTER_ARRAY_REQUIRED);
                return expr;
            }

            expr = makemonadicnode(expr, EINDIRECT);
            CDecl_CompleteType(expr->rtype = TPTR_TARGET(expr->rtype));
            return expr;

        case '+':
            tk = lex();
            expr = pointer_generation(cast_expression());
            if (copts.cplusplus && CExpr_CheckOperator('+', expr, NULL, &conv)) {
                if ((node = conv.expression)) {
                    return node;
                }
                CError_ASSERT(3854, expr = conv.left);
            }

            switch (expr->rtype->type) {
                case TYPEINT:
                case TYPEENUM:
                    return integralpromote(expr);
                case TYPEFLOAT:
                case TYPEPOINTER:
                case TYPEARRAY:
                    return expr;
                default:
                    CError_Error(ERR_ILLEGAL_OPERAND);
                    return expr;
            }

        case '-':
            tk = lex();
            return CExpr_New_EMONMIN_Node(cast_expression());
        case '~':
            tk = lex();
            return CExpr_New_EBINNOT_Node(cast_expression());
        case '!':
            tk = lex();
            return CExpr_New_ELOGNOT_Node(cast_expression());

        case TK_SIZEOF:
            return CExpr_ParseSizeof();
        case TK_UU_ALIGNOF_UU:
            return CExpr_ParseAlignof();

        case TK_LOGICAL_AND:
            if (copts.ANSIstrict) {
                break;
            }

            if ((tk = lex()) != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return nullnode();
            }

#if MWCCPSP || MWCC_OLD_LATE
            expr = CExpr_NewENode(ELABEL);
#else
            expr = lalloc(sizeof(ENode));
            expr->type = ELABEL;
            expr->cost = 0;
            expr->flags = 0;
#endif
            expr->rtype = TYPE(&void_ptr);
            expr->data.label = findlabel();
            if (!expr->data.label) {
                expr->data.label = newlabel();
                expr->data.label->name = tkidentifier;
                expr->data.label->next = Labels;
                Labels = expr->data.label;
            }
            tk = lex();
            return expr;
    }

    return postfix_expression(FALSE);
}
#endif

ENode* do_castnullcheck(ENode* condexpr, ENode* nullcheckexpr) {
    ENode* result;

    if (isnotzero(nullcheckexpr)) {
        return condexpr;
    }

#if MWCCPSP
    result = CEXPR_COPYENODE(condexpr);
#else
#if MWCC_OLD_LATE
    result = CExpr_CopyENode(condexpr);
#else
    result = lalloc(sizeof(ENode));
    *result = *condexpr;
#endif
#endif
    result->type = ENULLCHECK;
#if MWCCPSP
    result->data.nullcheck.nullcheckexpr = CEXPR_COPYENODE(nullcheckexpr);
#else
    result->data.nullcheck.nullcheckexpr = lalloc(sizeof(ENode));
    *result->data.nullcheck.nullcheckexpr = *nullcheckexpr;
#endif
    result->data.nullcheck.condexpr = condexpr;
    result->data.nullcheck.precompid = CParser_GetUniqueID();

    nullcheckexpr->type = EPRECOMP;
    nullcheckexpr->data.precompid = result->data.nullcheck.precompid;

    return result;
}

ENode* CExpr_SafeClassPointerCast(
    ENode* expr, TypeClass* a, TypeClass* b, Boolean typconflag, Boolean pathcheckflag
) {
    ENode* result;

    result = CClass_ClassPointerCast(expr, a, b, typconflag, TRUE, pathcheckflag);
    if (result != expr) {
        if (!(ENODE_IS(result, ETYPCON) && result->data.monadic == expr)) {
            result = do_castnullcheck(result, expr);
        }
    }
    return result;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-2)
#endif
ENode* PointerToMemberCast(
    ENode* expr, TypeMemberPointer* tm1, TypeMemberPointer* tm2, Boolean checkAccess
) {
    BClassList* path;
    Boolean negate;
    short depth;
    Boolean isambig;
    SInt32 pathoffset;
    CInt64 pathoffset64;
    ENode* result;

#if MWCCPSP
    CError_ASSERT(5227, IS_TYPE_CLASS(tm1->ty2));
    CError_ASSERT(5228, IS_TYPE_CLASS(tm2->ty2));
#else
    CError_ASSERT(3986, IS_TYPE_CLASS(tm1->ty2));
    CError_ASSERT(3987, IS_TYPE_CLASS(tm2->ty2));
#endif

    if (tm1->ty2 == tm2->ty2) {
        expr->rtype = TYPE(tm2);
        return expr;
    }

    negate = FALSE;
    path = CClass_GetBasePath(TYPE_CLASS(tm2->ty2), TYPE_CLASS(tm1->ty2), &depth, &isambig);
    if (!path) {
        path = CClass_GetBasePath(TYPE_CLASS(tm1->ty2), TYPE_CLASS(tm2->ty2), &depth, &isambig);
        if (!path) {
            goto failed;
        }
        negate = TRUE;
    }

    if (isambig) {
        CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
    }

    if ((pathoffset = CClass_GetPathOffset(path)) < 0) {
        goto failed;
    }
    if (negate) {
        pathoffset = -pathoffset;
    }

    if (checkAccess) {
        CClass_CheckPathAccess(path, NULL, ACCESSPUBLIC);
    }

    if (tm1->size != tm2->size) {
failed:
        CError_Error(ERR_ILLEGAL_EXPLICIT_CONVERSION_FROM, tm1, 0, tm2, 0);
        return nullnode();
    }

    if (!pathoffset) {
        expr->rtype = TYPE(tm2);
        return expr;
    }

    if (tm1->size == 4u) {
        if (ENODE_IS(expr, EINTCONST)) {
            if (!CInt64_IsZero(&expr->data.intval)) {
                CInt64_SetLong(&pathoffset64, pathoffset);
                expr->data.intval = CInt64_Add(expr->data.intval, pathoffset64);
            }
            expr->rtype = TYPE(tm2);
            return expr;
        } else {
#if MWCCPSP
            expr->rtype = TYPE_UNSIGNED_OFFSET;
#else
#if MWCC_OLD
            expr->rtype = TYPE(&stofsulong);
#else
            expr->rtype = TYPE(&stunsignedlong);
#endif
#endif
            result = makemonadicnode(
#if MWCCPSP
                makediadicnode(expr, intconstnode(TYPE_UNSIGNED_OFFSET, pathoffset), EADD), ETYPCON
#else
#if MWCC_OLD
                makediadicnode(expr, intconstnode(TYPE(&stofsulong), pathoffset), EADD), ETYPCON
#else
                makediadicnode(expr, intconstnode(TYPE(&stunsignedlong), pathoffset), EADD), ETYPCON
#endif
#endif
            );
            result->rtype = TYPE(tm2);
            return do_castnullcheck(result, expr);
        }
    } else {
        expr = funccallexpr(
            rt_ptmf_cast,
#if MWCC_OLD
            intconstnode(TYPE(&stofsulong), pathoffset),
#else
            intconstnode(TYPE(&stsignedlong), pathoffset),
#endif
            getnodeaddress(expr, FALSE),
            create_temp_node(TYPE(&ptmstruct)),
            NULL
        );
        result = makemonadicnode(expr, EINDIRECT);
        result->rtype = TYPE(tm2);
        return result;
    }
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCCPSP
ENode* CExpr_MemberPointerConversion(
    ENode* expr, TypeMemberPointer* type, Boolean buildData, Boolean retry
) {
#else
ENode* CExpr_MemberPointerConversion(ENode* expr, TypeMemberPointer* type, Boolean buildData) {
#endif
    if (ENODE_IS(expr, EINTCONST) && CInt64_IsZero(&expr->data.intval)) {
        if (IS_TYPE_FUNC(type->ty1)) {
            expr = create_objectnode(rt_ptmf_null);
        }
        expr->rtype = TYPE(type);
        return expr;
    }
    if (ENODE_IS(expr, EMEMBER)) {
#if MWCC_PS2_SHARED
        expr = getpointertomemberfunc301(expr, TYPE(type), FALSE, buildData, retry);
        return expr;
#elif MWCCPSP
        return getpointertomemberfunc301(expr, TYPE(type), FALSE, buildData, retry);
#else
#if MWCC_OLD
    expr = getpointertomemberfunc(expr, TYPE(type), buildData);
    return expr;
#else
    return getpointertomemberfunc(expr, TYPE(type), buildData);
#endif
#endif
    }

    return expr;
}

static ENode* CExpr_MemberPointerCast(ENode* expr, TypeMemberPointer* type, UInt32 qual) {
    if (!IS_TYPE_MEMBERPOINTER(expr->rtype)) {
#if MWCCPSP
        expr = CExpr_MemberPointerConversion(expr, type, TRUE, TRUE);
#else
        expr = CExpr_MemberPointerConversion(expr, type, TRUE);
#endif
    }

    if (!IS_TYPE_MEMBERPOINTER(expr->rtype)) {
        CError_Error(ERR_ILLEGAL_TYPE_CAST);
        return nullnode();
    }

    expr = PointerToMemberCast(expr, TYPE_MEMBER_POINTER(expr->rtype), type, FALSE);
#if MWCC_ARM
    ENode_SetQuals(expr, qual);
#else
    expr->flags = qual & ENODE_FLAG_QUALS;
#endif
    return expr;
}

#if MWCCPSP
#define EOBJLIST301 EOBJACCESS // 3.0.1: overloaded names are object accesses too

#endif
ENode* do_typecast(ENode* expr, Type* type, UInt32 qual) {
    TypePointer* tptr;
    ENode* tmp;
    short flags;

#if OLD_IS(OLD_233)
    if (!COPTS_T.old_argmatch) {
#else
    if (!copts.old_argmatch) {
#endif
        expr = CExpr_Convert(expr, type, qual, TRUE, FALSE);
        return expr;
    }

#if MWCCPSP
    if (copts.cpp_extensions && is_typesame(expr->rtype, type) && !ENODE_IS(expr, EOBJLIST301)) {
#else
    if (copts.cpp_extensions && is_typesame(expr->rtype, type) && !ENODE_IS(expr, EOBJLIST)) {
#endif
        expr->rtype = type;
        expr->flags &= ~ENODE_FLAG_QUALS;
        expr->flags |= qual & ENODE_FLAG_QUALS;
        return expr;
    }

    switch (type->type) {
        case TYPEARRAY:
            CError_Error(
                ERR_ILLEGAL_EXPLICIT_CONVERSION_FROM, expr->rtype, ENODE_QUALS(expr), type, qual
            );
            return expr;
        case TYPEMEMBERPOINTER:
            if (!IS_TYPE_CLASS(expr->rtype)) {
                return CExpr_MemberPointerCast(expr, TYPE_MEMBER_POINTER(type), qual);
            }
        default:
            break;
    }

    flags = qual & ENODE_FLAG_QUALS;

#if MWCCPSP
    if (ENODE_IS(expr, EOBJLIST301)) {
#else
    if (ENODE_IS(expr, EOBJLIST)) {
#endif
        return CExpr_AssignmentPromotion(expr, type, qual & ENODE_FLAG_QUALS, TRUE);
    }

    if (ENODE_IS(expr, EOBJREF) && IS_TYPE_NONSTATIC_METHOD(expr->data.objref->type)) {
        CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
        return nullnode();
    }

    if (type == &stvoid) {
        expr = makemonadicnode(expr, ETYPCON);
        expr->rtype = type;
        expr->flags = flags;
        return expr;
    }

    if (IS_TYPE_REFERENCE(type)) {
        tmp = getnodeaddress(expr, FALSE);
        tptr = galloc(sizeof(TypePointer));
        *tptr = *TYPE_POINTER(type);
        tptr->qual &= ~Q_REFERENCE;

        tmp = do_typecast(tmp, TYPE(tptr), qual);
        tmp = makemonadicnode(tmp, EINDIRECT);
        tmp->rtype = TPTR_TARGET(type);
        tmp->flags = flags;
        return tmp;
    }

    if (IS_TYPE_CLASS(expr->rtype) || IS_TYPE_CLASS(type)) {
        if (expr->rtype->size == 0) {
            CDecl_CompleteType(expr->rtype);
        }

        if (expr->rtype == type && !CClass_CopyConstructor(TYPE_CLASS(type))) {
            return expr;
        }

        if (user_assign_check(expr, type, qual, TRUE, TRUE, TRUE)) {
            assign_node->flags = flags;
            return assign_node;
        }

        CError_Error(
            ERR_ILLEGAL_EXPLICIT_CONVERSION_FROM, expr->rtype, ENODE_QUALS(expr), type, qual
        );
        return nullnode();
    }

    if (IS_TYPE_STRUCT(type) && copts.cplusplus && is_typesame(expr->rtype, type)) {
        expr->rtype = type;
        expr->flags = flags;
        return expr;
    }

    if (type == TYPE(&stbool)) {
        expr = CExpr_ConvertToBool(expr, TRUE);
        expr->flags = flags;
        return expr;
    }

    if (IS_TYPE_ENUM(type)) {
        tmp = do_typecast(expr, TYPE_ENUM(type)->enumtype, qual);
        if (!ENODE_IS(tmp, EINTCONST)) {
            tmp = makemonadicnode(tmp, ETYPCON);
        }
        tmp->rtype = type;
        tmp->flags = flags;
        return tmp;
    }

    if (IS_TYPE_INT_OR_FLOAT(type)) {
        if (ENODE_IS(expr, ETYPCON) &&
            expr->rtype->type == type->type &&
            expr->rtype->size == type->size) {
            if (is_unsigned(expr->rtype) == is_unsigned(type) && ENODE_QUALS(expr) == qual) {
                expr->rtype = type;
                expr->flags |= ENODE_FLAG_SAME_TYPE_CAST;
                return expr;
            }
        }

        if (IS_TYPE_ENUM(expr->rtype)) {
            expr = forceintegral(expr);
        }

        if (IS_TYPE_INT_OR_FLOAT(expr->rtype)) {
#if MWCCPSP
            // 3.0.1 marks a conversion node of its own
            tmp = promote(expr, type);
            if (ENODE_IS(tmp, ETYPCON) && tmp != expr) {
                flags |= ENODE_FLAG_SAME_TYPE_CAST;
            }
            tmp->flags = flags;
            return tmp;
#else
            expr = promote(expr, type);
            expr->flags = flags;
            return expr;
#endif
        }

        if (!(IS_TYPE_POINTER_ONLY(expr->rtype) && !IS_TYPE_FLOAT(type))) {
            CError_Error(
                ERR_ILLEGAL_EXPLICIT_CONVERSION_FROM, expr->rtype, ENODE_QUALS(expr), type, qual
            );
#if MWCCPSP
            return nullnode();
#endif
        }

        if (ENODE_IS(expr, ETYPCON) && ENODE_IS(tmp = expr->data.monadic, EINTCONST)) {
            tmp->rtype = type;
            tmp->flags = flags;
#if MWCCPSP
            tmp->data.intval = CExpr_IntConstConvert(type, TYPE_UNSIGNED_OFFSET, tmp->data.intval);
#else
#if MWCC_OLD
            tmp->data.intval = CExpr_IntConstConvert(type, TYPE(&stofsulong), tmp->data.intval);
#else
            tmp->data.intval = CExpr_IntConstConvert(type, TYPE(&stunsignedlong), tmp->data.intval);
#endif
#endif
            return tmp;
        }

        if (type->size != 4) {
            expr = makemonadicnode(expr, ETYPCON);
#if MWCCPSP
            expr->rtype = TYPE_UNSIGNED_OFFSET;
#else
#if MWCC_OLD
            expr->rtype = TYPE(&stofsulong);
#else
            expr->rtype = TYPE(&stunsignedlong);
#endif
#endif
        }

        expr = makemonadicnode(expr, ETYPCON);
        expr->rtype = type;
        expr->flags = flags;
        return expr;
    }

    if (IS_TYPE_POINTER(type)) {
        if (IS_TYPE_POINTER(expr->rtype)) {
            tptr = TYPE_POINTER(TPTR_TARGET(expr->rtype));
            if (IS_TYPE_CLASS(tptr) && IS_TYPE_CLASS(TPTR_TARGET(type))) {
                expr = CExpr_SafeClassPointerCast(
                    expr, TYPE_CLASS(tptr), TYPE_CLASS(TPTR_TARGET(type)), TRUE, FALSE
                );
            }

            if (!ENODE_IS(expr, ETYPCON)) {
                expr = makemonadicnode(expr, ETYPCON);
            }

            expr->rtype = type;
            expr->flags = flags;
            return expr;
        }

        if (!IS_TYPE_INT(expr->rtype)) {
            if (!IS_TYPE_ENUM(expr->rtype)) {
                CError_Error(
                    ERR_ILLEGAL_EXPLICIT_CONVERSION_FROM, expr->rtype, ENODE_QUALS(expr), type, qual
                );
                return expr;
            }
            expr = forceintegral(expr);
        }

        if (expr->rtype->size != 4) {
            if (!ENODE_IS(expr, EINTCONST)) {
                expr = makemonadicnode(expr, ETYPCON);
            }
#if MWCCPSP
            expr->rtype = TYPE_UNSIGNED_OFFSET;
#else
#if MWCC_OLD
            expr->rtype = TYPE(&stofsulong);
#else
            expr->rtype = TYPE(&stunsignedlong);
#endif
#endif
        }

        expr = makemonadicnode(expr, ETYPCON);
        expr->rtype = type;
        expr->flags = flags;
        return expr;
    }

#if !MWCCPSP
    if ((tmp = CodeGen_HandleTypeCast(expr, type, qual))) {
        return tmp;
    }
#endif

    CError_Error(ERR_ILLEGAL_EXPLICIT_CONVERSION_FROM, expr->rtype, ENODE_QUALS(expr), type, qual);
    return nullnode();
}

static Boolean isvectorconst(ENode* node) {
    if (ENODE_IS3(node, ECOMMA, EINTCONST, EFLOATCONST)) {
        return TRUE;
    } else {
        return FALSE;
    }
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (5655)
#endif
ENode* cast_expression(void) {
    ENode* expr;
    ENode* result;
    ENodeList* args;
    DeclInfo di;
    MWVector128 vec;

    if (!(tk == '(' && islookaheaddeclaration())) {
        return unary_expression();
    }
    tk = lex();

    memclrw(&di, sizeof(DeclInfo));
    CParser_GetDeclSpecs(&di, FALSE);
    scandeclarator(&di);

    if (tk != ')') {
        CError_ErrorSkip(ERR_RPAREN_EXPECTED);
    } else {
        tk = lex();
    }

    if (di.name) {
        CError_Error(ERR_ILLEGAL_TYPE_CAST);
    }

#if MWCCPSP
    if (COPTS_GONE(altivec_model) && tk == '(' && IS_TYPE_VECTOR(di.thetype)) {
#else
#if MWCC_OLD
    if (COPTS_X.altivec_model && tk == '(' && IS_TYPE_VECTOR(di.thetype)) {
#else
    if (copts.altivec_model && tk == '(' && IS_TYPE_VECTOR(di.thetype)) {
#endif
#endif
        Boolean save_warn = copts.warn_no_side_effect;
        copts.warn_no_side_effect = FALSE;
        tk = lex();
        expr = s_expression();
        copts.warn_no_side_effect = save_warn;
        if (tk != ')') {
            CError_ErrorSkip(ERR_RPAREN_EXPECTED);
        } else {
            tk = lex();
        }

        if (CodeGen_CollapseVectorExpression(expr, &vec, di.thetype)) {
#if MWCCPSP || MWCC_OLD_LATE
            result = CExpr_NewENode(EVECTOR128CONST);
#else
            result = lalloc(sizeof(ENode));
            result->type = EVECTOR128CONST;
#endif
            if ((result->cost = expr->cost) == 0) {
                result->cost = 1;
            }
            result->flags = ENODE_QUALS(expr);
            result->rtype = di.thetype;
            result->data.vector128val = vec;
        } else {
            result = makemonadicnode(expr, ETYPCON);
        }
        result->rtype = di.thetype;
        result->flags = expr->flags;
        return result;
    }

    if (tk == '{' && (!copts.ANSIstrict || copts.c9x) && !IS_TYPE_VECTOR(di.thetype)) {
        return CInit_AutoObject(NULL, di.thetype, di.qual);
    }

    expr = cast_expression();
    if (copts.cplusplus &&
        (CTemplTool_IsTemplateArgumentDependentType(di.thetype) ||
         CTemplTool_IsTemplateArgumentDependentExpression(expr))) {
        args = lalloc(sizeof(ENodeList));
        args->next = NULL;
        args->node = expr;
        return CExpr_TemplArgDepCast(di.thetype, di.qual, args);
    }

    if (!IS_TYPE_REFERENCE(di.thetype)) {
        expr = pointer_generation(expr);
    }
    return do_typecast(expr, di.thetype, di.qual);
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#if MWCCPSP
extern ENode* func_00505D30(Type* type, UInt32 qual); // a compound literal's object (CInit)

// 3.0.1 (0x512B20): the cast expression (->* and .* are dyadic operators,
// handled by CExpr_NewDyadicNode)
static ENode* pm_expression(void) {
    ENode* expr;
    ENodeList* args;
    DeclInfo di;

#if MWCC_ARM
    SInt32 state;

    CPrep_TokenStreamGetState(&state);
#endif
    if (!(tk == '(' && islookaheaddeclaration())) {
        return unary_expression();
    }
    tk = lex();

    memclrw(&di, sizeof(DeclInfo));
    CParser_GetDeclSpecs(&di, FALSE);
    scandeclarator(&di);

    if (tk != ')') {
        CError_ErrorSkip(ERR_RPAREN_EXPECTED);
    } else {
        tk = lex();
    }

    if (di.name != NULL) {
        CError_Error(ERR_ILLEGAL_TYPE_CAST);
    }

    if (tk == '{' && (!copts.ANSIstrict || copts.c9x)) {
#if MWCC_ARM // b137 0x4B3AD2: back to the '(': the compound literal is a primary expression
        CPrep_TokenStreamSetCurState(&state);
        return unary_expression();
#else
        expr = func_00505D30(di.thetype, di.qual);
        if (ENODE_IS(expr, EINDIRECT)) {
            expr->flags |= 0x800;
        }
        return expr;
#endif
    }

    expr = pm_expression();
    if (copts.cplusplus &&
        (CTemplTool_IsTemplateArgumentDependentType(di.thetype) ||
         CTemplTool_IsTemplDepExpr(expr))) {
        args = lalloc(sizeof(ENodeList));
        args->next = NULL;
        args->node = expr;
        return CExpr_TemplArgDepCast(di.thetype, di.qual, args);
    }

    if (!IS_TYPE_REFERENCE(di.thetype)) {
        expr = CExpr_RewriteConst(pointer_generation2(expr));
    }
    return do_typecast(expr, di.thetype, di.qual);
}
#else
static ENode* pm_expression(void) {
    ENode* left;
    ENode* right;
    ENode* result;
    Type* type;
    Conversion conv;
    UInt32 qual;
    short flags;

    left = cast_expression();
restart:
    switch (tk) {
        case TK_ARROW_STAR:
            left = pointer_generation(left);
            tk = lex();
            right = pointer_generation(cast_expression());

            if (CExpr_CheckOperator(TK_ARROW_STAR, left, right, &conv)) {
                CError_ASSERT(4464, left = conv.expression);
                goto restart;
            }

            if (!IS_TYPE_POINTER(left->rtype)) {
                CError_Error(ERR_POINTER_ARRAY_REQUIRED);
                return left;
            }

            left = makemonadicnode(left, EINDIRECT);
            left->rtype = TPTR_TARGET(left->rtype);
            goto common_part;
        case TK_DOT_STAR:
            left = pointer_generation(left);
            tk = lex();
            right = pointer_generation(cast_expression());
            if (!ENODE_IS(left, EINDIRECT)) {
                CError_Error(ERR_NOT_LVALUE);
                return left;
            }
common_part:
            if (!IS_TYPE_CLASS(left->rtype)) {
                CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
                return left;
            }
            if (!IS_TYPE_MEMBERPOINTER(right->rtype)) {
                CError_Error(ERR_ILLEGAL_OPERAND);
                return left;
            }
            if (left->rtype != TYPE_MEMBER_POINTER(right->rtype)->ty2) {
                if (CClass_IsBaseClass(
                        TYPE_CLASS(left->rtype),
                        TYPE_CLASS(TYPE_MEMBER_POINTER(right->rtype)->ty2),
                        NULL,
                        TRUE,
                        TRUE
                    )) {
                    left->data.monadic = CClass_ClassPointerCast(
                        left->data.monadic,
                        TYPE_CLASS(left->rtype),
                        TYPE_CLASS(TYPE_MEMBER_POINTER(right->rtype)->ty2),
                        FALSE,
                        TRUE,
                        TRUE
                    );
                    left->rtype = TYPE_MEMBER_POINTER(right->rtype)->ty2;
                } else {
                    CError_Error(ERR_ILLEGAL_TYPE);
                    return left;
                }
            }
            type = CClass_CombineClassAccessQualifiers(
                TYPE_MEMBER_POINTER(right->rtype)->ty1, ENODE_QUALS(right), left->flags, &qual
            );
            flags = qual;
            if (!IS_TYPE_FUNC(type)) {
                if (!ENODE_IS(right, EINTCONST)) {
                    if (!canadd(left->data.monadic, -1)) {
                        left->data.monadic = makediadicnode(left->data.monadic, nullnode(), EADD);
                        CInt64_SetLong(&left->data.monadic->data.diadic.right->data.intval, -1);
                        optimizecomm(left->data.monadic);
                    }
#if MWCC_OLD
                    right->rtype = TYPE(&stofsulong);
#else
                    right->rtype = TYPE(&stunsignedlong);
#endif
                    left->data.monadic = makediadicnode(left->data.monadic, right, EADD);
                    optimizecomm(left->data.monadic);
                } else {
                    right->data.intval = CInt64_Sub(right->data.intval, cint64_one);
                    if (!canadd2(left->data.monadic, right->data.intval)) {
#if MWCC_OLD
                        right->rtype = TYPE(&stofsulong);
#else
                        right->rtype = TYPE(&stunsignedlong);
#endif
                        left->data.monadic = makediadicnode(left->data.monadic, right, EADD);
                        optimizecomm(left->data.monadic);
                    }
                }

                if (IS_TYPE_BITFIELD(type)) {
                    left->data.monadic = makemonadicnode(left->data.monadic, EBITFIELD);
                    left->data.monadic->rtype = type;
                    left->rtype = TYPE_BITFIELD(type)->bitfieldtype;
                } else {
                    left->rtype = type;
                }
                left->flags = flags;
                left = checkreference(left);
                goto restart;
            } else {
                CError_ASSERT(4542, ENODE_IS(right, EINDIRECT));
#if MWCCPSP || MWCC_OLD_LATE
                result = CExpr_NewENode(EMFPOINTER);
#else
                result = lalloc(sizeof(ENode));
                result->type = EMFPOINTER;
#endif
                result->cost = 4;
#if !MWCC_OLD_LATE
                result->flags = 0;
#endif
                result->rtype = &stvoid;
                result->data.mfpointer.accessnode = left;
                result->data.mfpointer.mfpointer = right;
                return result;
            }
        default:
            return left;
    }
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -5 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3975 // b137 asserts
#endif
ENode* CExpr_New_EMUL_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EMUL, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('*', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(5828, left = conv.left);
        CError_ASSERT(5829, right = conv.right);
#else
#if OLD_IS(OLD_233)
        CError_ASSERT(4127, left = conv.left);
        CError_ASSERT(4128, right = conv.right);
#else
        CError_ASSERT(4573, left = conv.left);
        CError_ASSERT(4574, right = conv.right);
#endif
#endif
    }

    return makemultnode(left, right);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts (inlined into CExpr_ParseDyadicExpression)
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3975 // b137 asserts
#endif
ENode* CExpr_New_EDIV_Node(ENode* left, ENode* right, Boolean no_warning) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EDIV, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('/', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(5854, left = conv.left);
        CError_ASSERT(5855, right = conv.right);
#else
#if OLD_IS(OLD_233)
        CError_ASSERT(4153, left = conv.left);
        CError_ASSERT(4154, right = conv.right);
#else
        CError_ASSERT(4599, left = conv.left);
        CError_ASSERT(4600, right = conv.right);
#endif
#endif
    }

    return makedivnode(left, right, no_warning);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1241)
#endif
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3975 // b137 asserts
#endif
ENode* CExpr_New_EMODULO_Node(ENode* left, ENode* right, Boolean no_warning) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EMODULO, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('%', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(5880, left = conv.left);
        CError_ASSERT(5881, right = conv.right);
#else
#if OLD_IS(OLD_233)
        CError_ASSERT(4179, left = conv.left);
        CError_ASSERT(4180, right = conv.right);
#else
        CError_ASSERT(4625, left = conv.left);
        CError_ASSERT(4626, right = conv.right);
#endif
#endif
    }

    left = integralpromote(left);
    right = integralpromote(right);
#if MWCCPSP
    CEXPR_ARITHCONV(&left, "%", &right);
#else
    CExpr_ArithmeticConversion(&left, &right);
#endif

    if (iszero(right)) {
        if (!no_warning) {
            CError_Warning(ERR_DIVISION_BY_0);
        }
        return left;
    }

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '%', right->data.intval);
        return ARM_ARITH(left);
    }

    if (iszero(left)) {
        return ARM_ARITH(makediadicnode(right, left, ECOMMA));
    }

    if (CExpr_IsOne(right)) {
        right = nullnode();
        right->rtype = left->rtype;
        return ARM_ARITH(makediadicnode(left, right, ECOMMA));
    }

    return ARM_ARITH(makediadicnode(left, right, EMODULO));
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -5 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3975 // b137 asserts
#endif
ENode* CExpr_New_EADD_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EADD, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('+', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(5927, left = conv.left);
        CError_ASSERT(5928, right = conv.right);
#else
#if OLD_IS(OLD_233)
        CError_ASSERT(4226, left = conv.left);
        CError_ASSERT(4227, right = conv.right);
#else
        CError_ASSERT(4672, left = conv.left);
        CError_ASSERT(4673, right = conv.right);
#endif
#endif
    }

    return makeaddnode(left, right);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -5 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3975 // b137 asserts
#endif
ENode* CExpr_New_ESUB_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ESUB, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('-', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(5952, left = conv.left);
        CError_ASSERT(5953, right = conv.right);
#else
#if OLD_IS(OLD_233)
        CError_ASSERT(4251, left = conv.left);
        CError_ASSERT(4252, right = conv.right);
#else
        CError_ASSERT(4697, left = conv.left);
        CError_ASSERT(4698, right = conv.right);
#endif
#endif
    }

    return makesubnode(left, right);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#if MWCCPSP
// 3.0.1 (inlined into the shift operators)
static Boolean CExpr_IsIntOrEnumOperand(const ENode* expr) {
    return expr->rtype->type == TYPEINT || expr->rtype->type == TYPEENUM;
}
#endif
#if MWCCPSP

#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
#undef CError_B233_SHIFT
#define CError_B233_SHIFT (-446) // 2.3.3 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3975 // b137 asserts
#endif
ENode* CExpr_New_ESHL_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ESHL, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_SHL, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(5977, left = conv.left);
        CError_ASSERT(5978, right = conv.right);
#else
        CError_ASSERT(4722, left = conv.left);
        CError_ASSERT(4723, right = conv.right);
#endif
    }

#if MWCCPSP
    if (!CExpr_IsIntOrEnumOperand(left) || !CExpr_IsIntOrEnumOperand(right)) {
        CError_Error(
            ERR_ILLEGAL_OPERANDS_TYPES,
            left->rtype,
            ENODE_QUALS(left),
            "<<",
            right->rtype,
            ENODE_QUALS(right)
        );
        return nullnode();
    }
#endif
    left = integralpromote(left);
    right = integralpromote(right);

#if MWCCPSP
    if (iszero(left)) {
        // 3.0.1 keeps a shift count with side effects
        if (CInline_ExpressionHasSideEffect(right)) {
            right = makediadicnode(right, left, ECOMMA);
            right->rtype = left->rtype;
            return right;
        }
        return left;
    }
    if (iszero(right)) {
        return left;
    }
#else
    if (iszero(left) || iszero(right)) {
        return left;
    }
#endif

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, TK_SHL, right->data.intval);
        return left;
    }

#if MWCC_OLD
    left = makediadicnode(left, right, ESHL);
    left = CodeGen_CheckExpr(left);
    return left;
#else
    return CodeGen_CheckExpr(ARM_ARITH(makediadicnode(left, right, ESHL)));
#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B233_SHIFT
#define CError_B233_SHIFT 0
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#undef CError_B233_SHIFT
#define CError_B233_SHIFT (-450) // 2.3.3 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3975 // b137 asserts
#endif
ENode* CExpr_New_ESHR_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ESHR, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_SHR, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6032, left = conv.left);
        CError_ASSERT(6033, right = conv.right);
#else
        CError_ASSERT(4759, left = conv.left);
        CError_ASSERT(4760, right = conv.right);
#endif
    }

#if MWCCPSP
    if (!CExpr_IsIntOrEnumOperand(left) || !CExpr_IsIntOrEnumOperand(right)) {
        CError_Error(
            ERR_ILLEGAL_OPERANDS_TYPES,
            left->rtype,
            ENODE_QUALS(left),
            ">>",
            right->rtype,
            ENODE_QUALS(right)
        );
        return nullnode();
    }
#endif
    left = integralpromote(left);
    right = integralpromote(right);

#if MWCCPSP
    if (iszero(left)) {
        // 3.0.1 keeps a shift count with side effects
        if (CInline_ExpressionHasSideEffect(right)) {
            right = makediadicnode(right, left, ECOMMA);
            right->rtype = left->rtype;
            return right;
        }
        return left;
    }
    if (iszero(right)) {
        return left;
    }
#else
    if (iszero(left) || iszero(right)) {
        return left;
    }
#endif

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, TK_SHR, right->data.intval);
        return left;
    }

#if MWCC_OLD
    left = makediadicnode(left, right, ESHR);
    left = CodeGen_CheckExpr(left);
    return left;
#else
    return CodeGen_CheckExpr(ARM_ARITH(makediadicnode(left, right, ESHR)));
#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B233_SHIFT
#define CError_B233_SHIFT 0
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1276)
#endif
#endif
static ENode* pointercompare(ENodeType nt, ENode* left, ENode* right) {
    Type* ltype;
    Type* rtype;
    ENode* expr;

    ltype = left->rtype;
    rtype = right->rtype;
    if (IS_TYPE_POINTER_ONLY(ltype) && IS_TYPE_POINTER_ONLY(rtype)) {
        ltype = TPTR_TARGET(ltype);
        rtype = TPTR_TARGET(rtype);
        if (IS_TYPE_CLASS(ltype) && IS_TYPE_CLASS(rtype)) {
            if (ltype != rtype) {
                if (ltype == TPTR_TARGET(left->rtype)) {
                    if (CClass_IsBaseClass(
                            TYPE_CLASS(ltype), TYPE_CLASS(rtype), NULL, FALSE, TRUE
                        )) {
                        left = CExpr_SafeClassPointerCast(
                            left, TYPE_CLASS(ltype), TYPE_CLASS(rtype), FALSE, TRUE
                        );
                    } else if (CClass_IsBaseClass(
                                   TYPE_CLASS(rtype), TYPE_CLASS(ltype), NULL, FALSE, TRUE
                               )) {
                        expr = CExpr_SafeClassPointerCast(
                            right, TYPE_CLASS(rtype), TYPE_CLASS(ltype), FALSE, TRUE
                        );
                        right = expr;
                    } else {
                        CError_Error(
                            ERR_TYPE_MISMATCH,
                            left->rtype,
                            ENODE_QUALS(left),
                            right->rtype,
                            ENODE_QUALS(right)
                        );
                    }
                } else {
                    CError_Error(
                        ERR_TYPE_MISMATCH,
                        left->rtype,
                        ENODE_QUALS(left),
                        right->rtype,
                        ENODE_QUALS(right)
                    );
                }
            }
        } else if (!is_typeequal(left->rtype, right->rtype)) {
#if MWCCPSP
            {
#else
#if MWCC_OLD
            if (!COPTS_X.objective_c || !CObjC_IsCompatibleType(left->rtype, right->rtype)) {
#else
            if (!copts.objective_c || !CObjC_IsCompatibleType(left->rtype, right->rtype)) {
#endif
#endif
                CError_Error(
                    ERR_TYPE_MISMATCH,
                    left->rtype,
                    ENODE_QUALS(left),
                    right->rtype,
                    ENODE_QUALS(right)
                );
            }
        }
    } else if (nt == EEQU || nt == ENOTEQU) {
        if (IS_TYPE_INT(ltype)) {
            if (!(ENODE_IS(left, EINTCONST) && CInt64_IsZero(&left->data.intval))) {
                CError_Error(ERR_ILLEGAL_OPERAND);
            }
#if MWCCPSP
            CError_ASSERT(6144, IS_TYPE_POINTER_ONLY(rtype));
            left->rtype = TYPE(&stunsignedint);
#else
            CError_ASSERT(4854, IS_TYPE_POINTER_ONLY(rtype));
#if MWCC_OLD
            left->rtype = TYPE(&stofsulong);
#else
            left->rtype = TYPE(&stunsignedlong);
#endif
#endif
        } else if (IS_TYPE_INT(rtype)) {
            if (!(ENODE_IS(right, EINTCONST) && CInt64_IsZero(&right->data.intval))) {
                CError_Error(ERR_ILLEGAL_OPERAND);
            }
#if MWCCPSP
            CError_ASSERT(6152, IS_TYPE_POINTER_ONLY(ltype));
            right->rtype = TYPE(&stunsignedint);
#else
            CError_ASSERT(4862, IS_TYPE_POINTER_ONLY(ltype));
#if MWCC_OLD
            right->rtype = TYPE(&stofsulong);
#else
            right->rtype = TYPE(&stunsignedlong);
#endif
#endif
        } else if (!is_typeequal(ltype, rtype)) {
            CError_Error(
                ERR_TYPE_MISMATCH, left->rtype, ENODE_QUALS(left), right->rtype, ENODE_QUALS(right)
            );
        }
    } else {
        if (!is_typeequal(ltype, rtype)) {
            CError_Error(
                ERR_TYPE_MISMATCH, left->rtype, ENODE_QUALS(left), right->rtype, ENODE_QUALS(right)
            );
        }
    }

    return logicalexpression(makediadicnode(left, right, nt));
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

static ENode* unsigncheck(ENode* expr, Boolean isLess, Boolean orEqual) {
    if (is_unsigned(expr->data.diadic.left->rtype)) {
        if (ENODE_IS(expr->data.diadic.left, EINTCONST) &&
            CInt64_IsZero(&expr->data.diadic.left->data.intval)) {
            isLess = !isLess;
        } else if (!(ENODE_IS(expr->data.diadic.right, EINTCONST) &&
                     CInt64_IsZero(&expr->data.diadic.right->data.intval))) {
            return logicalexpression(expr);
        }

        if (isLess && orEqual) {
            expr->type = EEQU;
            return logicalexpression(expr);
        }
        if (!isLess && !orEqual) {
            expr->type = ENOTEQU;
            return logicalexpression(expr);
        }
        return CExpr_ConstResult(logicalexpression(expr), !isLess);
    }
    return logicalexpression(expr);
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1276)
#endif
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
ENode* CExpr_New_ELESS_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ELESS, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('<', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6226, left = conv.left);
        CError_ASSERT(6227, right = conv.right);
#else
        CError_ASSERT(4936, left = conv.left);
        CError_ASSERT(4937, right = conv.right);
#endif
    }

    if (IS_TYPE_POINTER(left->rtype) || IS_TYPE_POINTER(right->rtype)) {
        return pointercompare(ELESS, left, right);
    }

    CExpr_CompareConvert(&left, "<", &right, FALSE);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '<', right->data.intval);
        left->rtype = CParser_GetBoolType();
    } else if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        CInt64_SetLong(
            &left->data.intval,
            CMach_CalcFloatDiadicBool(left->rtype, left->data.floatval, '<', right->data.floatval)
        );
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
    } else {
        left = unsigncheck(makediadicnode(left, right, ELESS), TRUE, FALSE);
    }

    left = CodeGen_CheckExpr(left);
    return left;
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1276)
#endif
#endif
ENode* CExpr_New_ELESSEQU_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ELESSEQU, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_LESS_EQUAL, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6273, left = conv.left);
        CError_ASSERT(6274, right = conv.right);
#else
        CError_ASSERT(4983, left = conv.left);
        CError_ASSERT(4984, right = conv.right);
#endif
    }

    if (IS_TYPE_POINTER(left->rtype) || IS_TYPE_POINTER(right->rtype)) {
        return pointercompare(ELESSEQU, left, right);
    }

    CExpr_CompareConvert(&left, "<=", &right, FALSE);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, TK_LESS_EQUAL, right->data.intval);
        left->rtype = CParser_GetBoolType();
    } else if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        CInt64_SetLong(
            &left->data.intval,
            CMach_CalcFloatDiadicBool(
                left->rtype, left->data.floatval, TK_LESS_EQUAL, right->data.floatval
            )
        );
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
    } else {
        left = unsigncheck(makediadicnode(left, right, ELESSEQU), TRUE, TRUE);
    }

    left = CodeGen_CheckExpr(left);
    return left;
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1276)
#endif
#endif
ENode* CExpr_New_EGREATER_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EGREATER, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('>', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6320, left = conv.left);
        CError_ASSERT(6321, right = conv.right);
#else
        CError_ASSERT(5030, left = conv.left);
        CError_ASSERT(5031, right = conv.right);
#endif
    }

    if (IS_TYPE_POINTER(left->rtype) || IS_TYPE_POINTER(right->rtype)) {
        return pointercompare(EGREATER, left, right);
    }

    CExpr_CompareConvert(&left, ">", &right, FALSE);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '>', right->data.intval);
        left->rtype = CParser_GetBoolType();
    } else if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        CInt64_SetLong(
            &left->data.intval,
            CMach_CalcFloatDiadicBool(left->rtype, left->data.floatval, '>', right->data.floatval)
        );
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
    } else {
        left = unsigncheck(makediadicnode(left, right, EGREATER), FALSE, FALSE);
    }

    left = CodeGen_CheckExpr(left);
    return left;
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1276)
#endif
#endif
ENode* CExpr_New_EGREATEREQU_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EGREATEREQU, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_GREATER_EQUAL, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6367, left = conv.left);
        CError_ASSERT(6368, right = conv.right);
#else
        CError_ASSERT(5077, left = conv.left);
        CError_ASSERT(5078, right = conv.right);
#endif
    }

    if (IS_TYPE_POINTER(left->rtype) || IS_TYPE_POINTER(right->rtype)) {
        return pointercompare(EGREATEREQU, left, right);
    }

    CExpr_CompareConvert(&left, ">=", &right, FALSE);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval = CMach_CalcIntDiadic(
            left->rtype, left->data.intval, TK_GREATER_EQUAL, right->data.intval
        );
        left->rtype = CParser_GetBoolType();
    } else if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        CInt64_SetLong(
            &left->data.intval,
            CMach_CalcFloatDiadicBool(
                left->rtype, left->data.floatval, TK_GREATER_EQUAL, right->data.floatval
            )
        );
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
    } else {
        left = unsigncheck(makediadicnode(left, right, EGREATEREQU), FALSE, TRUE);
    }

    left = CodeGen_CheckExpr(left);
    return left;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

ENode* memberpointercompare(ENodeType nt, ENode* left, ENode* right) {
    Object* func;
    ENodeList* arg;

    if (!IS_TYPE_MEMBERPOINTER(left->rtype)) {
        if (!(IS_TYPE_INT(left->rtype) &&
              ENODE_IS(left, EINTCONST) &&
              CInt64_IsZero(&left->data.intval))) {
            CError_Error(ERR_ILLEGAL_OPERAND);
            return nullnode();
        }
    } else if (!IS_TYPE_MEMBERPOINTER(right->rtype)) {
        if (!(IS_TYPE_INT(right->rtype) &&
              ENODE_IS(right, EINTCONST) &&
              CInt64_IsZero(&right->data.intval))) {
            CError_Error(ERR_ILLEGAL_OPERAND);
            return nullnode();
        }
    } else if (!is_typeequal(left->rtype, right->rtype)) {
        left = PointerToMemberCast(
            left, TYPE_MEMBER_POINTER(left->rtype), TYPE_MEMBER_POINTER(right->rtype), TRUE
        );
    }

    if ((ENODE_IS(left, EINTCONST) || !IS_TYPE_FUNC(TYPE_MEMBER_POINTER(left->rtype)->ty1)) &&
        (ENODE_IS(right, EINTCONST) || !IS_TYPE_FUNC(TYPE_MEMBER_POINTER(right->rtype)->ty1))) {
#if MWCCPSP && !MWCC_ARM // b137: unsigned long, as the GameCube compilers
        left->rtype = TYPE(&stunsignedint);
        right->rtype = TYPE(&stunsignedint);
#else
#if MWCC_OLD
        left->rtype = TYPE(&stofsulong);
        right->rtype = TYPE(&stofsulong);
#else
        left->rtype = TYPE(&stunsignedlong);
        right->rtype = TYPE(&stunsignedlong);
#endif
#endif
        return logicalexpression(makediadicnode(left, right, nt));
    }

    arg = lalloc(sizeof(ENodeList));
    if (ENODE_IS(left, EINTCONST) || ENODE_IS(right, EINTCONST)) {
        func = rt_ptmf_test;
        if (ENODE_IS(left, EINTCONST)) {
            arg->node = getnodeaddress(right, FALSE);
        } else {
            arg->node = getnodeaddress(left, FALSE);
        }
        arg->next = NULL;
    } else {
        func = rt_ptmf_cmpr;
        arg->next = lalloc(sizeof(ENodeList));
        arg->node = getnodeaddress(left, FALSE);
        arg->next->node = getnodeaddress(right, FALSE);
        arg->next->next = NULL;
    }

#if MWCCPSP || MWCC_OLD_LATE
    left = CExpr_NewENode(EFUNCCALL);
#else
    left = lalloc(sizeof(ENode));
    left->type = EFUNCCALL;
#endif
#if MWCC_OLD
    left->rtype = TYPE(&stofsulong);
#elif MWCCPSP
    left->rtype = TYPE(&stunsignedint);
#else
    left->rtype = TYPE(&stsignedlong);
#endif
    left->cost = 4;
    left->data.funccall.funcref = create_objectrefnode(func);
    left->data.funccall.args = arg;
    left->data.funccall.functype = TYPE_FUNC(func->type);
#if MWCC_ARM
    ENode_SetQuals(left, TYPE_FUNC(func->type)->qual);
#else
    left->flags = TYPE_FUNC(func->type)->qual & ENODE_FLAG_QUALS;
#endif

    if (nt == EEQU) {
        left = makemonadicnode(left, ELOGNOT);
    }

    return left;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1275)
#endif
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
ENode* CExpr_New_EEQU_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EEQU, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_LOGICAL_EQ, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6497, left = conv.left);
        CError_ASSERT(6498, right = conv.right);
#else
        CError_ASSERT(5208, left = conv.left);
        CError_ASSERT(5209, right = conv.right);
#endif
    }

    if (IS_TYPE_POINTER(left->rtype) || IS_TYPE_POINTER(right->rtype)) {
        return pointercompare(EEQU, left, right);
    }
#if MWCCPSP
    // 3.0.1: overload sets and members become pointers to members first
    if (ENODE_IS(left, EOBJACCESS)) {
        left = getpointertomemberfunc301(left, NULL, FALSE, TRUE, FALSE);
    }
    if (ENODE_IS(right, EOBJACCESS)) {
        right = getpointertomemberfunc301(right, NULL, FALSE, TRUE, FALSE);
    }
#endif
    if (IS_TYPE_MEMBERPOINTER(left->rtype) || IS_TYPE_MEMBERPOINTER(right->rtype)) {
        return memberpointercompare(EEQU, left, right);
    }

    CExpr_CompareConvert(&left, "==", &right, TRUE);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, TK_LOGICAL_EQ, right->data.intval);
        left->rtype = CParser_GetBoolType();
    } else if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        left->type = EINTCONST;
        CInt64_SetLong(
            &left->data.intval,
            CMach_CalcFloatDiadicBool(
                left->rtype, left->data.floatval, TK_LOGICAL_EQ, right->data.floatval
            )
        );
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
    } else {
        left = makediadicnode(left, right, EEQU);
        optimizecomm(left);
    }

    left = CodeGen_CheckExpr(left);
    return logicalexpression(left);
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1275)
#endif
#endif
ENode* CExpr_New_ENOTEQU_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ENOTEQU, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_LOGICAL_NE, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6557, left = conv.left);
        CError_ASSERT(6558, right = conv.right);
#else
        CError_ASSERT(5268, left = conv.left);
        CError_ASSERT(5269, right = conv.right);
#endif
    }

    if (IS_TYPE_POINTER(left->rtype) || IS_TYPE_POINTER(right->rtype)) {
        return pointercompare(ENOTEQU, left, right);
    }
#if MWCCPSP
    // 3.0.1: overload sets and members become pointers to members first
    if (ENODE_IS(left, EOBJACCESS)) {
        left = getpointertomemberfunc301(left, NULL, FALSE, TRUE, FALSE);
    }
    if (ENODE_IS(right, EOBJACCESS)) {
        right = getpointertomemberfunc301(right, NULL, FALSE, TRUE, FALSE);
    }
#endif
    if (IS_TYPE_MEMBERPOINTER(left->rtype) || IS_TYPE_MEMBERPOINTER(right->rtype)) {
        return memberpointercompare(ENOTEQU, left, right);
    }

    CExpr_CompareConvert(&left, "!=", &right, TRUE);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, TK_LOGICAL_NE, right->data.intval);
        left->rtype = CParser_GetBoolType();
    } else if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        CInt64_SetLong(
            &left->data.intval,
            CMach_CalcFloatDiadicBool(
                left->rtype, left->data.floatval, TK_LOGICAL_NE, right->data.floatval
            )
        );
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
    } else {
        left = makediadicnode(left, right, ENOTEQU);
        optimizecomm(left);
    }

    left = CodeGen_CheckExpr(left);
    return logicalexpression(left);
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
// 3.0.1: GCC's <? (minimum, #pragma gcc_extensions)
ENode* CExpr_New_EMIN_Node(ENode* left, ENode* right) {
    Conversion conv;
    CInt64 result;

    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
        return CTempl_MakeTemplDepExpr(left, EMIN, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_LESS_QUESTION, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
        CError_ASSERT(6618, left = conv.left);
        CError_ASSERT(6619, right = conv.right);
    }

    CEXPR_ARITHCONV(&left, "<?", &right);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        result = CMach_CalcIntDiadic(left->rtype, left->data.intval, '<', right->data.intval);
        if (CInt64_IsOne(&result)) {
            return ARM_ARITH(left);
        }
        return ARM_ARITH(right);
    }
    if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        if (CMach_CalcFloatDiadicBool(
                left->rtype, left->data.floatval, '<', right->data.floatval
            )) {
            return ARM_ARITH(left);
        }
        return ARM_ARITH(right);
    }

    left = ARM_ARITH_BIN(makediadicnode(left, right, EMIN));
    left = CodeGen_CheckExpr(left);
    return left;
}

// 3.0.1: GCC's >? (maximum, #pragma gcc_extensions)
ENode* CExpr_New_EMAX_Node(ENode* left, ENode* right) {
    Conversion conv;
    CInt64 result;

    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
        return CTempl_MakeTemplDepExpr(left, EMAX, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_GREATER_QUESTION, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
        CError_ASSERT(6661, left = conv.left);
        CError_ASSERT(6662, right = conv.right);
    }

    CEXPR_ARITHCONV(&left, ">?", &right);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        result = CMach_CalcIntDiadic(left->rtype, left->data.intval, '>', right->data.intval);
        if (CInt64_IsOne(&result)) {
            return ARM_ARITH(left);
        }
        return ARM_ARITH(right);
    }
    if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        if (CMach_CalcFloatDiadicBool(
                left->rtype, left->data.floatval, '>', right->data.floatval
            )) {
            return ARM_ARITH(left);
        }
        return ARM_ARITH(right);
    }

    left = ARM_ARITH_BIN(makediadicnode(left, right, EMAX));
    left = CodeGen_CheckExpr(left);
    return left;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1361)
#endif

#if MWCC_OLD_LATE
static ENode* CExpr_New_EMINMAX_Node(
    ENode* left, ENode* right, ENodeType nt, short token, char* opname
) {
    Conversion conv;
    CInt64 result;

    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
        return CTempl_MakeTemplDepExpr(left, nt, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(token, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
        CError_ASSERT(6618, left = conv.left);
        CError_ASSERT(6619, right = conv.right);
    }

    CExpr_ArithmeticConversion(&left, &right);
    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        result = CMach_CalcIntDiadic(
            left->rtype, left->data.intval, nt == EMIN ? '<' : '>', right->data.intval
        );
        return CInt64_IsOne(&result) ? left : right;
    }
    if (ENODE_IS(left, EFLOATCONST) && ENODE_IS(right, EFLOATCONST)) {
        if (CMach_CalcFloatDiadicBool(
                left->rtype, left->data.floatval, nt == EMIN ? '<' : '>', right->data.floatval
            )) {
            return left;
        }
        return right;
    }

    left = makediadicnode(left, right, nt);
    left = CodeGen_CheckExpr(left);
    return left;
}

#endif
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
#undef CError_B233_SHIFT
#define CError_B233_SHIFT (-496) // 2.3.3 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4161 // b137 asserts
#endif
ENode* CExpr_New_EAND_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EAND, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('&', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6703, left = conv.left);
        CError_ASSERT(6704, right = conv.right);
#else
        CError_ASSERT(5328, left = conv.left);
        CError_ASSERT(5329, right = conv.right);
#endif
    }

#if MWCCPSP
    // 3.0.1 accepts only integral operands
    if (!IS_TYPE_INT_OR_ENUM(left->rtype) || !IS_TYPE_INT_OR_ENUM(right->rtype)) {
        CError_Error(
            ERR_ILLEGAL_OPERANDS_TYPES,
            left->rtype,
            ENODE_QUALS(left),
            "&",
            right->rtype,
            ENODE_QUALS(right)
        );
        return nullnode();
    }
#endif
    left = integralpromote(left);
    right = integralpromote(right);
#if MWCCPSP
    CEXPR_ARITHCONV(&left, "&", &right);
#else
    CExpr_ArithmeticConversion(&left, &right);
#endif

#if MWCCPSP
    // 3.0.1 keeps an operand with side effects
    if ((iszero(left) && !CInline_ExpressionHasSideEffect(right)) || CExpr_AllBitsSet(right)) {
        return ARM_ARITH(left);
    }
    if ((iszero(right) && !CInline_ExpressionHasSideEffect(left)) || CExpr_AllBitsSet(left)) {
        return ARM_ARITH(right);
    }
#else
    if (iszero(left) || CExpr_AllBitsSet(right)) {
        return left;
    }
    if (iszero(right) || CExpr_AllBitsSet(left)) {
        return right;
    }
#endif

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '&', right->data.intval);
        return ARM_ARITH(left);
    }

    left = ARM_ARITH(makediadicnode(left, right, EAND));
    left = CodeGen_CheckExpr(left);
    optimizecomm(left);
    return left;
#if MWCCPSP

#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B233_SHIFT
#define CError_B233_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1366)
#endif
#endif
#undef CError_B233_SHIFT
#define CError_B233_SHIFT (-499) // 2.3.3 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4161 // b137 asserts
#endif
ENode* CExpr_New_EXOR_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EXOR, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('^', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6747, left = conv.left);
        CError_ASSERT(6748, right = conv.right);
#else
        CError_ASSERT(5367, left = conv.left);
        CError_ASSERT(5368, right = conv.right);
#endif
    }

#if MWCCPSP
    // 3.0.1 accepts only integral operands
    if (!IS_TYPE_INT_OR_ENUM(left->rtype) || !IS_TYPE_INT_OR_ENUM(right->rtype)) {
        CError_Error(
            ERR_ILLEGAL_OPERANDS_TYPES,
            left->rtype,
            ENODE_QUALS(left),
            "^",
            right->rtype,
            ENODE_QUALS(right)
        );
        return nullnode();
    }
#endif
#if MWCCPSP

#endif
    left = integralpromote(left);
    right = integralpromote(right);
#if MWCCPSP
    CEXPR_ARITHCONV(&left, "^", &right);
#else
    CExpr_ArithmeticConversion(&left, &right);
#endif

    if (iszero(right)) {
        return ARM_ARITH(left);
    }
    if (iszero(left)) {
        return ARM_ARITH(right);
    }

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '^', right->data.intval);
        return ARM_ARITH(left);
    }

    left = ARM_ARITH(makediadicnode(left, right, EXOR));
    left = CodeGen_CheckExpr(left);
    optimizecomm(left);
    return left;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B233_SHIFT
#define CError_B233_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1371)
#endif
#endif
#undef CError_B233_SHIFT
#define CError_B233_SHIFT (-502) // 2.3.3 asserts
ENode* CExpr_New_EOR_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, EOR, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator('|', left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6791, left = conv.left);
        CError_ASSERT(6792, right = conv.right);
#else
        CError_ASSERT(5406, left = conv.left);
        CError_ASSERT(5407, right = conv.right);
#endif
    }

#if MWCCPSP
    // 3.0.1 accepts only integral operands
    if (IS_TYPE_INT_OR_ENUM(left->rtype) && IS_TYPE_INT_OR_ENUM(right->rtype)) {
        left = integralpromote(left);
        right = integralpromote(right);
        CEXPR_ARITHCONV(&left, "|", &right);

        if (iszero(right) || CExpr_AllBitsSet(left)) {
            return left;
        }
        if (iszero(left) || CExpr_AllBitsSet(right)) {
            return right;
        }

        if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
            left->data.intval =
                CMach_CalcIntDiadic(left->rtype, left->data.intval, '|', right->data.intval);
            return ARM_ARITH(left);
        }

        left = ARM_ARITH(makediadicnode(left, right, EOR));
        left = CodeGen_CheckExpr(left);
        optimizecomm(left);
        return left;
    }
    CError_Error(
        ERR_ILLEGAL_OPERANDS_TYPES,
        left->rtype,
        ENODE_QUALS(left),
        "|",
        right->rtype,
        ENODE_QUALS(right)
    );
    return nullnode();
#else
    left = integralpromote(left);
    right = integralpromote(right);
    CExpr_ArithmeticConversion(&left, &right);

    if (iszero(right) || CExpr_AllBitsSet(left)) {
        return left;
    }
    if (iszero(left) || CExpr_AllBitsSet(right)) {
        return right;
    }

    if (ENODE_IS(left, EINTCONST) && ENODE_IS(right, EINTCONST)) {
        left->data.intval =
            CMach_CalcIntDiadic(left->rtype, left->data.intval, '|', right->data.intval);
        return ARM_ARITH(left);
    }

    left = ARM_ARITH(makediadicnode(left, right, EOR));
    left = CodeGen_CheckExpr(left);
    optimizecomm(left);
    return left;
#endif
}
#undef CError_B233_SHIFT
#define CError_B233_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4161 // b137 asserts
#endif
ENode* CExpr_New_ELAND_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ELAND, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_LOGICAL_AND, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6835, left = conv.left);
        CError_ASSERT(6836, right = conv.right);
#else
        CError_ASSERT(5445, left = conv.left);
        CError_ASSERT(5446, right = conv.right);
#endif
    }

    switch (left->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
        case TYPEARRAY:
            break;
        case TYPEENUM:
        case TYPEMEMBERPOINTER:
            left = CExpr_ConvertToCondition(left);
            break;
        default:
#if MWCCPSP
illegal:
            CError_Error(
                ERR_ILLEGAL_OPERANDS_TYPES,
                left->rtype,
                ENODE_QUALS(left),
                "&&",
                right->rtype,
                ENODE_QUALS(right)
            );
            return nullnode();
#else
            CError_Error(ERR_ILLEGAL_OPERAND);
            left = nullnode();
#endif
    }
    switch (right->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
        case TYPEARRAY:
            break;
        case TYPEENUM:
        case TYPEMEMBERPOINTER:
            right = CExpr_ConvertToCondition(right);
            break;
        default:
#if MWCCPSP
            goto illegal;
#else
            CError_Error(ERR_ILLEGAL_OPERAND);
            right = nullnode();
#endif
    }

    if (iszero(left)) {
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
        CInt64_SetLong(&left->data.intval, 0);
        return left;
    }

    if (isnotzero(left)) {
        if (iszero(right)) {
            left->type = EINTCONST;
            left->rtype = CParser_GetBoolType();
            CInt64_SetLong(&left->data.intval, 0);
            return left;
        } else if (isnotzero(right)) {
            left->type = EINTCONST;
            left->rtype = CParser_GetBoolType();
            CInt64_SetLong(&left->data.intval, 1);
            return left;
        } else {
            left = makemonadicnode(right, ELOGNOT);
            left->rtype = CParser_GetBoolType();
            return makemonadicnode(left, ELOGNOT);
        }
    } else {
        if (isnotzero(right)) {
            left = makemonadicnode(left, ELOGNOT);
            left->rtype = CParser_GetBoolType();
            return makemonadicnode(left, ELOGNOT);
        } else if (iszero(right)) {
            right->type = EINTCONST;
            right->rtype = CParser_GetBoolType();
            CInt64_SetLong(&right->data.intval, 0);
            return makecommaexpression(left, right);
        } else {
            left = makediadicnode(left, right, ELAND);
            left->rtype = CParser_GetBoolType();
#if MWCC_OLD
            left = CodeGen_CheckExpr(left);
            return left;
#else
            return CodeGen_CheckExpr(left);
#endif
        }
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4196 // b137 asserts
#endif
ENode* CExpr_New_ELOR_Node(ENode* left, ENode* right) {
    Conversion conv;

#if MWCCPSP
    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
#else
    if (IS_TYPE_TEMPLDEPEXPR(left->rtype) || IS_TYPE_TEMPLDEPEXPR(right->rtype)) {
#endif
        return CTempl_MakeTemplDepExpr(left, ELOR, right);
    }

    left = pointer_generation(left);
    right = pointer_generation(right);
    if (copts.cplusplus && CExpr_CheckOperator(TK_LOGICAL_OR, left, right, &conv)) {
        if (conv.expression) {
            return conv.expression;
        }
#if MWCCPSP
        CError_ASSERT(6938, left = conv.left);
        CError_ASSERT(6939, right = conv.right);
#else
        CError_ASSERT(5550, left = conv.left);
        CError_ASSERT(5551, right = conv.right);
#endif
    }

    switch (left->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
        case TYPEARRAY:
            break;
        case TYPEENUM:
        case TYPEMEMBERPOINTER:
            left = CExpr_ConvertToCondition(left);
            break;
        default:
#if MWCCPSP
illegal:
            CError_Error(
                ERR_ILLEGAL_OPERANDS_TYPES,
                left->rtype,
                ENODE_QUALS(left),
                "||",
                right->rtype,
                ENODE_QUALS(right)
            );
            return nullnode();
#else
            CError_Error(ERR_ILLEGAL_OPERAND);
            left = nullnode();
#endif
    }
    switch (right->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
        case TYPEARRAY:
            break;
        case TYPEENUM:
        case TYPEMEMBERPOINTER:
            right = CExpr_ConvertToCondition(right);
            break;
        default:
#if MWCCPSP
            goto illegal;
#else
            CError_Error(ERR_ILLEGAL_OPERAND);
            right = nullnode();
#endif
    }

    if (isnotzero(left)) {
        left->type = EINTCONST;
        left->rtype = CParser_GetBoolType();
        CInt64_SetLong(&left->data.intval, 1);
        return left;
    }

    if (iszero(left)) {
        if (iszero(right)) {
            left->type = EINTCONST;
            left->rtype = CParser_GetBoolType();
            CInt64_SetLong(&left->data.intval, 0);
            return left;
        } else if (isnotzero(right)) {
            left->type = EINTCONST;
            left->rtype = CParser_GetBoolType();
            CInt64_SetLong(&left->data.intval, 1);
            return left;
        } else {
            left = makemonadicnode(right, ELOGNOT);
            left->rtype = CParser_GetBoolType();
            return makemonadicnode(left, ELOGNOT);
        }
    } else {
        if (isnotzero(right)) {
            right->type = EINTCONST;
            right->rtype = CParser_GetBoolType();
            CInt64_SetLong(&right->data.intval, 1);
        } else if (iszero(right)) {
            left = makemonadicnode(left, ELOGNOT);
            left->rtype = CParser_GetBoolType();
            return makemonadicnode(left, ELOGNOT);
        }
        left = makediadicnode(left, right, ELOR);
        left->rtype = CParser_GetBoolType();
#if MWCC_OLD
        left = CodeGen_CheckExpr(left);
        return left;
#else
        return CodeGen_CheckExpr(left);
#endif
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1372)
#endif
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
// 0x5127B0: left->*right and left.*right
ENode* func_005127B0(ENode* left, ENode* right, Boolean isPointer) {
    Conversion conv;
    TypeMemberPointer* mp;
    Type* type;
    UInt32 qual;
    CInt64 v;
    ENode* result;

    if (CTemplTool_IsTemplDepExpr(left) || CTemplTool_IsTemplDepExpr(right)) {
        return CTempl_MakeTemplDepExpr(left, isPointer ? EPOINTERSTAR : EDOTSTAR, right);
    }
    left = CExpr_RewriteConst(pointer_generation2(left));
    right = CExpr_RewriteConst(pointer_generation2(right));
    if (isPointer) {
        if (CExpr_CheckOperator(TK_ARROW_STAR, left, right, &conv)) {
            CError_ASSERT(5726, conv.expression);
            return conv.expression;
        }
        if (!IS_TYPE_POINTER(left->rtype)) {
            CError_Error(ERR_POINTER_ARRAY_REQUIRED);
            return left;
        }
        type = left->rtype;
        left = makemonadicnode(left, EINDIRECT);
        left->rtype = TPTR_TARGET(type);
    }
    if (!IS_TYPE_CLASS(left->rtype)) {
        CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
        return left;
    }
    if (ENODE_IS(right, EOBJACCESS) && right->data.objaccess.nonstatic) {
        right = getpointertomemberfunc301(right, NULL, FALSE, TRUE, FALSE);
    }
    if (!IS_TYPE_MEMBERPOINTER(right->rtype)) {
        CError_Error(ERR_ILLEGAL_OPERAND);
        return left;
    }
    mp = TYPE_MEMBER_POINTER(right->rtype);
    if (left->rtype != mp->ty2) {
        if (!CClass_IsBaseClass(TYPE_CLASS(left->rtype), TYPE_CLASS(mp->ty2), NULL, TRUE, TRUE)) {
            CError_Error(ERR_ILLEGAL_TYPE);
            return left;
        }
        left->data.monadic = CClass_ClassPointerCast(
            left->data.monadic,
            TYPE_CLASS(left->rtype),
            TYPE_CLASS(TYPE_MEMBER_POINTER(right->rtype)->ty2),
            FALSE,
            TRUE,
            TRUE
        );
        left->rtype = TYPE_MEMBER_POINTER(right->rtype)->ty2;
    }
    type = CClass_CombineClassAccessQualifiers(
        TYPE_MEMBER_POINTER(right->rtype)->ty1, ENODE_QUALS(right), left->flags, &qual
    );
    if (IS_TYPE_FUNC(type)) {
        CError_ASSERT(5799, ENODE_IS(right, EINDIRECT));
        result = CExpr_NewENode(EMFPOINTER);
        result->cost = 4;
        result->rtype = TYPE(&stvoid);
        result->data.mfpointer.accessnode = left;
        result->data.mfpointer.mfpointer = right;
        return result;
    }
    if (!ENODE_IS(right, EINTCONST)) {
        CInt64_SetLong(&v, -1);
        if (!canadd2(left->data.monadic, v)) {
            left->data.monadic = makediadicnode(left->data.monadic, nullnode(), EADD);
            CInt64_SetLong(&left->data.monadic->data.diadic.right->data.intval, -1);
            optimizecomm(left->data.monadic);
        }
        right->rtype = TYPE(&stunsignedint);
        left->data.monadic = makediadicnode(left->data.monadic, right, EADD);
        optimizecomm(left->data.monadic);
    } else {
        right->data.intval = CInt64_Sub(right->data.intval, cint64_one);
        if (!canadd2(left->data.monadic, right->data.intval)) {
            right->rtype = TYPE(&stunsignedint);
            left->data.monadic = makediadicnode(left->data.monadic, right, EADD);
            optimizecomm(left->data.monadic);
        }
    }
    if (IS_TYPE_BITFIELD(type)) {
        left->data.monadic = makemonadicnode(left->data.monadic, EBITFIELD);
        left->data.monadic->rtype = type;
        left->rtype = TYPE_BITFIELD(type)->bitfieldtype;
    } else {
        left->rtype = type;
    }
    left->flags = qual;
    if (IS_TYPE_REFERENCE(left->rtype)) {
        type = left->rtype;
        left = makemonadicnode(left, EINDIRECT);
        left->rtype = TPTR_TARGET(type);
    }
    return left;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4203 // b137 asserts
#endif
ENode* CExpr_NewDyadicNode(ENode* left, ENodeType nt, ENode* right) {
    switch (nt) {
        default:
#if MWCCPSP
            CError_FATAL(7035);
        case EPOINTERSTAR:
            return func_005127B0(left, right, TRUE);
        case EDOTSTAR:
            return func_005127B0(left, right, FALSE);
#else
#if OLD_IS(OLD_233)
            CError_FATAL(5126);
#else
            CError_FATAL(5649);
#endif
#endif
        case EADD:
            return CExpr_New_EADD_Node(left, right);
        case ESUB:
            return CExpr_New_ESUB_Node(left, right);
        case EMUL:
            return CExpr_New_EMUL_Node(left, right);
        case EDIV:
            return CExpr_New_EDIV_Node(left, right, TRUE);
        case EMODULO:
            return CExpr_New_EMODULO_Node(left, right, TRUE);
        case EAND:
            return CExpr_New_EAND_Node(left, right);
#if MWCC_OLD_LATE
        case EMIN:
            return CExpr_New_EMINMAX_Node(left, right, EMIN, TK_LESS_QUESTION, "<?");
        case EMAX:
            return CExpr_New_EMINMAX_Node(left, right, EMAX, TK_GREATER_QUESTION, ">?");
#endif
        case EXOR:
            return CExpr_New_EXOR_Node(left, right);
        case EOR:
            return CExpr_New_EOR_Node(left, right);
        case ESHL:
            return CExpr_New_ESHL_Node(left, right);
        case ESHR:
            return CExpr_New_ESHR_Node(left, right);
        case ELESS:
            return CExpr_New_ELESS_Node(left, right);
        case EGREATER:
            return CExpr_New_EGREATER_Node(left, right);
        case ELESSEQU:
            return CExpr_New_ELESSEQU_Node(left, right);
        case EGREATEREQU:
            return CExpr_New_EGREATEREQU_Node(left, right);
        case EEQU:
            return CExpr_New_EEQU_Node(left, right);
        case ENOTEQU:
            return CExpr_New_ENOTEQU_Node(left, right);
#if MWCCPSP
        case EMIN:
            return CExpr_New_EMIN_Node(left, right);
        case EMAX:
            return CExpr_New_EMAX_Node(left, right);
#endif
        case ELAND:
            return CExpr_New_ELAND_Node(left, right);
        case ELOR:
            return CExpr_New_ELOR_Node(left, right);
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

typedef struct DyadicInfo {
    ENodeType t;
    UInt8 prec;
} DyadicInfo;

#if MWCCPSP || MWCC_OLD_LATE
// 3.0.1: .* and ->* are dyadic here, and GCC's <? and >? come below ==
static Boolean CExpr_GetDyadicInfo(short token, DyadicInfo* info) {
    switch (token) {
        case TK_ARROW_STAR:
            info->t = EPOINTERSTAR;
            info->prec = 21;
            return TRUE;
        case TK_DOT_STAR:
            info->t = EDOTSTAR;
            info->prec = 21;
            return TRUE;
        case '*':
            info->t = EMUL;
            info->prec = 20;
            return TRUE;
        case '/':
            info->t = EDIV;
            info->prec = 20;
            return TRUE;
        case '%':
            info->t = EMODULO;
            info->prec = 20;
            return TRUE;
        case '+':
            info->t = EADD;
            info->prec = 19;
            return TRUE;
        case '-':
            info->t = ESUB;
            info->prec = 19;
            return TRUE;
        case TK_SHL:
            info->t = ESHL;
            info->prec = 18;
            return TRUE;
        case TK_SHR:
            info->t = ESHR;
            info->prec = 18;
            return TRUE;
        case '<':
            info->t = ELESS;
            info->prec = 17;
            return TRUE;
        case TK_LESS_EQUAL:
            info->t = ELESSEQU;
            info->prec = 17;
            return TRUE;
        case '>':
            if (disallowgreaterthan) {
                return FALSE;
            }
            info->t = EGREATER;
            info->prec = 17;
            return TRUE;
        case TK_GREATER_EQUAL:
            info->t = EGREATEREQU;
            info->prec = 17;
            return TRUE;
        case TK_LOGICAL_EQ:
            info->t = EEQU;
            info->prec = 16;
            return TRUE;
        case TK_LOGICAL_NE:
            info->t = ENOTEQU;
            info->prec = 16;
            return TRUE;
        case TK_LESS_QUESTION:
            info->t = EMIN;
            info->prec = 15;
            return TRUE;
        case TK_GREATER_QUESTION:
            info->t = EMAX;
            info->prec = 15;
            return TRUE;
        case '&':
            info->t = EAND;
            info->prec = 14;
            return TRUE;
        case '^':
            info->t = EXOR;
            info->prec = 13;
            return TRUE;
        case '|':
            info->t = EOR;
            info->prec = 12;
            return TRUE;
        case TK_LOGICAL_AND:
            info->t = ELAND;
            info->prec = 11;
            return TRUE;
        case TK_LOGICAL_OR:
            info->t = ELOR;
            info->prec = 10;
            return TRUE;
        default:
            return FALSE;
    }
}
#else
static Boolean CExpr_GetDyadicInfo(short token, DyadicInfo* info) {
    switch (token) {
        case '*':
            info->t = EMUL;
            info->prec = 20;
            return TRUE;
        case '/':
            info->t = EDIV;
            info->prec = 20;
            return TRUE;
        case '%':
            info->t = EMODULO;
            info->prec = 20;
            return TRUE;
        case '+':
            info->t = EADD;
            info->prec = 19;
            return TRUE;
        case '-':
            info->t = ESUB;
            info->prec = 19;
            return TRUE;
        case TK_SHL:
            info->t = ESHL;
            info->prec = 18;
            return TRUE;
        case TK_SHR:
            info->t = ESHR;
            info->prec = 18;
            return TRUE;
        case '<':
            info->t = ELESS;
            info->prec = 17;
            return TRUE;
        case TK_LESS_EQUAL:
            info->t = ELESSEQU;
            info->prec = 17;
            return TRUE;
        case '>':
            if (disallowgreaterthan) {
                return FALSE;
            }
            info->t = EGREATER;
            info->prec = 17;
            return TRUE;
        case TK_GREATER_EQUAL:
            info->t = EGREATEREQU;
            info->prec = 17;
            return TRUE;
        case TK_LOGICAL_EQ:
            info->t = EEQU;
            info->prec = 16;
            return TRUE;
        case TK_LOGICAL_NE:
            info->t = ENOTEQU;
            info->prec = 16;
            return TRUE;
#if MWCC_OLD
#if MWCC_OLD_LATE
        // <? and >? bind between == and & (3.0.1); the rest one lower
        case TK_LESS_QUESTION:
            info->t = EMIN;
            info->prec = 15;
            return TRUE;
        case TK_GREATER_QUESTION:
            info->t = EMAX;
            info->prec = 15;
            return TRUE;
#define MINMAX_PREC_SHIFT 1
#else
#define MINMAX_PREC_SHIFT 0
#endif
#endif
        case '&':
            info->t = EAND;
#if MWCC_OLD
            info->prec = 15 - MINMAX_PREC_SHIFT;
#else
            info->prec = 15;
#endif
            return TRUE;
        case '^':
            info->t = EXOR;
#if MWCC_OLD
            info->prec = 14 - MINMAX_PREC_SHIFT;
#else
            info->prec = 14;
#endif
            return TRUE;
        case '|':
            info->t = EOR;
#if MWCC_OLD
            info->prec = 13 - MINMAX_PREC_SHIFT;
#else
            info->prec = 13;
#endif
            return TRUE;
        case TK_LOGICAL_AND:
            info->t = ELAND;
#if MWCC_OLD
            info->prec = 12 - MINMAX_PREC_SHIFT;
#else
            info->prec = 12;
#endif
            return TRUE;
        case TK_LOGICAL_OR:
            info->t = ELOR;
#if MWCC_OLD
            info->prec = 11 - MINMAX_PREC_SHIFT;
#else
            info->prec = 11;
#endif
            return TRUE;
        default:
            return FALSE;
    }
}
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
static ENode* CExpr_ParseDyadicExpression(ENode* left, UInt8 prec, Boolean no_warning) {
    ENode* right;
    Boolean is_eland_or_elor;
    Boolean save_dgt;
    Boolean cont;
    DyadicInfo left_info;
    DyadicInfo right_info;

    save_dgt = disallowgreaterthan;
    if (!left) {
        disallowgreaterthan = FALSE;
        left = pm_expression();
        disallowgreaterthan = save_dgt;
    }

    do {
        if (!CExpr_GetDyadicInfo(tk, &left_info)) {
            return left;
        }

        switch (left_info.t) {
            case ELAND:
                CExpr_CheckUnwantedAssignment(left);
                if (iszero(left)) {
                    no_warning = TRUE;
                }
                is_eland_or_elor = TRUE;
                break;
            case ELOR:
                CExpr_CheckUnwantedAssignment(left);
                if (isnotzero(left)) {
                    no_warning = TRUE;
                }
                is_eland_or_elor = TRUE;
                break;
            default:
                is_eland_or_elor = FALSE;
        }

        tk = lex();
        disallowgreaterthan = FALSE;
        right = pm_expression();
        disallowgreaterthan = save_dgt;
inner_loop:
        if (CExpr_GetDyadicInfo(tk, &right_info)) {
            if (left_info.prec >= right_info.prec) {
                cont = (right_info.prec <= prec);
            } else {
                right = CExpr_ParseDyadicExpression(right, left_info.prec, no_warning);
                goto inner_loop;
            }
        } else {
            cont = TRUE;
        }

        if (is_eland_or_elor) {
            CExpr_CheckUnwantedAssignment(right);
        }

        switch (left_info.t) {
            case EDIV:
                left = CExpr_New_EDIV_Node(left, right, no_warning);
                break;
            case EMODULO:
                left = CExpr_New_EMODULO_Node(left, right, no_warning);
                break;
            default:
                left = CExpr_NewDyadicNode(left, left_info.t, right);
        }
    } while (!cont);

    return left;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

static Boolean CExpr_IsBlockMoveType(Type* type) {
    switch (type->type) {
        case TYPESTRUCT:
        case TYPECLASS:
            return TRUE;
        case TYPEMEMBERPOINTER:
            if (type->size != 4) {
                return TRUE;
            }
            return FALSE;
        default:
            return FALSE;
    }
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#if MWCCPSP
extern Boolean func_00501850(Type* type, Type* exprtype); // 3.0.1: class conversion is possible
extern ENode* func_005390C0(ENode* expr, Type* type, UInt32 qual, Boolean a, Boolean b, Boolean c);

// 3.0.1: convert a class operand of ?: to the other operand's class type
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4398 // b137 asserts
#endif
inline ENode* CExpr_CondClassConvert(ENode* expr, Type* type, UInt32 qual) {
    CError_ASSERT(7298, IS_TYPE_CLASS(expr->rtype));
    if (CParser_IsSameOrMoreCVQualified(qual, ENODE_QUALS(expr))) {
        if (expr->rtype == type) {
            expr->flags = ENODE_QUALS(expr) | qual;
            return expr;
        }
        if (func_00501850(type, expr->rtype)) {
            return func_005390C0(expr, type, qual, TRUE, FALSE, TRUE);
        }
    }
    return NULL;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
ENode* CExpr_New_ECOND_Node(ENode* cond, ENode* expr1, ENode* expr2) {
    ENode* result;
    ENode* conv1;
    ENodeList* args;
    short cost;
    Conversion conv;

    cond = CExpr_ConvertToCondition(pointer_generation(cond));
    if (ENODE_IS(expr1, EOBJACCESS)) {
        expr1 = getpointertomemberfunc301(expr1, NULL, FALSE, TRUE, FALSE);
    }
    if (ENODE_IS(expr2, EOBJACCESS)) {
        expr2 = getpointertomemberfunc301(expr2, NULL, FALSE, TRUE, FALSE);
    }
    expr1 = pointer_generation(expr1);
    expr2 = pointer_generation(expr2);

    if (!IS_TYPE_INT_OR_FLOAT(cond->rtype) && !IS_TYPE_POINTER_ONLY(cond->rtype)) {
        CError_Error(ERR_ILLEGAL_OPERAND);
        return nullnode();
    }

    cost = cond->cost + 1;
    if (expr1->cost > expr2->cost) {
        cost += expr1->cost;
    } else {
        cost += expr2->cost;
    }
    if (expr2->cost > cost) {
        cost = expr2->cost;
    }
    if (cost > 200) {
        cost = 200;
    }

    result = CExpr_NewENode(ECOND);
    result->cost = cost;
    result->rtype = expr1->rtype;
    result->flags = expr1->flags | expr2->flags;
    result->data.cond.cond = cond;
    if (ENODE_IS(expr1, EFUNCCALL) &&
        expr1->rtype == &stvoid &&
        (expr1->flags & ENODE_FLAG_VOLATILE) != 0) {
        result->rtype = expr2->rtype;
        result->flags = expr2->flags;
        result->data.cond.expr1 = expr1;
        result->data.cond.expr2 = expr2;
        return result;
    }
    if (ENODE_IS(expr2, EFUNCCALL) &&
        expr2->rtype == &stvoid &&
        (expr2->flags & ENODE_FLAG_VOLATILE) != 0) {
        result->rtype = expr1->rtype;
        result->flags = expr1->flags;
        result->data.cond.expr1 = expr1;
        result->data.cond.expr2 = expr2;
        return result;
    }

    if (ENODE_IS(expr1, EINDIRECT) &&
        ENODE_IS(expr2, EINDIRECT) &&
        is_typesame(expr1->rtype, expr2->rtype) &&
        ENODE_QUALS(expr1) == ENODE_QUALS(expr2) &&
        CExpr_IsBlockMoveType(expr1->rtype) &&
        !ENODE_IS(expr1->data.monadic, EBITFIELD) &&
        !ENODE_IS(expr2->data.monadic, EBITFIELD)) {
        if (isnotzero(cond)) {
            return expr1;
        }
        if (iszero(cond)) {
            return expr2;
        }
        result->data.cond.expr1 = getnodeaddress(expr1, FALSE);
        result->data.cond.expr2 = getnodeaddress(expr2, FALSE);
        result->rtype = result->data.cond.expr1->rtype;
        result = makemonadicnode(result, EINDIRECT);
        result->rtype = TPTR_TARGET(result->rtype);
        return result;
    }

    if (IS_TYPE_CLASS(expr1->rtype) || IS_TYPE_CLASS(expr2->rtype)) {
        if (copts.old_argmatch) {
            if (!is_typesame(expr1->rtype, expr2->rtype)) {
                args = lalloc(sizeof(ENodeList));
                args->node = expr1;
                args->next = lalloc(sizeof(ENodeList));
                args->next->node = expr2;
                args->next->next = NULL;

                if (CExpr_CheckOperatorConversion(':', expr1, expr2, args, &conv)) {
                    CError_ASSERT(7456, !conv.expression);
                    expr1 = conv.left;
                    expr2 = conv.right;
                }

                result->rtype = expr1->rtype;
            }
        } else {
            if (IS_TYPE_CLASS(expr1->rtype) && IS_TYPE_CLASS(expr2->rtype)) {
                if ((conv1 = CExpr_CondClassConvert(expr1, expr2->rtype, ENODE_QUALS(expr2)))) {
                    expr1 = conv1;
                    goto converted;
                }
                if ((conv1 = CExpr_CondClassConvert(expr2, expr1->rtype, ENODE_QUALS(expr1)))) {
                    expr2 = conv1;
                    goto converted;
                }
            }

            if (CExpr_CanImplicitlyConvert(expr1, expr2->rtype, ENODE_QUALS(expr2))) {
                if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                    CError_Error(
                        415 - CError_ERR_SHIFT,
                        expr1->rtype,
                        ENODE_QUALS(expr1),
                        expr2->rtype,
                        ENODE_QUALS(expr2)
                    );
                }
                expr1 = CExpr_Convert(expr1, expr2->rtype, ENODE_QUALS(expr2), FALSE, TRUE);
            } else if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                expr2 = CExpr_Convert(expr2, expr1->rtype, ENODE_QUALS(expr1), FALSE, TRUE);
            } else if (CExpr_CondOperatorMatch(expr1, expr2, &conv)) {
                CError_ASSERT(7437, !conv.expression);
                expr1 = conv.left;
                expr2 = conv.right;
            } else {
                goto failed;
            }

converted:
            result->rtype = expr1->rtype;
        }
    }

    switch (expr1->rtype->type) {
        case TYPEENUM:
            if (expr1->rtype == expr2->rtype) {
                break;
            }
            expr1 = forceintegral(expr1);
        case TYPEINT:
            if (IS_TYPE_POINTER_ONLY(expr2->rtype) || IS_TYPE_MEMBERPOINTER(expr2->rtype)) {
                expr1 = CExpr_Convert(expr1, expr2->rtype, ENODE_QUALS(expr2), FALSE, TRUE);
                result->rtype = expr2->rtype;
                break;
            }
        case TYPEFLOAT:
            if (expr1->rtype != expr2->rtype) {
                CEXPR_ARITHCONV(&expr1, ":", &expr2);
                result->rtype = expr1->rtype;
            }
            break;
        case TYPEPOINTER:
            if (ENODE_IS(expr2, EINTCONST) && CInt64_IsZero(&expr2->data.intval)) {
                expr2->rtype = TYPE_UNSIGNED_OFFSET;
                break;
            }
            if (IS_TYPE_POINTER_ONLY(expr2->rtype)) {
                if (IS_TYPE_CLASS(TPTR_TARGET(expr1->rtype)) &&
                    IS_TYPE_CLASS(TPTR_TARGET(expr2->rtype))) {
                    if (TPTR_TARGET(expr1->rtype) != TPTR_TARGET(expr2->rtype)) {
                        if (CClass_IsBaseClass(
                                TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                NULL,
                                FALSE,
                                TRUE
                            )) {
                            expr1 = CExpr_SafeClassPointerCast(
                                expr1,
                                TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                FALSE,
                                TRUE
                            );
                            expr1->rtype = expr2->rtype;
                        } else if (CClass_IsBaseClass(
                                       TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                       TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                       NULL,
                                       FALSE,
                                       TRUE
                                   )) {
                            expr2 = CExpr_SafeClassPointerCast(
                                expr2,
                                TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                FALSE,
                                TRUE
                            );
                            expr2->rtype = expr1->rtype;
                        } else {
                            goto failed;
                        }
                    }
                    result->rtype = expr1->rtype;
                    break;
                }
                if (TPTR_TARGET(expr2->rtype) == &stvoid) {
                    result->rtype = expr2->rtype;
                }
            }
            if (!is_typeequal(expr1->rtype, expr2->rtype)) {
                goto failed;
            }
            break;
        case TYPEVOID:
            if (!is_typeequal(expr1->rtype, expr2->rtype)) {
                goto failed;
            }
            break;
        case TYPESTRUCT:
        case TYPECLASS:
            if (!is_typeequal(expr1->rtype, expr2->rtype)) {
                goto failed;
            }
            result->rtype = expr1->rtype;
            break;
        case TYPEMEMBERPOINTER:
            if (IS_TYPE_MEMBERPOINTER(expr2->rtype) &&
                TYPE_MEMBER_POINTER(expr1->rtype)->ty2 == TYPE_MEMBER_POINTER(expr2->rtype)->ty2) {
                expr2 = CExpr_Convert(expr2, expr1->rtype, ENODE_QUALS(expr1), FALSE, TRUE);
            } else if (CExpr_CanImplicitlyConvert(expr1, expr2->rtype, ENODE_QUALS(expr2))) {
                if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                    CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                }
                expr1 = CExpr_Convert(expr1, expr2->rtype, ENODE_QUALS(expr2), FALSE, TRUE);
            } else if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                expr2 = CExpr_Convert(expr2, expr1->rtype, ENODE_QUALS(expr1), FALSE, TRUE);
            } else {
                goto failed;
            }
            result->rtype = expr1->rtype;
            break;
        default:
failed:
            CError_Error(
                ERR_TYPE_MISMATCH,
                expr1->rtype,
                ENODE_QUALS(expr1),
                expr2->rtype,
                ENODE_QUALS(expr2)
            );
            return nullnode();
    }

    result->data.cond.expr1 = expr1;
    result->data.cond.expr2 = expr2;
    if (isnotzero(cond)) {
        result = expr1;
    } else if (iszero(cond)) {
        result = expr2;
    }
    return CodeGen_CheckExpr(result);
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#else
ENode* CExpr_New_ECOND_Node(ENode* cond, ENode* expr1, ENode* expr2) {
    ENode* result;
    ENodeList* args;
    short cost;
    Conversion conv;

    cond = CExpr_ConvertToCondition(pointer_generation(cond));
    expr1 = pointer_generation(expr1);
    expr2 = pointer_generation(expr2);

    if (!IS_TYPE_INT_OR_FLOAT(cond->rtype) && !IS_TYPE_POINTER_ONLY(cond->rtype)) {
        CError_Error(ERR_ILLEGAL_OPERAND);
        return nullnode();
    }

    cost = cond->cost + 1;
    if (expr1->cost > expr2->cost) {
        cost += expr1->cost;
    } else {
        cost += expr2->cost;
    }
    if (expr2->cost > cost) {
        cost = expr2->cost;
    }
    if (cost > 200) {
        cost = 200;
    }

    result = CExpr_NewENode(ECOND);
    result->cost = cost;
    result->rtype = expr1->rtype;
    result->flags = expr1->flags | expr2->flags;
    result->data.cond.cond = cond;
    if (ENODE_IS(expr1, EFUNCCALL) &&
        expr1->rtype == &stvoid &&
        (expr1->flags & ENODE_FLAG_VOLATILE) != 0) {
        result->rtype = expr2->rtype;
        result->flags = expr2->flags;
        result->data.cond.expr1 = expr1;
        result->data.cond.expr2 = expr2;
        return result;
    }
    if (ENODE_IS(expr2, EFUNCCALL) &&
        expr2->rtype == &stvoid &&
        (expr2->flags & ENODE_FLAG_VOLATILE) != 0) {
        result->rtype = expr1->rtype;
        result->flags = expr1->flags;
        result->data.cond.expr1 = expr1;
        result->data.cond.expr2 = expr2;
        return result;
    }

    if (ENODE_IS(expr1, EINDIRECT) &&
        ENODE_IS(expr2, EINDIRECT) &&
        is_typesame(expr1->rtype, expr2->rtype) &&
        ENODE_QUALS(expr1) == ENODE_QUALS(expr2) &&
        CExpr_IsBlockMoveType(expr1->rtype) &&
        !ENODE_IS(expr1->data.monadic, EBITFIELD) &&
        !ENODE_IS(expr2->data.monadic, EBITFIELD)) {
        if (isnotzero(cond)) {
            return expr1;
        }
        if (iszero(cond)) {
            return expr2;
        }
        result->data.cond.expr1 = getnodeaddress(expr1, FALSE);
        result->data.cond.expr2 = getnodeaddress(expr2, FALSE);
        result->rtype = result->data.cond.expr1->rtype;
        result = makemonadicnode(result, EINDIRECT);
        result->rtype = TPTR_TARGET(result->rtype);
        return result;
    }

    if ((IS_TYPE_CLASS(expr1->rtype) || IS_TYPE_CLASS(expr2->rtype)) &&
        !is_typesame(expr1->rtype, expr2->rtype)) {
#if OLD_IS(OLD_233)
        if (!COPTS_T.old_argmatch) {
#else
        if (!copts.old_argmatch) {
#endif
            if (CExpr_CondOperatorMatch(expr1, expr2, &conv)) {
                CError_ASSERT(6253, !conv.expression);
                expr1 = conv.left;
                expr2 = conv.right;
            } else if (CExpr_CanImplicitlyConvert(expr1, expr2->rtype, ENODE_QUALS(expr2))) {
                if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                    CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                }
                expr1 = CExpr_Convert(expr1, expr2->rtype, ENODE_QUALS(expr2), FALSE, TRUE);
            } else if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                expr2 = CExpr_Convert(expr2, expr1->rtype, ENODE_QUALS(expr1), FALSE, TRUE);
            } else {
                goto failed;
            }

            result->rtype = expr1->rtype;
        } else {
            args = lalloc(sizeof(ENodeList));
            args->node = expr1;
            args->next = lalloc(sizeof(ENodeList));
            args->next->node = expr2;
            args->next->next = NULL;

            if (CExpr_CheckOperatorConversion(':', expr1, expr2, args, &conv)) {
                CError_ASSERT(6281, !conv.expression);
                expr1 = conv.left;
                expr2 = conv.right;
            }

            result->rtype = expr1->rtype;
        }
    }

    switch (expr1->rtype->type) {
        case TYPEENUM:
            if (expr1->rtype == expr2->rtype) {
                break;
            }
            expr1 = forceintegral(expr1);
        case TYPEINT:
            if (IS_TYPE_POINTER_ONLY(expr2->rtype) || IS_TYPE_MEMBERPOINTER(expr2->rtype)) {
                expr1 = CExpr_Convert(expr1, expr2->rtype, ENODE_QUALS(expr2), FALSE, TRUE);
                result->rtype = expr2->rtype;
                break;
            }
        case TYPEFLOAT:
            if (expr1->rtype != expr2->rtype) {
                CExpr_ArithmeticConversion(&expr1, &expr2);
                result->rtype = expr1->rtype;
            }
            break;
        case TYPEPOINTER:
            if (ENODE_IS(expr2, EINTCONST) && CInt64_IsZero(&expr2->data.intval)) {
#if MWCC_OLD
                expr2->rtype = TYPE(&stofsulong);
#else
                expr2->rtype = TYPE(&stunsignedlong);
#endif
                break;
            }
            if (IS_TYPE_POINTER_ONLY(expr2->rtype)) {
                if (IS_TYPE_CLASS(TPTR_TARGET(expr1->rtype)) &&
                    IS_TYPE_CLASS(TPTR_TARGET(expr2->rtype))) {
                    if (TPTR_TARGET(expr1->rtype) != TPTR_TARGET(expr2->rtype)) {
                        if (CClass_IsBaseClass(
                                TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                NULL,
                                FALSE,
                                TRUE
                            )) {
                            expr1 = CExpr_SafeClassPointerCast(
                                expr1,
                                TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                FALSE,
                                TRUE
                            );
                            expr1->rtype = expr2->rtype;
                        } else if (CClass_IsBaseClass(
                                       TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                       TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                       NULL,
                                       FALSE,
                                       TRUE
                                   )) {
                            expr2 = CExpr_SafeClassPointerCast(
                                expr2,
                                TYPE_CLASS(TPTR_TARGET(expr2->rtype)),
                                TYPE_CLASS(TPTR_TARGET(expr1->rtype)),
                                FALSE,
                                TRUE
                            );
                            expr2->rtype = expr1->rtype;
                        } else {
                            goto failed;
                        }
                    }
                    result->rtype = expr1->rtype;
                    break;
                }
                if (TPTR_TARGET(expr2->rtype) == &stvoid) {
                    result->rtype = expr2->rtype;
                }
            }
            if (!is_typeequal(expr1->rtype, expr2->rtype)) {
#if MWCC_OLD
                if (!COPTS_X.objective_c) {
#else
                if (!copts.objective_c) {
#endif
                    goto failed;
                }
                if (!CObjC_IsCompatibleType(expr1->rtype, expr2->rtype)) {
                    goto failed;
                }
                expr1->rtype = expr2->rtype = CObjC_GetObjCType_id(TRUE);
            }
            break;
        case TYPEVOID:
            if (!is_typeequal(expr1->rtype, expr2->rtype)) {
                goto failed;
            }
            break;
        case TYPESTRUCT:
        case TYPECLASS:
            if (!is_typeequal(expr1->rtype, expr2->rtype)) {
                goto failed;
            }
            result->rtype = expr1->rtype;
            break;
        case TYPEMEMBERPOINTER:
            if (IS_TYPE_MEMBERPOINTER(expr2->rtype) &&
                TYPE_MEMBER_POINTER(expr1->rtype)->ty2 == TYPE_MEMBER_POINTER(expr2->rtype)->ty2) {
                expr2 = CExpr_Convert(expr2, expr1->rtype, ENODE_QUALS(expr1), FALSE, TRUE);
            } else if (CExpr_CanImplicitlyConvert(expr1, expr2->rtype, ENODE_QUALS(expr2))) {
                if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                    CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                }
                expr1 = CExpr_Convert(expr1, expr2->rtype, ENODE_QUALS(expr2), FALSE, TRUE);
            } else if (CExpr_CanImplicitlyConvert(expr2, expr1->rtype, ENODE_QUALS(expr1))) {
                expr2 = CExpr_Convert(expr2, expr1->rtype, ENODE_QUALS(expr1), FALSE, TRUE);
            } else {
                goto failed;
            }
            result->rtype = expr1->rtype;
            break;
        default:
failed:
            CError_Error(
                ERR_TYPE_MISMATCH,
                expr1->rtype,
                ENODE_QUALS(expr1),
                expr2->rtype,
                ENODE_QUALS(expr2)
            );
            return nullnode();
    }

    result->data.cond.expr1 = expr1;
    result->data.cond.expr2 = expr2;
    if (isnotzero(cond)) {
        result = expr1;
    } else if (iszero(cond)) {
        result = expr2;
    }
    return CodeGen_CheckExpr(result);
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
static ENode* conditional_expression(void) {
#if !MWCC_OLD
    ENode* cond;
#endif
    ENode* expr1;
#if MWCC_OLD
    ENode* cond;
#endif
    ENode* expr2;
    ENode* result;
    Boolean is_templdep_cond;

    is_templdep_cond = FALSE;
    cond = CExpr_ParseDyadicExpression(NULL, 0, FALSE);
    if (tk != '?') {
        return cond;
    }

    cond = pointer_generation(cond);
#if MWCCPSP
    if (!ENODE_IS_TEMPLDEPEXPR(cond)) {
#else
    if (!IS_TYPE_TEMPLDEPEXPR(cond->rtype)) {
#endif
        cond = CExpr_ConvertToCondition(cond);
        if (!IS_TYPE_INT_OR_FLOAT(cond->rtype) && !IS_TYPE_POINTER_ONLY(cond->rtype)) {
            CError_Error(ERR_ILLEGAL_OPERAND);
            return nullnode();
        }
    } else {
        is_templdep_cond = TRUE;
    }

    tk = lex();
    expr1 = expression();
    if (tk != ':') {
        CError_ErrorSkip(ERR_EXPRESSION_SYNTAX_ERROR);
    } else {
        tk = lex();
    }

    expr2 =
#if MWCCPSP
        (copts.cplusplus && !COPTS_GONE(ARMconform)) ? assignment_expression()
                                                     : conditional_expression();
#else
        (copts.cplusplus && !copts.ARMconform) ? assignment_expression() : conditional_expression();
#endif

    if (is_templdep_cond ||
#if MWCCPSP
        ENODE_IS_TEMPLDEPEXPR(expr1) ||
        ENODE_IS_TEMPLDEPEXPR(expr2)) {
#else
        IS_TYPE_TEMPLDEPEXPR(expr1->rtype) ||
        IS_TYPE_TEMPLDEPEXPR(expr2->rtype)) {
#endif
        result = CExpr_NewENode(ECOND);
        result->rtype = &sttemplexpr;
        result->data.cond.cond = cond;
        result->data.cond.expr1 = expr1;
        result->data.cond.expr2 = expr2;
        return result;
    }

    return CExpr_New_ECOND_Node(cond, expr1, expr2);
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

static ENode* CExpr_MakeOpAssNode(ENode* left, ENode* right, ENodeType nt) {
#if MWCC_OLD
    // b69 0x46F2A0: its callers convert the right operand themselves
    return CodeGen_CheckExpr(makediadicnode(left, right, nt));
#endif
    if (left->rtype != right->rtype) {
        switch (right->rtype->type) {
            case TYPEINT:
            case TYPEFLOAT:
                break;
            case TYPEENUM:
                right->rtype = TYPE_ENUM(right->rtype)->enumtype;
                break;
            default:
                right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
        }
        if (IS_TYPE_FLOAT(left->rtype)) {
            if (IS_TYPE_INT(right->rtype) ||
                (IS_TYPE_FLOAT(right->rtype) && left->rtype->size >= right->rtype->size)) {
                right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
            }
        } else if (IS_TYPE_INT(left->rtype)) {
            if (IS_TYPE_INT(right->rtype) &&
                (left->rtype->size > right->rtype->size ||
                 (left->rtype->size == right->rtype->size &&
                  is_unsigned(left->rtype) == is_unsigned(right->rtype)))) {
                right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
            }
        }
    }

    left = makediadicnode(left, right, nt);
    return CodeGen_CheckExpr(left);
}
#if MWCCPSP

#endif
#if MWCCPSP
// 3.0.1: the assignment operators take both operands (assignment_expression
// parses the right side first) and build compound assignments directly.
static inline short CExpr_AssignToken(ENodeType nt) {
    switch (nt) {
        case EMULASS:
            return TK_MULT_ASSIGN;
        case EDIVASS:
            return TK_DIV_ASSIGN;
        case EMODASS:
            return TK_MOD_ASSIGN;
        case EADDASS:
            return TK_ADD_ASSIGN;
        case ESUBASS:
            return TK_SUB_ASSIGN;
        case ESHLASS:
            return TK_SHL_ASSIGN;
        case ESHRASS:
            return TK_SHR_ASSIGN;
        case EANDASS:
            return TK_AND_ASSIGN;
        case EXORASS:
            return TK_XOR_ASSIGN;
        case EORASS:
            return TK_OR_ASSIGN;
        default:
            CError_FATAL(7705);
        case EASS:
            return '=';
    }
}

static inline char* CExpr_AssignString(ENodeType nt) {
    switch (nt) {
        case EMULASS:
            return "*=";
        case EDIVASS:
            return "/=";
        case EMODASS:
            return "%=";
        case EADDASS:
            return "+=";
        case ESUBASS:
            return "-=";
        case ESHLASS:
            return "<<=";
        case ESHRASS:
            return ">>=";
        case EANDASS:
            return "&=";
        case EXORASS:
            return "^=";
        case EORASS:
            return "|=";
        default:
            CError_FATAL(7729);
        case EASS:
            return "=";
    }
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
#if MWCC_ARM
// b137 (0x4D1A60): x op= y; y is converted to x's type only when that does not narrow it (an
// int y stays int for a short x), so x op y computes in the usual arithmetic conversions' type
static ENode* makeopassnode137(ENode* left, ENode* right, ENodeType nt) {
    ENode* result;

    if (left->rtype != right->rtype) {
        switch (right->rtype->type) {
            case TYPEINT:
            case TYPEFLOAT:
                break;
            case TYPEENUM:
                right->rtype = TYPE_ENUM(right->rtype)->enumtype;
                break;
            default:
                right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
                break;
        }
        switch (left->rtype->type) {
            case TYPEFLOAT:
                if (IS_TYPE_INT(right->rtype) ||
                    (IS_TYPE_FLOAT(right->rtype) && left->rtype->size >= right->rtype->size)) {
                    right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
                }
                break;
            case TYPEINT:
                if (IS_TYPE_INT(right->rtype) &&
                    (left->rtype->size > right->rtype->size ||
                     (left->rtype->size == right->rtype->size &&
                      is_unsigned(right->rtype) == is_unsigned(left->rtype)))) {
                    right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
                }
                break;
        }
    }
    result = makediadicnode(left, right, nt);
    ENode_SetFlags(result, 0);
    ENode_SetQuals(result, ENODE_QUALS(left));
    return result;
}

#endif
static ENode* makeassignmentnode301(ENode* left, ENodeType nt, ENode* right) {
    ENode* result;
    ENodeList* args;
    ENode* funcexpr;
    Conversion conv;
    ENode* expr;

    if (copts.cplusplus) {
        if (copts.old_argmatch && !ENODE_IS(right, EOBJACCESS)) {
            right = pointer_generation(right);
        }
        if (CExpr_CheckOperator(CExpr_AssignToken(nt), left, right, &conv)) {
            if (conv.expression) {
                return conv.expression;
            }
            if (nt == EASS) {
                goto continue_anyway;
            }
            CError_ASSERT(7762, left = conv.left);
            CError_ASSERT(7763, right = conv.right);
        }
        if (IS_TYPE_CLASS(left->rtype) && CClass_AssignmentOperator(TYPE_CLASS(left->rtype))) {
            goto illegal;
        }
    }
continue_anyway:
    if (IS_TYPE_ARRAY(left->rtype)) {
        if (copts.gcc_extensions && nt == EASS && is_typesame(left->rtype, right->rtype)) {
            result = makediadicnode(left, right, nt);
            result->flags = left->flags;
            return result;
        }
        goto illegal;
    }

    left = CExpr_LValue(pointer_generation(left), TRUE, TRUE);
    if (nt != EASS) {
#if MWCC_ARM
        // b137 (0x4D1B50): y keeps its own type (see makeopassnode137)
        right = CExpr_RewriteConst(right);
        if (IS_TYPE_ENUM(right->rtype)) {
            right = forceintegral(right);
        } else if (!IS_TYPE_INT(right->rtype)) {
            goto illegal;
        }
        if (!IS_TYPE_INT(left->rtype)) {
            if (copts.cplusplus) {
                goto illegal;
            }
            left = forceintegral(left);
            if (!IS_TYPE_INT(left->rtype)) {
                goto illegal;
            }
        }
        return makeopassnode137(left, right, nt);
#else
        if (left->rtype != TYPE(&stbool)) {
            right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
        }
        if (IS_TYPE_INT(left->rtype) && IS_TYPE_INT(right->rtype)) {
            goto make;
        }
        if (!copts.cplusplus) {
            right = forceintegral(right);
            left = forceintegral(left);
            if (IS_TYPE_INT(left->rtype) && IS_TYPE_INT(right->rtype)) {
make:
                result = makediadicnode(left, right, nt);
                result->flags = left->flags & ENODE_FLAG_QUALS;
                return CodeGen_CheckExpr(result);
            }
        }
#endif
illegal:
        CError_Error(
            ERR_ILLEGAL_OPERANDS_TYPES,
            left->rtype,
            ENODE_QUALS(left),
            CExpr_AssignString(nt),
            right->rtype,
            ENODE_QUALS(right)
        );
        return left;
    }

    if (IS_TYPE_CLASS(left->rtype) && TYPE_CLASS(left->rtype)->sominfo) {
        CError_Error(ERR_ASSIGNMENT_NOT_SUPPORTED_SOM_CLASSES);
        return left;
    }

    if (copts.warn_implicitconv &&
        ENODE_IS(left, EINDIRECT) &&
        ENODE_IS(left->data.monadic, EBITFIELD) &&
        !ENODE_IS(right, EINTCONST)) {
        copts.warn_implicitconv = FALSE;
        right = CExpr_AssignmentPromotion(right, left->rtype, left->flags, TRUE);
        copts.warn_implicitconv = TRUE;
    } else {
        right = CExpr_AssignmentPromotion(right, left->rtype, left->flags, TRUE);
    }

    expr = right;
    if (IS_TYPE_FLOAT(right->rtype) &&
        ENODE_IS(right, ETYPCON) &&
        right->rtype->size == right->data.monadic->rtype->size) {
        expr = right->data.monadic;
    }

    if (ENODE_IS(left, EINDIRECT) &&
        ENODE_IS(left->data.monadic, EOBJREF) &&
        ENODE_IS(expr, EINDIRECT)) {
        funcexpr = right->data.monadic;
        if ((ENODE_IS(funcexpr, EFUNCCALL) || ENODE_IS(funcexpr, EFUNCCALLP)) &&
            left->rtype == funcexpr->data.funccall.functype->functype &&
            CMach_GetFunctionResultClass(funcexpr->data.funccall.functype) == 1 &&
            (args = funcexpr->data.funccall.args)) {
            switch (CABI_GetStructResultArgumentIndex(funcexpr->data.funccall.functype)) {
                case 0:
                    break;
                case 1:
                    if ((args = args->next)) {
                        break;
                    }
                    CError_FATAL(7853);
                default:
                    CError_FATAL(7854);
            }
            if (ENODE_IS(args->node, ETEMP)) {
                if (!(IS_TYPE_CLASS(left->rtype) && CClass_Destructor(TYPE_CLASS(left->rtype)))) {
                    args->node = getnodeaddress(left, FALSE);
                    return right;
                }
            }
        }
    }

#if MWCCPS2
    // b210 builds the node with nt: this path also makes <<= >>= &= ^= |=
    result = makediadicnode(left, right, nt);
#else
    result = makediadicnode(left, right, EASS);
#endif
    result->flags = left->flags;
    return CodeGen_CheckExpr(result);
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -4400 // b137 asserts
#endif
static ENode* makepassignmentnode301(ENode* left, ENodeType nt, ENode* right) {
    ENode* result;
    Boolean is_array;
    Conversion conv;

    is_array = IS_TYPE_ARRAY(left->rtype);
    left = pointer_generation(left);
    if (copts.cplusplus) {
        right = pointer_generation(right);
        if (CExpr_CheckOperator(CExpr_AssignToken(nt), left, right, &conv)) {
            if (conv.expression) {
                return conv.expression;
            }
            CError_ASSERT(7897, left = conv.left);
            CError_ASSERT(7898, right = conv.right);
        }
        left = CExpr_LValue(left, TRUE, TRUE);
    } else {
        left = CExpr_LValue(left, TRUE, TRUE);
        right = pointer_generation(right);
    }

    if (is_array) {
        goto illegal;
    }

    switch (left->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
            break;
        case TYPEENUM:
            if (copts.cplusplus) {
                goto illegal;
            }
            left = forceintegral(left);
            break;
        default:
illegal:
            CError_Error(
                ERR_ILLEGAL_OPERANDS_TYPES,
                left->rtype,
                ENODE_QUALS(left),
                CExpr_AssignString(nt),
                right->rtype,
                ENODE_QUALS(right)
            );
            return left;
    }

    if (IS_TYPE_ENUM(right->rtype)) {
        right = forceintegral(right);
    }
    if (iszero(right)) {
        return left;
    }

    if (IS_TYPE_POINTER_ONLY(left->rtype)) {
        if (!IS_TYPE_INT(right->rtype)) {
            goto illegal;
        }
        if (nt == ESUBASS) {
            left = psub(left, right);
            if (ENODE_IS(left, ESUB)) {
                left->type = ESUBASS;
            }
        } else {
            left = padd(left, right);
            if (ENODE_IS(left, EADD)) {
                left->type = EADDASS;
            }
        }
        return left;
    }

#if MWCC_ARM
    // b137 (0x4D1EF0): y keeps its own type (see makeopassnode137)
    return makeopassnode137(left, CExpr_RewriteConst(right), nt);
#else
    if (!(IS_TYPE_INT(left->rtype) && IS_TYPE_FLOAT(right->rtype)) &&
        left->rtype != TYPE(&stbool)) {
        right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
    }
    result = makediadicnode(left, right, nt);
    result->flags = left->flags & ENODE_FLAG_QUALS;
    return CodeGen_CheckExpr(result);
#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

static ENode* makemulassignmentnode301(ENode* left, ENodeType nt, ENode* right) {
    ENode* result;
    Boolean is_array;
    Conversion conv;

    is_array = IS_TYPE_ARRAY(left->rtype);
    left = pointer_generation(left);
    if (copts.cplusplus) {
        right = pointer_generation(right);
        if (CExpr_CheckOperator(CExpr_AssignToken(nt), left, right, &conv)) {
            if (conv.expression) {
                return conv.expression;
            }
            CError_ASSERT(7990, left = conv.left);
            CError_ASSERT(7991, right = conv.right);
        }
        if (!IS_TYPE_INT(left->rtype) && !(IS_TYPE_FLOAT(left->rtype) && nt != EMODASS)) {
            goto illegal;
        }
        left = CExpr_LValue(left, TRUE, TRUE);
    } else {
        if (IS_TYPE_ENUM(left->rtype)) {
            left = forceintegral(left);
        }
        if (!IS_TYPE_INT(left->rtype) && !(IS_TYPE_FLOAT(left->rtype) && nt != EMODASS)) {
            goto illegal;
        }
        left = CExpr_LValue(left, TRUE, TRUE);
        right = pointer_generation(right);
    }

    if (is_array) {
        goto illegal;
    }
    if (IS_TYPE_ENUM(right->rtype)) {
        right = forceintegral(right);
    }

#if MWCC_ARM
    // b137 (0x4D20D0): y keeps its own type (see makeopassnode137)
    if (IS_TYPE_INT(left->rtype) && IS_TYPE_FLOAT(right->rtype)) {
        if (nt == EMODASS) {
            goto illegal;
        }
    } else {
        right = CExpr_RewriteConst(right);
    }
    return makeopassnode137(left, right, nt);
#else
    if (IS_TYPE_INT(left->rtype) && IS_TYPE_FLOAT(right->rtype)) {
        if (nt == EMODASS) {
            goto illegal;
        }
    } else if (IS_TYPE_INT(left->rtype) && left->rtype->size == 1) {
        // 3.0.1: char-sized targets compute in int (unsigned char in unsigned int)
        if (left->rtype == TYPE(&stunsignedchar)) {
            right = CExpr_AssignmentPromotion(right, TYPE(&stunsignedint), 0, TRUE);
        } else {
            right = CExpr_AssignmentPromotion(right, TYPE(&stsignedint), 0, TRUE);
        }
    } else {
        right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
    }

    result = makediadicnode(left, right, nt);
    result->flags = left->flags & ENODE_FLAG_QUALS;
    return CodeGen_CheckExpr(result);
#endif

illegal:
    CError_Error(
        ERR_ILLEGAL_OPERANDS_TYPES,
        left->rtype,
        ENODE_QUALS(left),
        CExpr_AssignString(nt),
        right->rtype,
        ENODE_QUALS(right)
    );
    return nullnode();
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
static ENode* makeassignmentnode(ENode* left, ENodeType nt, short token) {
    ENode* right;
    ENode* result;
    ENodeList* args;
    ENode* funcexpr;
    Conversion conv;
    ENode* expr;

    tk = lex();
    right = assignment_expression();
    if (copts.cplusplus) {
#if OLD_IS(OLD_233)
        if (COPTS_T.old_argmatch && !ENODE_IS(right, EMEMBER)) {
#else
        if (copts.old_argmatch && !ENODE_IS(right, EMEMBER)) {
#endif
            right = pointer_generation(right);
        }
        if (CExpr_CheckOperator(token, left, right, &conv)) {
            if (!conv.expression) {
                if (nt == EASS) {
                    goto continue_anyway;
                }
                CError_FATAL(6538);
            }
            return conv.expression;
        }
        if (IS_TYPE_CLASS(left->rtype) && CClass_AssignmentOperator(TYPE_CLASS(left->rtype))) {
            CError_Error(ERR_ILLEGAL_OPERAND);
        }
    }
continue_anyway:
    if (IS_TYPE_ARRAY(left->rtype)) {
        if (copts.gcc_extensions && nt == EASS && is_typesame(left->rtype, right->rtype)) {
            result = makediadicnode(left, right, nt);
            result->flags = left->flags;
            return result;
        }
        CError_Error(ERR_ILLEGAL_OPERAND);
        return nullnode();
    }

    left = CExpr_LValue(pointer_generation(left), TRUE, TRUE);
    if (nt != EASS) {
#if MWCC_OLD
        if (left->rtype != TYPE(&stbool)) {
            right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
        }
        if (!IS_TYPE_INT(left->rtype) || !IS_TYPE_INT(right->rtype)) {
            if (copts.cplusplus) {
                CError_Error(ERR_ILLEGAL_OPERAND);
                return left;
            }
            right = forceintegral(right);
            left = forceintegral(left);
            if (!IS_TYPE_INT(left->rtype) || !IS_TYPE_INT(right->rtype)) {
                CError_Error(ERR_ILLEGAL_OPERAND);
                return left;
            }
        }
        return CExpr_MakeOpAssNode(left, right, nt);
    }
    if (nt != EASS) {
#endif
        if (!IS_TYPE_INT(right->rtype)) {
            if (!IS_TYPE_ENUM(right->rtype)) {
                CError_Error(ERR_ILLEGAL_OPERAND);
                return left;
            }
            right = forceintegral(right);
        }
        if (!IS_TYPE_INT(left->rtype)) {
            if (copts.cplusplus) {
                CError_Error(ERR_ILLEGAL_OPERAND);
                return left;
            }
            left = forceintegral(left);
            if (!IS_TYPE_INT(left->rtype)) {
                CError_Error(ERR_ILLEGAL_OPERAND);
                return left;
            }
        }
        return CExpr_MakeOpAssNode(left, right, nt);
    }

    if (IS_TYPE_CLASS(left->rtype) && TYPE_CLASS(left->rtype)->sominfo) {
        CError_Error(ERR_ASSIGNMENT_NOT_SUPPORTED_SOM_CLASSES);
        return left;
    }

    if (copts.warn_implicitconv &&
        ENODE_IS(left, EINDIRECT) &&
        ENODE_IS(left->data.monadic, EBITFIELD) &&
        !ENODE_IS(right, EINTCONST)) {
        copts.warn_implicitconv = FALSE;
        right = CExpr_AssignmentPromotion(right, left->rtype, left->flags, TRUE);
        copts.warn_implicitconv = TRUE;
    } else {
        right = CExpr_AssignmentPromotion(right, left->rtype, left->flags, TRUE);
    }

    expr = right;
    if (IS_TYPE_FLOAT(right->rtype) &&
        ENODE_IS(right, ETYPCON) &&
        right->rtype->size == right->data.monadic->rtype->size) {
        expr = right->data.monadic;
    }

    if (ENODE_IS(left, EINDIRECT) &&
        ENODE_IS(left->data.monadic, EOBJREF) &&
        ENODE_IS(expr, EINDIRECT)) {
        funcexpr = right->data.monadic;
        if ((ENODE_IS(funcexpr, EFUNCCALL) || ENODE_IS(funcexpr, EFUNCCALLP)) &&
            left->rtype == funcexpr->data.funccall.functype->functype &&
            CMach_GetFunctionResultClass(funcexpr->data.funccall.functype) == 1 &&
            (args = funcexpr->data.funccall.args)) {
            switch (CABI_GetStructResultArgumentIndex(funcexpr->data.funccall.functype)) {
                case 0:
                    break;
                case 1:
                    if ((args = args->next)) {
                        break;
                    }
                    CError_FATAL(6632);
                default:
                    CError_FATAL(6633);
            }
            if (ENODE_IS(args->node, ETEMP)) {
                if (!(IS_TYPE_CLASS(left->rtype) && CClass_Destructor(TYPE_CLASS(left->rtype)))) {
                    args->node = getnodeaddress(left, FALSE);
                    return right;
                }
            }
        }
    }

    right = makediadicnode(left, right, nt);
    right->flags = left->flags;
    return CodeGen_CheckExpr(right);
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
static ENode* makepassignmentnode(ENode* left, ENodeType nt, short token) {
    ENode* right;
    Boolean is_array;
    Conversion conv;

    is_array = IS_TYPE_ARRAY(left->rtype);
    left = pointer_generation(left);
    if (copts.cplusplus) {
        tk = lex();
        right = pointer_generation(assignment_expression());
        if (CExpr_CheckOperator(token, left, right, &conv)) {
#if OLD_IS(OLD_233)
            CError_ASSERT(6132, conv.expression);
#else
            CError_ASSERT(6676, conv.expression);
#endif
            return conv.expression;
        }
        left = CExpr_LValue(left, TRUE, TRUE);
    } else {
        left = CExpr_LValue(left, TRUE, TRUE);
        tk = lex();
        right = pointer_generation(assignment_expression());
    }

    if (is_array) {
        CError_Error(ERR_ILLEGAL_OPERAND);
    }

    switch (left->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
            break;
        case TYPEENUM:
            if (copts.cplusplus) {
                CError_Error(ERR_ILLEGAL_OPERAND);
                return left;
            }
            left = forceintegral(left);
            break;
        default:
            CError_Error(ERR_ILLEGAL_OPERAND);
            return left;
    }

    if (IS_TYPE_ENUM(right->rtype)) {
        right = forceintegral(right);
    }

    if (iszero(right)) {
        return left;
    }

    if (IS_TYPE_POINTER_ONLY(left->rtype)) {
        if (IS_TYPE_INT(right->rtype)) {
            if (nt == ESUBASS) {
                left = psub(left, right);
                if (ENODE_IS(left, ESUB)) {
                    left->type = ESUBASS;
                }
            } else {
                left = padd(left, right);
                if (ENODE_IS(left, EADD)) {
                    left->type = EADDASS;
                }
            }
            return left;
        }
        CError_Error(ERR_ILLEGAL_OPERAND);
        return left;
    } else {
#if MWCC_OLD
        // b69 0x46F7B4: an int target keeps a float right operand
        if (!(IS_TYPE_INT(left->rtype) && IS_TYPE_FLOAT(right->rtype)) &&
            left->rtype != TYPE(&stbool)) {
            right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
        }
#endif
        return CExpr_MakeOpAssNode(left, right, nt);
    }
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
static ENode* makemulassignmentnode(ENode* left, ENodeType nt, short token) {
    ENode* right;
    Boolean is_array;
    Conversion conv;

    is_array = IS_TYPE_ARRAY(left->rtype);
    left = pointer_generation(left);
    if (copts.cplusplus) {
        tk = lex();
        right = pointer_generation(assignment_expression());
        if (CExpr_CheckOperator(token, left, right, &conv)) {
            CError_ASSERT(6760, conv.expression);
            return conv.expression;
        }
        if (!IS_TYPE_INT(left->rtype) && !(IS_TYPE_FLOAT(left->rtype) && nt != EMODASS)) {
            CError_Error(ERR_ILLEGAL_OPERAND);
            return nullnode();
        }
        left = CExpr_LValue(left, TRUE, TRUE);
    } else {
        if (IS_TYPE_ENUM(left->rtype)) {
            left = forceintegral(left);
        }
        if (!IS_TYPE_INT(left->rtype) && !(IS_TYPE_FLOAT(left->rtype) && nt != EMODASS)) {
            CError_Error(ERR_ILLEGAL_OPERAND);
            return nullnode();
        }

        left = CExpr_LValue(left, TRUE, TRUE);
        tk = lex();
        right = pointer_generation(assignment_expression());
    }

    if (is_array) {
        CError_Error(ERR_ILLEGAL_OPERAND);
    }

    if (IS_TYPE_ENUM(right->rtype)) {
        right = forceintegral(right);
    }

    if (IS_TYPE_INT(left->rtype) && IS_TYPE_FLOAT(right->rtype) && nt == EMODASS) {
        CError_Error(ERR_ILLEGAL_OPERAND);
        return nullnode();
    }

#if MWCC_OLD
    // b69 0x46F938: a char target multiplies at int width
    if (IS_TYPE_INT(left->rtype) && IS_TYPE_FLOAT(right->rtype)) {
    } else if (IS_TYPE_INT(left->rtype) && left->rtype->size == 1) {
        if (left->rtype == TYPE(&stunsignedchar)) {
            right = CExpr_AssignmentPromotion(right, TYPE(&stunsignedint), 0, TRUE);
        } else {
            right = CExpr_AssignmentPromotion(right, TYPE(&stsignedint), 0, TRUE);
        }
    } else {
        right = CExpr_AssignmentPromotion(right, left->rtype, 0, TRUE);
    }
#endif
    return CExpr_MakeOpAssNode(left, right, nt);
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

static ENode* CExpr_TransformOpAssign(ENode* expr) {
    switch (expr->type) {
        case EMULASS:
        case EDIVASS:
        case EMODASS:
        case EADDASS:
        case ESUBASS:
        case ESHLASS:
        case ESHRASS:
        case EANDASS:
        case EXORASS:
        case EORASS:
            if (expr->rtype == TYPE(&stbool)) {
                expr = CIRTrans_TransformOpAss(expr);
                if (ENODE_IS(expr, EASS)) {
                    expr->data.diadic.right = makemonadicnode(expr->data.diadic.right, ELOGNOT);
                    expr->data.diadic.right->rtype = TYPE(&stbool);
                    expr->data.diadic.right = makemonadicnode(expr->data.diadic.right, ELOGNOT);
                }
            }
        default:
            break;
    }

    return expr;
}

#if MWCCPSP
// 3.0.1: the right side is parsed first and handed to the builders
// (0x50D650 dispatches on the operator, 0x50D550 parses)
static inline ENode* CExpr_TransformOpAssign301(ENode* expr) {
    switch (expr->type) {
        case EMULASS:
        case EDIVASS:
        case EMODASS:
        case EADDASS:
        case ESUBASS:
        case ESHLASS:
        case ESHRASS:
        case EANDASS:
        case EXORASS:
        case EORASS:
            if (expr->rtype == TYPE(&stbool)) {
                expr = CIRTrans_TransformOpAss(expr);
                if (ENODE_IS(expr, EASS)) {
                    if (ENODE_IS(expr->data.diadic.right, ETYPCON)) {
                        expr->data.diadic.right = expr->data.diadic.right->data.monadic;
                    }
                    expr->data.diadic.right = makemonadicnode(expr->data.diadic.right, ELOGNOT);
                    expr->data.diadic.right->rtype = TYPE(&stbool);
                    expr->data.diadic.right = makemonadicnode(expr->data.diadic.right, ELOGNOT);
                }
            }
            break;
    }
    return expr;
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
ENode* CExpr_MakeAssignment(ENode* left, ENodeType nt, ENode* right) {
    ENode* expr;

    if (ENODE_IS_TEMPLDEPEXPR(left) || ENODE_IS_TEMPLDEPEXPR(right)) {
        return CTempl_MakeTemplDepExpr(left, nt, right);
    }

    switch (nt) {
        case EASS:
            return makeassignmentnode301(left, nt, right);
        case EADDASS:
        case ESUBASS:
            return CExpr_TransformOpAssign301(makepassignmentnode301(left, nt, right));
        case EMULASS:
        case EDIVASS:
        case EMODASS:
            expr = makemulassignmentnode301(left, nt, right);
            switch (expr->type) {
                case EMULASS:
                    if (CExpr_IsOne(expr->data.diadic.right)) {
                        return expr->data.diadic.left;
                    }
                    break;
                case EDIVASS:
                    if (iszero(expr->data.diadic.right) && !IS_TYPE_FLOAT(expr->rtype)) {
                        CError_Warning(ERR_DIVISION_BY_0);
                        return expr->data.diadic.left;
                    }
                    if (CExpr_IsOne(expr->data.diadic.right)) {
                        return expr->data.diadic.left;
                    }
                    break;
                case EMODASS:
                    if (iszero(expr->data.diadic.right)) {
                        CError_Warning(ERR_DIVISION_BY_0);
                        return expr->data.diadic.left;
                    }
                    break;
            }
            return CExpr_TransformOpAssign301(expr);
        case ESHLASS:
        case ESHRASS:
        case EANDASS:
        case EXORASS:
        case EORASS:
            expr = makeassignmentnode301(left, nt, right);
            switch (expr->type) {
                case ESHLASS:
                    if (iszero(expr->data.diadic.right)) {
                        return expr->data.diadic.left;
                    }
                    break;
                case ESHRASS:
                    if (iszero(expr->data.diadic.right)) {
                        return expr->data.diadic.left;
                    }
                    break;
                case EANDASS:
                    if (CExpr_AllBitsSet(expr->data.diadic.right)) {
                        return expr->data.diadic.left;
                    }
                    break;
                case EXORASS:
                    if (iszero(expr->data.diadic.right)) {
                        return expr->data.diadic.left;
                    }
                    break;
                case EORASS:
                    if (iszero(expr->data.diadic.right)) {
                        return expr->data.diadic.left;
                    }
                    break;
            }
            return CExpr_TransformOpAssign301(expr);
        default:
            CError_FATAL(8109);
            return NULL;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

ENode* assignment_expression(void) {
    ENode* left;
    ENode* right;
    ENodeType nt;

    if (tk == TK_THROW) {
        return CExcept_ScanThrowExpression();
    }

    left = conditional_expression();
    switch (tk) {
        case '=':
            nt = EASS;
            break;
        case TK_ADD_ASSIGN:
            nt = EADDASS;
            break;
        case TK_SUB_ASSIGN:
            nt = ESUBASS;
            break;
        case TK_MULT_ASSIGN:
            nt = EMULASS;
            break;
        case TK_DIV_ASSIGN:
            nt = EDIVASS;
            break;
        case TK_MOD_ASSIGN:
            nt = EMODASS;
            break;
        case TK_SHL_ASSIGN:
            nt = ESHLASS;
            break;
        case TK_SHR_ASSIGN:
            nt = ESHRASS;
            break;
        case TK_AND_ASSIGN:
            nt = EANDASS;
            break;
        case TK_XOR_ASSIGN:
            nt = EXORASS;
            break;
        case TK_OR_ASSIGN:
            nt = EORASS;
            break;
        default:
            return left;
    }

    tk = lex();
    right = assignment_expression();
    if (IS_TYPE_VOID(right->rtype) && !ENODE_IS(right, EOBJACCESS)) {
        CError_Error(ERR_ILLEGAL_USE_VOID, &stvoid, 0);
        return left;
    }
    return CExpr_MakeAssignment(left, nt, right);
}
#else
ENode* assignment_expression(void) {
    ENode* expr;

    if (tk == TK_THROW) {
        return CExcept_ScanThrowExpression();
    }

    expr = conditional_expression();
    switch (tk) {
        case '=':
            return makeassignmentnode(expr, EASS, tk);
        case TK_ADD_ASSIGN:
            return CExpr_TransformOpAssign(makepassignmentnode(expr, EADDASS, tk));
        case TK_SUB_ASSIGN:
            return CExpr_TransformOpAssign(makepassignmentnode(expr, ESUBASS, tk));
        case TK_MULT_ASSIGN:
            expr = makemulassignmentnode(expr, EMULASS, tk);
            if (ENODE_IS(expr, EMULASS) && CExpr_IsOne(expr->data.diadic.right)) {
                return expr->data.diadic.left;
            }
            return CExpr_TransformOpAssign(expr);
        case TK_DIV_ASSIGN:
            expr = makemulassignmentnode(expr, EDIVASS, tk);
            if (ENODE_IS(expr, EDIVASS)) {
                if (iszero(expr->data.diadic.right) && !IS_TYPE_FLOAT(expr->rtype)) {
                    CError_Warning(ERR_DIVISION_BY_0);
                    return expr->data.diadic.left;
                }
                if (CExpr_IsOne(expr->data.diadic.right)) {
                    return expr->data.diadic.left;
                }
            }
            return CExpr_TransformOpAssign(expr);
        case TK_MOD_ASSIGN:
            expr = makemulassignmentnode(expr, EMODASS, tk);
            if (ENODE_IS(expr, EMODASS)) {
                if (iszero(expr->data.diadic.right)) {
                    CError_Warning(ERR_DIVISION_BY_0);
                    return expr->data.diadic.left;
                }
            }
            return CExpr_TransformOpAssign(expr);
        case TK_SHL_ASSIGN:
            expr = makeassignmentnode(expr, ESHLASS, tk);
            if (ENODE_IS(expr, ESHLASS) && iszero(expr->data.diadic.right)) {
                return expr->data.diadic.left;
            }
            return CExpr_TransformOpAssign(expr);
        case TK_SHR_ASSIGN:
            expr = makeassignmentnode(expr, ESHRASS, tk);
            if (ENODE_IS(expr, ESHRASS) && iszero(expr->data.diadic.right)) {
                return expr->data.diadic.left;
            }
            return CExpr_TransformOpAssign(expr);
        case TK_AND_ASSIGN:
            expr = makeassignmentnode(expr, EANDASS, tk);
            if (ENODE_IS(expr, EANDASS) && CExpr_AllBitsSet(expr->data.diadic.right)) {
                return expr->data.diadic.left;
            }
            return expr;
        case TK_XOR_ASSIGN:
            expr = makeassignmentnode(expr, EXORASS, tk);
            if (ENODE_IS(expr, EXORASS) && iszero(expr->data.diadic.right)) {
                return expr->data.diadic.left;
            }
            return CExpr_TransformOpAssign(expr);
        case TK_OR_ASSIGN:
            expr = makeassignmentnode(expr, EORASS, tk);
            if (ENODE_IS(expr, EORASS) && iszero(expr->data.diadic.right)) {
                return expr->data.diadic.left;
            }
            return CExpr_TransformOpAssign(expr);
        default:
            return expr;
    }
}
#endif

ENode* conv_assignment_expression(void) {
    return pointer_generation(assignment_expression());
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#if MWCC_ARM
// b137 0x4B41C0: whether an expression statement does anything
static Boolean CExpr_HasSideEffect(ENode* expr) {
    if (ENode_GetFlags(expr) & 0x80000) {
        return TRUE;
    }
    switch (expr->type) {
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case EMUL:
        case EDIV:
        case EMODULO:
        case EADD:
        case ESUB:
        case ESHL:
        case ESHR:
        case ELESS:
        case EGREATER:
        case ELESSEQU:
        case EGREATEREQU:
        case EEQU:
        case ENOTEQU:
        case EAND:
        case EXOR:
        case EOR:
        case ELAND:
        case ELOR:
        case EMIN:
        case EMAX:
        case EROTL:
        case EROTR:
        case EBITFIELD:
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case ETEMP:
        case EOBJACCESS:
        case E80:
            return FALSE;
        case ETYPCON:
            return IS_TYPE_VOID(expr->rtype);
        case EINDIRECT:
            expr = expr->data.monadic;
            switch (expr->type) {
                case EFUNCCALL:
                case EFUNCCALLP:
                    return TRUE;
                case ECOND:
                    return CInline_ExpressionHasSideEffect(expr);
                case ECOMMA:
                    return CInline_ExpressionHasSideEffect(expr->data.diadic.right);
            }
            return FALSE;
        case ECOMMA:
            return CInline_ExpressionHasSideEffect(expr->data.diadic.right);
        case ECOND:
            return CInline_ExpressionHasSideEffect(expr->data.cond.expr1) ||
                CInline_ExpressionHasSideEffect(expr->data.cond.expr2);
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EFORCELOAD:
        case EASS:
        case EMULASS:
        case EDIVASS:
        case EMODASS:
        case EADDASS:
        case ESUBASS:
        case ESHLASS:
        case ESHRASS:
        case EANDASS:
        case EXORASS:
        case EORASS:
        case EFUNCCALL:
        case EFUNCCALLP:
        case ENULLCHECK:
        case EPRECOMP:
        case ELABEL:
        case EMFPOINTER:
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
        case EINITTRYCATCH:
        case EINSTRUCTION:
            return TRUE;
        case ETEMPLDEP:
            return TRUE;
        case ESCOPEBEGIN:
        case ESCOPEEND:
        case EINFO:
            return FALSE;
        case ESTMT:
            return TRUE;
        default:
            CError_Internal("CExpr.c", 4464);
            return FALSE;
    }
}

// b137 0x4B42A0
void CExpr_CheckUnusedExpression(ENode* expr) {
    ENode* scan;
    ENode* funcref;
    ENodeList* arg;
    Boolean isvoidcast;

    if (copts.warn_possunwant) {
        isvoidcast = FALSE;
        scan = expr;
        while (ENODE_IS(scan, ETYPCON)) {
            if (scan == expr && scan->rtype == &stvoid) {
                isvoidcast = TRUE;
            }
            scan = scan->data.monadic;
        }
        if (ENODE_IS(scan, EEQU) && !isvoidcast) {
            CError_Warning(ERR_POSSIBLE_UNWANTED_COMPARE);
            return;
        }
    }

    if (copts.warn_no_side_effect) {
        if (!CExpr_HasSideEffect(expr)) {
            CError_Warning(ERR_EXPRESSION_NO_SIDE_EFFECT);
            return;
        }
    }

    if (copts.warn_resultnotused) {
        scan = expr;
        if (!IS_TYPE_VOID(expr->rtype)) {
            if (ENODE_IS(expr, EINDIRECT)) {
                scan = expr->data.monadic;
            }

            switch (scan->type) {
                case EFUNCCALL:
                case EFUNCCALLP:
                    funcref = scan->data.funccall.funcref;
                    if (ENODE_IS(funcref, EOBJREF) &&
                        (CClass_IsConstructor(funcref->data.objref) ||
                         scan->data.funccall.funcref->data.objref->name == asop_name_node)) {
                        break;
                    }
                    if (CMach_GetFunctionResultClass(scan->data.funccall.functype) == 1 &&
                        (arg = scan->data.funccall.args)) {
                        switch (CABI_GetStructResultArgumentIndex(scan->data.funccall.functype)) {
                            case 0:
                                break;
                            case 1:
                                if ((arg = arg->next)) {
                                    break;
                                }
                                CError_Internal("CExpr.c", 4528);
                            default:
                                CError_Internal("CExpr.c", 4529);
                        }

                        if (!ENODE_IS(arg->node, ETEMP)) {
                            break;
                        }
                    }
                    CError_Warning(ERR_RESULT_FUNCTION_CALL_NOT_USED);
                default:
                    break;
            }
        }
    }
}
#elif MWCC_PS2_SHARED
// b210 (0x51BB00) has the 3.0.1 bodies: a cast to void silences the
// compare warning, the side-effect test knows the 3.0.1 node kinds
// (EMIN/EMAX, scopes, template-dependent nodes) and looks through an
// indirection of a comma.
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts (inlined into CExpr_CheckUnusedExpression)
inline static Boolean CExpr_HasSideEffect(ENode* expr) {
    switch (expr->type) {
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case EMUL:
        case EDIV:
        case EMODULO:
        case EADD:
        case ESUB:
        case ESHL:
        case ESHR:
        case ELESS:
        case EGREATER:
        case ELESSEQU:
        case EGREATEREQU:
        case EEQU:
        case ENOTEQU:
        case EAND:
        case EXOR:
        case EOR:
        case ELAND:
        case ELOR:
        case EMIN:
        case EMAX:
        case EROTL:
        case EROTR:
        case EBITFIELD:
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case ETEMP:
        case EOBJACCESS:
            return FALSE;
        case ETYPCON:
            return IS_TYPE_VOID(expr->rtype);
        case EINDIRECT:
            switch (expr->data.monadic->type) {
                case EFUNCCALL:
                case EFUNCCALLP:
                    return TRUE;
                case ECOMMA:
                    return CInline_ExpressionHasSideEffect(expr->data.monadic->data.diadic.right);
            }
            return FALSE;
        case ECOMMA:
            return CInline_ExpressionHasSideEffect(expr->data.diadic.right);
        case ECOND:
            return CInline_ExpressionHasSideEffect(expr->data.cond.expr1) ||
                CInline_ExpressionHasSideEffect(expr->data.cond.expr2);
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EFORCELOAD:
        case EASS:
        case EMULASS:
        case EDIVASS:
        case EMODASS:
        case EADDASS:
        case ESUBASS:
        case ESHLASS:
        case ESHRASS:
        case EANDASS:
        case EXORASS:
        case EORASS:
        case EFUNCCALL:
        case EFUNCCALLP:
        case ENULLCHECK:
        case EPRECOMP:
        case ELABEL:
        case EMFPOINTER:
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
        case EINITTRYCATCH:
        case EINSTRUCTION:
            return TRUE;
        case ESCOPEBEGIN:
        case ESCOPEEND:
        case ETEMPLDEP:
            return TRUE;
        default:
            CError_Internal("CExpr.c", CError_B145_LINE(8337));
            return FALSE;
    }
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
void CExpr_CheckUnusedExpression(ENode* expr) {
    ENode* scan;
    ENodeList* arg;
    Boolean isvoidcast;

    if (copts.warn_possunwant) {
        isvoidcast = FALSE;
        scan = expr;
        while (ENODE_IS(scan, ETYPCON)) {
            if (scan == expr && scan->rtype == &stvoid) {
                isvoidcast = TRUE;
            }
            scan = scan->data.monadic;
        }
        if (ENODE_IS(scan, EEQU) && !isvoidcast) {
            CError_Warning(ERR_POSSIBLE_UNWANTED_COMPARE);
            return;
        }
    }

    if (copts.warn_no_side_effect) {
        if (!CExpr_HasSideEffect(expr)) {
            CError_Warning(ERR_EXPRESSION_NO_SIDE_EFFECT);
            return;
        }
    }

    if (copts.warn_resultnotused) {
        scan = expr;
        if (!IS_TYPE_VOID(expr->rtype)) {
            if (ENODE_IS(expr, EINDIRECT)) {
                scan = expr->data.monadic;
            }

            switch (scan->type) {
                case EFUNCCALL:
                case EFUNCCALLP:
                    if (ENODE_IS(scan->data.funccall.funcref, EOBJREF) &&
                        scan->data.funccall.funcref->data.objref->name == asop_name_node) {
                        break;
                    }
                    if (CMach_GetFunctionResultClass(scan->data.funccall.functype) == 1 &&
                        (arg = scan->data.funccall.args)) {
                        switch (CABI_GetStructResultArgumentIndex(scan->data.funccall.functype)) {
                            case 0:
                                break;
                            case 1:
                                if ((arg = arg->next)) {
                                    break;
                                }
                                CError_Internal("CExpr.c", CError_B145_LINE(8398));
                            default:
                                CError_Internal("CExpr.c", CError_B145_LINE(8399));
                        }

                        if (!ENODE_IS(arg->node, ETEMP)) {
                            break;
                        }
                    }
                    CError_Warning(ERR_RESULT_FUNCTION_CALL_NOT_USED);
                default:
                    break;
            }
        }
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#else
    static Boolean CExpr_HasSideEffect(ENode* expr) {
        switch (expr->type) {
            case EMONMIN:
            case EBINNOT:
            case ELOGNOT:
            case EMUL:
            case EDIV:
            case EMODULO:
            case EADD:
            case ESUB:
            case ESHL:
            case ESHR:
            case ELESS:
            case EGREATER:
            case ELESSEQU:
            case EGREATEREQU:
            case EEQU:
            case ENOTEQU:
            case EAND:
            case EXOR:
            case EOR:
            case ELAND:
            case ELOR:
#if MWCC_OLD_LATE
            case EMIN:
            case EMAX:
#endif
            case EROTL:
            case EROTR:
            case EBITFIELD:
            case EINTCONST:
            case EFLOATCONST:
            case ESTRINGCONST:
            case EOBJREF:
            case ETEMP:
            case EARGOBJ:
            case ELOCOBJ:
#if !MWCCPSP // not a 3.0.1 node kind
            case EOBJLIST:
#endif
            case EMEMBER:
#if !MWCCPSP // not a 3.0.1 node kind
#if !MWCC_OLD
            case EVECTOR128CONST:
#endif
#endif
                return FALSE;
            case ETYPCON:
                return IS_TYPE_VOID(expr->rtype);
            case EINDIRECT:
                switch (expr->data.monadic->type) {
                    case EFUNCCALL:
                    case EFUNCCALLP:
                        return TRUE;
                    default:
                        return FALSE;
                }
            case ECOMMA:
                return CInline_ExpressionHasSideEffect(expr->data.diadic.right);
            case ECOND:
                return CInline_ExpressionHasSideEffect(expr->data.cond.expr1) ||
                    CInline_ExpressionHasSideEffect(expr->data.cond.expr2);
            case EPOSTINC:
            case EPOSTDEC:
            case EPREINC:
            case EPREDEC:
            case EFORCELOAD:
            case EASS:
            case EMULASS:
            case EDIVASS:
            case EMODASS:
            case EADDASS:
            case ESUBASS:
            case ESHLASS:
            case ESHRASS:
            case EANDASS:
            case EXORASS:
            case EORASS:
            case EFUNCCALL:
            case EFUNCCALLP:
            case EMFPOINTER:
            case ENULLCHECK:
            case EPRECOMP:
            case ELABEL:
            case ENEWEXCEPTION:
            case ENEWEXCEPTIONARRAY:
            case EINITTRYCATCH:
            case EINSTRUCTION:
                return TRUE;
            case EMULV:
            case EADDV:
            case ESUBV:
            case EPMODULO:
            case EBCLR:
            case EBTST:
            case EBSET:
            case ESETCONST:
            case ETEMPLDEP:
#if !MWCC_OLD
            case EDEFINE:
            case EREUSE:
            case EASSBLK:
#endif
            default:
                CError_FATAL(7063);
                return FALSE;
        }
    }
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1267)
#endif
#endif
    void CExpr_CheckUnusedExpression(ENode* expr) {
        ENode* scan;
        ENodeList* arg;

        if (copts.warn_possunwant) {
            scan = expr;
            while (ENODE_IS(scan, ETYPCON)) {
                scan = scan->data.monadic;
            }
            if (ENODE_IS(scan, EEQU)) {
                CError_Warning(ERR_POSSIBLE_UNWANTED_COMPARE);
                return;
            }
        }

        if (copts.warn_no_side_effect) {
            if (!CExpr_HasSideEffect(expr)) {
                CError_Warning(ERR_EXPRESSION_NO_SIDE_EFFECT);
                return;
            }
        }

        if (copts.warn_resultnotused) {
            scan = expr;
            if (!IS_TYPE_VOID(expr->rtype)) {
                if (ENODE_IS(expr, EINDIRECT)) {
                    scan = expr->data.monadic;
                }

                switch (scan->type) {
                    case EFUNCCALL:
                    case EFUNCCALLP:
                        if (ENODE_IS(scan->data.funccall.funcref, EOBJREF) &&
                            scan->data.funccall.funcref->data.objref->name == asop_name_node) {
                            break;
                        }
                        if (CMach_GetFunctionResultClass(scan->data.funccall.functype) == 1 &&
                            (arg = scan->data.funccall.args)) {
                            switch (
                                CABI_GetStructResultArgumentIndex(scan->data.funccall.functype)) {
                                case 0:
                                    break;
                                case 1:
                                    if ((arg = arg->next)) {
                                        break;
                                    }
                                    CError_FATAL(7117);
                                default:
                                    CError_FATAL(7118);
                            }

                            if (!ENODE_IS(arg->node, ETEMP)) {
                                break;
                            }
                        }
                        CError_Warning(ERR_RESULT_FUNCTION_CALL_NOT_USED);
                    default:
                        break;
                }
            }
        }
    }
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts (s_expression301 too)
// 0x50D1E0: commas stay operands in inline assembly; template-dependent
// operands make a dependent expression. 3.0.1 inlines it into expression.
inline static ENode* s_expression301(void) {
    ENode* left;
    ENode* right;
    Conversion conv;

    left = assignment_expression();
    if (tk == ',' && in_assembler) {
        return left;
    }
    while (tk == ',') {
        tk = lex();
        right = assignment_expression();
        if (CTemplTool_IsTemplDepExpr(left) || CTemplTool_IsTemplDepExpr(right)) {
            left = CTempl_MakeTemplDepExpr(left, ECOMMA, right);
            continue;
        }
        left = CExpr_RewriteConst(pointer_generation2(left));
        right = CExpr_RewriteConst(pointer_generation2(right));
        if (copts.cplusplus && CExpr_CheckOperator(',', left, right, &conv)) {
            CError_ASSERT(8425, left = conv.expression);
        } else {
            CExpr_CheckUnusedExpression(left);
            left = makecommaexpression(left, right);
            left->rtype = right->rtype;
        }
    }
    return left;
}
#endif
#if MWCCPSP

#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
ENode* s_expression(void) {
    ENode* left;
    ENode* right;
    Conversion conv;
#if MWCCPSP

#endif
#if MWCCPSP
    // same as s_expression301; a call to the inline copy changes the block layout
    left = assignment_expression();
    if (tk == ',' && in_assembler) {
        return left;
    }
    while (tk == ',') {
        tk = lex();
        right = assignment_expression();
        if (CTemplTool_IsTemplDepExpr(left) || CTemplTool_IsTemplDepExpr(right)) {
            left = CTempl_MakeTemplDepExpr(left, ECOMMA, right);
            continue;
        }
        left = CExpr_RewriteConst(pointer_generation2(left));
        right = CExpr_RewriteConst(pointer_generation2(right));
        if (copts.cplusplus && CExpr_CheckOperator(',', left, right, &conv)) {
            CError_ASSERT(8425, left = conv.expression);
        } else {
            CExpr_CheckUnusedExpression(left);
            left = makecommaexpression(left, right);
            left->rtype = right->rtype;
        }
    }
    return left;
#endif

    left = assignment_expression();
    while (tk == ',') {
        left = pointer_generation(left);
        tk = lex();
        right = pointer_generation(assignment_expression());

        if (copts.cplusplus && CExpr_CheckOperator(',', left, right, &conv)) {
#if OLD_IS(OLD_233)
            CError_ASSERT(6581, left = conv.expression);
#else
            CError_ASSERT(7150, left = conv.expression);
#endif
        } else {
            CExpr_CheckUnusedExpression(left);
            left = makecommaexpression(left, right);
            left->rtype = right->rtype;
        }
    }

    return left;
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

ENode* expression(void) {
#if MWCCPSP
    return pointer_generation(s_expression301());
#else
    return pointer_generation(s_expression());
#endif
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

CInt64 CExpr_IntegralConstExprType(Type** tint) {
    ENode* expr;

    expr = pointer_generation(conditional_expression());
    if (ENODE_IS(expr, EINTCONST)) {
        switch (expr->rtype->type) {
            case TYPEINT:
                *tint = expr->rtype;
                return expr->data.intval;
            case TYPEENUM:
                *tint = TYPE_ENUM(expr->rtype)->enumtype;
                return expr->data.intval;
            default:
                break;
        }
    }

    CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
    *tint = TYPE(&stchar);
    return cint64_zero;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-7)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1290)
#endif
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -5 // b119 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3846 // b137 asserts
#endif
#undef CError_B87_SHIFT
#define CError_B87_SHIFT -1 // b87 asserts
ENode* CExpr_IntegralConstOrDepExpr(void) {
    ENode* expr;

    expr = pointer_generation(conditional_expression());
    if (ENODE_IS(expr, EINTCONST)) {
        switch (expr->rtype->type) {
            case TYPEINT:
                return expr;
            case TYPEENUM:
                expr->rtype = TYPE_ENUM(expr->rtype)->enumtype;
                return expr;
            default:
#if MWCCPSP
                CError_FATAL(8521);
#else
#if OLD_IS(OLD_233)
                CError_FATAL(6647);
#else
                CError_FATAL(7216);
#endif
#endif
        }
    }

    if (CTemplTool_IsTemplateArgumentDependentExpression(expr)) {
        return expr;
    }

    CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
    expr = nullnode();
    expr->rtype = TYPE(&stchar);
    return expr;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B87_SHIFT
#define CError_B87_SHIFT 0
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

CInt64 CExpr_IntegralConstExpr(void) {
    Type* throwaway;
    return CExpr_IntegralConstExprType(&throwaway);
}

#if MWCC_ARM
// b137 0x4B45D0: an assignment not in parentheses (flag 8, set with -gccext), or an object's
// address, as a condition
void CExpr_CheckUnwantedAssignment(ENode* expr) {
    if (copts.warn_possunwant) {
        if (ENODE_IS(expr, EASS) && !(ENode_GetFlags(expr) & 8)) {
            CError_Warning(ERR_POSSIBLE_UNWANTED_ASSIGNMENT);
            return;
        }
        if (ENODE_IS(expr, EOBJREF)) {
            CError_Warning(0x1BE);
        }
    }
}
#else
void CExpr_CheckUnwantedAssignment(ENode* expr) {
    if (copts.warn_possunwant) {
        if (ENODE_IS(expr, EASS) && !(expr->flags & ENODE_FLAG_PARENS)) {
            CError_Warning(ERR_POSSIBLE_UNWANTED_ASSIGNMENT);
        }
    }
}
#endif
#if MWCCPSP

#endif
#if MWCC_PS2_SHARED
// b210 0x51B360 (b219 0x50CCC0): 3.0.1's version also takes an address plus
// or minus an integer constant
Boolean func_0050CCC0(Object** objptr, CInt64* valptr) {
    CInt64 val;
    ENode* expr;
    ENode* cnode;
    ENode* addr;
    Boolean neg;

    if (objptr) {
        *objptr = NULL;
    }
    val = cint64_zero;
    *valptr = val;

    expr = CExpr_RewriteConst(pointer_generation2(assignment_expression()));
    neg = FALSE;
    cnode = addr = NULL;
    switch (expr->type) {
        case EINTCONST:
            cnode = expr;
            break;
        case EINDIRECT:
        case EOBJREF:
        case EMEMBER:
            addr = expr;
            break;
        case ESUB:
            neg = TRUE;
        case EADD:
            if (!ENODE_IS(expr->data.diadic.left, EINTCONST) &&
                !ENODE_IS(expr->data.diadic.right, EINTCONST)) {
                CError_Error(0x14A);
            }
            if (ENODE_IS(expr->data.diadic.right, EINTCONST)) {
                cnode = expr->data.diadic.right;
                addr = expr->data.diadic.left;
            } else {
                if (neg) {
                    CError_Error(0x14B);
                }
                addr = expr->data.diadic.right;
                cnode = expr->data.diadic.left;
            }
            break;
        default:
            CError_Error(0x149);
            break;
    }

    if (cnode) {
        if (neg) {
            *valptr = CInt64_Neg(cnode->data.intval);
        } else {
            *valptr = cnode->data.intval;
        }
        if (!addr) {
            return TRUE;
        }
    }

    if (objptr && addr) {
        switch (addr->type) {
            case EINDIRECT:
                if (CInit_RelocInitCheck(addr->data.monadic, objptr, &val, TRUE)) {
                    *valptr = CInt64_Add(*valptr, val);
                    return TRUE;
                }
                break;
            case EOBJREF:
                *objptr = addr->data.objref;
                while ((*objptr)->datatype == DALIAS) {
                    *objptr = (*objptr)->u.alias.object;
                }
                return TRUE;
            case EMEMBER:
                if (addr->data.objaccess.list->object->otype == OT_OBJECT) {
                    if (addr->data.objaccess.list->next &&
                        addr->data.objaccess.list->next->object->otype == OT_OBJECT) {
                        CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                    }
                    *objptr = OBJECT(addr->data.objaccess.list->object);
                    while ((*objptr)->datatype == DALIAS) {
                        *objptr = (*objptr)->u.alias.object;
                    }
                    return TRUE;
                }
                break;
        }
    }

    CError_Error(ERR_ILLEGAL_ADDRESSING_MODE);
    return FALSE;
}
#elif MWCCPSP
// 0x50CCC0: an inline assembler operand: an object (objptr, if allowed) and a
// constant, as obj, obj + c, c + obj or obj - c
Boolean func_0050CCC0(Object** objptr, CInt64* valptr) {
    ENode* expr;
    ENode* addr;
    ENode* cnst;
    Boolean negate;
    CInt64 offset;
    NameSpaceObjectList* list;

    if (objptr) {
        *objptr = NULL;
    }
    offset = cint64_zero;
    *valptr = cint64_zero;
    expr = CExpr_RewriteConst(pointer_generation2(assignment_expression()));
    addr = NULL;
    cnst = NULL;
    negate = FALSE;
    switch (expr->type) {
        case EINDIRECT:
        case EOBJREF:
        case EOBJACCESS:
            addr = expr;
            break;
        case EINTCONST:
            cnst = expr;
            break;
        case ESUB:
            negate = TRUE;
        case EADD:
            if (!ENODE_IS(expr->data.diadic.left, EINTCONST) &&
                !ENODE_IS(expr->data.diadic.right, EINTCONST)) {
                CError_Error(330); // 3.0.1 message
            }
            if (ENODE_IS(expr->data.diadic.right, EINTCONST)) {
                addr = expr->data.diadic.left;
                cnst = expr->data.diadic.right;
            } else {
                if (negate) {
                    CError_Error(331); // 3.0.1 message
                }
                addr = expr->data.diadic.right;
                cnst = expr->data.diadic.left;
            }
            break;
        default:
            CError_Error(329); // 3.0.1 message
            break;
    }
    if (cnst) {
        *valptr = negate ? CInt64_Neg(cnst->data.intval) : cnst->data.intval;
        if (!addr) {
            return TRUE;
        }
    }
    if (objptr && addr) {
        switch (addr->type) {
            case EINDIRECT:
                if (CInit_RelocInitCheck(addr->data.monadic, objptr, &offset, TRUE)) {
                    *valptr = CInt64_Add(*valptr, offset);
                    return TRUE;
                }
                break;
            case EOBJREF:
                *objptr = addr->data.objref;
                while ((*objptr)->datatype == DALIAS) {
                    *objptr = (*objptr)->u.alias.object;
                }
                return TRUE;
            case EOBJACCESS:
                list = addr->data.objaccess.list;
                if (list->object->otype != OT_OBJECT) {
                    break;
                }
                if (list->next && list->next->object->otype == OT_OBJECT) {
                    CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                }
                *objptr = OBJECT(addr->data.objaccess.list->object);
                while ((*objptr)->datatype == DALIAS) {
                    *objptr = (*objptr)->u.alias.object;
                }
                return TRUE;
        }
    }
    CError_Error(ERR_ILLEGAL_ADDRESSING_MODE);
    return FALSE;
}
#endif

Boolean CExpr_ParseAsmExpr(Object** objptr, CInt64* valptr) {
    ENode* expr;

    if (objptr) {
        *objptr = NULL;
    }
    *valptr = cint64_zero;

    expr = pointer_generation(assignment_expression());
    if (ENODE_IS(expr, EINTCONST)) {
        *valptr = expr->data.intval;
        return TRUE;
    }

    if (objptr) {
        switch (expr->type) {
            case EINDIRECT:
                if (CInit_RelocInitCheck(expr->data.monadic, objptr, valptr, TRUE)) {
                    return TRUE;
                }
                break;
            case EOBJREF:
                *objptr = expr->data.objref;
                while ((*objptr)->datatype == DALIAS) {
                    *objptr = (*objptr)->u.alias.object;
                }
                return TRUE;
            case EMEMBER:
                if (expr->data.emember->list->object->otype == OT_OBJECT) {
                    if (expr->data.emember->list->next &&
                        expr->data.emember->list->next->object->otype == OT_OBJECT) {
                        CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                    }
                    *objptr = OBJECT(expr->data.emember->list->object);
                    while ((*objptr)->datatype == DALIAS) {
                        *objptr = (*objptr)->u.alias.object;
                    }
                    return TRUE;
                }
                break;
            case EOBJLIST:
                CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                return FALSE;
            default:
                break;
        }
    }

    CError_Error(ERR_ILLEGAL_ADDRESSING_MODE);
    return FALSE;
}
