#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/BitVector.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/enode.h"
#include "compiler/IroDependenceAnalysis.h"
#include "compiler/IroDump.h"
#include "compiler/IroFlowgraph.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroLoop301.h"
#include "compiler/IroMalloc.h"
#include "compiler/IroPointerAnalysis.h"
#include "compiler/IroUtil.h"
#include "compiler/types.h"

#if MWCC_PS2_SHARED && !MWCC_OLD
UInt32 IRO_DependenceFlags;
UInt32 IRO_DependenceNumAssignments;
IRONaturalLoop* IRO_DependenceLoop;
IRONode* IRO_DependenceCurrentNode;
void (*IRO_DependenceMode)(SInt32 size, IRODependenceAccess* access);
IRODependenceAssignment* IRO_LoopAssignmentListHead;
IRODependenceAssignment* IRO_DependenceHeadRecord;
void* IRO_DependenceResult;

static void fn_005B9300(IRODependenceAssignment* a, IRODependenceAssignment* b) {
    IRODependenceList* list;
    Boolean found;

    found = FALSE;
    if (a == b) {
        a->flags |= 4;
        if (a->weak) {
            for (list = a->weak; list; list = list->next) {
                if (list->assignment->number == a->number) {
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                list = IRO_Alloc(sizeof(IRODependenceList));
                list->assignment = a;
                list->next = a->weak;
                a->weak = list;
            }
        } else {
            a->weak = IRO_Alloc(sizeof(IRODependenceList));
            a->weak->assignment = a;
            a->weak->next = NULL;
        }
    } else {
        a->flags |= 8;
        b->flags |= 8;
        if (a->weak) {
            for (list = a->weak; list; list = list->next) {
                if (list->assignment->number == b->number) {
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                list = IRO_Alloc(sizeof(IRODependenceList));
                list->assignment = b;
                list->next = a->weak;
                a->weak = list;
            }
        } else {
            a->weak = IRO_Alloc(sizeof(IRODependenceList));
            a->weak->assignment = b;
            a->weak->next = NULL;
        }
        found = FALSE;
        if (b->weak) {
            for (list = b->weak; list; list = list->next) {
                if (list->assignment->number == a->number) {
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                list = IRO_Alloc(sizeof(IRODependenceList));
                list->assignment = a;
                list->next = b->weak;
                b->weak = list;
            }
        } else {
            b->weak = IRO_Alloc(sizeof(IRODependenceList));
            b->weak->assignment = a;
            b->weak->next = NULL;
        }
    }
}

static void fn_005B91C0(IRODependenceAssignment* a, IRODependenceAssignment* b) {
    IRODependenceList* list;
    Boolean found;

    found = FALSE;
    if (a == b) {
        a->flags |= 4;
        if (a->strong) {
            for (list = a->strong; list; list = list->next) {
                if (list->assignment->number == a->number) {
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                list = IRO_Alloc(sizeof(IRODependenceList));
                list->assignment = a;
                list->next = a->strong;
                a->strong = list;
            }
        } else {
            a->strong = IRO_Alloc(sizeof(IRODependenceList));
            a->strong->assignment = a;
            a->strong->next = NULL;
        }
    } else {
        a->flags |= 8;
        b->flags |= 8;
        if (a->strong) {
            for (list = a->strong; list; list = list->next) {
                if (list->assignment->number == b->number) {
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                list = IRO_Alloc(sizeof(IRODependenceList));
                list->assignment = b;
                list->next = a->strong;
                a->strong = list;
            }
        } else {
            a->strong = IRO_Alloc(sizeof(IRODependenceList));
            a->strong->assignment = b;
            a->strong->next = NULL;
        }
        found = FALSE;
        if (b->strong) {
            for (list = b->strong; list; list = list->next) {
                if (list->assignment->number == a->number) {
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                list = IRO_Alloc(sizeof(IRODependenceList));
                list->assignment = a;
                list->next = b->strong;
                b->strong = list;
            }
        } else {
            b->strong = IRO_Alloc(sizeof(IRODependenceList));
            b->strong->assignment = a;
            b->strong->next = NULL;
        }
    }
}

static inline Boolean IsIntType(Type* type) {
    return type->type == TYPEINT && TYPE_INTEGRAL(type)->integral < 17;
}

static int fn_005B87C0(
    IRODependenceAccess* a, IRODependenceAccess* b, int intOverlap, int floatOverlap, Boolean strict
) {
    Object* baseA;
    Object* baseB;
    CInt64 distance;
    CInt64 lower;
    CInt64 offsetB;
    CInt64 upper;
    CInt64 offsetA;
    CInt64 length;
    CInt64 delta;
    CInt64 distanceLimit;
    CInt64 elementSize;
    int overlap;
    int count;
    Type* type;
    IROElmList* termA;
    IROElmList* termB;

    if ((a->flags & 1) && (b->flags & 1)) {
        baseA = a->address->objRefs->element->u.node->data.objref;
        baseB = b->address->objRefs->element->u.node->data.objref;
        type = a->linear->unk18;
        if (IsIntType(type)) {
            overlap = intOverlap;
        } else if (type->type == TYPEFLOAT) {
            overlap = floatOverlap;
        } else {
            overlap = 0;
        }
        if (baseA != baseB) {
            if ((a->flags & 0x800) && (b->flags & 0x800)) {
                return 0;
            }
            if (!(a->flags & 0x800) && !(a->flags & 0x400) && (a->flags & 0x1000)) {
                return overlap ? 1 : 2;
            }
            if (!(b->flags & 0x800) && !(b->flags & 0x400) && (b->flags & 0x1000)) {
                return overlap ? 1 : 2;
            }
            return 0;
        }
        if (!a->address->numMisc &&
            !b->address->numMisc &&
            !a->address->numInts &&
            !b->address->numInts) {
            return overlap ? 1 : 2;
        }
        if ((a->flags & 0x400) &&
            (b->flags & 0x400) &&
            a->address->numMisc &&
            a->address->numMisc == b->address->numMisc) {
            termA = a->address->misc;
            termB = b->address->misc;
            count = 0;
            while (termA && termB && IRO_ExprsSame(termA->element, termB->element)) {
                count++;
                termA = termA->next;
                termB = termB->next;
            }
            if (count == a->address->numMisc) {
                offsetA = cint64_zero;
                for (termA = a->address->ints; termA; termA = termA->next) {
                    offsetA = CMach_CalcIntDiadic(
                        termA->element->unk18, offsetA, '+', termA->element->u.node->data.intval
                    );
                }
                offsetB = cint64_zero;
                for (termB = b->address->ints; termB; termB = termB->next) {
                    offsetB = CMach_CalcIntDiadic(
                        termB->element->unk18, offsetB, '+', termB->element->u.node->data.intval
                    );
                }
                if (CInt64_Equal(offsetA, offsetB)) {
                    return 0;
                }
                if (CInt64_Greater(offsetA, offsetB)) {
                    distance = CInt64_Sub(offsetA, offsetB);
                } else {
                    distance = CInt64_Sub(offsetB, offsetA);
                }
                upper = func_00588900(IRO_DependenceLoop)->u.node->data.intval;
                lower = func_00588A10(IRO_DependenceLoop, IRO_DependenceLoop->induction)
                            ->u.node->data.intval;
                length = CInt64_Sub(upper, lower);
                if (IRO_DependenceLoop->cond->type == IROLinearOp2Arg &&
                    IRO_DependenceLoop->cond->nodetype == ELESSEQU) {
                    length = CInt64_Add(length, cint64_one);
                }
                if (a->scale) {
                    length = CInt64_Mul(length, a->scale->u.node->data.intval);
                }
                if (CInt64_Greater(distance, length)) {
                    return 0;
                }
                if (!strict) {
                    elementSize = cint64_zero;
                    CInt64_SetLong(&distanceLimit, overlap);
                    if (a->number < b->number) {
                        if (CInt64_Greater(offsetA, offsetB)) {
                            return 0;
                        }
                        if (CInt64_Less(offsetA, offsetB) &&
                            a->linear->unk18->size == b->linear->unk18->size) {
                            delta = CInt64_Sub(offsetB, offsetA);
                            CInt64_SetLong(&elementSize, a->linear->unk18->size);
                            CError_ASSERT(493, a->linear->unk18->size != 0);
                            distanceLimit = CInt64_DivU(distanceLimit, elementSize);
                            delta = CInt64_DivU(delta, elementSize);
                            if (!CInt64_IsZero(&distanceLimit) &&
                                CInt64_GreaterEqual(delta, distanceLimit)) {
                                return 1;
                            }
                        }
                    }
                    if (a->number > b->number) {
                        if (CInt64_Less(offsetA, offsetB)) {
                            return 0;
                        }
                        if (CInt64_Less(offsetB, offsetA) &&
                            a->linear->unk18->size == b->linear->unk18->size) {
                            delta = CInt64_Sub(offsetA, offsetB);
                            CInt64_SetLong(&elementSize, a->linear->unk18->size);
                            CError_ASSERT(527, a->linear->unk18->size != 0);
                            distanceLimit = CInt64_DivU(distanceLimit, elementSize);
                            delta = CInt64_DivU(delta, elementSize);
                            if (!CInt64_IsZero(&distanceLimit) &&
                                CInt64_GreaterEqual(delta, distanceLimit)) {
                                return 1;
                            }
                        }
                    }
                }
            }
        }
        return 2;
    }

    if (copts.opt_pointer_analysis) {
        if (!PointerAnalysis_TwoLinearNodePointerExprsMightAlias(
                FunctionName, a->linear->u.monadic, b->linear->u.monadic
            )) {
            IRO_Dump("StoreLoadOverlap: pointer analysis says okay\n");
            return 0;
        }
        IRO_Dump("StoreLoadOverlap: pointer analysis indicates possible alias\n");
    }
    return 2;
}

Boolean IRO_LoopHasStrongStoreLoadDependencies(int a, int b, Boolean c) {
    IRODependenceAssignment* assignment;
    IRODependenceAssignment* other;
    IRODependenceAccess* store;
    IRODependenceAccess* load;
    Boolean hasLoads;
    Boolean result;
    int dependence;

    result = FALSE;
    hasLoads = FALSE;
    for (assignment = IRO_LoopAssignmentListHead; assignment; assignment = assignment->next) {
        for (store = assignment->stores; store; store = store->next) {
            for (other = IRO_LoopAssignmentListHead; other; other = other->next) {
                load = other->loads;
                if (load) {
                    hasLoads = TRUE;
                    for (; load; load = load->next) {
                        if ((assignment->flags & 0x20) || (other->flags & 0x20)) {
                            IRO_Dump(
                                "Store at %d and Load at %d have strong (embedded-assignment) dependence\n",
                                store->linear->index,
                                load->linear->index
                            );
                            fn_005B91C0(assignment, other);
                            result = TRUE;
                        } else {
                            dependence = fn_005B87C0(store, load, a, b, c);
                            if (dependence == 0) {
                                IRO_Dump(
                                    "Store at %d and Load at %d have no dependence\n",
                                    store->linear->index,
                                    load->linear->index
                                );
                            } else if (dependence == 1) {
                                IRO_Dump(
                                    "Store at %d and Load at %d have weak dependence\n",
                                    store->linear->index,
                                    load->linear->index
                                );
                                fn_005B9300(assignment, other);
                            } else {
                                IRO_Dump(
                                    "Store at %d and Load at %d have strong dependence\n",
                                    store->linear->index,
                                    load->linear->index
                                );
                                fn_005B91C0(assignment, other);
                                result = TRUE;
                            }
                        }
                    }
                }
            }
            if (!hasLoads && !(store->flags & 1)) {
                result = TRUE;
                IRO_Dump(
                    "Store at %d is to an unknown base in a loop with no loads\n",
                    store->linear->index
                );
            }
        }
    }
    return result;
}

static int fn_005B7C20(
    IRODependenceAccess* a, IRODependenceAccess* b, int intOverlap, int floatOverlap, Boolean strict
) {
    Object* baseA;
    Object* baseB;
    CInt64 distance;
    CInt64 lower;
    CInt64 offsetB;
    CInt64 upper;
    CInt64 offsetA;
    CInt64 length;
    CInt64 delta;
    CInt64 distanceLimit;
    CInt64 elementSize;
    int overlap;
    int count;
    Type* type;
    IROElmList* termA;
    IROElmList* termB;

    if ((a->flags & 1) && (b->flags & 1)) {
        baseA = a->address->objRefs->element->u.node->data.objref;
        baseB = b->address->objRefs->element->u.node->data.objref;
        type = a->linear->unk18;
        if (IsIntType(type)) {
            overlap = intOverlap;
        } else if (type->type == TYPEFLOAT) {
            overlap = floatOverlap;
        } else {
            overlap = 0;
        }
        if (baseA != baseB) {
            if ((a->flags & 0x800) && (b->flags & 0x800)) {
                return 0;
            }
            if (!(a->flags & 0x800) && !(a->flags & 0x400) && (a->flags & 0x1000)) {
                return overlap ? 1 : 2;
            }
            if (!(b->flags & 0x800) && !(b->flags & 0x400) && (b->flags & 0x1000)) {
                return overlap ? 1 : 2;
            }
            return 0;
        }
        if (!a->address->numMisc &&
            !b->address->numMisc &&
            !a->address->numInts &&
            !b->address->numInts) {
            return overlap ? 1 : 2;
        }
        if ((a->flags & 0x400) &&
            (b->flags & 0x400) &&
            a->address->numMisc &&
            a->address->numMisc == b->address->numMisc) {
            termA = a->address->misc;
            termB = b->address->misc;
            count = 0;
            while (termA && termB && IRO_ExprsSame(termA->element, termB->element)) {
                count++;
                termA = termA->next;
                termB = termB->next;
            }
            if (count == a->address->numMisc) {
                offsetA = cint64_zero;
                for (termA = a->address->ints; termA; termA = termA->next) {
                    offsetA = CMach_CalcIntDiadic(
                        termA->element->unk18, offsetA, '+', termA->element->u.node->data.intval
                    );
                }
                offsetB = cint64_zero;
                for (termB = b->address->ints; termB; termB = termB->next) {
                    offsetB = CMach_CalcIntDiadic(
                        termB->element->unk18, offsetB, '+', termB->element->u.node->data.intval
                    );
                }
                if (CInt64_Equal(offsetA, offsetB)) {
                    return 0;
                }
                if (CInt64_Greater(offsetA, offsetB)) {
                    distance = CInt64_Sub(offsetA, offsetB);
                } else {
                    distance = CInt64_Sub(offsetB, offsetA);
                }
                upper = func_00588900(IRO_DependenceLoop)->u.node->data.intval;
                lower = func_00588A10(IRO_DependenceLoop, IRO_DependenceLoop->induction)
                            ->u.node->data.intval;
                length = CInt64_Sub(upper, lower);
                if (IRO_DependenceLoop->cond->type == IROLinearOp2Arg &&
                    IRO_DependenceLoop->cond->nodetype == ELESSEQU) {
                    length = CInt64_Add(length, cint64_one);
                }
                if (a->scale) {
                    length = CInt64_Mul(length, a->scale->u.node->data.intval);
                }
                if (CInt64_Greater(distance, length)) {
                    return 0;
                }
                if (!strict) {
                    elementSize = cint64_zero;
                    CInt64_SetLong(&distanceLimit, overlap);
                    if (a->number < b->number) {
                        if (CInt64_Greater(offsetA, offsetB)) {
                            return 0;
                        }
                        if (CInt64_Less(offsetA, offsetB) &&
                            a->linear->unk18->size == b->linear->unk18->size) {
                            delta = CInt64_Sub(offsetB, offsetA);
                            CInt64_SetLong(&elementSize, a->linear->unk18->size);
                            CError_ASSERT(865, a->linear->unk18->size != 0);
                            distanceLimit = CInt64_DivU(distanceLimit, elementSize);
                            delta = CInt64_DivU(delta, elementSize);
                            if (!CInt64_IsZero(&distanceLimit) &&
                                CInt64_GreaterEqual(delta, distanceLimit)) {
                                return 1;
                            }
                        }
                    }
                    if (a->number > b->number) {
                        if (CInt64_Less(offsetA, offsetB)) {
                            return 0;
                        }
                        if (CInt64_Less(offsetB, offsetA) &&
                            a->linear->unk18->size == b->linear->unk18->size) {
                            delta = CInt64_Sub(offsetA, offsetB);
                            CInt64_SetLong(&elementSize, a->linear->unk18->size);
                            CError_ASSERT(899, a->linear->unk18->size != 0);
                            distanceLimit = CInt64_DivU(distanceLimit, elementSize);
                            delta = CInt64_DivU(delta, elementSize);
                            if (!CInt64_IsZero(&distanceLimit) &&
                                CInt64_GreaterEqual(delta, distanceLimit)) {
                                return 1;
                            }
                        }
                    }
                }
            }
        }
        return 2;
    }

    if (copts.opt_pointer_analysis) {
        if (!PointerAnalysis_TwoLinearNodePointerExprsMightAlias(
                FunctionName, a->linear->u.monadic, b->linear->u.monadic
            )) {
            IRO_Dump("StoreStoreOverlap: pointer analysis says okay\n");
            return 0;
        }
        IRO_Dump("StoreStoreOverlap: pointer analysis indicates possible alias\n");
    }
    return 2;
}

Boolean IRO_LoopHasStrongStoreStoreDependencies(int a, int b, Boolean c) {
    IRODependenceAssignment* assignment;
    IRODependenceAssignment* other;
    IRODependenceAccess* store;
    IRODependenceAccess* store2;
    Boolean result;
    int dependence;

    result = FALSE;
    for (assignment = IRO_LoopAssignmentListHead; assignment; assignment = assignment->next) {
        for (store = assignment->stores; store; store = store->next) {
            for (other = assignment->next; other; other = other->next) {
                for (store2 = other->stores; store2; store2 = store2->next) {
                    if ((assignment->flags & 0x20) || (other->flags & 0x20)) {
                        IRO_Dump(
                            "Store at %d and Store at %d have strong (embedded-assignment) dependence\n",
                            store->linear->index,
                            store2->linear->index
                        );
                        fn_005B91C0(assignment, other);
                        result = TRUE;
                    } else {
                        dependence = fn_005B7C20(store, store2, a, b, c);
                        if (dependence == 0) {
                            IRO_Dump(
                                "Store at %d and Store at %d have no dependence\n",
                                store->linear->index,
                                store2->linear->index
                            );
                        } else if (dependence == 1) {
                            IRO_Dump(
                                "Store at %d and Store at %d have weak dependence\n",
                                store->linear->index,
                                store2->linear->index
                            );
                            fn_005B9300(assignment, other);
                        } else {
                            IRO_Dump(
                                "Store at %d and Store at %d have strong dependence\n",
                                store->linear->index,
                                store2->linear->index
                            );
                            fn_005B91C0(assignment, other);
                            result = TRUE;
                        }
                    }
                }
            }
        }
    }
    return result;
}

static void fn_005B7A80(IROLinear* nd, Boolean isEntry, void* arg) {
    IROLinear* inner;
    Type* type;

    if (!isEntry && nd->type == IROLinearOp1Arg && nd->nodetype == ETYPCON) {
        inner = nd->u.monadic;
        type = IRO_UnqualifiedType(inner->unk18);
        if (nd->unk18 == type || IRO_TypesEqual(nd->unk18, type)) {
            IRO_LocateFather_Cut_And_Paste_Without_Nopping(nd, inner);
            nd->type = IROLinearNop;
        }
    }
}

static void fn_005B7520(IROLinear* nd, Boolean isEntry, Boolean* changed) {
    Type* type;
    IROLinear* left;
    IROLinear* right;
    IROLinear* newLeft;
    IROLinear* newRight;
    IROLinear* newConst;
    IROLinear* next;
    ENode* node;
    Boolean addedLeft;
    Boolean addedRight;

    addedLeft = FALSE;
    addedRight = FALSE;
    type = IRO_UnqualifiedType(nd->unk18);
    if (isEntry &&
        nd->type == IROLinearOp2Arg &&
        type->type == TYPEINT &&
        TYPE_INTEGRAL(type)->integral < 17) {
        left = nd->u.diadic.left;
        right = nd->u.diadic.right;
        if (nd->nodetype == EMUL || nd->nodetype == ESHL) {
            if (nd->nodetype == ESHL && IRO_IsIntConstant(right)) {
                nd->nodetype = EMUL;
                right->u.node->data.intval = CInt64_Shl(cint64_one, right->u.node->data.intval);
                right->u.node->rtype = IRO_UnqualifiedType(nd->unk18);
            }
            if (IRO_IsIntConstant(right) &&
                left->type == IROLinearOp2Arg &&
                left->nodetype == EADD) {
                IROLinear* leftLeft;
                IROLinear* leftRight;

                leftLeft = left->u.diadic.left;
                leftRight = left->u.diadic.right;
                if (leftLeft->type == IROLinearOp2Arg &&
                    leftLeft->nodetype == EMUL &&
                    IRO_IsIntConstant(leftLeft->u.diadic.right)) {
                    leftLeft->u.diadic.right->u.node->data.intval = CMach_CalcIntDiadic(
                        type,
                        right->u.node->data.intval,
                        '*',
                        leftLeft->u.diadic.right->u.node->data.intval
                    );
                } else {
                    newLeft = IRO_NewLinear(nd->type);
                    *newLeft = *nd;
                    newLeft->index = ++IRO_NumLinear;
                    newLeft->u.diadic.left = leftLeft;
                    left->u.diadic.left = newLeft;
                    addedLeft = TRUE;
                }
                if (leftRight->type == IROLinearOp2Arg &&
                    leftRight->nodetype == EMUL &&
                    IRO_IsIntConstant(leftRight->u.diadic.right)) {
                    leftRight->u.diadic.right->u.node->data.intval = CMach_CalcIntDiadic(
                        type,
                        right->u.node->data.intval,
                        '*',
                        leftRight->u.diadic.right->u.node->data.intval
                    );
                } else {
                    newRight = IRO_NewLinear(nd->type);
                    *newRight = *nd;
                    newRight->index = ++IRO_NumLinear;
                    newConst = IRO_NewLinear(right->type);
                    *newConst = *right;
                    newConst->index = ++IRO_NumLinear;
                    node = IRO_NewENode(right->u.node->type);
                    *node = *right->u.node;
                    newConst->u.node = node;
                    newRight->u.diadic.right = newConst;
                    newRight->u.diadic.left = leftRight;
                    left->u.diadic.right = newRight;
                    addedRight = TRUE;
                }
                IRO_LocateFather_Cut_And_Paste_Without_Nopping(nd, left);
                nd->type = IROLinearNop;
                nd->expr = NULL;
                if (addedLeft) {
                    right = left->u.diadic.right;
                    next = right->next;
                    right->next = newLeft;
                    newLeft->next = next;
                } else {
                    right->type = IROLinearNop;
                    right->expr = NULL;
                }
                if (addedRight) {
                    next = leftRight->next;
                    leftRight->next = newConst;
                    newConst->next = newRight;
                    newRight->next = next;
                }
                *changed = TRUE;
                return;
            } else if (IRO_IsIntConstant(right) && IRO_IsIntConstant(left)) {
                CInt64 leftValue;
                CInt64 rightValue;

                leftValue = left->u.node->data.intval;
                rightValue = right->u.node->data.intval;
                nd->type = IROLinearOperand;
                nd->nodetype = EINTCONST;
                nd->u.node = IRO_NewENode(left->u.node->type);
                *nd->u.node = *left->u.node;
                nd->u.node->data.intval = CMach_CalcIntDiadic(type, leftValue, '*', rightValue);
                left->type = IROLinearNop;
                right->type = IROLinearNop;
                *changed = TRUE;
            }
        }
    }
}

static void fn_005B74C0(IROLinear* nd, Boolean isEntry, void* arg) {
    IRODependenceSearch* search = arg;
    IRODependenceAccess* access = search->access;
    Boolean found = *search->found;

    if (!isEntry && nd->type == IROLinearOp1Arg && nd->nodetype == EINDIRECT) {
        if (IRO_IsVariable(nd) == IRO_DependenceLoop->induction->var->object) {
            if (found) {
                access->flags |= 0x1000;
                access->flags |= 0x100;
            } else {
                access->flags |= 0x1000;
                *search->found = TRUE;
            }
        }
    }
}

static inline Boolean IsInductionVariable(Object* object) {
    return object == IRO_DependenceLoop->induction->var->object;
}

static void fn_005B6EB0(IRODependenceAccess* access, IROLinear* address) {
    IROAddrRecord301 rec;
    CInt64 size;
    CInt64 val;
    IRODependenceSearch search;
    SInt32 elementSize;
    Boolean seen;
    IROElmList* term;

    elementSize = access->linear->unk18->size;
    CInt64_SetLong(&val, elementSize);
    size = val;
    if (address->type == IROLinearOperand && address->u.node->type == EOBJREF) {
        access->flags |= 1;
        access->flags |= 0x800;
        access->address->linear = access->linear->u.monadic;
        access->address->numObjRefs++;
        func_005512E0(address, &access->address->objRefs, IRO_Alloc);
        return;
    }
    if (address->nodetype != EADD) {
        access->flags |= 0x40;
        access->address->linear = access->linear->u.monadic;
        return;
    }
    func_005513A0(&rec, access->linear->u.monadic);
    func_005510D0(address, &rec, IRO_Alloc);
    *access->address = rec;
    if (rec.numObjRefs == 1) {
        access->flags |= 1;
        if (rec.numInts && !rec.numMisc) {
            access->flags |= 2;
        } else if (!rec.numInts && rec.numMisc) {
            access->flags |= 4;
        } else {
            access->flags |= 8;
        }
        seen = FALSE;
        for (term = rec.misc; term; term = term->next) {
            IROLinear* nd;
            IROLinear* factor;
            IROLinear* var;
            Object* object;
            Boolean bad;

            nd = term->element;
            bad = FALSE;
            factor = NULL;
            if (nd->type == IROLinearOp2Arg &&
                nd->nodetype == EMUL &&
                IRO_IsIntConstant(nd->u.diadic.right) &&
                IRO_IsVariable(term->element->u.diadic.left)) {
                factor = term->element->u.diadic.right;
                var = term->element->u.diadic.left;
            } else {
                var = term->element;
                if (var->type != IROLinearOp1Arg || var->nodetype != EINDIRECT) {
                    access->flags |= 0x200;
                    bad = TRUE;
                }
            }
            if (!bad) {
                object = IRO_IsVariable(var);
                if (object) {
                    if (IsInductionVariable(object)) {
                        if (!seen) {
                            seen = TRUE;
                        } else {
                            access->flags |= 0x100;
                        }
                        if (factor) {
                            if (CInt64_Equal(factor->u.node->data.intval, size)) {
                                access->flags |= 0x400;
                                access->linear->flags |= 0x2000;
                                access->linear->flags |= 0x10000;
                                access->address->unused = term;
                                access->scale = term->element->u.diadic.right;
                                term->element = term->element->u.diadic.left;
                                if (IRO_DependenceMode) {
                                    IRO_DependenceMode(elementSize, access);
                                }
                            } else {
                                access->flags |= 0x80;
                            }
                        } else {
                            if (CInt64_IsOne(&size)) {
                                access->flags |= 0x400;
                                access->linear->flags |= 0x2000;
                                access->linear->flags |= 0x10000;
                                access->address->unused = term;
                                if (IRO_DependenceMode) {
                                    IRO_DependenceMode(elementSize, access);
                                }
                            } else {
                                access->flags |= 0x80;
                            }
                        }
                    } else {
                        bad = TRUE;
                    }
                } else {
                    bad = TRUE;
                }
            }
            if (bad) {
                search.found = &seen;
                search.access = access;
                IRO_WalkTree_ps2(term->element, (IROWalkTreeArgFunc_ps2)fn_005B74C0, &search);
            }
        }
        if ((access->flags & 0x400) &&
            ((access->flags & 0x80) || (access->flags & 0x100) || (access->flags & 0x200))) {
            access->flags &= ~0x400;
            access->linear->flags &= ~0x2000;
            access->linear->flags &= ~0x10000;
            access->address->unused = NULL;
        }
    } else {
        if (rec.numObjRefs == 0) {
            seen = FALSE;
            for (term = rec.misc; term; term = term->next) {
                IROLinear* nd;
                IROLinear* factor;
                IROLinear* var;
                Object* object;
                Boolean bad;

                nd = term->element;
                bad = FALSE;
                factor = NULL;
                if (nd->type == IROLinearOp2Arg &&
                    nd->nodetype == EMUL &&
                    IRO_IsIntConstant(nd->u.diadic.right) &&
                    IRO_IsVariable(term->element->u.diadic.left)) {
                    factor = term->element->u.diadic.right;
                    var = term->element->u.diadic.left;
                } else {
                    var = term->element;
                    if (var->type != IROLinearOp1Arg || var->nodetype != EINDIRECT) {
                        access->flags |= 0x200;
                        bad = TRUE;
                    }
                }
                if (!bad) {
                    object = IRO_IsVariable(var);
                    if (object) {
                        if (IsInductionVariable(object)) {
                            if (!seen) {
                                seen = TRUE;
                            } else {
                                access->flags |= 0x100;
                            }
                            if (factor) {
                                if (CInt64_Equal(factor->u.node->data.intval, size)) {
                                    access->flags |= 0x400;
                                    access->linear->flags |= 0x2000;
                                    access->linear->flags |= 0x10000;
                                    access->address->unused = term;
                                    access->scale = term->element->u.diadic.right;
                                    term->element = term->element->u.diadic.left;
                                    if (IRO_DependenceMode) {
                                        IRO_DependenceMode(elementSize, access);
                                    }
                                } else {
                                    access->flags |= 0x80;
                                }
                            } else {
                                if (CInt64_IsOne(&size)) {
                                    access->flags |= 0x400;
                                    access->linear->flags |= 0x2000;
                                    access->linear->flags |= 0x10000;
                                    access->address->unused = term;
                                    if (IRO_DependenceMode) {
                                        IRO_DependenceMode(elementSize, access);
                                    }
                                } else {
                                    access->flags |= 0x80;
                                }
                            }
                        } else {
                            bad = TRUE;
                        }
                    } else {
                        bad = TRUE;
                    }
                }
                if (bad) {
                    search.found = &seen;
                    search.access = access;
                    IRO_WalkTree_ps2(term->element, (IROWalkTreeArgFunc_ps2)fn_005B74C0, &search);
                }
            }
        }
        if ((access->flags & 0x400) &&
            ((access->flags & 0x80) || (access->flags & 0x100) || (access->flags & 0x200))) {
            access->flags &= ~0x400;
            access->linear->flags &= ~0x2000;
            access->linear->flags &= ~0x10000;
            access->address->unused = NULL;
        }
        if (!(access->flags & 0x400)) {
            access->flags |= 0x40;
            *access->address = rec;
        }
    }
}

static inline IRODependenceAccess* NewAccess(IROLinear* nd) {
    IRODependenceAccess* access;
    IROLinear* address;
    IROList list;
    Boolean first;
    Boolean changed;

    access = IRO_Alloc(sizeof(IRODependenceAccess));
    access->address = IRO_Alloc(sizeof(IROAddrRecord301));
    func_005513A0(access->address, NULL);
    access->flags = 0;
    access->linear = nd;
    access->scale = NULL;
    access->next = NULL;
    access->number = ++IRO_DependenceNumAssignments;
    address = access->linear->u.monadic;
    first = TRUE;
    IRO_InitList(&list);
    IRO_DuplicateExpr(address, &list);
    IRO_WalkTree_ps2(list.tail, (IROWalkTreeArgFunc_ps2)fn_005B7A80, NULL);
    while (changed || first) {
        changed = FALSE;
        IRO_WalkTree_ps2(list.tail, (IROWalkTreeArgFunc_ps2)fn_005B7520, &changed);
        first = FALSE;
    }
    fn_005B6EB0(access, list.tail);
    return access;
}

static void fn_005B6DB0(IROLinear* nd, Boolean isEntry, void* arg) {
    IRODependenceAssignment* assignment;
    IRODependenceAccess* access;

    if (!isEntry && nd->type == IROLinearOp1Arg && nd->nodetype == EINDIRECT) {
        assignment = arg;
        access = NewAccess(nd);
        if (!assignment->loads) {
            assignment->loads = access;
        } else {
            assignment->lastLoad->next = access;
        }
        assignment->lastLoad = access;
    }
}

static void fn_005B6CB0(IRODependenceAssignment* assignment) {
    IROLinear* nd;

    nd = assignment->linear;
    nd = nd->u.diadic.left;
    if (nd->type == IROLinearOp1Arg && nd->nodetype == EINDIRECT) {
        assignment->stores = NewAccess(nd);
    } else {
        CError_FATAL(1775);
    }
}

static void fn_005B6C70(IROLinear* nd, Boolean isEntry, IRODependenceAssignment* assignment) {
    if (isEntry &&
        nd != assignment->linear &&
        nd != IRO_DependenceLoop->induction->nd &&
        (nd->flags & IROLF_Reffed) &&
        IRO_IsAssignment(nd)) {
        assignment->flags |= 0x20;
    }
}

void ps2_dep_assignment_5B6B50(IROLinear* nd) {
    IRODependenceAssignment* assignment;

    assignment = IRO_Alloc(sizeof(IRODependenceAssignment));
    assignment->strong = NULL;
    assignment->weak = NULL;
    assignment->linear = nd;
    assignment->loads = NULL;
    assignment->lastLoad = NULL;
    assignment->stores = NULL;
    assignment->next = NULL;
    assignment->flags = 0;
    assignment->x24 = NULL;
    switch (nd->type) {
        case IROLinearOp1Arg:
        case IROLinearOp2Arg:
            IRO_WalkTree_ps2(nd, (IROWalkTreeArgFunc_ps2)fn_005B6C70, assignment);
            if (assignment->linear->type == IROLinearOp2Arg) {
                IRO_WalkTree_ps2(
                    assignment->linear->u.diadic.right,
                    (IROWalkTreeArgFunc_ps2)fn_005B6DB0,
                    assignment
                );
                if (assignment->linear->nodetype == EASS) {
                    IRO_WalkTree_ps2(
                        assignment->linear->u.diadic.left->u.monadic,
                        (IROWalkTreeArgFunc_ps2)fn_005B6DB0,
                        assignment
                    );
                } else {
                    IRO_WalkTree_ps2(
                        assignment->linear->u.diadic.left,
                        (IROWalkTreeArgFunc_ps2)fn_005B6DB0,
                        assignment
                    );
                }
            } else if (assignment->linear->type == IROLinearOp1Arg) {
                IRO_WalkTree_ps2(
                    assignment->linear->u.monadic, (IROWalkTreeArgFunc_ps2)fn_005B6DB0, assignment
                );
            }
            fn_005B6CB0(assignment);
            break;
        default:
            CError_FATAL(1830);
    }
    assignment->number = ++IRO_DependenceFlags;
    if (!IRO_LoopAssignmentListHead) {
        IRO_LoopAssignmentListHead = assignment;
    } else {
        IRO_DependenceHeadRecord->next = assignment;
    }
    IRO_DependenceHeadRecord = assignment;
}

void IRO_BuildInOutLists(
    IRONaturalLoop* loop, void (*mode)(SInt32 size, IRODependenceAccess* access), int* count
) {
    IRONode* node;
    IROLinear* nd;

    IRO_DependenceFlags = 0;
    IRO_DependenceLoop = loop;
    IRO_DependenceMode = mode;
    node = IRO_FirstNode;
    IRO_LoopAssignmentListHead = NULL;
    IRO_DependenceNumAssignments = 0;
    for (; node; node = node->nextnode) {
        if (Bv_IsBitSet(node->index, loop->nodes)) {
            IRO_DependenceCurrentNode = node;
            for (nd = node->first; nd; nd = nd->next) {
                if (!(nd->flags & IROLF_Reffed) &&
                    nd != loop->induction->nd &&
                    IRO_IsAssignment(nd)) {
                    ps2_dep_assignment_5B6B50(nd);
                }
                if (nd == node->last) {
                    break;
                }
            }
        }
    }
    if (IRO_LoopAssignmentListHead) {
        IRO_DependenceResult = IRO_DependenceHeadRecord->stores;
    } else {
        IRO_DependenceResult = NULL;
    }
    *count = IRO_DependenceNumAssignments;
}

void IRO_FreeLoopAssignmentList(void) {
    IRO_LoopAssignmentListHead = NULL;
}
#endif
