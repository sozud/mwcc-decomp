#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/IrOptimizer.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroLoopVector.h"
#include "compiler/IroUtil.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"

extern Boolean func_004323D0(CInt64 value); // CodeGen.c: fits an immediate
extern Boolean func_005575F0(Object* obj); // IRO_IsRegable

// 0x4C47F0: the back end's vector-operand check (none on the PSP)
Boolean func_004C47F0(IROLinear* linear) {
    return TRUE;
}

#if MWCC_CORE != MWCC_CORE_B52
IROLinear* func_004C46C0(IROLinear* target, IROLinear* sum, Boolean* inLeft) {
    IROLinear* left;
    IROLinear* right;
    IROLinear* inner;
    Boolean subInLeft;

    left = sum->u.diadic.left;
    right = sum->u.diadic.right;
    if (sum->nodetype == EADD || sum->nodetype == ESUB) {
        inner = left;
        while (IS_LINEAR_MONADIC(inner, ETYPCON)) {
            inner = inner->u.monadic;
        }

        if (IS_LINEAR_MONADIC(inner, EINDIRECT) &&
            (inner->u.monadic->flags & IROLF_LoopInvariant) &&
            IRO_ExprsSame(target, inner)) {
            *inLeft = TRUE;
            return left;
        }

        if (IS_LINEAR_DIADIC_2(inner, EADD, ESUB)) {
            if ((inner = func_004C46C0(target, inner, &subInLeft))) {
                *inLeft = TRUE;
                return inner;
            }
        }
    }

    *inLeft = FALSE;
    if (sum->nodetype == EADD) {
        inner = right;
        while (IS_LINEAR_MONADIC(inner, ETYPCON)) {
            inner = inner->u.monadic;
        }

        if (IS_LINEAR_MONADIC(inner, EINDIRECT) &&
            (inner->u.monadic->flags & IROLF_LoopInvariant) &&
            IRO_ExprsSame(target, inner)) {
            return right;
        }

        if (IS_LINEAR_DIADIC_2(inner, EADD, ESUB)) {
            if ((inner = func_004C46C0(target, inner, &subInLeft))) {
                return inner;
            }
        }
    }

    return NULL;
}
#endif

static inline Boolean SameType301(Type* a, Type* b) {
    return a == b || IRO_TypesEqual(a, b);
}

static inline Boolean IsAddOrSub(IROLinear* nd) {
    return nd->type == IROLinearOp2Arg && (nd->nodetype == EADD || nd->nodetype == ESUB);
}

// 0x4C4590: target = target + ... sums put target's addend first (2.4.7's
// ReorderOperandsForReductionPattern)
void func_004C4590(IROLinear* target, IROLinear* sum) {
    IROLinear* left = sum->u.diadic.left;
    IROLinear* right = sum->u.diadic.right;
    IROLinear* addend;
    IROLinear* swap;
    IROList list;
    Boolean inLeft;

    if (sum->nodetype != EADD) {
        return;
    }
    if (!(addend = func_004C46C0(target, sum, &inLeft)) || addend == left) {
        return;
    }
    if (inLeft && IsAddOrSub(left) && SameType301(addend->rtype, right->rtype)) {
        swap = left;
        sum->u.diadic.left = right;
        left = right;
        sum->u.diadic.right = swap;
        right = swap;
        inLeft = FALSE;
    }
    if (!inLeft && IsAddOrSub(right) && SameType301(addend->rtype, left->rtype)) {
        IRO_InitList(&list);
        IRO_DuplicateExpr(left, &list);
        IRO_NopOut(left);
        IRO_PasteAfter(list.head, list.tail, addend);
        if (IRO_LocateFather_Cut_And_Paste_Without_Nopping(addend, list.tail)) {
            IRO_InitList(&list);
            IRO_DuplicateExpr(addend, &list);
            IRO_NopOut(addend);
            IRO_Paste(list.head, list.tail, sum);
            sum->u.diadic.left = list.tail;
        }
    }
}

// a narrowing integer conversion of the same kind is looked through
static inline IROLinear* NarrowedValue(IROLinear* right) {
    IROLinear* inner;

    if (right->type == IROLinearOp1Arg && right->nodetype == ETYPCON) {
        inner = right->u.monadic;
#if MWCC_CORE == MWCC_CORE_B52
        if (right->rtype->type == inner->rtype->type &&
            right->rtype->type == TYPEINT &&
            TYPE_INTEGRAL(right->rtype)->integral < IT_17 &&
            right->rtype->size < inner->rtype->size) {
#else
        if (right->rtype->type == inner->rtype->type &&
            right->rtype->type == TYPEINT &&
            TYPE_INTEGRAL(right->rtype)->integral < IT_17 &&
            right->rtype->size < inner->rtype->size) {
#endif
            return inner;
        }
    }
    return right;
}

static inline Boolean IsInvariantIndirect(IROLinear* nd) {
#if MWCC_CORE == MWCC_CORE_B52
    return nd->type == IROLinearOp1Arg &&
        nd->nodetype == EINDIRECT &&
        (nd->u.monadic->flags & IROLF_LoopInvariant);
#else
    return nd->type == IROLinearOp1Arg &&
        nd->nodetype == EINDIRECT &&
        (nd->u.monadic->flags & IROLF_LoopInvariant);
#endif
}

static inline Boolean IsReductionOp(IROLinear* nd) {
    return nd->type == IROLinearOp2Arg &&
#if MWCC_CORE == MWCC_CORE_B52
        (nd->nodetype == EADD ||
         nd->nodetype == ESUB ||
         nd->nodetype == EMUL ||
         nd->nodetype == EDIV);
#else
        (nd->nodetype == EADD ||
         nd->nodetype == ESUB ||
         nd->nodetype == EMUL ||
         nd->nodetype == EDIV);
#endif
}

// 0x4C43C0: an assignment that accumulates into an invariant place (*p = *p +
// x, *p += x): the back end's reduction candidate test (IRO_Hook10; 2.4.7's
// IsAssignmentReductionCandidate)
Boolean func_004C43C0(IROLinear* nd) {
    IROLinear* left;
    IROLinear* right;
    IROLinear* operand;

    if (nd->type != IROLinearOp2Arg) {
        return FALSE;
    }
    if (nd->nodetype == EASS) {
        left = nd->u.diadic.left;
        right = nd->u.diadic.right;
        if (!IsInvariantIndirect(left)) {
            return FALSE;
        }
        right = NarrowedValue(right);
        if (!IsAddOrSub(right)) {
            return FALSE;
        }
        func_004C4590(left, right);
        operand = right->u.diadic.left;
        if (operand->type == IROLinearOp1Arg && operand->nodetype == ETYPCON) {
            operand = operand->u.monadic;
        }
#if MWCC_CORE == MWCC_CORE_B52
        return IsInvariantIndirect(operand) &&
            IRO_ExprsSame(left, operand) &&
            IsReductionOp(right->u.diadic.right);
#else
        return IsInvariantIndirect(operand) &&
            IRO_ExprsSame(left, operand) &&
            IsReductionOp(right->u.diadic.right);
#endif
    }
    if (nd->nodetype == EADDASS || nd->nodetype == ESUBASS) {
        right = NarrowedValue(nd->u.diadic.right);
        return IsInvariantIndirect(nd->u.diadic.left) && IsReductionOp(right);
    }
    return FALSE;
}

// 3.0.1 (0x4C40B0): a new table between IsSubableOp and AssignmentOp in
// IRO_Setup's order; TRUE for the pure arithmetic operators (unary minus,
// ~, !, * / % + - << >>, & ^ |, min/max). Name not known.
Boolean IRO_IsArithmeticOp[IRO_MAXEXPR];

void IRO_InitializeIsArithmeticOpArray(void) {
    int i;

    for (i = 0; i < IRO_MAXEXPR; i++) {
        IRO_IsArithmeticOp[i] = FALSE;
    }

    IRO_IsArithmeticOp[EPOSTINC] = FALSE;
    IRO_IsArithmeticOp[EPOSTDEC] = FALSE;
    IRO_IsArithmeticOp[EPREINC] = FALSE;
    IRO_IsArithmeticOp[EPREDEC] = FALSE;
    IRO_IsArithmeticOp[EINDIRECT] = FALSE;
    IRO_IsArithmeticOp[EMONMIN] = TRUE;
    IRO_IsArithmeticOp[EBINNOT] = TRUE;
    IRO_IsArithmeticOp[ELOGNOT] = TRUE;
    IRO_IsArithmeticOp[EFORCELOAD] = FALSE;
    IRO_IsArithmeticOp[EMUL] = TRUE;
    IRO_IsArithmeticOp[EMULV] = TRUE;
    IRO_IsArithmeticOp[EDIV] = TRUE;
    IRO_IsArithmeticOp[EMODULO] = TRUE;
    IRO_IsArithmeticOp[EADDV] = TRUE;
    IRO_IsArithmeticOp[ESUBV] = TRUE;
    IRO_IsArithmeticOp[EADD] = TRUE;
    IRO_IsArithmeticOp[ESUB] = TRUE;
    IRO_IsArithmeticOp[ESHL] = TRUE;
    IRO_IsArithmeticOp[ESHR] = TRUE;
    IRO_IsArithmeticOp[ELESS] = FALSE;
    IRO_IsArithmeticOp[EGREATER] = FALSE;
    IRO_IsArithmeticOp[ELESSEQU] = FALSE;
    IRO_IsArithmeticOp[EGREATEREQU] = FALSE;
    IRO_IsArithmeticOp[EEQU] = FALSE;
    IRO_IsArithmeticOp[ENOTEQU] = FALSE;
    IRO_IsArithmeticOp[EAND] = TRUE;
    IRO_IsArithmeticOp[EXOR] = TRUE;
    IRO_IsArithmeticOp[EOR] = TRUE;
    IRO_IsArithmeticOp[ELAND] = FALSE;
    IRO_IsArithmeticOp[ELOR] = FALSE;
    IRO_IsArithmeticOp[EASS] = FALSE;
    IRO_IsArithmeticOp[EMULASS] = FALSE;
    IRO_IsArithmeticOp[EDIVASS] = FALSE;
    IRO_IsArithmeticOp[EMODASS] = FALSE;
    IRO_IsArithmeticOp[EADDASS] = FALSE;
    IRO_IsArithmeticOp[ESUBASS] = FALSE;
    IRO_IsArithmeticOp[ESHLASS] = FALSE;
    IRO_IsArithmeticOp[ESHRASS] = FALSE;
    IRO_IsArithmeticOp[EANDASS] = FALSE;
    IRO_IsArithmeticOp[EXORASS] = FALSE;
    IRO_IsArithmeticOp[EORASS] = FALSE;
    IRO_IsArithmeticOp[ECOMMA] = FALSE;
    IRO_IsArithmeticOp[EMIN] = TRUE;
    IRO_IsArithmeticOp[EMAX] = TRUE;
    IRO_IsArithmeticOp[EPMODULO] = FALSE;
    IRO_IsArithmeticOp[EROTL] = FALSE;
    IRO_IsArithmeticOp[EROTR] = FALSE;
    IRO_IsArithmeticOp[EBCLR] = FALSE;
    IRO_IsArithmeticOp[EBTST] = FALSE;
    IRO_IsArithmeticOp[EBSET] = FALSE;
    IRO_IsArithmeticOp[ETYPCON] = FALSE;
    IRO_IsArithmeticOp[EBITFIELD] = FALSE;
    IRO_IsArithmeticOp[EINTCONST] = FALSE;
    IRO_IsArithmeticOp[EFLOATCONST] = FALSE;
    IRO_IsArithmeticOp[ESTRINGCONST] = FALSE;
    IRO_IsArithmeticOp[ECOND] = FALSE;
    IRO_IsArithmeticOp[EFUNCCALL] = FALSE;
    IRO_IsArithmeticOp[EFUNCCALLP] = FALSE;
    IRO_IsArithmeticOp[EOBJREF] = FALSE;
    IRO_IsArithmeticOp[ENULLCHECK] = FALSE;
    IRO_IsArithmeticOp[EPRECOMP] = FALSE;
    IRO_IsArithmeticOp[ELABEL] = FALSE;
    IRO_IsArithmeticOp[ESCOPEBEGIN] = FALSE;
    IRO_IsArithmeticOp[ESCOPEEND] = FALSE;
    IRO_IsArithmeticOp[EMFPOINTER] = FALSE;
    IRO_IsArithmeticOp[ETEMP] = FALSE;
    IRO_IsArithmeticOp[ELOCOBJ] = FALSE;
    IRO_IsArithmeticOp[EARGOBJ] = FALSE;
    IRO_IsArithmeticOp[ESETCONST] = FALSE;
    IRO_IsArithmeticOp[ENEWEXCEPTION] = FALSE;
    IRO_IsArithmeticOp[ENEWEXCEPTIONARRAY] = FALSE;
    IRO_IsArithmeticOp[EINITTRYCATCH] = FALSE;
    IRO_IsArithmeticOp[EOBJACCESS] = FALSE;
    IRO_IsArithmeticOp[ETEMPLDEP] = FALSE;
    IRO_IsArithmeticOp[EPOINTERSTAR] = FALSE;
    IRO_IsArithmeticOp[EDOTSTAR] = FALSE;
    IRO_IsArithmeticOp[ECTORINIT] = FALSE;
    IRO_IsArithmeticOp[ESTMT] = FALSE;
    IRO_IsArithmeticOp[EINSTRUCTION] = FALSE;
    IRO_IsArithmeticOp[EDEFINE] = FALSE;
    IRO_IsArithmeticOp[EREUSE] = FALSE;
    IRO_IsArithmeticOp[EASSBLK] = FALSE;
    IRO_IsArithmeticOp[ECONDASS] = FALSE;
}

// The back end's default IsAddressMultiply hook (0x4C40A0).
Boolean IRO_DefaultIsAddressMultiply(IROLinear* linear) {
    return FALSE;
}

// a register local
static inline Boolean IsRegisterLocal(Object* obj) {
    return obj->datatype == DLOCAL && obj->u.var.info && !obj->u.var.info->noregister;
}

// 0x4C3EC0: the back end's subable expression test (IRO_Hook0)
Boolean func_004C3EC0(IROLinear* nd) {
    IROLinear* x;
    Object* obj;
    ENodeType op;

    switch (nd->type) {
        case IROLinearOperand:
#if MWCC_CORE == MWCC_CORE_B52
            if (nd->u.node &&
                nd->u.node->type == EOBJREF &&
                IRO_Hook12 &&
#else
            if (nd->u.node &&
                nd->u.node->type == EOBJREF &&
                IRO_Hook12 &&
#endif
                ((Boolean (*)(ENode*))IRO_Hook12)(nd->u.node)) {
                return TRUE;
            }
            if (!copts.opt_pulloutconstants) {
                return FALSE;
            }
            if (IRO_IsIntConstant(nd) && func_004323D0(nd->u.node->data.intval)) {
                return TRUE;
            }
            if (IRO_IsFloatConstant(nd)) {
                return TRUE;
            }
            return FALSE;
        case IROLinearOp1Arg:
            op = nd->nodetype;
            if (IRO_IsArithmeticOp[op]) {
                return TRUE;
            }
            if (op == EINDIRECT && !(nd->flags & IROLF_Assigned)) {
                if (nd->flags & IROLF_Ind) {
                    x = nd->u.monadic;
#if MWCC_CORE == MWCC_CORE_B52
                    if (x->type == IROLinearOperand &&
                        x->u.node->type == EOBJREF &&
#else
                    if (x->type == IROLinearOperand &&
                        x->u.node->type == EOBJREF &&
#endif
                        IsRegisterLocal(x->u.node->data.objref)) {
                        return FALSE;
                    }
                    return TRUE;
                }
                if (!IRO_IsVariable(nd)) {
                    return TRUE;
                }
                return !func_005575F0(nd->u.monadic->u.node->data.objref);
            }
#if MWCC_CORE == MWCC_CORE_B52
            if (op == ETYPCON &&
                nd->rtype->type == TYPEINT &&
                TYPE_INTEGRAL(nd->rtype)->integral < IT_17 &&
#else
            if (op == ETYPCON &&
                nd->rtype->type == TYPEINT &&
                TYPE_INTEGRAL(nd->rtype)->integral < IT_17 &&
#endif
                nd->rtype->size >= nd->u.monadic->rtype->size) {
                return TRUE;
            }
            return FALSE;
        case IROLinearOp2Arg:
#if MWCC_CORE == MWCC_CORE_B52
            if ((nd->nodetype == EADD || nd->nodetype == ESUB) &&
                IRO_IsConstant(nd->u.diadic.right)) {
#else
            if ((nd->nodetype == EADD || nd->nodetype == ESUB) &&
                IRO_IsConstant(nd->u.diadic.right)) {
#endif
                obj = IRO_IsVariable(nd->u.diadic.left);
                if (obj && obj->datatype == DLOCAL) {
                    if (obj->u.var.info && !obj->u.var.info->noregister) {
                        return FALSE;
                    }
                } else if (nd->u.diadic.left->type == IROLinearOperand &&
#if MWCCPS2 && MWCCPS2_BUILD < 198 // b145: only an object that is not a local
                           nd->u.diadic.left->u.node->type == EOBJREF &&
                           nd->u.diadic.left->u.node->data.objref &&
                           nd->u.diadic.left->u.node->data.objref->datatype != DLOCAL) {
#else
                           nd->u.diadic.left->u.node->type == EOBJREF) {
#endif
                    return FALSE;
                }
            }
            return IRO_IsArithmeticOp[nd->nodetype];
        default:
            return FALSE;
    }
}
