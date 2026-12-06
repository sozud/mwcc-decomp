// mwccarm b137 CleanUpIR.c (0x53EF40..0x5410E0): before a function is packed for inlining
// (CInline.c 0x4A1B50), its expressions are flattened into statements: a conditional, &&, ||, a null
// check and a comma become assignments to temporaries, conditional branches and labels; a forced
// load and a call with a value become an assignment to a temporary; scope markers go. Binary
// operands are walked costlier first. The back end's two hooks (0x63A1FC, 0x63A21C) are never set,
// so the arguments of a call are walked last to first and nothing is split on their account.
#include "compiler/mwcc_core.h"
#include "compiler/CError.h"
#include "compiler/CException.h"
#include "compiler/CExpr.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"

// a null check's result, by its precomputed id
typedef struct CleanUpPrecomp {
    SInt32 id;
    Object* temp;
    struct CleanUpPrecomp* next;
} CleanUpPrecomp;

static void cleanup_nofree(void* p) {} // 0x53EE70

// 0x5EE132, 0x5EE136: CInline.c sets the allocator to lalloc around the pass
void* (*cleanup_alloc)(SInt32 size) = oalloc;
void (*cleanup_free)(void* p) = cleanup_nofree;

static CleanUpPrecomp* cleanup_precomps; // 0x628016
static Statement* cleanup_current; // 0x628012
static Statement* cleanup_last; // 0x62800E
static Statement* cleanup_first; // 0x62800A
static Boolean cleanup_remove; // 0x628008: the statement goes

static void cleanup_walk(ENode* expr, ENode* parent, Boolean discard, Boolean split);

// 0x53EFD0
static ENode* cleanup_newnode(ENodeType type) {
    ENode* expr = lalloc(sizeof(ENode));

    memset(expr, 0, sizeof(ENode));
    expr->type = type;
    return expr;
}

// 0x53F000
static Statement* cleanup_newstmt(StatementType type, ENode* expr) {
    Statement* stmt = lalloc(sizeof(Statement));

    memset(stmt, 0, sizeof(Statement));
    stmt->type = type;
    stmt->expr = expr;
    return stmt;
}

// 0x53F030: a new statement takes the current one's position
static void cleanup_setpos(Statement* stmt, Statement* from) {
    stmt->dobjstack = from->dobjstack;
    stmt->sourcefilepath = from->sourcefilepath;
    stmt->sourceline = from->sourceline;
    stmt->sourceoffset = from->sourceoffset;
    stmt->value = from->value;
    stmt->flags = from->flags;
}

// 0x53F070
static CLabel* cleanup_newlabel(void) {
    CLabel* label = newlabel();

    label->next = Labels;
    Labels = label;
    return label;
}

// 0x53F460
static Boolean cleanup_sametype(Type* a, Type* b) {
    if (a->type == TYPEBITFIELD) {
        return b->type == TYPEBITFIELD &&
            TYPE_BITFIELD(a)->bitfieldtype == TYPE_BITFIELD(b)->bitfieldtype &&
            TYPE_BITFIELD(a)->offset == TYPE_BITFIELD(b)->offset &&
            TYPE_BITFIELD(a)->bitlength == TYPE_BITFIELD(b)->bitlength;
    }
    if (a->type == TYPEPOINTER && b->type == TYPEPOINTER) {
        return 1;
    }
    return is_typeequal(a, b) != 0;
}

// 0x53F500: a constant cut to its type
static void cleanup_fitconst(CInt64* value, Type* type) {
    if (is_unsigned(type)) {
        switch (type->size) {
            case 1:
                CInt64_ConvertUInt8(value);
                break;
            case 2:
                CInt64_ConvertUInt16(value);
                break;
            case 4:
                CInt64_ConvertUInt32(value);
                break;
        }
    } else {
        switch (type->size) {
            case 1:
                CInt64_ConvertInt8(value);
                break;
            case 2:
                CInt64_ConvertInt16(value);
                break;
            case 4:
                CInt64_ConvertInt32(value);
                break;
        }
    }
}

// 0x53EF90
static ENode* cleanup_intconst(CInt64 value, Type* type) {
    ENode* expr;

    cleanup_fitconst(&value, type);
    expr = cleanup_newnode(EINTCONST);
    expr->data.intval = value;
    expr->rtype = type;
    return expr;
}

// 0x53F580: a statement after the last of the new list (before the current one)
static void cleanup_append(Statement* stmt) {
    if (cleanup_last) {
        stmt->next = cleanup_last->next;
        cleanup_last->next = stmt;
    } else {
        stmt->next = NULL;
        cleanup_first = stmt;
    }
    cleanup_last = stmt;
}

static inline void cleanup_emit(Statement* stmt) {
    cleanup_setpos(stmt, cleanup_current);
    cleanup_append(stmt);
}

// a temporary's value, *&temp
static inline ENode* cleanup_tempref(Object* temp, Type* type) {
    ENode* expr = cleanup_newnode(EINDIRECT);

    expr->data.monadic = CExpr_MakeObjRefNode(temp, 1);
    expr->rtype = type;
    return expr;
}

// an expression becomes a temporary's value
static inline void cleanup_usetemp(ENode* expr, Object* temp, int line) {
    expr->type = EINDIRECT;
    expr->data.monadic = CExpr_MakeObjRefNode(temp, 1);
    if (expr->rtype->type == TYPEVOID) {
        CError_Internal("CleanUpIR.c", line);
    }
}

// left = right as a statement
static inline Statement* cleanup_assign(ENode* left, ENode* right, Type* type) {
    Statement* stmt = cleanup_newstmt(ST_EXPRESSION, cleanup_newnode(EASS));

    stmt->expr->data.diadic.left = left;
    stmt->expr->data.diadic.right = right;
    stmt->expr->rtype = type;
    return stmt;
}

static inline void cleanup_label(CLabel* label) {
    Statement* stmt = cleanup_newstmt(ST_LABEL, NULL);

    stmt->label = label;
    stmt->label->stmt = stmt;
    cleanup_emit(stmt);
}

static inline void cleanup_branch(StatementType type, ENode* cond, CLabel* label) {
    Statement* stmt = cleanup_newstmt(type, cond);

    stmt->label = label;
    cleanup_emit(stmt);
}

// 0x53F5C0: a comma's left operand as a statement
static void cleanup_commaleft(ENode* expr) {
    cleanup_emit(cleanup_newstmt(ST_EXPRESSION, expr->data.diadic.left));
}

// 0x53F5F0: a comma's right operand: through a temporary when its value is wanted
static void cleanup_commaright(ENode* expr, Boolean discard) {
    Object* temp;
    ENode* ref;

    if (expr->rtype->type != TYPEVOID && !discard) {
        temp = create_temp_object(expr->rtype);
        ref = cleanup_newnode(EINDIRECT);
        ref->data.monadic = CExpr_MakeObjRefNode(temp, 1);
        if (expr->rtype->type == TYPEVOID) {
            CError_Internal("CleanUpIR.c", 0x239);
        } else {
            ref->rtype = expr->rtype;
        }
        cleanup_emit(cleanup_assign(ref, expr->data.diadic.right, expr->rtype));
        expr->type = EINDIRECT;
        expr->data.monadic = CExpr_MakeObjRefNode(temp, 1);
        if (expr->rtype->type == TYPEVOID) {
            CError_Internal("CleanUpIR.c", 0x24C);
        }
    } else {
        cleanup_emit(cleanup_newstmt(ST_EXPRESSION, expr->data.diadic.right));
        expr->type = EINTCONST;
        expr->data.intval = cint64_zero;
    }
}

// 0x53F810: a call with a value: temp = call first
static void cleanup_splitcall(ENode* expr) {
    Object* temp;
    ENode* ref;
    ENode* copy;

    temp = create_temp_object(expr->rtype);
    ref = cleanup_tempref(temp, temp->type);
    copy = cleanup_newnode(expr->type);
    *copy = *expr;
    cleanup_emit(cleanup_assign(ref, copy, expr->rtype));
    expr->type = EINDIRECT;
    expr->data.monadic = CExpr_MakeObjRefNode(temp, 1);
}

// 0x53F8F0, 0x53F9B0: && and ||: the temporary starts false (&&) or true (||)
static void cleanup_logicstart(ENode* expr, Object** temp, Boolean value) {
    ENode* ref;
    Statement* stmt;

    *temp = create_temp_object(expr->rtype);
    ref = cleanup_newnode(EINDIRECT);
    ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
    if (expr->rtype->type == TYPEVOID) {
        CError_Internal("CleanUpIR.c", value ? 0x2D2 : 0x2B7);
    }
    ref->rtype = (*temp)->type;
    stmt = cleanup_assign(
        ref,
        cleanup_intconst(value ? cint64_one : cint64_zero, value ? expr->rtype : (*temp)->type),
        value ? (*temp)->type : expr->rtype
    );
    cleanup_emit(stmt);
}

// 0x540140, 0x5402C0: after the left operand, a branch to the end
static void cleanup_logicleft(ENode* expr, StatementType type, CLabel** label) {
    *label = cleanup_newlabel();
    cleanup_branch(type, expr->data.diadic.left, *label);
}

// 0x540180, 0x540300: after the right operand, a branch to the end, the other value, the end
static void cleanup_logicend(
    ENode* expr, StatementType type, Object** temp, CLabel** label, Boolean value
) {
    ENode* ref;
    ENode* cst;

    cleanup_branch(type, expr->data.diadic.right, *label);
    ref = cleanup_newnode(EINDIRECT);
    ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
    if (expr->rtype->type == TYPEVOID) {
        CError_Internal("CleanUpIR.c", value ? 0x43F : 0x48B);
    } else {
        ref->rtype = expr->rtype;
    }
    cst = cleanup_intconst(value ? cint64_one : cint64_zero, expr->rtype);
    cleanup_emit(cleanup_assign(ref, cst, cst->rtype));
    cleanup_label(*label);
    cleanup_usetemp(expr, *temp, value ? 0x457 : 0x4A3);
}

// 0x53FA70: a conditional: past the first branch unless the condition holds
static void cleanup_condstart(ENode* expr, CLabel** label) {
    *label = cleanup_newlabel();
    cleanup_branch(ST_IFNGOTO, expr->data.cond.cond, *label);
}

// 0x53FAB0
static void cleanup_goto(CLabel** label) {
    *label = cleanup_newlabel();
    cleanup_branch(ST_GOTO, NULL, *label);
}

// 0x53FCD0: the first branch's value into the temporary
static void cleanup_condfirst(ENode* expr, Object** temp) {
    ENode* ref;
    Statement* stmt;

    if (expr->rtype->type != TYPEVOID && expr->data.cond.expr1->rtype->type != TYPEVOID) {
        *temp = create_temp_object(expr->rtype);
        ref = cleanup_newnode(EINDIRECT);
        ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
        ref->rtype = (*temp)->type;
        if (expr->rtype->type == TYPEVOID) {
            CError_Internal("CleanUpIR.c", 0x35E);
        }
    }
    stmt = cleanup_newstmt(ST_EXPRESSION, NULL);
    if (expr->rtype->type != TYPEVOID && expr->data.cond.expr1->rtype->type != TYPEVOID) {
        stmt->expr = cleanup_newnode(EASS);
        stmt->expr->data.diadic.left = ref;
        stmt->expr->data.diadic.right = expr->data.cond.expr1;
        stmt->expr->rtype = expr->rtype;
    } else {
        stmt->expr = expr->data.cond.expr1;
    }
    cleanup_emit(stmt);
}

// 0x53FDA0: the second branch's value into the temporary
static void cleanup_condsecond(ENode* expr, Object** temp) {
    ENode* ref;
    Statement* stmt;

    if (expr->rtype->type != TYPEVOID && expr->data.cond.expr2->rtype->type != TYPEVOID) {
        if (!*temp) {
            *temp = create_temp_object(expr->rtype);
        }
        ref = cleanup_newnode(EINDIRECT);
        ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
        ref->rtype = expr->rtype;
        if (expr->rtype->type == TYPEVOID) {
            CError_Internal("CleanUpIR.c", 0x385);
        }
    }
    stmt = cleanup_newstmt(ST_EXPRESSION, NULL);
    if (expr->rtype->type != TYPEVOID && expr->data.cond.expr2->rtype->type != TYPEVOID) {
        stmt->expr = cleanup_newnode(EASS);
        stmt->expr->data.diadic.left = ref;
        stmt->expr->data.diadic.right = expr->data.cond.expr2;
        stmt->expr->rtype = expr->rtype;
    } else {
        stmt->expr = expr->data.cond.expr2;
    }
    cleanup_emit(stmt);
}

// 0x53FE80: a forced load into a temporary
static void cleanup_forceload(ENode* expr, Object** temp) {
    ENode* ref;
    Statement* stmt;

    if (expr->rtype->type != TYPEVOID) {
        *temp = create_temp_object(expr->rtype);
        ref = cleanup_newnode(EINDIRECT);
        ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
        ref->rtype = (*temp)->type;
        if (expr->rtype->type == TYPEVOID) {
            CError_Internal("CleanUpIR.c", 0x3AB);
        }
    }
    stmt = cleanup_newstmt(ST_EXPRESSION, NULL);
    if (expr->rtype->type != TYPEVOID) {
        stmt->expr = cleanup_newnode(EASS);
        stmt->expr->data.diadic.left = ref;
        stmt->expr->data.diadic.right = expr->data.monadic;
        stmt->expr->rtype = expr->rtype;
    } else {
        stmt->expr = expr->data.monadic;
    }
    cleanup_emit(stmt);
}

// 0x53FF50
static void cleanup_placelabel(CLabel** label) {
    cleanup_label(*label);
}

// 0x53FAF0: a null check's temporary, for its EPRECOMP
static void cleanup_addprecomp(ENode* expr, Object* temp) {
    CleanUpPrecomp* p = cleanup_alloc(sizeof(CleanUpPrecomp));

    p->id = expr->data.nullcheck.precompid;
    p->temp = temp;
    p->next = NULL;
    if (cleanup_precomps) {
        p->next = cleanup_precomps;
    }
    cleanup_precomps = p;
}

// 0x53FB40
static Object* cleanup_findprecomp(ENode* expr) {
    CleanUpPrecomp* p;

    for (p = cleanup_precomps; p; p = p->next) {
        if (p->id == expr->data.precompid) {
            break;
        }
    }
    if (!p) {
        CError_Internal("CleanUpIR.c", 0x321);
    }
    return p->temp;
}

// the type of a null check's value
#define NULLCHECK_TYPE(expr) \
    ((expr)->rtype->type != TYPEVOID ? (expr)->rtype : (expr)->data.nullcheck.nullcheckexpr->rtype)

// an assignment converting its right side to the left side's type
static inline Statement* cleanup_assignconv(ENode* left, ENode* right, Type* type) {
    Statement* stmt = cleanup_assign(left, right, type);
    ENode* conv;

    if (!cleanup_sametype(
            stmt->expr->data.diadic.left->rtype, stmt->expr->data.diadic.right->rtype
        )) {
        conv = cleanup_newnode(ETYPCON);
        conv->data.monadic = stmt->expr->data.diadic.right;
        conv->rtype = stmt->expr->data.diadic.left->rtype;
        stmt->expr->data.diadic.right = conv;
    }
    return stmt;
}

// 0x53FB80: a null check: temp = the checked value
static void cleanup_nullstart(ENode* expr, Object** temp) {
    ENode* ref;

    *temp = create_temp_object(NULLCHECK_TYPE(expr));
    cleanup_addprecomp(expr, *temp);
    ref = cleanup_newnode(EINDIRECT);
    ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
    ref->rtype = NULLCHECK_TYPE(expr);
    cleanup_emit(cleanup_assignconv(ref, expr->data.nullcheck.nullcheckexpr, NULLCHECK_TYPE(expr)));
}

// 0x53FF90: past the conversion when it is null
static void cleanup_nullbranch(ENode* expr, Object** temp, CLabel** label) {
    ENode* ref;

    ref = cleanup_newnode(EINDIRECT);
    ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
    ref->rtype = NULLCHECK_TYPE(expr);
    *label = cleanup_newlabel();
    cleanup_branch(ST_IFNGOTO, ref, *label);
}

// 0x540020: temp = the converted value
static void cleanup_nullend(ENode* expr, Object** temp) {
    ENode* ref;

    if (expr->data.nullcheck.condexpr->rtype->type == TYPEVOID) {
        cleanup_emit(cleanup_newstmt(ST_EXPRESSION, expr->data.nullcheck.condexpr));
        return;
    }
    ref = cleanup_newnode(EINDIRECT);
    ref->data.monadic = CExpr_MakeObjRefNode(*temp, 1);
    ref->rtype = NULLCHECK_TYPE(expr);
    cleanup_emit(cleanup_assignconv(ref, expr->data.nullcheck.condexpr, NULLCHECK_TYPE(expr)));
}

// 0x540440: the C++ initializer lists (ECTORINIT's nested ones)
static void cleanup_walkinitlist(void* list, ENode* parent);

// 0x540480
static void cleanup_walk(ENode* expr, ENode* parent, Boolean discard, Boolean split) {
    Object* temp;
    Object* temp2;
    CLabel* label;
    CLabel* label2;
    ENodeList* arg;
    ENode** args;
    SInt16* order;
    SInt32 n;
    SInt32 i;
    Object* obj;
    Boolean assign;

    assign = 0;
    temp = NULL;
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
        case EVECPREINC:
        case EVECPOSTINC:
        case EVECPREDEC:
        case EVECPOSTDEC:
        case EVECINDIRECT:
        case EVECADDACROSS:
        case EVECSUBACROSS:
        case EVECDIV:
            cleanup_walk(expr->data.monadic, expr, 0, 0);
            if (expr->type == EFORCELOAD) {
                cleanup_forceload(expr, &temp);
                cleanup_usetemp(expr, temp, 0x4CE);
            }
            break;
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
        case EBCLR:
        case EBSET:
            assign = 1;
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
        case ECOMMA:
        case EMIN:
        case EMAX:
        case EPMODULO:
        case EROTL:
        case EROTR:
        case EBTST:
        case EPOINTERSTAR:
        case EDOTSTAR:
            if (expr->type == ECOMMA) {
                cleanup_walk(expr->data.diadic.left, expr, 1, 0);
                cleanup_commaleft(expr);
                cleanup_walk(expr->data.diadic.right, expr, 0, 0);
                cleanup_commaright(expr, discard);
            } else if (expr->data.diadic.right->cost >= expr->data.diadic.left->cost ||
                       (assign && !copts.opt_useexpressioncostswhenlinearizingassignments)) {
                cleanup_walk(expr->data.diadic.right, expr, 0, 0);
                cleanup_walk(expr->data.diadic.left, expr, 0, 0);
            } else {
                cleanup_walk(expr->data.diadic.left, expr, 0, 0);
                cleanup_walk(expr->data.diadic.right, expr, 0, 0);
            }
            break;
        case ELAND:
            cleanup_logicstart(expr, &temp, 0);
            cleanup_walk(expr->data.diadic.left, expr, 0, 0);
            cleanup_logicleft(expr, ST_IFNGOTO, &label);
            cleanup_walk(expr->data.diadic.right, expr, 0, 0);
            cleanup_logicend(expr, ST_IFNGOTO, &temp, &label, 1);
            break;
        case ELOR:
            cleanup_logicstart(expr, &temp, 1);
            cleanup_walk(expr->data.diadic.left, expr, 0, 0);
            cleanup_logicleft(expr, ST_IFGOTO, &label);
            cleanup_walk(expr->data.diadic.right, expr, 0, 0);
            cleanup_logicend(expr, ST_IFGOTO, &temp, &label, 0);
            break;
        case ESCOPEBEGIN:
        case ESCOPEEND:
            cleanup_remove = 1;
            break;
        case ECOND:
            temp = NULL;
            cleanup_walk(expr->data.cond.cond, expr, 0, 0);
            cleanup_condstart(expr, &label);
            cleanup_walk(expr->data.cond.expr1, expr, 0, 0);
            cleanup_condfirst(expr, &temp);
            cleanup_goto(&label2);
            cleanup_placelabel(&label);
            cleanup_walk(expr->data.cond.expr2, expr, 0, 0);
            cleanup_condsecond(expr, &temp);
            cleanup_placelabel(&label2);
            if (expr->rtype->type == TYPEVOID) {
                expr->type = EINTCONST;
                expr->data.intval = cint64_zero;
            } else {
                cleanup_usetemp(expr, temp, 0x560);
            }
            break;
        case EPRECOMP:
            temp = cleanup_findprecomp(expr);
            cleanup_usetemp(expr, temp, 0x573);
            break;
        case ENULLCHECK:
            cleanup_walk(expr->data.nullcheck.nullcheckexpr, expr, 0, 0);
            cleanup_nullstart(expr, &temp2);
            cleanup_nullbranch(expr, &temp2, &label);
            cleanup_walk(expr->data.nullcheck.condexpr, expr, 0, 0);
            cleanup_nullend(expr, &temp2);
            cleanup_placelabel(&label);
            if (expr->rtype->type == TYPEVOID) {
                expr->type = EINTCONST;
                expr->data.intval = cint64_zero;
            } else {
                cleanup_usetemp(expr, temp2, 0x58D);
            }
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            for (n = 0, arg = expr->data.funccall.args; arg; arg = arg->next) {
                n++;
            }
            if (n) {
                args = cleanup_alloc(n * sizeof(ENode*));
                for (i = 0, arg = expr->data.funccall.args; arg; arg = arg->next) {
                    args[i++] = arg->node;
                }
                order = cleanup_alloc(n * sizeof(SInt16));
                for (i = 0; i < n; i++) {
                    order[i] = n - i - 1;
                }
                for (i = 0; i < n; i++) {
                    cleanup_walk(args[order[i]], expr, 0, 0);
                }
                cleanup_free(order);
                cleanup_free(args);
            }
            cleanup_walk(expr->data.funccall.funcref, expr, 0, 0);
            if (expr->rtype->type != TYPEVOID) {
                obj = NULL;
                if (expr->data.funccall.funcref && expr->data.funccall.funcref->type == EOBJREF) {
                    obj = expr->data.funccall.funcref->data.objref;
                }
                if (!obj ||
                    CExcept_CanThrowException(
                        obj, obj->datatype == DVFUNC && !(cleanup_current->flags & 8)
                    )) {
                    cleanup_splitcall(expr);
                }
            }
            break;
        case EMFPOINTER:
            cleanup_walk(expr->data.mfpointer.accessnode, expr, 0, 0);
            cleanup_walk(expr->data.mfpointer.mfpointer, expr, 0, 0);
            break;
        case EINITTRYCATCH:
            cleanup_walk(expr->data.itc.initexpr, expr, 0, 0);
            cleanup_walk(expr->data.itc.tryexpr, expr, 0, 0);
            cleanup_walk(expr->data.itc.catchexpr, expr, 0, 0);
            cleanup_walk(expr->data.itc.result, expr, 0, 0);
            break;
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
            cleanup_walk(expr->data.newexception.initexpr, expr, 0, 0);
            cleanup_walk(expr->data.newexception.tryexpr, expr, 0, 0);
            break;
        case EINFO:
            if (expr->data.info.expr) {
                cleanup_walk(expr->data.info.expr, expr, 0, 0);
            }
            break;
        case EGCCASM:
        case ETEMPLDEP:
        case EMEMBER:
        case ECTORINIT:
            // C++ and inline assembly kinds (0x540723, 0x54074B, 0x5409FE, 0x540A26): their operand
            // walks are not written yet; none of them reach C
            CError_Internal("CleanUpIR.c", 0x6C3);
            break;
        case EINTCONST:
        case EFLOATCONST:
        case ESTRINGCONST:
        case EOBJREF:
        case ELABEL:
        case ETEMP:
        case ESETCONST:
        case E80:
        case EINSTRUCTION:
            break;
        default:
            CError_Internal("CleanUpIR.c", 0x6C3);
            break;
    }
}

// 0x540F20: the null checks' temporaries are forgotten after each statement
static void cleanup_freeprecomps(void) {
    CleanUpPrecomp* p;
    CleanUpPrecomp* next;

    for (p = cleanup_precomps; p; p = next) {
        next = p->next;
        cleanup_free(p);
    }
    cleanup_precomps = NULL;
}

// 0x540F50: the statements, cleaned up; the new first statement
Statement* CleanUpIR(Statement* stmt) {
    cleanup_first = NULL;
    cleanup_last = cleanup_first;
    cleanup_current = cleanup_last;
    for (; stmt; stmt = stmt->next) {
        cleanup_current = stmt;
        cleanup_precomps = NULL;
        cleanup_remove = 0;
        switch (stmt->type) {
            case ST_GOTOEXPR:
            case ST_EXPRESSION:
            case ST_SWITCH:
            case ST_IFGOTO:
            case ST_IFNGOTO:
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                cleanup_walk(stmt->expr, NULL, 0, 0);
                break;
            case ST_OVF:
                CError_Internal("CleanUpIR.c", 0x700);
                cleanup_walk(stmt->expr, NULL, 0, 0);
                break;
            case ST_RETURN:
                if (stmt->expr) {
                    cleanup_walk(stmt->expr, NULL, 0, 0);
                }
                break;
            case ST_NOP:
            case ST_LABEL:
            case ST_GOTO:
            case ST_EXIT:
            case ST_ENTRY:
            case ST_ASM:
                break;
            default:
                CError_Internal("CleanUpIR.c", 0x731);
                break;
        }
        cleanup_freeprecomps();
        if (cleanup_remove) {
            if (cleanup_last) {
                cleanup_last->next = stmt->next;
            }
        } else {
            if (!cleanup_first) {
                cleanup_first = stmt;
            }
            cleanup_last = stmt;
        }
    }
    return cleanup_first;
}
