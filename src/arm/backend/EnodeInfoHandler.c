// mwccarm b137's EnodeInfoHandler.c (0x4F90E0..0x4F9390): the lexical scopes of a function for its
// debug information. ExpandIR2 hands each EINFO statement here: the beginning or end of a scope
// (with the statement's source position) or a declared variable, which goes in the current scope
// and whose object remembers it (Object.varptr).
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CompilerTools.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "arm/EnodeInfoHandler.h"

// an EINFO node: its operand (a variable's reference) and kind
#define INFO_EXPR(e) ((e)->data.diadic.left)
#define INFO_KIND(e) (*(UInt8*)&(e)->data.diadic.right)

InfoScope* info_scopes;
static InfoScope* info_cur_scope; // 0x616428
InfoVar* info_unscoped_vars;

// 0x4F90E0
static InfoScope* new_scope(void) {
    InfoScope* scope = galloc(sizeof(InfoScope));
    memclrw(scope, sizeof(InfoScope));
    return scope;
}

// 0x4F9100: a new scope after the last one of a level
static InfoScope* append_scope(InfoScope* scope) {
    InfoScope* next;

    for (next = scope->next; next; next = next->next) {
        scope = next;
    }
    scope->next = new_scope();
    scope->next->parent = scope->parent;
    return scope->next;
}

// 0x4F9130: a scope begins: after the last child of the current one
static void begin_scope(Statement* stmt) {
    if (!info_scopes) {
        info_scopes = info_cur_scope = new_scope();
    } else if (!info_cur_scope) {
        info_cur_scope = append_scope(info_scopes);
    } else if (info_cur_scope->children) {
        info_cur_scope = append_scope(info_cur_scope->children);
    } else {
        info_cur_scope->children = new_scope();
        info_cur_scope->children->parent = info_cur_scope;
        info_cur_scope = info_cur_scope->children;
    }
    info_cur_scope->begin = galloc(sizeof(InfoPosition));
    info_cur_scope->begin->next = NULL;
    info_cur_scope->begin->sourceline = stmt->sourceline;
    info_cur_scope->begin->sourceoffset = stmt->sourceoffset;
}

// 0x4F9200: the current scope ends
static void end_scope(Statement* stmt) {
    if (!info_cur_scope) {
        return;
    }
    info_cur_scope->end = galloc(sizeof(InfoPosition));
    info_cur_scope->end->next = NULL;
    info_cur_scope->end->sourceline = stmt->sourceline;
    info_cur_scope->end->sourceoffset = stmt->sourceoffset;
    info_cur_scope = info_cur_scope->parent;
}

// 0x4F9270: a variable (a reference to it, through up to 50 indirections) is declared
static void declare_var(ENode* expr) {
    int depth = 0;
    InfoVar* var;

    if (!expr) {
        return;
    }
    if (expr->type != EOBJREF) {
        if (expr->type != EINDIRECT) {
            return;
        }
        expr = expr->data.monadic;
        while (expr->type != EOBJREF) {
            if (++depth > 50) {
                return;
            }
            expr = expr->data.monadic;
        }
    }
    var = galloc(sizeof(InfoVar));
    memclrw(var, sizeof(InfoVar));
    if (info_cur_scope) {
        var->scope = info_cur_scope;
        var->next = info_cur_scope->vars;
        info_cur_scope->vars = var;
    } else {
        var->scope = NULL;
        var->next = info_unscoped_vars;
        info_unscoped_vars = var;
    }
    var->name = expr->data.objref->name;
    expr->data.objref->varptr = (struct VarRecord*)info_cur_scope;
}

// 0x4F9320
void EnodeInfoHandler(ENode* expr, Statement* stmt) {
    if (expr->type != EINFO) {
        CError_Internal("EnodeInfoHandler.c", 145);
    }
    switch (INFO_KIND(expr)) {
        case EINFO_NONE:
            CError_Internal("EnodeInfoHandler.c", 150);
            break;
        case EINFO_BEGINSCOPE:
            begin_scope(stmt);
            break;
        case EINFO_ENDSCOPE:
            end_scope(stmt);
            break;
        case EINFO_VARIABLE:
            declare_var(INFO_EXPR(expr));
            break;
        case 1:
        case 2:
        case 6:
            break;
    }
}
