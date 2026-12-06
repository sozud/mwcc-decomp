#include "compiler/mwcc_core.h"
#include "compiler/IrOptimizer.h"
#if MWCC_ARM
#include "compiler/CPrep.h" // cparamblkptr (IRO_Setup)
#endif
#include "compiler/IroCSE.h"
#include "compiler/IroDump.h"
#include "compiler/IroEmptyLoop.h"
#include "compiler/IroEval.h"
#include "compiler/IroExprRegeneration.h"
#include "compiler/IroFlowgraph.h"
#include "compiler/IroJump.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroLoop.h"
#include "compiler/IroLoopVector.h"
#include "compiler/IroPointerAnalysis.h"
#include "compiler/IroPropagate.h"
#include "compiler/IroRangePropagation.h"
#include "compiler/IroSerializeAssignments.h"
#include "compiler/IroSubable.h"
#include "compiler/IroTransform.h"
#include "compiler/IroUnrollLoop.h"
#include "compiler/IROUseDef.h"
#include "compiler/IroUtil.h"
#include "compiler/IroVars.h"
#if MWCCPSP
#include "compiler/IROUseDef.h"
#include "compiler/IroEval.h"
#endif
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/enode.h"
#include "compiler/InlineAsm.h"
#include "compiler/InlineAsmPPC.h"
#include "compiler/objects.h"

#if MWCC_OLD_LATE
// debug: the linear IR after each phase (src/psp/optimizer/IroTrace301.c)
extern void IRO_TraceLinear(char* phase);
#define IRO_DumpAfterPhase(str, graph) (IRO_TraceLinear(str), IRO_DumpAfterPhase(str, graph))
#define IRO_TRACE(str) IRO_TraceLinear(str)

#endif
Boolean DoScalarize;
Boolean DoLinearize;
Boolean EarlyReturn;
Boolean IRO_CPFirstTime;
Boolean VectorPhaseCalledFromUnroll;
Boolean IRO_Log;
static Boolean stIsSetup;
#if MWCCPSP
// IRO_Setup's hook table, one global each (addresses in config/PSP_3_0_1/symbols.manual.txt).
// The original initializes hooks 0, 1, 9, 10 and 20 to defaults (0x4C3EC0,
// 0x4C40A0, 0x4C4380, 0x4C43C0, 0x55EC40); the native build needs them too.
IROHook IRO_Hook0, IRO_Hook2, IRO_Hook3, IRO_Hook5, IRO_Hook6, IRO_Hook7, IRO_Hook8;
IROHook IRO_Hook9, IRO_Hook10, IRO_Hook11, IRO_Hook12, IRO_Hook14, IRO_Hook15;
IROHook IRO_Hook16, IRO_Hook17, IRO_Hook18, IRO_Hook19, IRO_Hook20;
void (*IRO_GetLogFileNameHook)(char* buf, int size);
Boolean (*IRO_IsAddressMultiplyHook)(IROLinear* linear);
void (*IRO_GetAsmEffectsHook)(Statement* stmt, IROAsmEffects* effects);
IROAsmEffects IRO_EmptyAsmEffects;
Boolean IRO_HasDivide;
Boolean IRO_HasCosCall;
Boolean IRO_HasSinCall;
#endif

static void CountRefToObject(Object* object, int depth) {
    static unsigned short LoopUsage[] = {1, 4, 16, 64};
    int index = depth;

    if (index > 3) {
        index = 3;
    }

    object->u.var.info->usage += LoopUsage[index];
    object->u.var.info->used = TRUE;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1032)
#endif
static void CountARef(IROLinear* node, int depth) {
    Object* object;

    object = node->u.node->data.objref;
    CError_ASSERT(78, object->datatype != DALIAS);

    if (object->datatype == DLOCAL && object->u.var.info) {
        CountRefToObject(object, depth);
        if ((node->flags & IROLF_Used) && (node->flags & IROLF_Assigned)) {
            CountRefToObject(object, depth);
        }

#if MWCC_ARM
        // b137 (0x54CA58): a reference under an EINFO node takes no address
        if (!(node->flags & (IROLF_Immind | IROLF_InInfo)) && !object->u.var.info->noregister) {
#else
        if (!(node->flags & IROLF_Immind) && !object->u.var.info->noregister) {
#endif
            object->u.var.info->noregister = 2;
        }
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

static void CountDoubleInd(IROLinear* node, int depth) {
    if (IRO_IsVariable(node)) {
        CountARef(node->u.monadic, depth);
    } else if (node->type == IROLinearOp2Arg) {
        if (node->nodetype == EADD) {
            CountDoubleInd(node->u.diadic.left, depth);
            CountDoubleInd(node->u.diadic.right, depth);
        } else if (IRO_IsAddressMultiply(node)) {
            if (IRO_IsVariable(node->u.diadic.left)) {
                CountARef(node->u.diadic.left->u.monadic, depth);
            }
        }
    }
}

static void CountUsage(void) {
    IRONode* fnode = IRO_FirstNode;
    IROLinear* node;

    if (IRO_FirstNode) {
        for (; fnode; fnode = fnode->nextnode) {
            for (node = fnode->first; node; node = node->next) {
                if (IS_LINEAR_ENODE(node, EOBJREF)) {
                    CountARef(node, fnode->loopdepth);
                } else if (IS_LINEAR_MONADIC(node, EINDIRECT)) {
                    CountDoubleInd(node->u.monadic, fnode->loopdepth);
                }

                if (node->type == IROLinearAsm) {
                    IAEffects effects;
                    int i;

                    CodeGen_GetAsmEffects(node->u.asm_stmt, &effects);
                    for (i = 0; i < effects.numoperands; i++) {
                        Object* object = effects.operands[i].object;
                        if (object->datatype == DLOCAL && object->u.var.info) {
                            CountRefToObject(object, fnode->loopdepth);
                            if (effects.operands[i].type == IAEffect_AddressOf &&
                                !object->u.var.info->noregister) {
                                object->u.var.info->noregister = 2;
                            }
                        }
                    }
                }

                if (node == fnode->last) {
                    break;
                }
            }
        }
    } else {
        for (node = IRO_FirstLinear; node; node = node->next) {
            if (IS_LINEAR_ENODE(node, EOBJREF)) {
                CountARef(node, 0);
            } else if (IS_LINEAR_MONADIC(node, EINDIRECT)) {
                CountDoubleInd(node->u.monadic, 0);
            }
        }
    }

    IRO_CheckForUserBreak();
}

#if MWCCPSP && !MWCC_ARM // mwccarm: b137's driver is at the end of the file
// 3.0.1's driver: every pass has its own copts switch (set from the
// optimization level by IRO_SetOptimizerOptions, 0x4C4800), the pass loop
// runs only when one of them is on, and the passes are new (decompose and
// recompose of aggregates, conditional simplification, loop reversal, live
// range splitting...). Callees without a known name keep their address.
extern void IRO_ResetDumpTicks(void);
extern void IRO_DumpBeforePhase(char* name, Boolean force);
extern void IRO_CollapseLogicalSelections(Statement* stmt);
extern Statement* IRO_PreLinearize301(Statement* stmt);
extern void IRO_CollectAddressedLabels(IROLinear* first, IROLinear* last);
extern void IRO_DoTransformations301(IROLinear* first);
extern void IRO_EvaluateStandardFunctionCalls(IROLinear* first);
extern void IRO_DecomposeAssignments(void);
extern void IRO_RangePropagateInFNodes(int unused);
extern void IRO_UseDef301(void);
extern Boolean IRO_DeadStore(void);
extern Boolean IRO_PropagateSelfAssignments(void);
extern void IRO_SimplifyIfThenElse(void);
extern Boolean IRO_PullOutInvariantAssignments(void);
extern Boolean IRO_RemoveAllEmptyLoops(void);
extern void IRO_LoopReversal(void);
extern void IRO_DoCommonLoopTransformations(void);
extern void func_0058EB60(void);
extern void func_00594C60(void);
extern void IRO_RecomposeAssignments(void);
extern void IRO_UnpromoteTypesLinear(IROLinear* first, IROLinear* last, Boolean flag);
extern void IRO_RepositionCode(void);
extern void IRO_TransformSelfAssignmentsToAssignments(IROLinear* first);
extern void IRO_CountUsage(void);
extern void IRO_ZapVarPtrs301(void);

extern SInt32 data_00624664; // how many definitions (IROUseDef301.c)
extern SInt32 data_006242F4; // how many uses
extern void* data_006242B8;
extern void* data_00625304;
extern void* data_00624C38;
extern void* data_006242BC;

Statement* IRO_Optimizer(Object* func, Statement* statements) {
    Boolean changed;
    Boolean c;
    int passCount;
    int pass;

    CError_ASSERT(165, stIsSetup);

    FunctionName = func;
    IRO_Depends = NULL;

    IRO_SetupForUserBreakChecking();
    IRO_ResetDumpTicks();

    IRO_Dump("Starting function %s\n", func ? func->name->name : "Init-code");
    IRO_Dump("--------------------------------------------------------------------------------\n");

    if (copts.opt_collapselogicalselectionintobittest) {
        if (copts.opt_treetransformation) {
            IRO_TransformTree(statements);
        }
        IRO_CollapseLogicalSelections(statements);
    }
    if (copts.opt_prelinearize) {
        statements = IRO_PreLinearize301(statements);
    }
    if (copts.opt_treetransformation) {
        IRO_TransformTree(statements);
    }

    IRO_Linearize(statements);
#if MWCC_OLD_LATE
    IRO_TRACE("IRO_Linearize");
#endif

    CurStat = NULL;
    IRO_FirstExpr = NULL;
    IRO_LastExpr = NULL;
    IRO_FirstAssign = NULL;
    IRO_LastAssign = NULL;
    IRO_NumNodes = 0;
    IRO_FirstNode = NULL;
    IRO_LastNode = NULL;
    IRO_NodeTable = NULL;
    data_00624664 = 0;
    data_006242F4 = 0;
    data_006242B8 = NULL;
    data_00625304 = NULL;
    data_00624C38 = NULL;
    data_006242BC = NULL;

    IRO_CollectAddressedLabels(IRO_FirstLinear, IRO_LastLinear);
    if (copts.opt_arithtransformation) {
        IRO_DoTransformations301(IRO_FirstLinear);
    }
#if MWCC_OLD_LATE
    IRO_TRACE("IRO_DoTransformations");
#endif

    IRO_BuildFlowgraph(IRO_FirstLinear);
    IRO_DumpAfterPhase("IRO_BuildflowGraph", FALSE);
#if !MWCC_OLD_LATE
    IRO_EvaluateStandardFunctionCalls(IRO_FirstLinear);
    IRO_DumpAfterPhase("IRO_EvaluateStandardFunctionCalls", FALSE);
#endif

    if (copts.opt_serializeassignments) {
        IRO_SerializeAllAssignments();
        IRO_DumpAfterPhase("IRO_SerializeAllAssignments", FALSE);
    }
#if !MWCC_OLD_LATE
    if (copts.opt_decomposeaggregates) {
        IRO_DecomposeAssignments();
        IRO_DumpAfterPhase("IRO_DecomposeAssignments", FALSE);
    }
#endif

    IRO_FindAllVars();
    if (copts.warn_uninitializedvar) {
        IRO_CheckInit();
    }

    if (copts.opt_optimizecontrolflow || copts.deadcode) {
        changed = FALSE;
        if (copts.opt_optimizecontrolflow) {
            changed = IRO_EvaluateConditionals();
            IRO_DumpAfterPhase("IRO_EvaluateConditionals", FALSE);
        }
        if (!DisableDueToAsm && copts.deadcode) {
            changed |= IRO_RemoveUnreachable();
            IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);
        }
        if (copts.opt_optimizecontrolflow) {
            changed |= IRO_RemoveRedundantJumps();
            IRO_DumpAfterPhase("IRO_RemoveRedundantJumps", FALSE);
        }
        if (copts.opt_optimizecontrolflow) {
            changed |= IRO_DoJumpChaining();
            IRO_DumpAfterPhase("IRO_DoJumpChaining", FALSE);
        }
        if (!DisableDueToAsm) {
            changed |= IRO_RemoveLabels();
            IRO_DumpAfterPhase("IRO_RemoveLabels()", FALSE);
        }
        if (changed) {
            IRO_BuildFlowgraph(IRO_FirstLinear);
            IRO_DumpAfterPhase("IRO_BuildflowGraph--1", FALSE);
        }
    }

    if (!DisableDueToAsm &&
#if MWCC_OLD_LATE
        (copts.opt_arithtransformation ||
         copts.commonsubs ||
         copts.deadcode ||
         copts.deadstore ||
         copts.opt_foldconstants ||
         copts.logopts /* 3.0.1 unknownEE */
         ||
         copts.loopinvariants ||
         copts.opt_markcounterloops ||
         copts.opt_marknonregtemps ||
         copts.opt_optimizecontrolflow ||
         copts.opt_optimizenonregaccess ||
         copts.propagation ||
         copts.opt_removeemptyloops ||
         copts.opt_reverseloops ||
         copts.opt_rotateloops ||
         copts.opt_scalarize ||
         copts.lifetimes ||
         (copts.unrolling && !copts.optimizesize) ||
         (copts.strengthreduction && !copts.optimizesize))) {
#else
        (copts.opt_arithtransformation ||
         copts.commonsubs ||
         copts.deadcode ||
         copts.deadstore ||
         copts.opt_foldconstants ||
         copts.unknownEE[0] ||
         copts.loopinvariants ||
         copts.opt_markcounterloops ||
         copts.opt_marknonregtemps ||
         copts.opt_optimizecontrolflow ||
         copts.opt_optimizenonregaccess ||
         copts.propagation ||
         copts.opt_removeemptyloops ||
         copts.opt_reverseloops ||
         copts.opt_rotateloops ||
         copts.opt_scalarize ||
         copts.lifetimes ||
         (copts.unrolling && !copts.optimizesize) ||
         (copts.strengthreduction && !copts.optimizesize))) {
#endif
        passCount = copts.multiplepasses ? 2 : 1;
        IRO_DumpBeforePhase("IRO pass loop", FALSE);
        for (pass = 0; pass < passCount; pass++) {
            IRO_Dump("*****************\n");
            IRO_Dump("Dumps for pass = %d\n", pass);
            IRO_Dump("*****************\n");

            if (pass == 0) {
                IRO_SetLoopDepth();
            }
            if (copts.opt_scalarize) {
                IRO_ScalarizeClassDataMembers();
                IRO_DumpAfterPhase("IRO_ScalarizeClassDataMembers", FALSE);
            }
            if (copts.propagation) {
                IRO_CopyAndConstantPropagation();
                IRO_DumpAfterPhase("IRO_CopyAndConstantPropagation", FALSE);
                IRO_ExpressionPropagation();
                IRO_DumpAfterPhase("IRO_ExpressionPropagation", FALSE);
#if !MWCC_OLD_LATE
                IRO_RangePropagateInFNodes(0);
#endif
                IRO_DumpAfterPhase("IRO_RangePropagateInFNodes", FALSE);
                IRO_UpdateFlagsOnInts(IRO_FirstLinear);
            }
            if (copts.deadstore || copts.propagation) {
                IRO_UseDef301();
                IRO_DumpAfterPhase("IRO_UseDef", FALSE);
                if (copts.deadstore) {
                    IRO_DeadStore();
                    IRO_DumpAfterPhase("IRO_DeadStore", FALSE);
                }
                if (copts.propagation) {
                    IRO_PropagateSelfAssignments();
                    IRO_DumpAfterPhase("IRO_PropagateSelfAssignments", FALSE);
                }
            }

            IRO_UpdateVars();
            if (copts.opt_foldconstants) {
                IRO_ConstantFolding();
                IRO_DumpAfterPhase("IRO_ConstantFolding", FALSE);
            }
            if (copts.opt_optimizecontrolflow) {
                IRO_EvaluateConditionals();
                IRO_DumpAfterPhase("IRO_EvaluateConditionals", FALSE);
            }
            if (copts.deadcode) {
                IRO_RemoveUnreachable();
                IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);
            }
            if (copts.opt_optimizecontrolflow) {
                IRO_SimplifyConditionals();
                IRO_DumpAfterPhase("IRO_SimplifyConditionals", FALSE);
            }
            if (copts.opt_optimizecontrolflow) {
                IRO_SimplifyIfThenElse();
                IRO_DumpAfterPhase("IRO_SimplifyIfThenElse", FALSE);
            }

            if (pass == 0) {
                c = FALSE;
                if (copts.loopinvariants) {
                    IRO_PullOutInvariantAssignments();
                    IRO_DumpAfterPhase("IRO_PullOutInvariantAssignments", FALSE);
                }
                if (copts.opt_removeemptyloops) {
                    c = IRO_RemoveAllEmptyLoops();
                    IRO_DumpAfterPhase("IRO_RemoveAllEmptyLoops", FALSE);
                }
                while (c) {
                    if (copts.loopinvariants) {
                        c = IRO_PullOutInvariantAssignments();
                        IRO_DumpAfterPhase("IRO_PullOutInvariantAssignments", FALSE);
                    }
                    if (c && copts.opt_removeemptyloops) {
                        c = IRO_RemoveAllEmptyLoops();
                        IRO_DumpAfterPhase("IRO_RemoveAllEmptyLoops", FALSE);
                    }
                }
                if (copts.opt_reverseloops) {
                    IRO_LoopReversal();
                    IRO_DumpAfterPhase("IRO_LoopReversal", FALSE);
                }
                if (copts.unrolling && !copts.optimizesize) {
                    IRO_LoopUnroller();
                    IRO_DumpAfterPhase("IRO_LoopUnroller", FALSE);
                }
#if MWCC_OLD_LATE
                if (copts.loopinvariants ||
                    copts.opt_markcounterloops ||
                    copts.opt_marknonregtemps ||
                    copts.opt_optimizenonregaccess ||
                    copts.opt_rotateloops ||
#else
                if (copts.loopinvariants ||
                    copts.opt_markcounterloops ||
                    copts.opt_marknonregtemps ||
                    copts.opt_optimizenonregaccess ||
                    copts.opt_rotateloops ||
#endif
                    (copts.strengthreduction && !copts.optimizesize)) {
                    IRO_DoCommonLoopTransformations();
                    IRO_SetLoopDepth();
                    IRO_DumpAfterPhase("IRO_DoCommonLoopTransformations", FALSE);
#if MWCC_OLD_LATE
                } else if (copts.opt_removeemptyloops ||
                           copts.opt_reverseloops ||
#else
                } else if (copts.opt_removeemptyloops ||
                           copts.opt_reverseloops ||
#endif
                           (copts.unrolling && !copts.optimizesize)) {
                    IRO_SetLoopDepth();
                }
            }

            if (copts.propagation) {
                IRO_CopyAndConstantPropagation();
                if (copts.opt_foldconstants) {
                    IRO_ConstantFolding();
                }
                if (copts.opt_optimizecontrolflow) {
                    IRO_EvaluateConditionals();
                    // b119 (0x4D0C07): no loop depth recount after the second pass's conditionals
#if V301_SINCE(120)
                    IRO_SetLoopDepth();
#endif
                }
                IRO_DumpAfterPhase(
                    "Second pass:IRO_CopyAndConstantPropagation, IRO_ConstantFolding, IRO_EvaluateConditionals",
                    FALSE
                );
            }

            if (copts.commonsubs) {
                if (pass == 0) {
                    if (!copts.deadstore && !copts.propagation) {
                        IRO_UseDef301();
                    }
                    func_0058EB60();
                }
                IRO_CommonSubs();
                IRO_DumpAfterPhase("IRO_CommonSubs", FALSE);
            }

            IRO_UpdateFlagsOnInts(IRO_FirstLinear);
            IRO_UpdateVars();
            if (copts.opt_arithtransformation) {
                IRO_DoTransformations301(IRO_FirstLinear);
                IRO_DumpAfterPhase("IRO_DoTransformations", FALSE);
            }
            if (copts.opt_foldconstants) {
                IRO_ConstantFolding();
                IRO_DumpAfterPhase("IRO_ConstantFolding", FALSE);
            }

            do {
                do {
                    IRO_UpdateFlagsOnInts(IRO_FirstLinear);
                    changed = FALSE;
                    if (copts.deadcode) {
                        IRO_RemoveUnreachable();
                        IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);
                    }
                    if (copts.opt_optimizecontrolflow) {
                        changed = IRO_RemoveRedundantJumps();
                        IRO_DumpAfterPhase("IRO_RemoveRedundantJumps", FALSE);
                    }
                    changed |= IRO_RemoveLabels();
                    IRO_DumpAfterPhase("IRO_RemoveLabels", FALSE);
                    if (copts.opt_optimizecontrolflow) {
                        changed |= IRO_DoJumpChaining();
                        IRO_DumpAfterPhase("IRO_DoJumpChaining", FALSE);
                    }
                    if (copts.propagation) {
                        changed |= IRO_CopyAndConstantPropagation();
                        IRO_DumpAfterPhase("IRO_CopyAndConstantPropagation", FALSE);
                        if (copts.opt_foldconstants) {
                            IRO_ConstantFolding();
                            IRO_DumpAfterPhase("IRO_ConstantFolding", FALSE);
                        }
                    }
                    if (copts.deadstore || copts.propagation) {
                        IRO_UseDef301();
                        IRO_DumpAfterPhase("IRO_UseDef", FALSE);
                        if (copts.deadstore) {
                            changed |= IRO_DeadStore();
                            IRO_DumpAfterPhase("IRO_DeadStore", FALSE);
                        }
                        if (copts.propagation) {
                            changed |= IRO_PropagateSelfAssignments();
                            IRO_DumpAfterPhase("IRO_PropagateSelfAssignments", FALSE);
                        }
                    }
                    if (copts.opt_optimizecontrolflow) {
                        changed |= IRO_EvaluateConditionals();
                        IRO_DumpAfterPhase("IRO_EvaluateConditionals", FALSE);
                    }
                } while (changed);
                if (copts.opt_removeemptyloops) {
                    changed = IRO_RemoveAllEmptyLoops();
                    IRO_DumpAfterPhase("IRO_RemoveAllEmptyLoops", FALSE);
                }
            } while (changed);
        }

        if (copts.lifetimes) {
            IRO_UseDef301();
            IRO_SplitLifetimes();
            IRO_DumpAfterPhase("IRO_SplitLifetimes", FALSE);
        }
#if MWCC_OLD_LATE
        if (copts.logopts /* 3.0.1 unknownEE */) {
#else
        if (copts.unknownEE[0]) {
#endif
            IRO_ComputeSuccPred();
            func_00594C60();
        }
        if (copts.opt_arithtransformation) {
            IRO_DoTransformations301(IRO_FirstLinear);
            IRO_DumpAfterPhase("IRO_DoTransformations", FALSE);
        }
    }

    if (!DisableDueToAsm && copts.opt_scalarize) {
        IRO_RewriteBitFieldTemps();
        IRO_DumpAfterPhase("IRO_RewriteBitFieldTemps", FALSE);
    }

#if !MWCC_OLD_LATE
    if (copts.opt_recomposeaggregates) {
        IRO_RecomposeAssignments();
        IRO_DumpAfterPhase("IRO_RecomposeAssignments", FALSE);
        if (copts.propagation) {
            IRO_CopyAndConstantPropagation();
            IRO_DumpAfterPhase("IRO_CopyAndConstantPropagation", FALSE);
        }
        if (copts.deadstore) {
            IRO_UseDef301();
            IRO_DumpAfterPhase("IRO_UseDef", FALSE);
            IRO_DeadStore();
            IRO_DumpAfterPhase("IRO_DeadStore", FALSE);
        }
    }
#endif

    if (!DisableDueToAsm && copts.opt_pointer_analysis && func) {
        IRO_AnalyzePointers(func);
    }

    if (!DisableDueToAsm) {
        IRO_RegenerateExpressions();
        IRO_DumpAfterPhase("IRO_RegenerateExpressions", FALSE);
    }

    if (copts.opt_unpromotetypes && !DisableDueToAsm) {
        IRO_UnpromoteTypesLinear(IRO_FirstLinear, IRO_LastLinear, TRUE);
        IRO_DumpAfterPhase("IRO_UnpromoteTypesLinear", FALSE);
    }

    if (copts.opt_arithtransformation) {
        IRO_DoTransformations301(IRO_FirstLinear);
        IRO_DumpAfterPhase("IRO_DoTransformations", FALSE);
    }

#if !MWCC_OLD_LATE
    if (copts.opt_optimizecontrolflow && copts.opt_repositioncode && !DisableDueToAsm) {
        IRO_BuildFlowgraph(IRO_FirstLinear);
        IRO_RepositionCode();
        IRO_DumpAfterPhase("IRO_RepositionCode", FALSE);
    }
#endif

    IRO_TransformSelfAssignmentsToAssignments(IRO_FirstLinear);
    IRO_CountUsage();
#if !MWCC_OLD_LATE
    IRO_SetLoopDepth();
#endif
    IRO_DumpBeforePhase("IRO_Delinearize", FALSE);

    statements = IRO_Delinearize(IRO_FirstNode, NULL);
    IRO_ZapVarPtrs301();
    freeoheap();
    return statements;
}
#elif !MWCC_ARM
#if OLD_IS(OLD_233)
Boolean IRO_B233RangeResult;
#endif
Statement* IRO_Optimizer(Object* func, Statement* statements) {
    Boolean changed;
    int pass;
    int passCount;

    CError_ASSERT(234, stIsSetup);

    DisableDueToAsm = FALSE;
    FunctionName = func;
    DoScalarize = TRUE;
    DoLinearize = TRUE;
    EarlyReturn = FALSE;
    IRO_Depends = NULL;
    LoopOptimizerRun = FALSE;
    IRO_IsLeafFunction = TRUE;
    IRO_FunctionHasReturn = FALSE;

    IRO_SetupForUserBreakChecking();

    IRO_Dump("Starting function %s\n", func ? func->name->name : "Init-code");
    IRO_Dump("--------------------------------------------------------------------------------\n");

    if (DoLinearize) {
        IRO_PreLinearize(statements);
    }
    if (copts.optimizationlevel > 0) {
        IRO_TransformTree(statements);
    }

    VectorPhaseCalledFromUnroll = FALSE;

    IRO_Linearize(statements);

    CurStat = NULL;

    IRO_FirstExpr = NULL;
    IRO_LastExpr = NULL;
    IRO_FirstAssign = NULL;
    IRO_LastAssign = NULL;
    IRO_FirstVarUse = NULL;
    IRO_LastVarUse = NULL;
    IRO_FirstNode = NULL;
    IRO_LastNode = NULL;

    if (copts.optimizationlevel > 0) {
        IRO_DoTransformations();
    }

    IRO_BuildFlowgraph(IRO_FirstLinear);
    IRO_DumpAfterPhase("IRO_BuildflowGraph", FALSE);

    IRO_FindAllVars();
#if MWCC_OLD_011126_LINE
    IRO_CheckInit(); // 011126 (0x43AA30): no warn_uninitializedvar, always
#else
#if OLD_IS(OLD_233)
    if (COPTS_T.warn_uninitializedvar) {
#else
    if (copts.warn_uninitializedvar) {
#endif
        IRO_CheckInit();
    }
#endif

#if OLD_IS(OLD_233)
    if (!DisableDueToAsm && copts.optimizationlevel > 0 && COPTS_T.opt_pointer_analysis && func) {
#else
    if (!DisableDueToAsm && copts.optimizationlevel > 0 && copts.opt_pointer_analysis && func) {
#endif
        IRO_AnalyzePointers(func);
        if (copts.propagation && IRO_EvaluateDefinitePointers(func)) {
            IRO_UpdateFlagsOnInts();
            IRO_UpdateVars();
            IRO_DumpAfterPhase("IRO_EvaluateDefinitePointers", FALSE);
        }
    }

    if (copts.optimizationlevel > 0) {
        changed = IRO_EvaluateConditionals();

        if (!DisableDueToAsm) {
            changed |= IRO_RemoveUnreachable();
            IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);
        }

        changed |= IRO_RemoveRedundantJumps();
        IRO_DumpAfterPhase("IRO_RemoveRedundantJumps", FALSE);

        if (!DisableDueToAsm) {
            changed |= IRO_RemoveLabels();
            IRO_DumpAfterPhase("IRO_RemoveLabels()", FALSE);
        }

        if (changed) {
            IRO_BuildFlowgraph(IRO_FirstLinear);
            IRO_DumpAfterPhase("IRO_BuildflowGraph--1", FALSE);
        }
    }

    if (!DisableDueToAsm && copts.optimizationlevel > 0) {
        passCount = copts.multiplepasses ? 2 : 1;
        IRO_CPFirstTime = TRUE;
        for (pass = 0; pass < passCount; pass++) {
            IRO_Dump("*****************\n");
            IRO_Dump("Dumps for pass=%d\n", pass);
            IRO_Dump("*****************\n");

            if (DoScalarize) {
                IRO_ScalarizeClassDataMembers();
            }
            IRO_DumpAfterPhase("IRO_ScalarizeClassDataMembers", FALSE);

            if (copts.propagation) {
                IRO_CopyAndConstantPropagation();
                IRO_CPFirstTime = FALSE;
                IRO_ExpressionPropagation();
                IRO_DumpAfterPhase("Copy and constant propagation", FALSE);

#if OLD_IS(OLD_233)
                // 2.3.3's IRO_RangePropagateInFNode (0x4CA2C0) never clears its
                // result: it starts as the caller's bl, which holds the pass
                // (0x43E89C), so the second pass always recomputes succ/pred
                IRO_B233RangeResult = pass != 0;
#endif
                IRO_RangePropagateInFNode();
                IRO_DumpAfterPhase("IRO_RangePropagateInFNode", FALSE);
                IRO_UpdateFlagsOnInts();
            }

            IRO_DumpAfterPhase("IRO_ExpressionPropagation", FALSE);

            if (copts.deadstore || copts.propagation) {
                IRO_UseDef(copts.deadstore, copts.propagation);
            }
            IRO_DumpAfterPhase("after IRO_UseDef", FALSE);

            IRO_UpdateVars();
            IRO_ConstantFolding();
            IRO_DumpAfterPhase("IRO_ConstantFolding", FALSE);

            IRO_EvaluateConditionals();
            IRO_RemoveUnreachable();
            IRO_SimplifyConditionals();

// 2.3.3's IRO_Optimizer (0x43E99C) has no empty-loop pass and no unroller
#if !OLD_IS(OLD_233)
            if (pass == 1 && copts.optimizationlevel > 2) {
                IRO_RenumberInts();
                IRO_DumpAfterPhase("Before IRO_FindEmptyLoops", FALSE);
                IRO_FindEmptyLoops();
                IRO_DumpAfterPhase("After IRO_FindEmptyLoops", FALSE);
                IRO_RenumberInts();
            }

            if (copts.unrolling && !copts.optimizesize && pass == 0) {
                IRO_DumpAfterPhase("Before IRO_LoopUnroller", FALSE);
                IRO_LoopUnroller();
                IRO_DumpAfterPhase("After IRO_LoopUnroller", FALSE);
                IRO_RenumberInts();
            }
#endif

            VectorPhaseCalledFromUnroll = FALSE;

            if (pass == 0 && (copts.loopinvariants || copts.strengthreduction)) {
                IRO_DumpAfterPhase("Before IRO_FindLoops", FALSE);
                IRO_FindLoops();
                LoopOptimizerRun = TRUE;
                IRO_SetLoopDepth();
            }
            IRO_DumpAfterPhase("After IRO_FindLoops", FALSE);

            if (copts.propagation) {
                IRO_CopyAndConstantPropagation();
                IRO_ConstantFolding();
                IRO_EvaluateConditionals();
            }

            IRO_DumpAfterPhase(
                "Second pass:IRO_CopyAndConstantPropagation, IRO_ConstantFolding, IRO_EvaluateConditionals",
                FALSE
            );

            if (copts.commonsubs) {
                IRO_FindExpressions(NULL, FALSE);
            }

            if (copts.commonsubs) {
                IRO_ComputeAvail();
                IRO_CommonSubs();
            }
            IRO_DumpAfterPhase("IRO_CommonSubs", FALSE);

            IRO_UpdateFlagsOnInts();
            IRO_UpdateVars();
            IRO_DoTransformations();
            IRO_ConstantFolding();

            do {
                IRO_UpdateFlagsOnInts();
                changed = FALSE;

                if (copts.deadcode) {
                    IRO_RemoveUnreachable();
                }
                IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);

                changed |= IRO_RemoveRedundantJumps();
                IRO_DumpAfterPhase("IRO_RemoveRedundantJumps", FALSE);

                changed |= IRO_RemoveLabels();
                IRO_DumpAfterPhase("IRO_RemoveLabels", FALSE);

                changed |= IRO_DoJumpChaining();
                IRO_DumpAfterPhase("IRO_DoJumpChaining", FALSE);

                if (copts.propagation) {
                    IRO_RenumberInts();
                    IRO_DumpAfterPhase("Before IRO_CopyAndConstantPropagation", FALSE);
                    changed |= IRO_CopyAndConstantPropagation();
                    IRO_DumpAfterPhase("After IRO_CopyAndConstantPropagation", FALSE);
                    IRO_ConstantFolding();
                }

                if (copts.deadstore || copts.propagation) {
                    changed |= IRO_UseDef(copts.deadstore, copts.propagation);
                }
                IRO_DumpAfterPhase("IRO_UseDef", FALSE);

                changed |= IRO_EvaluateConditionals();
                IRO_DumpAfterPhase("IRO_EvaluateConditionals", FALSE);
            } while (changed);
        }

        if (copts.lifetimes) {
            IRO_UseDef(FALSE, FALSE);
            IRO_SplitLifetimes();
        }

        IRO_DoTransformations();
        IRO_DumpAfterPhase("Before RebuildCondExpressions", FALSE);
    }

    IRO_RenumberInts();
    IRO_DumpAfterPhase("before IRO_RewriteBitFieldTemps", FALSE);
    IRO_RewriteBitFieldTemps();
    IRO_DumpAfterPhase("After IRO_RewriteBitFieldTemps", FALSE);

#if OLD_IS(OLD_233)
    // 2.3.3 (0x43EB9A): the usage counts are taken before the expressions
    // are regenerated
    CountUsage();
#endif

    if (!DisableDueToAsm) {
        IRO_RegenerateExpressions();
        IRO_DumpAfterPhase("IRO_RegenerateExpressions", FALSE);
    }

#if !OLD_IS(OLD_233)
    CountUsage();
#endif

    IRO_DumpAfterPhase("After IRO_Optimizer", FALSE);

    statements = IRO_Delinearize(IRO_FirstNode, NULL);

#if MWCC_OLD && !OLD_IS(OLD_233)
    // b69 0x43AC68 (2.3.3 narrows at the end of IRO_TransformTree instead)
    IRO_NarrowExpressions(statements);

#endif
    IRO_ZapVarPtrs();
#if !MWCC_OLD_011126_LINE && !OLD_IS(OLD_B69)
    // b69 (0x43AC6E) and 011126 (0x43AF1B) keep the register flags CountUsage set
    ResetVars();
#endif
    freeoheap();
    return statements;
}
#endif

#if MWCCPSP
static Boolean ENodeArraysHaveBeenInitialized;

void IRO_Setup(IROHooks* hooks) {
    if (!stIsSetup) {
        IRO_Log = FALSE;
        if (!ENodeArraysHaveBeenInitialized) {
            IRO_InitializeNodeNamesArray();
            IRO_InitializeIsAssociativeENodeTypeArray();
            IRO_InitializeIsSubableOpArray();
            IRO_InitializeIsArithmeticOpArray();
            IRO_InitializeAssignmentOpArray();
            IRO_InitializeComplementaryOpArray();
            IRO_InitializeComplementaryOpLogicalArray();
            IRO_InitializeNonAssignmentOpArray();
            IRO_InitializeAssignmentFoldingFunctionArray();
            IRO_InitializeIRO_IsModifyOpArray();
            IRO_InitializeIRO_IsAssignOpArray();
            ENodeArraysHaveBeenInitialized = TRUE;
        }
        if (hooks) {
            IRO_Hook0 = hooks->hook0;
            IRO_IsAddressMultiplyHook = hooks->isAddressMultiply;
            IRO_Hook2 = hooks->hook2;
            IRO_Hook3 = hooks->hook3;
            IRO_GetAsmEffectsHook = hooks->getAsmEffects;
            IRO_Hook5 = hooks->hook5;
            IRO_Hook6 = hooks->hook6;
            IRO_Hook7 = hooks->hook7;
            IRO_Hook8 = hooks->hook8;
            IRO_Hook9 = hooks->hook9;
            IRO_Hook10 = hooks->hook10;
            IRO_Hook11 = hooks->hook11;
            IRO_Hook12 = hooks->hook12;
            IRO_GetLogFileNameHook = hooks->getLogFileName;
            IRO_Hook14 = hooks->hook14;
            IRO_Hook15 = hooks->hook15;
            IRO_Hook16 = hooks->hook16;
            IRO_Hook17 = hooks->hook17;
            IRO_Hook18 = hooks->hook18;
            IRO_Hook19 = hooks->hook19;
            IRO_Hook20 = hooks->hook20;
        }
#if MWCC_ARM
        if (!cparamblkptr->request) { // b137: only for a compile request
            IRO_SetupDump();
        }
#else
        IRO_SetupDump();
#endif
        stIsSetup = TRUE;
    }
}
#else
void IRO_Setup(void) {
    static Boolean ENodeArraysHaveBeenInitialized;

    if (!stIsSetup) {
        IRO_Log = FALSE;
        IRO_SetupDump();
        if (!ENodeArraysHaveBeenInitialized) {
            IRO_InitializeNodeNamesArray();
            IRO_InitializeIsAssociativeENodeTypeArray();
            IRO_InitializeIsSubableOpArray();
            IRO_InitializeAssignmentOpArray();
            IRO_InitializeComplementaryOpArray();
            IRO_InitializeComplementaryOpLogicalArray();
            IRO_InitializeNonAssignmentOpArray();
            IRO_InitializeAssignmentFoldingFunctionArray();
            IRO_InitializeIRO_IsModifyOpArray();
            IRO_InitializeIRO_IsAssignOpArray();
            ENodeArraysHaveBeenInitialized = TRUE;
        }
        stIsSetup = TRUE;
    }
}
#endif

#if MWCC_ARM
// b137 (0x4F5000): the panel code hands it the parameter block; b137's own switches (the
// options laid out as its CParser.h has them), then each level's passes from one test, chained
void IRO_UpdateOptimizerOptions(CompilerLinkerParamBlk* params) {
    CompilerLinkerOptions* o = (CompilerLinkerOptions*)params->options;

    o->unk206[0] = 0;
    o->opt_prelinearize = 1;
    o->opt_generateconditionalassignments = 0;
    o->opt_alwaysdumpopts = 0;
    o->opt_movepostops = 0;
    o->opt_findoptimalunrollfactor = 1;
    o->opt_findoptimalvectorunrollfactor = 1;
    o->opt_unrollpostloop = 1;
    o->opt_unrollvectorpostloop = 1;
    o->opt_createvectortemps = 1;
    o->opt_unpromotetypes = 0;
    o->opt_dumptypes = 0;
    o->opt_scalarizebitfields = 1;
    o->opt_propagatemultiplydivideassignments = 1;
    o->opt_moveinvariantsinaddressexpr = 1;
    o->opt_convertfpconsts = 1;
    o->opt_transformcounterloops = 0;
    o->opt_markcounterloops = 0;
    o->opt_markvariablecounterloops = 0;
    o->opt_pulloutconstants = 0;
    o->opt_defineargorder = 0;
    o->opt_useexpressioncostswhenlinearizingassignments = 0;
    o->opt_intelcompareoplinearizationhack = 0;
    o->opt_rearrangemultiplesubscripts = 0;
    o->opt_returnloopdepthinstatementvalue = 0;
    o->opt_marknonregtemps = 0;
    o->opt_addgotounrolledlooptest = 0;
    o->opt_addtogetherconstantpartsoftreeexpressions = 1;
    o->opt_propagateequivalentscalartypes = 0;
    o->opt_unpromoteenumtointconversions = 0;
    o->opt_unpromotemultipliestochartype = 1;
    o->opt_dospecialmultiplyunpromotion = 0;
    o->opt_docrossconversionofinductionreference = 0;
    o->opt_intrinsicfunctioncallscanhavesideeffects = 1;
    o->opt_collapselogicalselectionintobittest_uselonglong = 0;
    o->opt_serializeassignments = 0;
    o->opt_branchlessexpensivethandiv = 0;
    o->opt_econdsfromarithmeticexpressions = 1;
    o->opt_altransformlandtoand = 1;
    o->opt_removetailrecursions = 0;
    o->strengthreductionstrict = 1;
    o->opt_optimizecontrolflow = ((SInt8)o->optimization_level >= 1);
    o->opt_repositioncode = o->opt_optimizecontrolflow;
    o->opt_foldconstants = o->opt_repositioncode;
    o->opt_rebuildlogicals = o->opt_foldconstants;
    o->opt_rebuildconditionals = o->opt_rebuildlogicals;
    o->opt_arithtransformation = o->opt_rebuildconditionals;
    o->opt_treetransformation = o->opt_arithtransformation;
    o->opt_scalarize = o->opt_treetransformation;
    o->deadcode = o->opt_scalarize;
    o->propagation = ((SInt8)o->optimization_level >= 2);
    o->opt_obeyfunceffects = o->propagation;
    o->opt_collapselogicalselectionintobittest = o->opt_obeyfunceffects;
    o->commonsubs = o->opt_collapselogicalselectionintobittest;
    o->deadstore = o->commonsubs;
    o->vectorizeloops = ((SInt8)o->optimization_level >= 3);
    o->unrolling = o->vectorizeloops;
    o->lifetimes = o->unrolling;
    o->strengthreduction = o->lifetimes;
    o->loopinvariants = o->strengthreduction;
    o->opt_removeemptyloops = o->loopinvariants;
    o->opt_optimizenonregaccess = o->opt_removeemptyloops;
    o->opt_rotateloops = o->opt_optimizenonregaccess;
    o->unk20A[0] = ((SInt8)o->optimization_level >= 4);
}
#elif MWCCPSP
// 3.0.1 (0x4C4800): each optimizer switch from the optimization level
#if !MWCC_OLD // 3.0.1 (b219 0x4C4800, b210 0x4D0FF0, b198 0x4D0C80): the fixed settings, then
// each optimization level's passes set from one test, chained
void IRO_UpdateOptimizerOptions(void) {
    copts.unknownEE[0] = 0;
    copts.opt_prelinearize = 1;
    copts.opt_generateconditionalassignments = 0;
    copts.opt_alwaysdumpopts = 0;
    copts.opt_movepostops = 0;
    copts.opt_findoptimalunrollfactor = 1;
    copts.opt_findoptimalvectorunrollfactor = 1;
    copts.opt_unrollpostloop = 1;
    copts.opt_unrollvectorpostloop = 1;
    copts.opt_createvectortemps = 1;
    copts.opt_unpromotetypes = 0;
    copts.opt_dumptypes = 0;
    copts.opt_scalarizebitfields = 1;
    copts.opt_propagatemultiplydivideassignments = 1;
    copts.opt_moveinvariantsinaddressexpr = 1;
    copts.opt_convertfpconsts = 1;
    copts.opt_markcounterloops = 0;
    copts.opt_markvariablecounterloops = 0;
    copts.opt_pulloutconstants = 0;
    copts.opt_defineargorder = 0;
    copts.opt_useexpressioncostswhenlinearizingassignments = 0;
    copts.opt_intelcompareoplinearizationhack = 0;
    copts.opt_rearrangemultiplesubscripts = 0;
    copts.opt_returnloopdepthinstatementvalue = 0;
    copts.opt_marknonregtemps = 0;
    copts.opt_addgotounrolledlooptest = 0;
    copts.opt_addtogetherconstantpartsoftreeexpressions = 1;
    copts.opt_propagateequivalentscalartypes = 0;
    copts.opt_unpromoteenumtointconversions = 0;
    copts.opt_unpromotemultipliestochartype = 1;
    copts.opt_dospecialmultiplyunpromotion = 0;
    copts.opt_docrossconversionofinductionreference = 0;
    copts.opt_intrinsicfunctioncallscanhavesideeffects = 1;
    copts.opt_collapselogicalselectionintobittest_uselonglong = 0;
    copts.opt_serializeassignments = 0;
    copts.opt_branchlessexpensivethandiv = 0;
#if PS2_BEFORE(103)
    copts.strengthreductionstrict = 0; // b95 (0x4CEA3B); b119 sets 1
#else
    copts.strengthreductionstrict = 1;
#endif

    copts.opt_optimizecontrolflow = ((SInt8)copts.optimizationlevel >= 1);
    copts.opt_repositioncode = copts.opt_optimizecontrolflow;
    copts.opt_foldconstants = copts.opt_repositioncode;
    copts.opt_rebuildlogicals = copts.opt_foldconstants;
    copts.opt_rebuildconditionals = copts.opt_rebuildlogicals;
    copts.opt_arithtransformation = copts.opt_rebuildconditionals;
    copts.opt_treetransformation = copts.opt_arithtransformation;
    copts.opt_scalarize = copts.opt_treetransformation;
    copts.deadcode = copts.opt_scalarize;

    copts.propagation = ((SInt8)copts.optimizationlevel >= 2);
    copts.opt_collapselogicalselectionintobittest = copts.propagation;
    copts.commonsubs = copts.opt_collapselogicalselectionintobittest;
    copts.deadstore = copts.commonsubs;

    copts.vectorizeloops = ((SInt8)copts.optimizationlevel >= 3);
    copts.opt_scalarizeliveranges = copts.vectorizeloops;
    copts.opt_recomposeaggregates = copts.opt_scalarizeliveranges;
    copts.opt_decomposeaggregates = copts.opt_recomposeaggregates;
    copts.unrolling = copts.opt_decomposeaggregates;
    copts.lifetimes = copts.unrolling;
    copts.strengthreduction = copts.lifetimes;
    copts.loopinvariants = copts.strengthreduction;
    copts.opt_removeemptyloops = copts.loopinvariants;
    copts.opt_optimizenonregaccess = copts.opt_removeemptyloops;
    copts.opt_rotateloops = copts.opt_optimizenonregaccess;

    copts.multiplepasses = ((SInt8)copts.optimizationlevel >= 4);
}
#else
void IRO_UpdateOptimizerOptions(void) {
    copts.deadcode = '\0' < copts.optimizationlevel;
    copts.commonsubs = '\x01' < copts.optimizationlevel;
    copts.loopinvariants = '\x02' < copts.optimizationlevel;
    copts.propagation = copts.commonsubs;
    copts.deadstore = copts.commonsubs;
    copts.strengthreduction = copts.loopinvariants;
#if MWCC_OLD_LATE
    copts.strengthreductionstrict = 0;
    copts.logopts /* 3.0.1 unknownEE */ = 0;
#else
    copts.strengthreductionstrict = 1;
    copts.unknownEE[0] = 0;
#endif
    copts.lifetimes = copts.loopinvariants;
    copts.unrolling = copts.loopinvariants;
    copts.vectorizeloops = copts.loopinvariants;
    copts.multiplepasses = '\x03' < copts.optimizationlevel;
    copts.opt_scalarize = copts.deadcode;
    copts.opt_prelinearize = 1;
    copts.opt_treetransformation = copts.deadcode;
    copts.opt_arithtransformation = copts.deadcode;
    copts.opt_rebuildconditionals = copts.deadcode;
    copts.opt_rebuildlogicals = copts.deadcode;
    copts.opt_generateconditionalassignments = 0;
    copts.opt_removeemptyloops = copts.loopinvariants;
    copts.opt_alwaysdumpopts = 0;
    copts.opt_rotateloops = copts.loopinvariants;
    copts.opt_optimizenonregaccess = copts.loopinvariants;
    copts.opt_movepostops = 0;
    copts.opt_findoptimalunrollfactor = 1;
    copts.opt_findoptimalvectorunrollfactor = 1;
    copts.opt_unrollpostloop = 1;
    copts.opt_unrollvectorpostloop = 1;
    copts.opt_createvectortemps = 1;
    copts.opt_unpromotetypes = 0;
    copts.opt_dumptypes = 0;
    copts.opt_scalarizebitfields = 1;
    copts.opt_propagatemultiplydivideassignments = 1;
    copts.opt_moveinvariantsinaddressexpr = 1;
    copts.opt_convertfpconsts = 1;
    copts.opt_markcounterloops = 0;
    copts.opt_markvariablecounterloops = 0;
    copts.opt_pulloutconstants = 0;
    copts.opt_defineargorder = 0;
    copts.opt_useexpressioncostswhenlinearizingassignments = 0;
    copts.opt_intelcompareoplinearizationhack = 0;
    copts.opt_rearrangemultiplesubscripts = 0;
    copts.opt_returnloopdepthinstatementvalue = 0;
    copts.opt_marknonregtemps = 0;
    copts.opt_addgotounrolledlooptest = 0;
    copts.opt_addtogetherconstantpartsoftreeexpressions = 1;
    copts.opt_propagateequivalentscalartypes = 0;
    copts.opt_unpromoteenumtointconversions = 0;
    copts.opt_unpromotemultipliestochartype = 1;
    copts.opt_dospecialmultiplyunpromotion = 0;
    copts.opt_docrossconversionofinductionreference = 0;
    copts.opt_intrinsicfunctioncallscanhavesideeffects = 1;
    copts.opt_collapselogicalselectionintobittest = copts.commonsubs;
    copts.opt_collapselogicalselectionintobittest_uselonglong = 0;
    copts.opt_foldconstants = copts.deadcode;
    copts.opt_optimizecontrolflow = copts.deadcode;
    copts.opt_serializeassignments = 0;
    copts.opt_branchlessexpensivethandiv = 0;
    copts.opt_repositioncode = copts.deadcode;
    copts.opt_decomposeaggregates = copts.loopinvariants;
    copts.opt_recomposeaggregates = copts.loopinvariants;
    copts.opt_scalarizeliveranges = copts.loopinvariants;
}
#endif
#endif
#if MWCCPSP

#endif
void IRO_Cleanup(void) {
    if (stIsSetup) {
        IRO_CleanupDump();
        stIsSetup = FALSE;
    }
}

#if !MWCCPSP // 3.0.1: in the backend's CodeGen.c (src/psp/backend), different flags
void CodeGen_UpdateOptimizerOptions(void) {
    copts.deadcode = copts.optimizationlevel >= 1;
    copts.commonsubs = copts.propagation = copts.optimizationlevel >= 2;
    copts.loopinvariants = copts.strengthreduction = copts.lifetimes = copts.deadstore =
        copts.unrolling = copts.vectorizeloops = copts.optimizationlevel >= 3;
    copts.multiplepasses = copts.optimizationlevel >= 4;
}
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 10 // b137 asserts
extern void IRO_ResetDumpTicks(void);
extern void IRO_DumpBeforePhase(char* name, Boolean force);
extern void IRO_CollapseLogicalSelections(Statement* stmt);
extern Statement* IRO_PreLinearize301(Statement* stmt);
extern void IRO_CollectAddressedLabels(IROLinear* first, IROLinear* last);
extern void IRO_DoTransformations301(IROLinear* first);
extern void IRO_EvaluateStandardFunctionCalls(IROLinear* first);
extern void IRO_DecomposeAssignments(void);
extern void IRO_RangePropagateInFNodes(int unused);
extern void IRO_UseDef301(void);
extern Boolean IRO_DeadStore(void);
extern Boolean IRO_PropagateSelfAssignments(void);
extern void IRO_SimplifyIfThenElse(void);
extern Boolean IRO_PullOutInvariantAssignments(void);
extern Boolean IRO_RemoveAllEmptyLoops(void);
extern void IRO_LoopReversal(void);
extern void IRO_DoCommonLoopTransformations(void);
extern void func_0058EB60(void);
extern void func_00594C60(void);
extern void IRO_RecomposeAssignments(void);
extern void IRO_UnpromoteTypesLinear(IROLinear* first, IROLinear* last, Boolean flag);
extern void IRO_RepositionCode(void);
extern void IRO_TransformSelfAssignmentsToAssignments(IROLinear* first);
extern void IRO_CountUsage(void);
extern void IRO_ZapVarPtrs301(void);
extern Boolean IRO_IsOptimizable(Statement* stmt);
extern void IRO_DoECONDTransformations(IROLinear* first);
extern void ExpandIR_Dump(Statement* stmts, Object* func);

extern SInt32 data_00624664; // how many definitions (IROUseDef301.c)
extern SInt32 data_006242F4; // how many uses
extern void* data_006242B8;
extern void* data_00625304;
extern void* data_00624C38;
extern void* data_006242BC;

// 0x4F4E60
static Boolean IRO_DoUnrolling(void) {
    return copts.unrolling && !copts.optimizesize;
}

// 0x4F4E40
static Boolean IRO_DoStrengthReduction(void) {
    return copts.strengthreduction && !copts.optimizesize;
}

// 0x4F4E10: the vectorizer needs the back end's hooks
static Boolean IRO_DoVectorizing(void) {
    return copts.vectorizeloops && IRO_Hook11 && IRO_Hook7 && IRO_Hook8;
}

// 0x4F4E80
static void IRO_ForgetAddressedLabels(void) {
    IRO_AddressedLabels = NULL;
}

// 0x4F4110: 3.0.1's driver as b137 orders it. A function the optimizer cannot follow (volatile or
// aligned accesses, assembly it cannot model; IRO_IsOptimizable) is only linearized and put back.
// Two of its passes are reached only through pragmas and are not here: tail recursion removal
// (opt_removetailrecursions, 0x56DB30) and the loop vectorizer (vectorizeloops, 0x51ED30).
Statement* IRO_Optimizer(Object* func, Statement* statements) {
    Boolean changed;
    Boolean c;
    int passCount;
    int pass;

    CError_ASSERT(165, stIsSetup);

    FunctionName = func;
    IRO_Depends = NULL;

    IRO_SetupForUserBreakChecking();
    IRO_ResetDumpTicks();

    IRO_Dump("Starting function %s\n", func ? func->name->name : "Init-code");
    IRO_Dump("--------------------------------------------------------------------------------\n");

    DisableDueToAsm = !IRO_IsOptimizable(statements);
    if (copts.opt_collapselogicalselectionintobittest && !DisableDueToAsm) {
        if (copts.opt_treetransformation) {
            IRO_TransformTree(statements);
        }
        IRO_CollapseLogicalSelections(statements);
    }
    if (copts.opt_prelinearize) {
        statements = IRO_PreLinearize301(statements);
    }
    if (copts.opt_treetransformation && !DisableDueToAsm) {
        IRO_TransformTree(statements);
    }

    IRO_Linearize(statements);

    CurStat = NULL;
    IRO_FirstExpr = NULL;
    IRO_LastExpr = NULL;
    IRO_FirstAssign = NULL;
    IRO_LastAssign = NULL;
    IRO_NumNodes = 0;
    IRO_FirstNode = NULL;
    IRO_LastNode = NULL;
    IRO_NodeTable = NULL;
    data_00624664 = 0;
    data_006242F4 = 0;
    data_006242B8 = NULL;
    data_00625304 = NULL;
    data_00624C38 = NULL;
    data_006242BC = NULL;

    IRO_CollectAddressedLabels(IRO_FirstLinear, IRO_LastLinear);
    if (copts.opt_arithtransformation && !DisableDueToAsm) {
        IRO_DoTransformations301(IRO_FirstLinear);
    }

    IRO_BuildFlowgraph(IRO_FirstLinear);
    IRO_DumpAfterPhase("IRO_BuildflowGraph", FALSE);
    IRO_FindAllVars();
    if (copts.warn_uninitializedvar) {
        IRO_CheckInit();
    }

    if (!DisableDueToAsm) {
        IRO_EvaluateStandardFunctionCalls(IRO_FirstLinear);
        IRO_DumpAfterPhase("IRO_EvaluateStandardFunctionCalls", FALSE);
        if (copts.opt_serializeassignments) {
            IRO_SerializeAllAssignments();
            IRO_DumpAfterPhase("IRO_SerializeAllAssignments", FALSE);
        }
        if (copts.opt_decomposeaggregates) {
            IRO_DecomposeAssignments();
            IRO_DumpAfterPhase("IRO_DecomposeAssignments", FALSE);
        }

        if (copts.opt_optimizecontrolflow || copts.deadcode) {
            if (copts.opt_optimizecontrolflow) {
                IRO_EvaluateConditionals();
                IRO_DumpAfterPhase("IRO_EvaluateConditionals", FALSE);
            }
            if (copts.deadcode) {
                IRO_RemoveUnreachable();
                IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);
            }
            if (copts.opt_optimizecontrolflow) {
                IRO_RemoveRedundantJumps();
                IRO_DumpAfterPhase("IRO_RemoveRedundantJumps", FALSE);
            }
            if (copts.opt_optimizecontrolflow) {
                IRO_DoJumpChaining();
                IRO_DumpAfterPhase("IRO_DoJumpChaining", FALSE);
            }
            IRO_RemoveLabels();
            IRO_DumpAfterPhase("IRO_RemoveLabels()", FALSE);
        }

        if (copts.opt_arithtransformation ||
            copts.commonsubs ||
            copts.deadcode ||
            copts.deadstore ||
            copts.opt_foldconstants ||
            copts.unk206[0] ||
            copts.loopinvariants ||
            copts.opt_markcounterloops ||
            copts.opt_marknonregtemps ||
            copts.opt_optimizecontrolflow ||
            copts.opt_optimizenonregaccess ||
            copts.propagation ||
            copts.opt_removeemptyloops ||
            copts.opt_removetailrecursions ||
            copts.opt_reverseloops ||
            copts.opt_rotateloops ||
            copts.opt_scalarize ||
            copts.lifetimes ||
            copts.opt_transformcounterloops ||
            IRO_DoUnrolling() ||
            IRO_DoStrengthReduction() ||
            IRO_DoVectorizing()) {
            passCount = copts.unk20A[0] ? 2 : 1;
            IRO_DumpBeforePhase("IRO pass loop", FALSE);
            for (pass = 0; pass < passCount; pass++) {
                IRO_Dump("*****************\n");
                IRO_Dump("Dumps for pass = %d\n", pass);
                IRO_Dump("*****************\n");

                if (pass == 0) {
                    IRO_SetLoopDepth();
                }
                if (copts.opt_scalarize) {
                    IRO_ScalarizeClassDataMembers();
                    IRO_DumpAfterPhase("IRO_ScalarizeClassDataMembers", FALSE);
                }
                if (copts.propagation) {
                    IRO_CopyAndConstantPropagation();
                    IRO_DumpAfterPhase("IRO_CopyAndConstantPropagation", FALSE);
                    IRO_ExpressionPropagation();
                    IRO_DumpAfterPhase("IRO_ExpressionPropagation", FALSE);
                    IRO_RangePropagateInFNodes(0);
                    IRO_DumpAfterPhase("IRO_RangePropagateInFNodes", FALSE);
                    IRO_UpdateFlagsOnInts(IRO_FirstLinear);
                }
                if (copts.deadstore || copts.propagation) {
                    IRO_UseDef301();
                    IRO_DumpAfterPhase("IRO_UseDef", FALSE);
                    if (copts.deadstore) {
                        IRO_DeadStore();
                        IRO_DumpAfterPhase("IRO_DeadStore", FALSE);
                    }
                    if (copts.propagation) {
                        IRO_PropagateSelfAssignments();
                        IRO_DumpAfterPhase("IRO_PropagateSelfAssignments", FALSE);
                    }
                }

                IRO_UpdateVars();
                if (copts.opt_foldconstants) {
                    IRO_ConstantFolding();
                    IRO_DumpAfterPhase("IRO_ConstantFolding", FALSE);
                }
                if (copts.opt_optimizecontrolflow) {
                    IRO_EvaluateConditionals();
                    IRO_DumpAfterPhase("IRO_EvaluateConditionals", FALSE);
                }
                if (copts.deadcode) {
                    IRO_RemoveUnreachable();
                    IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);
                }
                if (copts.opt_optimizecontrolflow) {
                    IRO_SimplifyConditionals();
                    IRO_DumpAfterPhase("IRO_SimplifyConditionals", FALSE);
                }
                if (copts.opt_optimizecontrolflow) {
                    IRO_SimplifyIfThenElse();
                    IRO_DumpAfterPhase("IRO_SimplifyIfThenElse", FALSE);
                }

                if (pass == 0) {
                    c = FALSE;
                    if (copts.loopinvariants) {
                        IRO_PullOutInvariantAssignments();
                        IRO_DumpAfterPhase("IRO_PullOutInvariantAssignments", FALSE);
                    }
                    if (copts.opt_removeemptyloops) {
                        c = IRO_RemoveAllEmptyLoops();
                        IRO_DumpAfterPhase("IRO_RemoveAllEmptyLoops", FALSE);
                    }
                    while (c) {
                        if (copts.loopinvariants) {
                            c = IRO_PullOutInvariantAssignments();
                            IRO_DumpAfterPhase("IRO_PullOutInvariantAssignments", FALSE);
                        }
                        if (c && copts.opt_removeemptyloops) {
                            c = IRO_RemoveAllEmptyLoops();
                            IRO_DumpAfterPhase("IRO_RemoveAllEmptyLoops", FALSE);
                        }
                    }
                    if (copts.opt_reverseloops) {
                        IRO_LoopReversal();
                        IRO_DumpAfterPhase("IRO_LoopReversal", FALSE);
                    }
                    if (IRO_DoUnrolling()) {
                        IRO_LoopUnroller();
                        IRO_DumpAfterPhase("IRO_LoopUnroller", FALSE);
                    }
                    if (copts.loopinvariants ||
                        copts.opt_transformcounterloops ||
                        copts.opt_markcounterloops ||
                        copts.opt_marknonregtemps ||
                        copts.opt_optimizenonregaccess ||
                        copts.opt_rotateloops ||
                        IRO_DoStrengthReduction()) {
                        IRO_DoCommonLoopTransformations();
                        IRO_SetLoopDepth();
                        IRO_DumpAfterPhase("IRO_DoCommonLoopTransformations", FALSE);
                    } else if (copts.opt_removeemptyloops ||
                               IRO_DoVectorizing() ||
                               copts.opt_reverseloops ||
                               IRO_DoUnrolling()) {
                        IRO_SetLoopDepth();
                    }
                }

                if (copts.propagation) {
                    IRO_CopyAndConstantPropagation();
                    if (copts.opt_foldconstants) {
                        IRO_ConstantFolding();
                    }
                    if (copts.opt_optimizecontrolflow) {
                        IRO_EvaluateConditionals();
                        IRO_SetLoopDepth();
                    }
                    IRO_DumpAfterPhase(
                        "Second pass:IRO_CopyAndConstantPropagation, IRO_ConstantFolding, IRO_EvaluateConditionals",
                        FALSE
                    );
                }

                if (copts.commonsubs) {
                    if (pass == 0) {
                        if (!copts.deadstore && !copts.propagation) {
                            IRO_UseDef301();
                        }
                        func_0058EB60();
                    }
                    IRO_CommonSubs();
                    IRO_DumpAfterPhase("IRO_CommonSubs", FALSE);
                }

                IRO_UpdateFlagsOnInts(IRO_FirstLinear);
                IRO_UpdateVars();
                if (copts.opt_arithtransformation) {
                    IRO_DoTransformations301(IRO_FirstLinear);
                    IRO_DumpAfterPhase("IRO_DoTransformations", FALSE);
                }
                if (copts.opt_foldconstants) {
                    IRO_ConstantFolding();
                    IRO_DumpAfterPhase("IRO_ConstantFolding", FALSE);
                }

                do {
                    do {
                        IRO_UpdateFlagsOnInts(IRO_FirstLinear);
                        changed = FALSE;
                        if (copts.deadcode) {
                            IRO_RemoveUnreachable();
                            IRO_DumpAfterPhase("IRO_RemoveUnreachable", FALSE);
                        }
                        if (copts.opt_optimizecontrolflow) {
                            changed = IRO_RemoveRedundantJumps();
                            IRO_DumpAfterPhase("IRO_RemoveRedundantJumps", FALSE);
                        }
                        changed |= IRO_RemoveLabels();
                        IRO_DumpAfterPhase("IRO_RemoveLabels", FALSE);
                        if (copts.opt_optimizecontrolflow) {
                            changed |= IRO_DoJumpChaining();
                            IRO_DumpAfterPhase("IRO_DoJumpChaining", FALSE);
                        }
                        if (copts.propagation) {
                            changed |= IRO_CopyAndConstantPropagation();
                            IRO_DumpAfterPhase("IRO_CopyAndConstantPropagation", FALSE);
                            if (copts.opt_foldconstants) {
                                IRO_ConstantFolding();
                                IRO_DumpAfterPhase("IRO_ConstantFolding", FALSE);
                            }
                        }
                        if (copts.deadstore || copts.propagation) {
                            IRO_UseDef301();
                            IRO_DumpAfterPhase("IRO_UseDef", FALSE);
                            if (copts.deadstore) {
                                changed |= IRO_DeadStore();
                                IRO_DumpAfterPhase("IRO_DeadStore", FALSE);
                            }
                            if (copts.propagation) {
                                changed |= IRO_PropagateSelfAssignments();
                                IRO_DumpAfterPhase("IRO_PropagateSelfAssignments", FALSE);
                            }
                        }
                        if (copts.opt_optimizecontrolflow) {
                            changed |= IRO_EvaluateConditionals();
                            IRO_DumpAfterPhase("IRO_EvaluateConditionals", FALSE);
                        }
                    } while (changed);
                    if (copts.opt_removeemptyloops) {
                        changed = IRO_RemoveAllEmptyLoops();
                        IRO_DumpAfterPhase("IRO_RemoveAllEmptyLoops", FALSE);
                    }
                } while (changed);
            }

            if (copts.lifetimes) {
                IRO_UseDef301();
                IRO_SplitLifetimes();
                IRO_DumpAfterPhase("IRO_SplitLifetimes", FALSE);
            }
            if (copts.unk206[0]) {
                IRO_ComputeSuccPred();
                func_00594C60();
            }
            if (copts.opt_arithtransformation) {
                IRO_DoTransformations301(IRO_FirstLinear);
                IRO_DumpAfterPhase("IRO_DoTransformations", FALSE);
            }
        }

        if (copts.opt_scalarize) {
            IRO_RewriteBitFieldTemps();
            IRO_DumpAfterPhase("IRO_RewriteBitFieldTemps", FALSE);
        }
        if (copts.opt_recomposeaggregates) {
            IRO_RecomposeAssignments();
            IRO_DumpAfterPhase("IRO_RecomposeAssignments", FALSE);
            if (copts.propagation) {
                IRO_CopyAndConstantPropagation();
                IRO_DumpAfterPhase("IRO_CopyAndConstantPropagation", FALSE);
            }
            if (copts.deadstore) {
                IRO_UseDef301();
                IRO_DumpAfterPhase("IRO_UseDef", FALSE);
                IRO_DeadStore();
                IRO_DumpAfterPhase("IRO_DeadStore", FALSE);
            }
        }
        if (copts.opt_pointer_analysis && func) {
            IRO_AnalyzePointers(func);
        }
        IRO_RegenerateExpressions();
        IRO_DumpAfterPhase("IRO_RegenerateExpressions", FALSE);
        if (copts.opt_rebuildconditionals && copts.opt_econdsfromarithmeticexpressions) {
            IRO_DoECONDTransformations(IRO_FirstLinear);
            IRO_DumpAfterPhase("IRO_DoECONDTransformations", FALSE);
        }
        if (copts.opt_unpromotetypes) {
            IRO_UnpromoteTypesLinear(IRO_FirstLinear, IRO_LastLinear, TRUE);
            IRO_DumpAfterPhase("IRO_UnpromoteTypesLinear", FALSE);
        }
        if (copts.opt_arithtransformation) {
            IRO_DoTransformations301(IRO_FirstLinear);
            IRO_DumpAfterPhase("IRO_DoTransformations", FALSE);
        }
        if (copts.opt_optimizecontrolflow && copts.opt_repositioncode) {
            IRO_BuildFlowgraph(IRO_FirstLinear);
            IRO_RepositionCode();
            IRO_DumpAfterPhase("IRO_RepositionCode", FALSE);
        }
    }

    IRO_TransformSelfAssignmentsToAssignments(IRO_FirstLinear);
    IRO_CountUsage();
    IRO_SetLoopDepth();
    IRO_DumpBeforePhase("IRO_Delinearize", FALSE);

    statements = IRO_Delinearize(IRO_FirstNode, NULL);
    IRO_ForgetAddressedLabels();
    IRO_ZapVarPtrs301();
    freeoheap();
    if (copts.dumpir_postiro) {
        ExpandIR_Dump(statements, func);
    }
    return statements;
}
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
