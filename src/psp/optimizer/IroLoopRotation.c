#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/IroFlowgraph.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroLoop301.h"
#include "compiler/IroUtil.h"
#include "compiler/enode.h"

// 0x59C350: rotate a loop tested at its header: the test is copied,
// inverted, into the preheader (jumping past the loop) and the loop is
// entered at the test's successor
Boolean func_0059C350(IRONaturalLoop* loop) {
#if MWCCPS2 && !MWCC_CORE
    Boolean rotated;
    IROLinear* target;
    IRONode* pre;
    IRONode* node;
    CLabel* newlabel;
    IROList list;
    IROLinear* label;
#else
    Boolean rotated = FALSE;
    IRONode* pre;
    IRONode* node;
    IROLinear* target;
    IROLinear* label;
    CLabel* newlabel;
    IROList list;
#endif

    func_00587540(loop);
#if MWCCPS2 && !MWCC_CORE // b210/b198: set after the call
    rotated = FALSE;
#endif
#if MWCC_CORE == MWCC_CORE_B52
    if (loop->x10 == loop->header &&
        !(loop->flags & LP301_FORM_UNRECOGNIZABLE) &&
#else
    if (loop->x10 == loop->header &&
        !(loop->flags & LP301_FORM_UNRECOGNIZABLE) &&
#endif
        (!copts.optimizesize || (loop->hasCount && CInt64_Greater(loop->count, cint64_zero)))) {
        func_00587270(loop);
        pre = loop->preheader;
#if MWCC_CORE == MWCC_CORE_B52
        if (pre &&
            pre->last->type == IROLinearGoto &&
            pre->nextnode == loop->x20 &&
            loop->x20 != loop->x10) {
#else
        if (pre &&
            pre->last->type == IROLinearGoto &&
            pre->nextnode == loop->x20 &&
            loop->x20 != loop->x10) {
#endif
            target = IRO_FindLabelNode(pre->last->u.label.label, pre->last);
            IRO_InitList(&list);
            func_00552B00(target->next, loop->cond, &list);
            IRO_DuplicateExpr(loop->cond, &list);
            IRO_Paste(list.head, list.tail, pre->last);
            if (loop->x10->last->type == IROLinearIf) {
                pre->last->type = IROLinearIfNot;
            } else {
                pre->last->type = IROLinearIf;
            }
            newlabel = IRO_NewLabel();
            pre->last->u.label.label = newlabel;
            pre->last->u.label.cond = list.tail;
            node = IRO_NewFlowGraphNode();
            label = IRO_NewLinear(IROLinearLabel);
            label->index = IRO_NumLinear++;
            label->next = NULL;
            label->u.label.label = newlabel;
            label->flags |= IROLF_StartsNode;
            newlabel->stmt = (Statement*)node;
            node->first = label;
            node->last = label;
            label->next = loop->x10->last->next;
            loop->x10->last->next = label;
            node->nextnode = loop->x10->nextnode;
            loop->x10->nextnode = node;
            loop->preheader = func_0058AB50(loop, pre->nextnode, pre);
            if (loop->preheader) {
                rotated = TRUE;
            }
            loop->x10 = loop->x20;
        }
    }
    if (rotated) {
        IRO_RebuildNodeTable();
    }
    return rotated;
}
