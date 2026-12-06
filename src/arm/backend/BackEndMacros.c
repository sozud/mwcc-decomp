// mwccarm b137: the ARM back end's predefined macros (BackEndMacros.c): their insertion
// (0x4EFEA0). They expand to nothing, but __profile__ to 1 and the Palm OS ones to 0x0120 (their
// expansion, 0x4F0000).
#include "compiler/mwcc_core.h"
#include "arm/CPreprocessor.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CScope.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroUtil.h"
#include "compiler/IroVars.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include <stdlib.h>
#include <string.h>
extern Boolean CScope_IsStdNameSpace(NameSpace* nspace); // CScope.c

static PrepMacro armM; // 0x6141F0
static PrepMacro arm2M; // 0x6141CC
static PrepMacro thumbM; // 0x6141A8
static PrepMacro bigendianM; // 0x614184
static PrepMacro interworkingM; // 0x614160
static PrepMacro ropiM; // 0x61413C
static PrepMacro rwpiM; // 0x614118
static PrepMacro softfpM; // 0x6140F4
static PrepMacro profileM; // 0x6140D0
static PrepMacro armletM; // 0x6140AC
static PrepMacro paceM; // 0x614088
static UInt8 backend_macro_218; // 0x614218
static HashNameNode* backend_macro_21A; // 0x61421A: errno's name (#pragma, 0x4F01B0)
static UInt8 backend_macro_21E; // 0x61421E

// 0x4F0000: a back end macro's text
char* BackEnd_GetSpecialMacroText(CompilerLinkerParamBlk* params, PrepMacro* macro) {
    if (macro == &armM ||
        macro == &arm2M ||
        macro == &thumbM ||
        macro == &bigendianM ||
        macro == &interworkingM ||
        macro == &ropiM ||
        macro == &rwpiM ||
        macro == &softfpM) {
        return "";
    }
    if (macro == &profileM) {
        return "1";
    }
    if (macro == &armletM || macro == &paceM) {
        return "0x0120";
    }
    CError_Internal("BackEndMacros.c", 81);
    return "";
}

// 0x4EFEA0
void BackEnd_DefineSpecialMacros(CompilerLinkerParamBlk* params, PrepSpecialMacroFunc func) {
    func(params, &armM, "__arm", NULL);
    func(params, &arm2M, "__arm__", NULL);
    if (copts.thumb) {
        func(params, &thumbM, "__thumb", NULL);
    }
    if (!copts.littleendian) {
        func(params, &bigendianM, "__BIG_ENDIAN", NULL);
    }
    if (copts.interworking) {
        func(params, &interworkingM, "__APCS_INTERWORKING", NULL);
    }
    if (copts.PIC) {
        func(params, &ropiM, "__APCS_ROPI", NULL);
    }
    if (copts.PID && !copts.pace_native_object) {
        func(params, &rwpiM, "__APCS_RWPI", NULL);
    }
    if (!copts.fpu) {
        func(params, &softfpM, "__SOFTFP__", NULL);
    }
    if (copts.profile) {
        func(params, &profileM, "__profile__", NULL);
    }
    if (copts.pace_native_object) {
        func(params, &armletM, "__PALMOS_ARMLET__", NULL);
        func(params, &paceM, "__PACE_NATIVE_OBJECT__", NULL);
    }
}

// 0x4F0160: a compile starts (C_Compiler_Setup)
void BackEnd_ResetMacros(void) {
    backend_macro_21A = 0;
    backend_macro_21E = 0;
    backend_macro_218 = 0;
}

// 0x4F0180: errno's object is known (by name, or the library has none)
Boolean BackEnd_ErrnoKnown(void) {
    if (backend_macro_21E && backend_macro_21A && backend_macro_21A->name[0]) {
        return 1;
    }
    return backend_macro_218 != 0;
}

// 0x4F02B0: a variable that may be errno
static Boolean BackEnd_IsErrnoObject(Object* obj) {
    return Inline_IsObjectData(obj) && obj->sclass != TK_STATIC;
}

// 0x4F0220: the optimizer's variable for errno
VarRecord* BackEnd_FindErrnoVar(void) {
    VarRecord* var;
    Object* obj;

    if (!backend_macro_21E || !backend_macro_21A) {
        return NULL;
    }
    for (var = IRO_FirstVar; var; var = var->next) {
        obj = var->object;
        if (obj && obj->name == backend_macro_21A && BackEnd_IsErrnoObject(obj)) {
            if (!copts.cplusplus ||
                CScope_IsStdNameSpace(obj->nspace) ||
                obj->nspace == cscope_root) {
                return var;
            }
        }
    }
    return NULL;
}

// the C library functions the optimizer may evaluate (0x5E6420): b137 evaluates none
typedef struct BackEndStdFunc {
    const char* name;
    Boolean (*evaluate)(IROLinear* call, IROList* result);
} BackEndStdFunc;

static BackEndStdFunc backend_stdfuncs[95] = {
    {"abs", NULL},      {"acos", NULL},     {"acosf", NULL},   {"acosh", NULL},
    {"acoshf", NULL},   {"acoshl", NULL},   {"acosl", NULL},   {"asin", NULL},
    {"asinf", NULL},    {"asinh", NULL},    {"asinhf", NULL},  {"asinhl", NULL},
    {"asinl", NULL},    {"atan", NULL},     {"atanf", NULL},   {"atanh", NULL},
    {"atanhf", NULL},   {"atanhl", NULL},   {"atanl", NULL},   {"cbrt", NULL},
    {"cbrtf", NULL},    {"cbrtl", NULL},    {"ceil", NULL},    {"ceilf", NULL},
    {"ceill", NULL},    {"cos", NULL},      {"cosf", NULL},    {"cosl", NULL},
    {"erf", NULL},      {"erff", NULL},     {"erfl", NULL},    {"fabs", NULL},
    {"fabsf", NULL},    {"fabsl", NULL},    {"floor", NULL},   {"floorf", NULL},
    {"floorl", NULL},   {"ilogb", NULL},    {"ilogbf", NULL},  {"ilogbl", NULL},
    {"isdigit", NULL},  {"isxdigit", NULL}, {"labs", NULL},    {"llabs", NULL},
    {"llrint", NULL},   {"llrintf", NULL},  {"llrintl", NULL}, {"llround", NULL},
    {"llroundf", NULL}, {"llroundl", NULL}, {"log", NULL},     {"log10", NULL},
    {"log10f", NULL},   {"log10l", NULL},   {"log1p", NULL},   {"log1pf", NULL},
    {"log1pl", NULL},   {"log2", NULL},     {"log2f", NULL},   {"log2l", NULL},
    {"logb", NULL},     {"logbf", NULL},    {"logbl", NULL},   {"logf", NULL},
    {"logl", NULL},     {"lrint", NULL},    {"lrintf", NULL},  {"lrintl", NULL},
    {"lround", NULL},   {"lroundf", NULL},  {"lroundl", NULL}, {"memcmp", NULL},
    {"round", NULL},    {"roundf", NULL},   {"roundl", NULL},  {"sin", NULL},
    {"sinf", NULL},     {"sinl", NULL},     {"sqrt", NULL},    {"sqrtf", NULL},
    {"sqrtl", NULL},    {"strcmp", NULL},   {"strcspn", NULL}, {"strlen", NULL},
    {"strncmp", NULL},  {"strspn", NULL},   {"tan", NULL},     {"tanf", NULL},
    {"tanh", NULL},     {"tanhf", NULL},    {"tanhl", NULL},   {"tanl", NULL},
    {"trunc", NULL},    {"truncf", NULL},   {"truncl", NULL},
};

extern Boolean b137_func_0051BB60(IROLinear* nd); // IroUtil.c

// 0x4F00D0: a call's library function name: a function declared with a prototype
static const char* BackEnd_StdFuncName(Object* obj) {
    if (obj &&
        obj->name &&
        IRO_IsFunctionObject(obj) &&
        obj->type &&
        obj->type->type == TYPEFUNC &&
        (TYPE_FUNC(obj->type)->flags & 0x1000000)) {
        return obj->name->name;
    }
    return NULL;
}

// 0x4F0110
static int BackEnd_CompareStdFunc(const void* key, const void* entry) {
    return strcmp((const char*)key, ((const BackEndStdFunc*)entry)->name);
}

// 0x4F0130
static BackEndStdFunc* BackEnd_FindStdFunc(Object* obj) {
    const char* name = BackEnd_StdFuncName(obj);

    if (!name) {
        return NULL;
    }
    return bsearch(name, backend_stdfuncs, 95, sizeof(BackEndStdFunc), BackEnd_CompareStdFunc);
}

// 0x4F02D0: calls of known library functions evaluated (none: no entry has an evaluator)
void IRO_EvaluateStandardFunctionCalls(IROLinear* nd) {
    BackEndStdFunc* entry;
    Object* obj;
    IROList list;

    for (; nd; nd = nd->next) {
        if (nd->type != IROLinearFunccall || (nd->u.funccall.functype->flags & 0x200)) {
            continue;
        }
        if (nd->u.funccall.callee->type != IROLinearOperand ||
            nd->u.funccall.callee->u.node->type != EOBJREF ||
            !(obj = nd->u.funccall.callee->u.node->data.objref)) {
            continue;
        }
        entry = BackEnd_FindStdFunc(obj);
        if (!entry || !entry->evaluate || b137_func_0051BB60(nd)) {
            continue;
        }
        IRO_InitList(&list);
        if (entry->evaluate(nd, &list)) {
            if (list.tail) {
                IRO_PasteAfter(list.head, list.tail, nd);
                IRO_LocateFather_Cut_And_Paste(nd, list.tail);
            } else {
                IRO_NopOut(nd);
            }
        }
        IRO_ResetList(&list);
    }
}
