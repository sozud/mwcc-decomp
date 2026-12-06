// mwccarm b137: the IA-64 (Itanium C++ ABI) name mangler, which replaces CMangler.c (0x488670 ..
// 0x48B920). Link names are "_Z" plus the encoding; the front end's special names are "!!xx"
// (an operator or a constructor/destructor code), which the mangler appends without the "!!".
#include "compiler/mwcc_core.h"
#include "compiler/CMangler.h"
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CScope.h"
#include "compiler/CTemplateTools.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/templates.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include "driver/COSToolsCLT.h"
#include <stdio.h>
#include <string.h>

HashNameNode* constructor_name_node; // "!!C1", the complete object constructor
HashNameNode* base_ctor_name_node; // "!!C2"
HashNameNode* deleting_dtor_name_node; // "!!D0"
HashNameNode* destructor_name_node; // "!!D1", the complete object destructor
HashNameNode* base_dtor_name_node; // "!!D2"
HashNameNode* asop_name_node; // "!!aS"

// A substitution candidate (0x12 bytes): a name prefix (namespace and name), a type with its
// qualifiers, or a function template
#pragma pack(push, 2)
typedef struct MangleSubst {
    struct MangleSubst* next;
    void* key; // NameSpace*, Type* or Object*
    union {
        HashNameNode* name; // a prefix's name
        UInt32 qual; // a type's qualifiers
    } aux;
    SInt32 index;
    UInt8 kind;
} MangleSubst;
#pragma pack(pop)

enum {
    SUBST_PREFIX,
    SUBST_TYPE,
    SUBST_TEMPLATE
};

static SInt32 cmangler_substcount;
static MangleSubst* cmangler_substs;

// b137's template-dependent expressions (ETEMPLDEP) and their member chains, as the mangler
// reads them; the front end's own declarations of these are not placed yet
#pragma pack(push, 2)
typedef struct MangleMemberChain {
    struct MangleMemberChain* next;
    HashNameNode* name;
    TemplArg* args;
    UInt8 kind;
} MangleMemberChain;

// the operands of a template-dependent expression (in ENode's data; the kind is
// expr->data.templdep.subtype)
typedef union MangleTemplDep {
    TemplParamID pid; // 0: a template parameter
    struct {
        void* operand; // a Type, or an ENode when isexpr
        UInt32 qual;
        UInt8 kind; // sizeof, __alignof__ and the builtins
        UInt8 isexpr;
    } typeop; // 1
    struct {
        ENodeList* args;
        Type* type;
        UInt32 qual;
    } cast; // 2
    struct {
        TypeTemplDep* type;
        HashNameNode* name;
        TemplArg* args;
    } qual; // 3, 4
    ENode* monadic; // 9, 10, 11
    struct {
        ENode* expr;
        MangleMemberChain* chain;
    } member; // 20
} MangleTemplDep;
#pragma pack(pop)

// an rvalue reference: a reference with b137's 0x80 (Q_MUTABLE's value) set
#define Q_RVALUE_REF (Q_REFERENCE | Q_MUTABLE)

static void CMangler_MangleTypeAppend(Type* type, UInt32 qual);
static void CMangler_MangleNameSpacePrefix(NameSpace* nspace);
static void CMangler_MangleTemplateArgs(TemplArg* args);
static void CMangler_MangleExpression(ENode* expr);
static void CMangler_MangleTemplDepType(TypeTemplDep* type, UInt32 qual, Boolean nested);
static void CMangler_MangleFunctionEncoding(Object* obj);
static void CMangler_MangleDataName(Object* obj);
static void CMangler_MangleNestedName(NameSpace* nspace, char* name);
static Boolean CMangler_MangleClassQualName(TypeClass* tclass, Boolean keepopen);

static void CMangler_Reset(void) {
    name_mangle_list.size = 0;
    cmangler_substs = NULL;
    cmangler_substcount = 0;
}

static HashNameNode* CMangler_MakeName(void) {
    HashNameNode* name;

    AppendGListByte(&name_mangle_list, 0);
    COS_LockHandle(name_mangle_list.data);
    name = GetHashNameNode(*name_mangle_list.data);
    COS_UnlockHandle(name_mangle_list.data);
    return name;
}

static Boolean CMangler_IsStdNameSpace(NameSpace* nspace) {
    int d = 0;
    HashNameNode* name = nspace->name;
    int result = 0;
    int t = 0;
    int s = 0;
    int global = 0;

    if (name && nspace->parent == cscope_root) {
        global++;
    }
    if (global && name->name[0] == 's') {
        s = 1;
    }
    if (s && name->name[1] == 't') {
        t = 1;
    }
    if (t && name->name[2] == 'd') {
        d = 1;
    }
    if (d && name->name[3] == 0) {
        result = 1;
    }
    return result;
}

static Boolean CMangler_IsCharArg(TemplArg* arg);
static TemplArg* CMangler_GetClassArgs(TypeClass* tclass);

// std::char_traits<char>
static Boolean CMangler_IsCharTraitsArg(TemplArg* arg) {
    Type* type;
    TemplArg* args;

    if (arg &&
        arg->pid.type == TPT_TYPE &&
        (type = arg->data.typeparam.type)->type == TYPECLASS &&
        arg->data.typeparam.qual == 0 &&
        CMangler_IsStdNameSpace(TYPE_CLASS(type)->nspace->parent) &&
        TYPE_CLASS(type)->classname &&
        !strcmp(TYPE_CLASS(type)->classname->name, "char_traits") &&
        CMangler_IsCharArg(args = CMangler_GetClassArgs(TYPE_CLASS(type))) &&
        args->next == NULL) {
        return TRUE;
    }
    return FALSE;
}

static Boolean CMangler_IsCharArg(TemplArg* arg) {
    return arg &&
        arg->pid.type == TPT_TYPE &&
        arg->data.typeparam.type == TYPE(&stchar) &&
        arg->data.typeparam.qual == 0;
}

static TemplArg* CMangler_GetClassArgs(TypeClass* tclass) {
    TemplClassInst* inst;

    if (tclass->flags & CLASS_IS_TEMPL_INST) {
        if ((inst = CTemplTool_GetTemplClassInst(tclass))) {
            return inst->inst_args;
        }
    }
    return NULL;
}

// std::allocator<char>
static Boolean CMangler_IsAllocatorArg(TemplArg* arg) {
    Type* type;
    TemplArg* args;

    if (arg &&
        arg->pid.type == TPT_TYPE &&
        (type = arg->data.typeparam.type)->type == TYPECLASS &&
        arg->data.typeparam.qual == 0 &&
        CMangler_IsStdNameSpace(TYPE_CLASS(type)->nspace->parent) &&
        TYPE_CLASS(type)->classname &&
        !strcmp(TYPE_CLASS(type)->classname->name, "allocator") &&
        CMangler_IsCharArg(args = CMangler_GetClassArgs(TYPE_CLASS(type))) &&
        args->next == NULL) {
        return TRUE;
    }
    return FALSE;
}

// the abbreviations of std's classes (Sa, Sb, Ss, Si, So, Sd): TRUE if tclass has one, which
// is appended when emit is set
static Boolean CMangler_MangleStdAbbreviation(TypeClass* tclass, Boolean emit) {
    char* name;
    TemplArg* args;

    if (!CMangler_IsStdNameSpace(tclass->nspace->parent)) {
        return FALSE;
    }
    if (!tclass->classname) {
        return FALSE;
    }
    name = tclass->classname->name;

    if (!strcmp(name, "allocator")) {
        if (emit) {
            AppendGListName(&name_mangle_list, "Sa");
            if (tclass->flags & CLASS_IS_TEMPL_INST) {
                CMangler_MangleTemplateArgs(CMangler_GetClassArgs(tclass));
            }
        }
        return TRUE;
    }

    if (!strcmp(name, "basic_string")) {
        args = CMangler_GetClassArgs(tclass);
        if (CMangler_IsCharArg(args) &&
            CMangler_IsCharTraitsArg(args = args->next) &&
            CMangler_IsAllocatorArg(args = args->next) &&
            args->next == NULL) {
            if (emit) {
                AppendGListName(&name_mangle_list, "Ss");
            }
            return TRUE;
        }
        if (emit) {
            AppendGListName(&name_mangle_list, "Sb");
            if (tclass->flags & CLASS_IS_TEMPL_INST) {
                CMangler_MangleTemplateArgs(CMangler_GetClassArgs(tclass));
            }
        }
        return TRUE;
    }

    if (!strcmp(name, "basic_istream")) {
        args = CMangler_GetClassArgs(tclass);
        if (CMangler_IsCharArg(args) &&
            CMangler_IsCharTraitsArg(args = args->next) &&
            args->next == NULL) {
            if (emit) {
                AppendGListName(&name_mangle_list, "Si");
            }
            return TRUE;
        }
        return FALSE;
    }

    if (!strcmp(name, "basic_ostream")) {
        args = CMangler_GetClassArgs(tclass);
        if (CMangler_IsCharArg(args) &&
            CMangler_IsCharTraitsArg(args = args->next) &&
            args->next == NULL) {
            if (emit) {
                AppendGListName(&name_mangle_list, "So");
            }
            return TRUE;
        }
        return FALSE;
    }

    if (!strcmp(name, "basic_iostream")) {
        args = CMangler_GetClassArgs(tclass);
        if (CMangler_IsCharArg(args) &&
            CMangler_IsCharTraitsArg(args = args->next) &&
            args->next == NULL) {
            if (emit) {
                AppendGListName(&name_mangle_list, "Sd");
            }
            return TRUE;
        }
    }
    return FALSE;
}

static Boolean CMangler_IsStdPrefix(NameSpace* nspace) {
    if (nspace->theclass && CMangler_MangleStdAbbreviation(nspace->theclass, FALSE)) {
        return TRUE;
    }
    if (CMangler_IsStdNameSpace(nspace)) {
        return TRUE;
    }
    return FALSE;
}

// "St", or a std class's abbreviation when withclass is set
static Boolean CMangler_MangleStdPrefix(NameSpace* nspace, Boolean withclass) {
    if (withclass && nspace->theclass && CMangler_MangleStdAbbreviation(nspace->theclass, TRUE)) {
        return TRUE;
    }
    if (!CMangler_IsStdNameSpace(nspace)) {
        return FALSE;
    }
    AppendGListName(&name_mangle_list, "St");
    return TRUE;
}

// S_, S0_, S1_ .. S9_, SA_ .. SZ_, S10_ ..
static void CMangler_MangleSubstitution(SInt32 index) {
    char buf[64];
    int digit;
    int len;
    int i;

    AppendGListByte(&name_mangle_list, 'S');
    if (index) {
        len = 0;
        index--;
        do {
            digit = index % 36;
            buf[len] = (digit >= 10) ? (digit - 10 + 'A') : (digit + '0');
            len++;
        } while ((index /= 36));
        for (i = len - 1; i >= 0; i--) {
            AppendGListByte(&name_mangle_list, buf[i]);
        }
    }
    AppendGListByte(&name_mangle_list, '_');
}

static Boolean CMangler_FindPrefixSubst(NameSpace* nspace, HashNameNode* name, Boolean emit) {
    MangleSubst* subst;

    while (nspace->is_templ) {
        nspace = nspace->parent;
        CError_ASSERT(519, nspace);
    }

    for (subst = cmangler_substs; subst; subst = subst->next) {
        if (subst->kind == SUBST_PREFIX && subst->aux.name == name && subst->key == nspace) {
            if (emit) {
                CMangler_MangleSubstitution(subst->index);
            }
            return TRUE;
        }
    }
    return FALSE;
}

static void CMangler_AddPrefixSubst(NameSpace* nspace, HashNameNode* name) {
    MangleSubst* subst;

    while (nspace->is_templ) {
        nspace = nspace->parent;
        CError_ASSERT(558, nspace);
    }
    if (!CMangler_FindPrefixSubst(nspace, name, FALSE)) {
        subst = lalloc(sizeof(MangleSubst));
        subst->key = nspace;
        subst->aux.name = name;
        subst->kind = SUBST_PREFIX;
        subst->index = cmangler_substcount++;
        subst->next = cmangler_substs;
        cmangler_substs = subst;
    }
}

static Boolean CMangler_FindTypeSubst(Type* type, UInt32 qual, Boolean emit) {
    MangleSubst* subst;

    for (subst = cmangler_substs; subst; subst = subst->next) {
        if (subst->kind == SUBST_TYPE &&
            ((Type*)subst->key)->type == type->type &&
            is_typesame(subst->key, type) &&
            subst->aux.qual == qual) {
            if (emit) {
                CMangler_MangleSubstitution(subst->index);
            }
            return TRUE;
        }
    }
    return FALSE;
}

static void CMangler_AddTypeSubst(Type* type, UInt32 qual) {
    MangleSubst* subst;

    if (!CMangler_FindTypeSubst(type, qual, FALSE)) {
        subst = lalloc(sizeof(MangleSubst));
        subst->key = type;
        subst->aux.qual = qual;
        subst->kind = SUBST_TYPE;
        subst->index = cmangler_substcount++;
        subst->next = cmangler_substs;
        cmangler_substs = subst;
    }
}

static Boolean CMangler_FindTemplateSubst(Object* obj) {
    MangleSubst* subst;

    for (subst = cmangler_substs; subst; subst = subst->next) {
        if (subst->kind == SUBST_TEMPLATE && subst->key == obj) {
            CMangler_MangleSubstitution(subst->index);
            return TRUE;
        }
    }
    return FALSE;
}

static Boolean CMangler_AddTemplateSubst(Object* obj) {
    MangleSubst* subst = lalloc(sizeof(MangleSubst));
    subst->key = obj;
    subst->kind = SUBST_TEMPLATE;
    subst->index = cmangler_substcount++;
    subst->next = cmangler_substs;
    cmangler_substs = subst;
    return FALSE;
}

static void CMangler_MangleNumber(SInt32 value) {
    char buf[64];

    if (value < 0) {
        AppendGListByte(&name_mangle_list, 'n');
        value = -value;
    }
    sprintf(buf, "%ld", value);
    AppendGListName(&name_mangle_list, buf);
}

static void CMangler_MangleInt64(CInt64 value) {
    char buf[64];

    if (CInt64_IsNegative(&value)) {
        AppendGListByte(&name_mangle_list, 'n');
        value = CInt64_Neg(value);
    }
    CInt64_PrintDec(buf, value);
    AppendGListName(&name_mangle_list, buf);
}

// a source name (its length and the name), or an operator's or constructor's code
static void CMangler_MangleSourceName(char* name) {
    if (name[0] == "!!"[0] && name[1] == "!!"[1]) {
        AppendGListName(&name_mangle_list, name + 2);
    } else {
        CMangler_MangleNumber(strlen(name));
        AppendGListName(&name_mangle_list, name);
    }
}

static void CMangler_MangleQualifier(UInt32 qual) {
    if (qual & Q_RESTRICT) {
        AppendGListByte(&name_mangle_list, 'r');
    }
    if (qual & Q_VOLATILE) {
        AppendGListByte(&name_mangle_list, 'V');
    }
    if (qual & Q_CONST) {
        AppendGListByte(&name_mangle_list, 'K');
    }
}

// the operator code of an expression node
static void CMangler_MangleOperator(UInt8 kind) {
    char* name;

    switch (kind) {
        case EPOSTINC:
            name = "!!pp" + 2;
            break;
        case EPOSTDEC:
            name = "!!mm" + 2;
            break;
        case EPREINC:
            name = "!!pp" + 2;
            break;
        case EPREDEC:
            name = "!!mm" + 2;
            break;
        case EINDIRECT:
            name = "!!de" + 2;
            break;
        case EMONMIN:
            name = "!!ng" + 2;
            break;
        case EBINNOT:
            name = "!!co" + 2;
            break;
        case ELOGNOT:
            name = "!!nt" + 2;
            break;
        case ETYPCON:
            name = "!!cv" + 2;
            break;
        case EPOINTERSTAR:
            name = "!!pm" + 2;
            break;
        case EMUL:
            name = "!!ml" + 2;
            break;
        case EDIV:
            name = "!!dv" + 2;
            break;
        case EMODULO:
            name = "!!rm" + 2;
            break;
        case EADD:
            name = "!!pl" + 2;
            break;
        case ESUB:
            name = "!!mi" + 2;
            break;
        case ESHL:
            name = "!!ls" + 2;
            break;
        case ESHR:
            name = "!!rs" + 2;
            break;
        case EMIN:
            name = "!!v25__min" + 2;
            break;
        case EMAX:
            name = "!!v25__max" + 2;
            break;
        case ELESS:
            name = "!!lt" + 2;
            break;
        case EGREATER:
            name = "!!gt" + 2;
            break;
        case ELESSEQU:
            name = "!!le" + 2;
            break;
        case EGREATEREQU:
            name = "!!ge" + 2;
            break;
        case EEQU:
            name = "!!eq" + 2;
            break;
        case ENOTEQU:
            name = "!!ne" + 2;
            break;
        case EAND:
            name = "!!an" + 2;
            break;
        case EXOR:
            name = "!!eo" + 2;
            break;
        case EOR:
            name = "!!or" + 2;
            break;
        case ELAND:
            name = "!!aa" + 2;
            break;
        case ELOR:
            name = "!!oo" + 2;
            break;
        case EASS:
            name = "!!aS" + 2;
            break;
        case EMULASS:
            name = "!!mL" + 2;
            break;
        case EDIVASS:
            name = "!!dV" + 2;
            break;
        case EMODASS:
            name = "!!rM" + 2;
            break;
        case EADDASS:
            name = "!!pL" + 2;
            break;
        case ESUBASS:
            name = "!!mI" + 2;
            break;
        case ESHLASS:
            name = "!!lS" + 2;
            break;
        case ESHRASS:
            name = "!!rS" + 2;
            break;
        case EANDASS:
            name = "!!aN" + 2;
            break;
        case EXORASS:
            name = "!!eO" + 2;
            break;
        case EORASS:
            name = "!!oR" + 2;
            break;
        case ECOMMA:
            name = "!!cm" + 2;
            break;
        case EROTL:
            name = "v26__rotl";
            break;
        case EROTR:
            name = "v26__rotr";
            break;
        default:
            CError_FATAL(798);
    }
    AppendGListName(&name_mangle_list, name);
}

// T_, T0_, T1_ ..
static void CMangler_MangleTemplateParam(TemplParamID pid) {
    int index = pid.index;

    if (index > 0) {
        AppendGListByte(&name_mangle_list, 'T');
        CMangler_MangleNumber(index - 1);
        AppendGListByte(&name_mangle_list, '_');
    } else {
        AppendGListName(&name_mangle_list, "T_");
    }
}

// a dependent member access chain (x.a::b<args>.c)
static void CMangler_MangleMemberChain(MangleMemberChain* chain) {
    for (;;) {
        if (chain->next) {
            AppendGListName(&name_mangle_list, "sr");
        }
        switch (chain->kind) {
            case 0:
                AppendGListName(&name_mangle_list, chain->name->name);
                return;
            case 1:
            case 2:
                AppendGListName(&name_mangle_list, "T?");
                return;
            case 3:
                AppendGListName(&name_mangle_list, "T?");
                return;
            case 4:
                AppendGListName(&name_mangle_list, "sr");
                AppendGListName(&name_mangle_list, chain->name->name);
                break;
            case 5:
                CMangler_MangleSourceName(chain->name->name);
                CMangler_MangleTemplateArgs(chain->args);
                break;
            case 6:
                AppendGListName(&name_mangle_list, "sr");
                AppendGListName(&name_mangle_list, chain->name->name);
                break;
            default:
                CError_FATAL(871);
        }
        if (!(chain = chain->next)) {
            CError_FATAL(873);
        }
    }
}

// a vendor extended operator: v1 <length> <name>
static void CMangler_MangleVendorOperator(char* name) {
    AppendGListName(&name_mangle_list, "v1");
    CMangler_MangleNumber(strlen(name));
    AppendGListName(&name_mangle_list, name);
}

static void CMangler_MangleTemplDepExpr(ENode* expr) {
    MangleTemplDep* tdep;

    CError_ASSERT(896, expr->type == ETEMPLDEP);
    tdep = (MangleTemplDep*)&expr->data;
    switch (expr->data.templdep.subtype) {
        case 0:
            CMangler_MangleTemplateParam(tdep->pid);
            return;
        case 1:
            switch (tdep->typeop.kind) {
                case 0:
                    AppendGListName(&name_mangle_list, "sz");
                    break;
                case 1:
                    CMangler_MangleVendorOperator("__alignof__");
                    break;
                case 2:
                    CMangler_MangleVendorOperator("__uuidof");
                    break;
                case 3:
                    CMangler_MangleVendorOperator("__builtin_align");
                    break;
                case 4:
                    CMangler_MangleVendorOperator("__builtin_type");
                    break;
                case 5:
                    CMangler_MangleVendorOperator("__builtin_vargtype");
                    break;
                case 6:
                    CMangler_MangleVendorOperator("__builtin_classify_type");
                    break;
                case 7:
                    CMangler_MangleVendorOperator("__builtin_trivial_members");
                    break;
                case 9:
                    CMangler_MangleVendorOperator("__builtin_constant_p");
                    break;
                case 11:
                    CMangler_MangleVendorOperator("vec_step");
                    break;
                case 12:
                    CMangler_MangleVendorOperator("__builtin_next_arg");
                    break;
                case 13:
                    CMangler_MangleVendorOperator("__builtin_passbyaddress");
                    break;
                case 14:
                    CMangler_MangleVendorOperator("__builtin_addressof");
                    break;
                case 15:
                    CMangler_MangleVendorOperator("__builtin_is_pod");
                    break;
                case 16:
                    CMangler_MangleVendorOperator("__builtin_is_polymorphic");
                    break;
                case 17:
                    CMangler_MangleVendorOperator("__builtin_is_abstract");
                    break;
                case 18:
                    CMangler_MangleVendorOperator("__builtin_has_nothrow_default_constructor");
                    break;
                case 19:
                    CMangler_MangleVendorOperator("__builtin_has_nothrow_copy");
                    break;
                case 20:
                    CMangler_MangleVendorOperator("__builtin_has_nothrow_assign");
                    break;
                case 21:
                    CMangler_MangleVendorOperator("__builtin_has_nothrow_destructor");
                    break;
                case 22:
                    CMangler_MangleVendorOperator("__builtin_has_virtual_destructor");
                    break;
                default:
                    CError_FATAL(932);
            }
            if (tdep->typeop.isexpr) {
                CMangler_MangleExpression(tdep->typeop.operand);
            } else {
                CMangler_MangleTypeAppend(tdep->typeop.operand, tdep->typeop.qual);
            }
            return;
        case 2:
            if (tdep->cast.args && tdep->cast.args->next == NULL) {
                AppendGListName(&name_mangle_list, "cv");
                CMangler_MangleTypeAppend(tdep->cast.type, tdep->cast.qual);
                CMangler_MangleExpression(tdep->cast.args->node);
                return;
            }
            break;
        case 3:
            AppendGListName(&name_mangle_list, "sr");
            CMangler_MangleTemplDepType(tdep->qual.type, 0, FALSE);
            CMangler_MangleSourceName(tdep->qual.name->name);
            return;
        case 4:
            AppendGListName(&name_mangle_list, "sr");
            CMangler_MangleTemplDepType(tdep->qual.type, 0, FALSE);
            CMangler_MangleSourceName(tdep->qual.name->name);
            CMangler_MangleTemplateArgs(tdep->qual.args);
            return;
        case 9:
            AppendGListName(&name_mangle_list, "ad");
            CMangler_MangleExpression(tdep->monadic);
            return;
        case 10:
            AppendGListName(&name_mangle_list, "ps");
            CMangler_MangleExpression(tdep->monadic);
            return;
        case 11:
            AppendGListName(&name_mangle_list, "de");
            CMangler_MangleExpression(tdep->monadic);
            return;
        case 20:
            AppendGListName(&name_mangle_list, "pt");
            CMangler_MangleExpression(tdep->member.expr);
            CMangler_MangleMemberChain(tdep->member.chain);
            return;
        case 5:
        case 7:
        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
        case 21:
            break;
        case 6:
        case 8:
        case 22:
        case 23:
        case 24:
        case 25:
            CError_FATAL(1015);
        default:
            CError_FATAL(1018);
            break;
    }
    AppendGListName(&name_mangle_list, "T?");
}

// an expression in a template argument or a dependent type
static void CMangler_MangleExpression(ENode* expr) {
    Object* obj;

    switch (expr->type) {
        case ETEMPLDEP:
            CMangler_MangleTemplDepExpr(expr);
            break;
        case EINTCONST:
            AppendGListByte(&name_mangle_list, 'L');
            CMangler_MangleTypeAppend(expr->rtype, 0);
            CMangler_MangleInt64(expr->data.intval);
            AppendGListByte(&name_mangle_list, 'E');
            break;
        case EOBJREF:
            AppendGListName(&name_mangle_list, "L_Z");
            obj = expr->data.objref;
            switch (obj->datatype) {
                case DFUNC:
                case DVFUNC:
                    CMangler_MangleFunctionEncoding(obj);
                    break;
                case DDATA:
                    CMangler_MangleDataName(obj);
                    break;
                default:
                    CError_FATAL(1059);
            }
            AppendGListByte(&name_mangle_list, 'E');
            break;
        case EOBJACCESS:
            AppendGListName(&name_mangle_list, "L_Z");
            switch (OBJECT(expr->data.objaccess.list->object)->otype) {
                case OT_MEMBERVAR:
                    CError_ASSERT(1069, expr->data.objaccess.tclass);
                    CMangler_MangleNestedName(
                        expr->data.objaccess.tclass->nspace,
                        OBJ_MEMBER_VAR(expr->data.objaccess.list->object)->name->name
                    );
                    break;
                case OT_OBJECT:
                    switch (OBJECT(expr->data.objaccess.list->object)->datatype) {
                        case DFUNC:
                        case DVFUNC:
                            CMangler_MangleFunctionEncoding(
                                OBJECT(expr->data.objaccess.list->object)
                            );
                            break;
                        case DDATA:
                            CMangler_MangleDataName(OBJECT(expr->data.objaccess.list->object));
                            break;
                        default:
                            CError_FATAL(1086);
                    }
                    break;
                default:
                    CError_FATAL(1091);
            }
            AppendGListByte(&name_mangle_list, 'E');
            break;
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
            CMangler_MangleOperator(expr->type);
            CMangler_MangleExpression(expr->data.monadic);
            break;
        case EINDIRECT:
            if (expr->data.monadic->type != EOBJREF) {
                AppendGListName(&name_mangle_list, "de");
            }
            CMangler_MangleExpression(expr->data.monadic);
            break;
        case ETYPCON:
            AppendGListName(&name_mangle_list, "cv");
            CMangler_MangleTypeAppend(expr->rtype, ENode_GetQuals(expr));
            CMangler_MangleExpression(expr->data.monadic);
            break;
        case EFORCELOAD:
        case EBITFIELD:
            CMangler_MangleExpression(expr->data.monadic);
            break;
ENODE_CASE_DIADIC_ALL:
        case EMIN:
        case EMAX:
        case EPOINTERSTAR:
        case EDOTSTAR:
            CMangler_MangleOperator(expr->type);
            CMangler_MangleExpression(expr->data.diadic.left);
            CMangler_MangleExpression(expr->data.diadic.right);
            break;
        case ECOND:
            AppendGListName(&name_mangle_list, "qu");
            CMangler_MangleExpression(expr->data.cond.cond);
            CMangler_MangleExpression(expr->data.cond.expr1);
            CMangler_MangleExpression(expr->data.cond.expr2);
            break;
        default:
            AppendGListByte(&name_mangle_list, '?');
    }
}

// I <template-arg>+ E
static void CMangler_MangleTemplateArgs(TemplArg* args) {
    ENode* expr;

    if (!args) {
        return;
    }
    AppendGListByte(&name_mangle_list, 'I');
    do {
        if (args->pid.type == TPT_NONTYPE) {
            if (!(expr = args->data.paramdecl.expr)) {
                CError_FATAL(1166);
            }
            switch (expr->type) {
                case EINTCONST:
                case EOBJREF:
                case EOBJACCESS:
                    CMangler_MangleExpression(expr);
                    break;
                default:
                    AppendGListByte(&name_mangle_list, 'X');
                    CMangler_MangleExpression(expr);
                    AppendGListByte(&name_mangle_list, 'E');
            }
        } else if (args->pid.type == TPT_TYPE) {
            CMangler_MangleTypeAppend(args->data.typeparam.type, args->data.typeparam.qual);
        } else {
            if (args->pid.type != TPT_TEMPLATE) {
                CError_FATAL(1188);
            }
            CMangler_MangleTypeAppend(args->data.ttargtype, 0);
        }
    } while ((args = args->next));
    AppendGListByte(&name_mangle_list, 'E');
}

// a class's unqualified name, with its template arguments
static void CMangler_MangleClassName(TypeClass* tclass) {
    TemplClassInst* inst;
    TemplArg* args;

    if (tclass->flags & CLASS_IS_TEMPL_INST) {
        if (!CMangler_FindPrefixSubst(tclass->nspace->parent, tclass->nspace->name, TRUE)) {
            CMangler_MangleSourceName(tclass->nspace->name->name);
            CMangler_AddPrefixSubst(tclass->nspace->parent, tclass->nspace->name);
        }
        inst = CTemplTool_GetTemplClassInst(tclass);
        if (inst->oargs) {
            args = inst->oargs;
        } else {
            args = inst->inst_args;
        }
        CMangler_MangleTemplateArgs(args);
    } else {
        CMangler_MangleSourceName(tclass->nspace->name->name);
    }
}

// the prefixes of a nested name, each a substitution candidate
static void CMangler_MangleNameSpacePrefix(NameSpace* nspace) {
    TemplClassInst* inst;
    TemplArg* args;

    if (nspace == cscope_root) {
        return;
    }
    if (CMangler_MangleStdPrefix(nspace, TRUE)) {
        return;
    }

    if (nspace->theclass) {
        if (CMangler_FindTypeSubst(TYPE(nspace->theclass), 0, TRUE)) {
            return;
        }
        if ((nspace->theclass->flags & CLASS_IS_TEMPL_INST) &&
            CMangler_FindPrefixSubst(nspace->parent, nspace->name, TRUE)) {
            inst = CTemplTool_GetTemplClassInst(nspace->theclass);
            if (inst->oargs) {
                args = inst->oargs;
            } else {
                args = inst->inst_args;
            }
            CMangler_MangleTemplateArgs(args);
            CMangler_AddTypeSubst(TYPE(nspace->theclass), 0);
            return;
        }
        CMangler_MangleNameSpacePrefix(nspace->parent);
        if (nspace->name) {
            CMangler_MangleClassName(nspace->theclass);
            CMangler_AddTypeSubst(TYPE(nspace->theclass), 0);
        }
    } else {
        if (CMangler_FindPrefixSubst(nspace->parent, nspace->name, TRUE)) {
            return;
        }
        CMangler_MangleNameSpacePrefix(nspace->parent);
        if (nspace->name) {
            CMangler_MangleSourceName(nspace->name->name);
            CMangler_AddPrefixSubst(nspace->parent, nspace->name);
        }
    }
}

// TRUE if a named scope lies between nspace and the global scope
static Boolean CMangler_IsNestedScope(NameSpace* nspace) {
    for (;;) {
        if (!nspace) {
            CError_FATAL(1302);
        }
        if (nspace == cscope_root) {
            return FALSE;
        }
        if (nspace->name) {
            return TRUE;
        }
        nspace = nspace->parent;
    }
}

// N [qualifiers] <prefix>: TRUE if the caller closes it with E
static Boolean CMangler_MangleNestedPrefix(NameSpace* nspace, UInt32 qual, Boolean stdclass) {
    while (nspace->is_templ) {
        if (!(nspace = nspace->parent)) {
            CError_FATAL(1318);
        }
    }

    if (!qual && CMangler_MangleStdPrefix(nspace, FALSE)) {
        return FALSE;
    }
    if (!CMangler_IsNestedScope(nspace)) {
        return FALSE;
    }
    if (stdclass && !qual && nspace->parent && CMangler_IsStdPrefix(nspace->parent)) {
        CMangler_MangleNameSpacePrefix(nspace);
        return FALSE;
    }
    AppendGListByte(&name_mangle_list, 'N');
    CMangler_MangleQualifier(qual);
    CMangler_MangleNameSpacePrefix(nspace);
    return TRUE;
}

static void CMangler_MangleNestedName(NameSpace* nspace, char* name) {
    if (CMangler_MangleNestedPrefix(nspace, 0, FALSE)) {
        CMangler_MangleSourceName(name);
        AppendGListByte(&name_mangle_list, 'E');
    } else {
        CMangler_MangleSourceName(name);
    }
}

// <bare-function-type>, as F .. E unless bare; the return type when withreturn is set
static void CMangler_MangleFunctionType(TypeFunc* tfunc, Boolean withreturn, Boolean bare) {
    FuncArg* arg;
    UInt32 qual;
    Type* type;

    if (!bare) {
        AppendGListByte(&name_mangle_list, 'F');
    }
    if (withreturn) {
        qual = tfunc->qual;
        type = CParser_RemoveTopMostQualifiers(tfunc->functype, &qual);
        CMangler_MangleTypeAppend(type, qual);
    }

    arg = tfunc->args;
    if (tfunc->flags & FUNC_IS_CTOR) {
        arg = CTemplTool_GetFirstRealArg(tfunc);
    } else if (tfunc->flags & FUNC_IS_DTOR) {
        arg = NULL;
    } else if (tfunc->flags & FUNC_PTM) {
        if (!arg) {
            CError_FATAL(1398);
        }
        arg = arg->next;
    } else if ((tfunc->flags & FUNC_METHOD) && !TYPE_METHOD(tfunc)->is_static) {
        if (!arg) {
            CError_FATAL(1406);
        }
        arg = arg->next;
    }

    if (arg) {
        do {
            if (arg == &elipsis || arg == &oldstyle) {
                AppendGListByte(&name_mangle_list, 'z');
                break;
            }
            qual = arg->qual;
            type = CParser_RemoveTopMostQualifiers(arg->type, &qual);
            CMangler_MangleTypeAppend(type, qual);
        } while ((arg = arg->next));
    } else {
        AppendGListByte(&name_mangle_list, 'v');
    }

    if (!bare) {
        AppendGListByte(&name_mangle_list, 'E');
    }
}

static void CMangler_MangleTemplDepType(TypeTemplDep* type, UInt32 qual, Boolean nested) {
    Boolean closed;

    if (CMangler_FindTypeSubst(TYPE(type), qual, TRUE)) {
        return;
    }
    if (qual) {
        CMangler_MangleQualifier(qual);
        if (CMangler_FindTypeSubst(TYPE(type), qual, TRUE)) {
            CMangler_AddTypeSubst(TYPE(type), qual);
            return;
        }
    }

    switch (type->dtype) {
        case TEMPLDEP_ARGUMENT:
            CMangler_MangleTemplateParam(type->u.pid);
            break;
        case 11:
            CMangler_MangleTemplateParam(type->u.pid);
            break;
        case TEMPLDEP_QUALNAME:
            if (!nested) {
                AppendGListByte(&name_mangle_list, 'N');
            }
            CMangler_MangleTemplDepType(type->u.qual.type, 0, TRUE);
            CMangler_MangleSourceName(type->u.qual.name->name);
            if (!nested) {
                AppendGListByte(&name_mangle_list, 'E');
            }
            break;
        case TEMPLDEP_TEMPLATE:
            closed = CMangler_MangleClassQualName(TYPE_CLASS(type->u.templ.templ), TRUE);
            CMangler_MangleTemplateArgs(type->u.templ.args);
            if (closed && closed) {
                AppendGListByte(&name_mangle_list, 'E');
            }
            break;
        case TEMPLDEP_QUALTEMPL:
            CMangler_MangleTemplDepType(type->u.qualtempl.type, 0, TRUE);
            CMangler_MangleTemplateArgs(type->u.qualtempl.args);
            break;
        case TEMPLDEP_ARRAY:
            AppendGListByte(&name_mangle_list, 'A');
            if (type->u.array.index->type == EINTCONST) {
                CMangler_MangleInt64(type->u.array.index->data.intval);
            } else {
                CMangler_MangleExpression(type->u.array.index);
            }
            AppendGListByte(&name_mangle_list, '_');
            CMangler_MangleTypeAppend(type->u.array.type, qual);
            break;
        case 5:
        case 6:
        case 7:
        case 8:
        case 9:
            AppendGListName(&name_mangle_list, "T?");
            break;
        default:
            CError_FATAL(1514);
    }

    CMangler_AddTypeSubst(TYPE(type), 0);
    if (qual) {
        CMangler_AddTypeSubst(TYPE(type), qual);
    }
}

// a class's (qualified) name; TRUE if it opened a nested name, which is closed here unless
// keepopen is set
static Boolean CMangler_MangleClassQualName(TypeClass* tclass, Boolean keepopen) {
    Boolean opened = FALSE;

    if (CMangler_MangleStdAbbreviation(tclass, TRUE)) {
        return FALSE;
    }
    if (CMangler_FindTypeSubst(TYPE(tclass), 0, TRUE)) {
        return FALSE;
    }
    if (CMangler_IsNestedScope(tclass->nspace->parent)) {
        if (CMangler_MangleNestedPrefix(tclass->nspace, 0, TRUE)) {
            opened = TRUE;
            if (!keepopen) {
                AppendGListByte(&name_mangle_list, 'E');
            }
        }
    } else {
        CMangler_MangleClassName(tclass);
    }
    return opened;
}

// a qualified builtin type is a substitution candidate: TRUE if it was one already
static Boolean CMangler_CheckQualifiedSubst(Type* type, UInt32 qual) {
    if (qual & (Q_RESTRICT | Q_CV)) {
        if (CMangler_FindTypeSubst(type, qual, TRUE)) {
            return TRUE;
        }
        CMangler_AddTypeSubst(type, qual);
    }
    return FALSE;
}

static void CMangler_MangleTypeAppend(Type* type, UInt32 qual) {
    UInt32 cv;
    UInt32 tqual;
    TypePointer* copy;
    TypeMemberPointer* mcopy;

    switch (type->type) {
        case TYPEVOID:
            if (CMangler_CheckQualifiedSubst(type, cv = qual & (Q_RESTRICT | Q_CV))) {
                return;
            }
            CMangler_MangleQualifier(cv);
            AppendGListByte(&name_mangle_list, 'v');
            return;

        case TYPEINT:
        case TYPEFLOAT:
            if (CMangler_CheckQualifiedSubst(type, cv = qual & (Q_RESTRICT | Q_CV))) {
                return;
            }
            CMangler_MangleQualifier(cv);
            switch (TYPE_INTEGRAL(type)->integral) {
                case IT_BOOL:
                    AppendGListByte(&name_mangle_list, 'b');
                    return;
                case IT_CHAR:
                    AppendGListByte(&name_mangle_list, 'c');
                    return;
                case IT_UCHAR:
                    AppendGListByte(&name_mangle_list, 'h');
                    return;
                case IT_WCHAR_T:
                    AppendGListByte(&name_mangle_list, 'w');
                    return;
                case IT_SCHAR:
                    AppendGListByte(&name_mangle_list, 'a');
                    return;
                case IT_SHORT:
                    AppendGListByte(&name_mangle_list, 's');
                    return;
                case IT_USHORT:
                    AppendGListByte(&name_mangle_list, 't');
                    return;
                case IT_INT:
                    AppendGListByte(&name_mangle_list, 'i');
                    return;
                case IT_UINT:
                    AppendGListByte(&name_mangle_list, 'j');
                    return;
                case IT_LONG:
                    AppendGListByte(&name_mangle_list, 'l');
                    return;
                case IT_ULONG:
                    AppendGListByte(&name_mangle_list, 'm');
                    return;
                case IT_LONGLONG:
                    AppendGListByte(&name_mangle_list, 'x');
                    return;
                case IT_ULONGLONG:
                    AppendGListByte(&name_mangle_list, 'y');
                    return;
                case IT_FLOAT:
                    AppendGListByte(&name_mangle_list, 'f');
                    return;
                case IT_SHORTDOUBLE:
                    AppendGListName(&name_mangle_list, "u14__short_double");
                    return;
                case IT_DOUBLE:
                    AppendGListByte(&name_mangle_list, 'd');
                    return;
                case IT_LONGDOUBLE:
                    AppendGListByte(&name_mangle_list, 'e');
                    return;
                default:
                    CError_FATAL(1686);
            }

        case TYPEENUM:
            if ((cv = qual & (Q_RESTRICT | Q_CV))) {
                if (CMangler_FindTypeSubst(type, cv, TRUE)) {
                    return;
                }
                CMangler_MangleQualifier(cv);
            }
            if (CMangler_FindTypeSubst(type, 0, TRUE)) {
                return;
            }
            if (TYPE_ENUM(type)->enumname) {
                CMangler_MangleNestedName(TYPE_ENUM(type)->nspace, TYPE_ENUM(type)->enumname->name);
            } else {
                CMangler_MangleNestedName(TYPE_ENUM(type)->nspace, "enum");
            }
            CMangler_AddTypeSubst(type, 0);
            if (cv) {
                CMangler_AddTypeSubst(type, cv);
            }
            return;

        case TYPESTRUCT:
            if ((cv = qual & (Q_RESTRICT | Q_CV))) {
                if (CMangler_FindTypeSubst(type, cv, TRUE)) {
                    return;
                }
                CMangler_MangleQualifier(cv);
            }
            if (CMangler_FindTypeSubst(type, 0, TRUE)) {
                return;
            }
            if (TYPE_STRUCT(type)->name && !IsTempName(TYPE_STRUCT(type)->name)) {
                CMangler_MangleSourceName(TYPE_STRUCT(type)->name->name);
            } else {
                switch ((SInt8)TYPE_STRUCT(type)->stype) {
                    case STRUCT_TYPE_STRUCT:
                        CMangler_MangleSourceName("struct");
                        return;
                    case STRUCT_TYPE_UNION:
                        CMangler_MangleSourceName("union");
                        return;
                    case STRUCT_TYPE_CLASS:
                        CMangler_MangleSourceName("class");
                        return;
                    default:
                        CError_FATAL(1877);
                }
            }
            CMangler_AddTypeSubst(type, 0);
            if (cv) {
                CMangler_AddTypeSubst(type, cv);
            }
            return;

        case TYPECLASS:
            if ((cv = qual & (Q_RESTRICT | Q_CV))) {
                if (CMangler_FindTypeSubst(type, cv, TRUE)) {
                    return;
                }
                CMangler_MangleQualifier(cv);
            }
            CMangler_MangleClassQualName(TYPE_CLASS(type), FALSE);
            CMangler_AddTypeSubst(type, 0);
            if (cv) {
                CMangler_AddTypeSubst(type, cv);
            }
            return;

        case TYPEFUNC:
            cv = qual & (Q_RESTRICT | Q_CV);
            if (CMangler_FindTypeSubst(type, cv, TRUE)) {
                return;
            }
            CMangler_MangleFunctionType(TYPE_FUNC(type), TRUE, FALSE);
            CMangler_AddTypeSubst(type, cv);
            return;

        case TYPETEMPLATE:
            CMangler_MangleTemplDepType(TYPE_TEMPLATE(type), qual & (Q_RESTRICT | Q_CV), FALSE);
            return;

        case TYPEMEMBERPOINTER:
            cv = qual & (Q_RESTRICT | Q_CV);
            if (CMangler_FindTypeSubst(type, cv, TRUE)) {
                return;
            }
            tqual = TYPE_MEMBER_POINTER(type)->qual;
            if (tqual & (Q_RESTRICT | Q_CV)) {
                // the member pointer's own qualifiers: the unqualified one is a candidate too
                CMangler_MangleQualifier(tqual);
                mcopy = lalloc(sizeof(TypeMemberPointer));
                *mcopy = *TYPE_MEMBER_POINTER(type);
                mcopy->qual &= ~(Q_RESTRICT | Q_CV);
                if (!CMangler_FindTypeSubst(TYPE(mcopy), cv, TRUE)) {
                    AppendGListByte(&name_mangle_list, 'M');
                    if (IS_TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1)) {
                        if (TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1)->flags & FUNC_VOLATILE) {
                            AppendGListByte(&name_mangle_list, 'V');
                        }
                        if (TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1)->flags & FUNC_CONST) {
                            AppendGListByte(&name_mangle_list, 'K');
                        }
                    }
                    CMangler_MangleTypeAppend(TYPE_MEMBER_POINTER(type)->ty2, 0);
                    CMangler_MangleTypeAppend(
                        TYPE_MEMBER_POINTER(type)->ty1, qual & (Q_RESTRICT | Q_CV)
                    );
                    CMangler_AddTypeSubst(TYPE(mcopy), qual & (Q_RESTRICT | Q_CV));
                }
            } else {
                CMangler_MangleQualifier(tqual);
                AppendGListByte(&name_mangle_list, 'M');
                if (IS_TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1)) {
                    if (TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1)->flags & FUNC_VOLATILE) {
                        AppendGListByte(&name_mangle_list, 'V');
                    }
                    if (TYPE_FUNC(TYPE_MEMBER_POINTER(type)->ty1)->flags & FUNC_CONST) {
                        AppendGListByte(&name_mangle_list, 'K');
                    }
                }
                CMangler_MangleTypeAppend(TYPE_MEMBER_POINTER(type)->ty2, 0);
                CMangler_MangleTypeAppend(TYPE_MEMBER_POINTER(type)->ty1, cv);
            }
            CMangler_AddTypeSubst(type, cv);
            return;

        case TYPEPOINTER:
            cv = qual & (Q_RESTRICT | Q_CV);
            if (CMangler_FindTypeSubst(type, cv, TRUE)) {
                return;
            }
            tqual = TYPE_POINTER(type)->qual;
            if (tqual & (Q_RESTRICT | Q_CV)) {
                // the pointer's own qualifiers: the unqualified pointer is a candidate too
                CMangler_MangleQualifier(tqual & (Q_RESTRICT | Q_CV));
                copy = lalloc(sizeof(TypePointer));
                *copy = *TYPE_POINTER(type);
                copy->qual &= ~(Q_RESTRICT | Q_CV);
                if (!CMangler_FindTypeSubst(TYPE(copy), cv, TRUE)) {
                    if (TYPE_POINTER(type)->qual & Q_REFERENCE) {
                        if (copts.rvalue_refs &&
                            type->type == TYPEPOINTER &&
                            (TYPE_POINTER(type)->qual & Q_RVALUE_REF) == Q_RVALUE_REF) {
                            AppendGListByte(&name_mangle_list, 'O');
                        } else {
                            AppendGListByte(&name_mangle_list, 'R');
                        }
                    } else {
                        AppendGListByte(&name_mangle_list, 'P');
                    }
                    CMangler_MangleTypeAppend(
                        TYPE_POINTER(type)->target, qual & (Q_RESTRICT | Q_CV)
                    );
                    CMangler_AddTypeSubst(TYPE(copy), qual & (Q_RESTRICT | Q_CV));
                }
            } else {
                if (tqual & Q_REFERENCE) {
                    if (copts.rvalue_refs &&
                        type->type == TYPEPOINTER &&
                        (tqual & Q_RVALUE_REF) == Q_RVALUE_REF) {
                        AppendGListByte(&name_mangle_list, 'O');
                    } else {
                        AppendGListByte(&name_mangle_list, 'R');
                    }
                } else {
                    AppendGListByte(&name_mangle_list, 'P');
                }
                CMangler_MangleTypeAppend(TYPE_POINTER(type)->target, cv);
            }
            CMangler_AddTypeSubst(type, cv);
            return;

        case TYPEARRAY:
            cv = qual & (Q_RESTRICT | Q_CV);
            if (CMangler_FindTypeSubst(type, cv, TRUE)) {
                return;
            }
            AppendGListByte(&name_mangle_list, 'A');
            CMangler_MangleNumber(((TypeArray301*)type)->count);
            AppendGListByte(&name_mangle_list, '_');
            CMangler_MangleTypeAppend(TYPE_POINTER(type)->target, cv);
            CMangler_AddTypeSubst(type, cv);
            return;

        default:
            CError_FATAL(1900);
    }
}

// <encoding> of a function: its (nested) name, template arguments and parameter types
static void CMangler_MangleFunctionEncoding(Object* obj) {
    TypeFunc* tfunc;
    UInt32 qual;
    Boolean nested;
    Boolean withreturn;
    Boolean templreturn;
    Object* tobj;
    char* name;

    tfunc = TYPE_FUNC(obj->type);
    CError_ASSERT(1918, IS_TYPE_FUNC(tfunc));
    templreturn = FALSE;
    withreturn = TRUE;

    if (CMangler_FindTemplateSubst(obj)) {
        if (obj->u.func.inst) {
            tobj = ((TemplateFunction*)func_004AF640(obj->u.func.inst->templ))->tfunc;
            CMangler_MangleTemplateArgs(obj->u.func.inst->args);
            if (!IS_TYPE_FUNC((tfunc = TYPE_FUNC(tobj->type)))) {
                CError_FATAL(2000);
            }
            tfunc = TYPE_FUNC(tobj->type);
            templreturn = TRUE;
        }
        CMangler_MangleFunctionType(tfunc, templreturn, TRUE);
        return;
    }

    qual = 0;
    if (tfunc->flags & FUNC_CONST) {
        qual |= Q_CONST;
    }
    if (tfunc->flags & FUNC_VOLATILE) {
        qual |= Q_VOLATILE;
    }
    nested = CMangler_MangleNestedPrefix(obj->nspace, qual, FALSE);

    if (tfunc->flags & FUNC_CONVERSION) {
        AppendGListName(&name_mangle_list, "cv");
        CMangler_MangleTypeAppend(tfunc->functype, tfunc->qual);
        withreturn = FALSE;
    } else {
        name = obj->name->name;
        if (name[0] == "!!"[0] && name[1] == "!!"[1]) {
            if (tfunc->args && !tfunc->args->next) {
                // the unary forms of the operators that have both
                if (!strcmp(name, "!!pl")) {
                    name = "!!ps";
                } else if (!strcmp(name, "!!mi")) {
                    name = "!!ng";
                } else if (!strcmp(name, "!!an")) {
                    name = "!!ad";
                } else if (!strcmp(name, "!!ml")) {
                    name = "!!de";
                }
            }
            AppendGListName(&name_mangle_list, name + 2);
            if (tfunc->flags & (FUNC_IS_CTOR | FUNC_IS_DTOR)) {
                withreturn = FALSE;
            }
        } else {
            CMangler_MangleSourceName(obj->name->name);
        }
    }

    if (obj->u.func.inst) {
        tobj = ((TemplateFunction*)func_004AF640(obj->u.func.inst->templ))->tfunc;
        CMangler_AddTemplateSubst(tobj);
        CMangler_MangleTemplateArgs(obj->u.func.inst->args);
        if (!IS_TYPE_FUNC(tobj->type)) {
            CError_FATAL(1980);
        }
        tfunc = TYPE_FUNC(tobj->type);
        templreturn = withreturn;
    } else if (TYPE_FUNC(obj->type)->flags & FUNC_IS_TEMPL) {
        CMangler_AddTemplateSubst(obj);
        templreturn = withreturn;
    }

    if (nested) {
        AppendGListByte(&name_mangle_list, 'E');
    }
    CMangler_MangleFunctionType(tfunc, templreturn, TRUE);
}

static void CMangler_FunctionHook(Object* obj) {}

static HashNameNode* CMangler_FunctionLinkName(Object* obj) {
    if (obj->qual & Q_MANGLE_NAME) {
        if (obj->nspace != cscope_root || strcmp("main", obj->name->name)) {
            CMangler_Reset();
            CMangler_FunctionHook(obj);
            AppendGListName(&name_mangle_list, "_Z");
            CMangler_MangleFunctionEncoding(obj);
            return CMangler_MakeName();
        }
    }
    return obj->name;
}

static void CMangler_MangleDataName(Object* obj) {
    Boolean nested = CMangler_MangleNestedPrefix(obj->nspace, 0, FALSE);
    CMangler_MangleSourceName(obj->name->name);
    if (nested) {
        AppendGListByte(&name_mangle_list, 'E');
    }
}

static HashNameNode* CMangler_DataLinkName(Object* obj) {
    if ((obj->qual & Q_MANGLE_NAME) && obj->nspace != cscope_root) {
        CMangler_Reset();
        AppendGListName(&name_mangle_list, "_Z");
        CMangler_MangleDataName(obj);
        return CMangler_MakeName();
    }
    return obj->name;
}

void CMangler_Setup(void) {
    constructor_name_node = GetHashNameNode("!!C1");
    base_ctor_name_node = GetHashNameNode("!!C2");
    deleting_dtor_name_node = GetHashNameNode("!!D0");
    destructor_name_node = GetHashNameNode("!!D1");
    base_dtor_name_node = GetHashNameNode("!!D2");
    asop_name_node = GetHashNameNode("!!aS");
}

char* CMangler_GetOperator(HashNameNode* name) {
    char* str;

    if (name == asop_name_node) {
        return "operator=";
    }

    str = name->name;
    if (!strcmp(str, "!!nw")) {
        return "operator new";
    }
    if (!strcmp(str, "!!dl")) {
        return "operator delete";
    }
    if (!strcmp(str, "!!na")) {
        return "operator new[]";
    }
    if (!strcmp(str, "!!da")) {
        return "operator delete[]";
    }
    if (!strcmp(str, "!!pl")) {
        return "operator+";
    }
    if (!strcmp(str, "!!mi")) {
        return "operator-";
    }
    if (!strcmp(str, "!!ml")) {
        return "operator*";
    }
    if (!strcmp(str, "!!dv")) {
        return "operator/";
    }
    if (!strcmp(str, "!!rm")) {
        return "operator%";
    }
    if (!strcmp(str, "!!eo")) {
        return "operator^";
    }
    if (!strcmp(str, "!!an")) {
        return "operator&";
    }
    if (!strcmp(str, "!!or")) {
        return "operator|";
    }
    if (!strcmp(str, "!!co")) {
        return "operator~";
    }
    if (!strcmp(str, "!!nt")) {
        return "operator!";
    }
    if (!strcmp(str, "!!lt")) {
        return "operator<";
    }
    if (!strcmp(str, "!!gt")) {
        return "operator>";
    }
    if (!strcmp(str, "!!pL")) {
        return "operator+=";
    }
    if (!strcmp(str, "!!mI")) {
        return "operator-=";
    }
    if (!strcmp(str, "!!mL")) {
        return "operator*=";
    }
    if (!strcmp(str, "!!dV")) {
        return "operator/=";
    }
    if (!strcmp(str, "!!rM")) {
        return "operator%=";
    }
    if (!strcmp(str, "!!eO")) {
        return "operator^=";
    }
    if (!strcmp(str, "!!aN")) {
        return "operator&=";
    }
    if (!strcmp(str, "!!oR")) {
        return "operator|=";
    }
    if (!strcmp(str, "!!ls")) {
        return "operator<<";
    }
    if (!strcmp(str, "!!rs")) {
        return "operator>>";
    }
    if (!strcmp(str, "!!lS")) {
        return "operator<<=";
    }
    if (!strcmp(str, "!!rS")) {
        return "operator>>=";
    }
    if (!strcmp(str, "!!eq")) {
        return "operator==";
    }
    if (!strcmp(str, "!!ne")) {
        return "operator!=";
    }
    if (!strcmp(str, "!!le")) {
        return "operator<=";
    }
    if (!strcmp(str, "!!ge")) {
        return "operator>=";
    }
    if (!strcmp(str, "!!aa")) {
        return "operator&&";
    }
    if (!strcmp(str, "!!oo")) {
        return "operator||";
    }
    if (!strcmp(str, "!!pp")) {
        return "operator++";
    }
    if (!strcmp(str, "!!mm")) {
        return "operator--";
    }
    if (!strcmp(str, "!!cm")) {
        return "operator,";
    }
    if (!strcmp(str, "!!pm")) {
        return "operator->*";
    }
    if (!strcmp(str, "!!pt")) {
        return "operator*";
    }
    if (!strcmp(str, "!!cl")) {
        return "operator()";
    }
    if (!strcmp(str, "!!ix")) {
        return "operator[]";
    }
    return NULL;
}

HashNameNode* CMangler_OperatorName(short token) {
    switch (token) {
        case TK_NEW:
            return GetHashNameNode("!!nw");
        case TK_DELETE:
            return GetHashNameNode("!!dl");
        case TK_NEW_ARRAY:
            return GetHashNameNode("!!na");
        case TK_DELETE_ARRAY:
            return GetHashNameNode("!!da");
        case '+':
            return GetHashNameNode("!!pl");
        case '-':
            return GetHashNameNode("!!mi");
        case '*':
            return GetHashNameNode("!!ml");
        case '/':
            return GetHashNameNode("!!dv");
        case '%':
            return GetHashNameNode("!!rm");
        case '^':
            return GetHashNameNode("!!eo");
        case '&':
            return GetHashNameNode("!!an");
        case '|':
            return GetHashNameNode("!!or");
        case '~':
            return GetHashNameNode("!!co");
        case '!':
            return GetHashNameNode("!!nt");
        case '=':
            return asop_name_node;
        case '<':
            return GetHashNameNode("!!lt");
        case '>':
            return GetHashNameNode("!!gt");
        case TK_ADD_ASSIGN:
            return GetHashNameNode("!!pL");
        case TK_SUB_ASSIGN:
            return GetHashNameNode("!!mI");
        case TK_MULT_ASSIGN:
            return GetHashNameNode("!!mL");
        case TK_DIV_ASSIGN:
            return GetHashNameNode("!!dV");
        case TK_MOD_ASSIGN:
            return GetHashNameNode("!!rM");
        case TK_XOR_ASSIGN:
            return GetHashNameNode("!!eO");
        case TK_AND_ASSIGN:
            return GetHashNameNode("!!aN");
        case TK_OR_ASSIGN:
            return GetHashNameNode("!!oR");
        case TK_SHL:
            return GetHashNameNode("!!ls");
        case TK_SHR:
            return GetHashNameNode("!!rs");
        case TK_LESS_QUESTION:
            return GetHashNameNode("!!v25__min");
        case TK_GREATER_QUESTION:
            return GetHashNameNode("!!v25__max");
        case TK_SHL_ASSIGN:
            return GetHashNameNode("!!lS");
        case TK_SHR_ASSIGN:
            return GetHashNameNode("!!rS");
        case TK_LOGICAL_EQ:
            return GetHashNameNode("!!eq");
        case TK_LOGICAL_NE:
            return GetHashNameNode("!!ne");
        case TK_LESS_EQUAL:
            return GetHashNameNode("!!le");
        case TK_GREATER_EQUAL:
            return GetHashNameNode("!!ge");
        case TK_LOGICAL_AND:
            return GetHashNameNode("!!aa");
        case TK_LOGICAL_OR:
            return GetHashNameNode("!!oo");
        case TK_INCREMENT:
            return GetHashNameNode("!!pp");
        case TK_DECREMENT:
            return GetHashNameNode("!!mm");
        case ',':
            return GetHashNameNode("!!cm");
        case TK_ARROW_STAR:
            return GetHashNameNode("!!pm");
        case TK_ARROW:
            return GetHashNameNode("!!pt");
        case '(':
            return GetHashNameNode("!!cl");
        case '[':
            return GetHashNameNode("!!ix");
        default:
            return NULL;
    }
}

// _ZTV <class>, then each virtual base: __ <base> _at_ <offset>; with an offset, a vtable for
// the class inside another: _in_ <type> _at_ <offset>
HashNameNode* CMangler_CtorVTableName(TypeClass* tclass, Type* type, SInt32 offset) {
    VClassList* vbase;

    CMangler_Reset();
    AppendGListName(&name_mangle_list, "_ZTV");
    CMangler_MangleTypeAppend(TYPE(tclass), 0);
    if (!offset) {
        for (vbase = tclass->vbases; vbase; vbase = vbase->next) {
            AppendGListName(&name_mangle_list, "__");
            CMangler_MangleTypeAppend(TYPE(vbase->base), 0);
            AppendGListName(&name_mangle_list, "_at_");
            CMangler_MangleNumber(vbase->offset);
        }
    } else {
        AppendGListName(&name_mangle_list, "_in_");
        CMangler_MangleTypeAppend(type, 0);
        AppendGListName(&name_mangle_list, "_at_");
        CMangler_MangleNumber(offset);
    }
    return CMangler_MakeName();
}

HashNameNode* CMangler_VTableName(TypeClass* tclass) {
    CMangler_Reset();
    AppendGListName(&name_mangle_list, "_ZTV");
    CMangler_MangleTypeAppend(TYPE(tclass), 0);
    return CMangler_MakeName();
}

HashNameNode* CMangler_VTTName(TypeClass* tclass) {
    CMangler_Reset();
    AppendGListName(&name_mangle_list, "_ZTT");
    CMangler_MangleTypeAppend(TYPE(tclass), 0);
    return CMangler_MakeName();
}

HashNameNode* CMangler_RTTIObjectName(Type* type, UInt32 qual) {
    CMangler_Reset();
    AppendGListName(&name_mangle_list, "_ZTI");
    CMangler_MangleTypeAppend(type, qual);
    return CMangler_MakeName();
}

HashNameNode* CMangler_RTTINameName(Type* type, UInt32 qual) {
    CMangler_Reset();
    AppendGListName(&name_mangle_list, "_ZTS");
    CMangler_MangleTypeAppend(type, qual);
    return CMangler_MakeName();
}

HashNameNode* CMangler_ConversionFuncName(Type* type, UInt32 qual) {
    if (CTemplTool_IsTemplateArgumentDependentType(type)) {
        return GetHashNameNode("!!cv");
    }
    CMangler_Reset();
    AppendGListName(&name_mangle_list, "!!cv");
    CMangler_MangleTypeAppend(type, qual);
    return CMangler_MakeName();
}

// a template's instances keep its name: the arguments are mangled with each function
HashNameNode* CMangler_TemplateInstanceName(HashNameNode* basename, TemplArg* args) {
    return basename;
}

// append keeps what is already in name_mangle_list (but no earlier substitutions)
void CMangler_MangleType(Type* type, UInt32 qual, Boolean append) {
    SInt32 size;

    if (append) {
        size = name_mangle_list.size;
        CMangler_Reset();
        name_mangle_list.size = size;
    } else {
        CMangler_Reset();
    }
    CMangler_MangleTypeAppend(type, qual);
}

HashNameNode* CMangler_GetCovariantFunctionName(Object* dobj, TypeClass* theclass) {
    HashNameNode* linkname = CMangler_GetLinkName(dobj);

    CMangler_Reset();
    AppendGListName(&name_mangle_list, linkname->name);
    AppendGListName(&name_mangle_list, "@@");
    CMangler_MangleTypeAppend(TYPE(theclass), 0);
    return CMangler_MakeName();
}

// _ZTh <offset> _ <encoding>, or with a virtual offset _ZTv <offset> _ <voffset> _ <encoding>
HashNameNode* CMangler_ThunkName(
    Object* vfunc, SInt32 this_delta, SInt32 return_delta, SInt32 ctoroffset
) {
    CError_ASSERT(2539, return_delta == 0);
    CMangler_Reset();
    CMangler_FunctionHook(vfunc);
    AppendGListName(&name_mangle_list, "_ZT");
    if (ctoroffset) {
        AppendGListByte(&name_mangle_list, 'v');
        CMangler_MangleNumber(this_delta);
        AppendGListByte(&name_mangle_list, '_');
        CMangler_MangleNumber(ctoroffset);
    } else {
        AppendGListByte(&name_mangle_list, 'h');
        CMangler_MangleNumber(this_delta);
    }
    AppendGListByte(&name_mangle_list, '_');
    CMangler_MangleFunctionEncoding(vfunc);
    return CMangler_MakeName();
}

HashNameNode* CMangler_GetLinkName(Object* obj) {
    while (obj->datatype == DALIAS) {
        obj = obj->u.alias.object;
    }

    switch (obj->datatype) {
        case DFUNC:
        case DVFUNC:
            if (!obj->u.func.linkname) {
                obj->u.func.linkname = CMangler_FunctionLinkName(obj);
            }
            return obj->u.func.linkname;
        case DDATA:
            if (!obj->u.data.linkname) {
                obj->u.data.linkname = CMangler_DataLinkName(obj);
            }
            return obj->u.data.linkname;
        case DINLINEFUNC:
            return CMangler_FunctionLinkName(obj);
        case DLOCAL:
        case DABSOLUTE:
        case DLABEL:
            return obj->name;
        default:
            CError_FATAL(2631);
            return NULL;
    }
}

static void CMangler_DataHook(Object* obj) {}

// a static local of a function with external linkage: _ZZ <encoding> E <name> [_ <n>]
void func_0049F5A0(Object* obj, Object* func, SInt32 index) {
    CError_ASSERT(2661, CParser_IsDataObject(obj));
    CMangler_Reset();
    CMangler_DataHook(obj);
    AppendGListName(&name_mangle_list, "_ZZ");
    CMangler_MangleFunctionEncoding(func);
    AppendGListByte(&name_mangle_list, 'E');
    CMangler_MangleSourceName(obj->name->name);
    if (index > 0) {
        AppendGListByte(&name_mangle_list, '_');
        CMangler_MangleNumber(index - 1);
    }
    obj->u.data.linkname = CMangler_MakeName();
}

// a static local's guard: _ZGV and the local's name without its _Z
void func_0049F480(Object* guard, Object* obj) {
    char* name;

    CError_ASSERT(2687, CParser_IsDataObject(guard));
    CError_ASSERT(2688, CParser_IsDataObject(obj) && obj->u.data.linkname);
    CMangler_Reset();
    CMangler_DataHook(guard);
    AppendGListName(&name_mangle_list, "_ZGV");
    name = obj->u.data.linkname->name;
    if (name[0] == '_' && name[1] == 'Z') {
        name += 2;
    }
    AppendGListName(&name_mangle_list, name);
    guard->u.data.linkname = CMangler_MakeName();
}

// a string literal of a function with external linkage: _ZZ <encoding> Es [_ <n>]
void func_0049F360(Object* obj, Object* func, SInt32 index) {
    CError_ASSERT(2708, CParser_IsDataObject(obj));
    CMangler_Reset();
    CMangler_DataHook(obj);
    AppendGListName(&name_mangle_list, "_ZZ");
    CMangler_MangleFunctionEncoding(func);
    AppendGListName(&name_mangle_list, "Es");
    if (index > 0) {
        AppendGListByte(&name_mangle_list, '_');
        CMangler_MangleNumber(index - 1);
    }
    obj->u.data.linkname = CMangler_MakeName();
}
