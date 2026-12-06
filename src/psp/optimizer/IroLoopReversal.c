#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CInt64.h"
#include "compiler/enode.h"
#include "compiler/IrOptimizer.h"
#include "compiler/IroDependenceAnalysis.h"
#include "compiler/IroDump.h"
#include "compiler/IroEval.h"
#include "compiler/IroFlowgraph.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroLoop301.h"
#include "compiler/IroRangePropagation.h"
#include "compiler/IroTransform.h"
#include "compiler/IroUtil.h"
#include "compiler/types.h"

#if MWCC_PS2_SHARED && !MWCC_OLD
static void fn_005AC4D0(IRONaturalLoop* loop) {
    IROLoopInd301* ind;
    IROLinear* init;
    IROLinear* lower;
    Type* type;
    IROLinear* final;
    IROLinear* sub;
    IROList list;

    ind = loop->induction;
    init = ind->init;
    lower = func_00588A10(loop, ind);
    if (lower->rtype->type == TYPEPOINTER) {
        type = func_0055A650(lower->rtype);
    } else {
        type = IRO_UnqualifiedType(lower->rtype);
    }
    IRO_InitList(&list);
    if (loop->induction->finalList.tail) {
        final = loop->induction->finalList.tail;
        IRO_DuplicateExpr(final, &list);
    } else {
        final = IRO_NewIntConst(loop->induction->finalValue, lower->rtype);
        IRO_AddToList(final, &list);
    }
    sub = IRO_NewLinear(IROLinearOp2Arg);
    sub->index = ++IRO_NumLinear;
    sub->nodetype = ESUB;
    sub->u.diadic.left = final;
    IRO_AddToList(IRO_NewIntConst(loop->induction->step, type), &list);
    sub->u.diadic.right = list.tail;
    sub->rtype = IRO_UnqualifiedType(final->rtype);
    IRO_AddToList(sub, &list);
    func_0058C530(sub);
    IRO_Paste(list.head, list.tail, init);
    IRO_LocateFather_Cut_And_Paste(lower, sub);
}

void IRO_ReverseLoopTest(IRONaturalLoop* loop) {
    IROLinear* cond;
    IROLinear* upper;
    IROLinear* lower;
    IROList list;

    cond = loop->cond;
    upper = func_00588900(loop);
    lower = func_00588A10(loop, loop->induction);
    if (cond->nodetype != ENOTEQU) {
        cond->nodetype = EGREATEREQU;
    }
    IRO_InitList(&list);
    IRO_DuplicateExpr(lower, &list);
    IRO_Paste(list.head, list.tail, cond);
    IRO_LocateFather_Cut_And_Paste(upper, list.tail);
}

static void fn_005AC340(IRONaturalLoop* loop) {
    Type* type;
    IROLinear* final;
    IROLoopInd301* ind;
    IROLinear* nd;
    IRONode* exitNode;
    IROLinear* at;
    IROList list;

    ind = loop->induction;
    type = IRO_UnqualifiedType(ind->nd->rtype);
    IRO_InitList(&list);
    if (loop->induction->finalList.tail) {
        final = IRO_DuplicateExpr(loop->induction->finalList.tail, &list);
    } else {
        final = IRO_NewIntConst(loop->induction->finalValue, type);
        IRO_AddToList(final, &list);
    }
    nd = ind->nd->u.diadic.left;
    IRO_DuplicateExpr(nd, &list);
    nd = IRO_NewLinear(IROLinearOp2Arg);
    *nd = *ind->nd;
    nd->type = IROLinearOp2Arg;
    nd->nodetype = EASS;
    nd->u.diadic.left = list.tail;
    nd->u.diadic.right = final;
    nd->index = ++IRO_NumLinear;
    nd->next = NULL;
    IRO_AddToList(nd, &list);
    func_00589F20(loop, &exitNode, &at);
    IRO_Paste(list.head, list.tail, at);
}

static inline Boolean LoopTestHasOtherWork(IRONaturalLoop* loop) {
    IROLinear* nd;

    if (IRO_HasSideEffect(loop->cond)) {
        return TRUE;
    }
    for (nd = loop->x10->first; nd != loop->x10->last; nd = nd->next) {
        if (!(nd->flags & IROLF_Reffed) &&
            !func_00588690(loop, nd) &&
            nd->type != IROLinearLabel &&
            nd->type != IROLinearNop) {
            return TRUE;
        }
    }
    return FALSE;
}

Boolean IRO_LoopPassesForReversalDefault(IRONaturalLoop* loop) {
    IROLinear* lower;
    IROLinear* cond;
    IROLinear* upper;
    Boolean invariant;

    func_00587270(loop);
    if (loop->header != loop->x20) {
        if (loop->header != loop->x10 || LoopTestHasOtherWork(loop)) {
            IRO_Dump(
                "IRO_LoopPassesForReversalDefault:No because loop form is inappropriate for reversal\n"
            );
            return FALSE;
        }
    }
    cond = loop->cond;
    if (!cond ||
        cond->type != IROLinearOp2Arg ||
        (cond->nodetype != ELESS && cond->nodetype != ELESSEQU && cond->nodetype != ENOTEQU)) {
        IRO_Dump(
            "IRO_LoopPassesForReversalDefault:No because if expression is not an appropriate operator\n"
        );
        return FALSE;
    }
    upper = func_00588900(loop);
    if (!IRO_IsIntConstant(upper) && !(upper->flags & IROLF_LoopInvariant)) {
        IRO_Dump(
            "IRO_LoopPassesForReversalDefault:No because loop upper bound is variant in the loop\n"
        );
        return FALSE;
    }
    if (!loop->induction->init) {
        IRO_Dump(
            "IRO_LoopPassesForReversalDefault:No because there is no initialization of loop index in PreHeader\n"
        );
        return FALSE;
    }
    if (!IRO_IsVariable(loop->induction->init->u.diadic.left)) {
        IRO_Dump(
            "IRO_LoopPassesForReversalDefault:No because the initialization of loop index in PreHeader is improper\n"
        );
        return FALSE;
    }
    lower = func_00588A10(loop, loop->induction);
    invariant = (lower->flags & IROLF_LoopInvariant) != 0;
    if (!IRO_IsIntConstant(lower) && !invariant) {
        IRO_Dump(
            "IRO_LoopPassesForReversalDefault:No because loop lower bound is variant in the loop\n"
        );
        return FALSE;
    }
    if (!IRO_IsIntConstant(lower) ||
        CInt64_Equal(lower->u.node->data.intval, func_0055A710(lower->rtype))) {
        IRO_Dump(
            "IRO_LoopPassesForReversalDefault:No because loop lower bound is unsigned and possibly equal to the type's minimum value\n"
        );
        return FALSE;
    }
    if (!loop->induction->fnode->mustreach1) {
        IRO_Dump(
            "IRO_LoopPassesForReversalDefault:No because update of primary induction is not in a mustreach1 block\n"
        );
        return FALSE;
    }
    if (!func_00584020(loop, loop->induction, FALSE)) {
        IRO_Dump("IRO_LoopPassesForReversalDefault:No because iteration count is not constant\n");
        return FALSE;
    }
    return TRUE;
}

Boolean IRO_LoopIsReversible(IRONaturalLoop* loop) {
    int count;
    Boolean passes = TRUE;

    IRO_BuildInOutLists(loop, NULL, &count);
    if (count <= 0) {
        IRO_Dump("LoadsAndStoresPass:No because loop body is empty\n");
        passes = FALSE;
    } else if (IRO_LoopHasStrongStoreLoadDependencies(0, 0, 1)) {
        IRO_Dump("LoadsAndStoresPass:No because loop has strong store load dependencies\n");
        passes = FALSE;
    } else if (IRO_LoopHasStrongStoreStoreDependencies(0, 0, 1)) {
        IRO_Dump("LoadsAndStoresPass:No because loop has strong store store dependencies\n");
        passes = FALSE;
    }
    IRO_FreeLoopAssignmentList();
    return passes;
}

static Boolean IsLoopReversable(IRONaturalLoop* loop) {
    if (loop->flags &
        (LP301_HAS_CALLS | LP301_HAS_NONASSIGN | LP301_INDUCTION_NOT_FOUND |
         LP301_HAS_MULTIPLE_INDUCTIONS | LP301_HAS_MULTIPLE_EXITS | LP301_STEP_IS_NEG_ONE |
         LP301_STEP_IS_NEG | LP301_HAS_ASM | LP301_WHILE_LOOP | LP301_FORM_UNRECOGNIZABLE)) {
        IRO_Dump("IsLoopReversable:No due to prohibited loop flags that are set ");
        func_00583D30(
            loop->flags &
            (LP301_HAS_CALLS | LP301_HAS_NONASSIGN | LP301_INDUCTION_NOT_FOUND |
             LP301_HAS_MULTIPLE_INDUCTIONS | LP301_HAS_MULTIPLE_EXITS | LP301_STEP_IS_NEG_ONE |
             LP301_STEP_IS_NEG | LP301_HAS_ASM | LP301_WHILE_LOOP | LP301_FORM_UNRECOGNIZABLE)
        );
        IRO_Dump("\n");
        return FALSE;
    }
    if ((loop->flags & LP301_STEP_IS_POS) ^ LP301_STEP_IS_POS) {
        IRO_Dump("IsLoopReversable:No due to required loop flags that are not set ");
        func_00583D30((loop->flags & LP301_STEP_IS_POS) ^ LP301_STEP_IS_POS);
        IRO_Dump("\n");
        return FALSE;
    }
    if (IRO_Hook17 && !((Boolean (*)(IRONaturalLoop*))IRO_Hook17)(loop)) {
        IRO_Dump("IsLoopReversable:No because loop failed IRO_LoopPassesForReversal\n");
        return FALSE;
    }
    if (!IRO_LoopPassesForReversalDefault(loop)) {
        IRO_Dump("IsLoopReversable:No because loop failed IRO_LoopPassesForReversalDefault\n");
        return FALSE;
    }
    if (!IRO_LoopIsReversible(loop)) {
        IRO_Dump("IsLoopReversable:No because loop loads and stores failed\n");
        return FALSE;
    }
    IRO_Dump("IsLoopReversable:Yes\n");
    return TRUE;
}

void IRO_LoopReversal(void) {
    IRONaturalLoop* loops;
    IRONaturalLoop* loop;
    IROLinear* nd;

    IRO_MarkUnpromotableTypesLinear();
    IRO_DumpAfterPhase("IRO_MarkUnpromotableTypesLinear", FALSE);
    loops = IRO_FindLoopHeaders301();
    func_00589B10(&loops);
    for (loop = loops; loop; loop = loop->next) {
        ComputeLoopBody(loop);
        IRO_Dump("IRO_LoopReversal:Found loop with header %d\n", loop->header->index);
        IRO_DumpBits("Loop includes: ", loop->nodes);
        func_00587540(loop);
        func_00588700(loop);
        if (IsLoopReversable(loop)) {
            IRO_ReverseLoopTest(loop);
            fn_005AC4D0(loop);
            nd = loop->induction->nd;
            if (nd->type == IROLinearOp1Arg) {
                nd->nodetype = ComplementaryOp[nd->nodetype];
            } else if (nd->type == IROLinearOp2Arg) {
                if (nd->nodetype == EASS) {
                    nd = nd->u.diadic.right;
                    nd->nodetype = ComplementaryOp[nd->nodetype];
                } else {
                    nd->nodetype = ComplementaryOp[nd->nodetype];
                }
            }
            fn_005AC340(loop);
        }
        func_005886C0(loop);
    }
    func_00589A80(loops);
    IRO_CheckForUserBreak();
}
#endif
