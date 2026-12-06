#include "compiler/mwcc_core.h"
#include "compiler/IroSubable.h"
#if MWCCPSP
#include "compiler/IroVars.h"
#endif
#include "compiler/IroLinearForm.h"
#include "compiler/IroPropagate.h"
#include "compiler/IroUtil.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#if MWCC_OLD
#if !MWCC_OLD_LATE
#include "compiler/CParser.h"
#endif
#endif

#if MWCCPSP // 3.0.1's IRO_ExprsSameSemantically (IroSimplifyIfThenElse.c) reads it
Boolean IsSubableOp[IRO_MAXEXPR];
#else
static Boolean IsSubableOp[MAXEXPR];
#endif

#if MWCCPSP // 3.0.1 entries, generated from the original's stores
void IRO_InitializeIsSubableOpArray(void) {
    int i;

    for (i = 0; i < IRO_MAXEXPR; i++) {
        IsSubableOp[i] = FALSE;
    }

    IsSubableOp[EPOSTINC] = FALSE;
    IsSubableOp[EPOSTDEC] = FALSE;
    IsSubableOp[EPREINC] = FALSE;
    IsSubableOp[EPREDEC] = FALSE;
    IsSubableOp[EINDIRECT] = FALSE;
    IsSubableOp[EMONMIN] = FALSE;
    IsSubableOp[EBINNOT] = FALSE;
    IsSubableOp[ELOGNOT] = FALSE;
    IsSubableOp[EFORCELOAD] = FALSE;
    IsSubableOp[EMUL] = TRUE;
    IsSubableOp[EMULV] = TRUE;
    IsSubableOp[EDIV] = FALSE;
    IsSubableOp[EMODULO] = FALSE;
    IsSubableOp[EADDV] = TRUE;
    IsSubableOp[ESUBV] = FALSE;
    IsSubableOp[EADD] = TRUE;
    IsSubableOp[ESUB] = FALSE;
    IsSubableOp[ESHL] = FALSE;
    IsSubableOp[ESHR] = FALSE;
    IsSubableOp[ELESS] = FALSE;
    IsSubableOp[EGREATER] = FALSE;
    IsSubableOp[ELESSEQU] = FALSE;
    IsSubableOp[EGREATEREQU] = FALSE;
    IsSubableOp[EEQU] = TRUE;
    IsSubableOp[ENOTEQU] = TRUE;
    IsSubableOp[EAND] = TRUE;
    IsSubableOp[EXOR] = TRUE;
    IsSubableOp[EOR] = TRUE;
    IsSubableOp[ELAND] = FALSE;
    IsSubableOp[ELOR] = FALSE;
    IsSubableOp[EASS] = FALSE;
    IsSubableOp[EMULASS] = FALSE;
    IsSubableOp[EDIVASS] = FALSE;
    IsSubableOp[EMODASS] = FALSE;
    IsSubableOp[EADDASS] = FALSE;
    IsSubableOp[ESUBASS] = FALSE;
    IsSubableOp[ESHLASS] = FALSE;
    IsSubableOp[ESHRASS] = FALSE;
    IsSubableOp[EANDASS] = FALSE;
    IsSubableOp[EXORASS] = FALSE;
    IsSubableOp[EORASS] = FALSE;
    IsSubableOp[ECOMMA] = FALSE;
    IsSubableOp[EMIN] = TRUE;
    IsSubableOp[EMAX] = TRUE;
    IsSubableOp[EPMODULO] = FALSE;
    IsSubableOp[EROTL] = FALSE;
    IsSubableOp[EROTR] = FALSE;
    IsSubableOp[EBCLR] = FALSE;
    IsSubableOp[EBTST] = FALSE;
    IsSubableOp[EBSET] = FALSE;
    IsSubableOp[ETYPCON] = FALSE;
    IsSubableOp[EBITFIELD] = FALSE;
    IsSubableOp[EINTCONST] = FALSE;
    IsSubableOp[EFLOATCONST] = FALSE;
    IsSubableOp[ESTRINGCONST] = FALSE;
    IsSubableOp[ECOND] = FALSE;
    IsSubableOp[EFUNCCALL] = FALSE;
    IsSubableOp[EFUNCCALLP] = FALSE;
    IsSubableOp[EOBJREF] = FALSE;
    IsSubableOp[ENULLCHECK] = FALSE;
    IsSubableOp[EPRECOMP] = FALSE;
    IsSubableOp[ELABEL] = FALSE;
    IsSubableOp[ESCOPEBEGIN] = FALSE;
    IsSubableOp[ESCOPEEND] = FALSE;
    IsSubableOp[EMFPOINTER] = FALSE;
    IsSubableOp[ETEMP] = FALSE;
    IsSubableOp[ELOCOBJ] = FALSE;
    IsSubableOp[EARGOBJ] = FALSE;
    IsSubableOp[ESETCONST] = FALSE;
    IsSubableOp[ENEWEXCEPTION] = FALSE;
    IsSubableOp[ENEWEXCEPTIONARRAY] = FALSE;
    IsSubableOp[EINITTRYCATCH] = FALSE;
    IsSubableOp[EOBJACCESS] = FALSE;
    IsSubableOp[ETEMPLDEP] = FALSE;
    IsSubableOp[EPOINTERSTAR] = FALSE;
    IsSubableOp[EDOTSTAR] = FALSE;
    IsSubableOp[ECTORINIT] = FALSE;
    IsSubableOp[ESTMT] = FALSE;
    IsSubableOp[EINSTRUCTION] = FALSE;
    IsSubableOp[EDEFINE] = FALSE;
    IsSubableOp[EREUSE] = FALSE;
    IsSubableOp[EASSBLK] = FALSE;
    IsSubableOp[ECONDASS] = FALSE;
}
#else
void IRO_InitializeIsSubableOpArray(void) {
    int i;

    for (i = 0; i < MAXEXPR; i++) {
        IsSubableOp[i] = FALSE;
    }

    IsSubableOp[EPOSTINC] = FALSE;
    IsSubableOp[EPOSTDEC] = FALSE;
    IsSubableOp[EPREINC] = FALSE;
    IsSubableOp[EPREDEC] = FALSE;
    IsSubableOp[EINDIRECT] = FALSE;
    IsSubableOp[EMONMIN] = TRUE;
    IsSubableOp[EBINNOT] = TRUE;
    IsSubableOp[ELOGNOT] = TRUE;
    IsSubableOp[EFORCELOAD] = FALSE;
    IsSubableOp[EMUL] = TRUE;
    IsSubableOp[EMULV] = TRUE;
    IsSubableOp[EDIV] = TRUE;
    IsSubableOp[EMODULO] = TRUE;
    IsSubableOp[EADDV] = TRUE;
    IsSubableOp[ESUBV] = TRUE;
    IsSubableOp[EADD] = TRUE;
    IsSubableOp[ESUB] = TRUE;
    IsSubableOp[ESHL] = TRUE;
    IsSubableOp[ESHR] = TRUE;
    IsSubableOp[ELESS] = FALSE;
    IsSubableOp[EGREATER] = FALSE;
    IsSubableOp[ELESSEQU] = FALSE;
    IsSubableOp[EGREATEREQU] = FALSE;
    IsSubableOp[EEQU] = FALSE;
    IsSubableOp[ENOTEQU] = FALSE;
    IsSubableOp[EAND] = TRUE;
    IsSubableOp[EXOR] = TRUE;
    IsSubableOp[EOR] = TRUE;
    IsSubableOp[ELAND] = FALSE;
    IsSubableOp[ELOR] = FALSE;
    IsSubableOp[EASS] = FALSE;
    IsSubableOp[EMULASS] = FALSE;
    IsSubableOp[EDIVASS] = FALSE;
    IsSubableOp[EMODASS] = FALSE;
    IsSubableOp[EADDASS] = FALSE;
    IsSubableOp[ESUBASS] = FALSE;
    IsSubableOp[ESHLASS] = FALSE;
    IsSubableOp[ESHRASS] = FALSE;
    IsSubableOp[EANDASS] = FALSE;
    IsSubableOp[EXORASS] = FALSE;
    IsSubableOp[EORASS] = FALSE;
    IsSubableOp[ECOMMA] = FALSE;
    IsSubableOp[EPMODULO] = FALSE;
    IsSubableOp[EROTL] = FALSE;
    IsSubableOp[EROTR] = FALSE;
    IsSubableOp[EBCLR] = FALSE;
    IsSubableOp[EBTST] = FALSE;
    IsSubableOp[EBSET] = FALSE;
    IsSubableOp[ETYPCON] = FALSE;
    IsSubableOp[EBITFIELD] = FALSE;
    IsSubableOp[EINTCONST] = FALSE;
    IsSubableOp[EFLOATCONST] = FALSE;
    IsSubableOp[ESTRINGCONST] = FALSE;
    IsSubableOp[ECOND] = FALSE;
    IsSubableOp[EFUNCCALL] = FALSE;
    IsSubableOp[EFUNCCALLP] = FALSE;
    IsSubableOp[EOBJREF] = FALSE;
    IsSubableOp[EMFPOINTER] = FALSE;
    IsSubableOp[ENULLCHECK] = FALSE;
    IsSubableOp[EPRECOMP] = FALSE;
    IsSubableOp[ETEMP] = FALSE;
    IsSubableOp[EARGOBJ] = FALSE;
    IsSubableOp[ELOCOBJ] = FALSE;
    IsSubableOp[ELABEL] = FALSE;
    IsSubableOp[ESETCONST] = FALSE;
    IsSubableOp[ENEWEXCEPTION] = FALSE;
    IsSubableOp[ENEWEXCEPTIONARRAY] = FALSE;
    IsSubableOp[EOBJLIST] = FALSE;
    IsSubableOp[EMEMBER] = FALSE;
    IsSubableOp[ETEMPLDEP] = FALSE;
    IsSubableOp[EINSTRUCTION] = FALSE;
    IsSubableOp[EDEFINE] = FALSE;
    IsSubableOp[EREUSE] = FALSE;
    IsSubableOp[EASSBLK] = FALSE;
#if !MWCC_OLD
    IsSubableOp[EVECTOR128CONST] = FALSE;
#endif
    IsSubableOp[ECONDASS] = FALSE;
}
#endif

#if !MWCC_ARM // b137's are at the end of the #else
static int IsSubscript(IROLinear* nd) {
    return FALSE;
}

#if MWCC_OLD_LATE
#include "compiler/IrOptimizer.h"
#include "compiler/CParser.h"
#endif
#if MWCC_OLD
extern Boolean func_004323D0(CInt64 value); // CodeGen.c: needs more than one instruction

#if MWCC_OLD_LATE
#include "compiler/IroLoopVector.h"
#endif
// b69 0x4E1B00: b210 moved the operand case into a back-end hook (IRO_Hook0,
// FEInterface.c's func_004C3EC0); b69 has it here. A constant that takes more
// than one instruction to load, a float constant, and (#pragma
// irocseglobaladdresses) a global's address are common subexpressions; an
// address plus constant of a global is not.
#endif
Boolean IRO_IsSubableExpression(IROLinear* nd) {
    Object* varobj;
#if MWCC_OLD_LATE
    IROLinear* left;
    Object* obj;
    Type* rtype;
#else
    Boolean result;
#endif
#if MWCC_OLD
#if !MWCC_OLD_LATE
    Boolean ok;
#endif
#endif

    switch (nd->type) {
        case IROLinearOp2Arg:
#if MWCC_OLD_LATE
            if ((nd->nodetype == EADD || nd->nodetype == ESUB) &&
                IRO_IsConstant(nd->u.diadic.right)) {
                varobj = IRO_IsVariable(nd->u.diadic.left);
                if (varobj && varobj->datatype == DLOCAL) {
#else
            if (nd->nodetype == EADD || nd->nodetype == ESUB) {
#endif
#if MWCC_OLD
#if !MWCC_OLD_LATE
                    if (IRO_IsConstant(nd->u.diadic.right)) {
                        if ((varobj = IRO_IsVariable(nd->u.diadic.left)) &&
                            varobj->datatype == DLOCAL) {
#endif
                            if (varobj->u.var.info && !varobj->u.var.info->noregister) {
#else
                if (IRO_IsConstant(nd->u.diadic.right) &&
                    (varobj = IRO_IsVariable(nd->u.diadic.left)) &&
                    varobj->datatype == DLOCAL &&
                    varobj->u.var.info &&
                    !varobj->u.var.info->noregister) {
#endif
                                return FALSE;
                            }
#if MWCC_OLD
#if MWCC_OLD_LATE
                        } else {
                            left = nd->u.diadic.left;
                            if (left->type == IROLinearOperand &&
                                left->u.node->type == EOBJREF &&
                                (obj = left->u.node->data.objref) &&
                                obj->datatype != DLOCAL) {
#else
                } else if (nd->u.diadic.left->type == IROLinearOperand &&
                           nd->u.diadic.left->u.node->type == EOBJREF &&
                           (varobj = nd->u.diadic.left->u.node->data.objref) &&
                           varobj->datatype != DLOCAL) {
#endif
                                return FALSE;
#endif
                            }
#if MWCC_OLD
                        }
                    }
#if MWCC_OLD_LATE
                    return IRO_IsArithmeticOp[nd->nodetype] && !IsSubscript(nd);
#else
    result = FALSE;
    if (IsSubableOp[nd->nodetype]) {
        ok = FALSE;
        if (!IsSubscript(nd)) {
            ok = TRUE;
        }
        if (ok) {
            result = TRUE;
        }
    }
#endif
#else
            result = IsSubableOp[nd->nodetype] && !IsSubscript(nd);
#endif
#if !MWCC_OLD_LATE
                    return result;
#endif
                    case IROLinearOp1Arg:
#if MWCC_OLD_LATE
                        if (IRO_IsArithmeticOp[nd->nodetype] && !IsSubscript(nd)) {
#else
            if (IsSubableOp[nd->nodetype] && !IsSubscript(nd)) {
#endif
                            return TRUE;
                        }

                        if (nd->nodetype == EINDIRECT && !(nd->flags & IROLF_Assigned)) {
                            if (nd->flags & IROLF_Ind) {
                                nd = nd->u.monadic;
                                if (nd->type == IROLinearOperand &&
                                    nd->u.node->type == EOBJREF &&
                                    nd->u.node->data.objref->datatype == DLOCAL &&
                                    nd->u.node->data.objref->u.var.info &&
                                    !nd->u.node->data.objref->u.var.info->noregister) {
                                    return FALSE;
                                }
                                return TRUE;
                            }

                            if (IRO_IsVariable(nd) &&
                                IRO_IsRegable(nd->u.monadic->u.node->data.objref)) {
                                return FALSE;
                            }
                            return TRUE;
#if MWCC_OLD_LATE
                        }
                        if (nd->nodetype == ETYPCON) {
                            rtype = nd->rtype;
                            if (IS_TYPE_INT(rtype) &&
                                TYPE_INTEGRAL(rtype)->integral < 0x11 &&
                                rtype->size >= nd->u.monadic->rtype->size) {
#elif OLD_IS(OLD_233)
                // 2.3.3 (0x4ED8E0): only a widening integer cast
            } else if (nd->nodetype == ETYPCON &&
                       nd->rtype->type == TYPEINT &&
                       nd->rtype->size > nd->u.monadic->rtype->size) {
#else
    } else if (nd->nodetype == ETYPCON &&
               IS_TYPE_INT(nd->rtype) &&
               nd->rtype->size >= nd->u.monadic->rtype->size) {
#endif
                                return TRUE;
#if !MWCC_OLD_LATE
                            } else {
                                return FALSE;
#endif
                            }
#if MWCC_OLD_LATE
                        }
                        return FALSE;
#endif
                    case IROLinearOperand:
#if OLD_IS(OLD_233)
                        // 2.3.3 (0x4ED780): no operand is a common subexpression
                        return FALSE;
#endif
#if MWCC_OLD
#if MWCC_OLD_LATE
                        if (nd->u.node &&
                            nd->u.node->type == EOBJREF &&
                            IRO_Hook12 &&
                            ((Boolean (*)(ENode*))IRO_Hook12)(nd->u.node)) {
#elif OLD_IS(OLD_233)
        if (COPTS_T.irocseglobaladdresses &&
            nd->u.node &&
            nd->u.node->type == EOBJREF &&
            (varobj = nd->u.node->data.objref) &&
            varobj->type->type != TYPEFUNC &&
            varobj->datatype != DLOCAL &&
            !is_volatile_object(varobj)) {
#else
        if (copts.irocseglobaladdresses &&
            nd->u.node &&
            nd->u.node->type == EOBJREF &&
            (varobj = nd->u.node->data.objref) &&
            varobj->type->type != TYPEFUNC &&
            varobj->datatype != DLOCAL &&
            !is_volatile_object(varobj)) {
#endif
                            return TRUE;
                        }
#if MWCC_OLD_LATE
                        if (copts.opt_pulloutconstants) {
#endif
                            if (IRO_IsIntConstant(nd) && func_004323D0(nd->u.node->data.intval)) {
                                return TRUE;
                            }
                            if (IRO_IsFloatConstant(nd)) {
                                return TRUE;
#if MWCC_OLD_LATE
                            }
#endif
                        }
                        return FALSE;
#endif
                    default:
                        return FALSE;
                }
            }
#else
#include "compiler/CInt64.h"
#include "compiler/IroLoopVector.h"
#include "compiler/CParser.h"
#include "compiler/IrOptimizer.h"
extern Boolean IRO_IsLocalObject(Object* object); // IroVarCheck.c

// b137 (0x51E970): an address's subscript, a scaled index or a sum with one
static Boolean IsScaledSubscript(IROLinear* nd) {
    return nd && (nd->flags & IROLF_Subs) && (nd->nodetype == EMUL || nd->nodetype == ESHL);
}

static Boolean IsSubscript(IROLinear* nd) {
    if (!(nd->flags & IROLF_Subs) || nd->type != IROLinearOp2Arg) {
        return FALSE;
    }
    return IsScaledSubscript(nd) ||
        IsScaledSubscript(nd->u.diadic.left) ||
        IsScaledSubscript(nd->u.diadic.right);
}

// b137 (0x51BAF0, IroUtil.c): a float result under #pragma STDC FENV_ACCESS, or a call that may
// have side effects
static Boolean IRO_NotSubable(IROLinear* nd) {
    TypeFunc* functype;

    if (nd->rtype &&
        nd->rtype->type == TYPEFLOAT &&
        copts.stdc_fenv_access &&
        !copts.stdc_fp_contract) {
        return TRUE;
    }
    if (nd->type != IROLinearFunccall) {
        return FALSE;
    }
    functype = nd->u.funccall.functype;
    return (functype->unk1C & 3) != 3 || (functype->unk1C & 0x10);
}

#if MWCC_ARM
// b137's is one function, which IroEval's folding (0x576BC0) calls too
Boolean IRO_IsNotSubable(IROLinear* nd) {
    return IRO_NotSubable(nd);
}
#endif
#if MWCC_ARM
// b137 0x51BB60 (IroUtil.c): is anything in the expression not subable?
Boolean b137_func_0051BB60(IROLinear* nd) {
    SInt32 i;

    if (nd->rtype &&
        nd->rtype->type == TYPEFLOAT &&
        copts.stdc_fenv_access &&
        !copts.stdc_fp_contract) {
        return TRUE;
    }
    switch (nd->type) {
        case IROLinearOperand:
            return FALSE;
        case IROLinearOp1Arg:
            return b137_func_0051BB60(nd->u.monadic);
        case IROLinearOp2Arg:
            return b137_func_0051BB60(nd->u.diadic.left) || b137_func_0051BB60(nd->u.diadic.right);
        case IROLinearOp3Arg:
            return b137_func_0051BB60(nd->u.args3.a) ||
                b137_func_0051BB60(nd->u.args3.b) ||
                b137_func_0051BB60(nd->u.args3.c);
        case IROLinearScope:
            return FALSE;
        case IROLinearInfo:
            return nd->u.info.operand ? b137_func_0051BB60(nd->u.info.operand) : FALSE;
        case IROLinearFunccall:
            if (IRO_NotSubable(nd)) {
                return TRUE;
            }
            if (b137_func_0051BB60(nd->u.funccall.callee)) {
                return TRUE;
            }
            for (i = 0; i < nd->u.funccall.argCount; i++) {
                if (b137_func_0051BB60(nd->u.funccall.args[i])) {
                    return TRUE;
                }
            }
            return FALSE;
        default:
            CError_Internal("IroUtil.c", 3725);
            return FALSE;
    }
}
#endif

// b137 (0x51EA60)
Boolean IRO_IsSubableExpression(IROLinear* nd) {
    Object* obj;
    IROLinear* x;
    CInt64 limit;

    if (IRO_NotSubable(nd)) {
        return FALSE;
    }
    switch (nd->type) {
        case IROLinearOperand:
            if (nd->u.node &&
                nd->u.node->type == EOBJREF &&
                IRO_Hook12 &&
                ((Boolean (*)(ENode*))IRO_Hook12)(nd->u.node)) {
                return TRUE;
            }
            if (!copts.opt_pulloutconstants || !IRO_IsIntConstant(nd)) {
                return FALSE;
            }
            CInt64_SetULong(&limit, 0xFF);
            return CInt64_GreaterU(nd->u.node->data.intval, limit);
        case IROLinearOp1Arg:
            if (IRO_IsArithmeticOp[nd->nodetype] && !IsSubscript(nd)) {
                return TRUE;
            }
            if (nd->nodetype == EINDIRECT && !(nd->flags & IROLF_Assigned)) {
                if (nd->flags & IROLF_Ind) {
                    x = nd->u.monadic;
                    if (x->type == IROLinearOperand &&
                        x->u.node->type == EOBJREF &&
                        IRO_IsLocalObject(obj = x->u.node->data.objref) &&
                        obj->u.var.info &&
                        !obj->u.var.info->noregister) {
                        return FALSE;
                    }
                    return TRUE;
                }
                if (!IRO_IsVariable(nd)) {
                    return TRUE;
                }
                obj = nd->u.monadic->u.node->data.objref;
                return !(IRO_IsLocalObject(obj) && obj->u.var.info && !obj->u.var.info->noregister);
            }
            if (nd->nodetype == ETYPCON &&
                nd->rtype->type == TYPEINT &&
                nd->rtype->size >= nd->u.monadic->rtype->size) {
                return TRUE;
            }
            return FALSE;
        case IROLinearOp2Arg:
            if ((nd->nodetype == EADD || nd->nodetype == ESUB) &&
                IRO_IsConstant(nd->u.diadic.right)) {
                if (nd->rtype->type == TYPEPOINTER && TPTR_TARGET(nd->rtype)->type == TYPESTRUCT) {
                    return FALSE;
                }
                if ((obj = IRO_IsVariable(nd->u.diadic.left)) && IRO_IsLocalObject(obj)) {
                    if (obj->type && obj->type->type == TYPEARRAY) {
                        return FALSE;
                    }
                    if (obj->u.var.info && !obj->u.var.info->noregister) {
                        return FALSE;
                    }
                }
            }
            return IRO_IsArithmeticOp[nd->nodetype] && !IsSubscript(nd);
        case IROLinearFunccall:
            return TRUE;
        default:
            return FALSE;
    }
}
#endif

            Boolean IRO_IsVectorTempCandidate(IROLinear * nd) {
                return (nd->type == IROLinearOp1Arg ||
                        nd->type == IROLinearOp2Arg ||
                        nd->type == IROLinearOp3Arg ||
                        nd->type == IROLinearOperand ||
                        nd->type == IROLinearFunccall) &&
                    ((nd->flags & IROLF_LoopInvariant) && !(nd->flags & IROLF_Ind));
            }
