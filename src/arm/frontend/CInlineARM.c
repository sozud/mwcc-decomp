// mwccarm b137 CInline.c's inliner entry points (0x49DF30..0x4A1D60), kept apart from the shared
// CInline.c (3.0.1's, whose ARM branches hold b137's versions of its functions): b137 packs a
// function into an IR stream with the options it was parsed with, after an analysis of its locals
// on a flattened copy when inlining for size.
#include <string.h>
#include "arm/CIRStream.h"
#include "arm/CMiddleLayer.h"
#include "arm/CodeGen.h"
#include "compiler/BitVector.h"
#include "compiler/CClass.h"
#include "compiler/CError.h"
#include "compiler/CExpr.h"
#include "compiler/Exceptions.h"
#include "compiler/enode.h"
#include "compiler/CFunc.h"
#include "compiler/CInline.h"
#include "compiler/IroMalloc.h"
#include "compiler/CMachine.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"
#include "compiler/Switch.h"
#include "compiler/scopes.h"
#include "compiler/types.h"
#include "arm/CCallGraph.h"
#include "arm/CPreprocessor.h"
#include "compiler/CABI.h"
#include "compiler/CDecl.h"
#include "compiler/COptimizer.h"
#include "compiler/CPrep.h"
#include "compiler/IrOptimizer.h"
#include "driver/COSToolsCLT.h"
#include "driver/CWPluginsPrivate.h"
#include "compiler/CInt64.h"

extern Boolean CInline_IsSmallFunction(Object* object, Statement* stmt); // CInline.c

// ---------------------------------------------------------------------------------------------
// mwccarm b137's inliner entry points (CInline.c 0x49DF30..0x4A1D60): a function the middle layer
// may inline is classified, sized and written to an IR stream with the options it was parsed
// with (CInline_PackFuncData); with inlining for size, a copy of its statements is first
// flattened (CleanUpIR) and analysed on an IR flow graph to see which locals its callers keep.
// Not written yet: the helpers named by their addresses below.

extern Statement* CleanUpIR(Statement* stmt); // CleanUpIR.c
extern void* (*cleanup_alloc)(SInt32 size); // CleanUpIR.c

// the local objects of a function being packed (0x60919A, 0x60919E)
typedef struct CI_PackLocal {
    Object* object; // +0x0
    ENode* replacement; // +0x4: the expression substituted for it (CInline_SetupArgs)
    SInt32 cost; // +0x8: and what that costs
    UInt8 used; // +0xC
    UInt8 candidate; // +0xD
    UInt8 escapes; // +0xE
    UInt8 xF;
} CI_PackLocal; // 0x10

UInt32 cinline_npacklocals; // 0x60919A
CI_PackLocal* cinline_packlocals; // 0x60919E
Boolean cinline_analysing; // 0x609066

extern void b137_func_00477F80(CMiddleLayerParserState* state); // CMachineState.c

// ---------------------------------------------------------------------------------------------
// the size of statements and expressions (0x49D9C0..0x49DEF0), through a table per statement and
// expression type (set up by CInline_Init): a node counts one unless the analysis is running and
// the node is not marked (expression flag 8, a statement's marked)

typedef SInt32 (*CI_ExprSizer)(ENode* expr, SInt32 size, Boolean analysing);
typedef SInt32 (*CI_StmtSizer)(
    Statement* stmt, UInt8* flag, Boolean flag2, SInt32 size, Boolean analysing
);

CI_ExprSizer cinline_exprsizers[0x75]; // 0x63A8AC
CI_StmtSizer cinline_stmtsizers[0x13]; // 0x63A2CC

// 0x49D9C0: an object read for free (an unreferenced local of an integer, enum or pointer type)
static Boolean CInline_FreeObject(Object* obj) {
    if (obj->datatype == DLOCAL && !(obj->flags & OBJECT_REFERENCED)) {
        switch (obj->type->type) {
            case TYPEINT:
            case TYPEENUM:
            case TYPEPOINTER:
                return 1;
        }
    }
    return 0;
}

// 0x49D9F0: the cost of a conversion
static SInt32 CInline_ConversionCost(Type* from, Type* to) {
    if (from->type == to->type && from->size == to->size) {
        return 0;
    }
    return 1;
}

Boolean (*cinline_freeobject)(Object* obj) = CInline_FreeObject; // 0x5E4AFC
SInt32 (*cinline_typecost)(Type* from, Type* to) = CInline_ConversionCost; // 0x5E4B00

// b137 byte offsets: only an ETEMPLDEP node's kind (+0x34) and flag (+0x21) are still read this way,
// which the native (3.0.1's template nodes) does not lay out alike; C code has none
#define EOFF(p, off, type) (*(type*)((char*)(p) + (off)))
// b137's words, portably: an ENode's operands (its data at +0x18 holds them a word apart, the
// native's a pointer apart) and the fields of the list nodes the trees hang off, each a pointer
// (next first) where b137's are words
#define ENODE_OP(e, i) (((ENode**)&(e)->data)[i])
#define ENODE_SLOT(e, i, type) (*(type*)&((void**)&(e)->data)[i])
#define SLOT(p, i, type) (*(type*)&((void**)(p))[i])
#define CI_COUNTS(expr, analysing) (!(analysing) || ((expr)->flags & 8))

static SInt32 CInline_ExprSize(ENode* expr);

// 0x49DA20
static SInt32 CInline_MonadicSize(ENode* expr, SInt32 size, Boolean analysing) {
    if (CI_COUNTS(expr, analysing)) {
        switch (expr->type) {
            case EFORCELOAD:
                break;
            case EINDIRECT:
                if (!(expr->data.monadic->type == EOBJREF &&
                      cinline_freeobject &&
                      cinline_freeobject(expr->data.monadic->data.objref))) {
                    size++;
                }
                break;
            case ETYPCON:
                if (cinline_typecost) {
                    size += cinline_typecost(expr->data.monadic->rtype, expr->rtype);
                } else {
                    size++;
                }
                break;
            default:
                size++;
                break;
        }
    }
    return size + CInline_ExprSize(expr->data.monadic);
}

// 0x49DAB0
static SInt32 CInline_DiadicSize(ENode* expr, SInt32 size, Boolean analysing) {
    if (CI_COUNTS(expr, analysing) && expr->type != ECOMMA) {
        size++;
    }
    size += CInline_ExprSize(expr->data.diadic.left);
    return size + CInline_ExprSize(expr->data.diadic.right);
}

// 0x49DAF0
static SInt32 CInline_CallSize(ENode* expr, SInt32 size, Boolean analysing) {
    ENodeList* list;

    if (CI_COUNTS(expr, analysing)) {
        size++;
    }
    size += CInline_ExprSize(expr->data.funccall.funcref);
    for (list = expr->data.funccall.args; list; list = list->next) {
        size += CInline_ExprSize(list->node);
    }
    return size;
}

// 0x49DB40
static SInt32 CInline_CondSize(ENode* expr, SInt32 size, Boolean analysing) {
    if (CI_COUNTS(expr, analysing)) {
        size++;
    }
    size += CInline_ExprSize(expr->data.cond.cond);
    size += CInline_ExprSize(expr->data.cond.expr1);
    return size + CInline_ExprSize(expr->data.cond.expr2);
}

// 0x49DB90: a null check
static SInt32 CInline_NullCheckSize(ENode* expr, SInt32 size, Boolean analysing) {
    if (CI_COUNTS(expr, analysing)) {
        size++;
    }
    size += CInline_ExprSize(ENODE_OP(expr, 0));
    return size + CInline_ExprSize(ENODE_OP(expr, 1));
}

// 0x49DBD0: a member function pointer
static SInt32 CInline_MFPointerSize(ENode* expr, SInt32 size, Boolean analysing) {
    if (CI_COUNTS(expr, analysing)) {
        size++;
    }
    size += CInline_ExprSize(ENODE_OP(expr, 0));
    return size + CInline_ExprSize(ENODE_OP(expr, 1));
}

// 0x49DC10
static SInt32 CInline_ObjAccessSize(ENode* expr, SInt32 size, Boolean analysing) {
    if (expr->data.objaccess.nonstatic && expr->data.objaccess.expr) {
        size += CInline_ExprSize(expr->data.objaccess.expr);
    }
    return size;
}

// 0x49DC40: free
static SInt32 CInline_LeafSize(ENode* expr, SInt32 size, Boolean analysing) {
    return size;
}

// 0x49DC50
static SInt32 CInline_OtherSize(ENode* expr, SInt32 size, Boolean analysing) {
    if (CI_COUNTS(expr, analysing)) {
        size++;
    }
    return size;
}

// 0x49DC80
static void CInline_InitExprSizers(void) {
    UInt8 i;

    for (i = 0; i < 0x75; i++) {
        switch (i) {
            case EPOSTINC:
            case EPOSTDEC:
            case EPREINC:
            case EPREDEC:
            case EINDIRECT:
            case EMONMIN:
            case EBINNOT:
            case ELOGNOT:
            case EFORCELOAD:
            case ETYPCON:
            case EBITFIELD:
                cinline_exprsizers[i] = CInline_MonadicSize;
                break;
            case EMUL:
            case EMULV:
            case EDIV:
            case EMODULO:
            case EADDV:
            case ESUBV:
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
            case ECOMMA:
            case EMIN:
            case EMAX:
            case EPMODULO:
            case EROTL:
            case EROTR:
            case EBCLR:
            case EBTST:
            case EBSET:
            case EPOINTERSTAR:
            case EDOTSTAR:
                cinline_exprsizers[i] = CInline_DiadicSize;
                break;
            case EINTCONST:
            case EFLOATCONST:
            case EOBJREF:
            case EPRECOMP:
            case ESCOPEBEGIN:
            case ESCOPEEND:
            case EINFO:
                cinline_exprsizers[i] = CInline_LeafSize;
                break;
            case ECOND:
                cinline_exprsizers[i] = CInline_CondSize;
                break;
            case EFUNCCALL:
            case EFUNCCALLP:
                cinline_exprsizers[i] = CInline_CallSize;
                break;
            case ENULLCHECK:
                cinline_exprsizers[i] = CInline_NullCheckSize;
                break;
            case EMFPOINTER:
                cinline_exprsizers[i] = CInline_MFPointerSize;
                break;
            case EOBJACCESS:
                cinline_exprsizers[i] = CInline_ObjAccessSize;
                break;
            default:
                cinline_exprsizers[i] = CInline_OtherSize;
                break;
        }
    }
}

// 0x49DD00
static SInt32 CInline_NopStmtSize(
    Statement* stmt, UInt8* flag, Boolean flag2, SInt32 size, Boolean analysing
) {
    return size;
}

// 0x49DD10
static SInt32 CInline_ExprStmtSize(
    Statement* stmt, UInt8* flag, Boolean flag2, SInt32 size, Boolean analysing
) {
    if ((UInt8)(stmt->expr->type - ESCOPEBEGIN) <= 2) {
        return size;
    }
    *flag = 0;
    if (!analysing || stmt->marked) {
        size++;
    }
    return size + CInline_ExprSize(stmt->expr);
}

// 0x49DD60
static SInt32 CInline_ReturnStmtSize(
    Statement* stmt, UInt8* flag, Boolean flag2, SInt32 size, Boolean analysing
) {
    if (!analysing || stmt->marked) {
        size++;
    }
    if (stmt->expr) {
        if (!flag2) {
            *flag = 0;
        }
        size += CInline_ExprSize(stmt->expr);
    }
    return size;
}

// 0x49DDA0
static SInt32 CInline_GotoStmtSize(
    Statement* stmt, UInt8* flag, Boolean flag2, SInt32 size, Boolean analysing
) {
    if (!analysing || stmt->marked) {
        size++;
    }
    return size;
}

// 0x49DDC0
static SInt32 CInline_AsmStmtSize(
    Statement* stmt, UInt8* flag, Boolean flag2, SInt32 size, Boolean analysing
) {
    *flag = 0;
    if (!analysing || stmt->marked) {
        size++;
    }
    return size;
}

// 0x49DDF0
static void CInline_InitStmtSizers(void) {
    UInt8 i;

    for (i = 0; i < 0x13; i++) {
        switch (i) {
            case ST_NOP:
            case ST_LABEL:
                cinline_stmtsizers[i] = CInline_NopStmtSize;
                break;
            case ST_EXPRESSION:
            case ST_SWITCH:
            case ST_IFGOTO:
            case ST_IFNGOTO:
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                cinline_stmtsizers[i] = CInline_ExprStmtSize;
                break;
            case ST_RETURN:
                cinline_stmtsizers[i] = CInline_ReturnStmtSize;
                break;
            case ST_GOTO:
                cinline_stmtsizers[i] = CInline_GotoStmtSize;
                break;
            case ST_ASM:
                cinline_stmtsizers[i] = CInline_AsmStmtSize;
                break;
            default:
                cinline_stmtsizers[i] = NULL;
                break;
        }
    }
}

// 0x49C760 (CInline_Init's b137 part)
void CInline_InitSizers(void) {
    CInline_InitExprSizers();
    CInline_InitStmtSizers();
}

// 0x49DE60
static SInt32 CInline_ExprSize(ENode* expr) {
    CI_ExprSizer func = cinline_exprsizers[expr->type];

    if (!func) {
        CError_Internal("CInline.c", 1788);
    }
    return func(expr, 0, cinline_analysing);
}

// 0x49DEA0
static SInt32 CInline_StmtSize(Statement* stmt, UInt8* flag, Boolean flag2) {
    CI_StmtSizer func = cinline_stmtsizers[stmt->type];

    if (!func) {
        CError_Internal("CInline.c", 1808);
    }
    return func(stmt, flag, flag2, 0, cinline_analysing);
}

// ---------------------------------------------------------------------------------------------

// 0x4E26B0 (CExprTools.c): every node of a tree, operands first, replaced by what func makes of it
ENode* CExpr_RewriteTree(ENode* expr, ENode* (*func)(ENode* expr)) {
    Statement* stmt;
    ENodeList* list;
    void* node;
    void* sub;

    switch (expr->type) {
        case ESTMT:
            for (stmt = ENODE_SLOT(expr, 0, Statement*); stmt; stmt = stmt->next) {
                switch (stmt->type) {
                    case ST_RETURN:
                        if (!stmt->expr) {
                            break;
                        }
                    case ST_EXPRESSION:
                    case ST_SWITCH:
                    case ST_IFGOTO:
                    case ST_IFNGOTO:
                    case ST_GOTOEXPR:
                        stmt->expr = CExpr_RewriteTree(stmt->expr, func);
                        break;
                    case ST_NOP:
                    case ST_LABEL:
                    case ST_GOTO:
                    case ST_BEGINCATCH:
                    case ST_ENDCATCH:
                    case ST_ENDCATCHDTOR:
                    case ST_ASM:
                        break;
                    default:
                        CError_Internal("CExprTools.c", 94);
                        stmt->expr = CExpr_RewriteTree(stmt->expr, func);
                        break;
                }
            }
            break;
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EINDIRECT:
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case EFORCELOAD:
        case ETYPCON:
        case EBITFIELD:
            expr->data.monadic = CExpr_RewriteTree(expr->data.monadic, func);
            break;
        case EMUL:
        case EMULV:
        case EDIV:
        case EMODULO:
        case EADDV:
        case ESUBV:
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
        case ECOMMA:
        case EMIN:
        case EMAX:
        case EPMODULO:
        case EROTL:
        case EROTR:
        case EBCLR:
        case EBTST:
        case EBSET:
        case EPOINTERSTAR:
        case EDOTSTAR:
        case ENULLCHECK:
        case EMFPOINTER:
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
            ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
            ENODE_OP(expr, 1) = CExpr_RewriteTree(ENODE_OP(expr, 1), func);
            break;
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case EPRECOMP:
        case ELABEL:
        case ESCOPEBEGIN:
        case ESCOPEEND:
        case ETEMP:
        case E80:
        case EINSTRUCTION:
            break;
        case ECOND:
        case ECONDASS:
            ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
            ENODE_OP(expr, 1) = CExpr_RewriteTree(ENODE_OP(expr, 1), func);
            ENODE_OP(expr, 2) = CExpr_RewriteTree(ENODE_OP(expr, 2), func);
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            for (list = expr->data.funccall.args; list; list = list->next) {
                list->node = CExpr_RewriteTree(list->node, func);
            }
            expr->data.funccall.funcref = CExpr_RewriteTree(expr->data.funccall.funcref, func);
            break;
        case EOBJACCESS:
            if (expr->data.objaccess.expr) {
                expr->data.objaccess.expr = CExpr_RewriteTree(expr->data.objaccess.expr, func);
            }
            break;
        case EINITTRYCATCH:
            if (ENODE_OP(expr, 0)) {
                ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
            }
            if (ENODE_OP(expr, 1)) {
                ENODE_OP(expr, 1) = CExpr_RewriteTree(ENODE_OP(expr, 1), func);
            }
            if (ENODE_OP(expr, 2)) {
                ENODE_OP(expr, 2) = CExpr_RewriteTree(ENODE_OP(expr, 2), func);
            }
            if (ENODE_OP(expr, 3)) {
                ENODE_OP(expr, 3) = CExpr_RewriteTree(ENODE_OP(expr, 3), func);
            }
            break;
        case EINFO:
            if (ENODE_OP(expr, 0)) {
                ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
            }
            break;
        case EGCCASM:
            for (node = ENODE_SLOT(expr, 1, void*); node; node = SLOT(node, 0, void*)) {
                SLOT(node, 2, ENode*) = CExpr_RewriteTree(SLOT(node, 2, ENode*), func);
            }
            for (node = ENODE_SLOT(expr, 2, void*); node; node = SLOT(node, 0, void*)) {
                SLOT(node, 2, ENode*) = CExpr_RewriteTree(SLOT(node, 2, ENode*), func);
            }
            break;
        case ETEMPLDEP:
            switch (EOFF(expr, 0x34, UInt8)) {
                case 1:
                    if (EOFF(expr, 0x21, UInt8)) {
                        ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
                    }
                    break;
                case 2:
                    for (node = ENODE_SLOT(expr, 0, void*); node; node = SLOT(node, 0, void*)) {
                        SLOT(node, 1, ENode*) = CExpr_RewriteTree(SLOT(node, 1, ENode*), func);
                    }
                    break;
                case 6:
                case 9:
                case 10:
                case 11:
                case 21:
                case 13:
                case 20:
                case 26:
                    ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
                    break;
                case 7:
                    for (node = ENODE_SLOT(expr, 1, void*); node; node = SLOT(node, 0, void*)) {
                        SLOT(node, 1, ENode*) = CExpr_RewriteTree(SLOT(node, 1, ENode*), func);
                    }
                    ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
                    break;
                case 12:
                    if (ENODE_OP(expr, 2)) {
                        ENODE_OP(expr, 2) = CExpr_RewriteTree(ENODE_OP(expr, 2), func);
                    }
                    for (node = ENODE_SLOT(expr, 3, void*); node; node = SLOT(node, 0, void*)) {
                        SLOT(node, 1, ENode*) = CExpr_RewriteTree(SLOT(node, 1, ENode*), func);
                    }
                    for (node = ENODE_SLOT(expr, 4, void*); node; node = SLOT(node, 0, void*)) {
                        SLOT(node, 1, ENode*) = CExpr_RewriteTree(SLOT(node, 1, ENode*), func);
                    }
                    break;
                case 14:
                    ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
                    ENODE_OP(expr, 1) = CExpr_RewriteTree(ENODE_OP(expr, 1), func);
                    break;
                case 15:
                case 16:
                case 17:
                case 18:
                case 19:
                    if (ENODE_OP(expr, 0)) {
                        ENODE_OP(expr, 0) = CExpr_RewriteTree(ENODE_OP(expr, 0), func);
                    }
                    break;
                case 0:
                case 3:
                case 4:
                case 5:
                case 8:
                case 22:
                case 23:
                case 24:
                case 25:
                case 27:
                    break;
                default:
                    CError_Internal("CExprTools.c", 291);
                    break;
            }
            break;
        case ECTORINIT:
            for (node = ENODE_SLOT(expr, 0, void*); node; node = SLOT(node, 0, void*)) {
                if (!((CIRStreamInitList*)node)->isExpr) {
                    for (sub = SLOT(node, 1, void*); sub; sub = SLOT(sub, 0, void*)) {
                        SLOT(sub, 1, ENode*) = CExpr_RewriteTree(SLOT(sub, 1, ENode*), func);
                    }
                } else if (SLOT(node, 1, ENode*)) {
                    SLOT(node, 1, ENode*) = CExpr_RewriteTree(SLOT(node, 1, ENode*), func);
                }
            }
            break;
        default:
            CError_Internal("CExprTools.c", 315);
            break;
    }
    return func(expr);
}

// 0x49F280: a copy of the statements (their expressions copied too)
static Statement* CInline_CopyStatements(Statement* stmt) {
    Statement* first;
    Statement** tail;
    Statement* copy;

    first = NULL;
    tail = &first;
    for (; stmt; stmt = stmt->next) {
        copy = lalloc(sizeof(Statement));
        memclrw(copy, sizeof(Statement));
        copy->type = stmt->type;
        copy->flags = stmt->flags;
        copy->value = stmt->value;
        copy->expr = NULL;
        copy->label = stmt->label;
        copy->dobjstack = stmt->dobjstack;
#if MWCCPSP_NATIVE // b137 copies the file offset's 0xC bytes at +0x16
        copy->sourcefilepath = stmt->sourcefilepath;
        copy->sourceline = stmt->sourceline;
        copy->sourceoffset = stmt->sourceoffset;
#else
        memcpy((char*)copy + 0x16, (char*)stmt + 0x16, 0xC);
#endif
        switch (stmt->type) {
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
                copy->expr = CInline_CopyExpression(stmt->expr, (CInlineCopyMode)0);
                break;
            case ST_NOP:
            case ST_LABEL:
            case ST_GOTO:
            case ST_ASM:
                break;
            default:
                CError_Internal("CInline.c", 3408);
                break;
        }
        *tail = copy;
        tail = &copy->next;
    }
    return first;
}

// 0x49F350
static ENode* CInline_MarkNode(ENode* expr) {
    expr->flags |= 8;
    return expr;
}

// 0x49F360: the copy's statements and nodes are marked as the function's own
static void CInline_MarkCopy(Statement* stmt) {
    for (; stmt; stmt = stmt->next) {
        stmt->marked = 1;
        switch (stmt->type) {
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
                CExpr_RewriteTree(stmt->expr, CInline_MarkNode);
                break;
            case ST_NOP:
            case ST_LABEL:
            case ST_GOTO:
            case ST_ASM:
                break;
            default:
                CError_Internal("CInline.c", 3469);
                break;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// the inliner's IR flow graph (IRFlowgraph.c 0x53E700..0x53EF90, TranslatorUtils.c 0x53F090..
// 0x53F460): blocks of statements with their successors and predecessors by block number; a
// label leads to its block (CLabel +0x10). A computed goto may reach every label whose address
// is taken (the pointer analysis that could narrow it is never given a function on ARM).

typedef struct IRNode {
    SInt32 index; // +0x00
    SInt32 nsucc; // +0x04
    SInt32* succ; // +0x08
    SInt32 npred; // +0x0C
    SInt32* pred; // +0x10
    Statement* first; // +0x14
    Statement* last; // +0x18
    UInt8 x1C[4];
    struct IRNode* next; // +0x20
} IRNode; // 0x24

typedef struct IRLabelList {
    struct IRLabelList* next; // +0x0
    CLabel* label; // +0x4
    UInt8 x8[8];
} IRLabelList; // 0x10

// what an asm statement's hook says of it (never set on ARM)
typedef struct IRAsmInfo {
    UInt8 x0[4];
    Boolean maythrow; // +0x04
    UInt8 x5[8];
    Boolean fallsthrough; // +0x0D
    SInt32 hasjumps; // +0x0E
    UInt8 x12[4];
    SInt32 ntargets; // +0x16
    UInt8 x1A[0xE0];
    CLabel* targets[14]; // +0xFA
} IRAsmInfo;

IRNode* ir_firstnode; // 0x63A858
IRNode* ir_lastnode; // 0x63A6E0
SInt32 ir_nnodes; // 0x63A640
IRNode** ir_nodes; // 0x63A878
void (*ir_asmhook)(Statement* stmt, IRAsmInfo* info); // 0x63A7DC
Object* ir_function; // 0x63A2C8
IRLabelList* ir_addrlabels; // 0x628000
SInt32 ir_naddrlabels; // 0x628004

extern void* (*cleanup_alloc)(SInt32 size); // CleanUpIR.c
extern void (*cleanup_free)(void* p); // CleanUpIR.c
extern Boolean CExcept_CanThrowException(Object* obj, Boolean flag);
extern Boolean CParser_ObjectIsSame(Object* a, Object* b);
extern void b137_func_004C96C0(Object* func, ENode* expr, void* result); // IroPointerAnalysis.c

#define LABELNODE(label) (*(IRNode**)&(label)->unk10)

// 0x53EDF0
static IRNode* IR_NewNode(void) {
    IRNode* node = cleanup_alloc(sizeof(IRNode));
    memset(node, 0, sizeof(IRNode));
    node->index = ir_nnodes++;
    node->next = NULL;
    return node;
}

// 0x53E700
static void IR_AppendNode(Statement* stmt) {
    IRNode* node = IR_NewNode();
    node->nsucc = 0;
    node->succ = NULL;
    node->npred = 0;
    node->pred = NULL;
    node->first = stmt;
    node->last = stmt;
    node->next = NULL;
    if (ir_firstnode) {
        ir_lastnode->next = node;
    } else {
        ir_firstnode = node;
    }
    ir_lastnode = node;
}

// 0x53E760
static void IR_AddSucc(IRNode* node, IRNode* target) {
    SInt32 i;

    for (i = 0; i < node->nsucc; i++) {
        if (target->index == node->succ[i]) {
            return;
        }
    }
    node->succ[node->nsucc++] = target->index;
    target->npred++;
}

// 0x53E7B0
static void IR_AddLabelSucc(IRNode* node, CLabel* label) {
    if (LABELNODE(label)) {
        IR_AddSucc(node, LABELNODE(label));
    } else {
        CError_Internal("IRFlowgraph.c", 222);
    }
}

// 0x53E7E0: a switch leads to its cases and its default
static void IR_SwitchSuccs(IRNode* node, SInt32 extra) {
    void* info;
    void* scan;
    SInt32 n;

    info = (void*)node->last->label;
    n = 1;
    for (scan = SLOT(info, 0, void*); scan; scan = SLOT(scan, 0, void*)) {
        n++;
    }
    node->succ = cleanup_alloc((n + extra) * sizeof(SInt32));
    for (scan = SLOT(info, 0, void*); scan; scan = SLOT(scan, 0, void*)) {
        IR_AddLabelSucc(node, SLOT(scan, 1, CLabel*));
    }
    IR_AddLabelSucc(node, SLOT(info, 2, CLabel*));
}

// 0x53E840
static void IR_AddPred(SInt32 index, SInt32 pred) {
    IRNode* node = ir_nodes[index];
    node->pred[node->npred++] = pred;
}

// 0x53E860: the catch blocks a statement may throw to
static SInt32 IR_CountHandlers(IRNode* node, Statement* stmt) {
    ExceptionAction* act;
    SInt32 n;

    n = 0;
    for (act = stmt->dobjstack; act; act = act->prev) {
        if (act->type == 0xD || act->type == 0xF) {
            n++;
        }
    }
    return n;
}

// 0x53E890
static void IR_AddHandlerSuccs(IRNode* node, Statement* stmt) {
    ExceptionAction* act;

    for (act = stmt->dobjstack; act; act = act->prev) {
        if (act->type == 0xD) {
            IR_AddLabelSucc(node, SLOT(&act->data, 2, CLabel*));
        } else if (act->type == 0xF) {
            IR_AddLabelSucc(node, SLOT(&act->data, 2, CLabel*));
        }
    }
}

// 0x53EE80: a call (or asm) that may throw
static Boolean IR_MayThrow(Statement* stmt) {
    IRAsmInfo info;
    ENode* expr;
    Object* obj;

    if (stmt->type == ST_EXPRESSION && (expr = stmt->expr)) {
        if (expr->type == EFUNCCALL ||
            expr->type == EFUNCCALLP ||
            (expr->type == EASS &&
             (expr = expr->data.diadic.right) &&
             (UInt8)(expr->type - EFUNCCALL) <= 1)) {
            obj = NULL;
            if (expr->data.funccall.funcref && expr->data.funccall.funcref->type == EOBJREF) {
                obj = expr->data.funccall.funcref->data.objref;
            }
            if (obj &&
                !CExcept_CanThrowException(obj, obj->datatype == 4 ? !(stmt->flags & 8) : 0)) {
                return 0;
            }
            return 1;
        }
    }
    if (stmt->type == ST_ASM && ir_asmhook) {
        ir_asmhook(stmt, &info);
        if (info.maythrow) {
            return 1;
        }
    }
    return 0;
}

// 0x53EF40: a call statement that may throw
static Boolean IR_CallMayThrow(Statement* stmt) {
    ENode* expr;

    if (stmt->type == ST_EXPRESSION && (expr = stmt->expr)) {
        if (expr->type == EFUNCCALL ||
            expr->type == EFUNCCALLP ||
            (expr->type == EASS &&
             (expr = expr->data.diadic.right) &&
             (UInt8)(expr->type - EFUNCCALL) <= 1)) {
            return IR_MayThrow(stmt);
        }
    }
    return 0;
}

// 0x53F090: the labels a goto (or computed goto) may reach
static IRLabelList* IR_GotoTargets(Statement* stmt, SInt32* count) {
    IRLabelList* list;
    IRLabelList* node;
    void* pts;
    void* p;
    void* next;
    Boolean all;

    if (stmt->type == ST_GOTO) {
        list = cleanup_alloc(sizeof(IRLabelList));
        memset(list, 0, sizeof(IRLabelList));
        list->label = stmt->label;
        *count = 1;
        return list;
    }
    if (stmt->type != ST_GOTOEXPR) {
        CError_Internal("TranslatorUtils.c", 387);
        return NULL;
    }
    all = 0;
    pts = NULL;
    if (copts.opt_pointer_analysis && stmt->expr->pointsTo && ir_function) {
        b137_func_004C96C0(ir_function, stmt->expr, &pts);
        if (!pts) {
            all = 1;
        } else {
            for (p = pts; p; p = SLOT(p, 0, void*)) {
                if (!SLOT(p, 1, ENode*) || SLOT(p, 1, ENode*)->type != ELABEL) {
                    all = 1;
                    break;
                }
            }
        }
    } else {
        all = 1;
    }
    list = NULL;
    if (!all) {
        *count = 0;
        for (p = pts; p; p = SLOT(p, 0, void*)) {
            if (!SLOT(p, 1, ENode*)->data.label) {
                CError_Internal("TranslatorUtils.c", 356);
            }
            node = cleanup_alloc(sizeof(IRLabelList));
            memset(node, 0, sizeof(IRLabelList));
            node->label = SLOT(p, 1, ENode*)->data.label;
            node->next = list;
            (*count)++;
            list = node;
        }
    }
    for (p = pts; p; p = next) {
        next = SLOT(p, 0, void*);
        IRO_free2(p);
    }
    if (all) {
        *count = ir_naddrlabels;
        list = ir_addrlabels;
    }
    return list;
}

// 0x53F230
static void IR_FreeTargets(IRLabelList* list) {
    IRLabelList* next;

    if (list == ir_addrlabels) {
        return;
    }
    for (; list; list = next) {
        next = list->next;
        cleanup_free(list);
    }
}

static void IR_AddAddrLabel(CLabel* label) {
    IRLabelList* node = cleanup_alloc(sizeof(IRLabelList));
    memset(node, 0, sizeof(IRLabelList));
    node->label = label;
    node->next = ir_addrlabels;
    ir_naddrlabels++;
    ir_addrlabels = node;
}

// 0x53F260: a label whose address is taken (&&label, or a label object)
static ENode* IR_CollectLabelAddr(ENode* expr) {
    CLabel* label;
    Object* obj;

    if (expr->type == ELABEL && expr->data.label) {
        IR_AddAddrLabel(expr->data.label);
    } else if (expr->type == EOBJREF && (obj = expr->data.objref)->datatype == 8) {
        for (label = Labels; label; label = label->next) {
            if (CParser_ObjectIsSame(obj->u.alias.object, ir_function) &&
                label->name == obj->name) {
                IR_AddAddrLabel(label);
            }
        }
        if (!label) {
            CError_Internal("TranslatorUtils.c", 442);
        }
    }
    return expr;
}

// 0x53F340: the labels whose address is taken
static void IR_CollectLabelAddrs(Statement* stmt) {
    ENode* expr;
    CLabel* label;

    ir_naddrlabels = 0;
    if (ir_addrlabels) {
        CError_Internal("TranslatorUtils.c", 455);
    }
    for (; stmt; stmt = stmt->next) {
        switch (stmt->type) {
            case ST_GOTOEXPR:
                expr = stmt->expr;
                if (expr &&
                    expr->type == EINDIRECT &&
                    expr->data.monadic &&
                    expr->data.monadic->type != EOBJREF) {
                    for (label = Labels; label; label = label->next) {
                        if (label->stmt && label->name->name[0] != '@') {
                            IR_AddAddrLabel(label);
                        }
                    }
                }
                CExpr_RewriteTree(stmt->expr, IR_CollectLabelAddr);
                break;
            case ST_EXPRESSION:
            case ST_SWITCH:
            case ST_IFGOTO:
            case ST_IFNGOTO:
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                CExpr_RewriteTree(stmt->expr, IR_CollectLabelAddr);
                break;
            case ST_RETURN:
                if (stmt->expr) {
                    CExpr_RewriteTree(stmt->expr, IR_CollectLabelAddr);
                }
                break;
        }
    }
}

// 0x53F430
static void IR_FreeLabelAddrs(void) {
    IRLabelList* list;
    IRLabelList* next;

    for (list = ir_addrlabels; list; list = next) {
        next = list->next;
        cleanup_free(list);
    }
    ir_addrlabels = NULL;
}

// 0x53EC10
static void IR_FreeNodeArray(void) {
    if (ir_nodes) {
        cleanup_free(ir_nodes);
    }
    ir_nodes = NULL;
}

// 0x53EC40
static void IR_BuildNodeArray(void) {
    IRNode* node;

    IR_FreeNodeArray();
    ir_nodes = cleanup_alloc(ir_nnodes * sizeof(IRNode*));
    memset(ir_nodes, 0, ir_nnodes * sizeof(IRNode*));
    for (node = ir_firstnode; node; node = node->next) {
        ir_nodes[node->index] = node;
    }
}

// 0x53EE30
static void IR_FreeNode(IRNode* node) {
    ir_nnodes--;
    if (node->succ) {
        cleanup_free(node->succ);
    }
    if (node->pred) {
        cleanup_free(node->pred);
    }
    cleanup_free(node);
}

// 0x53ECA0
static void IR_FreeGraph(void) {
    IRNode* node;
    IRNode* next;

    if (ir_firstnode) {
        for (node = ir_firstnode; node; node = next) {
            next = node->next;
            IR_FreeNode(node);
        }
    }
    ir_nnodes = 0;
    ir_firstnode = NULL;
    ir_lastnode = NULL;
}

// 0x53E8D0: each block's successors, then its predecessors
static void IR_ComputeEdges(void) {
    CLabel* label;
    IRNode* node;
    Statement* last;
    IRLabelList* list;
    IRLabelList* scan;
    IRAsmInfo info;
    SInt32 handlers;
    SInt32 count;
    SInt32 i;

    for (label = Labels; label; label = label->next) {
        LABELNODE(label) = NULL;
    }
    for (node = ir_firstnode; node; node = node->next) {
        node->nsucc = 0;
        node->npred = 0;
        if (node->first && node->first->type == ST_LABEL) {
            LABELNODE(node->first->label) = node;
        }
    }
    for (node = ir_firstnode; node; node = node->next) {
        if (!node->first) {
            if (node->next) {
                node->succ = cleanup_alloc(sizeof(SInt32));
                IR_AddSucc(node, node->next);
            }
            continue;
        }
        last = node->last;
        handlers = 0;
        if (IR_CallMayThrow(last)) {
            handlers = IR_CountHandlers(node, last);
        }
        switch (last->type) {
            case ST_GOTO:
                node->succ = cleanup_alloc((handlers + 1) * sizeof(SInt32));
                IR_AddLabelSucc(node, last->label);
                break;
            case ST_GOTOEXPR:
                list = IR_GotoTargets(last, &count);
                if (!list || count <= 0) {
                    CError_Internal("IRFlowgraph.c", 395);
                }
                node->succ = cleanup_alloc((count + handlers) * sizeof(SInt32));
                for (scan = list; scan; scan = scan->next) {
                    IR_AddLabelSucc(node, scan->label);
                    count--;
                }
                if (count) {
                    CError_Internal("IRFlowgraph.c", 409);
                }
                IR_FreeTargets(list);
                break;
            case ST_IFGOTO:
            case ST_IFNGOTO:
                node->succ = cleanup_alloc((handlers + 2) * sizeof(SInt32));
                IR_AddSucc(node, node->next);
                IR_AddLabelSucc(node, last->label);
                break;
            case ST_SWITCH:
                IR_SwitchSuccs(node, handlers);
                break;
            case ST_ASM:
                if (ir_asmhook) {
                    ir_asmhook(last, &info);
                    count = !info.fallsthrough + info.ntargets;
                    node->succ = cleanup_alloc((handlers + count) * sizeof(SInt32));
                    if (!info.fallsthrough) {
                        IR_AddSucc(node, node->next);
                    }
                    for (i = 0; i < info.ntargets; i++) {
                        IR_AddLabelSucc(node, info.targets[i]);
                    }
                    break;
                }
            default:
                if (node->next) {
                    node->succ = cleanup_alloc((handlers + 1) * sizeof(SInt32));
                    IR_AddSucc(node, node->next);
                } else if (handlers) {
                    node->succ = cleanup_alloc(handlers * sizeof(SInt32));
                }
                break;
        }
        if (handlers) {
            IR_AddHandlerSuccs(node, last);
        }
    }
    for (node = ir_firstnode; node; node = node->next) {
        if (node->npred) {
            node->pred = cleanup_alloc(node->npred * sizeof(SInt32));
        } else {
            node->pred = NULL;
        }
        node->npred = 0;
    }
    for (node = ir_firstnode; node; node = node->next) {
        for (i = 0; i < node->nsucc; i++) {
            IR_AddPred(node->succ[i], node->index);
        }
    }
}

// 0x53ECF0: the statements cut into blocks at labels, branches and calls that may throw
static void IR_BuildGraph(Statement* stmt) {
    IRAsmInfo info;
    CLabel* label;
    Boolean end;

    IR_FreeGraph();
    for (label = Labels; label; label = label->next) {
        LABELNODE(label) = NULL;
    }
    while (stmt) {
        IR_AppendNode(stmt);
        if (stmt->type == ST_LABEL) {
            LABELNODE(stmt->label) = ir_lastnode;
        }
        end = 0;
        while (!end && stmt->next && stmt->next->type != ST_ENTRY && stmt->next->type != ST_LABEL) {
            if (IR_MayThrow(stmt) && IR_CountHandlers(ir_lastnode, stmt)) {
                end = 1;
            }
            switch (stmt->type) {
                case ST_GOTO:
                case ST_SWITCH:
                case ST_IFGOTO:
                case ST_IFNGOTO:
                case ST_RETURN:
                case ST_EXIT:
                case ST_ENTRY:
                case ST_GOTOEXPR:
                    end = 1;
                    break;
                case ST_ASM:
                    if (ir_asmhook && stmt) {
                        ir_asmhook(stmt, &info);
                        if (info.hasjumps) {
                            end = 1;
                        }
                    }
                    break;
            }
            if (!end) {
                stmt = stmt->next;
            }
        }
        ir_lastnode->last = stmt;
        stmt = stmt->next;
    }
    IR_BuildNodeArray();
    IR_ComputeEdges();
}

// ---------------------------------------------------------------------------------------------
// the analysis of a function packed for inlining for size (0x49E700..0x49F800): for its
// arguments, the constant values and tests that make code unreachable once inlined, recorded in
// the packed data (CI_PackRecord) with the size each saves

// a list of (argument, value) pairs (0xC bytes); an empty list is one node without an argument
typedef struct CI_ArgList {
    struct CI_ArgList* next; // +0x0
    Object* object; // +0x4
    SInt32 value; // +0x8
} CI_ArgList;

// what the packed data records (0x18 bytes, the list at CMiddleLayerFuncData +0x4)
typedef struct CI_PackRecord {
    ENode* expr; // +0x00: the expression or condition (a copy)
    CI_ArgList* args; // +0x04: the arguments it depends on
    SInt32 size; // +0x08: its own size
    SInt32 saved; // +0x0C: the code it leaves unreachable when true
    SInt32 saved2; // +0x10: and when false
    struct CI_PackRecord* next; // +0x14
} CI_PackRecord;

BitVector* cinline_reached; // 0x60905A
BitVector* cinline_cases; // 0x60905E
BitVector* cinline_visited; // 0x609062

extern void Bv_AllocVectorLocal(BitVector** bv, UInt32 size); // IroBitVect.c
extern ENode* CExpr_NewDyadicNode(ENode* left, ENodeType type, ENode* right);

// 0x49E700
static Boolean CInline_False(void) {
    return 0;
}

// 0x49E710: the blocks reached from the first (a negative successor is a cut edge)
static void CInline_Reach(BitVector* vec) {
    BitVector* visited;
    IRNode* node;
    Boolean changed;
    SInt32 i;
    SInt32 succ;

    visited = cinline_visited;
    Bv_Clear(vec);
    Bv_Clear(visited);
    if (!ir_firstnode) {
        return;
    }
    Bv_SetBit(ir_firstnode->index, vec);
    do {
        changed = 0;
        for (node = ir_firstnode; node; node = node->next) {
            if (Bv_IsBitSet(node->index, vec) && !Bv_IsBitSet(node->index, visited)) {
                for (i = 0; i < node->nsucc; i++) {
                    succ = node->succ[i];
                    if (succ >= 0 && !Bv_IsBitSet(succ, vec)) {
                        changed = 1;
                        Bv_SetBit(succ, vec);
                    }
                }
                Bv_SetBit(node->index, visited);
            }
        }
    } while (changed);
}

// 0x49E840: the size of the blocks not reached
static SInt32 CInline_UnreachedSize(BitVector* vec) {
    IRNode* node;
    Statement* stmt;
    UInt8 flag;
    SInt32 size;

    size = 0;
    for (node = ir_firstnode; node; node = node->next) {
        if (!Bv_IsBitSet(node->index, vec)) {
            for (stmt = node->first; stmt && stmt != node->last->next; stmt = stmt->next) {
                size += CInline_StmtSize(stmt, &flag, 0);
            }
        }
    }
    return size;
}

// 0x49E8A0: the edge to target is cut
static void CInline_CutEdge(IRNode* node, IRNode* target) {
    SInt32 i;
    SInt32 index = target->index;

    for (i = 0; i < node->nsucc; i++) {
        if (index == node->succ[i]) {
            node->succ[i] = -index;
        }
    }
}

// 0x49E8E0: and restored
static void CInline_RestoreEdge(IRNode* node, IRNode* target) {
    SInt32 i;
    SInt32 index = target->index;

    for (i = 0; i < node->nsucc; i++) {
        if (-index == node->succ[i]) {
            node->succ[i] = index;
        }
    }
}

// 0x49E920
static void CInline_AllocAnalysis(void) {
    IRNode* node;

    Bv_AllocVectorLocal(&cinline_reached, ir_nnodes);
    Bv_AllocVectorLocal(&cinline_visited, ir_nnodes);
    Bv_AllocVectorLocal(&cinline_cases, ir_nnodes);
    for (node = ir_firstnode; node; node = node->next) {
        if (node->first && node->first != node->last->next && node->first->type == ST_LABEL) {
            LABELNODE(node->first->label) = node;
        }
    }
}

// 0x49E990
static void CInline_FreeAnalysis(void) {
    IRNode* node;

    for (node = ir_firstnode; node; node = node->next) {
        if (node->first && node->first != node->last->next && node->first->type == ST_LABEL) {
            LABELNODE(node->first->label) = NULL;
        }
    }
    cinline_cases = NULL;
    cinline_visited = NULL;
    cinline_reached = NULL;
}

// 0x49E9F0
Object* CInline_ArgListFirst(CI_ArgList* list, CI_ArgList** cur, SInt32* value) {
    *cur = list;
    if (list) {
        *value = list->value;
        return list->object;
    }
    *value = 0;
    return NULL;
}

// 0x49EA20
Object* CInline_ArgListNext(CI_ArgList* list, CI_ArgList** cur, SInt32* value) {
    if (list && cur) {
        *cur = (*cur)->next;
        if (*cur) {
            *value = (*cur)->value;
            return (*cur)->object;
        }
    }
    *value = 0;
    return NULL;
}

// 0x49EA60
static CI_ArgList* CInline_NewArgList(void) {
    CI_ArgList* list = CTool_PoolAlloc(sizeof(CI_ArgList));
    list->next = NULL;
    list->object = NULL;
    list->value = 0;
    return list;
}

// 0x49EA80
static CI_ArgList* CInline_MakeArgList(Object* obj, SInt32 value) {
    CI_ArgList* list;

    if (!obj) {
        CError_Internal("CInline.c", 2940);
    }
    list = CTool_PoolAlloc(sizeof(CI_ArgList));
    list->next = NULL;
    list->object = obj;
    list->value = value;
    return list;
}

static CI_ArgList* CInline_PrependArg(CI_ArgList* list, Object* obj, SInt32 value) {
    CI_ArgList* node = CTool_PoolAlloc(sizeof(CI_ArgList));
    node->next = list;
    node->object = obj;
    node->value = value;
    return node;
}

// 0x49EAC0: the arguments of both
static CI_ArgList* CInline_UnionArgLists(CI_ArgList* a, CI_ArgList* b) {
    CI_ArgList* result;
    CI_ArgList* scan;

    result = NULL;
    for (; a && a->object; a = a->next) {
        result = CInline_PrependArg(result, a->object, a->value);
    }
    for (; b && b->object; b = b->next) {
        for (scan = result; scan && scan->object != b->object; scan = scan->next) {}
        if (!scan) {
            result = CInline_PrependArg(result, b->object, b->value);
        }
    }
    return result ? result : CInline_NewArgList();
}

// 0x49EB60
static CI_ArgList* CInline_CopyArgList(CI_ArgList* list) {
    CI_ArgList* result;

    result = NULL;
    for (; list && list->object; list = list->next) {
        result = CInline_PrependArg(result, list->object, list->value);
    }
    return result ? result : CInline_NewArgList();
}

// 0x49EBC0
static void CInline_FreeArgList(CI_ArgList* list) {
    CI_ArgList* next;

    for (; list; list = next) {
        next = list->next;
        CTool_PoolFree(list, sizeof(CI_ArgList));
    }
}

// 0x49EBF0
static void CInline_Record(
    CMiddleLayerFuncData* data,
    ENode* expr,
    CI_ArgList* args,
    SInt32 size,
    SInt32 saved,
    SInt32 saved2
) {
    CI_PackRecord* old;
    CI_PackRecord* rec;

    if (!size && !saved && !saved2) {
        return;
    }
    if (!data) {
        CError_Internal("CInline.c", 3069);
    }
    old = data->records;
    rec = CTool_PoolAlloc(sizeof(CI_PackRecord));
    data->records = rec;
    rec->expr = expr ? CInline_CopyExpression(expr, (CInlineCopyMode)1) : NULL;
    rec->args = args;
    rec->size = size;
    rec->saved = saved;
    rec->saved2 = saved2;
    rec->next = old;
}

// 0x49ECE0: the code a conditional branch leaves unreachable when taken and when not
static void CInline_IfCost(IRNode* node, SInt32 base, SInt32* whentrue, SInt32* whenfalse) {
    Statement* last;
    Boolean isnot;
    IRNode* next;
    IRNode* target;
    SInt32 size;

    *whenfalse = 0;
    *whentrue = 0;
    if (!node || !(last = node->last) || (last->type != ST_IFGOTO && last->type != ST_IFNGOTO)) {
        CError_Internal("CInline.c", 3131);
    }
    isnot = node->last->type == ST_IFNGOTO;
    if (node->nsucc == 1) {
        *whenfalse = 1;
        *whentrue = 1;
        return;
    }
    if (node->nsucc != 2) {
        CError_Internal("CInline.c", 3143);
    }
    next = node->next;
    target = ir_nodes[node->succ[next == ir_nodes[node->succ[0]]]];
    if (!next || !target || next == node || next == target) {
        CError_Internal("CInline.c", 3155);
    }
    CInline_CutEdge(node, next);
    CInline_Reach(cinline_reached);
    size = CInline_UnreachedSize(cinline_reached) - base;
    CInline_RestoreEdge(node, next);
    if (size) {
        *whentrue += isnot ? 0 : size;
        *whenfalse += isnot ? size : 0;
    }
    size = 0;
    if (target != node) {
        CInline_CutEdge(node, target);
        CInline_Reach(cinline_reached);
        size = CInline_UnreachedSize(cinline_reached) - base;
        CInline_RestoreEdge(node, target);
        size++;
    }
    if (size) {
        *whentrue += isnot ? size : 0;
        *whenfalse += isnot ? 0 : size;
    }
}

// 0x49F270
static IRNode* CInline_LabelNode(CLabel* label) {
    return LABELNODE(label);
}

// 0x49EEB0: the code each case of a switch on the arguments leaves unreachable
static void CInline_SwitchCost(
    CMiddleLayerFuncData* data, ENode* expr, CI_ArgList* args, IRNode* node, SInt32 base
) {
    Statement* last;
    void* info;
    void* cases;
    void* scan;
    CLabel* label;
    IRNode* target;
    ENode* cond;
    ENode* k;
    SInt32 index;
    SInt32 size;
    SInt32 i;
    SInt32 succ;

    if (!node || !(last = node->last) || last->type != ST_SWITCH || node->nsucc <= 0) {
        CError_Internal("CInline.c", 3223);
    }
    for (i = 0; i < node->nsucc; i++) {
        target = ir_nodes[node->succ[i]];
        if (!target || target == node) {
            CError_Internal("CInline.c", 3233);
        }
    }
    if (node->nsucc == 1) {
        target = ir_nodes[node->succ[0]];
        CInline_Record(
            data, NULL, CInline_NewArgList(), CInline_ExprSize(expr) + (target == node->next), 0, 0
        );
        CInline_FreeArgList(args);
        return;
    }
    Bv_Clear(cinline_cases);
    info = (void*)last->label;
    for (cases = SLOT(info, 0, void*);; cases = SLOT(cases, 0, void*)) {
        label = cases ? SLOT(cases, 1, CLabel*) : SLOT(info, 2, CLabel*);
        index = CInline_LabelNode(label)->index;
        if (!Bv_IsBitSet(index, cinline_cases)) {
            Bv_SetBit(index, cinline_cases);
            for (i = 0; i < node->nsucc; i++) {
                succ = node->succ[i];
                if (succ != index && succ >= 0) {
                    CInline_CutEdge(node, ir_nodes[succ]);
                }
            }
            CInline_Reach(cinline_reached);
            size = CInline_UnreachedSize(cinline_reached) - base;
            for (i = 0; i < node->nsucc; i++) {
                succ = node->succ[i];
                if (succ != index && succ < 0) {
                    CInline_RestoreEdge(node, ir_nodes[-succ]);
                }
            }
            if (size) {
                cond = NULL;
                if (cases &&
                    CInline_LabelNode(SLOT(info, 2, CLabel*)) !=
                        CInline_LabelNode(SLOT(cases, 1, CLabel*))) {
                    // the values that lead to this case
                    for (scan = SLOT(info, 0, void*); scan; scan = SLOT(scan, 0, void*)) {
                        if (CInline_LabelNode(SLOT(scan, 1, CLabel*)) ==
                            CInline_LabelNode(SLOT(cases, 1, CLabel*))) {
                            k = intconstnode(expr->rtype, 0);
                            k->data.intval = ((SwitchCase*)scan)->min;
                            k = CExpr_NewDyadicNode(expr, EEQU, k);
                            cond = cond ? CExpr_NewDyadicNode(cond, ELOR, k) : k;
                        }
                    }
                    if (!cond) {
                        CError_Internal("CInline.c", 3303);
                    }
                    CInline_Record(data, cond, CInline_CopyArgList(args), 0, size, 0);
                } else {
                    // the default: none of the other cases' values
                    for (scan = SLOT(info, 0, void*); scan; scan = SLOT(scan, 0, void*)) {
                        if (CInline_LabelNode(SLOT(info, 2, CLabel*)) !=
                            CInline_LabelNode(SLOT(scan, 1, CLabel*))) {
                            k = intconstnode(expr->rtype, 0);
                            k->data.intval = ((SwitchCase*)scan)->min;
                            k = CExpr_NewDyadicNode(expr, ENOTEQU, k);
                            cond = cond ? CExpr_NewDyadicNode(cond, ELAND, k) : k;
                        }
                    }
                    if (cond) {
                        CInline_Record(data, cond, CInline_CopyArgList(args), 0, size, 0);
                    }
                }
            }
        }
        if (!cases) {
            break;
        }
    }
    CInline_Record(data, expr, args, CInline_ExprSize(expr), 0, 0);
}

// 0x49F3E0: the arguments an expression's value depends on, if it depends on nothing else
static CI_ArgList* CInline_ExprArgs(ENode* expr) {
    Object* obj;
    SInt32 index;
    CI_ArgList* a;
    CI_ArgList* b;
    CI_ArgList* result;

    switch (expr->type) {
        case EINTCONST:
            if (expr->rtype->type == TYPEINT && TYPE_INTEGRAL(expr->rtype)->integral < 0x11) {
                return CInline_NewArgList();
            }
            return NULL;
        case EFLOATCONST:
            return CInline_NewArgList();
        case EINDIRECT:
            if (expr->data.monadic->type == EOBJREF) {
                obj = expr->data.monadic->data.objref;
                if (obj->datatype == DLOCAL &&
                    obj->u.var.info &&
                    (index = *(SInt32*)&obj->u.var.info->varnumber) &&
                    !cinline_packlocals[index - 1].escapes &&
                    cinline_packlocals[index - 1].candidate) {
                    return CInline_MakeArgList(obj, index);
                }
            }
            return NULL;
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case ETYPCON:
            return CInline_ExprArgs(expr->data.monadic);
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
            if (!(a = CInline_ExprArgs(expr->data.diadic.left))) {
                return NULL;
            }
            if (!(b = CInline_ExprArgs(expr->data.diadic.right))) {
                return NULL;
            }
            result = CInline_UnionArgLists(a, b);
            CInline_FreeArgList(a);
            CInline_FreeArgList(b);
            return result;
    }
    return NULL;
}

// 0x49F4D0: an expression that depends only on arguments is recorded, else its operands
static void CInline_RecordExpr(
    CMiddleLayerFuncData* data, ENode* expr, CI_ArgList* args, SInt32 saved, SInt32 saved2
) {
    ENodeList* list;

    if (args) {
        CInline_Record(data, expr, args, CInline_ExprSize(expr), saved, saved2);
        return;
    }
    switch (expr->type) {
        case EMUL:
        case EMULV:
        case EDIV:
        case EMODULO:
        case EADDV:
        case ESUBV:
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
        case ECOMMA:
        case EMIN:
        case EMAX:
        case EPMODULO:
        case EROTL:
        case EROTR:
        case EBCLR:
        case EBTST:
        case EBSET:
        case EPOINTERSTAR:
        case EDOTSTAR:
        case ENULLCHECK:
        case EMFPOINTER:
            CInline_RecordExpr(data, ENODE_OP(expr, 0), CInline_ExprArgs(ENODE_OP(expr, 0)), 0, 0);
            CInline_RecordExpr(data, ENODE_OP(expr, 1), CInline_ExprArgs(ENODE_OP(expr, 1)), 0, 0);
            break;
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EINDIRECT:
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case EFORCELOAD:
        case ETYPCON:
        case EBITFIELD:
            CInline_RecordExpr(
                data, expr->data.monadic, CInline_ExprArgs(expr->data.monadic), 0, 0
            );
            break;
        case EOBJACCESS:
            if (expr->data.objaccess.nonstatic && expr->data.objaccess.expr) {
                CInline_RecordExpr(
                    data,
                    expr->data.objaccess.expr,
                    CInline_ExprArgs(expr->data.objaccess.expr),
                    0,
                    0
                );
            }
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            CInline_RecordExpr(
                data,
                expr->data.funccall.funcref,
                CInline_ExprArgs(expr->data.funccall.funcref),
                0,
                0
            );
            for (list = expr->data.funccall.args; list; list = list->next) {
                CInline_RecordExpr(data, list->node, CInline_ExprArgs(list->node), 0, 0);
            }
            break;
        case ECOND:
            CInline_RecordExpr(
                data, expr->data.cond.cond, CInline_ExprArgs(expr->data.cond.cond), 0, 0
            );
            CInline_RecordExpr(
                data, expr->data.cond.expr1, CInline_ExprArgs(expr->data.cond.expr1), 0, 0
            );
            CInline_RecordExpr(
                data, expr->data.cond.expr2, CInline_ExprArgs(expr->data.cond.expr2), 0, 0
            );
            break;
    }
}

// 0x49F6A0
static void CInline_Analyse(CMiddleLayerFuncData* data) {
    IRNode* node;
    Statement* stmt;
    ENode* expr;
    CI_ArgList* args;
    SInt32 base;
    SInt32 whentrue;
    SInt32 whenfalse;

    CInline_Reach(cinline_reached);
    base = CInline_UnreachedSize(cinline_reached);
    CInline_Record(data, NULL, CInline_NewArgList(), base, 0, 0);
    for (node = ir_firstnode; node; node = node->next) {
        for (stmt = node->first; stmt && stmt != node->last->next; stmt = stmt->next) {
            expr = stmt->expr;
            switch (stmt->type) {
                case ST_RETURN:
                    if (!expr) {
                        break;
                    }
                case ST_EXPRESSION:
                case ST_BEGINCATCH:
                case ST_ENDCATCH:
                case ST_ENDCATCHDTOR:
                    CInline_RecordExpr(data, expr, CInline_ExprArgs(expr), 0, 0);
                    break;
                case ST_IFGOTO:
                case ST_IFNGOTO:
                    args = CInline_ExprArgs(expr);
                    whentrue = 0;
                    whenfalse = 0;
                    if (args) {
                        CInline_IfCost(node, base, &whentrue, &whenfalse);
                    }
                    CInline_RecordExpr(data, expr, args, whentrue, whenfalse);
                    break;
                case ST_SWITCH:
                    if ((args = CInline_ExprArgs(expr))) {
                        CInline_SwitchCost(data, expr, args, node, base);
                    } else {
                        CInline_RecordExpr(data, expr, NULL, 0, 0);
                    }
                    break;
                case ST_NOP:
                case ST_LABEL:
                case ST_GOTO:
                case ST_ASM:
                    break;
                default:
                    CError_Internal("CInline.c", 3765);
                    break;
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------
// the uses of a function's arguments (0x49CF20..0x49D930): marked (the argument is read; its
// address is taken) or, when replacing, each read through the argument becomes a copy of the
// expression it stands for (cast to the read's type), or is only counted (cinline_costing)

Boolean cinline_replaced; // 0x609198
Boolean cinline_replacing; // 0x609199
Boolean cinline_costing; // 0x609067

extern ENode* CInline_FoldConst(ENode* expr); // CInline.c

static void CInline_ScanLocals(ENode* expr, Boolean addr, SInt32* cost, SInt32* origcost);

// 0x49D5F0: an argument is used, its address taken or not
static void CInline_MarkLocalUse(Object* obj, Boolean addr) {
    UInt32 i;

    for (i = 0; i < cinline_npacklocals; i++) {
        if (cinline_packlocals[i].object == obj) {
            cinline_packlocals[i].used = 1;
            cinline_packlocals[i].escapes = addr;
            return;
        }
    }
}

// 0x49CF20: an initializer tree's expressions
static void CInline_ScanInitTree(void* node, SInt32* cost, SInt32* origcost) {
    for (; node; node = SLOT(node, 0, void*)) {
        if (SLOT(node, 2, ENode*)) {
            CInline_ScanLocals(SLOT(node, 2, ENode*), 0, cost, origcost);
        }
        if (SLOT(node, 1, void*)) {
            CInline_ScanInitTree(SLOT(node, 1, void*), cost, origcost);
        }
    }
}

// a read of the argument obj: the replacement (or its cost) in place of expr
static void CInline_ReplaceLocal(
    ENode* expr, Object* obj, Boolean addr, SInt32* cost, SInt32* origcost
) {
    UInt32 i;
    ENode* repl;

    for (i = 0; i < cinline_npacklocals; i++) {
        if (cinline_packlocals[i].object != obj) {
            continue;
        }
        if (!cinline_replacing) {
            cinline_packlocals[i].used = 1;
            if (addr) {
                cinline_packlocals[i].candidate = 0;
            }
            return;
        }
        if (!(repl = cinline_packlocals[i].replacement)) {
            return;
        }
        if (!cinline_costing) {
            repl = CInline_CopyExpression(repl, (CInlineCopyMode)0);
        }
        if (repl->rtype != expr->rtype) {
            if (repl->rtype->type == TYPEINT && expr->rtype->type == TYPEINT) {
                if (cinline_costing) {
                    *cost += cinline_typecost ? cinline_typecost(repl->rtype, expr->rtype) : 1;
                } else {
                    repl = makemonadicnode(repl, ETYPCON);
                }
            }
            if (!cinline_costing) {
                repl->rtype = expr->rtype;
            }
        }
        if (cinline_costing) {
            *cost += CInline_ExprSize(repl) + cinline_packlocals[i].cost;
            *origcost += CInline_ExprSize(expr);
        } else {
            *expr = *repl;
        }
        cinline_replaced = 1;
        return;
    }
}

// the operands of a template-dependent node (subtype at +0x34)
static void CInline_ScanTemplDep(ENode* expr, SInt32* cost, SInt32* origcost) {
    void* list;
    void* sub;

    switch (EOFF(expr, 0x34, UInt8)) {
        case 5:
            if (ENODE_OP(expr, 5)) {
                CInline_ScanLocals(ENODE_OP(expr, 5), 0, cost, origcost);
            }
            break;
        case 1:
            if (EOFF(expr, 0x21, UInt8)) {
                CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
            }
            break;
        case 2:
            for (list = ENODE_SLOT(expr, 0, void*); list; list = SLOT(list, 0, void*)) {
                CInline_ScanLocals(SLOT(list, 1, ENode*), 0, cost, origcost);
            }
            break;
        case 6:
        case 9:
        case 10:
        case 11:
        case 21:
        case 13:
        case 20:
        case 26:
            CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
            break;
        case 7:
            CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
            for (list = ENODE_SLOT(expr, 1, void*); list; list = SLOT(list, 0, void*)) {
                CInline_ScanLocals(SLOT(list, 1, ENode*), 0, cost, origcost);
            }
            break;
        case 12:
            if (ENODE_OP(expr, 2)) {
                CInline_ScanLocals(ENODE_OP(expr, 2), 0, cost, origcost);
            }
            for (list = ENODE_SLOT(expr, 3, void*); list; list = SLOT(list, 0, void*)) {
                CInline_ScanLocals(SLOT(list, 1, ENode*), 0, cost, origcost);
            }
            for (list = ENODE_SLOT(expr, 4, void*); list; list = SLOT(list, 0, void*)) {
                CInline_ScanLocals(SLOT(list, 1, ENode*), 0, cost, origcost);
            }
            break;
        case 14:
            CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
            CInline_ScanLocals(ENODE_OP(expr, 1), 0, cost, origcost);
            break;
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
            if (ENODE_OP(expr, 0)) {
                CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
            }
            break;
        case 23:
        case 24:
            if ((sub = ENODE_SLOT(expr, 1, void*))) {
                switch (SLOT(sub, 1, UInt8)) {
                    case 0:
                        CInline_ScanLocals(SLOT(sub, 0, ENode*), 0, cost, origcost);
                        break;
                    case 1:
                        for (list = SLOT(sub, 0, void*); list; list = SLOT(list, 0, void*)) {
                            CInline_ScanLocals(SLOT(list, 1, ENode*), 0, cost, origcost);
                        }
                        break;
                    case 2:
                        CInline_ScanInitTree(SLOT(sub, 0, void*), cost, origcost);
                        break;
                    case 3:
                        break;
                    default:
                        CError_Internal("CInline.c", 1103);
                        break;
                }
            }
            break;
        case 0:
        case 3:
        case 4:
        case 8:
        case 22:
        case 25:
        case 27:
            break;
        default:
            CError_Internal("CInline.c", 1109);
            break;
    }
}

// 0x49CF70
static void CInline_ScanLocals(ENode* expr, Boolean addr, SInt32* cost, SInt32* origcost) {
    ENodeList* list;
    void* node;
    void* sub;

    while (1) {
        switch (expr->type) {
            case EPOSTINC:
            case EPOSTDEC:
            case EPREINC:
            case EPREDEC:
                expr = expr->data.monadic;
                addr = 1;
                continue;
            case EINDIRECT:
                if (expr->data.monadic->type == EOBJREF) {
                    CInline_ReplaceLocal(
                        expr, expr->data.monadic->data.objref, addr, cost, origcost
                    );
                    return;
                }
                expr = expr->data.monadic;
                addr = 0;
                continue;
            case EMONMIN:
            case EBINNOT:
            case ELOGNOT:
            case EFORCELOAD:
            case ETYPCON:
            case EBITFIELD:
                expr = expr->data.monadic;
                addr = 0;
                continue;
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
            case ECOMMA:
            case EMIN:
            case EMAX:
            case EROTL:
            case EROTR:
            case EPOINTERSTAR:
            case EDOTSTAR:
                CInline_ScanLocals(expr->data.diadic.left, 0, cost, origcost);
                expr = expr->data.diadic.right;
                addr = 0;
                continue;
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
                CInline_ScanLocals(expr->data.diadic.left, 1, cost, origcost);
                expr = expr->data.diadic.right;
                addr = 0;
                continue;
            case EINTCONST:
            case EFLOATCONST:
            case ESTRINGCONST:
            case EPRECOMP:
            case ELABEL:
            case ETEMP:
            case E80:
            case ESCOPEBEGIN:
            case ESCOPEEND:
            case EINSTRUCTION:
                return;
            case ECOND:
                CInline_ScanLocals(expr->data.cond.cond, 0, cost, origcost);
                CInline_ScanLocals(expr->data.cond.expr1, 0, cost, origcost);
                expr = expr->data.cond.expr2;
                addr = 0;
                continue;
            case EFUNCCALL:
            case EFUNCCALLP:
                CInline_ScanLocals(expr->data.funccall.funcref, 0, cost, origcost);
                for (list = expr->data.funccall.args; list; list = list->next) {
                    CInline_ScanLocals(list->node, 0, cost, origcost);
                }
                return;
            case EOBJREF:
                if (!cinline_replacing) {
                    CInline_MarkLocalUse(expr->data.objref, 1);
                }
                return;
            case ENULLCHECK:
            case EMFPOINTER:
                CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
                expr = ENODE_OP(expr, 1);
                addr = 0;
                continue;
            case EGCCASM:
                for (node = ENODE_SLOT(expr, 1, void*); node; node = SLOT(node, 0, void*)) {
                    CInline_ScanLocals(SLOT(node, 2, ENode*), 1, cost, origcost);
                }
                for (node = ENODE_SLOT(expr, 2, void*); node; node = SLOT(node, 0, void*)) {
                    CInline_ScanLocals(SLOT(node, 2, ENode*), 0, cost, origcost);
                }
                return;
            case EINFO:
                if (ENODE_OP(expr, 0)) {
                    CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
                }
                return;
            case ENEWEXCEPTION:
            case ENEWEXCEPTIONARRAY:
                CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
                CInline_ScanLocals(ENODE_OP(expr, 1), 0, cost, origcost);
                return;
            case EINITTRYCATCH:
                CInline_ScanLocals(ENODE_OP(expr, 0), 0, cost, origcost);
                CInline_ScanLocals(ENODE_OP(expr, 1), 0, cost, origcost);
                CInline_ScanLocals(ENODE_OP(expr, 2), 0, cost, origcost);
                CInline_ScanLocals(ENODE_OP(expr, 3), 0, cost, origcost);
                return;
            case EOBJACCESS:
                if (expr->data.objaccess.nonstatic && expr->data.objaccess.expr) {
                    CInline_ScanLocals(expr->data.objaccess.expr, 0, cost, origcost);
                }
                return;
            case ETEMPLDEP:
                CInline_ScanTemplDep(expr, cost, origcost);
                return;
            case ECTORINIT:
                for (node = ENODE_SLOT(expr, 0, void*); node; node = SLOT(node, 0, void*)) {
                    if (((CIRStreamInitList*)node)->isExpr) {
                        if (SLOT(node, 1, ENode*)) {
                            CInline_ScanLocals(SLOT(node, 1, ENode*), 0, cost, origcost);
                        }
                    } else {
                        for (sub = SLOT(node, 1, void*); sub; sub = SLOT(sub, 0, void*)) {
                            CInline_ScanLocals(SLOT(sub, 1, ENode*), 0, cost, origcost);
                        }
                    }
                }
                return;
            default:
                CError_Internal("CInline.c", 1136);
                continue;
        }
    }
}

// 0x49D650: the objects a statement's exception actions refer to escape
static void CInline_MarkActionLocals(ExceptionAction* act) {
    for (; act; act = act->prev) {
        switch (act->type) {
            case 1:
            case 3:
            case 4:
            case 5:
            case 7:
            case 17:
            case 19:
            case 9:
            case 10:
            case 11:
            case 14:
            case 22:
                CInline_MarkLocalUse(SLOT(&act->data, 0, Object*), 1);
                break;
            case 2:
            case 21:
            case 8:
            case 13:
                CInline_MarkLocalUse(SLOT(&act->data, 0, Object*), 1);
                CInline_MarkLocalUse(SLOT(&act->data, 1, Object*), 1);
                break;
            case 6:
                CInline_MarkLocalUse(SLOT(&act->data, 0, Object*), 1);
                CInline_MarkLocalUse(SLOT(&act->data, 1, Object*), 1);
                CInline_MarkLocalUse(SLOT(&act->data, 3, Object*), 1);
                break;
            case 20:
            case 12:
                CInline_MarkLocalUse(SLOT(&act->data, 0, Object*), 1);
                CInline_MarkLocalUse(SLOT(&act->data, 2, Object*), 1);
                break;
            case 15:
                CInline_MarkLocalUse(SLOT(&act->data, 3, Object*), 1);
                break;
            case 16:
            case 18:
                break;
            default:
                CError_Internal("CInline.c", 1241);
                break;
        }
    }
}

// 0x49D910
static ENode* CInline_FoldTree(ENode* expr) {
    return CExpr_RewriteTree(expr, CInline_FoldConst);
}

// 0x49D810: the arguments' uses in the statements (an asm statement makes them all escape)
static void CInline_ScanStatements(
    Statement* stmt, Boolean replacing, SInt32* cost, SInt32* origcost
) {
    UInt32 i;

    cinline_replacing = replacing;
    cinline_replaced = 0;
    for (; stmt; stmt = stmt->next) {
        switch (stmt->type) {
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
                CInline_ScanLocals(stmt->expr, 0, cost, origcost);
                if (cinline_replaced) {
                    if (!cinline_costing) {
                        stmt->expr = CInline_FoldTree(stmt->expr);
                    }
                    cinline_replaced = 0;
                }
                break;
            case ST_ASM:
                if (!replacing) {
                    for (i = 0; i < cinline_npacklocals; i++) {
                        cinline_packlocals[i].used = 1;
                        cinline_packlocals[i].escapes = 1;
                        cinline_packlocals[i].candidate = 0;
                    }
                }
                return;
            case ST_NOP:
            case ST_LABEL:
            case ST_GOTO:
                break;
            default:
                CError_Internal("CInline.c", 1305);
                break;
        }
        if (stmt->dobjstack && !replacing) {
            CInline_MarkActionLocals(stmt->dobjstack);
        }
    }
}

// 0x49DF30: whether (0) and how (3, 6 when only expressions and a last return) a function may be
// inlined
static UInt8 CInline_InlineClass(Object* func, Statement* stmt) {
    TypeFunc* tfunc;
    FuncArg* arg;
    UInt8 result;

    tfunc = TYPE_FUNC(func->type);
    if (tfunc->flags & 0x20000) {
        return 0;
    }
    switch (CMach_GetFunctionResultClass(tfunc)) {
        case 0:
            break;
        case 1:
            if (tfunc->functype->type == TYPECLASS &&
                CClass_Destructor(TYPE_CLASS(tfunc->functype))) {
                return 0;
            }
            break;
        default:
            return 0;
    }
    for (arg = tfunc->args; arg; arg = arg->next) {
        if (arg == &elipsis) {
            return 0;
        }
        if (arg == &oldstyle) {
            break;
        }
        if (arg->type->type == TYPECLASS && CClass_Destructor(TYPE_CLASS(arg->type))) {
            return 0;
        }
    }
    result = 6;
    for (; stmt; stmt = stmt->next) {
        if (stmt->dobjstack) {
            return 3;
        }
        switch (stmt->type) {
            case ST_EXPRESSION:
                break;
            case ST_RETURN:
                if (!stmt->next && (stmt->expr || TYPE_FUNC(func->type)->functype == &stvoid)) {
                    break;
                }
                result = 3;
                break;
            default:
                result = 3;
                break;
        }
    }
    return result;
}

// 0x49DEF0: the size of the statements (flag: whether they are all simple)
static SInt32 CInline_StatementsSize(Statement* stmt, UInt8* flag, Boolean flag2) {
    SInt32 size;

    size = 0;
    *flag = 1;
    for (; stmt; stmt = stmt->next) {
        size += CInline_StmtSize(stmt, flag, flag2);
    }
    return size;
}

// 0x49EC80: the packed data's lists go
static void CInline_FreePackLists(CMiddleLayerFuncData* data) {
    CI_PackRecord* rec;
    CI_PackRecord* next;

    if (!data) {
        CError_Internal("CInline.c", 3091);
    }
    for (rec = data->records; rec; rec = next) {
        next = rec->next;
        CInline_FreeArgList(rec->args);
        rec->args = NULL;
        CTool_PoolFree(rec, sizeof(CI_PackRecord));
    }
    data->records = NULL;
}

// 0x49FAC0: small enough to inline for size
static Boolean CInline_SmallForSize(CMiddleLayerFuncData* data) {
    return (UInt32)data->size <= (UInt32)copts.unk24A;
}

// 0x49D930: the table of the function's arguments, then their uses
static void CInline_FindPackLocals(Statement* stmt, ObjectList* list) {
    ObjectList* scan;
    UInt32 i;

    for (i = 0, scan = list; scan; scan = scan->next) {
        i++;
    }
    cinline_npacklocals = i;
    if (!i) {
        cinline_packlocals = NULL;
        return;
    }
    cinline_packlocals = lalloc(i * sizeof(CI_PackLocal));
    memclrw(cinline_packlocals, i * sizeof(CI_PackLocal));
    for (i = 0, scan = list; scan; scan = scan->next, i++) {
        cinline_packlocals[i].object = scan->object;
        cinline_packlocals[i].candidate = 1;
    }
    CInline_ScanStatements(stmt, 0, NULL, NULL);
}

// 0x49F3C0
static void CInline_MarkStatements(Statement* stmt) {
    for (; stmt; stmt = stmt->next) {
        stmt->marked = 1;
    }
}

// 0x4A1B50
static void CInline_AnalyseForPacking(CodeGenFunction* fd, CMiddleLayerFuncData* data) {
    Statement* stmts;
    Statement* copy;
    Statement* clean;
    void* (*savealloc)(SInt32 size);
    UInt32 i;
    int candidates;
    TypeFunc* tfunc;
    Boolean skip;

    data->xE4[0] = fd->func ? CInline_InlineClass(fd->func, fd->stmts->next) : 0;
    data->size = CInline_StatementsSize(
        fd->stmts, (UInt8*)&data->xE4[1], fd->func && (TYPE_FUNC(fd->func->type)->flags & 0x3000)
    );
    if (data->records) {
        CInline_FreePackLists(data);
    }
    if (!fd->func) {
        return;
    }
    if (fd->func->type->type != TYPEFUNC) {
        CError_Internal("CInline.c", 6670);
    }
    tfunc = TYPE_FUNC(fd->func->type);
    skip = 1;
    if (!(tfunc->flags & 0x100000)) {
        if (!(fd->func->nspace->theclass && (fd->func->nspace->theclass->flags & 0x100))) {
            skip = 0;
        }
    }
    if (skip) {
        return;
    }
    if (!copts.inlineforsize || !copts.optimizesize || !CInline_SmallForSize(data)) {
        return;
    }
    stmts = fd->stmts;
    CInline_FindPackLocals(stmts, fd->arguments);
    candidates = 0;
    for (i = 0; i < cinline_npacklocals; i++) {
        if (!cinline_packlocals[i].object->u.var.info) {
            CError_Internal("CInline.c", 6697);
        }
        *(SInt32*)&cinline_packlocals[i].object->u.var.info->varnumber = i + 1;
        if (cinline_packlocals[i].candidate && !cinline_packlocals[i].escapes) {
            candidates++;
        }
    }
    if (!candidates) {
        return;
    }
    copy = CInline_CopyStatements(stmts);
    savealloc = cleanup_alloc;
    cleanup_alloc = lalloc;
    CInline_MarkCopy(copy);
    clean = CleanUpIR(copy);
    IR_CollectLabelAddrs(clean);
    IR_BuildGraph(clean);
    CInline_AllocAnalysis();
    cinline_analysing = 1;
    CInline_Analyse(data);
    cinline_analysing = 0;
    CInline_FreeAnalysis();
    IR_FreeGraph();
    IR_FreeLabelAddrs();
    cleanup_alloc = savealloc;
    CInline_MarkStatements(clean);
}

// 0x4A1D60
void CInline_PackFuncData(CodeGenFunction* fd, CMiddleLayerFuncData* data) {
    if (fd->func && fd->func->type->type != TYPEFUNC) {
        CError_Internal("CInline.c", 6749);
    }
    memclrw(data, sizeof(CMiddleLayerFuncData));
    b137_func_00477F80(&data->state);
    CInline_AnalyseForPacking(fd, data);
    data->block = CIRStream_WriteFunc(fd);
}

// 0x4A0550
Boolean CInline_CanInlineFunc(Object* func, Statement* stmt, Boolean* flag) {
    Boolean result;

    *flag = 0;
    result = *flag;
    if (func->qual & Q_ASM) {
        return 0;
    }
    if (func->qual & Q_INLINE) {
        return !*flag;
    }
    if (!copts.auto_inline && !(copts.inlineforsize && copts.optimizesize)) {
        return result;
    }
    if (copts.dontinline) {
        return result;
    }
    if (!CInline_InlineClass(func, stmt->next)) {
        return result;
    }
    if (!copts.inlineforsize || !copts.optimizesize) {
        if (!CInline_IsSmallFunction(func, stmt->next)) {
            return result;
        }
    }
    if (!*flag) {
        result = 1;
        TYPE_FUNC(func->type)->flags |= FUNC_AUTO_INLINE;
    }
    return result;
}

// ---------------------------------------------------------------------------------------------
// the expansion (0x49E020..0x49E5A0, 0x49F800..0x49FE90, 0x4A1DC0..0x4A3C70): a call to an
// inline function is replaced by the function's body read back from its IR stream, its
// arguments assigned to the function's argument objects (or substituted for them: CI_PackLocal);
// a call the expression cannot hold is expanded after its statement (cinl_deferred). With
// cinline_costing set, nothing is changed and the routines only add up the sizes: what a call
// costs before and after (the inlining-for-size decision, CInline_CheckCost).

#define FUNCDATA_SIZE(data) ((data)->size)
#define FUNCDATA_CLASS(data) ((UInt8)(data)->xE4[0])

Boolean cinl_expanded; // 0x609010: the last CInline_ExpandStatements expanded something
CI_ArgList* cinl_substargs; // 0x609012
ENodeList* cinl_substvalues; // 0x609016
CodeGenFunction cinl_funcstate; // 0x60901A: the function being expanded into
Object* cinl_func; // 0x609050
Boolean cinl_recursive; // 0x609054
SInt32 cinl_budget; // 0x609056: the largest expansion (inline_bottom_up)
Boolean cinl_ipa; // 0x609068: CInline_ExpandProgram is running
Boolean cinl_needserialize; // 0x609076
Boolean cinl_candefer; // 0x609077
SInt16 cinl_ndeferred; // 0x609078
ENode* cinl_deferred[64]; // 0x60907A
SInt16 cinl_level; // 0x609182
Boolean cinl_anyexpanded; // 0x609184
Boolean cinl_needfold; // 0x609185
static Boolean cinl_sideeffect; // 0x609011 (CInline.c's cinline_has_sideeffect)

extern UInt32 ENode_GetQuals(ENode* expr);
extern void CInline_SerializeStatement(Statement* stmt); // CInline.c
// b137 (0x49CE10, CInline.c): a load of the object is trivial
static Boolean CInline_IsTrivialObject(Object* object) {
    if (object->datatype == DLOCAL && !(object->flags & OBJECT_REFERENCED)) {
        return TRUE;
    }
    if (is_const_object(object)) {
        return TRUE;
    }
    return FALSE;
}

// b137 (0x49CD50, CInline.c, global): an expression without side effects that is cheap to
// evaluate again (the 3.0.1 function of the name asks the opposite)
Boolean CInline_IsTrivialExpression(ENode* expr) {
    while (1) {
        switch (expr->type) {
            case EINTCONST:
            case EFLOATCONST:
            case EOBJREF:
            case ESCOPEBEGIN:
            case ESCOPEEND:
            case EINFO:
                return TRUE;
            case ESTRINGCONST:
                return !copts.dont_reuse_strings;
            case EOBJACCESS:
                if (expr->data.objaccess.nonstatic && expr->data.objaccess.expr) {
                    return CInline_IsTrivialExpression(expr->data.objaccess.expr);
                }
                return FALSE;
            case EINDIRECT:
                if (ENODE_IS(expr->data.monadic, EOBJREF)) {
                    return CInline_IsTrivialObject(expr->data.monadic->data.objref);
                }
                return FALSE;
            case EMONMIN:
            case EBINNOT:
            case ELOGNOT:
            case ETYPCON:
            case EBITFIELD:
                expr = expr->data.monadic;
                continue;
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
            case ECOMMA:
            case EMIN:
            case EMAX:
            case EROTL:
            case EROTR:
                if (!CInline_IsTrivialExpression(expr->data.diadic.left)) {
                    return FALSE;
                }
                expr = expr->data.diadic.right;
                continue;
            case ECOND:
                if (!CInline_IsTrivialExpression(expr->data.cond.cond)) {
                    return FALSE;
                }
                if (!CInline_IsTrivialExpression(expr->data.cond.expr1)) {
                    return FALSE;
                }
                expr = expr->data.cond.expr2;
                continue;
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
            case EGCCASM:
            case EMFPOINTER:
            case ETEMP:
            case EINSTRUCTION:
                return FALSE;
            default:
                CError_Internal("CInline.c", 619);
                continue;
        }
    }
}
extern CodeGenFunction b137_data_0063D3DE; // CMiddleLayer.c
extern void b137_func_0046B080(CompilerLinkerParamBlk* params);

static Statement* CInline_InlineBody(
    Object* func,
    Statement* stmt,
    ENode* call,
    CLabel* label,
    Object* result,
    Boolean keepstmt,
    SInt32* cost,
    SInt32* origcost
);
static ENode* CInline_InlineCall(
    ENode* expr, Statement* stmt, Boolean* ok, SInt32* cost, SInt32* origcost
);
static Statement* CInline_InlineStatementCall(
    Statement* stmt, Boolean* ok, SInt32* cost, SInt32* origcost
);

static Object* CInline_CallObject(ENode* expr) {
    Object* obj = expr->data.funccall.funcref->data.objref;
    if (obj->datatype == DALIAS) {
        obj = obj->u.alias.object;
    }
    return obj;
}

// 0x49E020: an inline function (or one to inline automatically)
static Boolean CInline_IsInlineFunc(Object* obj) {
    return obj->type->type == TYPEFUNC &&
        ((obj->qual & 0x10) || (TYPE_FUNC(obj->type)->flags & 0x800));
}

// 0x49E050: a call to an inline function, made directly
static Boolean CInline_IsInlineCall(ENode* funcref) {
    Object* obj = funcref->data.objref;

    if (obj->type->type != TYPEFUNC) {
        return 0;
    }
    if (!(obj->qual & 0x10) && !(TYPE_FUNC(obj->type)->flags & 0x800)) {
        return 0;
    }
    if (obj->datatype == DFUNC) {
        return 1;
    }
    if (obj->datatype == DVFUNC && (funcref->flags & 8)) {
        return 1;
    }
    return 0;
}

// 0x49E0A0: a function's size with the calls it makes expanded (beyond the budget: budget + 1)
static SInt32 CInline_ExpandedSize(CMiddleLayerFuncData* data, SInt32 size, SInt32 depth) {
    CIRStreamTable* table;
    CIRStreamTableEntry* entry;
    CMiddleLayerFuncData* calldata;
    UInt32 n;
    UInt32 i;
    UInt32 j;
    SInt32 grow;

    size = size + FUNCDATA_SIZE(data) - 1;
    if ((UInt32)size >= (UInt32)cinl_budget || !(table = (CIRStreamTable*)data->block)) {
        return size;
    }
    n = table->numRefs;
    for (i = 0, entry = table->refs; i < n; i++, entry++) {
        if (entry->kind == 1 && entry->x6 && entry->ptr == cinl_func) {
            cinl_recursive = 1;
            break;
        }
    }
    for (i = 0, entry = table->refs; i < n; i++, entry++) {
        if (entry->kind != 1 ||
            !entry->x6 ||
            (UInt8)(((Object*)entry->ptr)->datatype - DFUNC) > 1 ||
            !(calldata = CMiddleLayer_GetFuncData(entry->ptr))) {
            continue;
        }
        if (entry->ptr == cinl_func) {
            cinl_recursive = 1;
        }
        if (!depth) {
            if (!cinl_recursive) {
                return cinl_budget + 1;
            }
            continue;
        }
        if ((UInt32)size > (UInt32)cinl_budget) {
            return cinl_budget + 1;
        }
        grow = CInline_ExpandedSize(calldata, size, depth - 1) - size;
        for (j = 0; j < entry->x6; j++) {
            size += grow;
            if ((UInt32)size > (UInt32)cinl_budget) {
                return cinl_budget + 1;
            }
        }
    }
    return size;
}

// 0x49E210
static SInt32 CInline_ExprExpandedSize(ENode* expr, SInt32 depth) {
    CMiddleLayerFuncData* data;
    ENodeList* list;
    SInt32 size;
    SInt32 n;

    n = 0;
    switch (expr->type) {
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EINDIRECT:
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case EFORCELOAD:
        case ETYPCON:
        case EBITFIELD:
            n = 1 + CInline_ExprExpandedSize(expr->data.monadic, depth);
            break;
        case EMUL:
        case EMULV:
        case EDIV:
        case EMODULO:
        case EADDV:
        case ESUBV:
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
        case ECOMMA:
        case EMIN:
        case EMAX:
        case EPMODULO:
        case EROTL:
        case EROTR:
        case EBCLR:
        case EBTST:
        case EBSET:
        case EPOINTERSTAR:
        case EDOTSTAR:
        case ENULLCHECK:
        case EMFPOINTER:
            n = 1 + CInline_ExprExpandedSize(ENODE_OP(expr, 0), depth);
            n += CInline_ExprExpandedSize(ENODE_OP(expr, 1), depth);
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            if (expr->data.funccall.funcref->type == EOBJREF &&
                (data = CMiddleLayer_GetFuncData(expr->data.funccall.funcref->data.objref)) &&
                CInline_IsInlineCall(expr->data.funccall.funcref)) {
                if (!depth) {
                    n++;
                } else {
                    size = CInline_ExpandedSize(data, 0, depth - 1);
                    n += size > cinl_budget ? 1 : size;
                }
            } else {
                n++;
            }
            for (list = expr->data.funccall.args; list; list = list->next) {
                n += CInline_ExprExpandedSize(list->node, depth);
            }
            break;
        case ECOND:
            n = 1 + CInline_ExprExpandedSize(expr->data.cond.cond, depth);
            n += CInline_ExprExpandedSize(expr->data.cond.expr1, depth);
            n += CInline_ExprExpandedSize(expr->data.cond.expr2, depth);
            break;
        case EOBJACCESS:
            if (expr->data.objaccess.nonstatic && expr->data.objaccess.expr) {
                n += CInline_ExprExpandedSize(expr->data.objaccess.expr, depth);
            }
            break;
        case EINTCONST:
        case EFLOATCONST:
        case EOBJREF:
        case ESCOPEBEGIN:
        case ESCOPEEND:
        case EINFO:
            break;
        default:
            n++;
            break;
    }
    return n;
}

// 0x49E390: the size of the statements with their calls expanded
static SInt32 CInline_FuncExpandedSize(Statement* stmt) {
    SInt32 depth;
    SInt32 n;

    depth = copts.inlinelevel;
    if (!depth) {
        depth = 8;
    }
    n = 0;
    for (; stmt; stmt = stmt->next) {
        switch (stmt->type) {
            case ST_NOP:
                break;
            case ST_EXPRESSION:
                if (stmt->expr->type == ESCOPEBEGIN ||
                    stmt->expr->type == ESCOPEEND ||
                    stmt->expr->type == EINFO) {
                    break;
                }
            case ST_SWITCH:
            case ST_IFGOTO:
            case ST_IFNGOTO:
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                n++;
                n += CInline_ExprExpandedSize(stmt->expr, depth);
                break;
            case ST_RETURN:
                n++;
                if (stmt->expr) {
                    n += CInline_ExprExpandedSize(stmt->expr, depth);
                }
                break;
            case ST_LABEL:
            case ST_GOTO:
            case ST_ASM:
                n++;
                break;
            default:
                CError_Internal("CInline.c", 2425);
                break;
        }
    }
    return n;
}

// 0x49E420: small enough for the size limit of inlining for size
static Boolean CInline_FitsForSize(SInt32 size, CMiddleLayerFuncData* data) {
    return copts.globaloptimizer &&
        copts.optimization_level >= 2 &&
        data &&
        data->block &&
        (UInt32)size <= (UInt32)copts.unk246 &&
        (UInt32)FUNCDATA_SIZE(data) <= (UInt32)copts.unk246 &&
        (UInt32)(size + FUNCDATA_SIZE(data)) <= (UInt32)copts.unk246;
}

// 0x49E470: whole-program mode: a function called once, that no other file can call
static Boolean CInline_CalledOnce(Object* obj) {
    NameSpace* nspace;
    CCallGraphNode* node;
    CCallGraphEdge* edge;
    Boolean unnamed;
    SInt32 n;

    unnamed = 0;
    for (nspace = obj->nspace; nspace; nspace = nspace->parent) {
        if (nspace->is_unnamed) {
            unnamed = 1;
            break;
        }
    }
    if (!cinl_ipa || !(node = obj->cgnode) || !node->callers || (obj->flags & 8) || node->isInit) {
        return 0;
    }
    if (b137_data_006464B4 != 2 &&
        obj->sclass != TK_STATIC &&
        !(obj->qual & 0x20000) &&
        !(obj->qual & 0x10) &&
        !unnamed) {
        return 0;
    }
    n = 0;
    for (edge = node->callers; edge; edge = edge->next) {
        if (edge->flags & 1) {
            return 0;
        }
        n += edge->weight;
        if (n < 0 || n > 1) {
            return 0;
        }
    }
    return n == 1;
}

// 0x49E530: whole-program mode: a call inlined is no longer a call
static void CInline_DropCallEdge(Object* caller, Object* callee) {
    CCallGraphNode* node;
    CCallGraphEdge* edge;

    if (cinl_ipa && (node = caller->cgnode) && callee->cgnode) {
        for (edge = callee->cgnode->callers; edge; edge = edge->next) {
            if (edge->node && edge->node == node) {
                edge->weight--;
                return;
            }
        }
    }
}

// 0x49E580: what a call costs besides its arguments
static SInt32 CInline_CallCost(ENode* expr) {
    ENodeList* list;
    SInt32 n;

    n = 0;
    for (list = expr->data.funccall.args; list; list = list->next) {
        n++;
    }
    return n + 5;
}

SInt32 (*cinline_callcost)(ENode* expr) = CInline_CallCost; // 0x5E4AF8

// 0x49E5A0: inlining the call is no larger than calling (saved: the size inlined; limit: the
// size called)
static Boolean CInline_CheckCost(
    Object* callee,
    Statement* stmt,
    ENode* expr,
    SInt32 size,
    CMiddleLayerFuncData* data,
    Boolean stmtlevel,
    SInt32* saved,
    SInt32* limit
) {
    Boolean ok;
    SInt32 cost;
    SInt32 origcost;

    *limit = 0;
    *saved = *limit;
    *limit += size;
    *limit += FUNCDATA_SIZE(data);
    if (cinline_callcost) {
        *limit += cinline_callcost(expr);
    }
    if ((UInt32)FUNCDATA_SIZE(data) > 10 &&
        (UInt32)((FUNCDATA_SIZE(data) - 10) >> 1) > (UInt32)CInline_ExprSize(expr)) {
        *saved += size - 1 + FUNCDATA_SIZE(data) + FUNCDATA_SIZE(data);
    } else {
        cinline_costing = 1;
        if (stmtlevel) {
            CInline_InlineStatementCall(stmt, &ok, &cost, &origcost);
        } else {
            CInline_InlineCall(expr, stmt, &ok, &cost, &origcost);
        }
        cinline_costing = 0;
        if (!ok) {
            return 0;
        }
        if ((UInt32)origcost > (UInt32)(size + cost)) {
            CError_Internal("CInline.c", 2639);
        }
        *saved += size + cost + FUNCDATA_SIZE(data) - origcost;
    }
    if (!callee) {
        CError_Internal("CInline.c", 2647);
    }
    return (UInt32)*saved <= (UInt32)*limit;
}

// 0x49F800: the nth (from 1) of a call's arguments
static ENode* CInline_NthArg(SInt32 n, ENodeList* list) {
    SInt32 i;

    if (n) {
        for (i = 1; list; list = list->next, i++) {
            if (i == n) {
                return list->node;
            }
        }
    }
    return NULL;
}

// 0x49F830
static Boolean CInline_IsConstant(ENode* expr) {
    switch (expr->type) {
        case EINTCONST:
            if (expr->rtype->type == TYPEINT && TYPE_INTEGRAL(expr->rtype)->integral < 0x11) {
                return 1;
            }
            break;
        case EFLOATCONST:
            return 1;
    }
    return 0;
}

// 0x49F870: the number of an argument in the list
static SInt32 CInline_ArgNumber(Object* obj, CI_ArgList* list) {
    CI_ArgList* cur;
    SInt32 value;
    Object* scan;

    for (scan = CInline_ArgListFirst(list, &cur, &value); scan;
         scan = CInline_ArgListNext(list, &cur, &value)) {
        if (scan == obj) {
            return value;
        }
    }
    return 0;
}

// 0x49F8C0: an argument read becomes the constant passed for it
static ENode* CInline_SubstArg(ENode* expr) {
    ENode* arg;
    ENode* ref;
    SInt32 n;

    if (expr->type == EINDIRECT &&
        expr->data.monadic->type == EOBJREF &&
        expr->data.monadic->data.objref &&
        (n = CInline_ArgNumber(expr->data.monadic->data.objref, cinl_substargs)) &&
        (arg = CInline_NthArg(n, cinl_substvalues))) {
        ref = expr->data.monadic;
        ref->type = arg->type;
        switch (arg->type) {
            case EINTCONST:
            case EFLOATCONST:
                ref->data = arg->data;
                break;
            default:
                CError_Internal("CInline.c", 3870);
                break;
        }
        ref->rtype = expr->rtype;
        return ref;
    }
    return CInline_FoldConst(expr);
}

// 0x49F960: a recorded condition holds for these arguments
static Boolean CInline_EvalTrue(ENode* expr, ENodeList* values, CI_ArgList* args) {
    cinl_substvalues = values;
    cinl_substargs = args;
    expr = CExpr_RewriteTree(CInline_CopyExpression(expr, (CInlineCopyMode)0), CInline_SubstArg);
    return expr->type == EINTCONST &&
        TYPE_INTEGRAL(expr->rtype)->integral < 0x11 &&
        !CInt64_IsZero(&expr->data.intval);
}

// 0x49F9C0: what the analysis says the arguments of a call leave out
static SInt32 CInline_SavedSize(CMiddleLayerFuncData* data, ENodeList* values) {
    CI_PackRecord* rec;
    CI_ArgList* args;
    CI_ArgList* cur;
    ENode* arg;
    SInt32 value;
    SInt32 saved;
    Boolean constant;
    Object* obj;

    saved = 0;
    for (rec = data->records; rec; rec = rec->next) {
        args = rec->args;
        constant = 1;
        for (obj = CInline_ArgListFirst(args, &cur, &value); obj;
             obj = CInline_ArgListNext(args, &cur, &value)) {
            if (!(arg = CInline_NthArg(value, values))) {
                CError_Internal("CInline.c", 3927);
            }
            if (!CInline_IsConstant(arg)) {
                constant = 0;
                break;
            }
        }
        if (constant) {
            saved += rec->size;
            if (rec->expr && (rec->saved || rec->saved2)) {
                saved += CInline_EvalTrue(rec->expr, values, args) ? rec->saved : rec->saved2;
            }
        }
    }
    return saved;
}

// 0x49FAE0
static Boolean CInline_CheckForSize(
    Object* callee, CMiddleLayerFuncData* data, ENodeList* values, SInt32* saved, SInt32* limit
) {
    CodeGenFunction fd;

    if (!CInline_SmallForSize(data)) {
        return 0;
    }
    if (data->xE4[2]) {
        if (!data->block) {
            CError_Internal("CInline.c", 3993);
        }
        CIRStream_ReadFunc(data->block, &fd, 0);
        if (!fd.callOnModuleBind) {
            fd.func = callee;
            CInline_AnalyseForPacking(&fd, data);
        }
        data->xE4[2] = 0;
    }
    *saved -= CInline_SavedSize(data, values);
    return (UInt32)*saved <= (UInt32)*limit;
}

// 0x49FB80
static Boolean CInline_ShouldInlineForSize(
    Statement* stmt,
    ENode* expr,
    Object* func,
    SInt32 size,
    Object* callee,
    CMiddleLayerFuncData* data,
    Boolean stmtlevel
) {
    SInt32 saved;
    SInt32 limit;

    if (CInline_CalledOnce(callee)) {
        return 1;
    }
    if (CInline_CheckCost(callee, stmt, expr, size, data, stmtlevel, &saved, &limit)) {
        return 1;
    }
    if (CInline_False()) {
        return 1;
    }
    if (CInline_CheckForSize(callee, data, expr->data.funccall.args, &saved, &limit)) {
        return 1;
    }
    return 0;
}

// 0x49FC10: the call is to be inlined
static Boolean CInline_ShouldInline(
    Statement* stmt,
    ENode* expr,
    Boolean* forsize,
    Boolean stmtlevel,
    Statement* first,
    SInt32* size,
    Boolean* recompute
) {
    CMiddleLayerFuncData* data;
    Object* obj;
    SInt32 depth;
    UInt8 flag;

    *forsize = 0;
    obj = CInline_CallObject(expr);
    if (obj->type->type != TYPEFUNC) {
        return 0;
    }
    if (!(obj->qual & 0x10) && !(TYPE_FUNC(obj->type)->flags & 0x800)) {
        return 0;
    }
    if (obj->datatype != DFUNC &&
        !(obj->datatype == DVFUNC && (expr->data.funccall.funcref->flags & 8))) {
        return 0;
    }
    if (copts.alwaysinline) {
        return 1;
    }
    if (!(data = CMiddleLayer_GetFuncData(obj))) {
        return 0;
    }
    if (copts.inline_bottom_up) {
        depth = copts.inlinelevel ? copts.inlinelevel - cinl_level - 1 : 7 - cinl_level;
        if (!depth && copts.inline_bottom_up_once && (obj->qual & 0x10)) {
            return 1;
        }
        if ((UInt32)CInline_ExpandedSize(data, 0, depth) > (UInt32)cinl_budget) {
            return 0;
        }
    } else if (cinl_level > 0 && !copts.inlinelevel) {
        if ((UInt32)FUNCDATA_SIZE(data) > 40) {
            return 0;
        }
        if (cinl_level > 1 && (UInt32)FUNCDATA_SIZE(data) > 28) {
            return 0;
        }
        if (cinl_level > 2 && (UInt32)FUNCDATA_SIZE(data) > 12) {
            return 0;
        }
    }
    if (!copts.inlineforsize || !copts.optimizesize) {
        return 1;
    }
    if (!cinl_func || !CMiddleLayer_GetFuncData(cinl_func)) {
        return 0;
    }
    if (*recompute) {
        *size = CInline_StatementsSize(
            first, &flag, cinl_func && (TYPE_FUNC(cinl_func->type)->flags & 0x3000)
        );
        *recompute = 0;
    }
    *forsize = CInline_FitsForSize(*size, data);
    if (*forsize) {
        return 1;
    }
    return CInline_ShouldInlineForSize(stmt, expr, cinl_func, *size, obj, data, stmtlevel);
}

// 0x4A1DC0: a new local
static Object* CInline_NewTemp(Type* type, UInt32 qual, UInt8 sflags) {
    Object* obj = CParser_NewLocalDataObject(NULL, 1);
    obj->name = CParser_GetUniqueName();
    obj->type = type;
    obj->qual = qual;
    CInline_SetObjectSFlags(obj, sflags);
    CFunc_SetupLocalVarInfo(obj);
    return obj;
}

// 0x4A1E00: an argument passed by reference that may stand for the parameter
static ENode* CInline_RefArg(ENode* expr, SInt32* cost) {
    switch (expr->type) {
        case EOBJREF:
            if (!cinline_costing) {
                return CExpr_CopyENode(expr);
            }
            *cost += CInline_ExprSize(expr);
            return expr;
        case ETEMP:
            CError_Internal("CInline.c", 6949);
            break;
    }
    return NULL;
}

// 0x4A1E60: the object a class argument passed by reference refers to
static ENode* CInline_ClassRefArg(ENode* expr, Boolean candidate, SInt32* cost) {
    ENode* funcref;
    ENodeList* args;

    while (expr->type == ECOMMA) {
        expr = expr->data.diadic.right;
    }
    switch (expr->type) {
        case EOBJREF:
        case ETEMP:
            if (candidate) {
                return CInline_RefArg(expr, cost);
            }
            break;
        case EFUNCCALL:
            if (expr->rtype->type != TYPEPOINTER || TPTR_TARGET(expr->rtype)->type != TYPECLASS) {
                break;
            }
            funcref = expr->data.funccall.funcref;
            if (funcref->type == EOBJREF &&
                CClass_IsConstructor(funcref->data.objref) &&
                expr->data.funccall.args) {
                return CInline_RefArg(expr->data.funccall.args->node, cost);
            }
            if (TPTR_TARGET(expr->rtype) != expr->data.funccall.functype->functype ||
                CMach_GetFunctionResultClass(expr->data.funccall.functype) != 1 ||
                !(args = expr->data.funccall.args)) {
                break;
            }
            switch (CABI_GetStructResultArgumentIndex(expr->data.funccall.functype)) {
                case 0:
                    break;
                case 1:
                    if ((args = args->next)) {
                        break;
                    }
                    CError_Internal("CInline.c", 6994);
                default:
                    CError_Internal("CInline.c", 6995);
                    break;
            }
            return CInline_RefArg(args->node, cost);
    }
    return NULL;
}

// 0x4A1F80: the arguments assigned to (or substituted for) the parameters
static ENode* CInline_SetupArgs(
    Object* func,
    Statement* stmts,
    ObjectList* arguments,
    ObjectList* locals,
    ENodeList* args,
    SInt32* cost,
    SInt32* replcost,
    SInt32* origcost
) {
    ENode* result;
    ENode* expr;
    ENode* repl;
    Object* obj;
    Type* argtype;
    Type* objtype;
    SInt32 total;
    SInt32 typecost;
    SInt32 extra;
    SInt32 rcost;
    SInt32 ocost;
    UInt32 i;
    Boolean isoldstyle;
    Boolean anyrepl;

    isoldstyle = TYPE_FUNC(func->type)->args == &oldstyle;
    CInline_FindPackLocals(stmts, arguments);
    total = 0;
    i = 0;
    result = NULL;
    anyrepl = 0;
    for (;; args = args->next, i++) {
        if (!args) {
            if (i < cinline_npacklocals) {
                CError_Internal("CInline.c", 7042);
            }
            break;
        }
        expr = args->node;
        typecost = 0;
        if (isoldstyle) {
            objtype = cinline_packlocals[i].object->type;
            argtype = expr->rtype;
            if (argtype->size != objtype->size) {
                if (!cinline_costing) {
                    expr = makemonadicnode(expr, ETYPCON);
                    expr->rtype = cinline_packlocals[i].object->type;
                } else if (cinline_typecost) {
                    typecost = cinline_typecost(argtype, objtype);
                } else {
                    typecost = 1;
                }
            }
        }
        if (i >= cinline_npacklocals || !cinline_packlocals[i].used) {
            if (!CInline_IsTrivialExpression(expr)) {
                if (!cinline_costing) {
                    result = result ? makecommaexpression(expr, result) : expr;
                } else {
                    total += CInline_ExprSize(expr) + typecost;
                }
            }
            continue;
        }
        if (!cinline_packlocals[i].escapes && expr->type != ESTRINGCONST) {
            if (cinline_packlocals[i].candidate && CInline_IsTrivialExpression(expr)) {
                cinline_packlocals[i].replacement = expr;
                cinline_packlocals[i].cost = typecost;
                anyrepl = 1;
                continue;
            }
            extra = 0;
            obj = cinline_packlocals[i].object;
            if (obj->type->type == TYPEPOINTER &&
                (TYPE_POINTER(obj->type)->qual & 0x20) &&
                (repl = CInline_ClassRefArg(expr, cinline_packlocals[i].candidate, &extra))) {
                cinline_packlocals[i].replacement = repl;
                cinline_packlocals[i].cost = typecost + extra;
                anyrepl = 1;
                if (!CInline_IsTrivialExpression(expr)) {
                    if (!cinline_costing) {
                        result = result ? makecommaexpression(expr, result) : expr;
                    } else {
                        total += CInline_ExprSize(expr) + typecost;
                    }
                }
                continue;
            }
        }
        if (!cinline_costing) {
            expr = makediadicnode(create_objectnode(cinline_packlocals[i].object), expr, EASS);
            result = result ? makecommaexpression(expr, result) : expr;
            cinline_packlocals[i].object->name = CParser_GetUniqueName();
            CFunc_AppendLocal(cinline_packlocals[i].object);
        } else {
            total += CInline_ExprSize(expr) + 1 + typecost;
            if (!cinline_freeobject || !cinline_freeobject(cinline_packlocals[i].object)) {
                total++;
            }
        }
    }
    if (!cinline_costing) {
        for (; locals; locals = locals->next) {
            locals->object->name = CParser_GetUniqueName();
            CFunc_AppendLocal(locals->object);
        }
    }
    ocost = 0;
    rcost = 0;
    if (anyrepl) {
        CInline_ScanStatements(stmts, 1, &rcost, &ocost);
    }
    if (cinline_costing) {
        *cost += total;
        *replcost += rcost;
        *origcost += ocost;
    }
    return result;
}

static void CInline_ReturnCheckCB(ENode* expr) {
    switch (expr->type) {
        case EINDIRECT:
        case EFUNCCALL:
        case EFUNCCALLP:
            cinl_sideeffect = 1;
    }
}

// 0x4A2390: a returned value read from memory or made by a call is loaded only once
static ENode* CInline_ReturnCheck(ENode* expr, SInt32* cost) {
    ENode* copy;

    if (expr->type == EFORCELOAD) {
        if (!cinline_costing) {
            return expr;
        }
        *cost += CInline_ExprSize(expr);
        return NULL;
    }
    cinl_sideeffect = 0;
    CExpr_SearchExprTree(expr, CInline_ReturnCheckCB);
    if (!cinl_sideeffect) {
        if (!cinline_costing) {
            return expr;
        }
        *cost += CInline_ExprSize(expr);
        return NULL;
    }
    if (!cinline_costing) {
        copy = CExpr_CopyENode(expr);
        copy->type = EFORCELOAD;
        copy->data.monadic = expr;
        return copy;
    }
    *cost += CInline_ExprSize(expr);
    return NULL;
}

// 0x4A2430: the struct result argument
static ENode* CInline_StructResult(Object* func, ObjectList* arguments, SInt32* cost) {
    CI_PackLocal* local;

    local = &cinline_packlocals[CABI_GetStructResultArgumentIndex(TYPE_FUNC(func->type))];
    if (local->replacement) {
        if (!cinline_costing) {
            return CInline_CopyExpression(local->replacement, (CInlineCopyMode)0);
        }
        *cost += CInline_ExprSize(local->replacement) + local->cost;
        return NULL;
    }
    if (!cinline_costing) {
        return checkreference(create_objectnode(local->object)); // CABI.c 0x48CAE0
    }
    if (!cinline_freeobject || !cinline_freeobject(local->object)) {
        *cost += 1;
    }
    return NULL;
}

// 0x4A24E0: a call inlined into the expression (a function made of expressions), or deferred
static ENode* CInline_InlineCall(
    ENode* expr, Statement* stmt, Boolean* ok, SInt32* cost, SInt32* origcost
) {
    CMiddleLayerFuncData* data;
    CodeGenFunction fd;
    Statement* scan;
    Object* obj;
    Object* temp;
    Type* rtype;
    ENode* result;
    ENode* e;
    SInt32 ocost;
    SInt32 rcost;
    SInt32 ccost;
    Boolean structresult;

    *ok = 0;
    if (cinline_costing) {
        *origcost = 0;
        *cost = *origcost;
    }
    obj = CInline_CallObject(expr);
    if (!(data = CMiddleLayer_GetFuncData(obj))) {
        return expr;
    }
    if (FUNCDATA_CLASS(data) < 6) {
        if (FUNCDATA_CLASS(data) != 3) {
            return expr;
        }
        if (!cinl_candefer) {
            if (!cinline_costing) {
                cinl_needserialize = 1;
            }
            return expr;
        }
        if (!cinline_costing) {
            if (cinl_ndeferred < 64) {
                cinl_deferred[cinl_ndeferred++] = expr;
            }
            return expr;
        }
        obj = CInline_CallObject(expr);
        if (!CMiddleLayer_GetFuncData(obj)) {
            return expr;
        }
        if (obj->type->type != TYPEFUNC) {
            CError_Internal("CInline.c", 7485);
        }
        temp = NULL;
        rtype = TYPE_FUNC(obj->type)->functype;
        if (rtype->type != TYPEVOID) {
            if (CMach_GetFunctionResultClass(TYPE_FUNC(obj->type)) == 1) {
                temp = CInline_NewTemp(CDecl_NewPointerType(rtype), 0, 0);
            } else {
                temp = CInline_NewTemp(rtype, 0, 0);
            }
        }
        CInline_InlineBody(obj, stmt, expr, newlabel(), temp, 1, cost, origcost);
        *origcost += CInline_ExprSize(expr);
        if (temp && (!cinline_freeobject || !cinline_freeobject(temp))) {
            *cost += 1;
        }
        *ok = 1;
        return expr;
    }

    structresult = CMach_GetFunctionResultClass(TYPE_FUNC(obj->type)) == 1;
    data = CMiddleLayer_GetFuncData(obj);
    if (!data || !data->block) {
        CError_Internal("CInline.c", 7521);
    }
    CIRStream_ReadFunc(data->block, &fd, 0);
    ocost = 0;
    rcost = 0;
    ccost = 0;
    result = CInline_SetupArgs(
        obj, fd.stmts, fd.arguments, fd.locals, expr->data.funccall.args, &ccost, &rcost, &ocost
    );
    for (scan = fd.stmts; scan; scan = scan->next) {
        switch (scan->type) {
            case ST_NOP:
                break;
            case ST_EXPRESSION:
                e = scan->expr;
                if (e->type == ESCOPEBEGIN || e->type == ESCOPEEND || e->type == EINFO) {
                    break;
                }
                if (!cinline_costing) {
                    result = result ? makecommaexpression(result, e) : e;
                } else {
                    ccost += CInline_ExprSize(e);
                }
                break;
            case ST_RETURN:
                if (!(e = scan->expr)) {
                    break;
                }
                if (structresult) {
                    if (!cinline_costing) {
                        if (result) {
                            e = makecommaexpression(result, e);
                        }
                        result =
                            makecommaexpression(e, CInline_StructResult(obj, fd.arguments, &ccost));
                    } else {
                        ccost += CInline_ExprSize(e);
                        CInline_StructResult(obj, fd.arguments, &ccost);
                    }
                } else if (!cinline_costing) {
                    result = result ? makecommaexpression(result, CInline_ReturnCheck(e, &ccost))
                                    : CInline_ReturnCheck(e, &ccost);
                } else {
                    CInline_ReturnCheck(e, &ccost);
                }
                break;
            default:
                CError_Internal("CInline.c", 7605);
                break;
        }
    }
    if (!cinline_costing) {
        if (!result) {
            result = nullnode();
        }
        if (expr->rtype->type != TYPEVOID) {
            result->rtype = expr->rtype;
        }
    } else {
        *cost = ccost + rcost;
        *origcost = CInline_ExprSize(expr) + ocost;
    }
    cinl_needfold = 1;
    *ok = 1;
    if (cinline_costing) {
        return result;
    }
    return CInline_FoldTree(result);
}

// 0x4A2960: the function's size once optimized (inlining for size)
static SInt32 CInline_OptimizedSize(Statement* stmts) {
    CompilerLinkerOptions saved;
    ObjectList* savearguments;
    ObjectList* savelocals;
    CLabel* savelabels;
    UInt8 flag;

    saved = copts;
    copts.optimization_level = 2;
    b137_func_0046B080(cparamblkptr);
    copts.opt_generateconditionalassignments = 0;
    copts.opt_alwaysdumpopts = saved.opt_alwaysdumpopts;
    copts.opt_dumptypes = saved.opt_dumptypes;
    savearguments = arguments;
    arguments = cinl_funcstate.arguments;
    savelocals = locals;
    locals = cinl_funcstate.locals;
    savelabels = Labels;
    stmts = IRO_Optimizer(cinl_func, stmts);
    cinl_funcstate.arguments = arguments;
    arguments = savearguments;
    cinl_funcstate.locals = locals;
    locals = savelocals;
    Labels = savelabels;
    copts = saved;
    return CInline_StatementsSize(
        stmts, &flag, cinl_func && (TYPE_FUNC(cinl_func->type)->flags & 0x3000)
    );
}

// 0x4A2B00: the calls in an expression expanded
static void CInline_ExpandExpr(
    ENode* expr, ENode** ref, Statement* first, Statement* stmt, SInt32* size, Boolean* recompute
) {
    ENode* saved;
    ENodeList* list;
    void* asmlist;
    Object* obj;
    Boolean candefer;
    Boolean savefold;
    Boolean savedefer;
    Boolean saveserialize;
    SInt16 savendeferred;
    Boolean forsize;
    Boolean ok;
    CMiddleLayerFuncData* data;

    switch (expr->type) {
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EINDIRECT:
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case ETYPCON:
        case EBITFIELD:
            CInline_ExpandExpr(
                expr->data.monadic, &expr->data.monadic, first, stmt, size, recompute
            );
            break;
        case EFORCELOAD:
            CInline_ExpandExpr(
                expr->data.monadic, &expr->data.monadic, first, stmt, size, recompute
            );
            if (expr->data.monadic->type == EFORCELOAD) {
                expr->data.monadic = expr->data.monadic->data.monadic;
                *recompute = 1;
            }
            break;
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
        case EMIN:
        case EMAX:
        case EPMODULO:
        case EROTL:
        case EROTR:
        case EMFPOINTER:
            CInline_ExpandExpr(
                expr->data.diadic.left, &expr->data.diadic.left, first, stmt, size, recompute
            );
            CInline_ExpandExpr(
                expr->data.diadic.right, &expr->data.diadic.right, first, stmt, size, recompute
            );
            break;
        case ELAND:
        case ELOR:
        case ECOMMA:
        case ENULLCHECK:
            CInline_ExpandExpr(
                expr->data.diadic.left, &expr->data.diadic.left, first, stmt, size, recompute
            );
            candefer = cinl_candefer;
            cinl_candefer = 0;
            CInline_ExpandExpr(
                expr->data.diadic.right, &expr->data.diadic.right, first, stmt, size, recompute
            );
            cinl_candefer = candefer;
            break;
        case ECOND:
            CInline_ExpandExpr(
                expr->data.cond.cond, &expr->data.cond.cond, first, stmt, size, recompute
            );
            candefer = cinl_candefer;
            cinl_candefer = 0;
            CInline_ExpandExpr(
                expr->data.cond.expr1, &expr->data.cond.expr1, first, stmt, size, recompute
            );
            CInline_ExpandExpr(
                expr->data.cond.expr2, &expr->data.cond.expr2, first, stmt, size, recompute
            );
            cinl_candefer = candefer;
            break;
        case EOBJACCESS:
            if (expr->data.objaccess.nonstatic && expr->data.objaccess.expr) {
                CInline_ExpandExpr(expr->data.objaccess.expr, ref, first, stmt, size, recompute);
            } else {
                *ref = nullnode();
                *recompute = 1;
            }
            break;
        case EGCCASM:
            for (asmlist = ENODE_SLOT(expr, 1, void*); asmlist; asmlist = SLOT(asmlist, 0, void*)) {
                CInline_ExpandExpr(
                    SLOT(asmlist, 2, ENode*),
                    &SLOT(asmlist, 2, ENode*),
                    first,
                    stmt,
                    size,
                    recompute
                );
            }
            for (asmlist = ENODE_SLOT(expr, 2, void*); asmlist; asmlist = SLOT(asmlist, 0, void*)) {
                CInline_ExpandExpr(
                    SLOT(asmlist, 2, ENode*),
                    &SLOT(asmlist, 2, ENode*),
                    first,
                    stmt,
                    size,
                    recompute
                );
            }
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            CInline_ExpandExpr(
                expr->data.funccall.funcref,
                &expr->data.funccall.funcref,
                first,
                stmt,
                size,
                recompute
            );
            for (list = expr->data.funccall.args; list; list = list->next) {
                CInline_ExpandExpr(list->node, &list->node, first, stmt, size, recompute);
            }
            if (expr->data.funccall.funcref->type != EOBJREF ||
                !CInline_ShouldInline(stmt, expr, &forsize, 0, first, size, recompute)) {
                break;
            }
            ok = 0;
            obj = CInline_CallObject(expr);
            saved = NULL;
            if (forsize) {
                saved = CInline_CopyExpression(expr, (CInlineCopyMode)0);
                savefold = cinl_needfold;
                savedefer = cinl_candefer;
                saveserialize = cinl_needserialize;
                savendeferred = cinl_ndeferred;
            }
            *ref = CInline_InlineCall(expr, stmt, &ok, NULL, NULL);
            if (forsize && ok) {
                if (!cinl_func) {
                    CError_Internal("CInline.c", 7915);
                }
                if (!(data = CMiddleLayer_GetFuncData(cinl_func))) {
                    CError_Internal("CInline.c", 7917);
                }
                if ((UInt32)CInline_OptimizedSize(first) >= (UInt32)FUNCDATA_SIZE(data)) {
                    cinl_needfold = savefold;
                    cinl_candefer = savedefer;
                    cinl_needserialize = saveserialize;
                    cinl_ndeferred = savendeferred;
                    *ref = saved;
                    ok = 0;
                }
            }
            if (ok) {
                if (cinl_func) {
                    CInline_DropCallEdge(cinl_func, obj);
                }
                *recompute = 1;
            }
            break;
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case EPRECOMP:
        case ELABEL:
        case ESCOPEBEGIN:
        case ESCOPEEND:
        case EINFO:
        case E80:
        case EINSTRUCTION:
            break;
        default:
            CError_Internal("CInline.c", 8012);
            break;
    }
}

static Statement* CInline_CopyStatement(Statement* stmt) {
    Statement* copy = lalloc(sizeof(Statement));
    *copy = *stmt;
    return copy;
}

// 0x4A2F80: the function's body read back and put after the statement (which becomes the
// arguments' assignments); its returns go to the label, assigning the result
static Statement* CInline_InlineBody(
    Object* func,
    Statement* stmt,
    ENode* call,
    CLabel* label,
    Object* result,
    Boolean keepstmt,
    SInt32* cost,
    SInt32* origcost
) {
    CMiddleLayerFuncData* data;
    CodeGenFunction fd;
    Statement orig;
    Statement* scan;
    Statement* next;
    ExceptionAction* dobjstack;
    ExceptionAction* act;
    ENode* args;
    SInt32 stmtcost;
    SInt32 ccost;
    SInt32 rcost;
    SInt32 ocost;
    UInt8 type;
    UInt8 flag;
    Boolean structresult;

    orig = *stmt;
    structresult = CMach_GetFunctionResultClass(TYPE_FUNC(func->type)) == 1;
    data = CMiddleLayer_GetFuncData(func);
    if (!data || !data->block) {
        CError_Internal("CInline.c", 8049);
    }
    CIRStream_ReadFunc(data->block, &fd, 0);
    ocost = 0;
    rcost = ocost;
    ccost = rcost;
    stmtcost = CInline_StmtSize(stmt, &flag, 0);
    args = CInline_SetupArgs(
        func, fd.stmts, fd.arguments, fd.locals, call->data.funccall.args, &ccost, &rcost, &ocost
    );
    if (!cinline_costing) {
        if (args) {
            stmt->type = ST_EXPRESSION;
            stmt->expr = CInline_FoldTree(args);
        } else {
            stmt->type = ST_NOP;
        }
    }
    next = fd.stmts;
    while (next) {
        type = orig.type;
        dobjstack = orig.dobjstack;
        if (!cinline_costing) {
            stmt->next = next;
            stmt = stmt->next;
            next = next->next;
            stmt->next = orig.next;
            if (!copts.debuginline) {
#if MWCCPSP_NATIVE // b137 copies the file offset's 0xC bytes at +0x16
                stmt->sourcefilepath = (&orig)->sourcefilepath;
                stmt->sourceline = (&orig)->sourceline;
                stmt->sourceoffset = (&orig)->sourceoffset;
#else
                memcpy((char*)stmt + 0x16, (char*)&orig + 0x16, 0xC);
#endif
            }
            if (dobjstack) {
                if (!stmt->dobjstack) {
                    stmt->dobjstack = dobjstack;
                } else {
                    for (act = stmt->dobjstack; act != dobjstack; act = act->prev) {
                        if (!act->prev) {
                            act->prev = dobjstack;
                            break;
                        }
                    }
                }
            }
        } else {
            stmt = next;
            next = next->next;
        }
        if (stmt->type != ST_RETURN) {
            if (cinline_costing) {
                ccost += CInline_StmtSize(stmt, &flag, 0);
            }
            continue;
        }
        if (stmt->expr) {
            if (structresult) {
                if (!cinline_costing) {
                    stmt->expr = makecommaexpression(
                        stmt->expr, CInline_StructResult(func, fd.arguments, NULL)
                    );
                } else {
                    ccost += CInline_StmtSize(stmt, &flag, 0) + 1;
                    CInline_StructResult(func, fd.arguments, &ccost);
                }
            }
            if (result) {
                if (!cinline_costing) {
                    stmt->type = ST_EXPRESSION;
                    stmt->expr = makediadicnode(create_objectnode(result), stmt->expr, EASS);
                } else {
                    ccost += CInline_StmtSize(stmt, &flag, 0) + 1;
                    if (!cinline_freeobject || !cinline_freeobject(result)) {
                        ccost += 1;
                    }
                }
            } else if (!cinline_costing) {
                stmt->type = type;
                if (stmt->type == ST_EXPRESSION && !CInline_ExpressionHasSideEffect(stmt->expr)) {
                    stmt->type = ST_NOP;
                }
            }
            if (label) {
                if (!cinline_costing) {
                    stmt->next = CInline_CopyStatement(&orig);
                    stmt = stmt->next;
                    stmt->type = ST_GOTO;
                    stmt->label = label;
                } else {
                    ccost += 1;
                }
            }
        } else if (!cinline_costing) {
            if (label) {
                stmt->type = ST_GOTO;
                stmt->label = label;
            } else if (type == ST_RETURN) {
                stmt->expr = NULL;
            } else {
                stmt->type = ST_NOP;
            }
        }
    }
    if (cinline_costing) {
        *cost += ccost + rcost;
        *origcost += ocost + stmtcost;
    }
    if (label && !cinline_costing) {
        stmt->next = CInline_CopyStatement(&orig);
        stmt = stmt->next;
        stmt->type = ST_LABEL;
        stmt->label = label;
        label->stmt = stmt;
    }
    if (keepstmt) {
        if (!cinline_costing) {
            stmt->next = CInline_CopyStatement(&orig);
            stmt = stmt->next;
        } else {
            *origcost -= stmtcost;
        }
    }
    return stmt;
}

// 0x4A34A0: a statement that is a call to a function of statements
static Statement* CInline_InlineStatementCall(
    Statement* stmt, Boolean* ok, SInt32* cost, SInt32* origcost
) {
    CMiddleLayerFuncData* data;
    Object* obj;

    *ok = 0;
    if (cinline_costing) {
        *origcost = 0;
        *cost = *origcost;
    }
    obj = CInline_CallObject(stmt->expr);
    if (!(data = CMiddleLayer_GetFuncData(obj)) ||
        FUNCDATA_CLASS(data) < 3 ||
        stmt->type != ST_EXPRESSION) {
        return stmt;
    }
    *ok = 1;
    return CInline_InlineBody(obj, stmt, stmt->expr, newlabel(), NULL, 0, cost, origcost);
}

// 0x4A3530: the calls deferred: each body put before the statement, the call replaced by the
// result
static Statement* CInline_ExpandDeferred(Statement* stmt) {
    ENode* call;
    ENode* repl;
    Object* obj;
    Object* temp;
    Type* rtype;
    SInt16 i;

    for (i = 0; i < cinl_ndeferred; i++) {
        call = cinl_deferred[i];
        obj = CInline_CallObject(call);
        if (!CMiddleLayer_GetFuncData(obj)) {
            continue;
        }
        if (obj->type->type != TYPEFUNC) {
            CError_Internal("CInline.c", 8498);
        }
        temp = NULL;
        rtype = TYPE_FUNC(obj->type)->functype;
        if (rtype->type != TYPEVOID) {
            if (CMach_GetFunctionResultClass(TYPE_FUNC(obj->type)) == 1) {
                temp = CInline_NewTemp(CDecl_NewPointerType(rtype), 0, 0);
            } else {
                temp = CInline_NewTemp(rtype, 0, 0);
            }
        }
        stmt = CInline_InlineBody(obj, stmt, call, newlabel(), temp, 1, NULL, NULL);
        if (cinl_func) {
            CInline_DropCallEdge(cinl_func, obj);
        }
        repl = temp ? create_objectnode(temp) : nullnode();
        *call = *repl;
    }
    return stmt;
}

// 0x4A3690
static Statement* CInline_ExpandStatement(
    Statement* stmt, Statement* first, SInt32* size, Boolean* recompute
) {
    Statement* copy;
    Boolean changed;

    do {
        changed = 0;
        if (stmt->type == ST_EXPRESSION &&
            stmt->expr->type == EINDIRECT &&
            !CParser_IsVolatile(stmt->expr->rtype, ENode_GetQuals(stmt->expr))) {
            stmt->expr = stmt->expr->data.monadic;
            changed = 1;
            *recompute = changed;
            if (stmt->expr->type == EOBJREF || stmt->expr->type == EBITFIELD) {
                stmt->expr = nullnode();
            }
        }
        if (stmt->expr->type == ECOMMA) {
            copy = lalloc(sizeof(Statement));
            *copy = *stmt;
            stmt->next = copy;
            stmt->type = ST_EXPRESSION;
            stmt->expr = stmt->expr->data.diadic.left;
            copy->expr = copy->expr->data.diadic.right;
            changed = 1;
            *recompute = changed;
        }
    } while (changed);
    cinl_needfold = 0;
    cinl_candefer = 1;
    cinl_needserialize = 0;
    cinl_ndeferred = 0;
    CInline_ExpandExpr(stmt->expr, &stmt->expr, first, stmt, size, recompute);
    if (cinl_needserialize) {
        cinl_candefer = 1;
        cinl_needserialize = 0;
        cinl_ndeferred = 0;
        CInline_SerializeStatement(stmt);
        *recompute = 1;
        CInline_ExpandExpr(stmt->expr, &stmt->expr, first, stmt, size, recompute);
        if (cinl_needserialize) {
            CError_Internal("CInline.c", 8638);
        }
    }
    if (cinl_needfold) {
        stmt->expr = CInline_FoldTree(stmt->expr);
        cinl_anyexpanded = 1;
        *recompute = cinl_anyexpanded;
    }
    if (cinl_ndeferred) {
        stmt = CInline_ExpandDeferred(stmt);
        cinl_anyexpanded = 1;
        *recompute = cinl_anyexpanded;
    }
    return stmt;
}

// 0x4A3860: the calls in a function's statements expanded, a level at a time
static Statement* CInline_ExpandStatements(Object* func, Statement* stmts) {
    CMiddleLayerFuncData* data;
    Statement* scan;
    SInt32 size;
    Boolean recompute;
    Boolean bottomup;

    recompute = 1;
    if (func && (data = CMiddleLayer_GetFuncData(func))) {
        size = FUNCDATA_SIZE(data);
        recompute = 0;
    }
    cinl_expanded = 0;
    if (copts.dontinline || copts.inlinelevel < 0) {
        return stmts;
    }
    if (copts.inline_bottom_up) {
        cinl_budget = copts.inlinemaxsize;
        while (cinl_budget > 1 && CInline_FuncExpandedSize(stmts) > copts.inlinemaxtotalsize) {
            cinl_budget >>= 1;
        }
    }
    cinl_level = 0;
    while (1) {
        cinl_anyexpanded = 0;
        for (scan = stmts; scan; scan = scan->next) {
            switch (scan->type) {
                case ST_NOP:
                case ST_LABEL:
                case ST_GOTO:
                case ST_BEGINCATCH:
                case ST_ENDCATCH:
                case ST_ENDCATCHDTOR:
                case ST_ASM:
                    break;
                case ST_RETURN:
                    if (!scan->expr) {
                        break;
                    }
                case ST_EXPRESSION:
                case ST_SWITCH:
                case ST_IFGOTO:
                case ST_IFNGOTO:
                    scan = CInline_ExpandStatement(scan, stmts, &size, &recompute);
                    break;
                default:
                    CError_Internal("CInline.c", 8726);
                    break;
            }
        }
        bottomup = copts.inline_bottom_up;
        if (!bottomup && !cinl_anyexpanded) {
            break;
        }
        cinl_expanded = 1;
        if (!copts.alwaysinline || bottomup) {
            if (copts.inlinelevel == 0) {
                if (bottomup) {
                    if (cinl_level + 1 >= 8) {
                        break;
                    }
                } else if (cinl_level >= 3) {
                    break;
                }
            } else if (cinl_level + 1 >= copts.inlinelevel) {
                break;
            }
        }
        if (CWDisplayLines(cparamblkptr->context, lexer_getlines())) {
            CError_UserBreak();
        }
        cinl_level++;
    }
    return stmts;
}

// 0x4A39F0
void CInline_ExpandFunc(CodeGenFunction* fd) {
    Object* func = fd->func;

    if (func && func->type->type == TYPEFUNC && (TYPE_FUNC(func->type)->flags & 0x80000)) {
        return;
    }
    cinl_func = func;
    cinl_recursive = 0;
    arguments = fd->arguments;
    locals = fd->locals;
    cinl_funcstate = *fd;
    fd->stmts = CInline_ExpandStatements(fd->func, fd->stmts);
    fd->arguments = arguments;
    fd->locals = locals;
}

// 0x4A3AA0: whole-program mode: a function expanded after the functions it calls
static void CInline_ExpandNode(CCallGraphNode* node) {
    CCallGraphEdge* edge;
    CMiddleLayerFuncData* data;
    CodeGenFunction fd;
    SInt32 oldsize;
    UInt32 size;
    Boolean any;

    if (node->visited) {
        return;
    }
    node->visited = 1;
    if (node->kind != CGK_Function || !node->callees) {
        return;
    }
    any = 0;
    for (edge = node->callees; edge; edge = edge->next) {
        if (edge->node->kind == CGK_Function) {
            CInline_ExpandNode(edge->node);
            if (CInline_IsInlineFunc(edge->node->object)) {
                any = 1;
            }
        }
    }
    if (!any) {
        return;
    }
    fd = CCallGraph_ReadFunc(node);
    CInline_ExpandFunc(&fd);
    if (!cinl_expanded) {
        return;
    }
    COpt_SimpleOptimizer(fd.func, fd.stmts);
    if (!fd.func) {
        CCallGraph_WriteFunc(node, &fd);
    } else {
        data = CMiddleLayer_GetFuncData(fd.func);
        oldsize = FUNCDATA_SIZE(data);
        CInline_AnalyseForPacking(&fd, data);
        size = FUNCDATA_SIZE(data);
        if (!copts.alwaysinline &&
            ((size > 2000 && size > (UInt32)oldsize * 4) ||
             (size > 10000 && size > (UInt32)oldsize + ((UInt32)oldsize >> 2)))) {
            FUNCDATA_SIZE(data) = oldsize;
        } else {
            CCallGraph_WriteFunc(node, &fd);
        }
    }
    CParser_FreeLocalHeap();
}

// 0x4A3BD0: whole-program mode: every function's calls expanded
void CInline_ExpandProgram(void) {
    CCallGraphNode* node;
    SInt32 ticks;

    if (copts.dontinline) {
        return;
    }
    cinl_ipa = 1;
    ticks = COS_GetTicks();
    CCallGraph_ClearVisited();
    copts.inline_bottom_up = 0;
    copts.inlinelevel = 0;
    for (node = ccallgraph.first; node; node = node->next) {
        if (ticks + 60 < COS_GetTicks()) {
            ticks = COS_GetTicks();
            if (CWUserBreak(cparamblkptr->context)) {
                CError_UserBreak();
            }
        }
        CInline_ExpandNode(node);
    }
    CCallGraph_Build();
    CCallGraph_Prune();
    cinl_ipa = 0;
}

extern void func_00504E90(ENode* expr); // CInit.c: a string literal as a named object

// 0x4A1B10
static void CInline_NameStringCB(ENode* expr) {
    if (expr->type == ESTRINGCONST && expr->data.string.inlineid) {
        func_00504E90(expr);
    }
}

// 0x4A1B30: the string literals that are to be objects of their own named
void CInline_NameStrings(Statement* stmts) {
    CExpr_SearchStatementExprs(stmts, CInline_NameStringCB);
}

// 0x4A19F0: a packed function read back to be generated
void CInline_UnpackFuncData(
    Object* func, CMiddleLayerFuncData* data, Statement* first, int global
) {
    CodeGenFunction fd;

    if (!data->block) {
        CError_Internal("CInline.c", 6197);
    }
    CIRStream_ReadFunc(data->block, &fd, global);
    *first = *fd.stmts;
    arguments = fd.arguments;
    locals = fd.locals;
    b137_data_0063BA7C = fd.info;
    b137_data_0063CD18 = fd.prologue_info;
    b137_data_0063A7B8 = fd.epilogue_info;
    b137_data_0063CCD0 = fd.epilogue_info;
}

// 0x4A3C90 (CFunc.c): the function was declared with an old-style parameter list
UInt8 CInline_IsOldStyle(Object* func) {
    return func && func->type->type == TYPEFUNC && TYPE_FUNC(func->type)->args == &oldstyle;
}

// 0x449860 (CParser.c): the generated function's positions (none given: the function's, its prologue's and
// its epilogue's as the parser left them), flattened; an unset function position is the prologue's
void CParser_SetFuncPositions(
    FileOffsetInfo* info, FileOffsetInfo* prologue, FileOffsetInfo* epilogue
) {
    if (!info) {
        info = &b137_data_0063BA7C;
    }
    b137_data_0063D3DE.info = *info;
    CPrep_FlattenSourcePos((TStreamPos*)&b137_data_0063D3DE.info);
    if (!prologue) {
        prologue = &b137_data_0063CD18;
    }
    b137_data_0063D3DE.prologue_info = *prologue;
    CPrep_FlattenSourcePos((TStreamPos*)&b137_data_0063D3DE.prologue_info);
    if (!epilogue) {
        epilogue = &b137_data_0063A7B8;
    }
    b137_data_0063D3DE.epilogue_info = *epilogue;
    CPrep_FlattenSourcePos((TStreamPos*)&b137_data_0063D3DE.epilogue_info);
    if (!CParser_IsPosSet((TStreamPos*)&b137_data_0063D3DE.info)) {
        b137_data_0063D3DE.info = b137_data_0063D3DE.prologue_info;
    }
}

// 0x4A98A0 (CFunc.c, b137's in place of 3.0.1's CInline_GenFunc): the parsed function handed
// to the middle layer. The native keeps 3.0.1's callers, which pack a covariant function's data
// themselves (b137 packs it here, CInline_PackFuncData, and defines the covariant functions
// after, 0x498CB0).
void CInline_GenFunc(Statement* stmt, Object* func, UInt8 oldStyleParameters) {
    memclrw(&b137_data_0063D3DE, sizeof(CodeGenFunction));
    b137_data_0063D3DE.func = func;
    b137_data_0063D3DE.arguments = arguments;
    b137_data_0063D3DE.locals = locals;
    b137_data_0063D3DE.stmts = stmt;
    b137_data_0063D3DE.oldStyleParameters = CInline_IsOldStyle(func);
    b137_data_0063D3DE.callOnModuleBind = 0;
    CParser_SetFuncPositions(NULL, NULL, NULL);
    CMiddleLayer_GenFunc(&b137_data_0063D3DE);
}
