#include "compiler/mwcc_core.h"
#include "compiler/CABI.h"
#include "compiler/CClass.h"
#include "compiler/CDecl.h"
#include "compiler/CError.h"
#include "compiler/CExpr.h"
#include "compiler/CFunc.h"
#include "compiler/CInit.h"
#include "compiler/CInline.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CMangler.h"
#include "compiler/CObjC.h"
#include "compiler/CObjCModern.h"
#include "compiler/CodeGen.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CScope.h"
#include "compiler/CSOM.h"
#include "compiler/CTemplateFunc.h"
#include "compiler/CTemplateTools.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/templates.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include <stdarg.h>
#include <string.h>

ENode* assign_node;
Boolean temp_reference_init;
static SInt32 assign_value;
#if MWCC_OLD_LATE
ENode* firstarrayexpr; // not in b52's .bss (0x18 bytes: assign_value follows user_std_match)
#else
static ENode* firstarrayexpr;
#endif
static ComparisonValues user_std_match;
static Boolean cexpr_hascall;
#if !MWCCPSP
#if MWCC_OLD_LATE
// b52's .bss has none of these (its CExpr_SearchExprTree is a plain callback
// walker); globals keep the unit's other statics at b52's offsets
Boolean cexpr_esearch_bool[MAXEXPR];
Boolean cexpr_rsearch_bool[MAXEXPR];
CExprSearchCB cexpr_esearch_callback;
CExprReplaceCB cexpr_rsearch_callback;
#else
static Boolean cexpr_esearch_bool[MAXEXPR];
#endif
#endif
#if !MWCC_OLD_LATE
static Boolean cexpr_rsearch_bool[MAXEXPR];
#endif
#if !MWCCPSP
#if !MWCC_OLD_LATE
static CExprSearchCB cexpr_esearch_callback;
#endif
#endif
#if !MWCC_OLD_LATE
static CExprReplaceCB cexpr_rsearch_callback;
#endif
static Type* cexpr_left_conversion_type;
static Type* cexpr_right_conversion_type;

static FuncArg mon_arg = {NULL, NULL, NULL, NULL, 0, 0, FALSE};
static FuncArg diadic_arg2 = {NULL, NULL, NULL, NULL, 0, 0, FALSE};
static FuncArg diadic_arg1 = {&diadic_arg2, NULL, NULL, NULL, 0, 0, FALSE};

#if MWCCPSP
// 0x52ABF0: searches the expressions of a statement list
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -280 // b137 asserts
#endif
void CExpr_SearchStatementExprs(Statement* stmt, CExprSearchCB callback) {
    while (stmt) {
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
                CExpr_SearchExprTree(stmt->expr, callback);
                break;
            case ST_NOP:
            case ST_LABEL:
            case ST_GOTO:
            case ST_ASM:
                break;
            default:
                CError_FATAL(868);
        }
        stmt = stmt->next;
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

// 3.0.1: the callback sees every node; callers check the node type
// themselves. Template-dependent nodes keep their operands at fixed offsets
// in the operand area (see CExpr_NewTemplDepENode's callers).
#define TDE_OPERAND(expr, type, i) (((type*)&(expr)->data)[i])
void CExpr_SearchExprTree(ENode* expr, CExprSearchCB callback) {
    ENodeList* list;

restart:
    callback(expr);
    switch (expr->type) {
#if MWCC_ARM
        case EINFO: // b137 (0x4E2C22)
            if (expr->data.info.expr) {
                CExpr_SearchExprTree(expr->data.info.expr, callback);
            }
            return;
#endif
        case EINTCONST:
#if MWCC_ARM
        case E80: // b137 (0x4E2B07): a compound literal's image
#endif
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case EPRECOMP:
        case ELABEL:
        case ESCOPEBEGIN:
        case ESCOPEEND:
        case ETEMP:
        case ESTMT:
        case EINSTRUCTION:
            return;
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
            expr = expr->data.monadic;
            goto restart;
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
            CExpr_SearchExprTree(expr->data.diadic.left, callback);
            expr = expr->data.diadic.right;
            goto restart;
        case EOBJACCESS:
            if ((expr = expr->data.objaccess.expr)) {
                goto restart;
            }
            return;
        case EFUNCCALL:
        case EFUNCCALLP:
            for (list = expr->data.funccall.args; list; list = list->next) {
                CExpr_SearchExprTree(list->node, callback);
            }
            expr = expr->data.funccall.funcref;
            goto restart;
        case ENULLCHECK:
            CExpr_SearchExprTree(expr->data.nullcheck.nullcheckexpr, callback);
            expr = expr->data.nullcheck.condexpr;
            goto restart;
        case EMFPOINTER:
            CExpr_SearchExprTree(expr->data.mfpointer.accessnode, callback);
            expr = expr->data.mfpointer.mfpointer;
            goto restart;
        case ECOND:
        case ECONDASS:
            CExpr_SearchExprTree(expr->data.cond.cond, callback);
            CExpr_SearchExprTree(expr->data.cond.expr1, callback);
            expr = expr->data.cond.expr2;
            goto restart;
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
            CExpr_SearchExprTree(expr->data.newexception.initexpr, callback);
            expr = expr->data.newexception.tryexpr;
            goto restart;
        case EINITTRYCATCH:
            if (expr->data.itc.initexpr) {
                CExpr_SearchExprTree(expr->data.itc.initexpr, callback);
            }
            if (expr->data.itc.tryexpr) {
                CExpr_SearchExprTree(expr->data.itc.tryexpr, callback);
            }
            if (expr->data.itc.catchexpr) {
                CExpr_SearchExprTree(expr->data.itc.catchexpr, callback);
            }
            if (expr->data.itc.result) {
                CExpr_SearchExprTree(expr->data.itc.result, callback);
            }
            return;
        case ECTORINIT:
            return;
        case ETEMPLDEP:
            switch (expr->data.templdep.subtype) {
                case TDE_SIZEOF:
                    // an expression operand (not a type) when the flag is set
                    if (expr->data.templdep.u.typeop.isexpr) {
                        expr = TDE_OPERAND(expr, ENode*, 0);
                        goto restart;
                    }
                    return;
                case TDE_CAST:
                    for (list = expr->data.templdep.u.cast.args; list; list = list->next) {
                        CExpr_SearchExprTree(list->node, callback);
                    }
                    return;
                case TDE_ADDRESS_OF:
                case TDE_UNARYPLUS:
                case TDE_DEREF:
                case 21:
                    expr = expr->data.templdep.u.monadic;
                    goto restart;
                case TDE_SOURCEREF:
                    expr = expr->data.templdep.u.sourceref.expr;
                    goto restart;
                case TDE_FUNCCALL:
                    for (list = TDE_OPERAND(expr, ENodeList*, 1); list; list = list->next) {
                        CExpr_SearchExprTree(list->node, callback);
                    }
                    expr = TDE_OPERAND(expr, ENode*, 0);
                    goto restart;
                case 12:
                    if (TDE_OPERAND(expr, ENode*, 2)) {
                        CExpr_SearchExprTree(TDE_OPERAND(expr, ENode*, 2), callback);
                    }
                    for (list = TDE_OPERAND(expr, ENodeList*, 3); list; list = list->next) {
                        CExpr_SearchExprTree(list->node, callback);
                    }
                    for (list = TDE_OPERAND(expr, ENodeList*, 4); list; list = list->next) {
                        CExpr_SearchExprTree(list->node, callback);
                    }
                    return;
                case 13:
                    expr = TDE_OPERAND(expr, ENode*, 0);
                    goto restart;
                case 14:
                    CExpr_SearchExprTree(TDE_OPERAND(expr, ENode*, 0), callback);
                    expr = TDE_OPERAND(expr, ENode*, 1);
                    goto restart;
                case 15:
                case 16:
                case 17:
                case 18:
                case 19:
                    if (TDE_OPERAND(expr, ENode*, 0)) {
                        expr = TDE_OPERAND(expr, ENode*, 0);
                        goto restart;
                    }
                    return;
                case 20:
                    expr = TDE_OPERAND(expr, ENode*, 0);
                    goto restart;
                case TDE_LOCAL:
                case 22:
                case 23:
                case 24:
                case 25:
                    return;
                case TDE_PARAM:
                case TDE_QUALNAME:
                case TDE_QUALTEMPL:
                case TDE_OBJACCESS:
                    break;
                default:
                    CError_FATAL(822);
            }
            return;
        default:
            CError_FATAL(827);
    }
}

// 0x52AEA0: replaces every node with what the callback returns for it,
// children first
ENode* CExpr_SearchExprTreeReplace(ENode* expr, CExprReplaceCB callback) {
    ENodeList* list;
    Statement* stmt;

    switch (expr->type) {
        case ESTMT:
            // 3.0.1: a statement expression keeps its statement list at the
            // start of the data area
            for (stmt = *(Statement**)&expr->data; stmt; stmt = stmt->next) {
                switch (stmt->type) {
                    case ST_RETURN:
                        if (!stmt->expr) {
                            break;
                        }
                        goto replace;
                    default:
                        CError_FATAL(446);
                    case ST_EXPRESSION:
                    case ST_SWITCH:
                    case ST_IFGOTO:
                    case ST_IFNGOTO:
                    case ST_GOTOEXPR:
replace:
                        stmt->expr = CExpr_SearchExprTreeReplace(stmt->expr, callback);
                        break;
                    case ST_NOP:
                    case ST_LABEL:
                    case ST_GOTO:
                    case ST_BEGINCATCH:
                    case ST_ENDCATCH:
                    case ST_ENDCATCHDTOR:
                    case ST_ASM:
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
            expr->data.monadic = CExpr_SearchExprTreeReplace(expr->data.monadic, callback);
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
            expr->data.diadic.left = CExpr_SearchExprTreeReplace(expr->data.diadic.left, callback);
            expr->data.diadic.right =
                CExpr_SearchExprTreeReplace(expr->data.diadic.right, callback);
            break;
        case EOBJACCESS:
            if (expr->data.objaccess.expr) {
                expr->data.objaccess.expr =
                    CExpr_SearchExprTreeReplace(expr->data.objaccess.expr, callback);
            }
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            for (list = expr->data.funccall.args; list; list = list->next) {
                list->node = CExpr_SearchExprTreeReplace(list->node, callback);
            }
            expr->data.funccall.funcref =
                CExpr_SearchExprTreeReplace(expr->data.funccall.funcref, callback);
            break;
        case ENULLCHECK:
            expr->data.nullcheck.nullcheckexpr =
                CExpr_SearchExprTreeReplace(expr->data.nullcheck.nullcheckexpr, callback);
            expr->data.nullcheck.condexpr =
                CExpr_SearchExprTreeReplace(expr->data.nullcheck.condexpr, callback);
            break;
        case EMFPOINTER:
            expr->data.mfpointer.accessnode =
                CExpr_SearchExprTreeReplace(expr->data.mfpointer.accessnode, callback);
            expr->data.mfpointer.mfpointer =
                CExpr_SearchExprTreeReplace(expr->data.mfpointer.mfpointer, callback);
            break;
        case ECOND:
        case ECONDASS:
            expr->data.cond.cond = CExpr_SearchExprTreeReplace(expr->data.cond.cond, callback);
            expr->data.cond.expr1 = CExpr_SearchExprTreeReplace(expr->data.cond.expr1, callback);
            expr->data.cond.expr2 = CExpr_SearchExprTreeReplace(expr->data.cond.expr2, callback);
            break;
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
            expr->data.newexception.initexpr =
                CExpr_SearchExprTreeReplace(expr->data.newexception.initexpr, callback);
            expr->data.newexception.tryexpr =
                CExpr_SearchExprTreeReplace(expr->data.newexception.tryexpr, callback);
            break;
        case EINITTRYCATCH:
            if (expr->data.itc.initexpr) {
                expr->data.itc.initexpr =
                    CExpr_SearchExprTreeReplace(expr->data.itc.initexpr, callback);
            }
            if (expr->data.itc.tryexpr) {
                expr->data.itc.tryexpr =
                    CExpr_SearchExprTreeReplace(expr->data.itc.tryexpr, callback);
            }
            if (expr->data.itc.catchexpr) {
                expr->data.itc.catchexpr =
                    CExpr_SearchExprTreeReplace(expr->data.itc.catchexpr, callback);
            }
            if (expr->data.itc.result) {
                expr->data.itc.result =
                    CExpr_SearchExprTreeReplace(expr->data.itc.result, callback);
            }
            break;
        case ETEMPLDEP:
            switch (expr->data.templdep.subtype) {
                case TDE_SIZEOF:
                    if (expr->data.templdep.u.typeop.isexpr) {
                        TDE_OPERAND(expr, ENode*, 0) =
                            CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    }
                    break;
                case TDE_CAST:
                    for (list = TDE_OPERAND(expr, ENodeList*, 0); list; list = list->next) {
                        list->node = CExpr_SearchExprTreeReplace(list->node, callback);
                    }
                    break;
                case TDE_ADDRESS_OF:
                case TDE_UNARYPLUS:
                case TDE_DEREF:
                case 21:
                    TDE_OPERAND(expr, ENode*, 0) =
                        CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    break;
                case TDE_SOURCEREF:
                    TDE_OPERAND(expr, ENode*, 0) =
                        CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    break;
                case TDE_FUNCCALL:
                    for (list = TDE_OPERAND(expr, ENodeList*, 1); list; list = list->next) {
                        list->node = CExpr_SearchExprTreeReplace(list->node, callback);
                    }
                    TDE_OPERAND(expr, ENode*, 0) =
                        CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    break;
                case 12:
                    if (TDE_OPERAND(expr, ENode*, 2)) {
                        TDE_OPERAND(expr, ENode*, 2) =
                            CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 2), callback);
                    }
                    for (list = TDE_OPERAND(expr, ENodeList*, 3); list; list = list->next) {
                        list->node = CExpr_SearchExprTreeReplace(list->node, callback);
                    }
                    for (list = TDE_OPERAND(expr, ENodeList*, 4); list; list = list->next) {
                        list->node = CExpr_SearchExprTreeReplace(list->node, callback);
                    }
                    break;
                case 13:
                    TDE_OPERAND(expr, ENode*, 0) =
                        CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    break;
                case 14:
                    TDE_OPERAND(expr, ENode*, 0) =
                        CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    TDE_OPERAND(expr, ENode*, 1) =
                        CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 1), callback);
                    break;
                case 15:
                case 16:
                case 17:
                case 18:
                case 19:
                    if (TDE_OPERAND(expr, ENode*, 0)) {
                        TDE_OPERAND(expr, ENode*, 0) =
                            CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    }
                    break;
                case 20:
                    TDE_OPERAND(expr, ENode*, 0) =
                        CExpr_SearchExprTreeReplace(TDE_OPERAND(expr, ENode*, 0), callback);
                    break;
                case TDE_PARAM:
                case TDE_QUALNAME:
                case TDE_QUALTEMPL:
                case TDE_OBJACCESS:
                case TDE_LOCAL:
                case 22:
                case 23:
                case 24:
                case 25:
                    break;
                default:
                    CError_FATAL(626);
            }
            break;
#if MWCC_ARM
        case EINFO:
            if (expr->data.info.expr) {
                expr->data.info.expr = CExpr_SearchExprTreeReplace(expr->data.info.expr, callback);
            }
            break;
#endif
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case EPRECOMP:
        case ELABEL:
        case ESCOPEBEGIN:
        case ESCOPEEND:
        case ETEMP:
        case EINSTRUCTION:
            break;
        default:
            CError_FATAL(631);
    }

    return callback(expr);
}
#undef TDE_OPERAND
#else
static void CExpr_RecSearchExprTree(ENode* expr) {
    ENodeList* list;

restart:
    if (cexpr_esearch_bool[expr->type]) {
        cexpr_esearch_callback(expr);
    }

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
            expr = expr->data.monadic;
            goto restart;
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
#if MWCC_OLD_LATE
        case EMIN:
        case EMAX:
#endif
        case EPMODULO:
        case EROTL:
        case EROTR:
        case EBCLR:
        case EBTST:
        case EBSET:
            CExpr_RecSearchExprTree(expr->data.diadic.left);
            expr = expr->data.diadic.right;
            goto restart;
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case EPRECOMP:
        case ETEMP:
#if MWCC_OLD_LATE
        case ESTMT:
#endif
        case EARGOBJ:
        case ELOCOBJ:
        case ELABEL:
        case EOBJLIST:
        case EMEMBER:
        case EINSTRUCTION:
#if !MWCC_OLD
        case EVECTOR128CONST:
#endif
            return;
        case EFUNCCALL:
        case EFUNCCALLP:
            for (list = expr->data.funccall.args; list; list = list->next) {
                CExpr_RecSearchExprTree(list->node);
            }
            expr = expr->data.funccall.funcref;
            goto restart;
        case ENULLCHECK:
            CExpr_RecSearchExprTree(expr->data.nullcheck.nullcheckexpr);
            expr = expr->data.nullcheck.condexpr;
            goto restart;
        case EMFPOINTER:
            CExpr_RecSearchExprTree(expr->data.mfpointer.accessnode);
            expr = expr->data.mfpointer.mfpointer;
            goto restart;
        case ECOND:
            CExpr_RecSearchExprTree(expr->data.cond.cond);
            CExpr_RecSearchExprTree(expr->data.cond.expr1);
            expr = expr->data.cond.expr2;
            goto restart;
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
            CExpr_RecSearchExprTree(expr->data.newexception.initexpr);
            expr = expr->data.newexception.tryexpr;
            goto restart;
        case EINITTRYCATCH:
            if (expr->data.itc.initexpr) {
                CExpr_RecSearchExprTree(expr->data.itc.initexpr);
            }
            if (expr->data.itc.tryexpr) {
                CExpr_RecSearchExprTree(expr->data.itc.tryexpr);
            }
            if (expr->data.itc.catchexpr) {
                CExpr_RecSearchExprTree(expr->data.itc.catchexpr);
            }
            if (expr->data.itc.result) {
                CExpr_RecSearchExprTree(expr->data.itc.result);
            }
            return;
        default:
            CError_FATAL(128);
    }
}

void CExpr_SearchExprTree(ENode* expr, CExprSearchCB callback, SInt32 count, ...) {
    va_list ap;
    short i;

    cexpr_esearch_callback = callback;

    va_start(ap, count);
    for (i = 0; i < MAXEXPR; i++) {
        cexpr_esearch_bool[i] = FALSE;
    }
    i = 0;
    while ((short)i < count) {
        cexpr_esearch_bool[va_arg(ap, int)] = TRUE;
        ++i;
    }
    va_end(ap);

    CExpr_RecSearchExprTree(expr);
}
#endif

#if !MWCCPSP // 3.0.1: CExpr_SearchExprTreeReplace(expr, callback) above
static ENode* CExpr_RecSearchExprTreeReplace(ENode* expr) {
    ENodeList* list;
    ENode* replaced;

    if (cexpr_rsearch_bool[expr->type]) {
        replaced = cexpr_rsearch_callback(expr);
        if (!replaced) {
            return expr;
        }
        expr = replaced;
    }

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
            expr->data.monadic = CExpr_RecSearchExprTreeReplace(expr->data.monadic);
            return expr;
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
#if MWCC_OLD_LATE
        case EMIN:
        case EMAX:
#endif
        case EPMODULO:
        case EROTL:
        case EROTR:
        case EBCLR:
        case EBTST:
        case EBSET:
            expr->data.diadic.left = CExpr_RecSearchExprTreeReplace(expr->data.diadic.left);
            expr->data.diadic.right = CExpr_RecSearchExprTreeReplace(expr->data.diadic.right);
            return expr;
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case EPRECOMP:
        case ETEMP:
#if MWCC_OLD_LATE
        case ESTMT:
#endif
        case EARGOBJ:
        case ELOCOBJ:
        case ELABEL:
        case EMEMBER:
        case EINSTRUCTION:
#if !MWCC_OLD
        case EVECTOR128CONST:
#endif
            return expr;
        case EFUNCCALL:
        case EFUNCCALLP:
            for (list = expr->data.funccall.args; list; list = list->next) {
                list->node = CExpr_RecSearchExprTreeReplace(list->node);
            }
            expr->data.funccall.funcref =
                CExpr_RecSearchExprTreeReplace(expr->data.funccall.funcref);
            return expr;
        case ENULLCHECK:
            expr->data.nullcheck.nullcheckexpr =
                CExpr_RecSearchExprTreeReplace(expr->data.nullcheck.nullcheckexpr);
            expr->data.nullcheck.condexpr =
                CExpr_RecSearchExprTreeReplace(expr->data.nullcheck.condexpr);
            return expr;
        case EMFPOINTER:
            expr->data.diadic.left = CExpr_RecSearchExprTreeReplace(expr->data.diadic.left);
            expr->data.diadic.right = CExpr_RecSearchExprTreeReplace(expr->data.diadic.right);
            return expr;
        case ECOND:
            expr->data.cond.cond = CExpr_RecSearchExprTreeReplace(expr->data.cond.cond);
            expr->data.cond.expr1 = CExpr_RecSearchExprTreeReplace(expr->data.cond.expr1);
            expr->data.cond.expr2 = CExpr_RecSearchExprTreeReplace(expr->data.cond.expr2);
            return expr;
        default:
            CError_FATAL(220);
            return NULL;
    }
}

ENode* CExpr_SearchExprTreeReplace(ENode* expr, CExprReplaceCB callback, int count, ...) {
    va_list ap;
    short i;

    cexpr_rsearch_callback = callback;

    va_start(ap, count);
    for (i = 0; i < MAXEXPR; i++) {
        cexpr_rsearch_bool[i] = FALSE;
    }
    i = 0;
    while ((short)i < count) {
        cexpr_rsearch_bool[va_arg(ap, int)] = TRUE;
        ++i;
    }
    va_end(ap);

    return CExpr_RecSearchExprTreeReplace(expr);
}
#endif

static void CExpr_HasFuncCallCallBack(ENode* expr) {
#if MWCCPSP
    if (!ENODE_IS2(expr, EFUNCCALL, EFUNCCALLP)) {
        return; // 3.0.1 hands every node to the callback
    }
#endif
    cexpr_hascall = TRUE;
}

Boolean CExpr_HasFuncCall(ENode* expr) {
    cexpr_hascall = FALSE;
#if MWCCPSP
    CExpr_SearchExprTree(expr, CExpr_HasFuncCallCallBack);
#else
    CExpr_SearchExprTree(expr, CExpr_HasFuncCallCallBack, 2, EFUNCCALL, EFUNCCALLP);
#endif
    return cexpr_hascall;
}

void CExpr_AliasTransform(ENode* expr) {
    ENode* n;

    Object* obj = expr->data.objref;
    if (obj->u.alias.offset != 0) {
        n = makediadicnode(
            create_objectrefnode(obj->u.alias.object),
#if MWCCPSP
            intconstnode(TYPE_UNSIGNED_OFFSET, obj->u.alias.offset),
#else
#if MWCC_OLD
            intconstnode(TYPE(&stofsulong), obj->u.alias.offset),
#else
            intconstnode(TYPE(&stunsignedlong), obj->u.alias.offset),
#endif
#endif
            EADD
        );
        *expr = *n;
    } else {
        expr->data.objref = obj->u.alias.object;
    }
}

#if MWCC_ARM
// b137 (0x4E38F0): an arithmetic result is unqualified, unless it is a pointer; the
// operators call it whatever the type (CExpr.c ARM_ARITH)
ENode* CExpr_UnaryFloatExpression(ENode* expr) {
    if (expr->rtype->type != TYPEPOINTER && expr->rtype->type != TYPEMEMBERPOINTER) {
        ENode_SetQuals(expr, 0);
    }
    return expr;
}

// b137 (0x4E3A30): the same; a floating result is also marked by two options (not modelled)
ENode* CExpr_BinaryFloatExpression(ENode* expr) {
    return CExpr_UnaryFloatExpression(expr);
}
#else
ENode* CExpr_UnaryFloatExpression(ENode* expr) {
    return expr;
}

ENode* CExpr_BinaryFloatExpression(ENode* expr) {
    return expr;
}
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -10 // b137 asserts
#endif
ENode* CExpr_NewENode(ENodeType ty) {
    ENode* expr = lalloc(sizeof(ENode));
    memclrw(expr, sizeof(ENode));
    expr->type = ty;
    return expr;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_OLD_LATE
// b52 (0x4E4410): a copy of an expression node (3.0.1's; b69 copies inline)
ENode* CExpr_CopyENode(ENode* expr) {
    ENode* copy = lalloc(sizeof(ENode));
    *copy = *expr;
    return copy;
}

#endif
ENode* CExpr_NewTemplDepENode(TemplDepSubType t) {
    ENode* expr = CExpr_NewENode(ETEMPLDEP);
    expr->rtype = &sttemplexpr;
    expr->data.templdep.subtype = t;
    return expr;
#if MWCCPSP
}

ENode* CExpr_CopyENode(ENode* expr) {
    ENode* copy = lalloc(sizeof(ENode));
    *copy = *expr;
    return copy;
#endif
}

ENode* nullnode(void) {
    ENode* expr = CExpr_NewENode(EINTCONST);
    expr->rtype = TYPE(&stsignedlong);
    return expr;
}

ENode* intconstnode(Type* type, SInt32 value) {
    ENode* expr = CExpr_NewENode(EINTCONST);
    expr->rtype = type;
    CInt64_SetLong(&expr->data.intval, value);
    return expr;
}

ENode* stringconstnode(char* str) {
    ENode* expr;
    SInt32 size;

    size = strlen(str) + 1;
    expr = CExpr_NewENode(ESTRINGCONST);
    expr->rtype = CDecl_NewArrayType(TYPE(&stchar), size);
    expr->data.string.size = size;
    expr->data.string.data = str;
    expr->data.string.ispascal = 0;
    if (copts.const_strings) {
        expr->flags = Q_CONST;
    }

    expr = makemonadicnode(expr, EINDIRECT);
    expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
    return expr;
}

ENode* forceintegral(ENode* expr) {
    if (!IS_TYPE_ENUM(expr->rtype)) {
        CError_Error(ERR_ILLEGAL_OPERAND);
        return nullnode();
    } else {
        expr->rtype = TYPE_ENUM(expr->rtype)->enumtype;
        return expr;
    }
}

ENode* makemonadicnode(ENode* inner, ENodeType ty) {
#if MWCCPSP || MWCC_OLD_LATE
    ENode* expr = CExpr_NewENode(ty);
#else
    ENode* expr = lalloc(sizeof(ENode));
    expr->type = ty;
#endif
    if ((expr->cost = inner->cost) == 0) {
        expr->cost = 1;
    }
#if MWCC_ARM
    ENode_SetQuals(expr, ENODE_QUALS(inner));
#else
    expr->flags = inner->flags & ENODE_FLAG_QUALS;
#endif
    expr->rtype = inner->rtype;
    expr->data.monadic = inner;
    return expr;
}

ENode* makediadicnode(ENode* left, ENode* right, UInt8 ty) {
#if MWCCPSP || MWCC_OLD_LATE
    ENode* expr = CExpr_NewENode(ty);
#else
    ENode* expr = lalloc(sizeof(ENode));
    expr->type = ty;
#endif
    expr->rtype = left->rtype;
    expr->data.diadic.left = left;
    expr->data.diadic.right = right;

    if (left->cost != right->cost) {
        expr->cost = right->cost;
        if (left->cost > expr->cost) {
            expr->cost = left->cost;
        }
    } else {
        expr->cost = right->cost + 1;
        if (expr->cost > 200) {
            expr->cost = 200;
        }
    }

#if MWCC_ARM
    ENode_SetQuals(expr, left->flags | right->flags);
#else
    expr->flags = (left->flags | right->flags) & ENODE_FLAG_QUALS;
#endif
    return expr;
}

ENode* makecommaexpression(ENode* left, ENode* right) {
    ENode* expr;

    if (ENODE_IS(right, EINDIRECT) && !ENODE_IS(right->data.monadic, EBITFIELD)) {
        Boolean savecpp = copts.cplusplus;
        copts.cplusplus = 1;
        expr = makediadicnode(left, getnodeaddress(right, FALSE), ECOMMA);
        copts.cplusplus = savecpp;
        expr->rtype = expr->data.diadic.right->rtype;
        expr = makemonadicnode(expr, EINDIRECT);
    } else {
        expr = makediadicnode(left, right, ECOMMA);
    }

    expr->rtype = right->rtype;
    expr->flags = right->flags;
    return expr;
}

short iszero(ENode* expr) {
    switch (expr->type) {
        case EINTCONST:
            return CInt64_IsZero(&expr->data.intval);
        case EFLOATCONST:
            return CMach_FloatIsZero(expr->data.floatval);
        default:
            return FALSE;
    }
}

short isnotzero(ENode* expr) {
    Object* obj;

    switch (expr->type) {
        case EINTCONST:
            return !CInt64_IsZero(&expr->data.intval);
        case EFLOATCONST:
            return !CMach_FloatIsZero(expr->data.floatval);
        case ESTRINGCONST:
        case ETEMP:
            return TRUE;
        case EOBJREF:
            obj = expr->data.objref;
            break;
        case EADD:
        case ESUB:
            if (ENODE_IS(expr->data.diadic.left, EOBJREF) &&
                ENODE_IS(expr->data.diadic.right, EINTCONST)) {
                obj = expr->data.diadic.left->data.objref;
                break;
            }
            if (ENODE_IS(expr->data.diadic.left, EINTCONST) &&
                ENODE_IS(expr->data.diadic.right, EOBJREF)) {
                obj = expr->data.diadic.right->data.objref;
                break;
            }
            return FALSE;
        default:
            return FALSE;
    }

    switch (obj->datatype) {
        case DLOCAL:
            return TRUE;
        default:
            return FALSE;
    }
}

Boolean CExpr_IsOne(ENode* expr) {
    if (ENODE_IS(expr, EINTCONST)) {
        return CInt64_Equal(expr->data.intval, cint64_one);
    } else if (ENODE_IS(expr, EFLOATCONST)) {
        return CMach_FloatIsOne(expr->data.floatval);
    } else {
        return FALSE;
    }
}

Boolean CExpr_AllBitsSet(ENode* expr) {
    UInt32 v;

#if OLD_IS(OLD_233)
    // 2.3.3 (0x4BA2E0): sizes up to 2 compare the low 16 bits with 0xFFFF
    // (a 1-byte 0xFF is not all ones), up to 4 the low word, else both
    if (ENODE_IS(expr, EINTCONST)) {
        if (expr->rtype->size <= 2) {
            return (CInt64_GetULong(&expr->data.intval) & 0xFFFF) == 0xFFFF;
        }
        if ((SInt32)CInt64_GetULong(&expr->data.intval) != -1) {
            return FALSE;
        }
        if (expr->rtype->size <= 4) {
            return TRUE;
        }
        return (SInt32)expr->data.intval.hi == -1;
    }
    return FALSE;
#endif
    if (ENODE_IS(expr, EINTCONST)) {
        switch (expr->rtype->size) {
            case 1:
                v = CInt64_GetULong(&expr->data.intval) & 0xFF;
                return v == 0xFF;
            case 2:
                v = CInt64_GetULong(&expr->data.intval) & 0xFFFF;
                return v == 0xFFFF;
            case 3:
                v = CInt64_GetULong(&expr->data.intval) & 0xFFFFFF;
                return v == 0xFFFFFF;
            case 4:
                v = CInt64_GetULong(&expr->data.intval) & 0xFFFFFFFF;
                return v == 0xFFFFFFFF;
            default:
                return CInt64_Equal(expr->data.intval, cint64_negone);
        }
    }

    return FALSE;
}

ENode* CExpr_NewETEMPNode(Type* type, Boolean assign_id) {
#if MWCCPSP || MWCC_OLD_LATE
    ENode* expr = CExpr_NewENode(ETEMP);
#else
    ENode* expr = lalloc(sizeof(ENode));
    expr->type = ETEMP;
#endif
#if !MWCCPSP
#if !MWCC_OLD_LATE
    expr->cost = 0;
    expr->flags = 0;
#endif
#endif
    expr->rtype = CDecl_NewPointerType(type);
    expr->data.temp.type = type;
    expr->data.temp.uniqueid = assign_id ? CParser_GetUniqueID() : 0;
    expr->data.temp.needs_dtor = FALSE;
    return expr;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (643)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 308 // b137 asserts
#endif
static ENode* CExpr_DerefETEMPCopy(ENode* expr) {
    ENode* copy;

#if MWCCPSP
    CError_ASSERT(1279, IS_TYPE_POINTER_ONLY(expr->rtype));
#else
    CError_ASSERT(636, IS_TYPE_POINTER_ONLY(expr->rtype));
#endif

#if MWCCPSP
    copy = CEXPR_COPYENODE(expr);
#else
#if MWCC_OLD_LATE
    copy = CExpr_CopyENode(expr);
#else
    copy = lalloc(sizeof(ENode));
    *copy = *expr;
#endif
#endif
    copy = makemonadicnode(copy, EINDIRECT);
    copy->rtype = TYPE_POINTER(copy->rtype)->target;
    return copy;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

ENode* CExpr_GetETEMPCopy(ENode* expr) {
    ENode* newnode;
    ENode* assnode;
    ENode* finalnode;

    newnode = CExpr_NewETEMPNode(expr->rtype, TRUE);
    newnode->flags = expr->flags;

    assnode = makediadicnode(CExpr_DerefETEMPCopy(newnode), expr, EASS);
#if MWCCPSP
    assnode->data.diadic.right = CEXPR_COPYENODE(expr);
#else
    assnode->data.diadic.right = lalloc(sizeof(ENode));
    *assnode->data.diadic.right = *expr;
#endif
    *expr = *assnode;

    finalnode = makemonadicnode(newnode, EINDIRECT);
    finalnode->rtype = expr->rtype;
    return finalnode;
}

ENode* integralpromote(ENode* expr) {
    if (!IS_TYPE_INT(expr->rtype)) {
        expr = forceintegral(expr);
    }

    if (TYPE_INTEGRAL(expr->rtype)->integral >= IT_INT) {
        return expr;
    }

    if (!ENODE_IS(expr, EINTCONST)) {
        expr = makemonadicnode(expr, ETYPCON);
    }
#if MWCC_ARM
    // b137 0x4E32A7: the promoted value has no qualifiers, and a plain char under -char unsigned
    // is unsigned too
    ENode_SetQuals(expr, 0);
    if (expr->rtype->size == stunsignedint.size &&
        (expr->rtype == TYPE(&stunsignedshort) ||
         expr->rtype == TYPE(&stunsignedchar) ||
         (expr->rtype == TYPE(&stchar) && copts.unsigned_char))) {
        expr->rtype = TYPE(&stunsignedint);
    } else {
        expr->rtype = TYPE(&stsignedint);
    }
#elif MWCCPSP || MWCC_OLD_LATE
    // 3.0.1: an unsigned type as wide as int promotes to unsigned int
    if (expr->rtype->size == stunsignedint.size &&
        (expr->rtype == TYPE(&stunsignedshort) || expr->rtype == TYPE(&stunsignedchar))) {
        expr->rtype = TYPE(&stunsignedint);
    } else {
        expr->rtype = TYPE(&stsignedint);
    }
#else
    expr->rtype = TYPE(&stsignedint);
#endif

    return expr;
}

CInt64 CExpr_IntConstConvert(Type* to, Type* from, CInt64 val) {
    if (to == TYPE(&stbool)) {
        return CMach_CalcIntDiadic(from, val, TK_LOGICAL_NE, cint64_zero);
    }
    if ((TYPE_INTEGRAL(to)->type == TYPEINT && TYPE_INTEGRAL(to)->integral >= IT_17) ||
        (TYPE_INTEGRAL(from)->type == TYPEINT && TYPE_INTEGRAL(from)->integral >= IT_17)) {
        return CMach_CustomIntConvert(to, from, val);
    }
    return CMach_CalcIntDiadic(to, val, '+', cint64_zero);
}

#if MWCC_ARM
// b137 0x4E3370: the converted value has no qualifiers
ENode* promote(ENode* expr, Type* type) {
    if (ENODE_IS(expr, EINTCONST)) {
        if (IS_TYPE_FLOAT(type)) {
            expr->type = EFLOATCONST;
            expr->data.floatval = CMach_CalcFloatConvertFromInt(expr->rtype, expr->data.intval);
        } else {
            expr->data.intval = CExpr_IntConstConvert(type, expr->rtype, expr->data.intval);
        }
        expr->rtype = type;
        ENode_SetQuals(expr, 0);
        return expr;
    }
    if (ENODE_IS(expr, EFLOATCONST)) {
        if (IS_TYPE_FLOAT(type)) {
            expr->data.floatval = CMach_CalcFloatConvert(type, expr->data.floatval);
            expr->rtype = type;
            ENode_SetQuals(expr, 0);
            return expr;
        } else if (IS_TYPE_INT(type)) {
            expr->data.intval = CMach_CalcIntConvertFromFloat(type, expr->data.floatval);
            expr->type = EINTCONST;
            expr->rtype = type;
            ENode_SetQuals(expr, 0);
            return expr;
        }
    }

    expr = makemonadicnode(expr, ETYPCON);
    expr->rtype = type;
    ENode_SetQuals(expr, 0);
    return expr;
}
#else
ENode* promote(ENode* expr, Type* type) {
    if (ENODE_IS(expr, EINTCONST)) {
        if (IS_TYPE_FLOAT(type)) {
            expr->type = EFLOATCONST;
            expr->data.floatval = CMach_CalcFloatConvertFromInt(expr->rtype, expr->data.intval);
        } else {
            expr->data.intval = CExpr_IntConstConvert(type, expr->rtype, expr->data.intval);
        }
        expr->rtype = type;
        return expr;
    }
    if (ENODE_IS(expr, EFLOATCONST)) {
        if (IS_TYPE_FLOAT(type)) {
            expr->data.floatval = CMach_CalcFloatConvert(type, expr->data.floatval);
            expr->rtype = type;
            return expr;
        } else if (IS_TYPE_INT(type)) {
            expr->data.intval = CMach_CalcIntConvertFromFloat(type, expr->data.floatval);
            expr->type = EINTCONST;
            expr->rtype = type;
            return expr;
        }
    }

    expr = makemonadicnode(expr, ETYPCON);
    expr->rtype = type;
    return expr;
}
#endif

#if MWCCPSP
void CExpr_ArithmeticConversion(ENode** left, char* opname, ENode** right) {
#else
void CExpr_ArithmeticConversion(ENode** left, ENode** right) {
#endif
    ENode** tmp;

    switch ((*left)->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
            break;
        case TYPEENUM:
            (*left)->rtype = TYPE_ENUM((*left)->rtype)->enumtype;
            break;
        default:
#if MWCCPSP
            CError_Error(
                ERR_ILLEGAL_OPERANDS_TYPES,
                (*left)->rtype,
                ENODE_QUALS(*left),
                opname,
                (*right)->rtype,
                ENODE_QUALS(*right)
            );
#else
            CError_Error(ERR_ILLEGAL_OPERAND);
#endif
            (*left) = nullnode();
    }

    switch ((*right)->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
            break;
        case TYPEENUM:
            (*right)->rtype = TYPE_ENUM((*right)->rtype)->enumtype;
            break;
        default:
#if MWCCPSP
            CError_Error(
                ERR_ILLEGAL_OPERANDS_TYPES,
                (*left)->rtype,
                ENODE_QUALS(*left),
                opname,
                (*right)->rtype,
                ENODE_QUALS(*right)
            );
#else
            CError_Error(ERR_ILLEGAL_OPERAND);
#endif
            (*right) = nullnode();
    }

    if (IS_TYPE_FLOAT((*left)->rtype) || IS_TYPE_FLOAT((*right)->rtype)) {
        if ((*left)->rtype == (*right)->rtype) {
            return;
        }
        if (TYPE_INTEGRAL((*left)->rtype)->integral > TYPE_INTEGRAL((*right)->rtype)->integral) {
            *right = promote(*right, (*left)->rtype);
        } else {
            *left = promote(*left, (*right)->rtype);
        }
#if MWCCPSP
    } else if (TYPE_INTEGRAL((*left)->rtype)->integral >= IT_17 ||
               TYPE_INTEGRAL((*right)->rtype)->integral >= IT_17) {
        // 3.0.1: the integral kinds past long double (128-bit) convert like floats
        if ((*left)->rtype == (*right)->rtype) {
            return;
        }
        if (TYPE_INTEGRAL((*left)->rtype)->integral > TYPE_INTEGRAL((*right)->rtype)->integral) {
            *right = promote(*right, (*left)->rtype);
        } else {
            *left = promote(*left, (*right)->rtype);
        }
#endif
    } else {
        *left = integralpromote(*left);
        *right = integralpromote(*right);
        if ((*left)->rtype == (*right)->rtype) {
            return;
        }
        if (TYPE_INTEGRAL((*left)->rtype)->integral < TYPE_INTEGRAL((*right)->rtype)->integral) {
            tmp = left;
            left = right;
            right = tmp;
        }

        if ((*left)->rtype->size == (*right)->rtype->size &&
            !is_unsigned((*left)->rtype) &&
            is_unsigned((*right)->rtype)) {
            if ((*left)->rtype == TYPE(&stsignedlong)) {
                *left = promote(*left, TYPE(&stunsignedlong));
            } else {
#if MWCCPSP
                CError_ASSERT(1484, (*left)->rtype == TYPE(&stsignedlonglong));
#else
#if OLD_IS(OLD_233)
                CError_ASSERT(735, (*left)->rtype == TYPE(&stsignedlonglong));
#else
                CError_ASSERT(838, (*left)->rtype == TYPE(&stsignedlonglong));
#endif
#endif
                *left = promote(*left, TYPE(&stunsignedlonglong));
            }
        }

        *right = promote(*right, (*left)->rtype);
    }
}

static ENode* CExpr_GetEA(ENode* expr) {
    ENode* copy;

    for (;;) {
        switch (expr->type) {
            case EINDIRECT:
                expr = expr->data.monadic;
                for (;;) {
                    switch (expr->type) {
                        case EOBJREF:
#if MWCCPSP
                            copy = CEXPR_COPYENODE(expr);
#else
#if MWCC_OLD_LATE
                            copy = CExpr_CopyENode(expr);
#else
                            copy = lalloc(sizeof(ENode));
                            *copy = *expr;
#endif
#endif
                            return copy;
                        case ECOMMA:
                            expr = expr->data.diadic.right;
                            continue;
                        default:
                            return CExpr_GetETEMPCopy(expr);
                    }
                }
                break;
            case EPOSTINC:
            case EPOSTDEC:
            case EPREINC:
            case EPREDEC:
                expr = expr->data.monadic;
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
                expr = expr->data.monadic;
                continue;
            case ECOMMA:
                expr = expr->data.diadic.right;
                continue;
            default:
                return NULL;
        }
    }
}

ENode* CExpr_TempModifyExpr(ENode* expr) {
    Type* type;
    ENode* left;
    ENode* right;
    ENode* eanode;
    ENode* tempnode;
    ENode* indnode;
    ENode* truenode;

    type = expr->rtype;
    tempnode = CExpr_NewETEMPNode(type, TRUE);
    eanode = CExpr_GetEA(expr);
    if (!eanode) {
        CError_Error(ERR_NOT_LVALUE);
        return expr;
    }

    left = makemonadicnode(tempnode, EINDIRECT);
    left->rtype = type;
    left = makediadicnode(left, expr, EASS);

    indnode = makemonadicnode(eanode, EINDIRECT);
    indnode->rtype = type;
    truenode = nullnode();
    truenode->rtype = TYPE(&stbool);
    CInt64_SetLong(&truenode->data.intval, 1);
    right = makediadicnode(indnode, truenode, EASS);

    expr = makediadicnode(left, right, ECOMMA);

    indnode = makemonadicnode(tempnode, EINDIRECT);
    indnode->rtype = type;
    return makediadicnode(expr, indnode, ECOMMA);
}

#if MWCCPSP
// 0x529550: what an indirection points at; a conditional is an lvalue when
// both arms are, and a call to clear_func (3.0.1) never is. Name not known.
static Boolean CExpr_IsLValueTarget(ENode* expr) {
    switch (expr->type) {
        case ECOND:
            return CExpr_IsLValueTarget(expr->data.cond.expr1) &&
                CExpr_IsLValueTarget(expr->data.cond.expr2);
        case EFUNCCALL:
            if (expr->data.funccall.functype->functype->type != TYPEPOINTER ||
                (expr->data.funccall.functype->flags & FUNC_IS_CTOR)) {
                return FALSE;
            }
            if (ENODE_IS(expr->data.funccall.funcref, EOBJREF) &&
                expr->data.funccall.funcref->data.objref == clear_func) {
                return FALSE;
            }
        default:
            return TRUE;
        case ETEMP:
            return FALSE;
    }
}

#endif
Boolean CExpr_IsLValue(ENode* expr) {
    while (!ENODE_IS(expr, EINDIRECT)) {
        switch (expr->type) {
            case EPREINC:
            case EPREDEC:
                return copts.cplusplus;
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
                if (!copts.cplusplus) {
                    return FALSE;
                }
                expr = expr->data.diadic.left;
                continue;
            case ECOMMA:
                if (!copts.cplusplus) {
                    return FALSE;
                }
                expr = expr->data.diadic.right;
                continue;
            case ECOND:
                if (copts.cplusplus &&
                    is_typesame(expr->data.cond.expr1->rtype, expr->data.cond.expr2->rtype) &&
                    (expr->data.cond.expr1->rtype->type != TYPEPOINTER ||
#if MWCC_ARM
                     (ENODE_QUALS(expr->data.cond.expr1)) ==
#else
                     (UInt32)(expr->data.cond.expr1->flags & ENODE_FLAG_QUALS) ==
#endif
#if MWCC_ARM
                         (ENODE_QUALS(expr->data.cond.expr2)))) {
#else
                         (expr->data.cond.expr2->flags & ENODE_FLAG_QUALS))) {
#endif
                    return CExpr_IsLValue(expr->data.cond.expr1) &&
                        CExpr_IsLValue(expr->data.cond.expr2);
                }
                return FALSE;
            default:
                return FALSE;
        }
    }

#if MWCCPS2
#if PS2_SINCE(120) // b119 has no 0x800 flag test
    if (expr->flags & 0x800) {
        return TRUE;
    }
#endif
    expr = expr->data.monadic;
    while (ENODE_IS(expr, ECOMMA)) {
        expr = expr->data.diadic.right;
    }
    return CExpr_IsLValueTarget(expr);
#elif MWCCPSP
    if (!(expr->flags & 0x800)) {
        expr = expr->data.monadic;
        while (ENODE_IS(expr, ECOMMA)) {
            expr = expr->data.diadic.right;
        }
        return CExpr_IsLValueTarget(expr);
    }
    return TRUE;
#else
expr = expr->data.monadic;
switch (expr->type) {
    case ETEMP:
        return FALSE;
    case EFUNCCALL:
        if (expr->data.funccall.functype->functype->type != TYPEPOINTER ||
            (expr->data.funccall.functype->flags & FUNC_IS_CTOR)) {
            return FALSE;
        }
    default:
        return TRUE;
}
#endif
}

ENode* CExpr_LValue(ENode* expr, Boolean isModified, Boolean requireLValue) {
    ENode* eanode;
    ENode* result;

loop:
    switch (expr->type) {
        case ETYPCON:
#if MWCC_PS2_SHARED
            if (expr->rtype->type == TYPEPOINTER &&
                expr->data.monadic->rtype->type == TYPEPOINTER) {
                if (!(expr->flags & ENODE_FLAG_SAME_TYPE_CAST) ||
                    copts.pointercast_lvalue ||
                    !copts.ANSIstrict) {
#else
            if (copts.pointercast_lvalue || !copts.ANSIstrict) {
                if (expr->rtype->type == TYPEPOINTER &&
                    expr->data.monadic->rtype->type == TYPEPOINTER) {
#endif
                    switch (expr->data.monadic->type) {
                        case EINDIRECT:
                        case ETYPCON:
                            expr->data.monadic->rtype = expr->rtype;
#if MWCC_PS2_SHARED
                            expr->flags &= 0x7F;
#endif
                            expr->data.monadic->flags = expr->flags;
                            expr = expr->data.monadic;
                            goto loop;
                        default:
                            break;
                    }
                }
            }
            break;
        case EINDIRECT:
            if (requireLValue) {
                if (!CExpr_IsLValue(expr)) {
                    CError_Warning(ERR_NOT_LVALUE);
                }

                if (ENODE_IS(expr->data.monadic, EOBJREF) &&
                    expr->data.monadic->data.objref->name == this_name_node &&
                    cscope_currentfunc &&
                    cscope_currentclass &&
                    expr->data.monadic->data.objref == CClass_ThisSelfObject()) {
                    CError_Error(ERR_ILLEGAL_USE_THIS);
                }
            }
            if (isModified) {
#if MWCC_ARM
                if (CParser_IsConst(expr->rtype, ENODE_QUALS(expr))) {
#else
                if (CParser_IsConst(expr->rtype, expr->flags & ENODE_FLAG_QUALS)) {
#endif
                    CError_Error(ERR_ILLEGAL_ASSIGNMENT_CONSTANT);
                }
            }
            return expr;
        case EPREINC:
        case EPREDEC:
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
            if (copts.cplusplus) {
#if MWCC_PS2_SHARED
                if ((eanode = CExpr_GetEA(expr)) != NULL) {
#else
                if ((eanode = CExpr_GetEA(expr))) {
#endif
                    result = makediadicnode(expr, eanode, ECOMMA);
                    result->rtype = result->data.diadic.right->rtype;
                    result = makemonadicnode(result, EINDIRECT);
                    result->rtype = expr->rtype;
                    return result;
                }
#if MWCC_PS2_SHARED
                // b210: no address for the result is the ordinary not-an-lvalue case
                if (requireLValue) {
                    CError_Error(ERR_NOT_LVALUE);
                }
                return expr;
#else
                CError_Error(ERR_UNIMPLEMENTED_C_FEATURE);
                return expr;
#endif
            }
            break;
        case ECOND:
            if (copts.cplusplus &&
                is_typesame(expr->data.cond.expr1->rtype, expr->data.cond.expr2->rtype) &&
                (expr->data.cond.expr1->rtype->type != TYPEPOINTER ||
#if MWCC_ARM
                 (ENODE_QUALS(expr->data.cond.expr1)) ==
#else
                 (UInt32)(expr->data.cond.expr1->flags & ENODE_FLAG_QUALS) ==
#endif
#if MWCC_ARM
                     (ENODE_QUALS(expr->data.cond.expr2)))) {
#else
                     (expr->data.cond.expr2->flags & ENODE_FLAG_QUALS))) {
#endif
                expr->data.cond.expr1 =
                    CExpr_LValue(expr->data.cond.expr1, isModified, requireLValue);
                expr->data.cond.expr2 =
                    CExpr_LValue(expr->data.cond.expr2, isModified, requireLValue);
                if (ENODE_IS(expr->data.cond.expr1, EINDIRECT) &&
                    ENODE_IS(expr->data.cond.expr2, EINDIRECT)) {
                    if (!ENODE_IS(expr->data.cond.expr1->data.monadic, EBITFIELD) &&
                        !ENODE_IS(expr->data.cond.expr2->data.monadic, EBITFIELD)) {
                        expr->data.cond.expr1 = getnodeaddress(expr->data.cond.expr1, FALSE);
                        expr->data.cond.expr2 = getnodeaddress(expr->data.cond.expr2, FALSE);
                        expr->rtype = expr->data.cond.expr1->rtype;
                        result = makemonadicnode(expr, EINDIRECT);
                        result->rtype = TYPE_POINTER(result->rtype)->target;
                        return result;
                    }
                }
            }
            break;
        case EFUNCCALL:
            if ((IS_TYPE_CLASS(expr->rtype) || IS_TYPE_STRUCT(expr->rtype)) &&
                !CEXPR_RESULT_IN_MEMORY(expr->rtype)) {
                ENode* temp;
                ENode* tempcopy;

                temp = CExpr_NewETEMPNode(expr->rtype, TRUE);
#if MWCCPSP
                tempcopy = CEXPR_COPYENODE(temp);
#else
#if MWCC_OLD_LATE
                tempcopy = CExpr_CopyENode(temp);
#else
                tempcopy = lalloc(sizeof(ENode));
                *tempcopy = *temp;
#endif
#endif
                result = makemonadicnode(temp, EINDIRECT);
                result->rtype = expr->rtype;
                result = makediadicnode(makediadicnode(result, expr, EASS), tempcopy, ECOMMA);
                result->rtype = tempcopy->rtype;
                result = makemonadicnode(result, EINDIRECT);
                result->rtype = expr->rtype;
                return result;
            }
            break;
        default:
            break;
    }

    if (requireLValue) {
        CError_Error(ERR_NOT_LVALUE);
    }
    return expr;
}

ENode* CExpr_MakeObjRefNode(Object* obj, Boolean markUsed) {
    ENode* expr;

    if (obj->sclass == TK_TYPEDEF) {
        CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
        return intconstnode(TYPE(&void_ptr), 0);
    }

#if MWCC_OLD_LATE
    expr = CExpr_NewENode(EOBJREF);
#else
    expr = lalloc(sizeof(ENode));
    memclrw(expr, sizeof(ENode));
    expr->type = EOBJREF;
#endif
    expr->data.objref = obj;
    expr->rtype = CDecl_NewPointerType(obj->type);

    if (!IS_TYPE_FUNC(obj->type)) {
#if MWCC_ARM
        ENode_SetQuals(expr, obj->qual);
#else
        expr->flags = obj->qual & ENODE_FLAG_QUALS;
#endif
    }
    if (markUsed) {
#if MWCCPSP
        // 3.0.1 marks the objects an alias stands for as well
        Object* scan = obj;
        while (1) {
            scan->flags |= OBJECT_USED;
            if (scan->datatype != DALIAS) {
                break;
            }
            scan = scan->u.alias.object;
        }
#else
        obj->flags |= OBJECT_USED;
#endif
    }

    return expr;
}

ENode* create_objectrefnode(Object* obj) {
    if (name_obj_check && !name_obj_check(NULL, obj)) {
        return intconstnode(TYPE(&void_ptr), 0);
    }
    return CExpr_MakeObjRefNode(obj, TRUE);
}

#if MWCC_PS2_SHARED
// b210 inlines nullnode, CExpr_MakeObjRefNode (with intconstnode) and
// makemonadicnode here
ENode* create_objectnode2(Object* obj) {
    ENode* expr;
    ENode* inner;
    Object* scan;

    if (name_obj_check && !name_obj_check(NULL, obj)) {
        expr = CExpr_NewENode(EINTCONST);
        expr->rtype = TYPE(&stsignedlong);
        return expr;
    }

    if (obj->sclass == TK_TYPEDEF) {
        CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
        inner = CExpr_NewENode(EINTCONST);
        inner->rtype = TYPE(&void_ptr);
        CInt64_SetLong(&inner->data.intval, 0);
    } else {
        inner = CExpr_NewENode(EOBJREF);
        inner->data.objref = obj;
        inner->rtype = CDecl_NewPointerType(obj->type);
        if (!IS_TYPE_FUNC(obj->type)) {
#if MWCC_ARM
            ENode_SetQuals(inner, obj->qual);
#else
            inner->flags = obj->qual & ENODE_FLAG_QUALS;
#endif
        }
        scan = obj;
        while (1) {
            scan->flags |= OBJECT_USED;
            if (scan->datatype != DALIAS) {
                break;
            }
            scan = scan->u.alias.object;
        }
    }

    expr = CExpr_NewENode(EINDIRECT);
    if ((expr->cost = inner->cost) == 0) {
        expr->cost = 1;
    }
#if MWCC_ARM
    ENode_SetQuals(expr, ENODE_QUALS(inner));
#else
    expr->flags = inner->flags & ENODE_FLAG_QUALS;
#endif
    expr->rtype = inner->rtype;
    expr->data.monadic = inner;
    expr->rtype = TYPE_POINTER(expr->rtype)->target;
    return expr;
}
#else
ENode* create_objectnode2(Object* obj) {
    ENode* expr;

    if (name_obj_check && !name_obj_check(NULL, obj)) {
        return nullnode();
    }

    expr = makemonadicnode(CExpr_MakeObjRefNode(obj, TRUE), EINDIRECT);
    expr->rtype = TYPE_POINTER(expr->rtype)->target;
    return expr;
}
#endif

ENode* create_objectnode(Object* obj) {
    return checkreference(create_objectnode2(obj));
}

static ENode* CExpr_ExpandArg(ENode* expr, Type* type) {
    if (ENODE_IS(expr, ETYPCON) && IS_TYPE_FLOAT(type)) {
        expr->rtype = type;
        return expr;
    } else {
        return promote(expr, type);
    }
}

#if MWCC_PS2_SHARED
#undef CError_PS2_SHIFT
#define CError_PS2_SHIFT (1951 - 1277) // mwccps2: 0x79F
#undef CError_PSP_SHIFT
#define CError_PSP_SHIFT (1951 - 1277) // b219 too
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
// 3.0.1/b210 (0x537900): a Boolean; the constructor call's object argument
// goes to *resultexpr
Boolean CExpr_IsTempConstruction(ENode* expr, Type* type, ENode** resultexpr) {
    ENodeList* args;
    ENode* funccall;
    ENode* funcref;

    if (!ENODE_IS(expr, EINDIRECT) ||
        expr->rtype != type ||
        !ENODE_IS((funccall = expr->data.monadic), EFUNCCALL) ||
        !(args = funccall->data.funccall.args)) {
        return FALSE;
    }

    if (!ENODE_IS((funcref = funccall->data.funccall.funcref), EOBJREF) ||
        !CClass_IsConstructor(funcref->data.objref)) {
        if (expr->data.monadic->data.funccall.functype->functype != type) {
            return FALSE;
        }
        if (CABI_GetStructResultArgumentIndex(expr->data.monadic->data.funccall.functype) == 1) {
            args = args->next;
            CError_ASSERT(1277, args);
        }
    }

    if (resultexpr) {
        *resultexpr = args->node;
    }
    return TRUE;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_PS2_SHIFT
#define CError_PS2_SHIFT 0
#undef CError_PSP_SHIFT
#define CError_PSP_SHIFT 0
#else
ENode* CExpr_IsTempConstruction(ENode* expr, Type* type, ENode** resultexpr) {
    ENodeList* args;
    ENode* funccall;
    ENode* funcref;

    if (!ENODE_IS(expr, EINDIRECT) ||
        expr->rtype != type ||
        !ENODE_IS((funccall = expr->data.monadic), EFUNCCALL) ||
        !(args = funccall->data.funccall.args)) {
        return NULL;
    }

    if (!ENODE_IS((funcref = funccall->data.funccall.funcref), EOBJREF) ||
        !CClass_IsConstructor(funcref->data.objref)) {
        if (expr->data.monadic->data.funccall.functype->functype != type) {
            return NULL;
        }
        if (CABI_GetStructResultArgumentIndex(expr->data.monadic->data.funccall.functype) == 1) {
            args = args->next;
#if OLD_IS(OLD_233)
            CError_ASSERT(1154, args);
#else
            CError_ASSERT(1277, args);
#endif
        }
    }

    if (resultexpr) {
        *resultexpr = args->node;
    }
    return expr->data.monadic;
}
#endif

ENode* CExpr_AdjustFunctionCall(ENode* expr) {
    ENodeList* list;

    switch (expr->data.funccall.functype->functype->type) {
        case TYPECLASS:
            CDecl_CompleteType(expr->data.funccall.functype->functype);
        case TYPESTRUCT:
            if (!expr->data.funccall.functype->functype->size) {
                CError_Error(
                    ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS,
                    expr->data.funccall.functype->functype,
                    0
                );
            }
        default:
            break;
    }

    if (CMach_GetFunctionResultClass(expr->data.funccall.functype)) {
        list = lalloc(sizeof(ENodeList));
        if (IS_TYPE_CLASS(expr->data.funccall.functype->functype)) {
            CDecl_CompleteType(expr->data.funccall.functype->functype);
#if MWCC_PS2_SHARED
            if (CClass_Destructor(TYPE_CLASS(expr->data.funccall.functype->functype)) != NULL) {
#else
            if (CClass_Destructor(TYPE_CLASS(expr->data.funccall.functype->functype))) {
#endif
                list->node = create_temp_node2(expr->rtype);
            } else {
                list->node = create_temp_node(expr->rtype);
            }
        } else {
            list->node = create_temp_node(expr->rtype);
        }
        list->next = expr->data.funccall.args;
        expr->data.funccall.args = list;

        if (expr->data.funccall.funcref->flags & ENODE_FLAG_SOM_ENV_CHECK) {
            expr = CSOM_EnvCheck(expr, list);
        }

        expr = makemonadicnode(expr, EINDIRECT);
        expr->data.monadic->rtype = CDecl_NewPointerType(expr->rtype);
        return expr;
    }

    if (expr->data.funccall.funcref->flags & ENODE_FLAG_SOM_ENV_CHECK) {
        expr = CSOM_EnvCheck(expr, NULL);
    }
    return expr;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (673)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -1474 // b137 asserts
#endif
ENode* funccallexpr(Object* func, ENode* arg1, ENode* arg2, ENode* arg3, ENode* arg4) {
    ENode* expr;
    TypeFunc* tfunc;
    ENodeList* list;

    tfunc = TYPE_FUNC(func->type);
#if MWCCPSP
    CError_ASSERT(2085, IS_TYPE_FUNC(tfunc));
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(1288, IS_TYPE_FUNC(tfunc));
#else
    CError_ASSERT(1411, IS_TYPE_FUNC(tfunc));
#endif
#endif

#if MWCCPS2
    expr = CExpr_NewENode(EFUNCCALL);
#else
#if MWCCPSP || MWCC_OLD_LATE
    expr = CExpr_NewENode(EFUNCCALL);
#else
    expr = lalloc(sizeof(ENode));
    expr->type = EFUNCCALL;
#endif
#endif
    expr->cost = 4;
    expr->rtype = tfunc->functype;
#if MWCC_ARM
    ENode_SetQuals(expr, tfunc->qual);
#else
    expr->flags = tfunc->qual & ENODE_FLAG_QUALS;
#endif
    expr->data.funccall.funcref = create_objectrefnode(func);
    expr->data.funccall.functype = tfunc;

    if (arg1) {
        list = lalloc(sizeof(ENodeList));
        expr->data.funccall.args = list;
        list->node = arg1;
        if (arg2) {
            list->next = lalloc(sizeof(ENodeList));
            list = list->next;
            list->node = arg2;
            if (arg3) {
                list->next = lalloc(sizeof(ENodeList));
                list = list->next;
                list->node = arg3;
                if (arg4) {
                    list->next = lalloc(sizeof(ENodeList));
                    list = list->next;
                    list->node = arg4;
                }
            }
        }
        list->next = NULL;
    } else {
        expr->data.funccall.args = NULL;
    }

    return CExpr_AdjustFunctionCall(expr);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (674)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -1473 // b137 asserts
#endif
ENode* CExpr_FuncCallSix(
    Object* func, ENode* arg1, ENode* arg2, ENode* arg3, ENode* arg4, ENode* arg5, ENode* arg6
) {
    ENode* expr;
    TypeFunc* tfunc;
    ENodeList* list;

    tfunc = TYPE_FUNC(func->type);
#if MWCCPSP
    CError_ASSERT(2135, IS_TYPE_FUNC(tfunc));
#else
    CError_ASSERT(1460, IS_TYPE_FUNC(tfunc));
#endif

#if MWCCPS2
    expr = CExpr_NewENode(EFUNCCALL);
#else
#if MWCCPSP || MWCC_OLD_LATE
    expr = CExpr_NewENode(EFUNCCALL);
#else
    expr = lalloc(sizeof(ENode));
    expr->type = EFUNCCALL;
#endif
#endif
    expr->cost = 4;
    expr->rtype = tfunc->functype;
#if MWCC_ARM
    ENode_SetQuals(expr, tfunc->qual);
#else
    expr->flags = tfunc->qual & ENODE_FLAG_QUALS;
#endif
    expr->data.funccall.funcref = create_objectrefnode(func);
    expr->data.funccall.functype = tfunc;

    list = lalloc(sizeof(ENodeList));
    expr->data.funccall.args = list;
    list->node = arg1;
    list->next = lalloc(sizeof(ENodeList));
    list = list->next;
    list->node = arg2;
    list->next = lalloc(sizeof(ENodeList));
    list = list->next;
    list->node = arg3;
    list->next = lalloc(sizeof(ENodeList));
    list = list->next;
    list->node = arg4;
    list->next = lalloc(sizeof(ENodeList));
    list = list->next;
    list->node = arg5;
    if (arg6) {
        list->next = lalloc(sizeof(ENodeList));
        list = list->next;
        list->node = arg6;
    }
    list->next = NULL;

    return CExpr_AdjustFunctionCall(expr);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

static void CExpr_CalcStdAssign(
    short checkresult,
    ComparisonValues* match,
    Type* t1,
    UInt32 q1,
    Type* t2,
    UInt32 q2,
    Boolean isConversionFunc
) {
    memclrw(match, sizeof(ComparisonValues));
    switch (checkresult) {
        case CheckResult_Exact:
            match->exactMatches++;
            break;
        case CheckResult_Promotion:
            match->promotions++;
            break;
        case CheckResult_Conversion:
            match->conversions++;
            match->conversionWeight += assign_value;
            break;
        default:
#if MWCCPSP
            CError_FATAL(2180);
#else
            CError_FATAL(1504);
#endif
    }

    if (isConversionFunc ||
        (IS_TYPE_POINTER_ONLY(t2) &&
         (IS_TYPE_POINTER_ONLY(t1) || IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(t2))) != 0)) {
        if ((q2 & Q_CONST) == (q1 & Q_CONST)) {
            match->qualifierMatches++;
        }
        if ((q2 & Q_VOLATILE) == (q1 & Q_VOLATILE)) {
            match->qualifierMatches++;
        }
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

void CExpr_MatchCV(Type* t1, UInt32 q1, Type* t2, UInt32 q2, ArgMatch* match) {
    Boolean check_cv;

    if (IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(t2))) {
        t2 = TYPE_POINTER(t2)->target;
        check_cv = TRUE;
    } else {
        check_cv = FALSE;
    }

    while (IS_TYPE_POINTER_ONLY(t2) && IS_TYPE_POINTER_ONLY(t1)) {
        if (check_cv) {
            if ((TYPE_POINTER(t1)->qual & Q_CONST) != (TYPE_POINTER(t2)->qual & Q_CONST)) {
                match->standard.qualifierMatches--;
            }
            if ((TYPE_POINTER(t1)->qual & Q_VOLATILE) != (TYPE_POINTER(t2)->qual & Q_VOLATILE)) {
                match->standard.qualifierMatches--;
            }
        }
        t2 = TYPE_POINTER(t2)->target;
        t1 = TYPE_POINTER(t1)->target;
        check_cv = TRUE;
    }

    if ((q1 & Q_CONST) != (q2 & Q_CONST)) {
        match->standard.qualifierMatches--;
    }
    if ((q1 & Q_VOLATILE) != (q2 & Q_VOLATILE)) {
        match->standard.qualifierMatches--;
    }
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (675)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
Boolean CExpr_MatchAssign(Type* type, UInt32 qual, ENode* expr, ArgMatch* match) {
    switch (assign_check(expr, type, qual, FALSE, FALSE, TRUE)) {
        case CheckResult_NoMatch:
            return FALSE;
        case CheckResult_Exact:
            match->standard.exactMatches++;
            break;
        case CheckResult_Promotion:
            match->standard.promotions++;
            break;
        case CheckResult_Conversion:
            match->standard.conversions++;
            match->standard.conversionWeight += assign_value;
            break;
        case CheckResult_UserConversion:
            match->userconversions++;
            match->userStandard.exactMatches += user_std_match.exactMatches;
            match->userStandard.promotions += user_std_match.promotions;
            match->userStandard.conversions += user_std_match.conversions;
            match->userStandard.conversionWeight += user_std_match.conversionWeight;
            match->userStandard.qualifierMatches += user_std_match.qualifierMatches;
            break;
        default:
#if MWCCPSP
            CError_FATAL(2261);
#else
#if OLD_IS(OLD_233)
            CError_FATAL(1462);
#else
            CError_FATAL(1585);
#endif
#endif
    }

    if (IS_TYPE_POINTER_ONLY(type)) {
#if MWCC_ARM
        CExpr_MatchCV(expr->rtype, ENODE_QUALS(expr), type, qual, match);
#else
        CExpr_MatchCV(expr->rtype, expr->flags & ENODE_FLAG_QUALS, type, qual, match);
#endif
    }

    return TRUE;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

static short CExpr_StdMatchCompare(
    ComparisonValues* a, ComparisonValues* b, Boolean compareQualifiers
) {
    if (a->exactMatches > b->exactMatches) {
        return 1;
    }
    if (a->exactMatches == b->exactMatches) {
        if (a->promotions > b->promotions) {
            return 1;
        }
        if (a->promotions == b->promotions) {
            if (a->conversions > b->conversions) {
                return 1;
            }
            if (a->conversions == b->conversions) {
                if (a->conversionWeight > b->conversionWeight) {
                    return 1;
                }
                if (a->conversionWeight == b->conversionWeight) {
                    if (!compareQualifiers) {
                        return 0;
                    }
                    if (a->qualifierMatches > b->qualifierMatches) {
                        return 1;
                    }
                    if (a->qualifierMatches == b->qualifierMatches) {
                        return 0;
                    }
                }
            }
        }
    }
    return -1;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (675)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
static short CExpr2_MemberPointerConversion(Type* type, ENode* expr, Boolean doConvert) {
    ENode* newnode;
    short depth;

#if MWCCPSP
    newnode = CEXPR_COPYENODE(expr);
#else
#if MWCC_OLD_LATE
    newnode = CExpr_CopyENode(expr);
#else
    newnode = lalloc(sizeof(ENode));
    *newnode = *expr;
#endif
#endif
    if (!IS_TYPE_MEMBERPOINTER(newnode->rtype)) {
#if MWCCPSP
        newnode =
            CExpr_MemberPointerConversion(newnode, TYPE_MEMBER_POINTER(type), doConvert, FALSE);
#else
        newnode = CExpr_MemberPointerConversion(newnode, TYPE_MEMBER_POINTER(type), doConvert);
#endif
        if (iscpp_typeequal(newnode->rtype, type)) {
            if (doConvert) {
                assign_node = newnode;
            }
            return CheckResult_Conversion;
        }
    }

    if (IS_TYPE_MEMBERPOINTER(newnode->rtype)) {
#if MWCCPSP
        CError_ASSERT(2332, IS_TYPE_CLASS(TYPE_MEMBER_POINTER(type)->ty2));
        CError_ASSERT(2333, IS_TYPE_CLASS(TYPE_MEMBER_POINTER(newnode->rtype)->ty2));
#else
        CError_ASSERT(1656, IS_TYPE_CLASS(TYPE_MEMBER_POINTER(type)->ty2));
        CError_ASSERT(1657, IS_TYPE_CLASS(TYPE_MEMBER_POINTER(newnode->rtype)->ty2));
#endif

        if (CClass_IsBaseClass(
                TYPE_CLASS(TYPE_MEMBER_POINTER(type)->ty2),
                TYPE_CLASS(TYPE_MEMBER_POINTER(newnode->rtype)->ty2),
                &depth,
                FALSE,
                FALSE
            )) {
            assign_value = 1000 - depth;
            if (doConvert) {
                assign_node = PointerToMemberCast(
                    newnode, TYPE_MEMBER_POINTER(newnode->rtype), TYPE_MEMBER_POINTER(type), TRUE
                );
            }
            return CheckResult_Conversion;
        }
    }

    return CheckResult_NoMatch;
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

ENode* CExpr_ClassPointerCast(BClassList* cls, ENode* origexpr, Boolean nullcheckflag) {
    ENode* expr;
    ClassList* base;
    Boolean do_nullcheck;
    TypeClass* tclass;
    SInt32 offset;
    ENode* nullexpr;

    expr = origexpr;
    tclass = TYPE_CLASS(cls->type);
    do_nullcheck = FALSE;
#if MWCCPSP
    CError_ASSERT(2367, cls);
#else
    CError_ASSERT(1691, cls);
#endif

    if (!IS_TYPE_POINTER_ONLY(origexpr->rtype)) {
        CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
        return origexpr;
    }

    cls = cls->next;
    while (cls) {
        for (base = tclass->bases; base; base = base->next) {
            if (base->base == TYPE_CLASS(cls->type)) {
                break;
            }
        }

        if (!base) {
            CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
            while (cls->next) {
                cls = cls->next;
            }

            nullexpr = nullnode();
            nullexpr->rtype = CDecl_NewPointerType(cls->type);
            return nullexpr;
        }

        if (base->is_virtual) {
            if (!base->base->sominfo) {
                do_nullcheck = TRUE;
                if ((offset = base->offset) && !canadd(expr, offset)) {
#if MWCCPSP && !MWCC_ARM // b137: unsigned long, as the GameCube compilers
                    expr = makediadicnode(expr, intconstnode(TYPE(&stunsignedint), offset), EADD);
#else
#if MWCC_OLD
                    expr = makediadicnode(expr, intconstnode(TYPE(&stofsulong), offset), EADD);
#else
                    expr = makediadicnode(expr, intconstnode(TYPE(&stunsignedlong), offset), EADD);
#endif
#endif
                    optimizecomm(expr);
                }
                expr->rtype = CDecl_NewPointerType(CDecl_NewPointerType(TYPE(base->base)));
                expr = makemonadicnode(expr, EINDIRECT);
            }
        } else {
            if ((offset = base->offset)) {
                do_nullcheck = TRUE;
                if (!canadd(expr, offset)) {
#if MWCCPSP && !MWCC_ARM // b137: unsigned long, as the GameCube compilers
                    expr = makediadicnode(expr, intconstnode(TYPE(&stunsignedint), offset), EADD);
#else
#if MWCC_OLD
                    expr = makediadicnode(expr, intconstnode(TYPE(&stofsulong), offset), EADD);
#else
                    expr = makediadicnode(expr, intconstnode(TYPE(&stunsignedlong), offset), EADD);
#endif
#endif
                    optimizecomm(expr);
                }
            }
        }

        switch (expr->type) {
            case EPOSTINC:
            case EPOSTDEC:
            case EPREINC:
            case EPREDEC:
                expr = makemonadicnode(expr, ETYPCON);
            default:
                break;
        }

        expr->rtype = CDecl_NewPointerType(TYPE(base->base));
        tclass = TYPE_CLASS(cls->type);
        cls = cls->next;
    }

    if (nullcheckflag && do_nullcheck) {
        expr = do_castnullcheck(expr, origexpr);
    }
    return expr;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

ENode* CExpr_GetClassAccessNode(
    BClassList* a, BClassList* b, ENode* expr, Object* obj, AccessType access, Boolean checkAccess
) {
    TypeClass* tclass;

    if (!expr) {
        if (!cscope_currentfunc ||
            !cscope_currentclass ||
            !cscope_is_member_func ||
            !(expr = CClass_CreateThisSelfExpr())) {
            CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
            return NULL;
        }
        expr = makemonadicnode(expr, EINDIRECT);
        expr->rtype = TYPE(cscope_currentclass);
    }

    CError_ASSERT(1786, a);
    CError_ASSERT(1787, IS_TYPE_CLASS(expr->rtype));

    tclass = TYPE_CLASS(expr->rtype);
    a = CScope_GetClassAccessPath(a, tclass);
    if (!a || a->type != TYPE(tclass)) {
        CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
        return NULL;
    }

    if (checkAccess) {
        CClass_CheckPathAccess(a, obj, access);
    }

    if (!TYPE_CLASS(a->type)->sominfo) {
        if (b) {
            a = CClass_AppendPath(a, b);
        }

        if (!ENODE_IS(expr, EINDIRECT)) {
            expr = CExpr_LValue(expr, FALSE, FALSE);
        }

        if (ENODE_IS(expr, EINDIRECT)) {
            expr->data.monadic->flags = expr->flags;
            expr = expr->data.monadic;
            switch (expr->type) {
                case EPOSTINC:
                case EPOSTDEC:
                case EPREINC:
                case EPREDEC:
                    expr = makemonadicnode(expr, ETYPCON);
                default:
                    break;
            }
            expr = makemonadicnode(CExpr_ClassPointerCast(a, expr, FALSE), EINDIRECT);
            expr->rtype = TYPE(tclass);
        }
    }

    return expr;
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
static short std_assign_check_overload(
    NameSpaceObjectList* list, TemplArg* templargs, Type* type, Boolean doConvert
) {
    ENode* expr;
    Object* used_obj;
    Object* obj;
    TemplFuncInstance* instance;
    Boolean is_ambig;
    Boolean found_non_template_func;

    if (!IS_TYPE_POINTER_ONLY(type) || !IS_TYPE_FUNC(TYPE_POINTER(type)->target)) {
        return CheckResult_NoMatch;
    }

    used_obj = NULL;
    type = TYPE_POINTER(type)->target;
    found_non_template_func = FALSE;
    is_ambig = FALSE;
    for (; list; list = list->next) {
        obj = OBJECT(list->object);
        if (obj->otype != OT_OBJECT) {
            continue;
        }

        if (IS_TYPE_FUNC(obj->type) && (TYPE_FUNC(obj->type)->flags & FUNC_IS_TEMPL)) {
            if (!found_non_template_func && CTempl_CanDeduceFunc(obj, TYPE_FUNC(type), templargs)) {
                instance = CTempl_DeduceFunc(obj, TYPE_FUNC(type), templargs, NULL, FALSE);
#if MWCCPSP
                CError_ASSERT(2539, instance);
#else
                CError_ASSERT(1861, instance);
#endif
                if (is_typesame(instance->object->type, type)) {
                    if (used_obj && used_obj != instance->object) {
                        is_ambig = TRUE;
                    } else {
                        used_obj = instance->object;
                    }
                }
            }
        } else {
            if (is_typesame(obj->type, type)) {
                if (used_obj && found_non_template_func) {
                    Object* cmp1;
                    Object* cmp2;
                    cmp1 = obj;
                    if (obj->datatype == DALIAS) {
                        cmp1 = obj->u.alias.object;
                    }
                    cmp2 = used_obj;
                    if (used_obj->datatype == DALIAS) {
                        cmp2 = used_obj->u.alias.object;
                    }
                    if (cmp1 != cmp2) {
                        is_ambig = TRUE;
                    }
                } else {
                    is_ambig = FALSE;
                    used_obj = obj;
                }
                found_non_template_func = TRUE;
            }
        }
    }

    if (used_obj) {
        if (doConvert) {
            if (is_ambig) {
                CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
            }
            if (used_obj->sclass == TK_TYPEDEF) {
                CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
                expr = intconstnode(TYPE(&void_ptr), 0);
            } else {
#if MWCCPSP || MWCC_OLD_LATE
                expr = CExpr_NewENode(EOBJREF);
#else
                expr = CExpr_NewENode(EOBJREF);
#endif
                expr->data.objref = used_obj;
                expr->rtype = CDecl_NewPointerType(used_obj->type);
                if (!IS_TYPE_FUNC(used_obj->type)) {
#if MWCC_ARM
                    ENode_SetQuals(expr, used_obj->qual);
#else
                    expr->flags = used_obj->qual & ENODE_FLAG_QUALS;
#endif
                }
                used_obj->flags |= OBJECT_USED;
            }
            assign_node = expr;
            expr->rtype = CDecl_NewPointerType(used_obj->type);
#if MWCC_ARM
            ENode_SetQuals(expr, obj->qual);
#else
            expr->flags = obj->qual & ENODE_FLAG_QUALS;
#endif
            used_obj->flags |= OBJECT_USED;
            if (used_obj->datatype == DINLINEFUNC) {
                CError_Error(ERR_ILLEGAL_USE_INLINE_FUNCTION);
            }
        }
        return CheckResult_Exact;
    } else {
        return CheckResult_NoMatch;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

ENode* CExpr_ConvertToBool(ENode* expr, Boolean isExplicit) {
    if (IS_TYPE_MEMBERPOINTER(expr->rtype)) {
        expr = CExpr_ConvertToCondition(expr);
    }

    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEENUM:
        case TYPEPOINTER:
            if (IS_TYPE_ENUM(expr->rtype)) {
                expr = forceintegral(expr);
            }
            switch (expr->type) {
                case EINTCONST:
                    CInt64_SetLong(&expr->data.intval, !CInt64_IsZero(&expr->data.intval));
                    break;
                case EFLOATCONST:
                    CInt64_SetLong(&expr->data.intval, !CMach_FloatIsZero(expr->data.floatval));
                    expr->type = EINTCONST;
                    break;
                default:
                    expr = makemonadicnode(expr, ELOGNOT);
                    expr->rtype = TYPE(&stbool);
                    expr = makemonadicnode(expr, ELOGNOT);
            }
            break;
        default:
            CError_Error(
                isExplicit ? ERR_ILLEGAL_EXPLICIT_CONVERSION_FROM
                           : ERR_ILLEGAL_IMPLICIT_CONVERSION_FROM,
                expr->rtype,
#if MWCC_ARM
                ENODE_QUALS(expr),
#else
                expr->flags & ENODE_FLAG_QUALS,
#endif
                &stbool,
                0
            );
            expr = nullnode();
    }

    expr->rtype = TYPE(&stbool);
    return expr;
}

static short std_assign_check(ENode* expr, Type* type, Boolean doConvert, Boolean checkAccess) {
    short result;
    TypePointer* ptr1;
    TypePointer* ptr2;

    if (copts.cplusplus) {
        illegalimplicitconversion = FALSE;

        if ((result = iscpp_typeequal(expr->rtype, type))) {
            assign_node = expr;
            if (result == -1) {
                assign_value = 1;
                return CheckResult_Conversion;
            } else {
                return CheckResult_Exact;
            }
        }

        if (doConvert && illegalimplicitconversion) {
            CError_Error(
                ERR_ILLEGAL_IMPLICIT_CONVERSION_FROM,
                expr->rtype,
#if MWCC_ARM
                ENODE_QUALS(expr),
#else
                expr->flags & ENODE_FLAG_QUALS,
#endif
                type,
                0
            );
            return CheckResult_NoMatch;
        }
    } else {
        if (is_typeequal(expr->rtype, type)) {
            assign_node = expr;
            return CheckResult_Exact;
        }
    }

    if (type == TYPE(&stbool)) {
        switch (expr->rtype->type) {
            case TYPEPOINTER:
            case TYPEMEMBERPOINTER:
                assign_value = 0;
            case TYPEINT:
            case TYPEFLOAT:
            case TYPEENUM:
                if (doConvert) {
                    assign_node = CExpr_ConvertToBool(expr, FALSE);
                }
                return CheckResult_Conversion;
            default:
                return CheckResult_NoMatch;
        }
    }

    if (IS_TYPE_ENUM(expr->rtype) && (IS_TYPE_INT(type) || IS_TYPE_FLOAT(type))) {
        result = CheckResult_Conversion;
        if (IS_TYPE_INT(type)) {
            if (TYPE_ENUM(expr->rtype)->enumtype == type) {
                result = CheckResult_Promotion;
            } else if (TYPE_INTEGRAL(TYPE_ENUM(expr->rtype)->enumtype)->integral < IT_INT) {
                switch (TYPE_INTEGRAL(type)->integral) {
                    case IT_INT:
                        if (expr->rtype->size < stsignedint.size ||
                            TYPE_ENUM(expr->rtype)->enumtype == TYPE(&stsignedshort)) {
                            result = CheckResult_Promotion;
                        }
                        break;
                    case IT_UINT:
                        if (expr->rtype->size >= stsignedint.size &&
                            TYPE_ENUM(expr->rtype)->enumtype != TYPE(&stsignedshort)) {
                            result = CheckResult_Promotion;
                        }
                        break;
                }
            }
        }
        if (doConvert) {
            expr->rtype = TYPE_ENUM(expr->rtype)->enumtype;
            assign_node = promote(expr, type);
        }
        return result;
    }

    if (IS_TYPE_INT(expr->rtype) && (IS_TYPE_INT(type) || IS_TYPE_FLOAT(type))) {
        result = CheckResult_Conversion;
        if (TYPE_INTEGRAL(expr->rtype)->integral <= IT_INT) {
            if (type == TYPE(&stsignedint) || type == TYPE(&stunsignedint)) {
                switch (TYPE_INTEGRAL(type)->integral) {
                    case IT_INT:
                        if (expr->rtype->size < stsignedint.size ||
                            type != TYPE(&stunsignedshort)) {
                            result = CheckResult_Promotion;
                        }
                        break;
                    case IT_UINT:
                        if (expr->rtype->size == stsignedint.size &&
                            type == TYPE(&stunsignedshort)) {
                            result = CheckResult_Promotion;
                        }
                        break;
                }
            }
        }

        if (doConvert && type != expr->rtype) {
            assign_node = promote(expr, type);
        } else {
            assign_node = expr;
        }
        return result;
    }

    if (IS_TYPE_FLOAT(expr->rtype) && (IS_TYPE_INT(type) || IS_TYPE_FLOAT(type))) {
        if (type == TYPE(&stdouble) &&
            (expr->rtype == TYPE(&stfloat) || expr->rtype == TYPE(&stshortdouble))) {
            result = CheckResult_Promotion;
        } else {
            result = CheckResult_Conversion;
        }

        if (doConvert && (!IS_TYPE_FLOAT(type) || type->size != expr->rtype->size)) {
            assign_node = promote(expr, type);
        } else {
            assign_node = expr;
        }
        return result;
    }

    if (IS_TYPE_POINTER_ONLY(type)) {
        if (ENODE_IS(expr, EINTCONST) &&
            CInt64_IsZero(&expr->data.intval) &&
            (IS_TYPE_INT(expr->rtype) || (!copts.cplusplus && IS_TYPE_ENUM(expr->rtype)))) {
            if (doConvert) {
#if MWCCPSP || MWCC_OLD_LATE
                expr->rtype = TYPE(&stunsignedint);
#else
                expr->rtype = TYPE(&stunsignedlong);
#endif
            }
            assign_node = expr;
            return CheckResult_Conversion;
        }
        if (ENODE_IS(expr, EOBJLIST)) {
            return std_assign_check_overload(
                expr->data.objlist.list, expr->data.objlist.templargs, type, doConvert
            );
        }
        if (IS_TYPE_POINTER_ONLY(expr->rtype)) {
            if (ENODE_IS(expr, EOBJREF) &&
                IS_TYPE_FUNC(expr->data.objref->type) &&
                (TYPE_FUNC(expr->data.objref->type)->flags & FUNC_IS_TEMPL)) {
                NameSpaceObjectList list;
                list.next = NULL;
                list.object = OBJ_BASE(expr->data.objref);
                return std_assign_check_overload(&list, NULL, type, doConvert);
            }
#if MWCCPSP
            if (COPTS_GONE(objective_c) && CObjC_IsCompatibleType(expr->rtype, type)) {
#else
#if MWCC_OLD
            if (COPTS_X.objective_c && CObjC_IsCompatibleType(expr->rtype, type)) {
#else
            if (copts.objective_c && CObjC_IsCompatibleType(expr->rtype, type)) {
#endif
#endif
                assign_value = 1;
                return CheckResult_Conversion;
            }
            ptr1 = TYPE_POINTER(expr->rtype);
            ptr2 = TYPE_POINTER(type);
            if (IS_TYPE_CLASS(ptr1->target) && IS_TYPE_CLASS(ptr2->target)) {
                short depth;
                Boolean isambig;
                BClassList* path;
                path = CClass_GetBasePath(
                    TYPE_CLASS(ptr1->target), TYPE_CLASS(ptr2->target), &depth, &isambig
                );
                if (path) {
                    assign_value = 1000 - depth;
                    if (doConvert) {
                        if (isambig) {
                            CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                        }
                        if (checkAccess) {
                            CClass_CheckPathAccess(path, NULL, ACCESSPUBLIC);
                        }
                        assign_node = CExpr_ClassPointerCast(path, expr, TRUE);
                    }
                    return CheckResult_Conversion;
                } else {
                    if (doConvert) {
                        if (isambig) {
                            CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                        } else {
                            CError_Error(
                                ERR_CANNOT_CONVERT,
                                expr->rtype,
#if MWCC_ARM
                                ENODE_QUALS(expr),
#else
                                expr->flags & ENODE_FLAG_QUALS,
#endif
                                type,
                                0
                            );
                        }
                    }
                    return CheckResult_NoMatch;
                }
            }
        }
    }

    if (IS_TYPE_MEMBERPOINTER(type) && !IS_TYPE_CLASS(expr->rtype)) {
        return CExpr2_MemberPointerConversion(type, expr, doConvert);
    }

    if (IS_TYPE_CLASS(expr->rtype) && IS_TYPE_CLASS(type)) {
        short depth;
        Boolean isambig;
        BClassList* path;
        path = CClass_GetBasePath(TYPE_CLASS(expr->rtype), TYPE_CLASS(type), &depth, &isambig);
        if (path) {
            assign_value = 1000 - depth;
            if (doConvert) {
                if (isambig) {
                    CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
                }
                CClass_CheckPathAccess(path, NULL, ACCESSPUBLIC);
                assign_node = getnodeaddress(expr, FALSE);
                assign_node = CExpr_ClassPointerCast(path, assign_node, FALSE);
                assign_node = makemonadicnode(assign_node, EINDIRECT);
                assign_node->rtype = type;
            }
            return CheckResult_Conversion;
        }
    }

    if (IS_TYPE_ENUM(type)) {
        switch (expr->rtype->type) {
            case TYPEINT:
            case TYPEFLOAT:
            case TYPEENUM:
                if (!copts.cplusplus) {
                    if (doConvert) {
                        if (copts.pedantic) {
                            CError_Warning(
                                ERR_ILLEGAL_IMPLICIT_ENUM_CONVERSION_FROM,
                                expr->rtype,
#if MWCC_ARM
                                ENODE_QUALS(expr),
#else
                                expr->flags & ENODE_FLAG_QUALS,
#endif
                                type,
                                0
                            );
                        }
                        assign_node = do_typecast(expr, type, 0);
                        assign_node->flags = expr->flags;
                    }
                    return CheckResult_Promotion;
                } else {
                    if (doConvert) {
                        CError_Error(
                            ERR_ILLEGAL_IMPLICIT_ENUM_CONVERSION_FROM,
                            expr->rtype,
#if MWCC_ARM
                            ENODE_QUALS(expr),
#else
                            expr->flags & ENODE_FLAG_QUALS,
#endif
                            type,
                            0
                        );
                    }
                }
            default:
                break;
        }
    }

#if MWCCPSP || !MWCCPSP
    // the back end's check is for AltiVec vectors, which the PSP lacks (the
    // b69 line too: b69 0x4F0CD0, b52 0x4E65F0)
    return CheckResult_NoMatch;
#else
    return CodeGen_AssignCheck(expr, type, doConvert, checkAccess);
#endif
}

static short is_compatible_conversion(Type* a, Type* b) {
    if (IS_TYPE_REFERENCE(a)) {
        a = TYPE_POINTER(a)->target;
    }
    if (IS_TYPE_REFERENCE(b)) {
        b = TYPE_POINTER(b)->target;
    }
    return iscpp_typeequal(b, a);
}

static void CExpr_ConIteratorInit(ConIterator* iter) {
    ClassList* base;
    ConIteratorList* list;
    ConIterator* subiter;

    for (base = iter->tclass->bases; base; base = base->next) {
        if (base->base->flags & CLASS_IS_CONVERTIBLE) {
            subiter = galloc(sizeof(ConIterator));
            memclrw(subiter, sizeof(ConIterator));
            subiter->parent = iter;
            subiter->tclass = base->base;
            CExpr_ConIteratorInit(subiter);

            list = galloc(sizeof(ConIteratorList));
            memclrw(list, sizeof(ConIteratorList));
            list->iter = subiter;
            list->next = iter->children;
            iter->children = list;
        }
    }
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-16)
#endif
void CExpr_ConversionIteratorInit(ConversionIterator* iter, TypeClass* tclass) {
    memclrw(iter, sizeof(ConversionIterator));
    if (tclass->flags & CLASS_IS_CONVERTIBLE) {
        iter->coniter = &iter->myconiter;
        iter->myconiter.tclass = tclass;
        CExpr_ConIteratorInit(&iter->myconiter);
        CScope_InitObjectIterator(&iter->objiter, tclass->nspace);
    }
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

static inline Boolean CExpr_ConversionIteratorIsHidden(ConIterator* iter, TypeFunc* tfunc) {
    CScopeObjectIterator objiter;
    ObjBase* obj;
    TypeFunc* objtfunc;

    while (iter) {
        CScope_InitObjectIterator(&objiter, iter->tclass->nspace);
        while (1) {
            if (!(obj = CScope_NextObjectIteratorObject(&objiter))) {
                break;
            }

            objtfunc = TYPE_FUNC(OBJECT(obj)->type);
            if (IS_TYPE_FUNC(objtfunc) &&
                (TYPE_FUNC(OBJECT(obj)->type)->flags & FUNC_CONVERSION) &&
                is_compatible_conversion(tfunc->functype, objtfunc->functype) &&
                (tfunc->args->qual & Q_CONST) == (objtfunc->args->qual & Q_CONST) &&
                (tfunc->qual & Q_CONST) == (objtfunc->qual & Q_CONST)) {
                return TRUE;
            }
        }
        iter = iter->parent;
    }

    return FALSE;
}

#if MWCC_PS2_SHARED && !MWCC_OLD
// mwccps2 (b198 0x00535AE0, b210): the same walk as two while loops (the PS2 b198 decompilation's)
Object* CExpr_ConversionIteratorNext(ConversionIterator* iter) {
    ConIterator* ci;
    Object* obj;

    ci = iter->coniter;
    if (!ci) {
        return NULL;
    }

    while (1) {
        if ((obj = OBJECT(CScope_NextObjectIteratorObject(&iter->objiter))) != NULL) {
            if (IS_TYPE_FUNC(obj->type) &&
                (TYPE_FUNC(obj->type)->flags & FUNC_CONVERSION) &&
                !CExpr_ConversionIteratorIsHidden(ci->parent, TYPE_FUNC(obj->type))) {
                return obj;
            }
            continue;
        }

        while (1) {
            if (ci->children) {
                iter->coniter = ci->children->iter;
                ci->children = ci->children->next;
                ci = iter->coniter;
                CScope_InitObjectIterator(&iter->objiter, ci->tclass->nspace);
                break;
            }
            if (!(ci = ci->parent)) {
                return NULL;
            }
        }
    }
}
#else
Object* CExpr_ConversionIteratorNext(ConversionIterator* iter) {
    ConIterator* ci;
    Object* obj;

    ci = iter->coniter;
    if (!ci) {
        return NULL;
    }

restart:
    if ((obj = OBJECT(CScope_NextObjectIteratorObject(&iter->objiter)))) {
        if (IS_TYPE_FUNC(obj->type) &&
            (TYPE_FUNC(obj->type)->flags & FUNC_CONVERSION) &&
            !CExpr_ConversionIteratorIsHidden(ci->parent, TYPE_FUNC(obj->type))) {
            return obj;
        }
        goto restart;
    }

    do {
        if (ci->children) {
            iter->coniter = ci->children->iter;
            ci->children = ci->children->next;
            ci = iter->coniter;
            CScope_InitObjectIterator(&iter->objiter, ci->tclass->nspace);
            goto restart;
        }
    } while ((ci = ci->parent));

    return NULL;
}
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
short user_assign_check(
    ENode* expr,
    Type* type,
    UInt32 qual,
    Boolean diagnose,
    Boolean allowExplicit,
    Boolean checkAccess
) {
    Object* best_ctor;
    Object* best_conv;
    ENode* ctor_arg;
    Boolean found_conv;
    Boolean found_ctor;
    Boolean is_ambig;
    short best_cv_matches;
    TypeFunc* ctor_tfunc;
    Type* argtype;
    Object* ctor;
    NameSpaceObjectList* ctors;
    Object* conv;
    ENode* convresult;
    short cv_matches;
    TypeFunc* conv_tfunc;
    ENodeList* conv_args;
    ENodeList* ctor_args;
    ENode* conv_ref;
    TypeMemberFunc* conv_tmethod;
    short result;
    FuncArg* arg;
    ConversionIterator iter;
    ComparisonValues stdmatch;
    ComparisonValues ctor_match;
    ComparisonValues match;
    BClassList path;
    int chk;
    UInt32 is_const;
    UInt32 is_volatile;

#if MWCCPSP
    CError_ASSERT(3066, copts.old_argmatch);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(2378, COPTS_T.old_argmatch);
#else
    CError_ASSERT(2378, copts.old_argmatch);
#endif
#endif

    memclrw(&stdmatch, sizeof(ComparisonValues));
    found_conv = FALSE;
    is_ambig = FALSE;
    found_ctor = FALSE;

    if (!type->size) {
        CDecl_CompleteType(type);
    }
    if (!expr->rtype->size) {
        CDecl_CompleteType(expr->rtype);
    }

    if (IS_TYPE_CLASS(argtype = expr->rtype)) {
        best_cv_matches = 0;
        CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(argtype));
        while ((conv = CExpr_ConversionIteratorNext(&iter))) {
            conv_tfunc = TYPE_FUNC(conv->type);
            convresult = CExpr_NewENode(ETEMP);
            convresult->rtype = conv_tfunc->functype;
            if (IS_TYPE_REFERENCE(convresult->rtype)) {
                convresult->rtype = TYPE_POINTER(convresult->rtype)->target;
                if (!CParser_IsConst(convresult->rtype, conv_tfunc->qual)) {
                    convresult = makemonadicnode(convresult, EINDIRECT);
                    convresult->data.monadic->rtype = TYPE(&void_ptr);
                    convresult = makemonadicnode(convresult, EINDIRECT);
                    convresult->data.monadic->rtype = TYPE(&void_ptr);
                }
            }
            if ((result = std_assign_check(convresult, type, FALSE, checkAccess))) {
                CExpr_CalcStdAssign(
                    result, &match, conv_tfunc->functype, conv_tfunc->qual, type, qual, TRUE
                );
#if MWCCPSP
                CError_ASSERT(3107, (arg = conv_tfunc->args) && IS_TYPE_POINTER_ONLY(arg->type));
#else
                CError_ASSERT(2419, (arg = conv_tfunc->args) && IS_TYPE_POINTER_ONLY(arg->type));
#endif
                chk = expr->flags;
                if (!(is_const = (conv_tfunc->args->qual & Q_CONST)) && (chk & Q_CONST) != 0) {
                    continue;
                }
                if (!(is_volatile = (conv_tfunc->args->qual & Q_VOLATILE)) &&
                    (chk & Q_VOLATILE) != 0) {
                    continue;
                }

                cv_matches = 0;
                if (is_const == (chk & Q_CONST)) {
                    cv_matches++;
                }
                if (is_volatile == (chk & Q_VOLATILE)) {
                    cv_matches++;
                }
                switch (CExpr_StdMatchCompare(&match, &stdmatch, TRUE)) {
                    case -1:
                        continue;
                    case 0:
                        if (best_conv == conv) {
                            continue;
                        }
                        if (cv_matches < best_cv_matches) {
                            continue;
                        }
                        if (cv_matches != best_cv_matches) {
                            break;
                        }
                        is_ambig = TRUE;
                        continue;
                }
                best_conv = conv;
                stdmatch = match;
                found_conv = TRUE;
                is_ambig = FALSE;
                best_cv_matches = cv_matches;
            }
        }
    }

    if (IS_TYPE_CLASS(type) && (ctors = CClass_Constructor(TYPE_CLASS(type)))) {
        memclrw(&ctor_match, sizeof(ComparisonValues));
        for (; ctors; ctors = ctors->next) {
            ctor = OBJECT(ctors->object);
            if (ctor->otype != OT_OBJECT) {
                continue;
            }
            ctor_tfunc = TYPE_FUNC(ctor->type);
            if (!IS_TYPE_FUNC(ctor_tfunc)) {
                continue;
            }
            if (!allowExplicit && (ctor->qual & Q_EXPLICIT)) {
                continue;
            }
            if (!ctor_tfunc->args) {
                continue;
            }
            if (!(arg = ctor_tfunc->args->next)) {
                continue;
            }
            if ((TYPE_CLASS(type)->flags & CLASS_HAS_VBASES) && !(arg = arg->next)) {
                continue;
            }
            if (arg == &elipsis) {
                continue;
            }
            if (arg->next && !arg->next->dexpr && arg->next != &elipsis) {
                continue;
            }

            argtype = arg->type;
            if (IS_TYPE_REFERENCE(argtype)) {
                argtype = TYPE_POINTER(argtype)->target;
                if (!CParser_IsConst(argtype, arg->qual) && !CExpr_IsLValue(expr)) {
                    continue;
                }
            }

            if ((result = std_assign_check(expr, argtype, FALSE, checkAccess))) {
                CExpr_CalcStdAssign(
                    result, &match, ctor_tfunc->functype, ctor_tfunc->qual, type, qual, FALSE
                );
                switch (CExpr_StdMatchCompare(&match, &ctor_match, TRUE)) {
                    case -1:
                    case 0:
                        continue;
                }
                ctor_arg = expr;
                ctor_match = match;
                found_ctor = TRUE;
                best_ctor = ctor;
            }
        }

        if (found_ctor) {
            if (found_conv) {
                switch (CExpr_StdMatchCompare(&stdmatch, &ctor_match, TRUE)) {
                    case -1:
                        stdmatch = ctor_match;
                        found_conv = FALSE;
                        break;
                    case 0:
                        is_ambig = TRUE;
                        break;
                }
            } else {
                stdmatch = ctor_match;
            }
        }
    }

    if (is_ambig && diagnose) {
        CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
    }

    if (found_conv || found_ctor) {
        if (diagnose) {
            if (found_conv) {
                conv_tmethod = TYPE_METHOD(best_conv->type);
#if MWCCPSP
                CError_ASSERT(3225, conv_tmethod->flags & FUNC_METHOD);
#else
                CError_ASSERT(2537, conv_tmethod->flags & FUNC_METHOD);
#endif
                conv_ref = create_objectrefnode(best_conv);
                best_conv->flags |= OBJECT_USED;
                conv_args = lalloc(sizeof(ENodeList));
                conv_args->next = NULL;
                expr = getnodeaddress(expr, FALSE);
                conv_args->node = CExpr_AssignmentPromotion(
                    expr, CDecl_NewPointerType(TYPE(conv_tmethod->theclass)), expr->flags, FALSE
                );

#if MWCCPSP || MWCC_OLD_LATE
                expr = CExpr_NewENode(EFUNCCALL);
#else
                expr = lalloc(sizeof(ENode));
                expr->type = EFUNCCALL;
#endif
                expr->cost = 4;
                expr->rtype = conv_tmethod->functype;
#if MWCC_ARM
                ENode_SetQuals(expr, conv_tmethod->qual);
#else
                expr->flags = conv_tmethod->qual & ENODE_FLAG_QUALS;
#endif
                expr->data.funccall.funcref = conv_ref;
                expr->data.funccall.args = conv_args;
                expr->data.funccall.functype = TYPE_FUNC(best_conv->type);
                assign_node = checkreference(CExpr_AdjustFunctionCall(expr));
                if (assign_node->rtype != type) {
                    assign_node = CExpr_AssignmentPromotion(assign_node, type, qual, TRUE);
                }
                if (!IS_TYPE_REFERENCE(conv_tmethod->functype)) {
                    temp_reference_init = TRUE;
                }
            } else {
                ctor_args = lalloc(sizeof(ENodeList));
                ctor_args->next = NULL;
                ctor_args->node = ctor_arg;
                if (TYPE_CLASS(type)->flags & CLASS_HAS_VBASES) {
                    ctor_args->next = lalloc(sizeof(ENodeList));
                    ctor_args->next->node = ctor_arg;
                    ctor_args->next->next = NULL;
                    ctor_args->node = intconstnode(TYPE(&stsignedshort), 1);
                }
                path.next = NULL;
                path.type = type;
                assign_node = makemonadicnode(create_temp_node(type), EINDIRECT);
                assign_node->rtype = type;
                assign_node = CExpr_GenericFuncCall(
                    &path, assign_node, FALSE, best_ctor, NULL, NULL, ctor_args, FALSE, FALSE, TRUE
                );
                if (ENODE_IS2(assign_node, EFUNCCALL, EFUNCCALLP)) {
                    assign_node->rtype = CDecl_NewPointerType(type);
                    assign_node = makemonadicnode(assign_node, EINDIRECT);
                    assign_node->rtype = type;
                }
                temp_reference_init = TRUE;
            }
        }

        user_std_match = stdmatch;
        return CheckResult_UserConversion;
    } else {
        if (diagnose) {
            CError_Error(
#if MWCC_ARM
                ERR_CANNOT_CONVERT, expr->rtype, ENODE_QUALS(expr), type, qual
#else
                ERR_CANNOT_CONVERT, expr->rtype, expr->flags & ENODE_FLAG_QUALS, type, qual
#endif
            );
        }
        return CheckResult_NoMatch;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

ENode* CExpr_ConvertToCondition(ENode* expr) {
    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEPOINTER:
            return expr;
        case TYPEENUM:
            expr->rtype = TYPE_ENUM(expr->rtype)->enumtype;
            return expr;
        case TYPEMEMBERPOINTER:
            return memberpointercompare(ENOTEQU, expr, nullnode());
        case TYPECLASS:
            return CExpr_Convert(expr, TYPE(&stbool), 0, FALSE, TRUE);
        default:
#if MWCC_ARM
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, ENODE_QUALS(expr));
#else
            CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
            return nullnode();
    }
}

ENode* CExpr_ConvertToIntegral(ENode* expr) {
    ConversionIterator iter;
    Type* found;
    Object* obj;

    switch (expr->rtype->type) {
        case TYPEINT:
        case TYPEENUM:
            return integralpromote(expr);
        case TYPECLASS:
            CDecl_CompleteType(expr->rtype);
            found = NULL;
            CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(expr->rtype));
            while ((obj = CExpr_ConversionIteratorNext(&iter))) {
                if (IS_TYPE_INT_OR_ENUM(TYPE_FUNC(obj->type)->functype)) {
                    if (found) {
                        CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                        break;
                    }
                    found = TYPE_FUNC(obj->type)->functype;
                }
            }
            if (found) {
                return integralpromote(CExpr_Convert(expr, found, 0, FALSE, TRUE));
            }
            break;
        default:
            break;
    }

#if MWCC_ARM
    CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, ENODE_QUALS(expr));
#else
    CError_Error(ERR_ILLEGAL_OPERAND_TYPE, expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
    return nullnode();
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
void CExpr_CheckArithmConversion(ENode* expr, Type* type) {
    CInt64 val;

    if (expr->rtype == type) {
        return;
    }
    if (expr->rtype == TYPE(&stbool)) {
        return;
    }

    if (IS_TYPE_INT(expr->rtype)) {
        if (IS_TYPE_FLOAT(type)) {
            return;
        }
#if OLD_IS(OLD_233)
        CError_ASSERT(2616, IS_TYPE_INT(type));
#else
        CError_ASSERT(2772, IS_TYPE_INT(type));
#endif

        if (type->size > expr->rtype->size) {
            return;
        }
        if (type->size == expr->rtype->size && is_unsigned(type) == is_unsigned(expr->rtype)) {
            return;
        }

        switch (expr->type) {
            case EINTCONST:
                if (!CInt64_IsNegative(&expr->data.intval) ||
                    is_unsigned(expr->rtype) ||
                    !is_unsigned(type)) {
                    val = CExpr_IntConstConvert(type, expr->rtype, expr->data.intval);
                    val = CExpr_IntConstConvert(expr->rtype, type, val);
                    if (CInt64_Equal(val, expr->data.intval)) {
                        return;
                    }
                }
                break;
            case ELOGNOT:
            case ELESS:
            case EGREATER:
            case ELESSEQU:
            case EGREATEREQU:
            case EEQU:
            case ENOTEQU:
            case ELAND:
            case ELOR:
                return;
            default:
                break;
        }
    } else {
        if (IS_TYPE_FLOAT(type) && type->size >= expr->rtype->size) {
            return;
        }
    }

    CError_Warning(ERR_IMPLICIT_ARITHMETIC_CONVERSION_FROM, expr->rtype, 0, type, 0);
}

ENode* get_address_of_temp_copy(ENode* expr, Boolean copyConstant) {
    char buf[64];
    ENode* result;
    Object* obj;
    Type* innertype;

    if (copyConstant) {
        if (ENODE_IS2(expr, EINTCONST, EFLOATCONST)) {
            obj = CParser_NewCompilerDefDataObject();
            obj->type = expr->rtype;
            obj->name = CParser_GetUniqueName();
            obj->sclass = TK_STATIC;
            if (ENODE_IS(expr, EINTCONST)) {
                innertype = expr->rtype;
                switch (innertype->type) {
                    case TYPEINT:
                        break;
                    case TYPEENUM:
                        innertype = TYPE_ENUM(innertype)->enumtype;
                        break;
                    case TYPEPOINTER:
#if MWCCPSP
                        innertype = TYPE_UNSIGNED_OFFSET;
#else
#if MWCC_OLD
                        innertype = TYPE(&stofsulong);
#else
                        innertype = TYPE(&stunsignedlong);
#endif
#endif
                        break;
                    default:
                        CError_FATAL(2857);
                }
                CMach_InitIntMem(innertype, expr->data.intval, buf);
            } else {
                CMach_InitFloatMem(expr->rtype, expr->data.floatval, buf);
            }
            CInit_DeclareData(obj, buf, NULL, obj->type->size);
            return create_objectrefnode(obj);
        }

        if (cinit_tempnodefunc == NULL) {
            result = CExpr_NewETEMPNode(expr->rtype, TRUE);
        } else {
            result = cinit_tempnodefunc(expr->rtype, FALSE);
        }
        result = makemonadicnode(result, EINDIRECT);
        result->rtype = TYPE_POINTER(result->rtype)->target;
#if MWCC_OLD
        result = makecommaexpression(makediadicnode(result, expr, EASS), result->data.monadic);
        return result;
#else
        return makecommaexpression(makediadicnode(result, expr, EASS), result->data.monadic);
#endif
    } else {
        result = nullnode();
        CInt64_SetLong(&result->data.intval, -1);
        result->rtype = CDecl_NewPointerType(expr->rtype);
        return result;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

short assign_check(
    ENode* expr,
    Type* type,
    UInt32 qual,
    Boolean doConvert,
    Boolean allowExplicit,
    Boolean checkAccess
) {
    Type* type2;
    Boolean is_reference;
    Boolean is_array;
    short result;

    assign_value = 1000;
    is_reference = FALSE;
    is_array = FALSE;
    temp_reference_init = FALSE;

    type2 = type;
    if (IS_TYPE_REFERENCE(type) && !IS_TYPE_FUNC(TYPE_POINTER(type)->target)) {
        type2 = TYPE_POINTER(type)->target;
        is_reference = TRUE;
    }

    assign_node = expr;
    if (IS_TYPE_ARRAY(type2)) {
        is_array = TRUE;
        type2 = CDecl_NewPointerType(TYPE_POINTER(type2)->target);
    }

    if (!type2->size) {
        CDecl_CompleteType(type2);
        if (!type2->size && !is_reference) {
            if (doConvert) {
                if (IS_TYPE_CLASS(type2)) {
                    CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, type2, 0);
                } else {
                    CError_Error(
#if MWCC_ARM
                        ERR_CANNOT_CONVERT, expr->rtype, ENODE_QUALS(expr), type2, qual
#else
                        ERR_CANNOT_CONVERT, expr->rtype, expr->flags & ENODE_FLAG_QUALS, type2, qual
#endif
                    );
                }
            }
            return CheckResult_NoMatch;
        }
    }

    if (copts.warn_implicitconv && doConvert && !allowExplicit) {
        if (IS_TYPE_INT_OR_FLOAT(type2) && IS_TYPE_INT_OR_FLOAT(expr->rtype)) {
            CExpr_CheckArithmConversion(expr, type2);
        }
    }

    result = std_assign_check(expr, type2, doConvert, checkAccess);
    if (!result) {
        if (IS_TYPE_CLASS(expr->rtype) || IS_TYPE_CLASS(type2)) {
            result = user_assign_check(expr, type2, qual, doConvert, allowExplicit, checkAccess);
        } else if (doConvert) {
            CError_Error(
#if MWCC_ARM
                ERR_CANNOT_CONVERT, expr->rtype, ENODE_QUALS(expr), type2, qual
#else
                ERR_CANNOT_CONVERT, expr->rtype, expr->flags & ENODE_FLAG_QUALS, type2, qual
#endif
            );
        }
    }

    if (is_reference && result) {
        if (doConvert) {
            if (!ENODE_IS(assign_node, EINDIRECT)) {
                if (!is_array) {
                    assign_node = CExpr_LValue(assign_node, FALSE, FALSE);
                    if (!ENODE_IS(assign_node, EINDIRECT)) {
                        assign_node = get_address_of_temp_copy(assign_node, TRUE);
                        temp_reference_init = TRUE;
                    } else {
                        assign_node = getnodeaddress(assign_node, FALSE);
                    }
                }
            } else {
                if (!CExpr_IsLValue(assign_node)) {
                    temp_reference_init = TRUE;
                }
                if (!is_array) {
                    assign_node = getnodeaddress(assign_node, FALSE);
                }
            }
        } else {
            if (!is_array &&
                !CExpr_IsLValue(assign_node) &&
                !CParser_IsConst(TYPE_POINTER(type)->target, qual)) {
                result = CheckResult_NoMatch;
            }
        }
    }

    return result;
}

Boolean CExpr_MatchCompare(Object* obj, ArgMatch* a, ArgMatch* b) {
    ObjectList* list;

    switch (CExpr_StdMatchCompare(&b->standard, &a->standard, FALSE)) {
        case -1:
            return FALSE;
        case 0:
            if (a->userconversions > b->userconversions) {
                return FALSE;
            }
            if (a->userconversions == b->userconversions) {
                switch (CExpr_StdMatchCompare(&b->userStandard, &a->userStandard, TRUE)) {
                    case -1:
                        return FALSE;
                    case 0:
                        if (a->standard.qualifierMatches > b->standard.qualifierMatches) {
                            return FALSE;
                        }
                        if (a->standard.qualifierMatches == b->standard.qualifierMatches &&
                            a->object) {
                            if (a->object->datatype == obj->datatype) {
add_it:
                                list = lalloc(sizeof(ObjectList));
                                list->next = a->list;
                                a->list = list;
                                list->object = obj;
                                return FALSE;
                            }
                            if (obj->datatype == DALIAS) {
                                return FALSE;
                            }
                            if (a->object->datatype != DALIAS) {
                                goto add_it;
                            }
                        }
                        break;
                }
            }
            break;
    }

    *a = *b;
    a->object = obj;
    return TRUE;
}

static void MatchOverloadFunc(Object* obj, FuncArg* args, ENodeList* argexprs, ArgMatch* match) {
    ArgMatch match2;

    if (IS_TYPE_FUNC(obj->type) && !(TYPE_FUNC(obj->type)->flags & FUNC_IS_TEMPL)) {
        memclrw(&match2, sizeof(ArgMatch));
        while (1) {
            if (!args || args->type == &stvoid) {
                if (!argexprs) {
                    break;
                }
                return;
            }

            if (args == &elipsis) {
                break;
            }
            if (args == &oldstyle) {
                break;
            }

            if (!argexprs) {
                if (args->dexpr) {
                    break;
                }
                return;
            }

            if (!CExpr_MatchAssign(args->type, args->qual, argexprs->node, &match2)) {
                return;
            }

            argexprs = argexprs->next;
            args = args->next;
        }

        CExpr_MatchCompare(obj, match, &match2);
    }
}

Boolean CExpr_GetFuncMatchArgs(
    Object* obj, ENodeList* argexprs, ENode* expr, FuncMatchArgs* result
) {
    ENode* intexpr;

    if (!(TYPE_FUNC(obj->type)->flags & FUNC_METHOD)) {
        result->exprs = argexprs;
        result->args = TYPE_FUNC(obj->type)->args;
        return TRUE;
    }

    if (TYPE_METHOD(obj->type)->is_static) {
        result->exprs = argexprs;
        result->args = TYPE_FUNC(obj->type)->args;
        return TRUE;
    }

    if (TYPE_FUNC(obj->type)->flags & FUNC_IS_CTOR) {
        result->exprs = argexprs;
        result->args = TYPE_FUNC(obj->type)->args->next;
        return TRUE;
    }

    if (expr) {
#if MWCCPSP || MWCC_OLD_LATE
        intexpr = CExpr_NewENode(EINTCONST);
#else
        intexpr = lalloc(sizeof(ENode));
        intexpr->type = EINTCONST;
        intexpr->cost = 0;
#endif
        intexpr->flags = expr->flags;
        intexpr->rtype = CDecl_NewPointerType(expr->rtype);
        intexpr->data.intval = cint64_zero;

        result->exprs = lalloc(sizeof(ENodeList));
        result->exprs->next = argexprs;
        result->exprs->node = intexpr;

        if (obj->datatype == DALIAS) {
            result->args = lalloc(sizeof(FuncArg));
            *result->args = *TYPE_FUNC(obj->type)->args;
            result->args->type = CDecl_NewPointerType(expr->rtype);
        } else {
            result->args = TYPE_FUNC(obj->type)->args;
        }

        return TRUE;
    }

    return FALSE;
}

static NameSpaceObjectList* CExpr_CopyNameSpaceObjectList(NameSpaceObjectList* list) {
    NameSpaceObjectList* first;
    NameSpaceObjectList* work;

    first = work = lalloc(sizeof(NameSpaceObjectList));
    while (1) {
        work->object = list->object;
        list = list->next;
        if (!list) {
            work->next = NULL;
            break;
        } else {
            work->next = lalloc(sizeof(NameSpaceObjectList));
            work = work->next;
        }
    }
    return first;
}

static void CExpr_MatchArgList(
    NameSpaceObjectList* list,
    TemplArg* templargs,
    ENodeList* argexprs,
    ArgMatch* match,
    ENode* expr,
    Boolean excludeExplicit
) {
    NameSpaceObjectList* copied_list;
    NameSpaceObjectList* scan_list;
    Object* obj;
    ENodeList* scan_expr;
    Boolean is_template;
    FuncMatchArgs fma;

#if OLD_IS(OLD_233)
    if (!COPTS_T.old_argmatch) {
#else
    if (!copts.old_argmatch) {
#endif
        CExpr_FuncArgMatch(
            CExpr_CopyNameSpaceObjectList(list), templargs, argexprs, match, expr, excludeExplicit
        );
    } else {
        copied_list = CExpr_CopyNameSpaceObjectList(list);

        for (scan_expr = argexprs; scan_expr; scan_expr = scan_expr->next) {
            CDecl_CompleteType(scan_expr->node->rtype);
        }

        scan_list = copied_list;
        is_template = FALSE;
        for (; scan_list; scan_list = scan_list->next) {
            obj = OBJECT(scan_list->object);
            if (obj->otype != OT_OBJECT) {
                continue;
            }
            if (IS_TYPE_FUNC(obj->type) && (!excludeExplicit || !(obj->qual & Q_EXPLICIT))) {
                if (!(TYPE_FUNC(obj->type)->flags & FUNC_IS_TEMPL)) {
                    if (CExpr_GetFuncMatchArgs(obj, argexprs, expr, &fma)) {
                        MatchOverloadFunc(obj, fma.args, fma.exprs, match);
                    }
                } else {
                    is_template = TRUE;
                }
            }
        }

        if (is_template) {
            if (!match->object ||
                match->standard.promotions ||
                match->standard.conversions ||
                match->userconversions) {
                CTempl_FuncMatch(copied_list, templargs, argexprs, match, expr);
            }
        }
    }
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (712)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
ENode* CExpr_GetDefaultArgument(ENode* funcexpr, FuncArg* arg) {
    ENode* expr;

    if (CTemplTool_IsTemplateArgumentDependentExpression(arg->dexpr)) {
#if MWCCPSP
        CError_ASSERT(3977, ENODE_IS(funcexpr, EOBJREF));
#else
        CError_ASSERT(3264, ENODE_IS(funcexpr, EOBJREF));
#endif
        expr = CTemplTool_DeduceDefaultArg(
            funcexpr->data.objref, CInline_CopyExpression(arg->dexpr, CopyModeLocal)
        );
        expr = argumentpromotion(expr, arg->type, arg->qual, TRUE);
    } else {
        expr = CInline_CopyExpression(arg->dexpr, CopyModeLocal);
    }

    return expr;
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

static ENode* CExpr_GenericCall(
    ENode* funcexpr, ENodeList* argexprs, TypeFunc* tfunc, FuncArg* args
) {
    ENodeList* list;
    ENode* callexpr;

    while (args) {
#if MWCCPSP
        if (args->dexpr != NULL) {
#else
        if (args->dexpr) {
#endif
            if (argexprs) {
                list = argexprs;
                while (list->next) {
                    list = list->next;
                }
                list->next = lalloc(sizeof(ENodeList));
                list = list->next;
            } else {
                list = argexprs = lalloc(sizeof(ENodeList));
            }
            list->next = NULL;
            list->node = CExpr_GetDefaultArgument(funcexpr, args);
        }
        args = args->next;
    }

#if MWCCPSP || MWCC_OLD_LATE
    callexpr = CExpr_NewENode(EFUNCCALL);
#else
    callexpr = lalloc(sizeof(ENode));
    callexpr->type = EFUNCCALL;
#endif
    callexpr->cost = 4;
    callexpr->rtype = tfunc->functype;
#if MWCC_ARM
    ENode_SetQuals(callexpr, tfunc->qual);
#else
    callexpr->flags = tfunc->qual & ENODE_FLAG_QUALS;
#endif
    callexpr->data.funccall.funcref = funcexpr;
    callexpr->data.funccall.funcref->rtype = CDecl_NewPointerType(TYPE(tfunc));
    callexpr->data.funccall.args = argexprs;
    callexpr->data.funccall.functype = tfunc;
    funcexpr->data.objref->flags |= OBJECT_USED;
    return CExpr_AdjustFunctionCall(callexpr);
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#if MWCCPSP
// 0x5253A0: 3.0.1 asks for an object of class tclass itself
static Boolean CExpr_IsObjrefPlusX(ENode* expr, TypeClass* tclass) {
    Type* type;

    if (ENODE_IS(expr, EOBJREF)) {
        type = expr->data.objref->type;
        while (IS_TYPE_ARRAY(type)) {
            type = TYPE_POINTER(type)->target;
        }
        return type == TYPE(tclass);
    }

    if (ENODE_IS2(expr, EADD, ESUB)) {
        if (CExpr_IsObjrefPlusX(expr->data.diadic.left, tclass)) {
            return TRUE;
        }
        if (CExpr_IsObjrefPlusX(expr->data.diadic.right, tclass)) {
            return TRUE;
        }
    }

    return FALSE;
}

// 0x525370: is expr an object (not a pointer) of exactly class tclass?
Boolean CExpr_IsStaticType(ENode* expr, TypeClass* tclass) {
    return ENODE_IS(expr, EINDIRECT) && CExpr_IsObjrefPlusX(expr->data.monadic, tclass);
}
#else
static Boolean CExpr_IsObjrefPlusX(ENode* expr) {
    Type* type;

    if (ENODE_IS(expr, EOBJREF)) {
        type = expr->data.objref->type;
        while (IS_TYPE_ARRAY(type)) {
            type = TYPE_POINTER(type)->target;
        }
        return IS_TYPE_CLASS(type);
    }

    if (ENODE_IS2(expr, EADD, ESUB)) {
        if (CExpr_IsObjrefPlusX(expr->data.diadic.left)) {
            return TRUE;
        }
        if (CExpr_IsObjrefPlusX(expr->data.diadic.right)) {
            return TRUE;
        }
    }

    return FALSE;
}

static Boolean CExpr_IsStaticType(ENode* expr, TypeClass* tclass) {
    return ENODE_IS(expr, EINDIRECT) && CExpr_IsObjrefPlusX(expr->data.monadic);
}
#endif

#if MWCCPSP
extern ENode* getpointertomemberfunc301(ENode* expr, Type* type, Boolean a, Boolean b, Boolean c);
#endif
ENode* CExpr_VarArgPromotion(ENode* expr, Boolean toEllipsis) {
#if OLD_IS(OLD_233)
    if (!COPTS_T.old_argmatch) {
#else
    if (!copts.old_argmatch) {
#endif
        expr = pointer_generation(expr);
    }
#if MWCCPSP
    if (ENODE_IS(expr, EOBJACCESS) && expr->data.objaccess.nonstatic) {
        expr = getpointertomemberfunc301(expr, NULL, FALSE, TRUE, FALSE);
    }
#endif

    switch (expr->rtype->type) {
        case TYPEVOID:
        case TYPEFUNC:
            CError_Error(ERR_CANNOT_PASS_VOID_FUNCTION_PARAMETER);
            expr = nullnode();
            break;
        case TYPEINT:
        case TYPEENUM:
            expr = integralpromote(expr);
            break;
        case TYPEFLOAT:
            if (TYPE_INTEGRAL(expr->rtype)->integral < IT_DOUBLE) {
                expr = promote(expr, TYPE(&stdouble));
            }
            break;
        case TYPECLASS:
            expr = classargument(expr);
            break;
        default:
            break;
    }

    if (CMach_PassResultInHiddenArg(expr->rtype)) {
        expr = argumentpromotion(expr, expr->rtype, expr->flags, TRUE);
    }

    if (!toEllipsis && copts.warn_largeargs) {
        if ((IS_TYPE_INT(expr->rtype) && TYPE_INTEGRAL(expr->rtype)->integral >= IT_LONGLONG) ||
            IS_TYPE_FLOAT(expr->rtype)) {
            CError_Warning(ERR_ASSIGNING_NON_INT_NUMERIC_VALUE_UNPROTOTYPED);
        }
    }

    return expr;
}

ENode* CExpr_GenericFuncCall(
    BClassList* path,
    ENode* funcexpr,
    Boolean isQualified,
    Object* obj,
    NameSpaceObjectList* nsol,
    TemplArg* templargs,
    ENodeList* nodes,
    Boolean excludeExplicit,
    Boolean isAmbiguous,
    Boolean checkAccess
) {
    ENodeList* scan_expr;
    TypeFunc* tfunc;
    AccessType access;
    FuncArg* scan_arg;
    BClassList* buildpath;
    ENode* objexpr;
    BClassList* pathcopy;
    Boolean had_alias;
    ArgMatch match;
    NameSpaceObjectList my_list;

    memclrw(&match, sizeof(ArgMatch));

    if (!obj || IS_TEMPL_FUNC(obj->type)) {
        if (!funcexpr && cscope_currentfunc && cscope_currentclass && cscope_is_member_func) {
            funcexpr = CClass_CreateThisSelfExpr();
            if (funcexpr) {
                funcexpr = makemonadicnode(funcexpr, EINDIRECT);
                funcexpr->rtype = TYPE(cscope_currentclass);
            }
        }

        if (obj) {
            my_list.next = NULL;
            my_list.object = OBJ_BASE(obj);
            nsol = &my_list;
        }

        CExpr_MatchArgList(nsol, templargs, nodes, &match, funcexpr, excludeExplicit);
        if (!match.object) {
#if MWCCPSP
            CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, nsol, NULL, nodes);
#else
            CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, nsol, nodes);
#endif
            return nullnode();
        }
        if (match.list) {
            CError_OverloadedFunctionError(match.object, match.list);
        }
        obj = match.object;
    }

    objexpr = create_objectrefnode(obj);
    tfunc = TYPE_FUNC(obj->type);
    if (!IS_TYPE_FUNC(tfunc)) {
        CError_Error(ERR_CALL_NON_FUNCTION);
        return nullnode();
    }

    if (IS_TYPEFUNC_METHOD(tfunc) && !TYPE_METHOD(tfunc)->is_static) {
        had_alias = FALSE;
        buildpath = NULL;
        access = obj->access;
        while (obj->datatype == DALIAS) {
            if (buildpath) {
                buildpath =
                    CClass_AppendPath(buildpath, CClass_GetPathCopy(obj->u.alias.member, FALSE));
            } else {
                buildpath = CClass_GetPathCopy(obj->u.alias.member, FALSE);
            }
            obj = obj->u.alias.object;
            objexpr = create_objectrefnode(obj);
            had_alias = TRUE;
        }
        if (isAmbiguous) {
            CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
        }

        if (TYPE_METHOD(tfunc)->theclass->sominfo &&
            (!(obj->qual & Q_INLINE) || (obj->datatype == DVFUNC && !isQualified))) {
            pathcopy = CClass_GetPathCopy(path, FALSE);
            funcexpr =
                CExpr_GetClassAccessNode(path, buildpath, funcexpr, obj, access, checkAccess);
            if (!funcexpr) {
                return nullnode();
            }
            objexpr = CSOM_MethodAccess(pathcopy, obj, isQualified);
        } else {
            if (obj->datatype == DVFUNC) {
                if (isQualified ||
                    (!copts.always_vdispatch &&
                     !had_alias &&
                     funcexpr &&
                     CExpr_IsStaticType(funcexpr, TYPE_METHOD(tfunc)->theclass))) {
                    objexpr->flags |= ENODE_FLAG_NONVIRTUAL;
                }
            }
            funcexpr =
                CExpr_GetClassAccessNode(path, buildpath, funcexpr, obj, access, checkAccess);
            if (!funcexpr) {
                return nullnode();
            }
        }

        if ((tfunc->flags & FUNC_PURE) &&
            cscope_currentfunc &&
            (TYPE_FUNC(cscope_currentfunc->type)->flags & (FUNC_IS_CTOR | FUNC_IS_DTOR)) &&
            cscope_currentclass == TYPE_METHOD(tfunc)->theclass &&
            ENODE_IS(funcexpr, EINDIRECT) &&
            ENODE_IS(funcexpr->data.monadic, EINDIRECT) &&
            ENODE_IS(funcexpr->data.monadic->data.monadic, EOBJREF) &&
            funcexpr->data.monadic->data.monadic->data.objref->name == this_name_node &&
            !(objexpr->flags & ENODE_FLAG_NONVIRTUAL)) {
            CError_Warning(ERR_ILLEGAL_USE_PURE_FUNCTION);
        }

        scan_expr = lalloc(sizeof(ENodeList));
        scan_expr->next = nodes;
        scan_expr->node = funcexpr->data.monadic;
        if (ENODE_IS(scan_expr->node, EOBJREF)) {
            scan_expr->node->data.objref->flags |= OBJECT_REFERENCED;
        }

        if (((funcexpr->flags & Q_CONST) && !(tfunc->args->qual & Q_CONST)) ||
            ((funcexpr->flags & Q_VOLATILE) && !(tfunc->args->qual & Q_VOLATILE))) {
            if (!(tfunc->flags & (FUNC_IS_CTOR | FUNC_IS_DTOR))) {
                CError_Error(ERR_CANNOT_PASS_CONST_VOLATILE_DATA_OBJECT);
            }
        }

        nodes = scan_expr;
        scan_expr = scan_expr->next;
        scan_arg = tfunc->args->next;
    } else {
        if (checkAccess && obj->access != ACCESSPROTECTED) {
            CClass_CheckObjectAccess(path, obj);
        }

        scan_arg = tfunc->args;
        scan_expr = nodes;
        if (tfunc->flags & FUNC_METHOD) {
            CError_ASSERT(3599, TYPE_METHOD(tfunc)->theclass->sominfo == NULL);
        }
    }

    while (scan_expr) {
        if (scan_arg && scan_arg != &elipsis && scan_arg != &oldstyle) {
            scan_expr->node =
                argumentpromotion(scan_expr->node, scan_arg->type, scan_arg->qual, TRUE);
            scan_arg = scan_arg->next;
        } else {
            if (!scan_arg) {
                my_list.next = NULL;
                my_list.object = OBJ_BASE(obj);
#if MWCCPSP
                CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, &my_list, NULL, nodes);
#else
                CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, &my_list, nodes);
#endif
            }
            scan_expr->node = CExpr_VarArgPromotion(scan_expr->node, scan_arg == &elipsis);
        }
        scan_expr = scan_expr->next;
    }

    if (scan_arg) {
        if (scan_arg != &elipsis && scan_arg != &oldstyle) {
            if (!scan_arg->dexpr) {
                my_list.next = NULL;
                my_list.object = OBJ_BASE(obj);
#if MWCCPSP
                CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, &my_list, NULL, nodes);
#else
                CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, &my_list, nodes);
#endif
                scan_arg = NULL;
            }
        } else {
            scan_arg = NULL;
        }
    }

    return CExpr_GenericCall(objexpr, nodes, tfunc, scan_arg);
}

ENode* CExpr_GenericPtmfCall(Object* obj, TypeFunc* tfunc, ENodeList* arg_exprs) {
    ENodeList* scan_expr;
    FuncArg* arg;

    scan_expr = arg_exprs;
    arg = tfunc->args;
    while (scan_expr) {
        if (!arg) {
            CError_Error(ERR_FUNCTION_CALL_DOES_NOT_MATCH_PROTOTYPE);
            return nullnode();
        }

        if (arg != &elipsis && arg != &oldstyle) {
            scan_expr->node = argumentpromotion(scan_expr->node, arg->type, arg->qual, TRUE);
            arg = arg->next;
        } else {
            scan_expr->node = CExpr_VarArgPromotion(scan_expr->node, arg == &elipsis);
        }
        scan_expr = scan_expr->next;
    }

    if (arg) {
        if (arg != &elipsis && arg != &oldstyle) {
            if (!arg->dexpr) {
                CError_Error(ERR_FUNCTION_CALL_DOES_NOT_MATCH_PROTOTYPE);
                arg = NULL;
            }
        } else {
            arg = NULL;
        }
    }

    return CExpr_GenericCall(create_objectrefnode(obj), arg_exprs, tfunc, arg);
}

#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
// 0x524660: a call through a pointer to member function (call_ptmf without
// the parsing): the member function pointer and the object go first
ENode* func_00524660(ENode* funcexpr, ENodeList* args) {
    Object* callobj;
    ENodeList* list;
    ENodeList* first;

    if (Type_RequiresMemoryReturn(
            TYPE_FUNC(TPTR_TARGET(funcexpr->data.mfpointer.mfpointer->rtype))->functype
        )) {
        callobj = rt_ptmf_scall4;
    } else {
        callobj = rt_ptmf_scall;
    }
    list = lalloc(sizeof(ENodeList));
    list->next = args;
    list->node = funcexpr->data.mfpointer.accessnode->data.monadic;
    first = lalloc(sizeof(ENodeList));
    first->next = list;
    first->node = funcexpr->data.mfpointer.mfpointer->data.monadic;
    if (!copts.old_argmatch) {
        CError_ASSERT(4629, IS_TYPE_POINTER_ONLY(first->node->rtype));
        first->node->rtype = TYPE(&void_ptr);
    }
    return CExpr_GenericPtmfCall(
        callobj, TYPE_FUNC(TPTR_TARGET(funcexpr->data.mfpointer.mfpointer->rtype)), first
    );
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#endif
#if MWCCPSP

#endif
static ENode* CExpr_ConvertEMember(ENode* expr) {
    ENode* result;

    if (expr->data.emember->list->next || expr->data.emember->templargs) {
        result = CExpr_NewENode(EOBJLIST);
        result->rtype = OBJECT(expr->data.emember->list->object)->type;
        result->data.objlist.list = expr->data.emember->list;
        result->data.objlist.templargs = expr->data.emember->templargs;
        return result;
    }

    if (expr->data.emember->list->object->otype != OT_OBJECT) {
        return NULL;
    }
    return CExpr_MakeObjRefNode(OBJECT(expr->data.emember->list->object), TRUE);
}

#if MWCCPSP
ENode* func_00524660(
    ENode* funcexpr, ENodeList* args
); // a call through a pointer to member function
extern ENode* func_00535E10(ENode* funcexpr, ENodeList* args); // operator()
ENode* CExpr_GenericFuncCall301(
    EObjAccess* acc, Object* func, ENodeList* args, Boolean a, Boolean checkAccess
);
static ENode* CExpr_CallResult301(ENode* expr, ENode* pre);
extern ENode* CExpr_ClassAccessNode301(
    ENode* expr,
    TypeClass* tclass,
    TypeClass* memberclass,
    Object* obj,
    ObjMemberVar* ivar,
    Boolean unused
); // 0x518550
extern void func_00500ED0(
    void* a, void* b, void* c, AccessType access, void* obj, void* unk
); // CClass_CheckPathAccess

// 3.0.1: the overload match result (0x20 bytes)
typedef struct CExprMatch301 {
    Object* object;
    UInt8 unk04[0x18];
    ObjectList* ambiguous;
} CExprMatch301;

Boolean CExpr_IsStaticType(ENode* expr, TypeClass* tclass); // 0x525370
extern ENode* func_004E2210(
    TypeClass* tclass, TypeClass* memberclass, Object* func, Boolean qualified
); // SOM method reference

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
#if MWCC_PS2_SHARED
ENode* ps2_CExpr_FuncCall_533660(
    TypeClass* tclass,
    ENode* objexpr,
    Object* func,
    NameSpaceObjectList* list,
    ENodeList* args,
    Boolean checkAccess
) {
    EObjAccess acc;

    memclrw(&acc, sizeof(EObjAccess));
    acc.list = list;
    acc.expr = objexpr;
    acc.tclass = tclass;
    acc.memberclass = tclass;
    return CExpr_GenericFuncCall301(&acc, func, args, FALSE, checkAccess);
}
#endif

// 0x524910: a call of `func` (or of the function an overload match picks
// from the access's list): `this` argument, access checks, promotion
ENode* CExpr_GenericFuncCall301(
    EObjAccess* acc, Object* func, ENodeList* args, Boolean a, Boolean checkAccess
) {
    CExprMatch301 match;
    NameSpaceObjectList single;
    NameSpaceObjectList* list;
    ENodeList* thisarg;
    ENodeList* scan;
    FuncArg* arg;
    TypeFunc* tfunc;
    TypeClass* tclass;
    TypeClass* objclass;
    Object* original;
    ENode* objexpr;
    ENode* funcref;
    ENode* objnode;
    ENode* node;
    UInt32 q;
    Boolean wasAlias;

    objexpr = acc->expr;
    list = acc->list;
    memclrw(&match, sizeof(CExprMatch301));

    if (!func || IS_TEMPL_FUNC(func->type)) {
        if (!objexpr &&
            cscope_currentfunc &&
            cscope_currentclass &&
            cscope_is_member_func &&
            (objexpr = CClass_CreateThisSelfExpr())) {
            node = CExpr_NewENode(EINDIRECT);
            node->cost = objexpr->cost;
            if (!node->cost) {
                node->cost = 1;
            }
#if MWCC_ARM
            ENode_SetQuals(node, ENODE_QUALS(objexpr));
#else
            node->flags = objexpr->flags & ENODE_FLAG_QUALS;
#endif
            node->rtype = objexpr->rtype;
            node->data.monadic = objexpr;
            objexpr = node;
            node->rtype = TYPE(cscope_currentclass);
        }
        if (func) {
            single.next = NULL;
            single.object = OBJ_BASE(func);
            list = &single;
        }
        CExpr_MatchArgList(list, acc->templargs, args, (ArgMatch*)&match, objexpr, a);
        if (!match.object) {
            CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, list, objexpr, args);
            return nullnode();
        }
        if (match.ambiguous) {
            CError_OverloadedFunctionError(match.object, match.ambiguous);
        }
        func = match.object;
    }

    funcref = create_objectrefnode(func);
    tfunc = TYPE_FUNC(func->type);
    if (!IS_TYPE_FUNC(tfunc)) {
        CError_Error(ERR_CALL_NON_FUNCTION);
        return nullnode();
    }

    if (!IS_TYPE_NONSTATIC_METHOD(tfunc)) {
        if (checkAccess && acc->tclass) {
            func_00500ED0(NULL, acc->tclass, acc->memberclass, func->access, func, NULL);
        }
        arg = tfunc->args;
        scan = args;
        if (IS_TYPEFUNC_METHOD(tfunc) && TYPE_METHOD(tfunc)->theclass->sominfo) {
            CError_FATAL(4384);
        }
        goto promote;
    }

    wasAlias = FALSE;
    original = func;
    while (func->datatype == DALIAS) {
        wasAlias = TRUE;
        func = func->u.alias.object;
        funcref = create_objectrefnode(func);
    }
    if (acc->isambig) {
        CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
    }

    tclass = TYPE_METHOD(tfunc)->theclass;
    if (tclass->sominfo &&
        (!(func->qual & Q_INLINE) || (func->datatype == DVFUNC && !acc->is_qualified))) {
        CError_ASSERT(4227, acc->tclass && acc->memberclass);
        if (checkAccess) {
            if (objexpr) {
                objclass = TYPE_CLASS(objexpr->rtype);
                if (!IS_TYPE_CLASS(objclass)) {
                    CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                    return nullnode();
                }
            } else if (!(objclass = cscope_currentclass)) {
                CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                return nullnode();
            }
            func_00500ED0(objclass, acc->tclass, acc->memberclass, original->access, func, NULL);
        }
        if (!(objnode = CExpr_ClassAccessNode301(
                  objexpr, acc->tclass, acc->memberclass, original, NULL, checkAccess
              ))) {
            return nullnode();
        }
        funcref = func_004E2210(acc->tclass, acc->memberclass, func, acc->is_qualified);
    } else {
        if (func->datatype == DVFUNC) {
            if (acc->is_qualified) {
                funcref->flags |= ENODE_FLAG_NONVIRTUAL;
            } else if (!copts.always_vdispatch &&
                       !wasAlias &&
                       objexpr &&
                       CExpr_IsStaticType(objexpr, tclass)) {
                funcref->flags |= ENODE_FLAG_NONVIRTUAL;
            }
        }
        if (checkAccess && acc->tclass) {
            if (objexpr) {
                objclass = TYPE_CLASS(objexpr->rtype);
                if (!IS_TYPE_CLASS(objclass)) {
                    CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                    return nullnode();
                }
            } else if (!(objclass = cscope_currentclass)) {
                CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                return nullnode();
            }
            func_00500ED0(objclass, acc->tclass, acc->memberclass, original->access, func, NULL);
        }
        if (!(objnode = CExpr_ClassAccessNode301(
                  objexpr, acc->tclass, acc->memberclass, original, NULL, checkAccess
              ))) {
            return nullnode();
        }
    }

    // a pure virtual function called through `this` in its class's constructor or destructor
    if ((tfunc->flags & FUNC_PURE) &&
        cscope_currentfunc &&
        (TYPE_FUNC(cscope_currentfunc->type)->flags & (FUNC_IS_CTOR | FUNC_IS_DTOR)) &&
        cscope_currentclass == TYPE_METHOD(tfunc)->theclass &&
        ENODE_IS(objnode, EINDIRECT) &&
        ENODE_IS(objnode->data.monadic, EINDIRECT) &&
        ENODE_IS(objnode->data.monadic->data.monadic, EOBJREF) &&
        objnode->data.monadic->data.monadic->data.objref->name == this_name_node &&
        !(funcref->flags & ENODE_FLAG_NONVIRTUAL)) {
        CError_Warning(ERR_ILLEGAL_USE_PURE_FUNCTION);
    }

    thisarg = lalloc(sizeof(ENodeList));
    thisarg->next = args;
    thisarg->node = objnode->data.monadic;
    if (ENODE_IS(thisarg->node, EOBJREF)) {
        thisarg->node->data.objref->flags |= OBJECT_REFERENCED;
    }
    q = objnode->flags;
    if (((q & Q_CONST) && !(tfunc->args->qual & Q_CONST)) ||
        ((q & Q_VOLATILE) && !(tfunc->args->qual & Q_VOLATILE))) {
        if (!(tfunc->flags & (FUNC_IS_CTOR | FUNC_IS_DTOR))) {
            CError_Error(ERR_CANNOT_PASS_CONST_VOLATILE_DATA_OBJECT);
        }
    }
    args = thisarg;
    scan = thisarg->next;
    arg = tfunc->args->next;

promote:
    for (; scan; scan = scan->next) {
        if (!arg || arg == &elipsis || arg == &oldstyle) {
            if (!arg) {
                single.next = NULL;
                single.object = OBJ_BASE(func);
                CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, &single, NULL, args);
            }
            scan->node = CExpr_VarArgPromotion(scan->node, arg == &elipsis);
            continue;
        }
        scan->node = argumentpromotion(scan->node, arg->type, arg->qual, TRUE);
        arg = arg->next;
    }

    if (arg && (arg == &elipsis || arg == &oldstyle)) {
        arg = NULL;
    } else if (arg && !arg->dexpr) {
        single.next = NULL;
        single.object = OBJ_BASE(func);
        CError_ErrorFuncCall(ERR_FUNCTION_CALL_STAR_DOES_NOT_MATCH, &single, NULL, args);
        arg = NULL;
    }
    return CExpr_GenericCall(funcref, args, tfunc, arg);
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#pragma auto_inline off
// 0x524640: a call's value (references dereferenced), after `pre`
static ENode* CExpr_CallResult301(ENode* expr, ENode* pre) {
    expr = checkreference(expr);
    if (pre) {
        expr = makecommaexpression(pre, expr);
    }
    return expr;
}
#pragma auto_inline reset

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
// 0x524050: funcexpr(args)
ENode* CExpr_MakeFunctionCall(ENode* funcexpr, ENodeList* arg_exprs) {
    EObjAccess acc;
    NameSpaceObjectList* list;
    NameSpaceObjectList* kept;
    NameSpaceObjectList* n;
    ENodeList* scan;
    ENodeList* last;
    ENodeList* node;
    FuncArg* arg;
    TypeFunc* tfunc;
    Object* dtor;
    ENode* result;
    ENode* objexpr;
    Boolean varargs;

    for (scan = arg_exprs; scan; scan = scan->next) {
        if (CTemplTool_IsTemplDepExpr(scan->node)) {
            break;
        }
    }
    if (scan || CTemplTool_IsTemplDepExpr(funcexpr)) {
        result = CExpr_NewENode(ETEMPLDEP);
        result->rtype = &sttemplexpr;
        result->data.templdep.subtype = TDE_FUNCCALL;
        result->data.diadic.left = funcexpr;
        ((ENodeList**)&result->data)[1] = arg_exprs;
        return result;
    }

    if (ENODE_IS(funcexpr, EMFPOINTER)) {
        return checkreference(func_00524660(funcexpr, arg_exprs));
    }
    if (IS_TYPE_CLASS(funcexpr->rtype)) {
        return checkreference(func_00535E10(funcexpr, arg_exprs));
    }

    if (ENODE_IS(funcexpr, EOBJACCESS)) {
        if (funcexpr->data.objaccess.name) {
            funcexpr->data.objaccess.list = CScope_ArgumentDependentNameLookup(
                funcexpr->data.objaccess.list, funcexpr->data.objaccess.name, arg_exprs, FALSE
            );
            if (funcexpr->data.objaccess.externalOnly) {
                kept = NULL;
                for (list = funcexpr->data.objaccess.list; list; list = list->next) {
                    if (list->object->otype == OT_OBJECT &&
                        !CParser_HasInternalLinkage2(OBJECT(list->object))) {
                        n = lalloc(sizeof(NameSpaceObjectList));
                        n->object = list->object;
                        n->next = kept;
                        kept = n;
                    }
                }
                funcexpr->data.objaccess.list = kept;
            }
            if (!funcexpr->data.objaccess.list) {
                CError_Error(
                    ERR_UNDEFINED_IDENTIFIER,
                    CError_GetNameString(NULL, funcexpr->data.objaccess.name)
                );
                return nullnode();
            }
        }

        CError_ASSERT(4741, funcexpr->data.objaccess.list);
        if (funcexpr->data.objaccess.list->object->otype == OT_OBJECT &&
            CClass_IsDestructor(OBJECT(funcexpr->data.objaccess.list->object))) {
            CError_ASSERT(4745, funcexpr->data.objaccess.nonstatic);
            if (funcexpr->data.objaccess.isambig) {
                CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
            }
            if (arg_exprs) {
                CError_Error(ERR_FUNCTION_CALL_DOES_NOT_MATCH_PROTOTYPE);
                return nullnode();
            }
            dtor = OBJECT(funcexpr->data.objaccess.list->object);
            func_00500ED0(
                funcexpr->data.objaccess.tclass,
                funcexpr->data.objaccess.tclass,
                funcexpr->data.objaccess.memberclass,
                dtor->access,
                dtor,
                NULL
            );
            objexpr = CExpr_ClassAccessNode301(
                funcexpr->data.objaccess.expr,
                funcexpr->data.objaccess.tclass,
                funcexpr->data.objaccess.memberclass,
                NULL,
                NULL,
                TRUE
            );
            if (!objexpr) {
                return nullnode();
            }
            CError_ASSERT(4778, ENODE_IS(objexpr, EINDIRECT));
            return CABI_DestroyObject(
                OBJECT(funcexpr->data.objaccess.list->object),
                objexpr->data.monadic,
                CABIDestroyComplete,
                funcexpr->data.objaccess.is_qualified,
                FALSE
            );
        }
        return CExpr_CallResult301(
            CExpr_GenericFuncCall301(&funcexpr->data.objaccess, NULL, arg_exprs, FALSE, TRUE), NULL
        );
    }

    if (!IS_TYPE_POINTER_ONLY(funcexpr->rtype) || !IS_TYPE_FUNC(TPTR_TARGET(funcexpr->rtype))) {
        CError_Error(ERR_CALL_NON_FUNCTION);
        return nullnode();
    }
    tfunc = TYPE_FUNC(TPTR_TARGET(funcexpr->rtype));

    if (ENODE_IS(funcexpr, EOBJREF)) {
        memclrw(&acc, sizeof(EObjAccess));
        acc.list = NULL;
        acc.expr = NULL;
        acc.tclass = NULL;
        acc.memberclass = NULL;
        return CExpr_CallResult301(
            CExpr_GenericFuncCall301(&acc, funcexpr->data.objref, arg_exprs, FALSE, TRUE), NULL
        );
    }

    // a call through a function pointer: promote against the prototype
    arg = tfunc->args;
    varargs = FALSE;
    for (scan = arg_exprs; scan; scan = scan->next) {
        if (varargs) {
            scan->node = CExpr_VarArgPromotion(scan->node, FALSE);
            continue;
        }
        if (!arg) {
            CError_Error(ERR_FUNCTION_CALL_DOES_NOT_MATCH_PROTOTYPE);
            return nullnode();
        }
        if (arg == &elipsis || arg == &oldstyle) {
            scan->node = CExpr_VarArgPromotion(scan->node, arg == &elipsis);
            varargs = TRUE;
        } else {
            scan->node = argumentpromotion(scan->node, arg->type, arg->qual, TRUE);
        }
        arg = arg->next;
    }

    if (!varargs && arg && arg != &elipsis && arg != &oldstyle) {
        do {
            if (!arg->dexpr) {
                CError_Error(ERR_FUNCTION_CALL_DOES_NOT_MATCH_PROTOTYPE);
                return nullnode();
            }
            if (arg_exprs) {
                for (last = arg_exprs; last->next; last = last->next) {}
                last->next = lalloc(sizeof(ENodeList));
                node = last->next;
            } else {
                node = lalloc(sizeof(ENodeList));
                arg_exprs = node;
            }
            node->next = NULL;
            node->node = CExpr_GetDefaultArgument(funcexpr, arg);
            arg = arg->next;
        } while (arg && arg != &elipsis && arg != &oldstyle);
    }

    result = CExpr_NewENode(EFUNCCALL);
    result->cost = 4;
    result->rtype = tfunc->functype;
#if MWCC_ARM
    ENode_SetQuals(result, tfunc->qual);
#else
    result->flags = tfunc->qual & ENODE_FLAG_QUALS;
#endif
    result->data.funccall.funcref = funcexpr;
    result->data.funccall.args = arg_exprs;
    result->data.funccall.functype = tfunc;
    return CExpr_CallResult301(CExpr_AdjustFunctionCall(result), NULL);
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#else
ENode* CExpr_MakeFunctionCall(ENode* funcexpr, ENodeList* arg_exprs) {
    ENode* expr;
    TypeFunc* tfunc;
    BClassList* save_path;
    ENode* save_expr;
    Boolean save_is_qualified;
    Boolean save_isambig;

    ENodeList* scan_expr;
    Boolean has_varargs;
    FuncArg* scan_arg;

    if (ENODE_IS(funcexpr, EOBJLIST) && funcexpr->data.objlist.name) {
        funcexpr->data.objlist.list = CScope_ArgumentDependentNameLookup(
            funcexpr->data.objlist.list, funcexpr->data.objlist.name, arg_exprs, FALSE
        );
        if (!funcexpr->data.objlist.list) {
            CError_Error(
                ERR_UNDEFINED_IDENTIFIER, CError_GetNameString(NULL, funcexpr->data.objlist.name)
            );
            return nullnode();
        }

#if !MWCC_OLD
        if (funcexpr->data.objlist.list->object->otype == OT_OBJECT &&
            (TYPE_FUNC(OBJECT(funcexpr->data.objlist.list->object)->type)->flags &
             FUNC_INTRINSIC) &&
            (expr = CodeGen_HandleIntrinsicCall(
                 OBJECT(funcexpr->data.objlist.list->object), arg_exprs
             ))) {
            return expr;
        }
#endif

        return CExpr_GenericFuncCall(
            NULL,
            NULL,
            FALSE,
            NULL,
            funcexpr->data.objlist.list,
            funcexpr->data.objlist.templargs,
            arg_exprs,
            FALSE,
            FALSE,
            TRUE
        );
    }

    if (ENODE_IS(funcexpr, EMEMBER)) {
        save_path = funcexpr->data.emember->path;
        save_expr = funcexpr->data.emember->expr;
        save_is_qualified = funcexpr->data.emember->is_qualified;
        save_isambig = funcexpr->data.emember->isambig;
        funcexpr = CExpr_ConvertEMember(funcexpr);
        if (!funcexpr) {
            CError_Error(ERR_CALL_NON_FUNCTION);
            return nullnode();
        }
    } else {
        save_path = NULL;
        save_expr = NULL;
        save_is_qualified = FALSE;
        save_isambig = FALSE;
    }

#if !MWCC_OLD
    if (ENODE_IS(funcexpr, EOBJREF) &&
        IS_TYPE_FUNC(funcexpr->data.objref->type) &&
        (TYPE_FUNC(funcexpr->data.objref->type)->flags & FUNC_INTRINSIC)) {
        if (!(expr = CodeGen_HandleIntrinsicCall(funcexpr->data.objref, arg_exprs))) {
            expr = CExpr_GenericFuncCall(
                save_path,
                save_expr,
                save_is_qualified,
                funcexpr->data.objref,
                NULL,
                NULL,
                arg_exprs,
                FALSE,
                save_isambig,
                TRUE
            );
        }
        return expr;
    }
#endif

    if (ENODE_IS(funcexpr, EOBJLIST)) {
        return CExpr_GenericFuncCall(
            save_path,
            save_expr,
            save_is_qualified,
            NULL,
            funcexpr->data.objlist.list,
            funcexpr->data.objlist.templargs,
            arg_exprs,
            FALSE,
            save_isambig,
            TRUE
        );
    }

    if (!IS_TYPE_POINTER_ONLY(funcexpr->rtype) ||
        !IS_TYPE_FUNC((tfunc = TYPE_FUNC(TYPE_POINTER(funcexpr->rtype)->target)))) {
        CError_Error(ERR_CALL_NON_FUNCTION);
        return nullnode();
    }

    if (ENODE_IS(funcexpr, EOBJREF)) {
        return CExpr_GenericFuncCall(
            save_path,
            save_expr,
            save_is_qualified,
            funcexpr->data.objref,
            NULL,
            NULL,
            arg_exprs,
            FALSE,
            save_isambig,
            TRUE
        );
    }

    scan_expr = arg_exprs;
    scan_arg = tfunc->args;
    has_varargs = FALSE;
    while (scan_expr) {
        if (!has_varargs) {
            if (!scan_arg) {
                CError_Error(ERR_FUNCTION_CALL_DOES_NOT_MATCH_PROTOTYPE);
                return nullnode();
            }
            if (scan_arg == &elipsis || scan_arg == &oldstyle) {
                scan_expr->node = CExpr_VarArgPromotion(scan_expr->node, scan_arg == &elipsis);
                has_varargs = TRUE;
            } else {
                scan_expr->node =
                    argumentpromotion(scan_expr->node, scan_arg->type, scan_arg->qual, TRUE);
                scan_arg = scan_arg->next;
            }
        } else {
            scan_expr->node = CExpr_VarArgPromotion(scan_expr->node, FALSE);
        }
        scan_expr = scan_expr->next;
    }

    if (!has_varargs && scan_arg && scan_arg != &elipsis && scan_arg != &oldstyle) {
        do {
            if (!scan_arg->dexpr) {
                CError_Error(ERR_FUNCTION_CALL_DOES_NOT_MATCH_PROTOTYPE);
                return nullnode();
            }

            if (arg_exprs) {
                scan_expr = arg_exprs;
                while (scan_expr->next) {
                    scan_expr = scan_expr->next;
                }
                scan_expr->next = lalloc(sizeof(ENodeList));
                scan_expr = scan_expr->next;
            } else {
                scan_expr = lalloc(sizeof(ENodeList));
                arg_exprs = scan_expr;
            }

            scan_expr->next = NULL;
            scan_expr->node = CExpr_GetDefaultArgument(funcexpr, scan_arg);
        } while ((scan_arg = scan_arg->next) && scan_arg != &elipsis && scan_arg != &oldstyle);
    }

    expr = CExpr_NewENode(EFUNCCALL);
    expr->cost = 4;
    expr->rtype = tfunc->functype;
#if MWCC_ARM
    ENode_SetQuals(expr, tfunc->qual);
#else
    expr->flags = tfunc->qual & ENODE_FLAG_QUALS;
#endif
    expr->data.funccall.funcref = funcexpr;
    expr->data.funccall.args = arg_exprs;
    expr->data.funccall.functype = tfunc;
    return CExpr_AdjustFunctionCall(expr);
}
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (998)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -1 // b95 asserts
static Boolean accept_conversion_type(Type* type, short mode) {
    switch (mode) {
        case 0:
            return IS_TYPE_INT(type);
        case 1:
            return IS_TYPE_INT_OR_FLOAT(type);
        case 2:
            return IS_TYPE_INT_OR_FLOAT(type) || IS_TYPE_POINTER_ONLY(type);
        case 3:
            return IS_TYPE_POINTER_ONLY(type);
        default:
#if MWCCPSP
            CError_FATAL(4911);
#else
#if OLD_IS(OLD_233)
            CError_FATAL(3728);
#else
            CError_FATAL(3912);
#endif
#endif
            return FALSE;
    }
}
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

//! @matching_workaround the result is held in an int for the sign extension after the call
static ENode* CExpr_OperatorConversion(ENode* expr, Type* type, UInt32 qual) {
#if MWCCPSP
    int result;

#endif
    if (IS_TYPE_CLASS(expr->rtype) && type) {
#if MWCCPSP
        if ((result = user_assign_check(expr, type, qual, TRUE, FALSE, TRUE))) {
#else
        if (user_assign_check(expr, type, qual, TRUE, FALSE, TRUE)) {
#endif
            return assign_node;
        }
        CError_Error(ERR_ILLEGAL_OPERAND);
    }
    return expr;
}

static Boolean wild_conversion_check(ENode* left, ENode* right, Conversion* conv) {
    ConversionIterator iter;
    Object* obj;

    Type* check;
    Type* left_type;
    Type* right_type;

    left_type = right_type = NULL;
    if (IS_TYPE_CLASS(left->rtype)) {
        CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(left->rtype));
        while ((obj = CExpr_ConversionIteratorNext(&iter))) {
            check = TYPE_FUNC(obj->type)->functype;
            if (accept_conversion_type(check, 2)) {
                while ((obj = CExpr_ConversionIteratorNext(&iter))) {
                    if (accept_conversion_type(TYPE_FUNC(obj->type)->functype, 2)) {
                        CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                    }
                }
                left_type = check;
                goto found_left;
            }
        }
        return FALSE;
    }
found_left:
    if (IS_TYPE_CLASS(right->rtype)) {
        CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(right->rtype));
        while ((obj = CExpr_ConversionIteratorNext(&iter))) {
            check = TYPE_FUNC(obj->type)->functype;
            if (accept_conversion_type(check, 2)) {
                while ((obj = CExpr_ConversionIteratorNext(&iter))) {
                    if (accept_conversion_type(TYPE_FUNC(obj->type)->functype, 2)) {
                        CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                    }
                }
                right_type = check;
                goto found_right;
            }
        }
        return FALSE;
    }
found_right:
    conv->expression = NULL;
    conv->left = CExpr_OperatorConversion(left, left_type, 0);
    conv->right = CExpr_OperatorConversion(right, right_type, 0);
    return TRUE;
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
static Boolean monadic_conversion_check(ENode* expr, short which, Conversion* conv) {
    ConversionIterator iter;
    Object* obj;
    Type* check;

    if (!IS_TYPE_CLASS(expr->rtype)) {
        return FALSE;
    }

    if ((int)which == 4) {
        which = 2;
    } else if ((int)which == 5) {
        which = 1;
    }

    CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(expr->rtype));
    while ((obj = CExpr_ConversionIteratorNext(&iter))) {
        check = TYPE_FUNC(obj->type)->functype;
        if (accept_conversion_type(check, which)) {
            while ((obj = CExpr_ConversionIteratorNext(&iter))) {
                if (accept_conversion_type(TYPE_FUNC(obj->type)->functype, which)) {
                    CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                }
            }

            conv->expression = NULL;
            conv->left = CExpr_OperatorConversion(expr, check, 0);
            conv->right = NULL;
            return TRUE;
        }
    }

    return FALSE;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (998)
#endif
static Boolean is_legal_type_combination(Type* left, Type* right, short mode) {
    short left_type;
    short right_type;

    if (IS_TYPE_ENUM(left)) {
        left = TYPE_ENUM(left)->enumtype;
    }
    if (IS_TYPE_ENUM(right)) {
        right = TYPE_ENUM(right)->enumtype;
    }

    if (IS_TYPE_REFERENCE(left)) {
        left = TYPE_POINTER(left)->target;
    }
    if (IS_TYPE_REFERENCE(right)) {
        right = TYPE_POINTER(right)->target;
    }

    left_type = left->type;
    right_type = right->type;
    switch (mode) {
        case 3:
            if (left_type != TYPEPOINTER || right_type != TYPEPOINTER) {
                return FALSE;
            }
use_cpp_typeequal:
            diadic_arg1.type = left;
            diadic_arg2.type = right;
            return iscpp_typeequal(left, right);
        case 7:
            if ((left_type == TYPEPOINTER && right_type == TYPEINT) ||
                (left_type == TYPEINT && right_type == TYPEPOINTER)) {
                diadic_arg1.type = left;
                diadic_arg2.type = right;
                return TRUE;
            }
            return FALSE;
        case 6:
            if ((left_type == TYPEPOINTER && right_type == TYPEINT) ||
                (left_type == TYPEINT && right_type == TYPEPOINTER)) {
                diadic_arg1.type = left;
                diadic_arg2.type = right;
                return TRUE;
            }
        case 2:
            if (left_type == TYPEPOINTER || right_type == TYPEPOINTER) {
                goto use_cpp_typeequal;
            }
        case 1:
mode1:
            if (left_type == TYPEFLOAT || right_type == TYPEFLOAT) {
                if (left_type == TYPEFLOAT) {
                    if (right_type == TYPEFLOAT) {
                        if (TYPE_INTEGRAL(right)->integral > TYPE_INTEGRAL(left)->integral) {
                            left = right;
                        }
                        diadic_arg1.type = diadic_arg2.type = left;
                        return TRUE;
                    }
                    if (right_type != TYPEINT) {
                        return FALSE;
                    }
                    diadic_arg1.type = diadic_arg2.type = left;
                    return TRUE;
                }
                if (left_type != TYPEINT) {
                    return FALSE;
                }
                diadic_arg1.type = diadic_arg2.type = right;
                return TRUE;
            }
        case 0:
            if (left_type != TYPEINT || right_type != TYPEINT) {
                return FALSE;
            }
            if (TYPE_INTEGRAL(right)->integral > TYPE_INTEGRAL(left)->integral) {
                left = right;
            }
            if (TYPE_INTEGRAL(left)->integral < IT_INT) {
                left = TYPE(&stsignedint);
            }
            diadic_arg1.type = diadic_arg2.type = left;
            return TRUE;
        case 4:
            if (left_type == TYPEPOINTER) {
                if (right_type != TYPEINT) {
                    return FALSE;
                }
                diadic_arg1.type = left;
                diadic_arg2.type = right;
                return TRUE;
            }
            if (right_type == TYPEPOINTER) {
                if (left_type != TYPEINT) {
                    return FALSE;
                }
                diadic_arg1.type = left;
                diadic_arg2.type = right;
                return TRUE;
            }
            goto mode1;
        case 5:
            if (left_type == TYPEPOINTER) {
                if (right_type == TYPEPOINTER) {
                    goto use_cpp_typeequal;
                }
                if (right_type != TYPEINT) {
                    return FALSE;
                }
                diadic_arg1.type = left;
                diadic_arg2.type = right;
                return TRUE;
            }
            goto mode1;
        default:
#if MWCCPSP
            CError_FATAL(5131);
#else
#if OLD_IS(OLD_233)
            CError_FATAL(3948);
#else
            CError_FATAL(4132);
#endif
#endif
            return FALSE;
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

static void match_class_type_conversion(
    ArgMatch* match, ENode* left, ENode* right, ENodeList* list, short which
) {
    ConversionIterator iter;
    Object* obj;

    if (which == 6) {
        if (!ENODE_IS(right, EINTCONST) ||
            !CInt64_IsZero(&right->data.intval) ||
            !IS_TYPE_INT(right->rtype)) {
            which = 2;
        }
    }

    CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(left->rtype));
    while ((obj = CExpr_ConversionIteratorNext(&iter))) {
        if (is_legal_type_combination(TYPE_FUNC(obj->type)->functype, right->rtype, which)) {
            MatchOverloadFunc(obj, &diadic_arg1, list, match);
            if (match->object == obj) {
                cexpr_left_conversion_type = diadic_arg1.type;
                cexpr_right_conversion_type = diadic_arg2.type;
            }
        }
    }
}

static void match_type_class_conversion(
    ArgMatch* match, ENode* left, ENode* right, ENodeList* list, short which
) {
    ConversionIterator iter;
    Object* obj;

    if (which == 6) {
        if (!ENODE_IS(left, EINTCONST) ||
            !CInt64_IsZero(&left->data.intval) ||
            !IS_TYPE_INT(left->rtype)) {
            which = 2;
        }
    }

    CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(right->rtype));
    while ((obj = CExpr_ConversionIteratorNext(&iter))) {
        if (is_legal_type_combination(left->rtype, TYPE_FUNC(obj->type)->functype, which)) {
            MatchOverloadFunc(obj, &diadic_arg1, list, match);
            if (match->object == obj) {
                cexpr_left_conversion_type = diadic_arg1.type;
                cexpr_right_conversion_type = diadic_arg2.type;
            }
        }
    }
}

static void match_class_class_conversion(
    ArgMatch* match, ENode* left, ENode* right, ENodeList* list, short which
) {
    ConversionIterator iter_left;
    ConversionIterator iter_right;
    Object* obj_left;
    Object* obj_right;

    if (which == 6) {
        which = 2;
    }

    CExpr_ConversionIteratorInit(&iter_left, TYPE_CLASS(left->rtype));
    while ((obj_left = CExpr_ConversionIteratorNext(&iter_left))) {
        CExpr_ConversionIteratorInit(&iter_right, TYPE_CLASS(right->rtype));
        while ((obj_right = CExpr_ConversionIteratorNext(&iter_right))) {
            if (is_legal_type_combination(
                    TYPE_FUNC(obj_left->type)->functype, TYPE_FUNC(obj_right->type)->functype, which
                )) {
                MatchOverloadFunc(obj_left, &diadic_arg1, list, match);
                if (match->object == obj_left) {
                    cexpr_left_conversion_type = diadic_arg1.type;
                    cexpr_right_conversion_type = diadic_arg2.type;
                }
            }
        }
    }
}

Boolean CExpr_CheckOperatorConversion(
    short token, ENode* left, ENode* right, ENodeList* list, Conversion* conv
) {
    ArgMatch match;
    short which;

    switch (token) {
        case '*':
            if (!right) {
                which = 3;
                break;
            }
        case '/':
            which = 1;
            break;
        case '&':
            if (!right) {
                return FALSE;
            }
        case '%':
        case '^':
        case '|':
        case '~':
        case TK_SHL:
        case TK_SHR:
            which = 0;
            break;
        case '[':
            which = 7;
            break;
        case '+':
            which = 4;
            break;
        case '-':
            which = 5;
            break;
        case '!':
        case ':':
        case '<':
        case '>':
        case TK_LESS_EQUAL:
        case TK_GREATER_EQUAL:
            which = 2;
            break;
        case TK_LOGICAL_EQ:
        case TK_LOGICAL_NE:
            which = 6;
            break;
        case TK_LOGICAL_OR:
        case TK_LOGICAL_AND:
            return wild_conversion_check(left, right, conv);
        default:
            return FALSE;
    }

    if (!right) {
        return monadic_conversion_check(left, which, conv);
    }

    cexpr_left_conversion_type = cexpr_right_conversion_type = NULL;
    memclrw(&match, sizeof(ArgMatch));

    if (IS_TYPE_CLASS(left->rtype)) {
        if (IS_TYPE_CLASS(right->rtype)) {
            match_class_class_conversion(&match, left, right, list, which);
        } else {
            match_class_type_conversion(&match, left, right, list, which);
        }
    } else {
        if (IS_TYPE_CLASS(right->rtype)) {
            match_type_class_conversion(&match, left, right, list, which);
        } else {
            return FALSE;
        }
    }

    if (!match.object) {
        return FALSE;
    }
    if (match.list) {
        CError_OverloadedFunctionError(match.object, match.list);
    }

    conv->expression = NULL;
    conv->left = CExpr_OperatorConversion(left, cexpr_left_conversion_type, 0);
    conv->right = CExpr_OperatorConversion(right, cexpr_right_conversion_type, 0);
    return TRUE;
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
Boolean CExpr_CheckOperator(short token, ENode* left, ENode* right, Conversion* conv) {
    HashNameNode* name;
    NameResult pr;
    NameResult pr2;
    ENode* expr;
    Object* obj;
    ENodeList* nodes;
    ArgMatch match;
#if MWCCPS2
    TypeClass* memberclass;
#else
    BClassList* path;
#endif
    EMemberInfo* member;
    Object* prev_obj;
    NameSpaceObjectList nonmember_list;
    NameSpaceObjectList member_list;
#if MWCCPS2
    EObjAccess acc;
#endif

    if (!COPTS_T.old_argmatch) {
#if MWCCPS2 // b210 hands operator() to CExpr_OperatorMatch as well
        return CExpr_OperatorMatch(token, left, right, conv);
#else
        if (token == '(') {
            CDecl_CompleteType(left->rtype);
            if (IS_TYPE_CLASS(left->rtype) &&
                CScope_FindClassMemberObject(
                    TYPE_CLASS(left->rtype), &pr, CMangler_OperatorName(token)
                )) {
                if (pr.objects ||
                    (pr.object &&
                     pr.object->otype == OT_OBJECT &&
                     IS_TYPE_FUNC(OBJECT(pr.object)->type))) {
                    member = lalloc(sizeof(EMemberInfo));
                    memclrw(member, sizeof(EMemberInfo));
#if MWCCPSP
                    member->path = NAMERESULT_PATH(&pr);
#else
                    member->path = pr.basePath;
#endif
                    member->expr = left;
                    member->is_qualified = pr.is_qualified;
                    if (!pr.objects) {
                        member->list = galloc(sizeof(NameSpaceObjectList));
                        member->list->next = NULL;
                        member->list->object = pr.object;
                    } else {
                        member->list = pr.objects;
                    }
                    expr = CExpr_NewENode(EMEMBER);
                    expr->rtype = &stvoid;
                    expr->data.emember = member;
                    tk = lex();
                    conv->expression = checkreference(
                        CExpr_MakeFunctionCall(expr, CExpr_ScanExpressionList(TRUE))
                    );
                    conv->left = NULL;
                    conv->right = NULL;
                    tk = lex();
                    return TRUE;
                } else {
                    CError_FATAL(4371);
                }
            }
            return FALSE;
        } else {
            return CExpr_OperatorMatch(token, left, right, conv);
        }
#endif
    }

    if (!IS_TYPE_CLASS(left->rtype)) {
        if (!IS_TYPE_ENUM(left->rtype)) {
            if (!right) {
                return FALSE;
            }
            if (!IS_TYPE_CLASS(right->rtype) && !IS_TYPE_ENUM(right->rtype)) {
                return FALSE;
            }
        }
    } else {
        CDecl_CompleteType(left->rtype);
    }

    memclrw(&match, sizeof(ArgMatch));
    name = CMangler_OperatorName(token);
#if !MWCCPS2 // b210 has no operator() case here
    if (token == '(') {
        if (IS_TYPE_CLASS(left->rtype) &&
            CScope_FindClassMemberObject(TYPE_CLASS(left->rtype), &pr2, name)) {
            if (pr2.objects ||
                (pr2.object &&
                 pr2.object->otype == OT_OBJECT &&
                 IS_TYPE_FUNC(OBJECT(pr2.object)->type))) {
                member = lalloc(sizeof(EMemberInfo));
                memclrw(member, sizeof(EMemberInfo));
#if MWCCPSP
                member->path = NAMERESULT_PATH(&pr2);
#else
                member->path = pr2.basePath;
#endif
                member->expr = left;
                member->is_qualified = pr2.is_qualified;
                if (!pr2.objects) {
                    member->list = galloc(sizeof(NameSpaceObjectList));
                    member->list->next = NULL;
                    member->list->object = pr2.object;
                } else {
                    member->list = pr2.objects;
                }
                expr = CExpr_NewENode(EMEMBER);
                expr->rtype = &stvoid;
                expr->data.emember = member;
                tk = lex();
                conv->expression =
                    checkreference(CExpr_MakeFunctionCall(expr, CExpr_ScanExpressionList(TRUE)));
                conv->left = NULL;
                conv->right = NULL;
                tk = lex();
                return TRUE;
            } else {
                CError_FATAL(4439);
            }
        }
        return FALSE;
    }
#endif

    nodes = lalloc(sizeof(ENodeList));
    nodes->node = left;
    if (right) {
        nodes->next = lalloc(sizeof(ENodeList));
        nodes->next->node = right;
        nodes->next->next = NULL;
    } else {
        nodes->next = NULL;
    }

    obj = NULL;
    if (IS_TYPE_CLASS(left->rtype) &&
        CScope_FindClassMemberObject(TYPE_CLASS(left->rtype), &pr2, name)) {
        if (pr2.object) {
            member_list.next = NULL;
            member_list.object = pr2.object;
            pr2.objects = &member_list;
        } else {
#if MWCCPS2
            CError_ASSERT(5376, pr2.objects); // b210's line
#else
            CError_ASSERT(4470, pr2.objects);
#endif
        }

#if MWCCPS2 // 3.0.1: the class the name was found in at +0x18, the path at +0x1C
        if (token != '=' ||
            ((Type*)pr2.basePath == left->rtype && (TypeClass*)pr2.basePath == pr2.memberclass)) {
#else
#if MWCCPSP
        if (token != '=' ||
            (NAMERESULT_PATH(&pr2)->type == left->rtype && NAMERESULT_PATH(&pr2)->next == NULL)) {
#else
        if (token != '=' || (pr2.basePath->type == left->rtype && pr2.basePath->next == NULL)) {
#endif
#endif
            prev_obj = match.object;
            CExpr_MatchArgList(pr2.objects, NULL, nodes->next, &match, left, FALSE);
            if (prev_obj != match.object) {
                obj = match.object;
#if MWCCPS2
                memberclass = (TypeClass*)pr2.basePath;
#elif MWCCPSP
                path = NAMERESULT_PATH(&pr2);
#else
                path = pr2.basePath;
#endif
            }
        }
    }

    if (CScope_FindNonClassObject(cscope_current, &pr2, name)) {
        if (pr2.object) {
            nonmember_list.next = NULL;
            nonmember_list.object = pr2.object;
            pr2.objects = &nonmember_list;
        }
    } else {
        pr2.objects = NULL;
    }

    if (copts.arg_dep_lookup) {
        pr2.objects = CScope_ArgumentDependentNameLookup(pr2.objects, name, nodes, TRUE);
    }
    if (pr2.objects) {
        CExpr_MatchArgList(pr2.objects, NULL, nodes, &match, NULL, FALSE);
    }

    if (!match.object) {
        if (!IS_TYPE_CLASS(left->rtype) && (!right || !IS_TYPE_CLASS(right->rtype))) {
            return FALSE;
        }
        return CExpr_CheckOperatorConversion(token, left, right, nodes, conv);
    }

    if (!(token == '&' && !right) && (token != ',')) {
        if (!IS_TYPE_CLASS(left->rtype) &&
            (!right || !IS_TYPE_CLASS(right->rtype)) &&
            match.userconversions) {
            return FALSE;
        }
        if (right &&
            match.userconversions == 2 &&
            CExpr_CheckOperatorConversion(token, left, right, nodes, conv)) {
            return TRUE;
        }
    }

    if (match.list) {
        CError_OverloadedFunctionError(match.object, match.list);
    }

#if MWCCPS2
    // b210 calls the 3.0.1 CExpr_GenericFuncCall301; both class and path
    // carry the lookup's +0x18 there
    if (match.object == obj) {
        memclrw(&acc, sizeof(EObjAccess));
        acc.tclass = memberclass;
        acc.memberclass = memberclass;
        acc.list = NULL;
        acc.expr = nodes->node;
        conv->expression = CExpr_GenericFuncCall301(&acc, match.object, nodes->next, FALSE, TRUE);
    } else {
        memclrw(&acc, sizeof(EObjAccess));
        acc.list = NULL;
        acc.expr = NULL;
        acc.tclass = NULL;
        acc.memberclass = NULL;
        conv->expression = CExpr_GenericFuncCall301(&acc, match.object, nodes, FALSE, TRUE);
    }
#else
    if (match.object == obj) {
        conv->expression = CExpr_GenericFuncCall(
            path, nodes->node, FALSE, match.object, NULL, NULL, nodes->next, FALSE, FALSE, TRUE
        );
    } else {
        conv->expression = CExpr_GenericFuncCall(
            NULL, NULL, FALSE, match.object, NULL, NULL, nodes, FALSE, FALSE, TRUE
        );
    }
#endif

    conv->expression = checkreference(conv->expression);
    conv->left = NULL;
    conv->right = NULL;
    return TRUE;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

static inline int IS_FUNC_LIST(NameSpaceObjectList* list) {
    return list->object->otype == OT_OBJECT && IS_TYPE_FUNC(OBJECT(list->object)->type);
}

static inline Boolean IS_TEMPL_FUNC_LIST(NameSpaceObjectList* list) {
    return IS_FUNC_LIST(list) && (TYPE_FUNC(OBJECT(list->object)->type)->flags & FUNC_IS_TEMPL);
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
ENode* CExpr_ConstructObject(
    TypeClass* tclass,
    ENode* addr_expr,
    ENodeList* args,
    Boolean asObject,
    Boolean mostDerived,
    Boolean forceCtor,
    Boolean checkAccess,
    Boolean allowExplicit
) {
    ENode* expr;
    NameSpaceObjectList* ctorlist;
#if MWCC_PS2_SHARED
    EObjAccess acc;
#else
    BClassList path;
#endif
    NameSpaceObjectList* scan;
    NameSpaceObjectList* copy;

#if MWCC_PS2_SHARED
    CError_ASSERT(5528, IS_TYPE_POINTER_ONLY(addr_expr->rtype));
#else
    CError_ASSERT(4602, IS_TYPE_POINTER_ONLY(addr_expr->rtype));
#endif

    addr_expr = makemonadicnode(addr_expr, EINDIRECT);
    addr_expr->rtype = TYPE(tclass);

    if (!forceCtor &&
        args &&
        !args->next &&
        (expr = args->node)->rtype == TYPE(tclass) &&
        !CClass_CopyConstructor(tclass)) {
#if MWCC_PS2_SHARED
        CError_ASSERT(5538, IS_TYPE_CLASS(addr_expr->rtype));
#else
        CError_ASSERT(4612, IS_TYPE_CLASS(addr_expr->rtype));
#endif
        addr_expr = makediadicnode(addr_expr, args->node, EASS);
        if (!asObject) {
            addr_expr = getnodeaddress(addr_expr, FALSE);
        }
        return addr_expr;
    }

    ctorlist = CClass_Constructor(tclass);
    if (ctorlist && args && !args->next && args->node->rtype == TYPE(tclass)) {
        for (scan = ctorlist; scan; scan = scan->next) {
            if (IS_TEMPL_FUNC_LIST(scan)) {
                scan = NULL;
                for (; ctorlist; ctorlist = ctorlist->next) {
                    if (!IS_TEMPL_FUNC_LIST(ctorlist)) {
                        copy = lalloc(sizeof(NameSpaceObjectList));
                        *copy = *ctorlist;
                        copy->next = scan;
                        scan = copy;
                    }
                }
                ctorlist = scan;
                break;
            }
        }
    }

    if (ctorlist) {
        if (tclass->flags & CLASS_HAS_VBASES) {
            ENodeList* list = lalloc(sizeof(ENodeList));
            list->next = args;
            args = list;
            list->node = intconstnode(TYPE(&stsignedshort), mostDerived ? 1 : 0);
        }
#if MWCC_PS2_SHARED
        memclrw(&acc, sizeof(EObjAccess));
        acc.list = ctorlist;
        acc.expr = addr_expr;
        acc.tclass = tclass;
        acc.memberclass = tclass;
        addr_expr = CExpr_GenericFuncCall301(&acc, NULL, args, !allowExplicit, checkAccess);
        if (ENODE_IS2(addr_expr, EFUNCCALL, EFUNCCALLP)) {
            addr_expr->rtype = CDecl_NewPointerType(TYPE(tclass));
        }
        if (asObject) {
            addr_expr = makemonadicnode(addr_expr, EINDIRECT);
            addr_expr->rtype = TYPE(tclass);
        }
        return addr_expr;
#else
        path.next = NULL;
        path.type = TYPE(tclass);
        expr = CExpr_GenericFuncCall(
            &path, addr_expr, FALSE, NULL, ctorlist, NULL, args, !allowExplicit, FALSE, checkAccess
        );
        if (ENODE_IS2(expr, EFUNCCALL, EFUNCCALLP)) {
            expr->rtype = CDecl_NewPointerType(TYPE(tclass));
        }
        if (asObject) {
            expr = makemonadicnode(expr, EINDIRECT);
            expr->rtype = TYPE(tclass);
        }
        return expr;
#endif
    } else {
        if (args) {
#if MWCC_PS2_SHARED
            if (args->next == NULL && ENODE_IS(addr_expr, EINDIRECT)) {
#else
            if (!args->next && ENODE_IS(addr_expr, EINDIRECT)) {
#endif
                return makediadicnode(
                    addr_expr, CExpr_AssignmentPromotion(args->node, TYPE(tclass), 0, TRUE), EASS
                );
            }
            CError_Error(ERR_ILLEGAL_INITIALIZATION);
        }
        return addr_expr;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

static ENode* CExpr_DeleteFuncCall(Object* obj, ENode* arg, Type* type, Boolean include_size) {
    ENode* expr;
    ENodeList* list;

#if MWCCPSP || MWCC_OLD_LATE
    expr = CExpr_NewENode(EFUNCCALL);
#else
    expr = lalloc(sizeof(ENode));
    expr->type = EFUNCCALL;
#endif
    expr->cost = 4;
#if !MWCC_OLD_LATE
    expr->flags = 0;
#endif
    expr->rtype = &stvoid;
    expr->data.funccall.funcref = create_objectrefnode(obj);
    expr->data.funccall.functype = TYPE_FUNC(obj->type);
    obj->flags |= OBJECT_USED;

    list = lalloc(sizeof(ENodeList));
    list->node = arg;
    expr->data.funccall.args = list;

    if (include_size) {
        list->next = lalloc(sizeof(ENodeList));
        list->next->node = nullnode();
        CInt64_SetLong(&list->next->node->data.intval, type->size);
        list->next->node->rtype = CABI_GetSizeTType();
        list->next->next = NULL;
    } else {
        list->next = NULL;
    }

    return expr;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-33)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (976)
#endif
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3177 // b137 asserts
#endif
static ENode* CExpr_CopyPlacementNewArg(ENodeList* list) {
    switch (list->node->type) {
        case EINDIRECT:
            if (!ENODE_IS(list->node->data.monadic, EOBJREF)) {
                break;
            }
            if (list->node->data.monadic->data.objref->datatype != DLOCAL &&
                !is_const_object(list->node->data.monadic->data.objref)) {
                break;
            }
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case EARGOBJ:
        case ELOCOBJ:
#if !MWCCPSP // not a 3.0.1 node kind
        case EOBJLIST:
#endif
#if !MWCC_OLD
        case EVECTOR128CONST:
#endif
            return CInline_CopyExpression(list->node, CopyModeLocal);
        default:
            break;
    }

    switch (list->node->rtype->type) {
        default:
#if MWCCPSP
            CError_FATAL(5703);
#else
            CError_FATAL(4759);
#endif
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEENUM:
        case TYPESTRUCT:
        case TYPECLASS:
        case TYPEMEMBERPOINTER:
        case TYPEPOINTER:
        case TYPEOBJCID:
            return CExpr_GetETEMPCopy(list->node);
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

static ENode* CExpr_PlacementDeleteCall(
    Type* type, ENode* expr, Object* obj, Boolean isArray, Boolean isGlobal
) {
    ENodeList* list;
    Object* funcobj;
    ENode* result;
    ENodeList* inputarg;
    Boolean includeSize;

    CError_ASSERT(
        4785, ENODE_IS(expr, EFUNCCALL) && ENODE_IS(expr->data.funccall.funcref, EOBJREF)
    );

    funcobj = expr->data.funccall.funcref->data.objref;
    CError_ASSERT(
        4789,
        IS_TYPE_FUNC(funcobj->type) &&
            TYPE_FUNC(funcobj->type)->args &&
            TYPE_FUNC(funcobj->type)->args->next
    );

    funcobj = CParser_FindDeallocationObject(
        type, TYPE_FUNC(funcobj->type)->args->next, isArray, isGlobal, &includeSize
    );
    if (!funcobj) {
        return NULL;
    }

    result = CExpr_NewENode(EFUNCCALL);
    result->type = EFUNCCALL;
    result->cost = 4;
    result->rtype = &stvoid;
    result->data.funccall.funcref = create_objectrefnode(funcobj);
    result->data.funccall.functype = TYPE_FUNC(funcobj->type);
    funcobj->flags |= OBJECT_USED;

    list = lalloc(sizeof(ENodeList));
    list->node = create_objectnode(obj);
    result->data.funccall.args = list;

#if MWCCPSP
    CError_ASSERT(5761, (inputarg = expr->data.funccall.args) && (inputarg = inputarg->next));
#else
    CError_ASSERT(4813, (inputarg = expr->data.funccall.args) && (inputarg = inputarg->next));
#endif

    do {
        list->next = lalloc(sizeof(ENodeList));
        list = list->next;
        list->node = CExpr_CopyPlacementNewArg(inputarg);
        inputarg = inputarg->next;
    } while (inputarg);
    list->next = NULL;

    return result;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

static Type* scan_type_name(UInt32* qual) {
    DeclInfo di;
    memclrw(&di, sizeof(DeclInfo));

    CParser_GetDeclSpecs(&di, FALSE);
    di.isNewExpression = TRUE;
    scandeclarator(&di);

    if (di.name) {
        CError_Error(ERR_ILLEGAL_TYPE);
    }

    firstarrayexpr = di.arrayBound;
    *qual = di.qual;
    return di.thetype;
}

static UInt32 cv_qualifier_list(void) {
    UInt32 qual;
    int t;

    qual = 0;
    t = tk = lex();
    while (t >= TK_CONST && t <= TK_ASM) {
        switch (t) {
            case TK_CONST:
                if (qual & Q_CONST) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                qual |= Q_CONST;
                break;
            case TK_VOLATILE:
                if (qual & Q_VOLATILE) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                qual |= Q_VOLATILE;
                break;
            default:
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
        }

        t = tk = lex();
    }

    return qual;
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
static void scan_new_declarator(DeclInfo* di, Boolean isFirst) {
    NameResult pr;
    SInt32 size;
    ENode* expr;

    switch (tk) {
        case '*':
            makethetypepointer(di, cv_qualifier_list());
            if (tk != '[') {
                scan_new_declarator(di, isFirst);
            }
            break;
        case TK_IDENTIFIER:
        case TK_COLON_COLON:
#if MWCCPSP
            if (CSCOPE_PARSEQUALNS(&pr, TRUE, FALSE) &&
#else
            if (CScope_ParseQualifiedNameSpace(&pr, TRUE, FALSE) &&
#endif
                pr.nspace &&
                pr.nspace->theclass &&
                tk == '*') {
                makememberpointertype(di, pr.nspace->theclass, cv_qualifier_list());
                if (tk != '[') {
                    scan_new_declarator(di, isFirst);
                }
            } else {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
    }

    if (tk == '[') {
        tk = lex();
        expr = expression();

        if (IS_TYPE_ENUM(expr->rtype)) {
            expr->rtype = TYPE_ENUM(expr->rtype)->enumtype;
        }
        if (!IS_TYPE_INT(expr->rtype)) {
            CError_Error(ERR_ILLEGAL_TYPE);
        }

        if (tk != ']') {
            CError_Error(ERR_RBRACKET_EXPECTED);
        } else {
            tk = lex();
        }

        if (tk == '[') {
            scan_new_declarator(di, FALSE);
        }

        if (CanCreateObject(di->thetype) && IsCompleteType(di->thetype)) {
            di->thetype = CDecl_NewArrayType(di->thetype, 0);
            if (!ENODE_IS(expr, EINTCONST)) {
                size = 1;
                if (!isFirst) {
                    CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                } else {
                    firstarrayexpr = expr;
                }
            } else {
                size = CInt64_GetULong(&expr->data.intval);
            }
            TYPE_POINTER(di->thetype)->size = size * TYPE_POINTER(di->thetype)->target->size;
        } else {
            CError_Error(ERR_ILLEGAL_ARRAY_DEFINITION);
        }
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

static Type* scan_new_type_name(UInt32* qual) {
    DeclInfo di;
    memclrw(&di, sizeof(DeclInfo));

    di.isNewTypeId = TRUE;
    CParser_GetDeclSpecs(&di, FALSE);
    scan_new_declarator(&di, TRUE);

    *qual = di.qual;
    return di.thetype;
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
static ENode* CExpr_NewAlloc(Type* type, ENodeList* args, Boolean isGlobal, Boolean isArray) {
    NameSpaceObjectList* list;
    Object* obj;
    Boolean found;
    HashNameNode* name;
    NameResult pr;

    found = FALSE;
    if (!isGlobal && IS_TYPE_CLASS(type)) {
        list = NULL;
        obj = NULL;
        name = (isArray && copts.array_new_delete) ? newa_fobj->name : newp_fobj->name;
        if (CScope_FindClassMemberObject(TYPE_CLASS(type), &pr, name)) {
            list = pr.objects;
            obj = OBJECT(pr.object);
            CError_ASSERT(4968, list || obj);
            found = TRUE;
        } else if (TYPE_CLASS(type)->flags & CLASS_HANDLEOBJECT) {
            CError_ASSERT(4975, !isArray);
            obj = newh_func;
            found = TRUE;
        }
    }

    if (!found) {
        if (isArray && copts.array_new_delete) {
            list = &newa_fobj->first;
        } else {
            list = &newp_fobj->first;
        }
        obj = NULL;
    }

    return CExpr_GenericFuncCall(NULL, NULL, FALSE, obj, list, NULL, args, FALSE, FALSE, TRUE);
}

static ENode* CExpr_NewExceptionSafeAlloc(
    Type* type, ENode* node, ENodeList* args, Boolean isArray, Boolean isGlobal, Object** objptr
) {
    Object* obj;
    ENode* result;
    ENode* catchexpr;
    Object* deletefunc;
    Boolean include_size;

    if (!cscope_currentfunc || !copts.delete_exception || !copts.exceptions) {
        return NULL;
    }

    obj = create_temp_object(TYPE(&void_ptr));
    *objptr = obj;
    deletefunc = NULL;
    catchexpr = NULL;
    include_size = FALSE;
    if (args) {
        catchexpr = CExpr_PlacementDeleteCall(type, node, obj, isArray, isGlobal);
    } else {
        deletefunc = CParser_FindDeallocationObject(type, NULL, isArray, isGlobal, &include_size);
    }

    if (!deletefunc && !catchexpr) {
        return NULL;
    }

#if MWCCPSP
    result = CEXPR_COPYENODE(node);
#else
#if MWCC_OLD_LATE
    result = CExpr_CopyENode(node);
#else
    result = lalloc(sizeof(ENode));
    *result = *node;
#endif
#endif
    node = makediadicnode(create_objectnode(obj), node, EASS);
    if (!catchexpr && !include_size) {
        result->type = ENEWEXCEPTION;
        result->data.newexception.initexpr = node;
        result->data.newexception.tryexpr = NULL;
        result->data.newexception.pointertemp = obj;
        result->data.newexception.deletefunc = deletefunc;
    } else {
        if (!catchexpr) {
            catchexpr =
                CExpr_DeleteFuncCall(deletefunc, create_objectnode(obj), type, include_size);
        }
        result->type = EINITTRYCATCH;
        result->data.itc.initexpr = node;
        result->data.itc.tryexpr = NULL;
        result->data.itc.result = create_objectnode(obj);
        result->data.itc.catchexpr = catchexpr;
    }

    return result;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-33)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1049)
#endif
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -2132 // b137 asserts
#endif
static ENode* CExpr_NewExceptionSafeInit(ENode* expr, ENode* tryexpr) {
    switch (expr->type) {
        case ENEWEXCEPTION:
            expr->data.newexception.tryexpr = tryexpr;
            break;
        case EINITTRYCATCH:
            expr->data.itc.tryexpr = tryexpr;
            break;
        default:
            CError_FATAL(5089);
    }
    return expr;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
static ENode* CExpr_NewArray(Type* type, UInt32 qual, ENodeList* nodelist, Boolean isGlobal) {
    Type* tptr;
    Type* sizetype;
    Type* innertype;
    ENode* result;
    Object* ctor;
    Object* dtor;
    ENodeList* newlist;
    ENode* ass;
    ENode* etemp;
    ENode* mul;
    SInt32 count;
    ENode* newalloc;
    ENode* newESalloc;
    Object* tempobj;
    ENode* callexpr;

    tptr = CDecl_NewPointerType(TYPE_POINTER(type)->target);
    sizetype = CABI_GetSizeTType();
    innertype = TYPE_POINTER(type)->target;
    while (IS_TYPE_ARRAY(innertype)) {
        innertype = TYPE_POINTER(innertype)->target;
    }

    if (!CanAllocObject(innertype) || !IsCompleteType(innertype)) {
        return nullnode();
    }

    newlist = lalloc(sizeof(ENodeList));
    newlist->next = nodelist;
    if (tk == '(') {
        tk = lex();
        if (CExpr_ScanExpressionList(TRUE)) {
            CError_Error(ERR_ILLEGAL_INITIALIZATION);
        }
        if (tk == ')') {
            tk = lex();
        } else {
            CError_Error(ERR_RPAREN_EXPECTED);
        }
    }

    if (!IS_TYPE_CLASS(innertype) || CClass_IsPODClass(TYPE_CLASS(innertype))) {
        newlist->node = intconstnode(sizetype, type->size);
        if (firstarrayexpr) {
            newlist->node = makediadicnode(newlist->node, promote(firstarrayexpr, sizetype), EMUL);
            optimizecomm(newlist->node);
        }
        result = CExpr_NewAlloc(innertype, newlist, isGlobal, TRUE);
        result->rtype = tptr;
        result->flags |= (qual & ENODE_FLAG_QUALS);
        return result;
    }

    ctor = NULL;
    if (CClass_Constructor(TYPE_CLASS(innertype))) {
        ctor = CClass_DefaultConstructor(TYPE_CLASS(innertype));
        if (ctor) {
            ctor->flags |= OBJECT_USED;
        } else {
            ctor = CClass_DummyDefaultConstructor(TYPE_CLASS(innertype));
            if (!ctor) {
                CError_Error(ERR_CLASS_NO_DEFAULT_CONSTRUCTOR);
            }
        }
    }

    dtor = CClass_Destructor(TYPE_CLASS(innertype));
    if (dtor) {
        dtor = CABI_GetDestructorObject(dtor, CABIDestroyComplete);
    }

    ass = NULL;
    if (firstarrayexpr) {
        etemp = CExpr_NewETEMPNode(sizetype, TRUE);
        mul = promote(firstarrayexpr, sizetype);
        if ((count = innertype->size ? type->size / innertype->size : 0) > 1) {
            mul = makediadicnode(mul, intconstnode(sizetype, count), EMUL);
            optimizecomm(mul);
        }
        ass = makediadicnode(CExpr_DerefETEMPCopy(etemp), mul, EASS);
        mul = makediadicnode(
            CExpr_DerefETEMPCopy(etemp), intconstnode(sizetype, innertype->size), EMUL
        );
        optimizecomm(mul);
        mul = makediadicnode(mul, intconstnode(sizetype, 16), EADD);
        optimizecomm(mul);
        newlist->node = mul;
        etemp = CExpr_DerefETEMPCopy(etemp);
    } else {
        newlist->node = intconstnode(sizetype, type->size + 16);
        count = innertype->size ? type->size / innertype->size : 0;
        etemp = intconstnode(sizetype, count);
    }

    newalloc = CExpr_NewAlloc(innertype, newlist, isGlobal, TRUE);
    newalloc->rtype = tptr;
    newESalloc =
        CExpr_NewExceptionSafeAlloc(innertype, newalloc, nodelist, TRUE, isGlobal, &tempobj);
    if (newESalloc) {
        callexpr = CExpr_FuncCallSix(
            cnar_func,
            create_objectnode(tempobj),
            ctor ? create_objectrefnode(ctor) : nullnode(),
            dtor ? create_objectrefnode(dtor) : nullnode(),
            intconstnode(sizetype, innertype->size),
            etemp,
            NULL
        );
        result = CExpr_NewExceptionSafeInit(
            newESalloc, makediadicnode(create_objectnode(tempobj), callexpr, EASS)
        );
    } else {
        result = CExpr_FuncCallSix(
            cnar_func,
            newalloc,
            ctor ? create_objectrefnode(ctor) : nullnode(),
            dtor ? create_objectrefnode(dtor) : nullnode(),
            intconstnode(sizetype, innertype->size),
            etemp,
            NULL
        );
    }

    if (ass) {
        result = makecommaexpression(ass, result);
    }
    result->rtype = tptr;
    result->flags |= (qual & ENODE_FLAG_QUALS);
    return result;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

static ENode* CExpr_NewSimpleClass(TypeClass* tclass, ENode* expr, ENodeList* args) {
    ENode* precomp;
    ENode* nullcheck;

#if MWCCPSP
    precomp = CEXPR_COPYENODE(expr);
#else
#if MWCC_OLD_LATE
    precomp = CExpr_CopyENode(expr);
#else
    precomp = lalloc(sizeof(ENode));
    *precomp = *expr;
#endif
#endif
    precomp->type = EPRECOMP;
    precomp->data.precompid = CParser_GetUniqueID();

#if MWCCPSP
    nullcheck = CEXPR_COPYENODE(expr);
#else
#if MWCC_OLD_LATE
    nullcheck = CExpr_CopyENode(expr);
#else
    nullcheck = lalloc(sizeof(ENode));
    *nullcheck = *expr;
#endif
#endif
    nullcheck->type = ENULLCHECK;
    nullcheck->cost = 4;
    nullcheck->data.nullcheck.nullcheckexpr = expr;
    nullcheck->data.nullcheck.condexpr =
        CExpr_ConstructObject(tclass, precomp, args, FALSE, TRUE, TRUE, TRUE, TRUE);
    nullcheck->data.nullcheck.precompid = precomp->data.precompid;
    return nullcheck;
}

static ENode* CExpr_NewClass(
    TypeClass* tclass, ENode* expr, ENodeList* args1, ENodeList* args2, Boolean isGlobal
) {
    Object* objptr;
    ENode* newESalloc;

    if (!args2 && !isGlobal && CABI_ConstructorCallsNew(tclass)) {
        expr = nullnode();
        expr->rtype = CDecl_NewPointerType(TYPE(tclass));
        return CExpr_ConstructObject(tclass, expr, args1, FALSE, TRUE, TRUE, TRUE, TRUE);
    } else {
        newESalloc =
            CExpr_NewExceptionSafeAlloc(TYPE(tclass), expr, args2, FALSE, isGlobal, &objptr);
        if (newESalloc) {
            return CExpr_NewExceptionSafeInit(
                newESalloc,
                CExpr_ConstructObject(
                    tclass, create_objectnode(objptr), args1, FALSE, TRUE, TRUE, TRUE, TRUE
                )
            );
        } else {
            return CExpr_NewSimpleClass(tclass, expr, args1);
        }
    }
}

#if !MWCCPSP
ENode* scannew(Boolean isGlobal) {
    Type* type;
    UInt32 qual;
    ENodeList* args;
    ENodeList* newargs;
    ENode* expr;
    ENodeList* args2;
    Object* tempobj;
    ENode* newESalloc;
    ENode* tempobj_expr;
    ENode* etemp_expr;
    ENode* indirect_expr;
    ENode* ass;
    ENode* cond;

    type = NULL;
    args = NULL;
    firstarrayexpr = NULL;
    if ((tk = lex()) == '(') {
        tk = lex();
        if (!isdeclaration(1, 1, 1, ')')) {
            args = CExpr_ScanExpressionList(TRUE);
        } else {
            type = scan_type_name(&qual);
        }
        if (tk != ')') {
            CError_Error(ERR_RPAREN_EXPECTED);
        } else {
            tk = lex();
        }
    }

    if (!type) {
        if (tk == '(') {
            tk = lex();
            type = scan_type_name(&qual);
            if (tk != ')') {
                CError_Error(ERR_RPAREN_EXPECTED);
            } else {
                tk = lex();
            }
        } else {
            type = scan_new_type_name(&qual);
        }
    }

    if (IS_TYPE_ARRAY(type)) {
        return CExpr_NewArray(type, qual, args, isGlobal);
    }

    if (IS_TYPE_CLASS(type)) {
        if (TYPE_CLASS(type)->sominfo) {
            return CSOM_New(TYPE_CLASS(type));
        }
#if MWCCPSP
        if (CLASS_OBJCINFO(TYPE_CLASS(type))) {
#else
#if MWCC_OLD
        if (B69_OBJCINFO(TYPE_CLASS(type))) {
#else
        if (TYPE_CLASS(type)->objcinfo) {
#endif
#endif
            return CObjC_New(TYPE_CLASS(type));
        }
    }

    if (!IsCompleteType(type) || !CanAllocObject(type)) {
        return nullnode();
    }

    newargs = lalloc(sizeof(ENodeList));
    newargs->next = args;
    newargs->node = intconstnode(CABI_GetSizeTType(), type->size);

    expr = CExpr_NewAlloc(type, newargs, isGlobal, FALSE);
    expr->rtype = CDecl_NewPointerType(type);
    expr->flags |= (qual & ENODE_FLAG_QUALS);

    if (tk == '(') {
        tk = lex();
        args2 = CExpr_ScanExpressionList(TRUE);
        if (!args2 && !IS_TYPE_CLASS(type)) {
            args2 = lalloc(sizeof(ENodeList));
            memclrw(args2, sizeof(ENodeList));
            args2->node = do_typecast(nullnode(), type, 0);
        }
        if (tk == ')') {
            tk = lex();
        } else {
            CError_Error(ERR_RPAREN_EXPECTED);
        }
    } else {
        args2 = NULL;
    }

    if (ENODE_IS(expr, EINTCONST)) {
        return expr;
    }

    if (IS_TYPE_CLASS(type) && CClass_Constructor(TYPE_CLASS(type))) {
        return CExpr_NewClass(TYPE_CLASS(type), expr, args2, args, isGlobal);
    }

    if (args2) {
        if (args2->next) {
            CError_Error(ERR_ILLEGAL_INITIALIZATION);
            return nullnode();
        }

        newESalloc = CExpr_NewExceptionSafeAlloc(type, expr, args, FALSE, isGlobal, &tempobj);
        if (newESalloc) {
            tempobj_expr = makemonadicnode(create_objectnode(tempobj), EINDIRECT);
            tempobj_expr->rtype = type;
#if MWCC_ARM
            ENode_SetQuals(tempobj_expr, ENODE_QUALS(args2->node));
#else
            tempobj_expr->flags = args2->node->flags & ENODE_FLAG_QUALS;
#endif
            return CExpr_NewExceptionSafeInit(
                newESalloc,
                makediadicnode(
                    tempobj_expr,
                    CExpr_AssignmentPromotion(args2->node, type, newESalloc->flags, TRUE),
                    EASS
                )
            );
        } else {
            etemp_expr = CExpr_GetETEMPCopy(expr);
            indirect_expr = makemonadicnode(etemp_expr, EINDIRECT);
            indirect_expr->rtype = type;
#if MWCC_ARM
            ENode_SetQuals(indirect_expr, ENODE_QUALS(args2->node));
#else
            indirect_expr->flags = args2->node->flags & ENODE_FLAG_QUALS;
#endif
            ass = makediadicnode(
                indirect_expr,
                CExpr_AssignmentPromotion(args2->node, type, indirect_expr->flags, TRUE),
                EASS
            );
            cond = CExpr_NewENode(ECOND);
            cond->cost = 4;
            cond->rtype = &stvoid;
            cond->data.cond.cond = expr;
            cond->data.cond.expr1 = ass;
            cond->data.cond.expr2 = nullnode();
            cond = makecommaexpression(cond, etemp_expr);
            cond->rtype = etemp_expr->rtype;
            cond->flags = etemp_expr->flags;
            return cond;
        }
    } else {
        return expr;
    }
}
#endif

#if MWCCPSP
// 3.0.1 scan_new_declarator: a new[] bound goes to di->arrayBound
extern void func_00522150(DeclInfo* di, Boolean isFirst);
// 3.0.1's new-expression builder
extern ENode* func_005201A0(
    Type* type,
    UInt32 qual,
    ENode* bound,
    ENodeList* placement,
    ENodeList* init,
    Boolean hasInit,
    Boolean isGlobal
);

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts (inlined into func_0051FEE0)
// a parenthesized type-id: new (T)
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -3172 // b137 asserts
#endif
static inline Type* CExpr_NewTypeId301(UInt32* qual, ENode** bound) {
    DeclInfo di;

    memclrw(&di, sizeof(DeclInfo));
    CParser_GetDeclSpecs(&di, FALSE);
    di.isNewExpression = TRUE;
    scandeclarator(&di);
    if (di.name != NULL) {
        CError_Error(ERR_ILLEGAL_TYPE);
    }
    if (di.arrayBound) {
        *bound = di.arrayBound;
        CError_ASSERT(5791, IS_TYPE_ARRAY(di.thetype));
        di.thetype = TYPE_POINTER(di.thetype)->target;
    }
    *qual = di.qual;
    return di.thetype;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

// new T, where T is a new-type-id
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 24 // b137 asserts
#endif
static inline Type* CExpr_NewTypeName301(UInt32* qual, ENode** bound) {
    DeclInfo di;

    memclrw(&di, sizeof(DeclInfo));
    di.isNewTypeId = TRUE;
    CParser_GetDeclSpecs(&di, FALSE);
    func_00522150(&di, TRUE);
    *bound = di.arrayBound;
    *qual = di.qual;
    return di.thetype;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
// 0x51FEE0: new [(placement)] type [(initializer)]
ENode* scannew(Boolean isGlobal) {
    Boolean hasInit;
    ENodeList* placement;
    ENodeList* init;
    ENode* bound;
    Type* type;
    UInt32 qual;

    type = NULL;
    placement = NULL;
    init = NULL;
    bound = NULL;
    hasInit = FALSE;

    if ((tk = lex()) == '(') {
        tk = lex();
        if (!isdeclaration(1, 1, 1, ')')) {
            placement = CExpr_ScanExpressionList(TRUE);
        } else {
            type = CExpr_NewTypeId301(&qual, &bound);
        }
        if (tk != ')') {
            CError_Error(ERR_RPAREN_EXPECTED);
        } else {
            tk = lex();
        }
    }

    if (!type) {
        if (tk == '(') {
            tk = lex();
            type = CExpr_NewTypeId301(&qual, &bound);
            if (tk != ')') {
                CError_Error(ERR_RPAREN_EXPECTED);
            } else {
                tk = lex();
            }
        } else {
            type = CExpr_NewTypeName301(&qual, &bound);
        }
    }

    if (tk == '(') {
        tk = lex();
        init = CExpr_ScanExpressionList(TRUE);
        if (tk != ')') {
            CError_Error(ERR_RPAREN_EXPECTED);
        } else {
            tk = lex();
        }
        hasInit = TRUE;
    }

    return func_005201A0(type, qual, bound, placement, init, hasInit, isGlobal);
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#if MWCCPSP_NATIVE
// native only, until 3.0.1's scan_new_declarator is written: 2.4.7's, with
// the bound it leaves in firstarrayexpr moved to the declarator
void func_00522150(DeclInfo* di, Boolean isFirst) {
    firstarrayexpr = NULL;
    scan_new_declarator(di, isFirst);
    if (firstarrayexpr) {
        di->arrayBound = firstarrayexpr;
        di->thetype = TYPE_POINTER(di->thetype)->target;
    }
}

// native only, until 3.0.1's new-expression builder (0x5201A0) is written:
// the rest of 2.4.7's scannew, with the initializer already parsed
ENode* func_005201A0(
    Type* type,
    UInt32 qual,
    ENode* bound,
    ENodeList* args,
    ENodeList* args2,
    Boolean hasInit,
    Boolean isGlobal
) {
    ENodeList* newargs;
    ENode* expr;
    Object* tempobj;
    ENode* newESalloc;
    ENode* tempobj_expr;
    ENode* etemp_expr;
    ENode* indirect_expr;
    ENode* ass;
    ENode* cond;
    SInt32 size;

    firstarrayexpr = NULL;
    if (bound) {
        // rebuild the array type 2.4.7 expects, with a variable bound in
        // firstarrayexpr
        size = 1;
        if (ENODE_IS(bound, EINTCONST)) {
            size = CInt64_GetULong(&bound->data.intval);
        } else {
            firstarrayexpr = bound;
        }
        type = CDecl_NewArrayType(type, 0);
        TYPE_POINTER(type)->size = size * TYPE_POINTER(type)->target->size;
    }

    if (IS_TYPE_ARRAY(type)) {
        if (args2) {
            CError_Error(ERR_ILLEGAL_INITIALIZATION);
        }
        return CExpr_NewArray(type, qual, args, isGlobal);
    }

    if (IS_TYPE_CLASS(type)) {
        if (TYPE_CLASS(type)->sominfo) {
            return CSOM_New(TYPE_CLASS(type));
        }
        if (CLASS_OBJCINFO(TYPE_CLASS(type))) {
            return CObjC_New(TYPE_CLASS(type));
        }
    }

    if (!IsCompleteType(type) || !CanAllocObject(type)) {
        return nullnode();
    }

    newargs = lalloc(sizeof(ENodeList));
    newargs->next = args;
    newargs->node = intconstnode(CABI_GetSizeTType(), type->size);

    expr = CExpr_NewAlloc(type, newargs, isGlobal, FALSE);
    expr->rtype = CDecl_NewPointerType(type);
    expr->flags |= (qual & ENODE_FLAG_QUALS);

    if (hasInit && !args2 && !IS_TYPE_CLASS(type)) {
        args2 = lalloc(sizeof(ENodeList));
        memclrw(args2, sizeof(ENodeList));
        args2->node = do_typecast(nullnode(), type, 0);
    }

    if (ENODE_IS(expr, EINTCONST)) {
        return expr;
    }

    if (IS_TYPE_CLASS(type) && CClass_Constructor(TYPE_CLASS(type))) {
        return CExpr_NewClass(TYPE_CLASS(type), expr, args2, args, isGlobal);
    }

    if (!args2) {
        return expr;
    }
    if (args2->next) {
        CError_Error(ERR_ILLEGAL_INITIALIZATION);
        return nullnode();
    }

    newESalloc = CExpr_NewExceptionSafeAlloc(type, expr, args, FALSE, isGlobal, &tempobj);
    if (newESalloc) {
        tempobj_expr = makemonadicnode(create_objectnode(tempobj), EINDIRECT);
        tempobj_expr->rtype = type;
#if MWCC_ARM
        ENode_SetQuals(tempobj_expr, ENODE_QUALS(args2->node));
#else
        tempobj_expr->flags = args2->node->flags & ENODE_FLAG_QUALS;
#endif
        return CExpr_NewExceptionSafeInit(
            newESalloc,
            makediadicnode(
                tempobj_expr,
                CExpr_AssignmentPromotion(args2->node, type, newESalloc->flags, TRUE),
                EASS
            )
        );
    }

    etemp_expr = CExpr_GetETEMPCopy(expr);
    indirect_expr = makemonadicnode(etemp_expr, EINDIRECT);
    indirect_expr->rtype = type;
#if MWCC_ARM
    ENode_SetQuals(indirect_expr, ENODE_QUALS(args2->node));
#else
    indirect_expr->flags = args2->node->flags & ENODE_FLAG_QUALS;
#endif
    ass = makediadicnode(
        indirect_expr,
        CExpr_AssignmentPromotion(args2->node, type, indirect_expr->flags, TRUE),
        EASS
    );
    cond = CExpr_NewENode(ECOND);
    cond->cost = 4;
    cond->rtype = &stvoid;
    cond->data.cond.cond = expr;
    cond->data.cond.expr1 = ass;
    cond->data.cond.expr2 = nullnode();
    cond = makecommaexpression(cond, etemp_expr);
    cond->rtype = etemp_expr->rtype;
    cond->flags = etemp_expr->flags;
    return cond;
}
#endif
#endif
#if MWCCPSP

#endif
static ENode* CExpr_DeleteArray(ENode* expr, Type* type, Boolean isGlobal) {
    Object* obj;
    Object* dtor;
    Boolean includeSize;
    ENode* precomp;
    SInt32 precompid;
    ENode* result;

    obj = CParser_FindDeallocationObject(type, NULL, TRUE, isGlobal, &includeSize);

    if (!IS_TYPE_CLASS(type) || CClass_IsPODClass(TYPE_CLASS(type))) {
        return CExpr_DeleteFuncCall(obj, expr, type, includeSize);
    }

    dtor = CClass_Destructor(TYPE_CLASS(type));
    if (dtor || includeSize) {
        if (obj->nspace == cscope_root && !includeSize) {
            return funccallexpr(
                dnar_func, expr, dtor ? create_objectrefnode(dtor) : nullnode(), NULL, NULL
            );
        }
        return funccallexpr(
            dnar3_func,
            expr,
            dtor ? create_objectrefnode(dtor) : nullnode(),
            create_objectrefnode(obj),
            intconstnode(TYPE(&stsignedshort), includeSize)
        );
    }

#if MWCCPSP
    precomp = CEXPR_COPYENODE(expr);
#else
#if MWCC_OLD_LATE
    precomp = CExpr_CopyENode(expr);
#else
    precomp = lalloc(sizeof(ENode));
    *precomp = *expr;
#endif
#endif
    precomp->type = EPRECOMP;
    precomp->data.precompid = precompid = CParser_GetUniqueID();
    precomp = CExpr_DeleteFuncCall(
        obj, makediadicnode(precomp, intconstnode(CABI_GetSizeTType(), 16), ESUB), type, FALSE
    );

    result = CExpr_NewENode(ENULLCHECK);
    result->rtype = &stvoid;
    result->cost = 4;
    result->data.nullcheck.nullcheckexpr = expr;
    result->data.nullcheck.condexpr = precomp;
    result->data.nullcheck.precompid = precompid;

    return result;
}

#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -1 // b119 asserts
// 0x51F530, the delete expression after its operand is parsed. Not 3.0.1's
// code yet: 2.4.7's scandelete, which the native build runs
ENode* func_0051F530(ENode* expr, Boolean isGlobal, Boolean is_array) {
#else
ENode* scandelete(Boolean isGlobal) {
    Boolean is_array;
#endif
    Type* conv_type;
#if !MWCCPSP
    ENode* expr;
#endif
    UInt32 conv_qual;
    Type* innertype;
    Type* t;
    Object* obj;
    Object* dtor;
    ENode* result_expr;
    ENode* precomp_orig;
    SInt32 precompid;
    Boolean is_virtual;
    ENode* nc;
    Boolean includeSize;
    ConversionIterator iter;
    BClassList path;

#if !MWCCPSP
    if ((tk = lex()) == '[') {
        if ((tk = lex()) != ']') {
            CError_Error(ERR_RBRACKET_EXPECTED);
        } else {
            tk = lex();
        }
        is_array = TRUE;
    } else {
        is_array = FALSE;
    }

    expr = cast_expression();
#endif
    if (!IS_TYPE_POINTER_ONLY(expr->rtype)) {
        if (IS_TYPE_CLASS(expr->rtype)) {
            conv_type = NULL;
            CExpr_ConversionIteratorInit(&iter, TYPE_CLASS(expr->rtype));
            while ((obj = CExpr_ConversionIteratorNext(&iter))) {
                TypeFunc* tfunc = TYPE_FUNC(obj->type);
                if (IS_TYPE_POINTER_ONLY(tfunc->functype)) {
                    if (conv_type) {
                        CError_Error(ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
                        break;
                    }
                    conv_type = tfunc->functype;
                    conv_qual = tfunc->qual;
                }
            }
            if (conv_type) {
#if OLD_IS(OLD_233)
                if (!COPTS_T.old_argmatch) {
#else
                if (!copts.old_argmatch) {
#endif
                    expr = CExpr_Convert(expr, conv_type, conv_qual, TRUE, TRUE);
                } else {
                    if (user_assign_check(expr, conv_type, conv_qual, TRUE, FALSE, TRUE)) {
                        expr = assign_node;
                    }
                }
            }
        }
        if (!IS_TYPE_POINTER_ONLY(expr->rtype)) {
            CError_Error(ERR_ILLEGAL_TYPE);
            return nullnode();
        }
    }

    innertype = TYPE_POINTER(expr->rtype)->target;
    if (innertype->size == 0) {
        CDecl_CompleteType(innertype);
    }

    if (IS_TYPE_ARRAY(innertype) && !is_array) {
        CError_Error(ERR_ILLEGAL_TYPE);
    }

    if (is_array) {
        t = innertype;
        while (IS_TYPE_ARRAY(t)) {
            t = TYPE_POINTER(t)->target;
        }
        return CExpr_DeleteArray(expr, t, isGlobal);
    }

#if MWCCPSP
    if (COPTS_GONE(objective_c) && CObjC_IsType_id(expr->rtype)) {
#else
#if MWCC_OLD
    if (COPTS_X.objective_c && CObjC_IsType_id(expr->rtype)) {
#else
    if (copts.objective_c && CObjC_IsType_id(expr->rtype)) {
#endif
#endif
        return CObjC_Delete(NULL, expr);
    }

    if (!IS_TYPE_CLASS(innertype)) {
        obj = CParser_FindDeallocationObject(innertype, NULL, FALSE, isGlobal, &includeSize);
        CClass_CheckObjectAccess(NULL, obj);
        return CExpr_DeleteFuncCall(obj, expr, innertype, includeSize);
    }

    if (TYPE_CLASS(innertype)->sominfo) {
        return CSOM_Delete(TYPE_CLASS(innertype), expr);
    }

#if MWCCPSP
    if (CLASS_OBJCINFO(TYPE_CLASS(innertype))) {
#else
#if MWCC_OLD
    if (B69_OBJCINFO(TYPE_CLASS(innertype))) {
#else
    if (TYPE_CLASS(innertype)->objcinfo) {
#endif
#endif
        return CObjC_Delete(TYPE_CLASS(innertype), expr);
    }

    if (!(TYPE_CLASS(innertype)->flags & CLASS_COMPLETED) && copts.pedantic) {
        CError_Warning(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, innertype, 0);
    }

    obj = CParser_FindDeallocationObject(innertype, NULL, FALSE, isGlobal, &includeSize);
    CClass_CheckObjectAccess(NULL, obj);
    dtor = CClass_Destructor(TYPE_CLASS(innertype));
    if (!dtor) {
        return CExpr_DeleteFuncCall(obj, expr, innertype, includeSize);
    }

    path.next = NULL;
    path.type = innertype;
    CClass_CheckObjectAccess(&path, dtor);

#if MWCCPSP || MWCC_OLD_LATE
    result_expr = CExpr_NewENode(EFUNCCALL);
#else
    result_expr = lalloc(sizeof(ENode));
    result_expr->type = EFUNCCALL;
#endif
    result_expr->cost = 4;
#if !MWCC_OLD_LATE
    result_expr->flags = 0;
#endif
    result_expr->rtype = &stvoid;
    if (dtor->datatype == DVFUNC) {
        precomp_orig = expr;
#if MWCCPSP
        expr = CEXPR_COPYENODE(precomp_orig);
#else
#if MWCC_OLD_LATE
        expr = CExpr_CopyENode(precomp_orig);
#else
        expr = lalloc(sizeof(ENode));
        *expr = *precomp_orig;
#endif
#endif
        expr->type = EPRECOMP;
        expr->data.precompid = precompid = CParser_GetUniqueID();
        is_virtual = TRUE;
    } else {
        is_virtual = FALSE;
    }

    if (!isGlobal) {
        result_expr = CABI_DestroyObject(dtor, expr, CABIDestroyDelete, FALSE, TRUE);
    } else {
        CError_ASSERT(5683, !includeSize);
        result_expr = CABI_DestroyObject(dtor, expr, CABIDestroyDelete, FALSE, FALSE);
        result_expr->rtype = TYPE(&void_ptr);
        result_expr = funccallexpr(obj, result_expr, NULL, NULL, NULL);
        obj->flags |= OBJECT_USED;
    }

    if (is_virtual) {
#if MWCCPSP || MWCC_OLD_LATE
        nc = CExpr_NewENode(ENULLCHECK);
#else
        nc = lalloc(sizeof(ENode));
        nc->type = ENULLCHECK;
#endif
        nc->rtype = &stvoid;
        nc->cost = 4;
#if !MWCC_OLD_LATE
        nc->flags = 0;
#endif
        nc->data.nullcheck.nullcheckexpr = precomp_orig;
        nc->data.nullcheck.condexpr = result_expr;
        nc->data.nullcheck.precompid = precompid;
        return nc;
    } else {
        return result_expr;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#pragma pack(2)
