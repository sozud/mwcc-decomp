#include "arm/CMiddleLayer.h"
#include "arm/CodeGen.h"
#include "arm/CIRStream.h"
#include "compiler/CError.h"
#include "compiler/CMangler.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CException.h"
#include "compiler/CScope.h"
#include "compiler/CParser.h"
#include "compiler/COptimizer.h"
#include "compiler/CExpr.h"
#include "compiler/CFunc.h"
#include "compiler/CInit.h"
#include "compiler/CInline.h"
#include "arm/CCallGraph.h"
#include "compiler/CompilerTools.h"
#include "compiler/CPrep.h"
#include "compiler/CTemplateTools.h"
#include "compiler/Exceptions.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/templates.h"
#include "compiler/types.h"
#include "arm/ObjGen.h"
#include "driver/COSToolsCLT.h"
#include "driver/CCompiler.h"
#include "driver/CWPluginsPrivate.h"

// mwccarm 3.0's middle layer: what it keeps of a function (its IR as a
// stream block, 0xE8 bytes in all) hangs off the function object where the
// inliner's data was (u.func.u, +0x2C).

// CParser.c's in 3.0.1: classes to move to the global scope, and functions made of one
// expression, generated at the end of the file
struct ParentCleanup {
    struct ParentCleanup* next;
    TypeClass* tclass;
};

struct SFuncList {
    struct SFuncList* next;
    Object* func;
    Object* obj;
    ENode* expr;
};

static struct SFuncList* cparser_sfunclist; // 0x60689A
static struct ParentCleanup* cparser_parentcleanup; // 0x60689E

// the functions whose code generation waits for the end of the file (0x6068A2)
static ObjectList* CMiddleLayer_Deferred;
static ObjectList* CMiddleLayer_Objects; // 0x6068AA: the objects registered for the middle layer
static SInt32 CMiddleLayer_ObjectDataID; // 0x606896: the object data the stream was saved to
ObjectList* b137_data_0063A1E0; // the deferred data (declaredata)
ObjectList* b137_data_0063CC9C; // the tentative definitions
// the virtual-dispatch thunks to generate at the end of the file (0x63BB18)
ObjectList* cmiddlelayer_thunks;
// b137 keeps the inliner's pending actions here (0x6068A6), allocated from the pools
static CI_Action* CMiddleLayer_Actions;

// 0x44D650
void CMiddleLayer_Init(void) {
    CMiddleLayer_Deferred = NULL;
    CMiddleLayer_Actions = NULL;
    b137_data_0063A1E0 = NULL;
    b137_data_0063CC9C = NULL;
    cparser_parentcleanup = NULL;
    cparser_sfunclist = NULL;
    cmiddlelayer_thunks = NULL;
    CMiddleLayer_ObjectDataID = -1;
    CCallGraph_Init();
}

// 0x44D6B0
void CMiddleLayer_Term(void) {
    CCallGraph_Term();
}

extern UInt8 b137_data_006464B4;

// 0x44D6C0: the deferred code generation level, from the C/C++ Compiler panel
// (initialize_compiler_options); any level defers code generation
void b137_func_0044D6C0(UInt8 level) {
    cmiddlelayer_wholeprogram = level != 0;
    b137_data_006464B4 = level;
    if (cmiddlelayer_wholeprogram) {
        copts.defer_codegen = 1;
    }
}

// 0x44D6F0: the function's middle-layer data; none for an inline function or an intrinsic
CMiddleLayerFuncData* CMiddleLayer_GetFuncData(Object* func) {
    if (func->datatype == DINLINEFUNC) {
        return NULL;
    }
    CError_ASSERT(291, func->datatype == DFUNC || func->datatype == DVFUNC);
    CError_ASSERT(292, !(func->qual & Q_ARM_800000));
    CError_ASSERT(293, IS_TYPE_FUNC(func->type));
    CError_ASSERT(294, !(TYPE_FUNC(func->type)->flags & FUNC_IS_TEMPL));
    if (TYPE_FUNC(func->type)->flags & FUNC_INTRINSIC) {
        return NULL;
    }
    return func->u.func.u.mlfuncdata;
}

// 0x44D7A0
void CMiddleLayer_SetFuncData(Object* func, CMiddleLayerFuncData* data) {
    CError_ASSERT(309, func->datatype == DFUNC || func->datatype == DVFUNC);
    CError_ASSERT(310, !(func->qual & Q_ARM_800000));
    CError_ASSERT(311, IS_TYPE_FUNC(func->type));
    CError_ASSERT(312, !(TYPE_FUNC(func->type)->flags & FUNC_IS_TEMPL));
    CError_ASSERT(313, !(TYPE_FUNC(func->type)->flags & FUNC_INTRINSIC));
    if (func->u.func.u.mlfuncdata) {
        if (func->u.func.u.mlfuncdata->block != data->block) {
            CIRStream_FreeBlock(func->u.func.u.mlfuncdata->block);
        }
    } else {
        func->u.func.u.mlfuncdata = CTool_PoolAlloc(sizeof(CMiddleLayerFuncData));
    }
    *func->u.func.u.mlfuncdata = *data;
}

// 0x44D8E0
void CMiddleLayer_FreeFuncData(Object* func) {
    CError_ASSERT(336, func->datatype == DFUNC || func->datatype == DVFUNC);
    CError_ASSERT(337, !(func->qual & Q_ARM_800000));
    CError_ASSERT(338, IS_TYPE_FUNC(func->type));
    CError_ASSERT(339, !(TYPE_FUNC(func->type)->flags & FUNC_IS_TEMPL));
    CError_ASSERT(340, !(TYPE_FUNC(func->type)->flags & FUNC_INTRINSIC));
    if (func->u.func.u.mlfuncdata) {
        CIRStream_FreeBlock(func->u.func.u.mlfuncdata->block);
        CTool_PoolFree(func->u.func.u.mlfuncdata, sizeof(CMiddleLayerFuncData));
        func->u.func.u.mlfuncdata = NULL;
    }
}

// 0x44D9B0: what a function marked Q_ARM_800000 keeps there instead
void* CMiddleLayer_GetMarkedData(Object* func) {
    CError_ASSERT(357, func->datatype == DFUNC || func->datatype == DVFUNC);
    CError_ASSERT(358, func->qual & Q_ARM_800000);
    return func->u.func.u.mlfuncdata;
}

// 0x44DA00: what declaredata keeps of a data object to emit later
CMiddleLayerDataInit* CMiddleLayer_GetDataInit(Object* obj) {
    switch (obj->datatype) {
        case DFUNC:
        case DVFUNC:
            CError_FATAL(373);
        case DDATA:
            return obj->u.data.mlinit;
        case DABSOLUTE:
            return NULL;
    }
    return NULL;
}

// 0x44DA40: data and functions are registered once
void CMiddleLayer_RegisterObject(Object* obj) {
    ObjectList* list;

    switch (obj->datatype) {
        case DDATA:
        case DFUNC:
        case DVFUNC:
            for (list = CMiddleLayer_Objects; list; list = list->next) {
                if (list->object == obj) {
                    return;
                }
            }
            list = lalloc(sizeof(ObjectList));
            list->object = obj;
            list->next = CMiddleLayer_Objects;
            CMiddleLayer_Objects = list;
            return;
    }
}

// 0x44DA90: an expression walker callback, registers what an object reference names
void CMiddleLayer_RegisterObjRef(ENode* expr) {
    if (expr->type == EOBJREF) {
        CMiddleLayer_RegisterObject(expr->data.objref);
    }
}

// 0x44DAB0: every object the statements refer to: the destructors their
// exception actions call, the objects their expressions reference and the
// objects an asm statement names
void CMiddleLayer_RegisterStatementObjects(Statement* stmt) {
    ExceptionAction* act;
    CMiddleLayerAsmObjects asmobjs;
    CMiddleLayerAsmRef* ref;

    for (; stmt; stmt = stmt->next) {
        for (act = stmt->dobjstack; act; act = act->prev) {
            switch (act->type) {
                case EAT_DESTROYLOCAL:
                    CMiddleLayer_RegisterObject(act->data.destroy_local.dtor);
                    break;
                case EAT_DESTROYLOCALCOND:
                    CMiddleLayer_RegisterObject(act->data.destroy_local_cond.dtor);
                    break;
                case EAT_DESTROYLOCALOFFSET:
                    CMiddleLayer_RegisterObject(act->data.destroy_local_offset.dtor);
                    break;
                case EAT_DESTROYLOCALPOINTER:
                    CMiddleLayer_RegisterObject(act->data.destroy_local_pointer.dtor);
                    break;
                case EAT_DESTROYLOCALARRAY:
                    CMiddleLayer_RegisterObject(act->data.destroy_local_array.dtor);
                    break;
                case EAT_DESTROYPARTIALARRAY:
                    CMiddleLayer_RegisterObject(act->data.destroy_partial_array.dtor);
                    break;
                case EAT_ARM21: // a destructor third, as EAT_DESTROYLOCALCOND
                    CMiddleLayer_RegisterObject(act->data.destroy_local_cond.dtor);
                    break;
                case EAT_DESTROYMEMBER:
                case EAT_DESTROYBASE:
                    CMiddleLayer_RegisterObject(act->data.destroy_member.dtor);
                    break;
                case EAT_ARM19:
                case EAT_ARM20: // a destructor second
                    CMiddleLayer_RegisterObject(act->data.destroy_local.dtor);
                    break;
                case EAT_DESTROYMEMBERCOND:
                    CMiddleLayer_RegisterObject(act->data.destroy_member_cond.dtor);
                    break;
                case EAT_DESTROYMEMBERARRAY:
                    CMiddleLayer_RegisterObject(act->data.destroy_member_array.dtor);
                    break;
                case EAT_DELETEPOINTER:
                case EAT_DELETELOCALPOINTER:
                    CMiddleLayer_RegisterObject(act->data.delete_pointer.deletefunc);
                    break;
                case EAT_DELETEPOINTERCOND:
                    CMiddleLayer_RegisterObject(act->data.delete_pointer_cond.deletefunc);
                    break;
                case EAT_CATCHBLOCK:
                case EAT_ACTIVECATCHBLOCK:
                case EAT_SPECIFICATION:
                case EAT_TERMINATE:
                case EAT_UNK18:
                    break;
                default:
                    CError_FATAL(509);
            }
        }
        switch (stmt->type) {
            case ST_NOP:
            case ST_LABEL:
            case ST_GOTO:
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                break;
            case ST_ASM:
                InlineAsm_GetObjectRefs(stmt, &asmobjs);
                for (ref = asmobjs.refs; ref; ref = ref->next) {
                    if (!ref->isLabel) {
                        CMiddleLayer_RegisterObject(*(Object**)((char*)asmobjs.base + ref->offset));
                    }
                }
                break;
            case ST_RETURN:
                if (!stmt->expr) {
                    break;
                }
            case ST_EXPRESSION:
            case ST_SWITCH:
            case ST_IFGOTO:
            case ST_IFNGOTO:
                CExpr_SearchExprTree(stmt->expr, CMiddleLayer_RegisterObjRef);
                break;
            default:
                CError_FATAL(549);
        }
    }
}

// 0x44DC20: before a function is kept, member pointers and unresolved accesses become constants
static void CMiddleLayer_FoldExpr(ENode* expr) {
    switch (expr->type) {
        case EOBJREF:
            if (expr->data.objref->datatype == DALIAS) {
                CExpr_AliasTransform(expr);
            }
            break;
        case EOBJACCESS:
            if (CIRSTREAM_DATA(expr)->objaccess.x19 && CIRSTREAM_DATA(expr)->objaccess.x14) {
                *expr = *CIRSTREAM_DATA(expr)->objaccess.x14;
                break;
            }
        case EMFPOINTER:
            expr->type = EINTCONST;
            ENode_SetFlags(expr, 0);
            expr->rtype = TYPE(&stsignedlong);
            expr->data.intval = cint64_zero;
            break;
        case E80:
            b137_func_00495FF0(expr, 0);
            break;
    }
}

// 0x44DCE0: a template function (or a template class's member function) is instantiated later
static void CMiddleLayer_AddTemplateAction(Object* obj, CMiddleLayerTemplInst* tinst) {
    TemplClass* templ;
    TemplClassInst* inst;
    void* tmemb;
    CI_Action* action;

    templ = tinst->templ;
    if (templ) {
        inst = CTemplTool_GetTemplClassInst(TYPE_CLASS(templ));
        tmemb = NULL;
    } else {
        if (!(IS_TYPE_FUNC(obj->type) && (obj->qual & Q_IS_TEMPLATED))) {
            CError_FATAL(692);
        }
        tmemb = OBJECT_TEMPL(obj)->parent;
        if (!(OBJECT_TEMPL(obj)->parent->qual & Q_INLINE)) {
            return;
        }
        CError_ASSERT(698, TYPE_FUNC(obj->type)->flags & FUNC_METHOD);
        inst = CTemplTool_GetTemplClassInst(TYPE_METHOD(obj->type)->theclass);
        CError_ASSERT(699, inst);
        templ = (TemplClass*)inst;
    }
    action = CTool_PoolAlloc(sizeof(CI_Action));
    memclrw(action, sizeof(CI_Action));
    action->next = CMiddleLayer_Actions;
    action->obj = obj;
    if (obj->qual & Q_IS_TEMPLATED) {
        action->unk8 = CTemplTool_GetInstanceStack();
    }
    CMiddleLayer_Actions = action;
    if (tinst->member) {
        action->actiontype = CI_ActionMemberFunc;
        action->u.memberfunc.templ = (TemplClass*)inst;
        action->u.memberfunc.inst = (TemplClassInst*)tinst;
        action->u.memberfunc.tmemb = tmemb;
    } else {
        action->actiontype = CI_ActionInlineFunc;
        action->u.inlinefunc.tclass = TYPE_CLASS(templ);
        action->u.inlinefunc.fileoffset = tinst->fileoffset;
        action->u.inlinefunc.stream = tinst->stream;
    }
}

// 0x44DE30: register what the statements (or the expression) use; TRUE when a function they
// call still has to be generated first
Boolean CMiddleLayer_CheckDependencies(Statement* stmts, ENode* expr) {
    ObjectList* list;
    Object* obj;
    CI_Action* scan;
    CI_Action* action;
    CMiddleLayerTemplInst* tinst;
    Boolean result;

    CMiddleLayer_Objects = NULL;
    if (stmts) {
        CMiddleLayer_RegisterStatementObjects(stmts);
    } else {
        CExpr_SearchExprTree(expr, CMiddleLayer_RegisterObjRef);
    }
    result = FALSE;
    for (list = CMiddleLayer_Objects; list; list = list->next) {
        obj = list->object;
        if (obj->datatype == DFUNC || obj->datatype == DVFUNC) {
            for (scan = CMiddleLayer_Actions; scan; scan = scan->next) {
                if (scan->obj == obj) {
                    result = TRUE;
                    break;
                }
            }
            if (scan) {
                continue;
            }
            CError_ASSERT(771, IS_TYPE_FUNC(obj->type));
            if (TYPE_FUNC(obj->type)->flags & FUNC_DEFINED) {
                continue;
            }
            if (TYPE_FUNC(obj->type)->flags & FUNC_AUTO_GENERATED) {
                action = CTool_PoolAlloc(sizeof(CI_Action));
                memclrw(action, sizeof(CI_Action));
                action->next = CMiddleLayer_Actions;
                action->actiontype = CI_ActionDefaultFunc;
                action->obj = obj;
                CMiddleLayer_Actions = action;
                result = TRUE;
                continue;
            }
            if ((tinst = CTemplTool_PendingInstance(obj))) {
                CMiddleLayer_AddTemplateAction(obj, tinst);
                result = TRUE;
                continue;
            }
            if ((obj->qual & Q_INLINE) && obj->u.func.inst) {
                action = CTool_PoolAlloc(sizeof(CI_Action));
                memclrw(action, sizeof(CI_Action));
                action->next = CMiddleLayer_Actions;
                action->obj = obj;
                action->actiontype = CI_ActionTemplateFunc;
                CMiddleLayer_Actions = action;
                result = TRUE;
            }
        } else if (cmiddlelayer_wholeprogram && CParser_IsDataObject(obj)) {
            CInline_ObjectAddrRef(obj);
        }
    }
    return result;
}

static Statement* CMiddleLayer_AsmStmt; // 0x606890
static Boolean CMiddleLayer_AsmMoved; // 0x606894
static Boolean CMiddleLayer_HasAsm; // 0x606895

// 0x44DFA0
static void CMiddleLayer_FindAsm(ENode* expr) {
    switch (expr->type) {
        case EGCCASM:
            if (CMiddleLayer_AsmStmt->expr != expr) {
                CMiddleLayer_AsmMoved = TRUE;
            }
            CMiddleLayer_HasAsm = TRUE;
            break;
    }
}

// 0x44DFD0: an asm expression nested in a statement gets a statement of its own
static void CMiddleLayer_FixAsmStatements(Statement* stmts) {
    Statement* stmt;

    CMiddleLayer_HasAsm = FALSE;
    do {
        for (stmt = stmts; stmt; stmt = stmt->next) {
            CMiddleLayer_AsmStmt = stmt;
            CMiddleLayer_AsmMoved = FALSE;
            switch (stmt->type) {
                case ST_NOP:
                case ST_LABEL:
                case ST_GOTO:
                case ST_ASM:
                    break;
                case ST_RETURN:
                    if (!stmt->expr) {
                        break;
                    }
                case ST_EXPRESSION:
                case ST_SWITCH:
                case ST_IFGOTO:
                case ST_IFNGOTO:
                case ST_BEGINCATCH:
                case ST_ENDCATCH:
                case ST_ENDCATCHDTOR:
                    CExpr_SearchExprTree(stmt->expr, CMiddleLayer_FindAsm);
                    break;
                default:
                    CError_FATAL(905);
            }
            if (CMiddleLayer_AsmMoved) {
                b137_func_004A1850(stmt);
                break;
            }
        }
    } while (CMiddleLayer_AsmMoved);
    if (CMiddleLayer_HasAsm) {
        for (stmt = stmts; stmt; stmt = stmt->next) {
            if (stmt->type == ST_EXPRESSION && stmt->expr->type == EGCCASM) {
                b137_func_004E5A10(stmt);
            }
        }
    }
}

// 0x44E080: before code generation: objects are referenced, labels kept, uninlined calls warned
static void CMiddleLayer_CheckExpr(ENode* expr) {
    ENode* funcref;
    TypeClass* tclass;
    SInt32 index;

    switch (expr->type) {
        case EFUNCCALL:
        case EFUNCCALLP:
            funcref = expr->data.funccall.funcref;
            if (copts.warn_notinlined &&
                !copts.dontinline &&
                funcref->type == EOBJREF &&
                (funcref->data.objref->qual & Q_INLINE) &&
                funcref->data.objref->datatype != DINLINEFUNC &&
                !CParser_IsVirtualFunction(funcref->data.objref, &tclass, &index)) {
                CError_Warning(ERR_ARM_243, funcref->data.objref, cscope_currentfunc);
            }
            break;
        case EOBJREF:
            CInline_ObjectAddrRef(expr->data.objref);
            break;
        case ELABEL:
            if (expr->data.label->stmt) {
                expr->data.label->stmt->flags |= StmtFlag_KeepLabel;
            }
            break;
        case EGCCASM:
            CMiddleLayer_HasAsm = TRUE;
            break;
        case E80:
            b137_func_00495FF0(expr, 0);
            break;
    }
}

// 0x44E130: generate the function's code now
void CMiddleLayer_GenerateCode(CodeGenFunction* fd) {
    Statement* stmt;

    if (CMIDDLELAYER_PRECOMPILING) {
        if (fd->func) {
            CError_Error(ERR_ARM_405, fd->func);
        } else {
            CError_Error(ERR_ARM_81);
        }
        return;
    }
    CMiddleLayer_HasAsm = FALSE;
    arguments = fd->arguments;
    locals = fd->locals;
    CExpr_SearchStatementExprs(fd->stmts, CMiddleLayer_CheckExpr);
    fd->arguments = arguments;
    fd->locals = locals;
    if (CMiddleLayer_HasAsm) {
        CMiddleLayer_FixAsmStatements(fd->stmts);
        if (anyerrors) {
            return;
        }
    }
    for (stmt = fd->stmts; stmt; stmt = stmt->next) {
        if (stmt->dobjstack) {
            CExcept_CheckStackRefs(stmt->dobjstack);
        }
    }
    if (copts.filesyminfo) {
        CPrep_SetSourceFile(&fd->info);
    }
    CodeGen_Generator(fd);
}

// 0x44E210: every object the function's stream refers to is referenced
static void CMiddleLayer_ReferenceStreamObjects(CMiddleLayerFuncData* data) {
    CIRStreamTable* table;
    CIRStreamTableEntry* entry;
    UInt32 i;
    UInt32 count;

    CError_ASSERT(1073, data->block);
    table = data->block;
    count = table->numRefs;
    for (i = 0, entry = table->refs; i < count; i++, entry++) {
        if (entry->kind == 1) {
            CInline_ObjectAddrRef(entry->ptr);
        }
    }
}

// 0x44E270: generate the function later: at the end of the file, or (whole-program mode) when
// the call graph is walked
void CMiddleLayer_DeferFunc(Object* func) {
    CMiddleLayerFuncData* data;
    ObjectList* list;

    if (CMIDDLELAYER_PRECOMPILING) {
        CError_Error(ERR_ARM_405, func);
        return;
    }
    if (cmiddlelayer_wholeprogram) {
        CCallGraph_NewNode(func);
        data = CMiddleLayer_GetFuncData(func);
        if (data) {
            CMiddleLayer_ReferenceStreamObjects(data);
        }
        return;
    }
    list = CTool_PoolAlloc(sizeof(ObjectList));
    list->next = CMiddleLayer_Deferred;
    list->object = func;
    CMiddleLayer_Deferred = list;
}

// 0x44E2E0: the front end hands a parsed function over (3.0.1's CInline_GenFunc)
void CMiddleLayer_GenFunc(CodeGenFunction* fd) {
    Boolean flag;
    CMiddleLayerFuncData data;

    CError_ASSERT(1128, fd->func);
    cscope_currentfunc = fd->func;
    TYPE_FUNC(fd->func->type)->flags |= FUNC_DEFINED;
    arguments = fd->arguments;
    locals = fd->locals;
    CExpr_SearchStatementExprs(fd->stmts, CMiddleLayer_FoldExpr);
    fd->arguments = arguments;
    fd->locals = locals;
    if (CInline_CanInlineFunc(fd->func, fd->stmts, &flag)) {
        COpt_SimpleOptimizer(fd->func, fd->stmts);
        CInline_NameStrings(fd->stmts);
        CInline_PackFuncData(fd, &data);
        CMiddleLayer_SetFuncData(fd->func, &data);
        CMiddleLayer_CheckDependencies(fd->stmts, NULL);
        if (!(TYPE_FUNC(fd->func->type)->flags & FUNC_AUTO_INLINE) &&
            !(fd->func->flags & OBJECT_REFERENCED)) {
            return;
        }
        fd->func->flags |= OBJECT_DEFINED;
        if (CMiddleLayer_Actions || cmiddlelayer_wholeprogram || copts.defer_codegen) {
            CMiddleLayer_DeferFunc(fd->func);
            return;
        }
    } else {
        CMiddleLayer_CheckDependencies(fd->stmts, NULL);
        fd->func->flags |= OBJECT_DEFINED;
        if (CMiddleLayer_Actions || cmiddlelayer_wholeprogram || copts.defer_codegen) {
            COpt_SimpleOptimizer(fd->func, fd->stmts);
            CInline_NameStrings(fd->stmts);
            CInline_PackFuncData(fd, &data);
            CMiddleLayer_SetFuncData(fd->func, &data);
            CMiddleLayer_DeferFunc(fd->func);
            return;
        }
    }
    if (CMIDDLELAYER_PRECOMPILING) {
        CError_Error(ERR_ARM_405, fd->func);
        return;
    }
    CInline_ExpandFunc(fd);
    if (b137_func_00444590(fd->func) && !anyerrors) {
        CMiddleLayer_GenerateCode(fd);
    }
}

// 0x44E4D0: a thunk's code (3.0.1's CClass_GenThunks, for one)
static void CMiddleLayer_GenThunk(Object* thunkobj) {
    CMiddleLayerThunk* thunk;

    thunk = CMiddleLayer_GetMarkedData(thunkobj);
    thunkobj->flags |= OBJECT_DEFINED;
    CodeGen_GenVDispatchThunk(
        thunkobj, thunk->obj, thunk->this_delta, thunk->return_delta, thunk->ctoroffset
    );
}

// 0x44E500: the thunks, or (whole-program mode) their call-graph nodes
void CMiddleLayer_GenThunks(void) {
    ObjectList* list;

    if (cmiddlelayer_wholeprogram) {
        for (list = cmiddlelayer_thunks; list; list = list->next) {
            CCallGraph_NewNode(list->object);
        }
    } else {
        for (list = cmiddlelayer_thunks; list; list = list->next) {
            CMiddleLayer_GenThunk(list->object);
        }
    }
    cmiddlelayer_thunks = NULL;
}

// 0x44E550: the thunk object for a virtual function and its adjustments (3.0.1's
// CClass_ThunkObject); the adjustments hang off the object (Q_ARM_800000)
Object* CMiddleLayer_ThunkObject(
    Object* obj, SInt32 this_delta, SInt32 return_delta, SInt32 ctoroffset
) {
    ObjectList* list;
    Object* thunkobj;
    CMiddleLayerThunk* thunk;

    CInline_ObjectAddrRef(obj);
    for (list = cmiddlelayer_thunks; list; list = list->next) {
        CError_ASSERT(
            1302,
            (list->object->qual & Q_ARM_800000) &&
                (thunk = (CMiddleLayerThunk*)list->object->u.func.u.mlfuncdata)
        );
        if (obj == thunk->obj &&
            this_delta == thunk->this_delta &&
            return_delta == thunk->return_delta &&
            ctoroffset == thunk->ctoroffset) {
            return list->object;
        }
    }

    thunk = galloc(sizeof(CMiddleLayerThunk));
    memclrw(thunk, sizeof(CMiddleLayerThunk));
    thunk->obj = obj;
    thunk->this_delta = this_delta;
    thunk->return_delta = return_delta;
    thunk->ctoroffset = ctoroffset;

    thunkobj = CParser_NewCompilerDefFunctionObject();
    thunkobj->name = CMangler_ThunkName(obj, this_delta, return_delta, ctoroffset);
    thunkobj->type = TYPE(&rt_func);
    thunkobj->sclass = TK_EXTERN;
    thunkobj->qual = Q_IMPLICIT_WEAK | Q_ARM_800000;
    thunkobj->u.func.linkname = thunkobj->name;
    thunkobj->u.func.u.mlfuncdata = (CMiddleLayerFuncData*)thunk;

    list = galloc(sizeof(ObjectList));
    list->next = cmiddlelayer_thunks;
    list->object = thunkobj;
    cmiddlelayer_thunks = list;
    return thunkobj;
}

// 0x44E660 (3.0.1's in CInit.c): keep the data object's value to emit it later, on the deferred
// list or (whole-program mode) for the call graph
static void CInit_DeferData(
    Object* obj, void* data, OLinkList* list, SInt32 size, Boolean is_readonly, Boolean defer
) {
    CMiddleLayerDataInit* init;
    ObjectList* deferred;

    init = galloc(sizeof(CMiddleLayerDataInit));
    memclrw(init, sizeof(CMiddleLayerDataInit));
    if (copts.filesyminfo) {
        init->fileoffset = b137_data_0063CCD0;
    }
    if (data) {
        init->data = galloc(size);
        memcpy(init->data, data, size);
    }
    init->refs = CInit_CopyOLinkList(list);
    init->size = size;
    init->is_readonly = is_readonly;
    obj->u.data.mlinit = init;
    if (defer) {
        deferred = galloc(sizeof(ObjectList));
        deferred->next = b137_data_0063A1E0;
        deferred->object = obj;
        b137_data_0063A1E0 = deferred;
    }
}

// 0x44E710: a tentative definition, defined at the end of the file unless it is defined first
void CInit_AddTentative(Object* obj) {
    ObjectList* list;

    for (list = b137_data_0063CC9C;; list = list->next) {
        if (!list) {
            list = galloc(sizeof(ObjectList));
            list->next = b137_data_0063CC9C;
            list->object = obj;
            b137_data_0063CC9C = list;
            obj->flags |= OBJECT_ARM_TENTATIVE;
            break;
        }
        if (list->object == obj) {
            break;
        }
    }
}

// 0x44E760: the data object goes to the object file now
static void CMiddleLayer_EmitData(
    Object* obj, void* data, OLinkList* list, SInt32 size, Boolean is_readonly
) {
    OLinkList* scan;
    UInt32 qual;

    obj->flags |= OBJECT_DEFINED;
    for (scan = list; scan; scan = scan->next) {
        CInline_ObjectAddrRef(scan->obj);
    }
    qual = obj->qual;
    if (is_readonly) {
        ObjGen_DeclareReadOnlyData(obj, data, (ObjDataReloc*)list, size);
    } else {
        ObjGen_DeclareData(obj, data, (ObjDataReloc*)list, size);
    }
    obj->qual = qual;
}

// 0x44E7C0 (3.0.1's in CInit.c): a data object's definition: emitted now, or kept while
// precompiling, in whole-program mode or when the caller defers it
void declaredata(
    Object* obj, void* data, OLinkList* list, SInt32 size, Boolean is_readonly, Boolean defer
) {
    ObjectList* deferred;
    OLinkList* scan;

    if (b137_data_006463A3) {
        obj->flags |= OBJECT_DEFINED;
        return;
    }
    CMangler_GetLinkName(obj);
    if (defer) {
        for (deferred = b137_data_0063A1E0; deferred; deferred = deferred->next) {
            if (deferred->object == obj) {
                return;
            }
        }
        CInit_DeferData(obj, data, list, size, is_readonly, TRUE);
        return;
    }
    if (CMIDDLELAYER_PRECOMPILING) {
        for (deferred = b137_data_0063A1E0; deferred; deferred = deferred->next) {
            if (deferred->object == obj) {
                return;
            }
        }
        if (obj->sclass != TK_STATIC &&
            !(obj->qual & (Q_WEAK | Q_IMPLICIT_WEAK)) &&
            !(copts.cpp_extensions && is_const_object(obj))) {
            CError_Error(ERR_ARM_405, obj);
            return;
        }
        CInit_DeferData(obj, data, list, size, is_readonly, TRUE);
        for (scan = list; scan; scan = scan->next) {
            CInline_ObjectAddrRef(scan->obj);
        }
        CInline_ObjectAddrRef(obj);
        return;
    }
    if (cmiddlelayer_wholeprogram) {
        obj->flags |= OBJECT_DEFINED;
        for (scan = list; scan; scan = scan->next) {
            CInline_ObjectAddrRef(scan->obj);
        }
        CInit_DeferData(obj, data, list, size, is_readonly, FALSE);
        CCallGraph_NewNode(obj);
        return;
    }
    if (copts.filesyminfo) {
        CPrep_SetSourceFile(&b137_data_0063CCD0);
    }
    CMiddleLayer_EmitData(obj, data, list, size, is_readonly);
}

// 0x44E970 (3.0.1's in CInit.c): the tentative definitions nothing defined
void CInit_DefineTentativeData(void) {
    ObjectList* list;

    for (list = b137_data_0063CC9C; list; list = list->next) {
        if (!(list->object->flags & OBJECT_DEFINED)) {
            declaredata(
                list->object,
                NULL,
                NULL,
                list->object->type->size,
                b137_func_00446CB0(list->object->type, list->object->qual) != 0,
                FALSE
            );
        }
    }
    b137_data_0063CC9C = NULL;
}

// 0x44E9E0: the deferred data that is referenced and not defined yet
void CInit_DeclareDeferredData(void) {
    CMiddleLayerDataInit* init;
    Object* obj;
    ObjectList** link;

    link = &b137_data_0063A1E0;
    while (*link) {
        obj = (*link)->object;
        if (obj->flags & OBJECT_REFERENCED) {
            if (!(obj->flags & OBJECT_DEFINED)) {
                init = CMiddleLayer_GetDataInit(obj);
                CError_ASSERT(1563, init);
                declaredata(obj, init->data, init->refs, init->size, init->is_readonly, FALSE);
            }
            *link = (*link)->next;
        } else {
            link = &(*link)->next;
        }
    }
}

// 0x4A9790: b137's CFunc_FuncGenSetup, with a namespace to use (NULL: a new list namespace) and a flag
// that skips the exception setup; it also clears the function's positions. Its callers here pass
// neither, so it is the 3.0.1 setup plus those clears
NameSpace* b137_func_004A9790(void* x, Statement* first, Object* func, int y) {
    NameSpace* nspace;

    if (x || y) {
        CError_FATAL(0); // not reached: no caller passes a namespace or the flag
    }
    nspace = CFunc_FuncGenSetup(first, func);
    memclrw(&b137_data_0063BA7C, sizeof(FileOffsetInfo));
    memclrw(&b137_data_0063CD18, sizeof(FileOffsetInfo));
    memclrw(&b137_data_0063A7B8, sizeof(FileOffsetInfo));
    return nspace;
}

// 0x44EA70: generate a deferred function from its IR stream (3.0.1's CInline_GenIFunctionCode)
void CMiddleLayer_GenerateDeferredFunc(Object* func) {
    CMiddleLayerFuncData* data;
    Boolean saveDebugInfo;
    CScopeSave saveScope;
    CMiddleLayerParserState saveState;
    Statement firstStmt;

    data = CMiddleLayer_GetFuncData(func);
    CError_ASSERT(1601, data);
    b137_func_00477F80(&saveState);
    b137_func_004785D0(&data->state);
    b137_func_004EC0D0();
    CScope_SetFunctionScope(func, &saveScope);
    b137_func_004A9790(NULL, &firstStmt, func, 0);
    CInline_UnpackFuncData(func, data, &firstStmt, 0);
    saveDebugInfo = copts.filesyminfo;
    if (copts.nosyminline || !b137_func_00449950(&b137_data_0063BA7C)) {
        copts.filesyminfo = FALSE;
    }
    memclrw(&b137_data_0063D3DE, sizeof(CodeGenFunction));
    b137_data_0063D3DE.func = func;
    b137_data_0063D3DE.arguments = arguments;
    b137_data_0063D3DE.locals = locals;
    b137_data_0063D3DE.stmts = &firstStmt;
    b137_data_0063D3DE.oldStyleParameters = CInline_IsOldStyle(func);
    b137_data_0063D3DE.callOnModuleBind = FALSE;
    CParser_SetFuncPositions(NULL, NULL, NULL); // 0x449860
    CInline_ExpandFunc(&b137_data_0063D3DE);
    if (!anyerrors && b137_func_00444590(func)) {
        CMiddleLayer_GenerateCode(&b137_data_0063D3DE);
    }
    CScope_RestoreScope(&saveScope);
    copts.filesyminfo = saveDebugInfo;
    b137_func_004785D0(&saveState);
    if (!(func->qual & Q_INLINE) && !(TYPE_FUNC(func->type)->flags & FUNC_AUTO_INLINE)) {
        CMiddleLayer_FreeFuncData(func);
    }
}

// 0x44EBF0 (CInline.c's in 3.0.1)
void CInline_AddDefaultFunctionAction(Object* object) {
    CI_Action* action;

    for (action = CMiddleLayer_Actions; action; action = action->next) {
        if (action->obj == object) {
            return;
        }
    }

    action = CTool_PoolAlloc(sizeof(CI_Action));
    memclrw(action, sizeof(CI_Action));

    action->next = CMiddleLayer_Actions;
    action->actiontype = CI_ActionDefaultFunc;
    action->obj = object;
    CMiddleLayer_Actions = action;
}

// 0x44EC40 (3.0.1's CInline_AddInlineFunctionAction): an inline member function's body, parsed
// when it is needed
void CMiddleLayer_AddInlineFuncAction(
    Object* object,
    TypeClass* tclass,
    FileOffsetInfo* fileoffset,
    Boolean isTemplate,
    TokenStream* stream
) {
    CI_Action* action;

    for (action = CMiddleLayer_Actions; action; action = action->next) {
        if (action->obj == object) {
            CError_Error(ERR_ARM_234, object);
            return;
        }
    }
    CError_ASSERT(1699, IS_TYPE_FUNC(object->type));
    TYPE_FUNC(object->type)->flags |= FUNC_IS_TEMPL_INSTANCE;
    action = CTool_PoolAlloc(sizeof(CI_Action));
    memclrw(action, sizeof(CI_Action));
    action->next = CMiddleLayer_Actions;
    action->actiontype = CI_ActionInlineFunc;
    action->obj = object;
    if (object->qual & Q_IS_TEMPLATED) {
        action->unk8 = CTemplTool_GetInstanceStack();
    }
    action->u.inlinefunc.tclass = tclass;
    action->u.inlinefunc.fileoffset = *fileoffset;
    action->u.inlinefunc.stream = *stream;
    CMiddleLayer_Actions = action;
}

// 0x44ED10: a deferred call of 0x4AB2B0 (CFunc.cpp) with the two values (action kind 4)
void CMiddleLayer_AddClassAction(void* a, void* b) {
    CI_Action* action;

    action = CTool_PoolAlloc(sizeof(CI_Action));
    memclrw(action, sizeof(CI_Action));
    action->next = CMiddleLayer_Actions;
    action->actiontype = CI_ActionClass;
    action->obj = NULL;
    action->u.memberfunc.templ = a;
    action->u.memberfunc.inst = b;
    CMiddleLayer_Actions = action;
}

// 0x44ED50 (3.0.1's CInline_AddTemplateFunctionAction): b137 records nothing
void CMiddleLayer_AddTemplateFuncAction(Object* object, void* func, void* inst) {}

// 0x44ED60 (CInline.c's in 3.0.1): an inline function with middle-layer data is deferred
void CInline_ObjectAddrRef(Object* object) {
    CI_Action* action;

    object->flags |= OBJECT_REFERENCED;

    switch (object->datatype) {
        case DFUNC:
        case DVFUNC:
            if (object->flags & OBJECT_DEFINED) {
                return;
            }
            if ((object->qual & Q_INLINE) &&
                CMiddleLayer_GetFuncData(object) &&
                !(TYPE_FUNC(object->type)->flags & FUNC_IS_TEMPL)) {
                object->flags |= OBJECT_DEFINED;
                CMiddleLayer_DeferFunc(object);
                return;
            }
            if ((object->qual & Q_IS_TEMPLATED) && !OBJECT_TEMPL(object)->inststack) {
                OBJECT_TEMPL(object)->inststack = CTemplTool_GetInstanceStack();
            }
            if ((TYPE_FUNC(object->type)->flags & FUNC_AUTO_GENERATED) &&
                !(TYPE_FUNC(object->type)->flags & FUNC_DEFINED)) {
                CInline_AddDefaultFunctionAction(object);
                object->flags |= OBJECT_DEFINED;
                return;
            }
            // b137 tests +0x34 here (where objects.h places defargdata provisionally) and
            // records a template function action for the object
            if (object->u.func.defargdata) {
                action = CTool_PoolAlloc(sizeof(CI_Action));
                memclrw(action, sizeof(CI_Action));
                action->next = CMiddleLayer_Actions;
                action->actiontype = CI_ActionTemplateFunc;
                action->obj = object;
                CMiddleLayer_Actions = action;
            }
            return;

        case DALIAS:
            CInline_ObjectAddrRef(object->u.alias.object);
            return;

        case DDATA:
            if (object->qual & Q_INLINE_DATA) {
                CInit_ExportConst(object);
            }
            return;
    }
}

// 0x44EE50 (CInline.c's in 3.0.1): one pending action, else one deferred function
Boolean CInline_GenerateDeferredFuncs(void) {
    CI_Action* action;
    ObjectList* list;
    Object* obj;

    if (anyerrors && !copts.continue_on_error) {
        return FALSE;
    }
    if ((action = CMiddleLayer_Actions) != NULL) {
        CMiddleLayer_Actions = action->next;
        switch (action->actiontype) {
            case CI_ActionDefaultFunc:
                b137_func_004AAF40(action->obj);
                break;
            case CI_ActionInlineFunc:
                obj = action->obj;
                if (!(obj->flags & OBJECT_DEFINED)) {
                    b137_func_004AB0E0(
                        obj,
                        action->u.inlinefunc.tclass,
                        action->unk8,
                        &action->u.inlinefunc.stream,
                        &action->u.inlinefunc.fileoffset,
                        0
                    );
                }
                break;
            case CI_ActionMemberFunc:
                if (!(TYPE_FUNC(action->obj->type)->flags & FUNC_DEFINED)) {
                    b137_func_004ED3F0(
                        action->u.memberfunc.templ,
                        action->u.memberfunc.inst,
                        action->u.memberfunc.tmemb,
                        action->unk8,
                        action->obj,
                        0
                    );
                }
                break;
            case CI_ActionTemplateFunc:
                obj = action->obj;
                if (!(TYPE_FUNC(obj->type)->flags & FUNC_DEFINED) &&
                    !obj->u.func.inst->is_specialized) {
                    b137_func_004ED130(func_004AF640(obj->u.func.inst->templ), obj->u.func.inst, 0);
                }
                break;
            case CI_ActionClass:
                b137_func_004AB2B0(action->u.memberfunc.templ, action->u.memberfunc.inst);
                break;
            default:
                CError_FATAL(1964);
        }
        CTool_PoolFree(action, sizeof(CI_Action));
        return TRUE;
    } else {
        if (CMiddleLayer_Deferred &&
            !copts.defer_codegen &&
            !cmiddlelayer_wholeprogram &&
            (!anyerrors || copts.continue_on_error)) {
            list = CMiddleLayer_Deferred;
            CMiddleLayer_Deferred = list->next;
            CMiddleLayer_GenerateDeferredFunc(list->object);
            CTool_PoolFree(list, sizeof(ObjectList));
            return TRUE;
        }
    }
    return FALSE;
}

// 0x44EFC0 (CInline.c's in 3.0.1): a template's static data is initialized once, behind a guard
static InitExpr* CInline_InitTemplateData(InitExpr* init) {
    Object* object;
    Statement* stmt;
    CLabel* label;
    Object* guard;

    object = init->object;
    CMangler_GetLinkName(object);
    guard = CABI_CreateGuard(object);
    stmt = CFunc_AppendStatement(ST_IFGOTO);
    stmt->expr = CABI_GuardTest(guard, 0);
    label = newlabel();
    stmt->label = label;
    do {
        stmt = CFunc_AppendStatement(ST_EXPRESSION);
        stmt->expr = CInline_CopyExpression(init->expr, CopyModeLocal);
        init = init->next;
    } while (init && init->object == object);
    stmt = CFunc_AppendStatement(ST_EXPRESSION);
    stmt->expr = CABI_GuardSet(guard, 0);
    stmt = CFunc_AppendStatement(ST_LABEL);
    stmt->label = label;
    label->stmt = stmt;
    return init;
}

// 0x44F060 (3.0.1's in CInline.c): the file's static initializer, generated at the end of the
// file (in whole-program mode, kept for the call graph)
void CInline_Finish(void) {
    InitExpr* init;
    NameSpace* nspace;
    Statement* stmt;
    CMiddleLayerFuncData data;
    Statement firstStmt;

    if (!init_expressions) {
        return;
    }
    for (init = init_expressions; init; init = init->next) {
        CMiddleLayer_CheckDependencies(NULL, init->expr);
    }
    while (CInline_GenerateDeferredFuncs()) {
        CParser_FreeLocalHeap();
    }
    nspace = b137_func_004A9790(NULL, &firstStmt, NULL, 0);
    init = init_expressions;
    while (init) {
        b137_data_0063BA58 = init->fileoffset;
        b137_data_0063CCD0 = b137_data_0063BA58;
        if (init == init_expressions) {
            b137_data_0063CD18 = b137_data_0063CCD0;
            b137_data_0063BA7C = b137_data_0063CD18;
        }
        b137_func_004672D0(&b137_data_0063BA58);
        if (init->object->nspace->theclass &&
            (init->object->nspace->theclass->flags & CLASS_IS_TEMPL_INST)) {
            init = CInline_InitTemplateData(init);
        } else {
            stmt = CFunc_AppendStatement(ST_EXPRESSION);
            stmt->expr = CInline_CopyExpression(init->expr, CopyModeLocal);
            init = init->next;
        }
    }
    b137_data_0063A7B8 = b137_data_0063CCD0;
    cscope_currentfunc = NULL;
    CExpr_SearchStatementExprs(&firstStmt, CMiddleLayer_FoldExpr);
    b137_func_004A4B20(&firstStmt);
    memclrw(&b137_data_0063D3DE, sizeof(CodeGenFunction));
    b137_data_0063D3DE.func = NULL;
    b137_data_0063D3DE.arguments = arguments;
    b137_data_0063D3DE.locals = locals;
    b137_data_0063D3DE.stmts = &firstStmt;
    b137_data_0063D3DE.oldStyleParameters = 0;
    b137_data_0063D3DE.callOnModuleBind = TRUE;
    CParser_SetFuncPositions(NULL, NULL, NULL); // 0x449860
    if (cmiddlelayer_wholeprogram) {
        if (!anyerrors) {
            COpt_SimpleOptimizer(b137_data_0063D3DE.func, b137_data_0063D3DE.stmts);
            CInline_PackFuncData(&b137_data_0063D3DE, &data);
            CCallGraph_AddInit(&data);
            CMiddleLayer_ReferenceStreamObjects(&data);
        }
    } else {
        CInline_ExpandFunc(&b137_data_0063D3DE);
        if (!anyerrors) {
            CMiddleLayer_GenerateCode(&b137_data_0063D3DE);
        }
    }
    cscope_current = nspace->parent;
}

// 0x44F2F0: whole-program mode: a function node, read back from its stream and generated
static void CMiddleLayer_GenerateNodeFunc(CCallGraphNode* node) {
    CodeGenFunction fd;
    CScopeSave saveScope;
    CMiddleLayerParserState saveState;
    CMiddleLayerFuncData* data;

    if (!anyerrors && (node->isInit || b137_func_00444590(node->object))) {
        data = CMiddleLayer_GetFuncData(node->object);
        CError_ASSERT(2161, data);
        CError_ASSERT(2162, data->block);
        b137_func_00477F80(&saveState);
        b137_func_004785D0(&data->state);
        b137_func_004EC0D0();
        CScope_SetFunctionScope(node->object, &saveScope);
        fd = CCallGraph_ReadFunc(node);
        if (!anyerrors) {
            CMiddleLayer_GenerateCode(&fd);
        }
        CScope_RestoreScope(&saveScope);
        b137_func_004785D0(&saveState);
    }
    if (!(node->object->qual & Q_INLINE) &&
        !(TYPE_FUNC(node->object->type)->flags & FUNC_AUTO_INLINE)) {
        CMiddleLayer_FreeFuncData(node->object);
    }
}

// 0x44F400: a static function or data object that is used and never defined
static void CMiddleLayer_CheckUndefined(Boolean error) {
    CCallGraphNode* node;
    Object* obj;

    for (node = ccallgraph.first; node; node = node->next) {
        switch (node->kind) {
            case CGK_Function:
            case CGK_Data:
                obj = node->object;
                if (obj->sclass == TK_STATIC &&
                    !(obj->qual & Q_IMPLICIT_WEAK) &&
                    !(obj->qual & Q_ASM) &&
                    !CCallGraph_HasBody(node)) {
                    if (error) {
                        CError_Error(ERR_ARM_433, node->object);
                    } else {
                        CError_Warning(ERR_ARM_433, node->object);
                    }
                }
                break;
            case CGK_Marked:
                break;
            default:
                CError_FATAL(2233);
        }
    }
}

// 0x44F490: whole-program mode: one node of the call graph (CodeGen.c walks them)
void CMiddleLayer_GenerateNode(CCallGraphNode* node) {
    CMiddleLayerDataInit* init;

    node->object->flags |= OBJECT_DEFINED;
    switch (node->kind) {
        case CGK_Function:
            CMiddleLayer_GenerateNodeFunc(node);
            break;
        case CGK_Marked:
            CMiddleLayer_GenThunk(node->object);
            break;
        case CGK_Data:
            init = CMiddleLayer_GetDataInit(node->object);
            CError_ASSERT(2264, init);
            if (copts.filesyminfo) {
                b137_data_0063BB7C = init->fileoffset;
                b137_data_0063CCD0 = b137_data_0063BB7C;
                CPrep_SetSourceFile(&b137_data_0063CCD0);
            }
            CMiddleLayer_EmitData(
                node->object, init->data, init->refs, init->size, init->is_readonly
            );
            break;
        default:
            CError_FATAL(2280);
    }
}

// --- 0x4E91E0..0x4E9780 (after CException.cpp): which functions can throw, program-wide ---

extern Object* b137_rethrow_func; // CParser.c: __rethrow

// what a function's body does (b137: the bytes after cexcept_serialize)
static Boolean cexcept_maythrow; // 0x60E841: a call may throw
static Boolean cexcept_throws; // 0x60E842: it throws
static Boolean cexcept_rethrows; // 0x60E843: it rethrows (or throws a constant)
static Boolean cexcept_virtualcall; // 0x60E844: it calls through a pointer or virtually

// 0x4E91E0: CExpr_SearchStatementExprs callback: notes what each call does
static void CExcept_ScanCall(ENode* expr) {
    ENode* funcref;
    Object* obj;
    ENodeList* args;

    if (expr->type != EFUNCCALL && expr->type != EFUNCCALLP) {
        return;
    }
    funcref = expr->data.funccall.funcref;
    if (funcref->type != EOBJREF) {
        cexcept_maythrow = TRUE;
        cexcept_virtualcall = TRUE;
        return;
    }
    obj = funcref->data.objref;
    if (obj->datatype == DVFUNC && !(expr->flags & 8)) { // 0x4E92C0 tests the flag
        cexcept_virtualcall = TRUE;
        if (CExcept_CanThrowException(obj, TRUE)) {
            cexcept_maythrow = TRUE;
        }
        return;
    }
    if (CExcept_CanThrowException(obj, FALSE)) {
        cexcept_maythrow = TRUE;
    }
    if (obj == Xthrw_func) {
        args = expr->data.funccall.args;
        if (args &&
            args->node->type == EINTCONST &&
            args->next &&
            args->next->node->type == EINTCONST) {
            cexcept_rethrows = TRUE;
        } else {
            cexcept_throws = TRUE;
        }
    } else if (obj == b137_rethrow_func) {
        cexcept_rethrows = TRUE;
    }
}

// 0x4E92D0: scan a function's statements; whether a call may throw
static Boolean CExcept_ScanStatements(Statement* stmt) {
    cexcept_maythrow = FALSE;
    cexcept_throws = FALSE;
    cexcept_rethrows = FALSE;
    cexcept_virtualcall = FALSE;
    CExpr_SearchStatementExprs(stmt, CExcept_ScanCall);
    return cexcept_maythrow;
}

// 0x4E9310: a function that cannot throw needs no exception actions or catch statements
static Boolean CExcept_RemoveActions(Statement* stmt) {
    Boolean changed;

    changed = FALSE;
    for (; stmt; stmt = stmt->next) {
        if (stmt->dobjstack) {
            stmt->dobjstack = NULL;
            changed = TRUE;
        }
        switch (stmt->type) {
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                stmt->type = ST_NOP;
                changed = TRUE;
                break;
        }
    }
    return changed;
}

// the function's body without its exception actions, written back if that changed it
static void CExcept_MarkNoThrow(CCallGraphNode* node) {
    CodeGenFunction fd;

    fd = CCallGraph_ReadFunc(node);
    if (CExcept_RemoveActions(fd.stmts)) {
        COpt_SimpleOptimizer(node->object, fd.stmts);
        CCallGraph_WriteFunc(node, &fd);
    }
}

static void CExcept_CheckUserBreak(SInt32* ticks) {
    if ((UInt32)(*ticks + 60) < (UInt32)COS_GetTicks()) {
        *ticks = COS_GetTicks();
        if (CWUserBreak(cparams.context)) {
            CError_UserBreak();
        }
    }
}

// 0x4E9350: callees first, a function none of whose calls may throw cannot throw; what it
// throws (and calls it cannot see) is kept in x1F
static Boolean CExcept_AnalyzeNode(CCallGraphNode* node) {
    CCallGraphEdge* edge;
    Object* obj;
    CodeGenFunction fd;
    Boolean changed;

    if (node->visited) {
        return FALSE;
    }
    node->visited = TRUE;
    changed = FALSE;
    if (node->kind != 1) {
        return changed;
    }
    for (edge = node->callees; edge; edge = edge->next) {
        if (edge->node->kind == 1 && CExcept_AnalyzeNode(edge->node)) {
            changed = TRUE;
        }
    }
    obj = node->object;
    if (CCallGraph_HasBody(node)) {
        if (obj && IS_TYPE_FUNC(obj->type) && !(TYPE_FUNC(obj->type)->flags & FUNC_NOTHROW)) {
            fd = CCallGraph_ReadFunc(node);
            CExcept_ScanStatements(fd.stmts);
            if (cexcept_throws) {
                node->x1F |= 1;
            }
            if (cexcept_rethrows) {
                node->x1F |= 2;
            }
            if (cexcept_virtualcall) {
                node->x1F |= 4;
            }
            if (!cexcept_maythrow) {
                TYPE_FUNC(obj->type)->flags |= FUNC_NOTHROW;
                if (CExcept_RemoveActions(fd.stmts)) {
                    COpt_SimpleOptimizer(node->object, fd.stmts);
                    CCallGraph_WriteFunc(node, &fd);
                }
                changed = TRUE;
            }
            CParser_FreeLocalHeap();
        }
    } else if (obj &&
               IS_TYPE_FUNC(obj->type) &&
               !(TYPE_FUNC(obj->type)->flags & FUNC_NOTHROW) &&
               obj != Xthrw_func &&
               obj != Xunex_func &&
               obj != b137_rethrow_func) {
        node->x1F |= 4;
    }
    return changed;
}

// 0x4E9570: a function gets what the callees that may throw throw
static Boolean CExcept_PropagateNode(CCallGraphNode* node) {
    CCallGraphEdge* edge;
    CCallGraphNode* callee;
    Object* obj;
    UInt8 bits;
    Boolean changed;

    if (node->visited) {
        return FALSE;
    }
    node->visited = TRUE;
    changed = FALSE;
    if (node->kind != 1) {
        return changed;
    }
    for (edge = node->callees; edge; edge = edge->next) {
        if (edge->node->kind == 1 && CExcept_PropagateNode(edge->node)) {
            changed = TRUE;
        }
    }
    for (edge = node->callees; edge; edge = edge->next) {
        callee = edge->node;
        if (callee->kind != 1 || (UInt32)edge->weight < 1) {
            continue;
        }
        obj = callee->object;
        if (!obj || !IS_TYPE_FUNC(obj->type) || (TYPE_FUNC(obj->type)->flags & FUNC_NOTHROW)) {
            continue;
        }
        bits = callee->x1F & 7;
        if (bits && (node->x1F | bits) != node->x1F) {
            node->x1F |= bits;
            changed = TRUE;
        }
    }
    return changed;
}

// 0x4E9630: propagate, then a function that only throws through an empty exception
// specification (throw()) cannot throw, and one that throws nothing loses its actions
static Boolean CExcept_PropagateProgram(void) {
    CCallGraphNode* node;
    Object* obj;
    TypeFunc* tfunc;
    SInt32 ticks;
    Boolean changed;

    ticks = COS_GetTicks();
    do {
        CCallGraph_ClearVisited();
        changed = FALSE;
        for (node = ccallgraph.first; node; node = node->next) {
            if (!node->visited) {
                CExcept_CheckUserBreak(&ticks);
                if (CExcept_PropagateNode(node)) {
                    changed = TRUE;
                }
            }
        }
    } while (changed);

    changed = FALSE;
    for (node = ccallgraph.first; node; node = node->next) {
        if (node->kind != 1 || !CCallGraph_HasBody(node)) {
            continue;
        }
        obj = node->object;
        if (!obj || !IS_TYPE_FUNC(obj->type)) {
            continue;
        }
        tfunc = TYPE_FUNC(obj->type);
        if (tfunc->flags & FUNC_NOTHROW) {
            continue;
        }
        if (node->x1F & 7) {
            if (tfunc->exspecs && !tfunc->exspecs->type && !(node->x1F & 6)) {
                tfunc->flags |= FUNC_NOTHROW;
                changed = TRUE;
            }
        } else {
            tfunc->flags |= FUNC_NOTHROW;
            changed = TRUE;
            CExcept_MarkNoThrow(node);
            CParser_FreeLocalHeap();
        }
    }
    return changed;
}

// 0x4E9780: the program's functions that cannot throw (#pragma exceptions optimization)
void b137_func_004E9780(void) {
    CCallGraphNode* node;
    SInt32 ticks;
    Boolean changed;

    if (!copts.optEH) {
        return;
    }
    ticks = COS_GetTicks();
    do {
        CCallGraph_ClearMarks();
        changed = FALSE;
        for (node = ccallgraph.first; node; node = node->next) {
            if (!node->visited) {
                CExcept_CheckUserBreak(&ticks);
                if (CExcept_AnalyzeNode(node)) {
                    changed = TRUE;
                }
            }
        }
        if (CExcept_PropagateProgram()) {
            changed = TRUE;
        }
    } while (changed);
}

// 0x4724C0 (CodeGen.c): whole-program mode generates the static initializers (kind 3), then the other
// functions and data; save (-ipa program) is not read
void b137_func_004724C0(Boolean save) {
    CCallGraphNode* node;
    UInt32 count;
    UInt32 done;
    UInt32 percent;
    UInt32 shown;
    SInt32 ticks;

    ticks = b137_data_0063A140 = COS_GetTicks();
    count = 0;
    for (node = ccallgraph.first; node; node = node->next) {
        if (node->kind == 1 && CCallGraph_HasBody(node)) {
            count++;
        }
    }
    shown = 101;
    for (node = ccallgraph.first; node; node = node->next) {
        if (CCallGraph_HasBody(node) && node->kind == 3) {
            CMiddleLayer_GenerateNode(node);
            CParser_FreeLocalHeap();
        }
    }
    done = 0;
    for (node = ccallgraph.first; node; node = node->next) {
        if (!CCallGraph_HasBody(node)) {
            continue;
        }
        if (node->kind == 3) {
            continue;
        }
        if (node->kind == 1) {
            if ((UInt32)(ticks + 60) < (UInt32)COS_GetTicks()) {
                ticks = COS_GetTicks();
                if (CWUserBreak(cparams.context)) {
                    CError_UserBreak();
                }
                // the progress percentage (b137 shows it nowhere)
                percent = done / count;
                if (percent != shown) {
                    shown = percent;
                }
            }
            done += 100;
        }
        CMiddleLayer_GenerateNode(node);
        CParser_FreeLocalHeap();
    }
}

// 0x44F570: the program's inlining, exceptions and code generation
static void CMiddleLayer_GenerateProgram(void) {
    b137_data_0063BAC0 = COS_GetTicks();
    CWShowStatus(cparams.context, "IPA Inlining", "");
    CInline_ExpandProgram();
    b137_data_0063A1D4 = COS_GetTicks();
    CWShowStatus(cparams.context, "IPA Exceptions", "");
    if (CWUserBreak(cparams.context)) {
        CError_UserBreak();
    }
    b137_func_004E9780();
    b137_data_0063A140 = COS_GetTicks();
    b137_func_004724C0(b137_data_006464B4 == 2);
}

// 0x44F5F0: the static initializers of every file become one function
static void CMiddleLayer_MergeInits(void) {
    CodeGenFunction first;
    CodeGenFunction fd;
    CCallGraphNode* node;
    CCallGraphNode* init;
    CCallGraphNode* next;
    Statement* stmt;
    ObjectList* list;

    init = NULL;
    for (node = ccallgraph.first; node;) {
        if (!node->isInit) {
            node = node->next;
            continue;
        }
        if (!init) {
            init = node;
            node = node->next;
            continue;
        }
        {
            first = CCallGraph_ReadFunc(init);
            fd = CCallGraph_ReadFunc(node);
            for (stmt = first.stmts; stmt->next; stmt = stmt->next) {}
            stmt->next = fd.stmts;
            if (fd.locals) {
                if (first.locals) {
                    for (list = first.locals; list->next; list = list->next) {}
                    list->next = fd.locals;
                } else {
                    first.locals = fd.locals;
                }
            }
            CCallGraph_WriteFunc(init, &first);
            next = node;
            node = node->next;
            CCallGraph_RemoveNode(next);
        }
    }
}

// 0x44FBE0: whole-program mode's link step: every file's stream, then the object data
void CMiddleLayer_LinkProgram(void) {
    b137_func_0044F6B0();
    if (b137_data_006464B4 && CMiddleLayer_ObjectDataID != -1) {
        ObjGen_Finish();
        CError_ASSERT(
            2665,
            CWStoreObjectData(cparams.context, CMiddleLayer_ObjectDataID, &cparams.object) ==
                cwNoErr
        );
    }
}

// 0x44FC30
Boolean CMiddleLayer_ReturnFalse(void) {
    return FALSE;
}

// 0x44FE70: the end of a file in whole-program mode: the call graph is built and pruned, then
// saved (-ipa program) or generated
void CMiddleLayer_WholeProgram(void) {
    if (anyerrors && !copts.continue_on_error) {
        return;
    }
    cmiddlelayer_wholeprogram = FALSE;
    b137_func_004916C0();
    CWShowStatus(cparams.context, "IPA Compute", "");
    CCallGraph_Build();
    CCallGraph_Prune();
    if (b137_data_006464B4 == 2) {
        b137_func_0044FC40();
    } else {
        CMiddleLayer_CheckUndefined(FALSE);
        CMiddleLayer_GenerateProgram();
    }
}

// 0x44FEE0
void CParser_RegisterNonGlobalClass(TypeClass* tclass) {
    struct ParentCleanup* p = lalloc(sizeof(struct ParentCleanup));
    p->next = cparser_parentcleanup;
    p->tclass = tclass;
    cparser_parentcleanup = p;
}

// 0x44FF00
void CParser_RegisterSingleExprFunction(Object* func, ENode* expr) {
    struct SFuncList* p = CTool_PoolAlloc(sizeof(struct SFuncList));
    p->next = cparser_sfunclist;
    p->func = func;
    p->obj = NULL;
    p->expr = expr;
    cparser_sfunclist = p;
}

// 0x44FF30
void CParser_RegisterDummyCtorFunction(Object* func, Object* obj) {
    struct SFuncList* p = CTool_PoolAlloc(sizeof(struct SFuncList));
    p->next = cparser_sfunclist;
    p->func = func;
    p->obj = obj;
    p->expr = NULL;
    cparser_sfunclist = p;
}

// 0x44FF60 (CInline.c's in 3.0.1)
Boolean CInline_CanFreeLHeap(void) {
    CI_Action* action;

    if (!anyerrors) {
        for (action = CMiddleLayer_Actions; action; action = action->next) {
            if (action->actiontype == CI_ActionInlineFunc) {
                return FALSE;
            }
        }
    }

    return TRUE;
}

// 0x44FF90
void CParser_FreeLocalHeap(void) {
    struct ParentCleanup* p;

    if (!CInline_CanFreeLHeap()) {
        return;
    }
    if (cparser_parentcleanup) {
        for (p = cparser_parentcleanup; p; p = p->next) {
            while (!p->tclass->nspace->parent->is_global) {
                p->tclass->nspace->parent = p->tclass->nspace->parent->parent;
            }
        }
        cparser_parentcleanup = NULL;
    }
    CInit_ResetFreeNodes();
    freelheap();
}

// 0x450000: the functions of one expression, then the deferred functions
Boolean CMiddleLayer_GenerateSFuncs(void) {
    struct SFuncList* s;
    Boolean result;

    result = FALSE;
    CParser_FreeLocalHeap();
    if (cparser_sfunclist) {
        result = TRUE;
        while (cparser_sfunclist) {
            s = cparser_sfunclist;
            cparser_sfunclist = s->next;
            if (s->expr) {
                b137_func_004AAC40(s->func, s->expr);
            } else {
                b137_func_004AAD30(s->func, s->obj);
            }
            CTool_PoolFree(s, sizeof(struct SFuncList));
            CParser_FreeLocalHeap();
        }
    }
    while (CInline_GenerateDeferredFuncs()) {
        CParser_FreeLocalHeap();
        result = TRUE;
    }
    return result;
}

// 0x450090 (3.0.1's CParser_GlobalCleanup)
static void CMiddleLayer_GlobalCleanup(void) {
    Boolean working;

    do {
        working = FALSE;
        if (CMiddleLayer_GenerateSFuncs()) {
            working = TRUE;
        }
        if (!CMIDDLELAYER_PRECOMPILING && b137_func_0049A2F0()) {
            CParser_FreeLocalHeap();
            working = TRUE;
        }
        if (b137_func_004EDA20()) {
            CParser_FreeLocalHeap();
            working = TRUE;
        }
    } while (working && (!anyerrors || copts.continue_on_error));
}

// 0x4500F0: the end of the file: deferred data and functions, static initializers
void CMiddleLayer_FinishFile(void) {
    if (anyerrors && !copts.continue_on_error) {
        return;
    }
    if (CMIDDLELAYER_PRECOMPILING) {
        CMiddleLayer_GlobalCleanup();
        return;
    }
    copts.defer_codegen = FALSE;
    CInit_DefineTentativeData();
    CMiddleLayer_GlobalCleanup();
    CInline_Finish();
    CMiddleLayer_GlobalCleanup();
    CMiddleLayer_GenThunks();
    CInit_DeclareDeferredData();
    if (cmiddlelayer_wholeprogram) {
        CMiddleLayer_WholeProgram();
    }
}

// not in b137: the 3.0.1 paths CInline.c keeps (its out-of-line inline functions and the static
// initializer) build a function record here
void CMiddleLayer_GenerateStatements(
    Statement* stmts, Object* func, UInt8 oldStyleParameters, Boolean callOnModuleBind
) {
    CodeGenFunction fd;

    memclrw(&fd, sizeof(CodeGenFunction));
    fd.stmts = stmts;
    fd.func = func;
    fd.oldStyleParameters = oldStyleParameters;
    fd.callOnModuleBind = callOnModuleBind;
    fd.arguments = arguments;
    fd.locals = locals;
    fd.info = cparser_fileoffset;
    CMiddleLayer_GenerateCode(&fd);
}

// 0x4B8940 (CTemplateTools.c): a template's instance still to be made, as the object records it.
// The native's templates (3.0.1's) record none there, so it finds none: C++ code that instantiates
// templates through the middle layer is not handled natively yet.
CMiddleLayerTemplInst* CTemplTool_PendingInstance(Object* obj) {
#if MWCCPSP_NATIVE
    return NULL;
#else
    switch (obj->datatype) {
        case DDATA:
            return *(CMiddleLayerTemplInst**)((char*)obj + 0x3C);
        case DFUNC:
        case DVFUNC:
            break;
        default:
            CError_FATAL(256);
            break;
    }
    return *(CMiddleLayerTemplInst**)((char*)obj + 0x38);
#endif
}
