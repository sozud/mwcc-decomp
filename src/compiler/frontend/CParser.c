#include "compiler/mwcc_core.h"
#include "compiler/CParser.h"
#include "compiler/IroPointerAnalysis.h"
#include "compiler/IrOptimizer.h"
#include "compiler/BE_elf.h"
#include "compiler/CABI.h"
#include "compiler/CClass.h"
#include "compiler/CDecl.h"
#include "compiler/CError.h"
#include "compiler/CExpr.h"
#include "compiler/CFunc.h"
#include "compiler/CInit.h"
#include "compiler/CInline.h"
#include "compiler/CInt64.h"
#include "compiler/CIRTransform.h"
#include "compiler/CMachine.h"
#include "compiler/CMangler.h"
#include "compiler/CObjC.h"
#include "compiler/CodeGen.h"
#include "compiler/CompilerTools.h"
#include "compiler/CPrep.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CScope.h"
#include "compiler/CSOM.h"
#include "compiler/CTemplateNew.h"
#include "compiler/CTemplateTools.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/templates.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include "compiler/win32.h"
#if MWCC_ARM
#include "arm/CIRStream.h"
#include "arm/CMiddleLayer.h"
#include "driver/CCompiler.h"
#endif
#include "driver/COSToolsCLT.h"
#include <setjmp.h>
#include <stdarg.h>
#include <string.h>

FileOffsetInfo cparser_fileoffset;
TStreamElement symdecltoken;
ParserTryBlock* trychain;
Boolean dont_set_references;
TypeStruct ptmstruct;
TypeStruct catchinfostruct;
Boolean in_assembler;
Boolean illegalimplicitconversion;
Boolean in_func_arglist;
NameSpaceName* newp_fobj;
NameSpaceName* newa_fobj;
NameSpaceName* delp_fobj;
NameSpaceName* dela_fobj;
Object* newh_func;
Object* delh_func;
Object* copy_func;
Object* clear_func;
Object* Rgtid_func;
Object* Rdync_func;
Object* rt_ptmf_cast;
Object* rt_ptmf_cmpr;
Object* rt_ptmf_test;
Object* rt_ptmf_call;
Object* rt_ptmf_scall;
Object* rt_ptmf_call4;
Object* rt_ptmf_scall4;
Object* rt_ptmf_null;
#if MWCC_OLD
Object* rt_builtin_next_arg; // b69 0x57ABAC
#endif
Object* rt_som_new;
Object* rt_som_newcheck;
Object* rt_som_check;
Object* rt_som_glue1;
Object* rt_som_glue2;
Object* rt_som_glue3;
Object* carr_func;
Object* cnar_func;
Object* darr_func;
Object* dnar_func;
Object* dnar3_func;
Object* Xgreg_func;
Object* Xthrw_func;
#if MWCC_ARM
Object* b137_rethrow_func; // 0x63A6D4: __rethrow (CMiddleLayer's exception analysis)
#endif
Object* Xicth_func;
Object* Xecth_func;
Object* Xunex_func;
CompilerLinkerOptions copts;
#if OLD_IS(OLD_233)
COptsT233 copts_tail;
#endif
#if MWCC_OLD
COptsX coptsx; // fields b69's copts does not have (CParser.h)
#endif
GList name_mangle_list;
HashNameNode* no_name_node;
HashNameNode* temp_argument_name;
HashNameNode* this_name_node;
HashNameNode* self_name_node;
HashNameNode* vptr_name_node;
CallbackAction* callbackactions;
Boolean fatalerrors;
Boolean anyerrors;
jmp_buf errorreturn;
char string[256];
static HashNameNode* uniquenamespacename;
static SInt32 uniqueid;

struct ClassAction {
    struct ClassAction* next;
    TypeClass* tclass;
};
static struct ClassAction* cparser_classactions;

#if !MWCC_ARM // b137 keeps these in CMiddleLayer.c
struct ParentCleanup {
    struct ParentCleanup* next;
    TypeClass* tclass;
};
static struct ParentCleanup* cparser_parentcleanup;

struct SFuncList {
    struct SFuncList* next;
    Object* func;
    Object* obj;
    ENode* expr;
};
static struct SFuncList* cparser_sfunclist;
#endif

Type sttemplexpr = {TYPETEMPLDEPEXPR, 0};
Type stillegal = {TYPEILLEGAL, 1};
#if !MWCCPSP_NATIVE || MWCC_OLD
Type stvoid = {TYPEVOID, 0};
#endif // natively in src/native/exe_data.c (but b69's and b52's here), padded: 3.0.1 reads it as a TypeIntegral
TypePointer void_ptr = {TYPEPOINTER, 0, &stvoid, 0};
#if MWCC_OLD_LATE
// b52 0x5601F8: char * (__clear's first parameter, Intrinsics.c); undefined before, so the
// native linked a stub in its place
TypePointer char_ptr = {TYPEPOINTER, 4, TYPE(&stchar), 0};
#elif MWCC_ARM
// b137 0x5C43D2: char * of size 0 (__PROFILE_ENTRY's parameter, Runtime.c)
TypePointer char_ptr = {TYPEPOINTER, 0, TYPE(&stchar), 0};
#endif
TypeFunc rt_func = {TYPEFUNC, 0, NULL, NULL, &stvoid, 0, 0};

#ifndef __MWERKS__
extern TypeIntegral stcustomtype113;
extern TypeIntegral stcustomtype114;

typedef struct OriginalObject {
    const void* object;
    UInt32 size;
    UInt32 address;
} OriginalObject;

#if VERSION < VERSION_GC_2_5
#define ORIGINAL(object, v2_0, v2_5, v2_6, v2_7) {&(object), sizeof(object), v2_0}
#elif VERSION == VERSION_GC_2_5
#define ORIGINAL(object, v2_0, v2_5, v2_6, v2_7) {&(object), sizeof(object), v2_5}
#elif VERSION == VERSION_GC_2_6
#define ORIGINAL(object, v2_0, v2_5, v2_6, v2_7) {&(object), sizeof(object), v2_6}
#else
#define ORIGINAL(object, v2_0, v2_5, v2_6, v2_7) {&(object), sizeof(object), v2_7}
#endif

// clang-format off
static const OriginalObject original_objects[] = {
    ORIGINAL(stbool,                0x005AFE70, 0x005B0E90, 0x005B0E90, 0x005B0E90),
    ORIGINAL(stchar,                0x005AFE78, 0x005B0E98, 0x005B0E98, 0x005B0E98),
    ORIGINAL(stsignedchar,          0x005AFE80, 0x005B0EA0, 0x005B0EA0, 0x005B0EA0),
    ORIGINAL(stunsignedchar,        0x005AFE88, 0x005B0EA8, 0x005B0EA8, 0x005B0EA8),
    ORIGINAL(stwchar,               0x005AFE90, 0x005B0EB0, 0x005B0EB0, 0x005B0EB0),
    ORIGINAL(stsignedshort,         0x005AFE98, 0x005B0EB8, 0x005B0EB8, 0x005B0EB8),
    ORIGINAL(stunsignedshort,       0x005AFEA0, 0x005B0EC0, 0x005B0EC0, 0x005B0EC0),
    ORIGINAL(stsignedint,           0x005AFEA8, 0x005B0EC8, 0x005B0EC8, 0x005B0EC8),
    ORIGINAL(stunsignedint,         0x005AFEB0, 0x005B0ED0, 0x005B0ED0, 0x005B0ED0),
    ORIGINAL(stsignedlong,          0x005AFEB8, 0x005B0ED8, 0x005B0ED8, 0x005B0ED8),
    ORIGINAL(stunsignedlong,        0x005AFEC0, 0x005B0EE0, 0x005B0EE0, 0x005B0EE0),
    ORIGINAL(stsignedlonglong,      0x005AFEC8, 0x005B0EE8, 0x005B0EE8, 0x005B0EE8),
    ORIGINAL(stunsignedlonglong,    0x005AFED0, 0x005B0EF0, 0x005B0EF0, 0x005B0EF0),
    ORIGINAL(stfloat,               0x005AFED8, 0x005B0EF8, 0x005B0EF8, 0x005B0EF8),
    ORIGINAL(stshortdouble,         0x005AFEE0, 0x005B0F00, 0x005B0F00, 0x005B0F00),
    ORIGINAL(stdouble,              0x005AFEE8, 0x005B0F08, 0x005B0F08, 0x005B0F08),
    ORIGINAL(stlongdouble,          0x005AFEF0, 0x005B0F10, 0x005B0F10, 0x005B0F10),
    ORIGINAL(stcustomtype113,       0x005AFEF8, 0x005B0F18, 0x005B0F18, 0x005B0F18),
    ORIGINAL(stcustomtype114,       0x005AFF00, 0x005B0F20, 0x005B0F20, 0x005B0F20),
    ORIGINAL(stvec2x32float,        0x005AFF08, 0x005B0F28, 0x005B0F28, 0x005B0F28),
    ORIGINAL(stvectorunsignedchar,  0x005B03C0, 0x005B13E0, 0x005B13E0, 0x005B13E0),
    ORIGINAL(stvectorsignedchar,    0x005B03D4, 0x005B13F4, 0x005B13F4, 0x005B13F4),
    ORIGINAL(stvectorboolchar,      0x005B03E8, 0x005B1408, 0x005B1408, 0x005B1408),
    ORIGINAL(stvectorunsignedshort, 0x005B03FC, 0x005B141C, 0x005B141C, 0x005B141C),
    ORIGINAL(stvectorsignedshort,   0x005B0410, 0x005B1430, 0x005B1430, 0x005B1430),
    ORIGINAL(stvectorboolshort,     0x005B0424, 0x005B1444, 0x005B1444, 0x005B1444),
    ORIGINAL(stvectorunsignedlong,  0x005B0438, 0x005B1458, 0x005B1458, 0x005B1458),
    ORIGINAL(stvectorsignedlong,    0x005B044C, 0x005B146C, 0x005B146C, 0x005B146C),
    ORIGINAL(stvectorboollong,      0x005B0460, 0x005B1480, 0x005B1480, 0x005B1480),
    ORIGINAL(stvectorfloat,         0x005B0474, 0x005B1494, 0x005B1494, 0x005B1494),
    ORIGINAL(stvectorpixel,         0x005B0488, 0x005B14A8, 0x005B14A8, 0x005B14A8),
    ORIGINAL(stvector,              0x005B049C, 0x005B14BC, 0x005B14BC, 0x005B14BC),
    ORIGINAL(sttemplexpr,           0x005BA3B8, 0x005BB3D8, 0x005BB3D8, 0x005BB3D8),
    ORIGINAL(stillegal,             0x005BA3C0, 0x005BB3E0, 0x005BB3E0, 0x005BB3E0),
    ORIGINAL(stvoid,                0x005BA3C8, 0x005BB3E8, 0x005BB3E8, 0x005BB3E8),
    ORIGINAL(void_ptr,              0x005BA3D0, 0x005BB3F0, 0x005BB3F0, 0x005BB3F0),
    ORIGINAL(rt_func,               0x005BA3E0, 0x005BB400, 0x005BB400, 0x005BB400),
    ORIGINAL(ptmstruct,             0x005EA1BA, 0x005EB1F8, 0x005EB1F0, 0x005EF1F0),
    ORIGINAL(catchinfostruct,       0x005EA178, 0x005EB1B6, 0x005EB1AE, 0x005EF1AE),
    ORIGINAL(elipsis,               0x005E3158, 0x005E4178, 0x005E4170, 0x005E4170),
    ORIGINAL(oldstyle,              0x005E54B8, 0x005E63C8, 0x005E63C0, 0x005E63C0),
    ORIGINAL(cscope_currentfunc,    0x005E9CC8, 0x005EABF4, 0x005EABEC, 0x005EEBEC),
};
// clang-format on

#undef ORIGINAL

UInt32 CParser_OriginalAddress(const void* ptr) {
    const OriginalObject* scan;
    const char* p = ptr;

    for (scan = original_objects;
         scan < original_objects + sizeof(original_objects) / sizeof(original_objects[0]);
         scan++) {
        if (p >= (const char*)scan->object && p < (const char*)scan->object + scan->size) {
            return scan->address + (UInt32)(p - (const char*)scan->object);
        }
    }

    return (UInt32)ptr;
}

UInt8 CParser_UncheckedIntegral(Type* type) {
    switch (type->type) {
        case TYPEINT:
        case TYPEFLOAT:
            return TYPE_INTEGRAL(type)->integral;
        case TYPEENUM:
        case TYPESTRUCT:
        case TYPECLASS:
        case TYPEFUNC:
        case TYPEBITFIELD:
        case TYPEMEMBERPOINTER:
        case TYPEPOINTER:
        case TYPEARRAY:
        case TYPEOBJCID:
            return (UInt8)CParser_OriginalAddress(TYPE_POINTER(type)->target);
        case TYPETEMPLATE:
            return TYPE_INTEGRAL(type)->integral;
        default:
            if (CParser_OriginalAddress(type) != (UInt32)type) {
                return 0;
            }
            return TYPE_INTEGRAL(type)->integral;
    }
}
#endif

static void CParser_ParseDeclaration(DeclInfo* di);

Object* CParser_NewRTFunc(Type* rettype, HashNameNode* name, UInt8 kind, int argcount, ...) {
    Object* obj;
    FuncArg* args;
    FuncArg* arg;
    TypeFunc* tfunc;
    va_list va;

    args = NULL;
    if (argcount) {
        va_start(va, argcount);
        while (--argcount >= 0) {
            if (args) {
                arg->next = CParser_NewFuncArg();
                arg = arg->next;
            } else {
                args = arg = CParser_NewFuncArg();
            }
            arg->type = va_arg(va, Type*);
        }
        va_end(va);
    }

    obj = CParser_NewFunctionObject(NULL);

    tfunc = galloc(sizeof(TypeFunc));
    memclrw(tfunc, sizeof(TypeFunc));
    tfunc->type = TYPEFUNC;
    tfunc->functype = rettype;
    tfunc->args = args;
    CDecl_SetFuncFlags(tfunc, 0);

    obj->name = name;
    obj->type = TYPE(tfunc);
    if (kind == 1) {
        obj->qual = Q_MANGLE_NAME;
    }

    CodeGen_UpdateObject(obj);
    return obj;
}

Boolean CParser_IsPublicRuntimeObject(Object* obj) {
    if (newp_fobj->first.object == OBJ_BASE(obj) && !newp_fobj->first.next) {
        return TRUE;
    }
    if (newa_fobj->first.object == OBJ_BASE(obj) && !newa_fobj->first.next) {
        return TRUE;
    }
    if (delp_fobj->first.object == OBJ_BASE(obj) && !delp_fobj->first.next) {
        return TRUE;
    }
    if (dela_fobj->first.object == OBJ_BASE(obj) && !dela_fobj->first.next) {
        return TRUE;
    }
    return CodeGen_IsPublicRuntimeObject(obj);
}

Object* CParser_FindPublicRuntimeObject(HashNameNode* name) {
    NameSpaceObjectList* list = CScope_FindName(cscope_root, name);
    if (list &&
        list->object->otype == OT_OBJECT &&
        (!list->next || list->next->object->otype == OT_TYPETAG)) {
        return OBJECT(list->object);
    } else {
        return NULL;
    }
}

#if MWCCPSP
Object* data_00624720; // __builtin_next_arg
Object* data_00624790; // __register_classobj
Object* data_0062538C; // __unregister_classobj
#endif
#if MWCCPSP

#endif
Boolean CParser_ReInitRuntimeObjects(Boolean is_precompiler) {
#if MWCCPSP
    newp_fobj = CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_NEW));
    if (!newp_fobj) {
#else
    if (!(newp_fobj = CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_NEW)))) {
#endif
        return FALSE;
    }
#if MWCCPSP
    newa_fobj = CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_NEW_ARRAY));
    if (!newa_fobj) {
#else
    if (!(newa_fobj = CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_NEW_ARRAY)))) {
#endif
        return FALSE;
    }
#if MWCCPSP
    delp_fobj = CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_DELETE));
    if (!delp_fobj) {
#else
    if (!(delp_fobj = CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_DELETE)))) {
#endif
        return FALSE;
    }
#if MWCCPSP
    dela_fobj = CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_DELETE_ARRAY));
    if (!dela_fobj) {
#else
    if (!(dela_fobj =
              CScope_FindNameSpaceName(cscope_root, CMangler_OperatorName(TK_DELETE_ARRAY)))) {
#endif
        return FALSE;
    }
#if MWCCPSP

#endif

    newh_func->name = GetHashNameNodeExport("__new_hdl");
    delh_func->name = GetHashNameNodeExport("__del_hdl");
    copy_func->name = GetHashNameNodeExport("__copy");
    clear_func->name = GetHashNameNodeExport("__clear");
    Rgtid_func->name = GetHashNameNodeExport("__get_typeid");
    Rdync_func->name = GetHashNameNodeExport("__dynamic_cast");
    rt_ptmf_cast->name = GetHashNameNodeExport("__ptmf_cast");
    rt_ptmf_cmpr->name = GetHashNameNodeExport("__ptmf_cmpr");
    rt_ptmf_test->name = GetHashNameNodeExport("__ptmf_test");
    rt_ptmf_call->name = GetHashNameNodeExport("__ptmf_call");
    rt_ptmf_scall->name = GetHashNameNodeExport("__ptmf_scall");
    rt_ptmf_call4->name = GetHashNameNodeExport("__ptmf_call4");
    rt_ptmf_scall4->name = GetHashNameNodeExport("__ptmf_scall4");
    rt_ptmf_null->name = GetHashNameNodeExport("__ptmf_null");
    rt_som_new->name = GetHashNameNodeExport("__som_new");
    rt_som_newcheck->name = GetHashNameNodeExport("__som_check_new");
    rt_som_check->name = GetHashNameNodeExport("__som_check_ev");
    rt_som_glue1->name = GetHashNameNodeExport("_som_ptrgl4");
    rt_som_glue2->name = GetHashNameNodeExport("_som_ptrgl5");
    rt_som_glue3->name = GetHashNameNodeExport("_som_ptrgl_");
    carr_func->name = GetHashNameNodeExport("__construct_array");
    cnar_func->name = GetHashNameNodeExport("__construct_new_array");
    darr_func->name = GetHashNameNodeExport("__destroy_arr");
    dnar_func->name = GetHashNameNodeExport("__destroy_new_array");
    dnar3_func->name = GetHashNameNodeExport("__destroy_new_array3");
    Xgreg_func->name = GetHashNameNodeExport("__register_global_object");
    Xthrw_func->name = GetHashNameNodeExport("__throw");
#if MWCC_ARM
    b137_rethrow_func->name = GetHashNameNodeExport("__rethrow");
#endif
    Xicth_func->name = GetHashNameNodeExport("__init__catch");
    Xecth_func->name = GetHashNameNodeExport("__end__catch");
    Xunex_func->name = GetHashNameNodeExport("__unexpected");
#if MWCCPSP
    data_00624790->name = GetHashNameNodeExport("__register_classobj");
    data_0062538C->name = GetHashNameNodeExport("__unregister_classobj");
#endif

    CMangler_Setup();

    no_name_node = GetHashNameNodeExport("@no_name@");
    temp_argument_name = GetHashNameNodeExport("@temp_ptr@");
    this_name_node = GetHashNameNodeExport("this");
    self_name_node = GetHashNameNodeExport("self");
    vptr_name_node = GetHashNameNodeExport("__vptr$");

#if !MWCC_ARM // b137 has no CSOM
    CSOM_Setup(is_precompiler);
#endif
    return CodeGen_ReInitRuntimeObjects(is_precompiler);
}

static void CParser_SetupRuntimeObjects(void) {
    Type* sizet;
    ExceptSpecList* exspecs;
    Object* func;

    exspecs = galloc(sizeof(ExceptSpecList));
    memclrw(exspecs, sizeof(ExceptSpecList));

    sizet = CABI_GetSizeTType();

    func = CParser_NewRTFunc(TYPE(&void_ptr), CMangler_OperatorName(TK_NEW), 1, 1, sizet);
    CScope_AddGlobalObject(func);

    func = CParser_NewRTFunc(TYPE(&void_ptr), CMangler_OperatorName(TK_NEW_ARRAY), 1, 1, sizet);
    CScope_AddGlobalObject(func);

    func = CParser_NewRTFunc(TYPE(&stvoid), CMangler_OperatorName(TK_DELETE), 1, 1, &void_ptr);
#if MWCCPSP
    CError_ASSERT(414, IS_TYPE_FUNC(func->type));
#else
    CError_ASSERT(379, IS_TYPE_FUNC(func->type));
#endif
    TYPE_FUNC(func->type)->exspecs = exspecs;
#if MWCC_ARM
    TYPE_FUNC(func->type)->flags |= FUNC_NOTHROW; // b137 0x443F4E, 0x443F9C
#endif
    CScope_AddGlobalObject(func);

    func =
        CParser_NewRTFunc(TYPE(&stvoid), CMangler_OperatorName(TK_DELETE_ARRAY), 1, 1, &void_ptr);
#if MWCCPSP
    CError_ASSERT(422, IS_TYPE_FUNC(func->type));
#else
    CError_ASSERT(387, IS_TYPE_FUNC(func->type));
#endif
    TYPE_FUNC(func->type)->exspecs = exspecs;
#if MWCC_ARM
    TYPE_FUNC(func->type)->flags |= FUNC_NOTHROW; // b137 0x443F4E, 0x443F9C
#endif
    CScope_AddGlobalObject(func);

    newh_func = CParser_NewRTFunc(TYPE(&void_ptr), NULL, 0, 1, sizet);
    delh_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 1, &void_ptr);

    Rgtid_func = CParser_NewRTFunc(TYPE(&void_ptr), NULL, 0, 2, &void_ptr, &stsignedlong);
    Rdync_func = CParser_NewRTFunc(
        TYPE(&void_ptr), NULL, 0, 5, &void_ptr, &stsignedlong, &void_ptr, &void_ptr, &stsignedshort
    );

    copy_func = CParser_NewRTFunc(TYPE(&void_ptr), NULL, 2, 3, &void_ptr, &void_ptr, sizet);
    clear_func = CParser_NewRTFunc(TYPE(&void_ptr), NULL, 2, 2, &void_ptr, sizet);

    rt_ptmf_cast =
        CParser_NewRTFunc(TYPE(&void_ptr), NULL, 2, 3, &stsignedlong, &void_ptr, &void_ptr);
    rt_ptmf_cmpr = CParser_NewRTFunc(TYPE(&stsignedlong), NULL, 2, 2, &void_ptr, &void_ptr);
    rt_ptmf_test = CParser_NewRTFunc(TYPE(&stsignedlong), NULL, 2, 1, &void_ptr);

    rt_ptmf_call = CParser_NewRTFunc(TYPE(&stvoid), NULL, 2, 0);
    rt_ptmf_scall = CParser_NewRTFunc(TYPE(&stvoid), NULL, 2, 0);
    rt_ptmf_call4 = CParser_NewRTFunc(TYPE(&stvoid), NULL, 2, 0);
    rt_ptmf_scall4 = CParser_NewRTFunc(TYPE(&stvoid), NULL, 2, 0);

    rt_ptmf_null = CParser_NewGlobalDataObject(NULL);
    rt_ptmf_null->type = &stvoid;

#if MWCC_OLD
    rt_builtin_next_arg =
        CParser_NewRTFunc(TYPE(&stvoid), GetHashNameNodeExport("__builtin_next_arg"), 2, 0);
    TYPE_FUNC(rt_builtin_next_arg->type)->flags |= 0x200;

#endif
#if MWCCPSP
    // 3.0.1: the varargs helper
    data_00624720 =
        CParser_NewRTFunc(TYPE(&stvoid), GetHashNameNodeExport("__builtin_next_arg"), 2, 0);
    TYPE_FUNC(data_00624720->type)->flags |= 0x200;
#endif
#if MWCCPSP

#endif
    rt_som_new =
        CParser_NewRTFunc(TYPE(&void_ptr), NULL, 2, 3, &void_ptr, &stsignedlong, &stsignedlong);
    rt_som_newcheck = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 1, &void_ptr);
    rt_som_check = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 1, &void_ptr);
    rt_som_glue1 = CParser_NewRTFunc(TYPE(&stvoid), NULL, 2, 0);
    rt_som_glue2 = CParser_NewRTFunc(TYPE(&stvoid), NULL, 2, 0);
    rt_som_glue3 = CParser_NewRTFunc(TYPE(&stvoid), NULL, 2, 0);

    carr_func =
        CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 5, &void_ptr, &void_ptr, &void_ptr, sizet, sizet);
    cnar_func = CParser_NewRTFunc(
        TYPE(&void_ptr), NULL, 0, 5, &void_ptr, &void_ptr, &void_ptr, sizet, sizet
    );
    darr_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 4, &void_ptr, &void_ptr, sizet, sizet);
    dnar_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 2, &void_ptr, &void_ptr);
    dnar3_func = CParser_NewRTFunc(
        TYPE(&stvoid), NULL, 0, 4, &void_ptr, &void_ptr, &void_ptr, &stsignedshort
    );

    Xgreg_func = CParser_NewRTFunc(TYPE(&void_ptr), NULL, 0, 3, &void_ptr, &void_ptr, &void_ptr);
    Xthrw_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 3, &void_ptr, &void_ptr, &void_ptr);
#if MWCC_ARM
    b137_rethrow_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 0); // b137 (0x4442AF)
#endif
    Xicth_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 1, &void_ptr);
    Xecth_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 1, &void_ptr);
    Xunex_func = CParser_NewRTFunc(TYPE(&stvoid), NULL, 0, 1, &void_ptr);
#if MWCCPSP
    // 3.0.1: two more runtime functions (named in CParser_ReInitRuntimeObjects)
    data_00624790 = CParser_NewRTFunc(TYPE(&void_ptr), NULL, 0, 2, &void_ptr, &void_ptr);
    data_0062538C = CParser_NewRTFunc(TYPE(&void_ptr), NULL, 0, 1, &void_ptr);
#endif

#if MWCC_ARM
    // b137 0x443F4E..0x444363: operator delete and delete[], __del_hdl, __clear,
    // __register_global_object and the class object (un)registration cannot throw
    TYPE_FUNC(delh_func->type)->flags |= FUNC_NOTHROW;
    TYPE_FUNC(clear_func->type)->flags |= FUNC_NOTHROW;
    TYPE_FUNC(Xgreg_func->type)->flags |= FUNC_NOTHROW;
#if MWCCPSP
    TYPE_FUNC(data_00624790->type)->flags |= FUNC_NOTHROW;
    TYPE_FUNC(data_0062538C->type)->flags |= FUNC_NOTHROW;
#endif
#endif

    CodeGen_SetupRuntimeObjects();
#if MWCCPSP
    CError_ASSERT(581, CParser_ReInitRuntimeObjects(FALSE));
#else
    CError_ASSERT(534, CParser_ReInitRuntimeObjects(FALSE));
#endif
}
#if MWCCPSP

#endif
#if MWCCPSP
extern UInt8 data_00625E9F;
extern struct DeferredDefArg* data_00624B70;
extern SInt32 data_006247B8;
extern UInt8 data_005E986C;
#endif

#if MWCC_ARM
extern void CLibrary_Setup(void);
#endif
void CParser_Setup(void) {
    CScope_Setup();
#if MWCC_ARM
    CLibrary_Setup(); // 0x490C00
    CMiddleLayer_Init();
#endif

    name_mangle_list.data = NULL;
    if (InitGList(&name_mangle_list, 256)) {
        CError_NoMem();
    }

    void_ptr.size = 4;
    CError_Init();
    CInit_Init();
    CClass_Init();
    CIRTrans_Setup();
#if !MWCCPSP // no Objective-C in 3.0.1
#if !MWCC_OLD
    CObjC_Setup();
#endif
#endif
    CInline_Init();

    in_assembler = FALSE;
    in_func_arglist = FALSE;
    CParser_SetUniqueID(1);
    dont_set_references = FALSE;

    copts.sideeffects = TRUE;
#if MWCCPSP
    data_00625E9F = 0; // 3.0.1 globals, purpose not known yet
    data_00624B70 = NULL;
#endif
    cparser_classactions = NULL;
    name_obj_check = NULL;
    callbackactions = NULL;
    init_expressions = NULL;
#if !MWCC_ARM // b137 clears them in CMiddleLayer.c (0x44D650)
    cparser_sfunclist = NULL;
#endif
    trychain = NULL;
#if !MWCC_ARM
    cparser_parentcleanup = NULL;
#endif

    memclrw(&cparser_fileoffset, sizeof(FileOffsetInfo));

    memclrw(&catchinfostruct, sizeof(TypeStruct));
    catchinfostruct.type = TYPESTRUCT;
    catchinfostruct.size = 24;
    catchinfostruct.stype = STRUCT_TYPE_STRUCT;
    catchinfostruct.align = 4;
#if MWCC_ARM
    catchinfostruct.flags |= 1;
#endif

    memclrw(&ptmstruct, sizeof(TypeStruct));
    ptmstruct.type = TYPESTRUCT;
    ptmstruct.size = 12;
    ptmstruct.stype = STRUCT_TYPE_STRUCT;
    ptmstruct.align = 4;
#if MWCC_ARM
    ptmstruct.flags |= 1;
#endif

    CMach_Configure();
    CTempl_Setup();

    uniquenamespacename = NULL;
    disallowgreaterthan = FALSE;
#if MWCCPSP
    data_006247B8 = 0;
    data_005E986C = 0;
#endif

    CParser_SetupRuntimeObjects();
#if MWCC_ARM
    CIRStream_Init();
#endif
}

void CParser_Cleanup(void) {
#if MWCC_ARM
    CIRStream_Term();
#endif
    CTempl_Cleanup();
    CIRTrans_Cleanup();
#if !MWCCPSP // no Objective-C in 3.0.1
#if !MWCC_OLD
    CObjC_Cleanup();
#endif
#endif
    CScope_Cleanup();
    FreeGList(&name_mangle_list);
}

short GetPrec(short token) {
    switch (token) {
        case '%':
        case '*':
        case '/':
            return 11;
        case '+':
        case '-':
            return 10;
        case TK_SHL:
        case TK_SHR:
            return 9;
        case '<':
        case '>':
        case TK_LESS_EQUAL:
        case TK_GREATER_EQUAL:
            return 8;
        case TK_LOGICAL_EQ:
        case TK_LOGICAL_NE:
            return 7;
        case '&':
            return 6;
        case '^':
            return 5;
        case '|':
            return 4;
        case TK_LOGICAL_AND:
            return 3;
        case TK_LOGICAL_OR:
            return 2;
        default:
            return 0;
    }
}

#if MWCCPSP
Boolean CParser_ParseOperatorName(
    short* token,
    Boolean allowConversion,
    Boolean parseConversionType,
    Type** conversionType,
    UInt32* conversionQual
) {
#else
Boolean CParser_ParseOperatorName(
    short* token, Boolean allowConversion, Boolean parseConversionType
) {
#endif
    HashNameNode* name;

    switch ((tk = lex())) {
        case TK_NEW:
        case TK_DELETE:
            if (lookahead() == '[') {
                lex();
                if (lex() != ']') {
                    CError_Error(ERR_RBRACKET_EXPECTED);
                }
                tk = (tk == TK_NEW) ? TK_NEW_ARRAY : TK_DELETE_ARRAY;
            }
            break;
        case '(':
            if ((tk = lex()) != ')') {
                CError_Error(ERR_ILLEGAL_OPERATOR);
                return FALSE;
            }
            tk = '(';
            break;
        case '[':
            if ((tk = lex()) != ']') {
                CError_Error(ERR_ILLEGAL_OPERATOR);
                return FALSE;
            }
            tk = '[';
            break;
    }

#if MWCCPSP
    name = CMangler_OperatorName(tk);
    if (name) {
#else
    if ((name = CMangler_OperatorName(tk))) {
#endif
        if (token) {
            *token = tk;
        }
        tk = lex();
        tkidentifier = name;
        return TRUE;
    }

    if (allowConversion) {
        if (parseConversionType) {
            DeclInfo declinfo;
            memclrw(&declinfo, sizeof(DeclInfo));
            conversion_type_name(&declinfo);
#if MWCCPSP
            if (conversionType) {
                *conversionType = declinfo.thetype;
                *conversionQual = declinfo.qual;
            }
#endif
            tkidentifier = CMangler_ConversionFuncName(declinfo.thetype, declinfo.qual);
        }
        if (token) {
            *token = 0;
        }
        return TRUE;
    } else {
        CError_Error(ERR_ILLEGAL_OPERATOR);
        return FALSE;
    }
}

SInt32 CParser_GetUniqueID(void) {
    return uniqueid++;
}

#if MWCC_ARM
// 0x4445B0: every type name of a namespace and of those in it
static void CParser_ForEachTypeName(
    NameSpace* nspace, void (*func)(NameSpace* nspace, HashNameNode* name, Type* type, UInt32 qual)
) {
    SInt32 i;
    NameSpaceName* nsname;
    NameSpaceObjectList* list;
    ObjBase* obj;
    Type* type;

    i = 0;
    do {
        nsname = nspace->is_hash ? nspace->data.hash[i] : nspace->data.list;
        for (; nsname; nsname = nsname->next) {
            for (list = &nsname->first; list; list = list->next) {
                obj = list->object;
                switch (obj->otype) {
                    case OT_TYPE:
                        func(nspace, nsname->name, OBJ_TYPE(obj)->type, OBJ_TYPE(obj)->qual);
                        break;
                    case OT_TYPETAG:
                        type = OBJ_TYPE_TAG(obj)->type;
                        if (type->type == TYPECLASS && TYPE_CLASS(type)->nspace != nspace) {
                            CParser_ForEachTypeName(TYPE_CLASS(type)->nspace, func);
                        }
                        break;
                    case OT_NAMESPACE:
                        CParser_ForEachTypeName(OBJ_NAMESPACE(obj)->nspace, func);
                        break;
                }
            }
        }
        if (!nspace->is_hash) {
            break;
        }
    } while (++i < 0x400);
}

// 0x444650: every type name (DWARF2.c's typedefs)
void b137_func_00444650(
    void (*func)(NameSpace* nspace, HashNameNode* name, Type* type, UInt32 qual)
) {
    CParser_ForEachTypeName(cscope_root, func);
}
#endif

void CParser_PrintUniqueID(char* buf) {
#if MWCC_PS2_SHARED && !MWCC_OLD
    // mwccps2 (b210, b198): the pointer declared first (the PS2 b198 decompilation's)
    char* ptr;
    SInt32 id;
    char mybuf[16];
#else
    SInt32 id;
    char mybuf[16];
    char* ptr;
#endif

    ptr = mybuf;
    id = CParser_GetUniqueID();
    while (id) {
        *(ptr++) = '0' + id % 10;
        id = id / 10;
    }

    while (ptr > mybuf) {
        *(buf++) = *(--ptr);
    }

    *buf = 0;
}

void CParser_SetUniqueID(SInt32 id) {
    uniqueid = id;
}

HashNameNode* CParser_GetUniqueName(void) {
#if MWCC_ARM
    char buf[32];
#else
    char buf[16];
#endif
    buf[0] = '@';
    CParser_PrintUniqueID(buf + 1);
    return GetHashNameNodeExport(buf);
}

HashNameNode* CParser_NameConcat(const char* a, const char* b) {
    char mybuf[256];
    char* buf;
    char* dst;
    int len;

    len = strlen(a) + strlen(b);
    if ((unsigned int)len > (sizeof(mybuf) - 1)) {
        dst = buf = lalloc(len + 1);
    } else {
        dst = buf = mybuf;
    }

    while (*a) {
        *(dst++) = *(a++);
    }
    while (*b) {
        *(dst++) = *(b++);
    }
    *dst = 0;

    return GetHashNameNodeExport(buf);
}

HashNameNode* CParser_AppendUniqueName(char* prefix) {
    char buf[256];
    char* dst;
    int i;
#if MWCC_OLD
    int b69_dead;
#endif

    dst = buf;
#if MWCC_OLD
    for (b69_dead = i = 0; *prefix && i < 240; i++) {
#else
    for (i = 0; *prefix && i < 240; i++) {
#endif
        *(dst++) = *(prefix++);
    }
    *(dst++) = '$';

    CParser_PrintUniqueID(dst);
    return GetHashNameNodeExport(buf);
}

#if MWCCPSP
extern char data_005E9768[0x104]; // the source file's name, fetched once per file

// 3.0.1 (0x44C880): the file name comes from a cache that CParser_Setup
// invalidates (data_005E986C), as a C string.
HashNameNode* CParser_AppendUniqueNameFile(char* prefix) {
    char buf[256];
    char* src;
    char* dst;
    char c;
    int i;

    dst = buf;
    for (i = 0; *prefix && i < 200; i++) {
        *(dst++) = *(prefix++);
    }
    *(dst++) = '$';

    CParser_PrintUniqueID(dst);

    while (*dst) {
        dst++;
        i++;
    }

    if (!data_005E986C) {
        COS_FileGetFSSpecInfo(
            &cparamblkptr->sourcefile, NULL, 0, data_005E9768, sizeof(data_005E9768)
        );
        data_005E986C = TRUE;
    }
    for (src = data_005E9768; (c = *src) && i < 255; i++) {
        src++;
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')) {
            c = '_';
        }
        *(dst++) = c;
    }

    dst[0] = 0;
    return GetHashNameNodeExport(buf);
}
#else
HashNameNode* CParser_AppendUniqueNameFile(char* prefix) {
    unsigned char filename[256];
    char buf[256];
    char* src;
    char* dst;
    char c;
    int i;
    int j;
    int len;
#if MWCC_OLD
    int b69_dead;
    int b69_dead2;
#endif

    dst = buf;
#if MWCC_OLD
    for (b69_dead2 = i = 0; *prefix && i < 200; i++) {
#else
    for (i = 0; *prefix && i < 200; i++) {
#endif
        *(dst++) = *(prefix++);
    }
    *(dst++) = '$';

    CParser_PrintUniqueID(dst);

    while (*dst) {
        dst++;
        i++;
    }

    COS_FileGetFSSpecInfo(&cparamblkptr->sourcefile, NULL, NULL, filename);
    src = (char*)&filename[1];
    len = filename[0];
#if MWCC_OLD
    for (b69_dead = j = 0; j < len && i < 255; j++, b69_dead = i++) {
#else
    for (j = 0; j < len && i < 255; j++, i++) {
#endif
        c = *(src++);
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')) {
            c = '_';
        }
        *(dst++) = c;
    }

    dst[0] = 0;
    return GetHashNameNodeExport(buf);
}
#endif

static HashNameNode* CParser_GetUnnamedNameSpaceName(void) {
#if MWCC_OLD
    int b69_dead;
#endif
    unsigned char filename[256];
    char buf[256];
    char* src;
    char* dst;
    char c;
    int i;
    int len;

    if (!uniquenamespacename) {
        strcpy(buf, "@unnamed@");
        dst = buf + strlen(buf);

#if MWCCPSP
        COS_FileGetPascalName(&cparamblkptr->sourcefile, filename);
#else
        COS_FileGetFSSpecInfo(&cparamblkptr->sourcefile, NULL, NULL, filename);
#endif
        src = (char*)&filename[1];
        len = filename[0];
#if MWCC_OLD
        for (b69_dead = i = 0; i < len && dst < &buf[254]; i++) {
#else
        for (i = 0; i < len && dst < &buf[254]; i++) {
#endif
            c = *(src++);
            if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')) {
                c = '_';
            }
            *(dst++) = c;
        }

        dst[0] = '@';
        dst[1] = 0;
        uniquenamespacename = GetHashNameNodeExport(buf);
    }

    return uniquenamespacename;
}

Boolean IsTempName(HashNameNode* name) {
    return name == NULL || (name->name[0] == '@') || (name->name[0] == '$');
}

static void CParser_SetCFMFlags(Object* object, DeclInfo* declinfo) {
    if (declinfo && declinfo->exportflags) {
        object->flags |= declinfo->exportflags;
    }

#if MWCC_PS2_SHARED
    // b210 (0x44C9B0): an alias is classified by the object it names
    {
        Object* target = object;
        while (target->datatype == DALIAS) {
            target = target->u.alias.object;
        }
        if (target->datatype == DDATA) {
            if (copts.cfm_export) {
                object->flags |= OBJECT_EXPORT;
            }
            if (copts.cfm_internal) {
                object->flags |= OBJECT_INTERNAL;
            }
            return;
        }
    }
#else
    if (object->datatype == DDATA) {
        if (copts.cfm_export) {
            object->flags |= OBJECT_EXPORT;
        }
        if (copts.cfm_internal) {
            object->flags |= OBJECT_INTERNAL;
        }
        return;
    }
#endif
    if (copts.cfm_internal) {
        object->flags |= OBJECT_INTERNAL;
        return;
    }
    if (copts.cfm_import) {
        object->flags |= OBJECT_IMPORT;
    }
    if (copts.cfm_export) {
        object->flags |= OBJECT_EXPORT;
    }
    if (copts.cfm_lib_export) {
        object->flags |= OBJECT_IMPORT | OBJECT_EXPORT;
    }
}

void CParser_UpdateObject(Object* object, DeclInfo* declinfo) {
#if MWCC_OLD
    if (declinfo && ((volatile DeclInfo*)declinfo)->section) {
#else
    if (declinfo && declinfo->section) {
#endif
        object->section = ((volatile DeclInfo*)declinfo)->section;
    }
#if MWCCPS2
    // b210 (0x44C920): a global's register-variable record (Object +0x3C,
    // from DeclInfo +0x7C; class at +0x2E, register at +0x32). A record is
    // allocated when there is none, then replaced by the declaration's.
    if (declinfo && object->datatype == DDATA) {
#if MWCCPSP_NATIVE
        char** rvp = (char**)&object->u.data.info;
#define PS2_DECLINFO_7C(d) ((d)->ps2_unk7C)
#else
        char** rvp = (char**)((char*)object + 0x3C);
#define PS2_DECLINFO_7C(d) (*(char**)((char*)(d) + 0x7C))
#endif
        if (!*rvp) {
            *rvp = galloc(sizeof(VarInfo));
            memclrw(*rvp, sizeof(VarInfo));
            *rvp = PS2_DECLINFO_7C(declinfo);
        } else if (!*(SInt16*)PS2_VARINFO_AT(*rvp, 0x32) && *PS2_VARINFO_AT(*rvp, 0x2E) != 5) {
            *rvp = PS2_DECLINFO_7C(declinfo);
        }
    }
#elif MWCC_ARM
    // b137: register info, as the GameCube compilers; the interrupt flags after the CFM flags
    if (declinfo && object->datatype == DDATA && !object->u.data.reginfo.reg) {
        object->u.data.reginfo = declinfo->reginfo;
    }
    CParser_SetCFMFlags(object, declinfo);
#if ARM_SINCE(136) // b131 has no interrupt flags
    if (declinfo && (object->datatype == DFUNC || object->datatype == DVFUNC)) {
        object->u.func.interruptflags = declinfo->interruptflags;
    }
#endif
#elif !MWCCPSP // 3.0.1 has no register or interrupt info here
#if !MWCC_OLD
if (declinfo && object->datatype == DDATA && !object->u.data.reginfo.reg) {
    object->u.data.reginfo = declinfo->reginfo;
}
if (declinfo &&
    (object->datatype == DFUNC || object->datatype == DVFUNC) &&
    !object->u.func.interruptflags) {
    object->u.func.interruptflags = declinfo->interruptflags;
}
#endif
#endif

#if !MWCC_ARM
    CParser_SetCFMFlags(object, declinfo);
#endif
    CodeGen_UpdateObject(object);
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 12 // b137 asserts
#endif
Object* CParser_NewObject(DeclInfo* declinfo) {
    Object* object = galloc(sizeof(Object));
    memclrw(object, sizeof(Object));
    CParser_SetCFMFlags(object, declinfo);
    object->otype = OT_OBJECT;
    object->access = ACCESSPUBLIC;
    object->section = SECT_DEFAULT;
    return object;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCCPSP
extern Boolean func_004AF320(void); // inside a template definition

// 0x44C5F0: template definitions keep their locals in the global heap; each
// local gets a unique id
Object* CParser_NewLocalDataObject(DeclInfo* declinfo, Boolean add_to_locals) {
    Object* object;

    if (func_004AF320()) {
        object = galloc(sizeof(Object));
    } else {
        object = lalloc(sizeof(Object));
    }
    memclrw(object, sizeof(Object));
    object->otype = OT_OBJECT;
    object->access = ACCESSPUBLIC;
    object->datatype = DLOCAL;
    object->u.var.uid = CParser_GetUniqueID();

    if (declinfo) {
        object->type = declinfo->thetype;
        object->name = declinfo->name;
        object->qual = declinfo->qual;
        object->sclass = declinfo->storageclass;
    }

    if (add_to_locals) {
        CFunc_AppendLocal(object);
    }

    return object;
}
#else
Object* CParser_NewLocalDataObject(DeclInfo* declinfo, Boolean add_to_locals) {
    Object* object = lalloc(sizeof(Object));
    memclrw(object, sizeof(Object));
    object->otype = OT_OBJECT;
    object->access = ACCESSPUBLIC;
    object->datatype = DLOCAL;

#if MWCC_OLD_LATE
    // a number of the "@N" names that follow)
    object->u.var.uid = CParser_GetUniqueID();

#endif
    if (declinfo) {
        object->type = declinfo->thetype;
        object->name = declinfo->name;
        object->qual = declinfo->qual;
        object->sclass = declinfo->storageclass;
    }

    if (add_to_locals) {
#if MWCC_OLD_LATE
        CFunc_AppendLocal(object);
#else
        ObjectList* list = lalloc(sizeof(ObjectList));
        list->object = object;
        list->next = locals;
        locals = list;
#endif
    }

    return object;
}
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 12 // b137 asserts
#endif
Object* CParser_NewGlobalDataObject(DeclInfo* declinfo) {
    Object* object = galloc(sizeof(Object));
    memclrw(object, sizeof(Object));
    object->otype = OT_OBJECT;
    object->access = ACCESSPUBLIC;
    object->section = SECT_DEFAULT;
    object->datatype = DDATA;
    object->nspace = cscope_current;

    if (declinfo) {
        object->type = declinfo->thetype;
        object->name = declinfo->name;
        object->qual = declinfo->qual;
        object->sclass = declinfo->storageclass;
        if (copts.cplusplus && !declinfo->is_extern_c) {
            object->qual |= Q_MANGLE_NAME;
        }
    }

    CParser_UpdateObject(object, declinfo);
    return object;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 12 // b137 asserts
#endif
Object* CParser_NewCompilerDefDataObject(void) {
    Object* object = galloc(sizeof(Object));
    memclrw(object, sizeof(Object));
    object->otype = OT_OBJECT;
    object->access = ACCESSPUBLIC;
    object->section = SECT_DEFAULT;
    object->datatype = DDATA;
    object->nspace = cscope_root;

    return object;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

Object* CParser_NewFunctionObject(DeclInfo* declinfo) {
    Object* object = galloc(sizeof(Object));
    memclrw(object, sizeof(Object));
    object->otype = OT_OBJECT;
    object->access = ACCESSPUBLIC;
    object->section = SECT_DEFAULT;
    object->datatype = DFUNC;
    object->nspace = cscope_current;

    if (declinfo) {
        object->type = declinfo->thetype;
        object->name = declinfo->name;
        object->qual = declinfo->qual;
        object->sclass = declinfo->storageclass;
        if (copts.cplusplus && !declinfo->is_extern_c) {
            object->qual |= Q_MANGLE_NAME;
        }
    }

    CParser_UpdateObject(object, declinfo);
    return object;
}

Object* CParser_NewCompilerDefFunctionObject(void) {
    Object* object = galloc(sizeof(Object));
    memclrw(object, sizeof(Object));
    object->otype = OT_OBJECT;
    object->access = ACCESSPUBLIC;
    object->section = SECT_DEFAULT;
    object->datatype = DFUNC;
    object->nspace = cscope_root;
    return object;
}

Object* CParser_NewAliasObject(Object* object, SInt32 offset) {
    Object* alias = galloc(sizeof(Object));
    *alias = *object;
    alias->datatype = DALIAS;
    alias->u.alias.object = object;
#if MWCC_PS2_SHARED
    alias->u.alias.offset = offset;
    alias->nspace = cscope_current;
#else
    alias->u.alias.member = NULL;
    alias->u.alias.offset = offset;
#endif
    CScope_AddObject(cscope_current, alias->name, OBJ_BASE(alias));
    return alias;
}

FuncArg* CParser_NewFuncArg(void) {
    FuncArg* arg = galloc(sizeof(FuncArg));
    memclrw(arg, sizeof(FuncArg));
    return arg;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (97)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -114 // b95 asserts
Type* atomtype(void) {
    switch (tksize) {
        default:
#if MWCCPSP
            CError_FATAL(1375);
#else
            CError_FATAL(1145);
#endif
        case ATOM_VOID:
            return &stvoid;
        case ATOM_CHAR:
            return TYPE(&stchar);
        case ATOM_WCHAR:
            return TYPE(&stwchar);
        case ATOM_UCHAR:
            return TYPE(&stunsignedchar);
        case ATOM_SHORT:
            return TYPE(&stsignedshort);
        case ATOM_USHORT:
            return TYPE(&stunsignedshort);
        case ATOM_INT:
            return TYPE(&stsignedint);
        case ATOM_UINT:
            return TYPE(&stunsignedint);
        case ATOM_LONG:
            return TYPE(&stsignedlong);
        case ATOM_ULONG:
            return TYPE(&stunsignedlong);
        case ATOM_LONGLONG:
            return TYPE(&stsignedlonglong);
        case ATOM_ULONGLONG:
            return TYPE(&stunsignedlonglong);
#if MWCC_OLD
        case ATOM_INT128:
            return TYPE(&stint128);
#endif
#if MWCCPSP
        case ATOM_INT128:
            return TYPE(&stint128);
#endif
        case ATOM_FLOAT:
            return TYPE(&stfloat);
        case ATOM_SHORTDOUBLE:
            return TYPE(&stshortdouble);
        case ATOM_DOUBLE:
            return TYPE(&stdouble);
        case ATOM_LONGDOUBLE:
            return TYPE(&stlongdouble);
    }
}
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (97)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 116 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 1788 // b137 asserts
#endif
Object* CParser_FindDeallocationObject(
    Type* type, FuncArg* args, Boolean isArray, Boolean isGlobal, Boolean* includeSize
) {
    NameSpaceObjectList* list;
    NameSpaceObjectList* scan;
    NameSpaceObjectList mylist;
    NameResult pr;
    Boolean first_time;
    Boolean retry_flag;
    Object* obj;
    Type* sizet;

    list = NULL;
    *includeSize = FALSE;
    if (IS_TYPE_CLASS(type) && !isGlobal) {
        HashNameNode* name;
        name = (isArray && copts.array_new_delete) ? dela_fobj->name : delp_fobj->name;
        if (CScope_FindClassMemberObject(TYPE_CLASS(type), &pr, name)) {
            if ((obj = OBJECT(pr.object))) {
                mylist.next = NULL;
                mylist.object = pr.object;
                list = &mylist;
            } else {
                CError_ASSERT(1202, pr.objects);
                list = pr.objects;
            }
        } else if (TYPE_CLASS(type)->flags & CLASS_HANDLEOBJECT) {
            CError_ASSERT(1210, !args && !isArray);
            return delh_func;
        }
    }

    first_time = TRUE;
    retry_flag = isArray;
    while (1) {
        if (!args) {
            for (scan = list; scan; scan = scan->next) {
                obj = OBJECT(scan->object);
                if (obj->otype == OT_OBJECT &&
                    IS_TYPE_FUNC(obj->type) &&
                    TYPE_FUNC(obj->type)->args &&
                    !TYPE_FUNC(obj->type)->args->next &&
                    is_typesame(TYPE_FUNC(obj->type)->args->type, TYPE(&void_ptr))) {
                    return obj;
                }
            }

            CError_ASSERT(1231, first_time);

            sizet = CABI_GetSizeTType();
            for (scan = list; scan; scan = scan->next) {
                obj = OBJECT(scan->object);
                if (obj->otype == OT_OBJECT &&
                    IS_TYPE_FUNC(obj->type) &&
                    TYPE_FUNC(obj->type)->args &&
                    TYPE_FUNC(obj->type)->args->next &&
                    !TYPE_FUNC(obj->type)->args->next->next &&
                    is_typesame(TYPE_FUNC(obj->type)->args->type, TYPE(&void_ptr)) &&
                    TYPE_FUNC(obj->type)->args->next->type == sizet) {
                    *includeSize = TRUE;
                    return obj;
                }
            }
        } else {
            for (scan = list; scan; scan = scan->next) {
                obj = OBJECT(scan->object);
                if (obj->otype == OT_OBJECT &&
                    IS_TYPE_FUNC(obj->type) &&
                    TYPE_FUNC(obj->type)->args &&
                    TYPE_FUNC(obj->type)->args->next &&
                    is_arglistsame(TYPE_FUNC(obj->type)->args->next, args)) {
                    *includeSize = TRUE;
                    return obj;
                }
            }

            if (!first_time) {
                return NULL;
            }
        }

        if (list) {
            CError_Warning(ERR_NO_MATCHING_DEALLOCATION_FUNCTION, type, 0);
        }

        list = (retry_flag && copts.array_new_delete) ? &dela_fobj->first : &delp_fobj->first;
        first_time = FALSE;
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCCPS2
Boolean oldstylecompatible(const FuncArg* arg) {
    if (arg != &oldstyle && !copts.ignore_oldstyle) {
        while (arg) {
            if (arg == &elipsis) {
                return FALSE;
            }
            switch (arg->type->type) {
                case TYPEINT:
                    if (TYPE_INTEGRAL(arg->type)->integral < IT_INT) {
                        return FALSE;
                    }
                    break;
                case TYPEFLOAT:
                    if (TYPE_INTEGRAL(arg->type)->integral < IT_DOUBLE) {
                        return FALSE;
                    }
                    break;
                default:
                    break;
            }
            arg = arg->next;
        }
    }

    return TRUE;
}
#else
// b52 (0x42FED0) tests for oldstyle first too: its is_arglistequal/is_arglistsame pass it oldstyle
#if MWCCPSP || MWCC_OLD_LATE
Boolean oldstylecompatible(const FuncArg* arg) { // 3.0.1: also used by CDecl.c
    if (arg != &oldstyle && !copts.ignore_oldstyle) {
        while (arg) {
            if (arg == &elipsis) {
                return FALSE;
            }
            switch (arg->type->type) {
                case TYPEINT:
                    if (TYPE_INTEGRAL(arg->type)->integral < IT_INT) {
                        return FALSE;
                    }
                    break;
                case TYPEFLOAT:
                    if (TYPE_INTEGRAL(arg->type)->integral < IT_DOUBLE) {
                        return FALSE;
                    }
                    break;
                default:
                    break;
            }
            arg = arg->next;
        }
    }
    return TRUE;
}
#else
static Boolean oldstylecompatible(const FuncArg* arg) {
    if (copts.ignore_oldstyle) {
        return TRUE;
    }

    while (arg) {
        if (arg == &elipsis) {
            return FALSE;
        }
        switch (arg->type->type) {
            case TYPEINT:
                if (TYPE_INTEGRAL(arg->type)->integral < IT_INT) {
                    return FALSE;
                }
                break;
            case TYPEFLOAT:
                if (TYPE_INTEGRAL(arg->type)->integral < IT_DOUBLE) {
                    return FALSE;
                }
                break;
            default:
                break;
        }
        arg = arg->next;
    }

    return TRUE;
}
#endif
#endif

static Boolean is_arglistequal(FuncArg* a, FuncArg* b) {
#if MWCCPSP || MWCC_OLD_LATE
    if (a == &oldstyle) {
        return oldstylecompatible(b);
    }
    if (b == &oldstyle) {
        return oldstylecompatible(a);
    }
#else
    if (a == &oldstyle) {
        if (b == &oldstyle) {
            return TRUE;
        } else {
            return oldstylecompatible(b);
        }
    } else {
        if (b == &oldstyle) {
            return oldstylecompatible(a);
        }
    }
#endif

    while (1) {
        if (a == &elipsis || b == &elipsis) {
            return TRUE;
        }

#if MWCCPSP || MWCC_OLD_LATE
        if (a == NULL) {
            return b == NULL;
        }
#else
        if (!a) {
            if (!b) {
                return TRUE;
            }
            return FALSE;
        }
#endif
        if (!b) {
            return FALSE;
        }

        if (copts.mpwc_relax && !copts.cplusplus) {
            if (!is_typeequal(a->type, b->type)) {
                return FALSE;
            }
        } else {
            if (!is_typesame(a->type, b->type)) {
                return FALSE;
            }
        }

        if (a->type->type == TYPEPOINTER && a->qual != b->qual) {
            return FALSE;
        }

        a = a->next;
        b = b->next;
    }
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (100)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -114 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 1560 // b137 asserts
#endif
short is_memberpointerequal(Type* a, Type* b) {
    FuncArg* arg_a;
    FuncArg* arg_b;

    if (a->type != b->type) {
        return FALSE;
    }
    if (!IS_TYPE_FUNC(a)) {
        return is_typeequal(a, b);
    }

    if (!is_typesame(TYPE_FUNC(a)->functype, TYPE_FUNC(b)->functype)) {
        return FALSE;
    }

    if ((TYPE_FUNC(a)->flags & FUNC_CALL_CONV_MASK) !=
        (TYPE_FUNC(b)->flags & FUNC_CALL_CONV_MASK)) {
        return FALSE;
    }

#if MWCCPSP
    CError_ASSERT(1578, arg_a = TYPE_FUNC(a)->args);
    CError_ASSERT(1579, arg_b = TYPE_FUNC(b)->args);
#else
    CError_ASSERT(1345, arg_a = TYPE_FUNC(a)->args);
    CError_ASSERT(1346, arg_b = TYPE_FUNC(b)->args);
#endif

    if (TYPE_FUNC(a)->flags & FUNC_PTM) {
#if MWCCPSP
        CError_ASSERT(1584, arg_a = arg_a->next);
#else
        CError_ASSERT(1351, arg_a = arg_a->next);
#endif
    }

    if (TYPE_FUNC(b)->flags & FUNC_PTM) {
#if MWCCPSP
        CError_ASSERT(1588, arg_b = arg_b->next);
#else
        CError_ASSERT(1355, arg_b = arg_b->next);
#endif
    }

    if (arg_a->qual != arg_b->qual) {
        return FALSE;
    }

    arg_a = arg_a->next;
    arg_b = arg_b->next;
    return is_arglistsame(arg_a, arg_b);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (101)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -114 // b95 asserts
short is_typeequal(const Type* a, const Type* b) {
restart:
    if (a->type != b->type) {
        return FALSE;
    }
    switch (a->type) {
        case TYPEVOID:
            return TRUE;
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEENUM:
        case TYPECLASS:
            return a == b;
        case TYPESTRUCT:
            return a == b;
        case TYPEPOINTER:
            if (TYPE_POINTER(a)->target == &stvoid || TYPE_POINTER(b)->target == &stvoid) {
                return TRUE;
            }
            a = TYPE_POINTER(a)->target;
            b = TYPE_POINTER(b)->target;
            if (copts.mpwc_relax && !copts.cplusplus) {
                return TRUE;
            }
            goto restart;
        case TYPEMEMBERPOINTER:
            if (TYPE_MEMBER_POINTER(a)->ty2 != TYPE_MEMBER_POINTER(b)->ty2) {
                return FALSE;
            }
            return is_memberpointerequal(TYPE_MEMBER_POINTER(a)->ty1, TYPE_MEMBER_POINTER(b)->ty1);
        case TYPEARRAY:
            if (a->size != 0 && b->size != 0 && a->size != b->size) {
                return FALSE;
            }
            a = TYPE_POINTER(a)->target;
            b = TYPE_POINTER(b)->target;
            goto restart;
        case TYPEFUNC:
            if (copts.cplusplus || !copts.cpp_extensions) {
                if (copts.mpwc_relax && !copts.cplusplus) {
                    if (!is_typeequal(TYPE_FUNC(a)->functype, TYPE_FUNC(b)->functype)) {
                        return FALSE;
                    }
                } else {
                    if (!is_typesame(TYPE_FUNC(a)->functype, TYPE_FUNC(b)->functype)) {
                        return FALSE;
                    }
                }
                if ((TYPE_FUNC(a)->flags & FUNC_CALL_CONV_MASK) !=
                    (TYPE_FUNC(b)->flags & FUNC_CALL_CONV_MASK)) {
                    return FALSE;
                }
            }
            return is_arglistequal(TYPE_FUNC(a)->args, TYPE_FUNC(b)->args);
        case TYPETEMPLATE:
            return CTemplTool_TemplDepTypeCompare(TYPE_TEMPLATE(a), TYPE_TEMPLATE(b));
        default:
#if MWCCPSP
            CError_FATAL(1675);
#else
            CError_FATAL(1441);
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

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (102)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -114 // b95 asserts
short iscpp_typeequal(const Type* a, const Type* b) {
restart:
    if (a->type != b->type) {
        return 0;
    }
    switch (a->type) {
        case TYPEVOID:
            return 1;
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEENUM:
        case TYPECLASS:
            return a == b;
        case TYPESTRUCT:
            return a == b;
        case TYPEPOINTER:
            if (TYPE_POINTER(b)->target == &stvoid) {
                if (TYPE_POINTER(a)->target == &stvoid) {
                    return 1;
                } else {
                    return -1;
                }
            }
            if (TYPE_POINTER(a)->target == &stvoid) {
                illegalimplicitconversion = TRUE;
                return 0;
            }
            a = TYPE_POINTER(a)->target;
            b = TYPE_POINTER(b)->target;
            goto restart;
        case TYPEMEMBERPOINTER:
            if (TYPE_MEMBER_POINTER(a)->ty2 != TYPE_MEMBER_POINTER(b)->ty2) {
                return 0;
            }
            return is_memberpointerequal(TYPE_MEMBER_POINTER(a)->ty1, TYPE_MEMBER_POINTER(b)->ty1);
        case TYPEARRAY:
            if (a->size != 0 && b->size != 0 && a->size != b->size) {
                return 0;
            }
            a = TYPE_POINTER(a)->target;
            b = TYPE_POINTER(b)->target;
            goto restart;
        case TYPEFUNC:
            if (!is_typesame(TYPE_FUNC(a)->functype, TYPE_FUNC(b)->functype)) {
                return 0;
            }
            if ((TYPE_FUNC(a)->flags & FUNC_CALL_CONV_MASK) !=
                (TYPE_FUNC(b)->flags & FUNC_CALL_CONV_MASK)) {
                return 0;
            }
            return is_arglistequal(TYPE_FUNC(a)->args, TYPE_FUNC(b)->args);
        case TYPETEMPLATE:
            return CTemplTool_TemplDepTypeCompare(TYPE_TEMPLATE(a), TYPE_TEMPLATE(b));
        default:
#if MWCCPSP
            CError_FATAL(1735);
#else
            CError_FATAL(1500);
#endif
            return 0;
    }
}
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

short CParser_CompareArgLists(FuncArg* a, FuncArg* b) {
#if MWCC_OLD
    FuncArg* b69_dead;
#endif
    Boolean old_argmatch_used;

    old_argmatch_used = FALSE;
    if (a == &oldstyle) {
        if (b == &oldstyle) {
            return 1;
        } else {
            return 2;
        }
    }
    if (b == &oldstyle) {
        return 2;
    }

    while (1) {
        if (a == &elipsis) {
            if (b != &elipsis) {
                return 0;
            }
            break;
        }
        if (b == &elipsis) {
            return 0;
        }

        if (a == NULL) {
            if (b) {
                return 0;
            }
            break;
        }
        if (b == NULL) {
            return 0;
        }

        if (a->type->type == TYPEPOINTER) {
            if (IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(a->type))) {
                if (IS_TYPE_REFERENCE(b->type)) {
                    if (!is_typesame(
                            TYPE_POINTER(a->type)->target, TYPE_POINTER(b->type)->target
                        )) {
                        return 0;
                    }
                    if ((a->qual & (Q_CONST | Q_VOLATILE)) != (b->qual & (Q_CONST | Q_VOLATILE))) {
                        return 0;
                    }
                } else {
#if OLD_IS(OLD_233)
                    if (!COPTS_T.old_argmatch) {
#else
                    if (!copts.old_argmatch) {
#endif
                        return 0;
                    }
                    if (!is_typesame(TYPE_POINTER(a->type)->target, b->type)) {
                        return 0;
                    }
                    if (b->type->type == TYPEPOINTER &&
                        (a->qual & (Q_CONST | Q_VOLATILE)) != (b->qual & (Q_CONST | Q_VOLATILE))) {
                        return 0;
                    }
                    old_argmatch_used = TRUE;
                }
            } else {
                if (b->type->type == TYPEPOINTER) {
                    if (IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(b->type))) {
#if OLD_IS(OLD_233)
                        if (!COPTS_T.old_argmatch) {
#else
                        if (!copts.old_argmatch) {
#endif
                            return 0;
                        }
                        if (!is_typesame(a->type, TYPE_POINTER(b->type)->target)) {
                            return 0;
                        }
                        if (a->type->type == TYPEPOINTER &&
                            (a->qual & (Q_CONST | Q_VOLATILE)) !=
                                (b->qual & (Q_CONST | Q_VOLATILE))) {
                            return 0;
                        }
                        old_argmatch_used = TRUE;
                    } else {
                        if (!is_typesame(
                                TYPE_POINTER(a->type)->target, TYPE_POINTER(b->type)->target
                            )) {
                            return 0;
                        }
                        if ((a->qual & (Q_CONST | Q_VOLATILE)) !=
                            (b->qual & (Q_CONST | Q_VOLATILE))) {
                            return 0;
                        }
                    }
                } else {
                    return 0;
                }
            }
        } else {
            if (b->type->type == TYPEPOINTER) {
                if (IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(b->type))) {
#if OLD_IS(OLD_233)
                    if (!COPTS_T.old_argmatch) {
#else
                    if (!copts.old_argmatch) {
#endif
                        return 0;
                    }
                    if (!is_typesame(a->type, TYPE_POINTER(b->type)->target)) {
                        return 0;
                    }
                    old_argmatch_used = TRUE;
                } else {
                    return 0;
                }
            } else {
                if (!is_typesame(a->type, b->type)) {
                    return 0;
                }
            }
        }

        a = a->next;
#if MWCC_OLD
        b69_dead = b = b->next;
#else
        b = b->next;
#endif
    }

    if (old_argmatch_used) {
        return 2;
    }
    return 1;
}

Boolean is_arglistsame(const FuncArg* a, const FuncArg* b) {
#if MWCC_OLD
    const FuncArg* b69_dead;
#endif
#if MWCCPSP || MWCC_OLD_LATE
    if (a == &oldstyle) {
        return oldstylecompatible(b);
    }
    if (b == &oldstyle) {
        return oldstylecompatible(a);
    }
#else
    if (a == &oldstyle) {
        if (b == &oldstyle) {
            return TRUE;
        } else {
            return oldstylecompatible(b);
        }
    } else {
        if (b == &oldstyle) {
            return oldstylecompatible(a);
        }
    }
#endif

    while (1) {
        if (!a || !b || a == &elipsis || b == &elipsis) {
            return a == b;
        }

        if (a->type->type == TYPEPOINTER) {
            if (b->type->type != TYPEPOINTER ||
                (a->qual & (Q_CONST | Q_VOLATILE)) != (b->qual & (Q_CONST | Q_VOLATILE)) ||
                !is_typesame(TYPE_POINTER(a->type)->target, TYPE_POINTER(b->type)->target) ||
                IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(a->type)) !=
                    IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(b->type))) {
                return FALSE;
            }
        } else {
            if (!is_typesame(a->type, b->type)) {
                return FALSE;
            }
        }

        a = a->next;
#if MWCC_OLD
        b69_dead = b = b->next;
#else
        b = b->next;
#endif
    }
}

#undef CError_B95_SHIFT
#define CError_B95_SHIFT -114 // b95 asserts
short is_typesame(const Type* a, const Type* b) {
restart:
    if (a->type != b->type) {
#if MWCCPSP
        if (IS_TYPE_TEMPLATE(a) && IS_TYPE_CLASS(b) && (TYPE_CLASS(b)->flags & CLASS_IS_TEMPL)) {
            return CTemplTool_IsSameTemplateType(TYPE(CTemplTool_GetTemplClass(TYPE_CLASS(b))), a);
        }
        if (IS_TYPE_TEMPLATE(b) && IS_TYPE_CLASS(a) && (TYPE_CLASS(a)->flags & CLASS_IS_TEMPL)) {
            return CTemplTool_IsSameTemplateType(TYPE(CTemplTool_GetTemplClass(TYPE_CLASS(a))), b);
        }
#else
        if (IS_TYPE_TEMPLATE(a) && IS_TYPE_CLASS(b) && (TYPE_CLASS(b)->flags & CLASS_IS_TEMPL)) {
            return CTemplTool_IsSameTemplateType(b, a);
        }
        if (IS_TYPE_TEMPLATE(b) && IS_TYPE_CLASS(a) && (TYPE_CLASS(a)->flags & CLASS_IS_TEMPL)) {
            return CTemplTool_IsSameTemplateType(a, b);
        }
#endif
        return FALSE;
    }

    switch (a->type) {
        case TYPEVOID:
            return TRUE;
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEENUM:
        case TYPECLASS:
            return a == b;
        case TYPETEMPLATE:
            return CTemplTool_TemplDepTypeCompare(TYPE_TEMPLATE(a), TYPE_TEMPLATE(b));
        case TYPESTRUCT:
            return a == b;
        case TYPEPOINTER:
            if ((TYPE_POINTER(a)->qual & (Q_RESTRICT | Q_REFERENCE | Q_CONST | Q_VOLATILE)) !=
                (TYPE_POINTER(b)->qual & (Q_RESTRICT | Q_REFERENCE | Q_CONST | Q_VOLATILE))) {
                return FALSE;
            }
            a = TYPE_POINTER(a)->target;
            b = TYPE_POINTER(b)->target;
            goto restart;
        case TYPEMEMBERPOINTER:
            if (!is_typesame(TYPE_MEMBER_POINTER(a)->ty2, TYPE_MEMBER_POINTER(b)->ty2)) {
                return FALSE;
            }
            if ((TYPE_MEMBER_POINTER(a)->qual &
                 (Q_RESTRICT | Q_REFERENCE | Q_CONST | Q_VOLATILE)) !=
                (TYPE_MEMBER_POINTER(b)->qual &
                 (Q_RESTRICT | Q_REFERENCE | Q_CONST | Q_VOLATILE))) {
                return FALSE;
            }
            return is_memberpointerequal(TYPE_MEMBER_POINTER(a)->ty1, TYPE_MEMBER_POINTER(b)->ty1);
        case TYPEARRAY:
            if (a->size != b->size) {
                return FALSE;
            }
            a = TYPE_POINTER(a)->target;
            b = TYPE_POINTER(b)->target;
            goto restart;
        case TYPEFUNC:
            if (!is_typesame(TYPE_FUNC(a)->functype, TYPE_FUNC(b)->functype)) {
                return FALSE;
            }
            if (TYPE_FUNC(a)->qual != TYPE_FUNC(b)->qual) {
                return FALSE;
            }
            if ((TYPE_FUNC(a)->flags & FUNC_CALL_CONV_MASK) !=
                (TYPE_FUNC(b)->flags & FUNC_CALL_CONV_MASK)) {
                return FALSE;
            }
            return is_arglistsame(TYPE_FUNC(a)->args, TYPE_FUNC(b)->args);
        default:
#if MWCCPSP
            CError_FATAL(1940);
#else
            CError_FATAL(1709);
#endif
            return FALSE;
    }
}
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0

Type* CParser_GetBoolType(void) {
    if (copts.cplusplus && copts.booltruefalse) {
        return TYPE(&stbool);
    } else {
        return TYPE(&stsignedint);
    }
}

Type* CParser_GetWCharType(void) {
    if (copts.cplusplus && copts.wchar_type) {
        return TYPE(&stwchar);
#if (MWCCPSP || MWCC_OLD_LATE) && !MWCC_ARM // b137 (0x445FC0): unsigned short, as below
    } else {
        return copts.ushort_wchar_t ? TYPE(&stunsignedshort) : TYPE(&stsignedint);
    }
#else
    } else {
        return TYPE(&stunsignedshort);
    }
#endif
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (100)
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -114 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 1590 // b137 asserts
#endif
short CParser_GetOperator(ENodeType t) {
    switch (t) {
        default:
#if MWCCPSP
            CError_FATAL(1981);
#else
            CError_FATAL(1748);
#endif
        case EMONMIN:
            return '-';
        case EBINNOT:
            return '~';
        case ELOGNOT:
            return '!';
        case EADD:
            return '+';
        case ESUB:
            return '-';
        case EMUL:
            return '*';
        case EDIV:
            return '/';
        case EMODULO:
            return '%';
        case EAND:
            return '&';
        case EXOR:
            return '^';
        case EOR:
            return '|';
        case ESHL:
            return TK_SHL;
        case ESHR:
            return TK_SHR;
#if MWCC_PS2_SHARED
        case EMIN:
            return TK_LESS_QUESTION;
        case EMAX:
            return TK_GREATER_QUESTION;
#endif
        case ELESS:
            return '<';
        case EGREATER:
            return '>';
        case ELESSEQU:
            return TK_LESS_EQUAL;
        case EGREATEREQU:
            return TK_GREATER_EQUAL;
        case EEQU:
            return TK_LOGICAL_EQ;
        case ENOTEQU:
            return TK_LOGICAL_NE;
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

Boolean CParser_IsMoreCVQualified(UInt32 a, UInt32 b) {
    if ((a & Q_CONST) && !(b & Q_CONST)) {
#if MWCCPSP
        return ((a & Q_VOLATILE) != 0 || (b & Q_VOLATILE) == 0);
#else
        return ((a & Q_VOLATILE) || (b & Q_VOLATILE) == 0);
#endif
    } else if ((a & Q_VOLATILE) && !(b & Q_VOLATILE)) {
        return ((a & Q_CONST) || (b & Q_CONST) == 0);
    }
    return FALSE;
}

Boolean CParser_IsSameOrMoreCVQualified(UInt32 a, UInt32 b) {
    if ((a & (Q_CONST | Q_VOLATILE)) == (b & (Q_CONST | Q_VOLATILE))) {
        return TRUE;
    }

    if ((a & Q_CONST) && !(b & Q_CONST)) {
#if MWCCPSP
        return ((a & Q_VOLATILE) != 0 || (b & Q_VOLATILE) == 0);
#else
        return ((a & Q_VOLATILE) || (b & Q_VOLATILE) == 0);
#endif
    } else if ((a & Q_VOLATILE) && !(b & Q_VOLATILE)) {
        return ((a & Q_CONST) || (b & Q_CONST) == 0);
    }
    return FALSE;
}

Boolean is_unsigned(Type* type) {
    if (IS_TYPE_ENUM(type)) {
        type = TYPE_ENUM(type)->enumtype;
    }

    return CMach_IsUnsignedType(type);
}

StructMember* ismember(TypeStruct* tstruct, HashNameNode* name) {
    StructMember* member;

    for (member = tstruct->members; member; member = member->next) {
        if (member->name == name) {
            return member;
        }
    }

    return NULL;
}

void appendmember(TypeStruct* tstruct, StructMember* member) {
    StructMember* last;

#if MWCCPSP
    if (!(last = tstruct->members)) {
#else
    if (!tstruct->members) {
#endif
        tstruct->members = member;
        return;
    }

#if MWCCPSP
    while (last->next) {
        last = last->next;
    }
#else
    for (last = tstruct->members; last->next; last = last->next) {}
#endif
#if MWCCPSP
    if (IS_TYPE_ARRAY(last->type) && !last->type->size) {
        CError_Error(ERR_EMPTY_ARRAY_NOT_LAST);
    }
#endif
    last->next = member;
}

static void CParser_InsertTryBlock(ParserTryBlock* block) {
    block->cscope_current = cscope_current;
    block->cscope_currentclass = cscope_currentclass;
    block->cscope_currentfunc = cscope_currentfunc;
    block->ctempl_curinstance = ctempl_curinstance;
    block->cerror_locktoken = cerror_locktoken;
    block->cscope_is_member_func = cscope_is_member_func;
    block->next = trychain;
    trychain = block;
}

static void CParser_RemoveTryBlock(ParserTryBlock* block) {
    cscope_current = block->cscope_current;
    cscope_currentclass = block->cscope_currentclass;
    cscope_currentfunc = block->cscope_currentfunc;
    ctempl_curinstance = block->ctempl_curinstance;
    cerror_locktoken = block->cerror_locktoken;
    cscope_is_member_func = block->cscope_is_member_func;
    trychain = block->next;
}

static Boolean TryIsDeclaration(
    Boolean scanDeclarator, Boolean requireName, Boolean isNewExpression, short token
) {
    Boolean result;
    struct ParserTryBlock tryblock;
    DeclInfo declinfo;

    switch (tk) {
        case TK_IDENTIFIER:
        case TK_COLON_COLON:
            break;
        case TK_VOID:
        case TK_CHAR:
        case TK_SHORT:
        case TK_INT:
        case TK_LONG:
        case TK_FLOAT:
        case TK_DOUBLE:
        case TK_SIGNED:
        case TK_UNSIGNED:
        case TK_CUSTOM_TYPE_113:
        case TK_CUSTOM_TYPE_114:
        case TK_UU_VEC2X32FLOAT_UU:
        case TK_CUSTOM_TYPE_116:
        case TK_CUSTOM_TYPE_117:
        case TK_CUSTOM_TYPE_118:
        case TK_CUSTOM_TYPE_119:
        case TK_CUSTOM_TYPE_11A:
        case TK_BOOL:
        case TK_WCHAR_T:
            if (lookahead() != '(') {
                return TRUE;
            }
            break;
        default:
            return TRUE;
    }

    result = FALSE;
    CParser_InsertTryBlock(&tryblock);
    if (setjmp(tryblock.jmpbuf) == 0) {
        memclrw(&declinfo, sizeof(DeclInfo));
        CParser_GetDeclSpecs(&declinfo, FALSE);
        if (!(IS_TYPE_TEMPLATE(declinfo.thetype) &&
              TYPE_TEMPLATE(declinfo.thetype)->dtype == TEMPLDEP_QUALNAME &&
              !declinfo.hasTypename &&
              !declinfo.isType)) {
            if (scanDeclarator) {
                declinfo.isNewExpression = isNewExpression;
                scandeclarator(&declinfo);
                if (!(requireName && declinfo.name)) {
                    if (!token) {
                        if (tk == ';' ||
                            tk == ',' ||
                            tk == '=' ||
                            tk == '(' ||
                            tk == ')' ||
                            tk == '>') {
                            result = TRUE;
                        }
                    } else {
                        result = (tk == token);
                    }
                }
            } else {
                result = TRUE;
            }
        }
    }

    CParser_RemoveTryBlock(&tryblock);
    return result;
}

Boolean isdeclaration(UInt8 scanDeclarator, UInt8 requireName, UInt8 isNewExpression, short token) {
    SInt32 state;

    if (!((int)tk >= TK_AUTO && (int)tk <= TK_BYREF) &&
        (int)tk != TK_COLON_COLON &&
        !(tk == TK_IDENTIFIER && CScope_PossibleTypeName(tkidentifier))) {
#if MWCCPSP || MWCC_OLD_LATE // no AltiVec `vector` in 3.0.1
        return FALSE;
#else
        if (!(tk == TK_IDENTIFIER &&
#if MWCC_OLD
              COPTS_X.altivec_model &&
#else
              copts.altivec_model &&
#endif
              !strcmp(tkidentifier->name, "vector"))) {
            return FALSE;
        }
#endif
    } else {
        if (!copts.cplusplus) {
            return TRUE;
        }
    }

    CPrep_TokenStreamGetState(&state);
    if (TryIsDeclaration(scanDeclarator, requireName, isNewExpression, token)) {
        CPrep_TokenStreamSetCurState(&state);
        return TRUE;
    } else {
        CPrep_TokenStreamSetCurState(&state);
        return FALSE;
    }
}

Boolean islookaheaddeclaration(void) {
    SInt32 state;

    CPrep_TokenStreamGetState(&state);
    tk = lex();
    if (!((int)tk >= TK_AUTO && (int)tk <= TK_BYREF) &&
        (int)tk != TK_COLON_COLON &&
        !(tk == TK_IDENTIFIER && CScope_PossibleTypeName(tkidentifier))) {
#if MWCCPSP || MWCC_OLD_LATE // no AltiVec `vector` in 3.0.1
        CPrep_TokenStreamSetCurState(&state);
        return FALSE;
#else
        if (!(tk == TK_IDENTIFIER &&
#if MWCC_OLD
              COPTS_X.altivec_model &&
#else
              copts.altivec_model &&
#endif
              !strcmp(tkidentifier->name, "vector"))) {
            CPrep_TokenStreamSetCurState(&state);
            return FALSE;
        }
#endif
    } else {
        if (!copts.cplusplus) {
            CPrep_TokenStreamSetCurState(&state);
            return TRUE;
        }
    }

    if (TryIsDeclaration(TRUE, TRUE, FALSE, ')')) {
        CPrep_TokenStreamSetCurState(&state);
        return TRUE;
    } else {
        CPrep_TokenStreamSetCurState(&state);
        return FALSE;
    }
}

Type* CParser_ParseTypeID(UInt32* qual, Boolean* isTemplateName) {
    struct ParserTryBlock tryblock;
    SInt32 state;
    DeclInfo di;

    memclrw(&di, sizeof(DeclInfo));
    CPrep_TokenStreamGetState(&state);
    CParser_InsertTryBlock(&tryblock);

    if (setjmp(tryblock.jmpbuf) == 0) {
#if !OLD_IS(OLD_233)
        if (copts.cplusplus) {
            di.isTypeID = TRUE;
        }
#endif

        if (isTemplateName) {
#if !OLD_IS(OLD_233)
            di.allowTemplateName = TRUE;
#endif
            *isTemplateName = FALSE;
        }

        CParser_GetDeclSpecs(&di, FALSE);
#if OLD_IS(OLD_233)
        if (DI_ISTEMPLATENAME(&di) &&
#else
        if (di.isTemplateName &&
#endif
            IS_TYPE_CLASS(di.thetype) &&
            (TYPE_CLASS(di.thetype)->flags & CLASS_IS_TEMPL)) {
            CParser_RemoveTryBlock(&tryblock);
            *qual = di.qual;
            *isTemplateName = TRUE;
            return di.thetype;
        }

        if (isTemplateName &&
            IS_TYPE_TEMPLATE(di.thetype) &&
            TYPE_TEMPLATE(di.thetype)->dtype == TEMPLDEP_ARGUMENT &&
            TYPE_TEMPLATE(di.thetype)->u.pid.type == TPT_TEMPLATE) {
            CParser_RemoveTryBlock(&tryblock);
            *qual = di.qual;
            *isTemplateName = TRUE;
            return di.thetype;
        }

        scandeclarator(&di);
        if (!di.name) {
            CParser_RemoveTryBlock(&tryblock);
            *qual = di.qual;
            return di.thetype;
        }
    }

    CPrep_TokenStreamSetCurState(&state);
    CParser_RemoveTryBlock(&tryblock);
    return NULL;
}

Boolean CParser_TryFuncDecl(void) {
    Boolean result;
    SInt32 state;
    DeclInfo di;
    struct ParserTryBlock tryblock;

    result = FALSE;
    CPrep_TokenStreamGetState(&state);
    CParser_InsertTryBlock(&tryblock);

    if (setjmp(tryblock.jmpbuf) == 0) {
        memclrw(&di, sizeof(DeclInfo));
        di.thetype = &stvoid;
        scandeclarator(&di);

        if (IS_TYPE_FUNC(di.thetype)) {
            result = TRUE;
        }
    }

    CParser_RemoveTryBlock(&tryblock);
    CPrep_TokenStreamSetCurState(&state);
    return result;
}

Boolean CParser_TryParamList(Boolean stopAtComma) {
    struct ParserTryBlock tryblock;
    SInt32 state;
    Boolean result;

    result = FALSE;
    CPrep_TokenStreamGetState(&state);

    switch ((tk = lex())) {
        case ')':
        case TK_ELLIPSIS:
            result = TRUE;
            break;
        default:
            CParser_InsertTryBlock(&tryblock);
            if (setjmp(tryblock.jmpbuf) == 0) {
                if (CFunc_ParseFakeArgList(stopAtComma) || tk == ')') {
                    result = TRUE;
                }
            }
            CParser_RemoveTryBlock(&tryblock);
            break;
    }

    CPrep_TokenStreamSetCurState(&state);
    return result;
}

Type* CParser_RemoveTopMostQualifiers(Type* type, UInt32* qual) {
    switch (type->type) {
#if MWCC_OLD
#if MWCC_OLD_LATE
        case TYPEARRAY:
            TYPE_POINTER(type)->target =
                CParser_RemoveTopMostQualifiers(TYPE_POINTER(type)->target, qual);
            return type;
        case TYPEPOINTER:
            if (TYPE_POINTER(type)->qual & Q_CONST) {
                TypePointer* newtype = galloc(sizeof(TypePointer));
                *newtype = *TYPE_POINTER(type);
                newtype->qual = 0;
                return TYPE(newtype);
            }
            return type;
        case TYPEMEMBERPOINTER:
            if (TYPE_MEMBER_POINTER(type)->qual & Q_CONST) {
                TypeMemberPointer* newtype = galloc(sizeof(TypeMemberPointer));
                *newtype = *TYPE_MEMBER_POINTER(type);
                newtype->qual = 0;
                return TYPE(newtype);
            }
            return type;
        default:
            *qual = 0;
            return type;
    }
}

UInt32 CParser_GetTypeQualifiers(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return qual;
}

UInt32 CParser_GetCVTypeQualifiers(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return qual & (Q_CONST | Q_VOLATILE);
}

static Boolean CParser_ClassHasMutableMember(TypeClass* tclass) {
    ClassList* base;
    ObjMemberVar* ivar;
    Type* type;
    UInt32 qual;

    for (base = tclass->bases; base; base = base->next) {
        if (CParser_ClassHasMutableMember(base->base)) {
            return TRUE;
        }
    }

    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        type = ivar->type;
        qual = ivar->qual;
        while (type->type == TYPEARRAY) {
            type = TYPE_POINTER(type)->target;
        }
        switch (type->type) {
            case TYPEPOINTER:
                qual = TYPE_POINTER(type)->qual;
                break;
            case TYPEMEMBERPOINTER:
                qual = TYPE_MEMBER_POINTER(type)->qual;
                break;
            default:
                break;
        }
        if (qual & Q_MUTABLE) {
            return TRUE;
        }
        if (type->type == TYPECLASS && CParser_ClassHasMutableMember(TYPE_CLASS(type))) {
            return TRUE;
        }
    }

    return FALSE;
}

Boolean CParser_IsReadOnly(Type* type, UInt32 qual) {
    int result;
    while (type->type == TYPEARRAY) {
        type = TYPE_POINTER(type)->target;
    }
    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }
    if (!(qual & Q_CONST)) {
        return FALSE;
    }
    result = TRUE;
    if (type->type == TYPECLASS && (!CParser_ClassHasMutableMember(TYPE_CLASS(type))) == FALSE) {
        result = FALSE;
    }
    return result;
}
#else
        case TYPEARRAY:
            TYPE_POINTER(type)->target =
                CParser_RemoveTopMostQualifiers(TYPE_POINTER(type)->target, qual);
            return type;
        case TYPEPOINTER:
            if (TYPE_POINTER(type)->qual & Q_CONST) {
                TypePointer* newtype = galloc(sizeof(TypePointer));
                *newtype = *TYPE_POINTER(type);
                newtype->qual = 0;
                return TYPE(newtype);
            }
            return type;
        case TYPEMEMBERPOINTER:
            if (TYPE_MEMBER_POINTER(type)->qual & Q_CONST) {
                TypeMemberPointer* newtype = galloc(sizeof(TypeMemberPointer));
                *newtype = *TYPE_MEMBER_POINTER(type);
                newtype->qual = 0;
                return TYPE(newtype);
            }
            return type;
        default:
            *qual = 0;
            return type;
    }
}

UInt32 CParser_GetTypeQualifiers(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return qual;
}

UInt32 CParser_GetCVTypeQualifiers(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return qual & (Q_CONST | Q_VOLATILE);
}

#if VERSION >= VERSION_GC_2_5 || 0 // b52's 3.0 optimizer calls CParser_IsReadOnly
static Boolean CParser_ClassHasMutableMember(TypeClass* tclass) {
    ClassList* base;
    ObjMemberVar* ivar;
    Type* type;
    UInt32 qual;

    for (base = tclass->bases; base; base = base->next) {
        if (CParser_ClassHasMutableMember(base->base)) {
            return TRUE;
        }
    }

    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        type = ivar->type;
        qual = ivar->qual;
        while (type->type == TYPEARRAY) {
            type = TYPE_POINTER(type)->target;
        }
        switch (type->type) {
            case TYPEPOINTER:
                qual = TYPE_POINTER(type)->qual;
                break;
            case TYPEMEMBERPOINTER:
                qual = TYPE_MEMBER_POINTER(type)->qual;
                break;
            default:
                break;
        }
        if (qual & Q_MUTABLE) {
            return TRUE;
        }
        if (type->type == TYPECLASS && CParser_ClassHasMutableMember(TYPE_CLASS(type))) {
            return TRUE;
        }
    }

    return FALSE;
}

Boolean CParser_IsReadOnly(Type* type, UInt32 qual) {
    int result;
    while (type->type == TYPEARRAY) {
        type = TYPE_POINTER(type)->target;
    }
    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }
    if (!(qual & Q_CONST)) {
        return FALSE;
    }
    result = TRUE;
    if (type->type == TYPECLASS && (!CParser_ClassHasMutableMember(TYPE_CLASS(type))) == FALSE) {
        result = FALSE;
    }
    return result;
}
#endif
#endif
#else
        case TYPEARRAY:
            TYPE_POINTER(type)->target =
                CParser_RemoveTopMostQualifiers(TYPE_POINTER(type)->target, qual);
            return type;
        case TYPEPOINTER:
            if (TYPE_POINTER(type)->qual & Q_CONST) {
                TypePointer* newtype = galloc(sizeof(TypePointer));
                *newtype = *TYPE_POINTER(type);
                newtype->qual = 0;
                return TYPE(newtype);
            }
            return type;
        case TYPEMEMBERPOINTER:
            if (TYPE_MEMBER_POINTER(type)->qual & Q_CONST) {
                TypeMemberPointer* newtype = galloc(sizeof(TypeMemberPointer));
                *newtype = *TYPE_MEMBER_POINTER(type);
                newtype->qual = 0;
                return TYPE(newtype);
            }
            return type;
        default:
            *qual = 0;
            return type;
    }
}

UInt32 CParser_GetTypeQualifiers(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return qual;
}

UInt32 CParser_GetCVTypeQualifiers(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return qual & (Q_CONST | Q_VOLATILE);
}

#if VERSION >= VERSION_GC_2_5
static Boolean CParser_ClassHasMutableMember(TypeClass* tclass) {
    ClassList* base;
    ObjMemberVar* ivar;
    Type* type;
    UInt32 qual;

    for (base = tclass->bases; base; base = base->next) {
        if (CParser_ClassHasMutableMember(base->base)) {
            return TRUE;
        }
    }

    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        type = ivar->type;
        qual = ivar->qual;
        while (type->type == TYPEARRAY) {
            type = TYPE_POINTER(type)->target;
        }
        switch (type->type) {
            case TYPEPOINTER:
                qual = TYPE_POINTER(type)->qual;
                break;
            case TYPEMEMBERPOINTER:
                qual = TYPE_MEMBER_POINTER(type)->qual;
                break;
            default:
                break;
        }
        if (qual & Q_MUTABLE) {
            return TRUE;
        }
        if (type->type == TYPECLASS && CParser_ClassHasMutableMember(TYPE_CLASS(type))) {
            return TRUE;
        }
    }

    return FALSE;
}

Boolean CParser_IsReadOnly(Type* type, UInt32 qual) {
#if !MWCCPS2
    int result;
#endif
    while (type->type == TYPEARRAY) {
        type = TYPE_POINTER(type)->target;
    }
    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }
    if (!(qual & Q_CONST)) {
        return FALSE;
    }
#if MWCC_PS2_SHARED
    return type->type != TYPECLASS || !CParser_ClassHasMutableMember(TYPE_CLASS(type));
#else
    result = TRUE;
    if (type->type == TYPECLASS && (!CParser_ClassHasMutableMember(TYPE_CLASS(type))) == FALSE) {
        result = FALSE;
    }
    return result;
#endif
}
#endif
#endif

#if MWCC_ARM
// 0x446BC0: a type's qualifiers (arrays: their elements'; a pointer's or a member pointer's own)
static UInt32 CParser_TypeQualifiers(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }
    switch (type->type) {
        case TYPEMEMBERPOINTER:
            return TYPE_MEMBER_POINTER(type)->qual;
        case TYPEPOINTER:
            return TYPE_POINTER(type)->qual;
    }
    return qual;
}

// 0x446C20: a class with a mutable member, its own or a base's or a member class's
static Boolean CParser_HasMutableMember(TypeClass* tclass) {
    ClassList* base;
    ObjMemberVar* ivar;
    Type* type;

    for (base = tclass->bases; base; base = base->next) {
        if (CParser_HasMutableMember(base->base)) {
            return TRUE;
        }
    }
    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        type = ivar->type;
        while (IS_TYPE_ARRAY(type)) {
            type = TYPE_POINTER(type)->target;
        }
        if (CParser_TypeQualifiers(type, ivar->qual) & Q_MUTABLE) {
            return TRUE;
        }
        if (IS_TYPE_CLASS(type) && CParser_HasMutableMember(TYPE_CLASS(type))) {
            return TRUE;
        }
    }
    return FALSE;
}

// 0x446CB0: an object of this type cannot change (const, and no mutable member)
Boolean CParser_IsConstObjectType(Type* type, UInt32 qual) {
    Boolean result;

    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }
    if (!(CParser_TypeQualifiers(type, qual) & Q_CONST)) {
        return FALSE;
    }
    result = !IS_TYPE_CLASS(type);
    if (!result) {
        result = !CParser_HasMutableMember(TYPE_CLASS(type));
    }
    return result;
}
#endif

Boolean CParser_IsConst(Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return (qual & Q_CONST) != 0;
}

Boolean CParser_IsVolatile(const Type* type, UInt32 qual) {
    while (IS_TYPE_ARRAY(type)) {
        type = TYPE_POINTER(type)->target;
    }

    switch (type->type) {
        case TYPEPOINTER:
            qual = TYPE_POINTER(type)->qual;
            break;
        case TYPEMEMBERPOINTER:
            qual = TYPE_MEMBER_POINTER(type)->qual;
            break;
        default:
            break;
    }

    return (qual & Q_VOLATILE) != 0;
}

Boolean is_const_object(Object* obj) {
    return CParser_IsConst(obj->type, obj->qual);
}

Boolean is_volatile_object(Object* obj) {
    return CParser_IsVolatile(obj->type, obj->qual);
}

Boolean CParserIsConstExpr(ENode* expr) {
#if MWCC_ARM
    return CParser_IsConst(expr->rtype, ENODE_QUALS(expr));
#else
    return CParser_IsConst(expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
}

Boolean CParserIsVolatileExpr(ENode* expr) {
#if MWCC_ARM
    return CParser_IsVolatile(expr->rtype, ENODE_QUALS(expr));
#else
    return CParser_IsVolatile(expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
}

Boolean CParser_HasInternalLinkage(const Object* obj) {
    NameSpace* nspace;

    for (nspace = obj->nspace; nspace; nspace = nspace->parent) {
        if (nspace->is_unnamed) {
            return TRUE;
        }
    }

    if (obj->datatype == DLOCAL) {
        return TRUE;
    }
    if (obj->qual & (Q_IMPLICIT_WEAK | Q_WEAK)) {
        return FALSE;
    }
    if (obj->sclass == TK_STATIC) {
        return TRUE;
    }

    if (obj->qual & Q_INLINE) {
        ((Object*)obj)->qual |= Q_IMPLICIT_WEAK;
    }
    return FALSE;
}

Boolean CParser_HasInternalLinkage2(const Object* obj) {
    if (obj->datatype == DLOCAL) {
        return TRUE;
    }
    if (obj->qual & (Q_IMPLICIT_WEAK | Q_WEAK)) {
        return FALSE;
    }
    if (obj->sclass == TK_STATIC) {
        return TRUE;
    }

    if (obj->qual & Q_INLINE) {
        ((Object*)obj)->qual |= Q_IMPLICIT_WEAK;
    }
    return FALSE;
}

Boolean CParser_IsVirtualFunction(const Object* obj, TypeClass** tclass, SInt32* index) {
    if (obj->datatype == DVFUNC) {
        *tclass = TYPE_METHOD(obj->type)->theclass;
        *index = TYPE_METHOD(obj->type)->vtbl_index;
        return TRUE;
    }

    return FALSE;
}
#if MWCCPSP

#endif
#if MWCCPSP || MWCC_OLD_LATE
// 3.0.1 (0x44A4A0, name not known): through aliases, a data object?
Boolean CParser_IsDataObject(Object* obj) {
    while (obj->datatype == DALIAS) {
        obj = obj->u.alias.object;
    }
    return obj->datatype == DDATA;
}
#endif

Boolean is_pascal_object(Object* obj) {
    return IS_TYPE_FUNC(obj->type) && (TYPE_FUNC(obj->type)->flags & FUNC_PASCAL);
}

Boolean is_cfm_type(Type* type) {
    return FALSE;
}

Boolean CParser_IsVTableObject(Object* obj) {
    return obj->datatype == DDATA &&
        obj->nspace &&
        obj->nspace->theclass &&
        obj->nspace->theclass->vtable &&
        obj->nspace->theclass->vtable->object == obj;
}

static Type* getthetype(short token, short size, short signedness) {
    switch (token) {
        case 0:
        case TK_INT:
            if (signedness == 1) {
                switch (size) {
                    case 1:
                        return TYPE(&stunsignedshort);
                    case 2:
                        return TYPE(&stunsignedlong);
                    case 3:
                        return TYPE(&stunsignedlonglong);
                    default:
                        return TYPE(&stunsignedint);
                }
            } else {
                switch (size) {
                    case 1:
                        return TYPE(&stsignedshort);
                    case 2:
                        return TYPE(&stsignedlong);
                    case 3:
                        return TYPE(&stsignedlonglong);
                    default:
                        return TYPE(&stsignedint);
                }
            }
        case TK_BOOL:
            return TYPE(&stbool);
        case TK_WCHAR_T:
            return TYPE(&stwchar);
        case TK_CHAR:
            switch (signedness) {
                case 1:
                    return TYPE(&stunsignedchar);
                default:
                    return TYPE(&stchar);
                case -1:
                    return TYPE(&stsignedchar);
            }
        case TK_DOUBLE:
            switch (size) {
                case 1:
                    return TYPE(&stshortdouble);
                case 2:
                    return TYPE(&stlongdouble);
                default:
                    return TYPE(&stdouble);
            }
        case TK_FLOAT:
            return TYPE(&stfloat);
        case TK_VOID:
            return TYPE(&stvoid);
        case TK_CUSTOM_TYPE_113:
        case TK_CUSTOM_TYPE_114:
        case TK_UU_VEC2X32FLOAT_UU:
        case TK_CUSTOM_TYPE_116:
        case TK_CUSTOM_TYPE_117:
        case TK_CUSTOM_TYPE_118:
        case TK_CUSTOM_TYPE_119:
        case TK_CUSTOM_TYPE_11A:
            return CMach_GetCustomType(token, size, signedness);
        default:
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return TYPE(&stvoid);
    }
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 6 // b137 asserts
#endif
void TypedefDeclInfo(DeclInfo* declinfo, Type* type, UInt32 qual) {
#if MWCC_OLD
    Type* b69_dead;
#endif
    if (type->type == TYPEPOINTER) {
        if (IS_TYPEPOINTER_REFERENCE(TYPE_POINTER(type))) {
            declinfo->thetype = type;
            declinfo->qual &= ~(Q_RESTRICT | Q_REFERENCE | Q_VOLATILE | Q_CONST);
            declinfo->qual |= qual;
            return;
        }

        declinfo->thetype = galloc(sizeof(TypePointer));
        *TYPE_POINTER(declinfo->thetype) = *TYPE_POINTER(type);
        TYPE_POINTER(declinfo->thetype)->qual |=
            declinfo->qual & (Q_RESTRICT | Q_REFERENCE | Q_VOLATILE | Q_CONST);
        declinfo->qual &= ~(Q_RESTRICT | Q_REFERENCE | Q_VOLATILE | Q_CONST);
        declinfo->qual |= qual & (Q_ALIGNED_MASK | Q_REFERENCE | Q_PASCAL | Q_VOLATILE | Q_CONST);
    } else if (type->type == TYPEMEMBERPOINTER) {
#if MWCC_OLD
        b69_dead = type;
#endif
        declinfo->thetype = galloc(sizeof(TypeMemberPointer));
        *TYPE_MEMBER_POINTER(declinfo->thetype) = *TYPE_MEMBER_POINTER(type);
        TYPE_MEMBER_POINTER(declinfo->thetype)->qual |=
            declinfo->qual & (Q_RESTRICT | Q_REFERENCE | Q_VOLATILE | Q_CONST);
        declinfo->qual &= ~(Q_RESTRICT | Q_REFERENCE | Q_VOLATILE | Q_CONST);
        declinfo->qual |= qual & (Q_ALIGNED_MASK | Q_REFERENCE | Q_PASCAL | Q_VOLATILE | Q_CONST);
    } else {
#if MWCCPS2
        // b210 (0x44A460): a qualified function typedef is diagnosed; an
        // incomplete array is copied whole (with its element count)
        if (IS_TYPE_FUNC(type)) {
            if (declinfo->qual & Q_CONST) {
                CError_QualifierCheck(Q_CONST);
            }
            if (declinfo->qual & Q_VOLATILE) {
                CError_QualifierCheck(Q_VOLATILE);
            }
        }
#endif
        declinfo->thetype = type;
        declinfo->qual |= qual & (Q_ALIGNED_MASK | Q_REFERENCE | Q_PASCAL | Q_VOLATILE | Q_CONST);
        if (IS_TYPE_ARRAY(declinfo->thetype) && !declinfo->thetype->size) {
#if MWCCPS2
            declinfo->thetype = galloc(sizeof(TypeArray301));
            *(TypeArray301*)declinfo->thetype = *(TypeArray301*)type;
#else
            declinfo->thetype = galloc(sizeof(TypePointer));
            *TYPE_POINTER(declinfo->thetype) = *TYPE_POINTER(type);
#endif
        }
    }
    declinfo->isType = TRUE;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

static void CParser_ParseAttributeFunctionSummary(DeclInfo* declinfo) {
    Boolean entryAllowed;

    if ((tk = lex()) != '(') {
        CError_Error(ERR_LPAREN_EXPECTED);
        return;
    }

    entryAllowed = TRUE;
    tk = lookahead();
    while (tk == TK_IDENTIFIER) {
        if (entryAllowed && !strcmp(tkidentifier->name, "entry_points_to")) {
            PointerAnalysis_ParseEntryPointsToSpecifier(declinfo);
        } else if (!strcmp(tkidentifier->name, "exit_points_to")) {
            PointerAnalysis_ParseExitPointsToSpecifier(declinfo);
            entryAllowed = FALSE;
        } else if (!strcmp(tkidentifier->name, "function_modifies")) {
            PointerAnalysis_ParseFunctionModifiesSpecifier(declinfo);
            entryAllowed = FALSE;
        } else {
            lex();
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }

        tk = lookahead();
        if (tk == ',') {
            lex();
            tk = lookahead();
        }
    }

    lex();
    if (tk != ')') {
        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
        return;
    }
}

#if VERSION < VERSION_GC_2_5
#undef CError_LINE_SHIFT
#define CError_LINE_SHIFT -48
#endif
#if MWCC_OLD
extern SInt32 func_00464210(char* name); // b69 0x489510: section number by name (ObjGen.c)

// b69 0x430AC0: aligned, nothrow, section (the MIPS section table, stored in
// declinfo->section), mode(TI) (the 16-byte integer, with copts 0x37), noreturn
// (accepted, ignored), function_summary; no register variable after the list
#if defined(__MWERKS__)
#pragma dont_inline on // b69 calls the header inlines out of line here
#endif

#if MWCC_OLD_LATE
static void CParser_ApplyQual52(Type* t, UInt32* qual, UInt32 bits, UInt32 mask) {
    while (IS_TYPE_ARRAY(t)) {
        t = TYPE_POINTER(t)->target;
    }
    if (t->type == TYPEPOINTER) {
        TYPE_POINTER(t)->qual = (TYPE_POINTER(t)->qual & ~mask) | bits;
    } else if (t->type == TYPEMEMBERPOINTER) {
        TYPE_MEMBER_POINTER(t)->qual = (TYPE_MEMBER_POINTER(t)->qual & ~mask) | bits;
    } else {
        *qual = (*qual & ~mask) | bits;
    }
}

#endif
#endif
#if PS2_BEFORE(120)
// b119 (0x4497E0): no target hook (func_004642D0) and no packed. aligned,
// nothrow, section, mode (the quadword modes and DI/V2SI, only with
// copts.mips_option41), noreturn/unused (accepted, no effect) and
// function_summary are parsed here; anything else is skipped with its
// parenthesized arguments
extern SInt32 func_00464210(char* name);
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -9 // b119 asserts

void CParser_ParseAttribute(Type* type, DeclInfo* declinfo) {
    CInt64 val64;
    SInt32 val;
    UInt32 alignqual;
    Type* t;
    int depth;
    char* name;
    SInt32 sect;

    do {
        if ((tk = lex()) != '(') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        if ((tk = lex()) != '(') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        do {
            if ((tk = lex()) != TK_IDENTIFIER) {
                switch (tk) {
                    case TK_CONST:
                        tkidentifier = GetHashNameNodeExport("const");
                        tk = TK_IDENTIFIER;
                        break;
                    default:
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        return;
                }
            }

            name = tkidentifier->name;
            if (!strcmp(name, "aligned") || !strcmp(name, "__aligned__")) {
                if ((tk = lex()) != '(') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }

                tk = lex();
                val64 = CExpr_IntegralConstExpr();
                switch ((val = CInt64_GetULong(&val64))) {
                    case 1:
                    case 2:
                    case 4:
                    case 8:
                    case 0x10:
                    case 0x20:
                    case 0x40:
                    case 0x80:
                    case 0x100:
                    case 0x200:
                    case 0x400:
                    case 0x800:
                    case 0x1000:
                    case 0x2000:
                        break;
                    default:
                        CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                        return;
                }

                if (type) {
                    if (IS_TYPE_STRUCT(type)) {
                        if (val > TYPE_STRUCT(type)->align) {
                            TYPE_STRUCT(type)->align = val;
                            type->size += CABI_StructSizeAlignValue(type, type->size);
                        }
                    } else if (IS_TYPE_CLASS(type)) {
                        if (val > TYPE_CLASS(type)->align) {
                            TYPE_CLASS(type)->align = val;
                            type->size += CABI_StructSizeAlignValue(type, type->size);
                        }
                    } else {
                        CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
                    }
                } else if (declinfo) {
                    switch (val) {
                        case 1:
                            alignqual = Q_ALIGNED_1;
                            break;
                        case 2:
                            alignqual = Q_ALIGNED_2;
                            break;
                        case 4:
                            alignqual = Q_ALIGNED_4;
                            break;
                        case 8:
                            alignqual = Q_ALIGNED_8;
                            break;
                        case 16:
                            alignqual = Q_ALIGNED_16;
                            break;
                        case 32:
                            alignqual = Q_ALIGNED_32;
                            break;
                        case 64:
                            alignqual = Q_ALIGNED_64;
                            break;
                        case 128:
                            alignqual = Q_ALIGNED_128;
                            break;
                        case 256:
                            alignqual = Q_ALIGNED_256;
                            break;
                        case 512:
                            alignqual = Q_ALIGNED_512;
                            break;
                        case 1024:
                            alignqual = Q_ALIGNED_1024;
                            break;
                        case 2048:
                            alignqual = Q_ALIGNED_2048;
                            break;
                        case 4096:
                            alignqual = Q_ALIGNED_4096;
                            break;
                        case 8192:
                            alignqual = Q_ALIGNED_8192;
                            break;
                        default:
                            CError_FATAL(3288);
                    }

                    t = declinfo->thetype;
                    while (IS_TYPE_ARRAY(t)) {
                        t = TPTR_TARGET(t);
                    }
                    switch (t->type) {
                        case TYPEPOINTER:
                            TPTR_QUAL(t) = (TPTR_QUAL(t) & ~Q_ALIGNED_MASK) | alignqual;
                            break;
                        case TYPEMEMBERPOINTER:
                            TYPE_MEMBER_POINTER(t)->qual =
                                (TYPE_MEMBER_POINTER(t)->qual & ~Q_ALIGNED_MASK) | alignqual;
                            break;
                        default:
                            declinfo->qual = (declinfo->qual & ~Q_ALIGNED_MASK) | alignqual;
                            break;
                    }
                } else {
                    CError_Error(0x103);
                }

                if (tk != ')') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
            } else if (!strcmp(name, "nothrow") || !strcmp(name, "__nothrow__")) {
                if (declinfo && declinfo->thetype && IS_TYPE_FUNC(declinfo->thetype)) {
                    TYPE_FUNC(declinfo->thetype)->flags |= FUNC_NOTHROW;
                } else {
                    CError_Error(0x103);
                }
            } else if (!strcmp(name, "section") || !strcmp(name, "__section__")) {
                if ((tk = lex()) != '(') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
                if ((tk = lex()) != TK_STRING) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
                if ((sect = func_00464210(tkstring))) {
                    declinfo->section = sect;
                } else {
                    CError_Error(0x4D);
                }
                if ((tk = lex()) != ')') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
            } else if (!strcmp(name, "mode") || !strcmp(name, "__mode__")) {
                if ((tk = lex()) != '(') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
                if ((tk = lex()) != TK_IDENTIFIER) {
                    CError_Error(8);
                    return;
                }
                if (copts.mips_option41 &&
                    (!strcmp(tkidentifier->name, "TI") ||
                     !strcmp(tkidentifier->name, "V4SF") ||
                     !strcmp(tkidentifier->name, "V2DI") ||
                     !strcmp(tkidentifier->name, "V4SI") ||
                     !strcmp(tkidentifier->name, "V8HI") ||
                     !strcmp(tkidentifier->name, "V16QI"))) {
                    declinfo->thetype = TYPE(&stint128);
                } else if (copts.mips_option41 &&
                           (!strcmp(tkidentifier->name, "DI") ||
                            !strcmp(tkidentifier->name, "V2SI"))) {
                    declinfo->thetype = TYPE(&stsignedlong);
                } else {
                    CError_Error(0x4D);
                }
                if ((tk = lex()) != ')') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
            } else if (!strcmp(name, "noreturn") ||
                       !strcmp(name, "__noreturn__") ||
                       !strcmp(name, "unused") ||
                       !strcmp(name, "__unused__")) {
                // accepted, ignored
            } else if (!strcmp("function_summary", name)) {
                CParser_ParseAttributeFunctionSummary(declinfo);
            } else {
                if (copts.warn_illpragma) {
                    CError_Warning(0x103);
                }
                if (lookahead() == '(') {
                    depth = 1;
                    tk = lex();
                    do {
                        switch ((tk = lex())) {
                            case '(':
                                depth++;
                                break;
                            case ')':
                                depth--;
                                break;
                            case -7:
                            case TK_EOF:
                                CError_Error(ERR_RPAREN_EXPECTED);
                                depth = 0;
                                break;
                        }
                    } while (depth);
                }
            }
        } while ((tk = lex()) == ',');

        if (tk != ')') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        if ((tk = lex()) != ')') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        tk = lex();
    } while ((int)tk == TK_UU_ATTRIBUTE_UU);
    if ((int)tk == TK_ASM && declinfo) {
        CMach_ParseGlobalRegisterVariable(declinfo);
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#endif
#if MWCC_ARM
extern int func_004642D0(HashNameNode* name, Type* type, DeclInfo* declinfo);

// 0x4472F0: the attribute's name is `name`, bare or as __name__
static Boolean CParser_IsAttributeName(const char* name) {
    const char* p = tkidentifier->name;
    Boolean underscores = FALSE;

    if (p[0] == '_') {
        if (p[1] != '_') {
            return FALSE;
        }
        p += 2;
        underscores = TRUE;
    }
    while (*name) {
        if (*name++ != *p++) {
            return FALSE;
        }
    }
    if (underscores) {
        if (p[0] != '_' || p[1] != '_') {
            return FALSE;
        }
        p += 2;
    }
    return *p == 0;
}

// 0x447270: `value` into the alignment bits `mask` of the innermost pointer the declarator
// makes, or of the declaration's qualifiers
static void CParser_SetAttributeQual(Type* type, UInt32* qual, UInt32 value, UInt32 mask) {
    if (type) {
        while (IS_TYPE_ARRAY(type)) {
            type = TPTR_TARGET(type);
        }
        if (IS_TYPE_POINTER_ONLY(type)) {
            TPTR_QUAL(type) = (TPTR_QUAL(type) & ~mask) | value;
            return;
        }
        if (IS_TYPE_MEMBERPOINTER(type)) {
            TYPE_MEMBER_POINTER(type)->qual = (TYPE_MEMBER_POINTER(type)->qual & ~mask) | value;
            return;
        }
    }
    *qual = (*qual & ~mask) | value;
}

// 0x49B610: an alignment as b137's qualifier field: 1 << (n - 1) bytes is n << 24
UInt32 CParser_AlignQual(SInt32 align) {
    switch (align) {
        case 1:
            return 0x1000000;
        case 2:
            return 0x2000000;
        case 4:
            return 0x3000000;
        case 8:
            return 0x4000000;
        case 0x10:
            return 0x5000000;
        case 0x20:
            return 0x6000000;
        case 0x40:
            return 0x7000000;
        case 0x80:
            return 0x8000000;
        case 0x100:
            return 0x9000000;
        case 0x200:
            return 0xA000000;
        case 0x400:
            return 0xB000000;
        case 0x800:
            return 0xC000000;
        case 0x1000:
            return 0xD000000;
        case 0x2000:
            return 0xE000000;
        default:
            CError_Error(0x1B4);
            return 0;
    }
}

// 0x447360: weak, force_export, override and final
static Boolean CParser_ParseDeclAttribute(DeclInfo* declinfo) {
    if (CParser_IsAttributeName("weak")) {
        declinfo->qual |= Q_WEAK;
        return TRUE;
    }
    if (CParser_IsAttributeName("force_export")) {
        declinfo->exportflags |= 8;
        return TRUE;
    }
    if (CParser_IsAttributeName("override")) {
        declinfo->unk7E[0] = 1;
        return TRUE;
    }
    if (CParser_IsAttributeName("final")) {
        declinfo->unk7E[1] = 1;
        return TRUE;
    }
    return FALSE;
}

#define DECL_FUNCTYPE(di) ((di) && (di)->thetype && IS_TYPE_FUNC((di)->thetype))

// 0x4474E0: __attribute__((...)) lists. The target's first (interrupt), then aligned/packed,
// the function attributes, weak and the like, dllimport/dllexport, mode and format (checked,
// no effect) and function_summary; anything else is skipped with its arguments
void CParser_ParseAttribute(Type* type, DeclInfo* declinfo) {
    CInt64 val64;
    SInt32 val;
    Boolean packed;
    int depth;
    char* name;

    do {
        if ((tk = lex()) != '(') {
            CError_Error(22);
            return;
        }
        if ((tk = lex()) != '(') {
            CError_Error(22);
            return;
        }
        do {
            if ((tk = lex()) != TK_IDENTIFIER) {
                if (tk != TK_CONST) {
                    CError_Error(22);
                    return;
                }
                tkidentifier = GetHashNameNode("const");
                tk = TK_IDENTIFIER;
            }
            if (func_004642D0(tkidentifier, type, declinfo)) {
                continue;
            }
            if (CParser_IsAttributeName("aligned") || CParser_IsAttributeName("packed")) {
                packed = tkidentifier->name[0] == 'p' || tkidentifier->name[2] == 'p';
                if (packed) {
                    val = 1;
                } else {
                    if ((tk = lex()) != '(') {
                        CError_Error(22);
                        return;
                    }
                    tk = lex();
                    val64 = CExpr_IntegralConstExpr();
                    switch ((val = CInt64_GetULong(&val64))) {
                        case 1:
                        case 2:
                        case 4:
                        case 8:
                        case 0x10:
                        case 0x20:
                        case 0x40:
                        case 0x80:
                        case 0x100:
                        case 0x200:
                        case 0x400:
                        case 0x800:
                        case 0x1000:
                        case 0x2000:
                            break;
                        default:
                            CError_Error(0x1B4);
                            val = 1;
                            break;
                    }
                }
                if (type) {
                    if (IS_TYPE_STRUCT(type)) {
                        if (val > TYPE_STRUCT(type)->align || packed) {
                            TYPE_STRUCT(type)->align = val;
                            type->size += CABI_StructSizeAlignValue(type, type->size);
                            if (packed) {
                                TYPE_STRUCT(type)->flags |= 4;
                            }
                        }
                    } else if (IS_TYPE_CLASS(type)) {
                        if (val > TYPE_CLASS(type)->align || packed) {
                            TYPE_CLASS(type)->align = val;
                            type->size += CABI_StructSizeAlignValue(type, type->size);
                            if (packed) {
                                TYPE_CLASS(type)->flags |= 0x400000;
                            }
                        }
                    } else {
                        CError_Error(0x32);
                    }
                } else if (declinfo) {
                    if (packed) {
                        CParser_SetAttributeQual(declinfo->thetype, &declinfo->qual, 0x10000000, 0);
                    } else {
                        CParser_SetAttributeQual(
                            declinfo->thetype, &declinfo->qual, CParser_AlignQual(val), 0xF000000
                        );
                    }
                } else {
                    CError_Error(0x103);
                }
                if (!packed && tk != ')') {
                    CError_Error(22);
                    return;
                }
            } else if (CParser_IsAttributeName("nothrow")) {
                if (DECL_FUNCTYPE(declinfo)) {
                    TYPE_FUNC(declinfo->thetype)->flags |= 0x400;
                } else {
                    CError_Error(0x103);
                }
            } else if (CParser_IsAttributeName("never_inline") ||
                       CParser_IsAttributeName("noinline")) {
                if (DECL_FUNCTYPE(declinfo)) {
                    TYPE_FUNC(declinfo->thetype)->flags |= 0x20000;
                } else {
                    CError_Error(0x103);
                }
            } else if (CParser_IsAttributeName("noinlining")) {
                if (DECL_FUNCTYPE(declinfo)) {
                    TYPE_FUNC(declinfo->thetype)->flags |= 0x80000;
                } else {
                    CError_Error(0x103);
                }
            } else if (CParser_IsAttributeName("always_inline")) {
                if (DECL_FUNCTYPE(declinfo)) {
                    declinfo->qual |= Q_INLINE;
                } else {
                    CError_Error(0x103);
                }
            } else if (CParser_IsAttributeName("noreturn")) {
                if (DECL_FUNCTYPE(declinfo)) {
                    TYPE_FUNC(declinfo->thetype)->unk1C |= 0x20;
                } else {
                    CError_Error(0x103);
                }
            } else if (CParser_IsAttributeName("pure") || CParser_IsAttributeName("const")) {
                if (DECL_FUNCTYPE(declinfo)) {
                    if (!CMach_GetFunctionResultClass(TYPE_FUNC(declinfo->thetype))) {
                        TYPE_FUNC(declinfo->thetype)->unk1C |=
                            CParser_IsAttributeName("pure") ? 1 : 3;
                    } else {
                        CError_Warning(0x18C);
                    }
                } else {
                    CError_Error(0x103);
                }
            } else if (CParser_IsAttributeName("unused") ||
                       CParser_IsAttributeName("deprecated") ||
                       CParser_IsAttributeName("unavailable")) {
                // accepted, no effect
            } else if (declinfo && CParser_ParseDeclAttribute(declinfo)) {
                // weak, force_export, override, final
            } else if (CParser_IsAttributeName("dllimport")) {
                if (declinfo) {
                    declinfo->exportflags |= EXPORT_FLAGS_IMPORT;
                } else {
                    CError_Error(0x103);
                }
            } else if (CParser_IsAttributeName("dllexport")) {
                if (declinfo) {
                    declinfo->exportflags |= EXPORT_FLAGS_EXPORT;
                } else {
                    CError_Error(0x103);
                }
            } else if (!strcmp((name = tkidentifier->name), "mode") || !strcmp(name, "__mode__")) {
                if ((tk = lex()) != '(') {
                    CError_Error(22);
                    return;
                }
                if ((tk = lex()) != TK_IDENTIFIER) {
                    CError_Error(8);
                    return;
                }
                if (copts.warn_possunwant) {
                    CError_Warning(0x103);
                }
                if ((tk = lex()) != ')') {
                    CError_Error(22);
                    return;
                }
            } else if (!strcmp(name, "format") || !strcmp(name, "__format__")) {
                if ((tk = lex()) != '(') {
                    CError_Error(22);
                    return;
                }
                do {
                    tk = lex();
                } while (tk != ')');
                if (copts.warn_possunwant) {
                    CError_Warning(0x103);
                }
            } else if (!strcmp("function_summary", name)) {
                CParser_ParseAttributeFunctionSummary(declinfo);
            } else {
                if (copts.warn_illpragma) {
                    CError_Warning(0x103);
                }
                if (lookahead() == '(') {
                    depth = 1;
                    tk = lex();
                    do {
                        switch ((tk = lex())) {
                            case '(':
                                depth++;
                                break;
                            case ')':
                                depth--;
                                break;
                            case -7:
                            case 0:
                                CError_Error(0x10);
                                depth = 0;
                                break;
                        }
                    } while (depth);
                }
            }
        } while ((tk = lex()) == ',');

        if (tk != ')') {
            CError_Error(22);
            return;
        }
        if ((tk = lex()) != ')') {
            CError_Error(22);
            return;
        }
        tk = lex();
    } while ((int)tk == TK_UU_ATTRIBUTE_UU);
}
#undef DECL_FUNCTYPE
#elif V301_SINCE(120)
// 3.0.1: the target's attributes first (func_004642D0), then aligned/packed,
// nothrow, noreturn and unused (accepted, no effect), function_summary;
// anything else is skipped with its parenthesized arguments. 0x103 is 3.0.1's
// "illegal or unsupported __attribute__".
extern int func_004642D0(HashNameNode* name, Type* type, DeclInfo* declinfo);

void CParser_ParseAttribute(Type* type, DeclInfo* declinfo) {
    CInt64 val64;
    SInt32 val;
    Boolean packed;
    UInt32 alignqual;
    Type* t;
    int depth;
    char* name;

    do {
        if ((tk = lex()) != '(') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        if ((tk = lex()) != '(') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        do {
            if ((tk = lex()) != TK_IDENTIFIER) {
                switch (tk) {
                    case TK_CONST:
                        tkidentifier = GetHashNameNodeExport("const");
                        tk = TK_IDENTIFIER;
                        break;
                    default:
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        return;
                }
            }

            if (func_004642D0(tkidentifier, type, declinfo)) {
                continue;
            }

            name = tkidentifier->name;
            if (!strcmp(name, "aligned") ||
                !strcmp(name, "__aligned__") ||
                !strcmp(name, "packed") ||
                !strcmp(name, "__packed__")) {
                packed = tkidentifier->name[0] == 'p' || tkidentifier->name[2] == 'p';
                if (packed) {
                    val = 1;
                } else {
                    if ((tk = lex()) != '(') {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        return;
                    }

                    tk = lex();
                    val64 = CExpr_IntegralConstExpr();
                    switch ((val = CInt64_GetULong(&val64))) {
                        case 1:
                        case 2:
                        case 4:
                        case 8:
                        case 0x10:
                        case 0x20:
                        case 0x40:
                        case 0x80:
                        case 0x100:
                        case 0x200:
                        case 0x400:
                        case 0x800:
                        case 0x1000:
                        case 0x2000:
                            break;
                        default:
                            CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                            return;
                    }
                }

                if (type) {
                    if (IS_TYPE_STRUCT(type)) {
                        if (val > TYPE_STRUCT(type)->align) {
                            TYPE_STRUCT(type)->align = val;
                            type->size += CABI_StructSizeAlignValue(type, type->size);
                        }
                    } else if (IS_TYPE_CLASS(type)) {
                        if (val > TYPE_CLASS(type)->align) {
                            TYPE_CLASS(type)->align = val;
                            type->size += CABI_StructSizeAlignValue(type, type->size);
                        }
                    } else {
                        CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
                    }
                } else if (declinfo) {
                    switch (val) {
                        case 1:
                            alignqual = Q_ALIGNED_1;
                            break;
                        case 2:
                            alignqual = Q_ALIGNED_2;
                            break;
                        case 4:
                            alignqual = Q_ALIGNED_4;
                            break;
                        case 8:
                            alignqual = Q_ALIGNED_8;
                            break;
                        case 16:
                            alignqual = Q_ALIGNED_16;
                            break;
                        case 32:
                            alignqual = Q_ALIGNED_32;
                            break;
                        case 64:
                            alignqual = Q_ALIGNED_64;
                            break;
                        case 128:
                            alignqual = Q_ALIGNED_128;
                            break;
                        case 256:
                            alignqual = Q_ALIGNED_256;
                            break;
                        case 512:
                            alignqual = Q_ALIGNED_512;
                            break;
                        case 1024:
                            alignqual = Q_ALIGNED_1024;
                            break;
                        case 2048:
                            alignqual = Q_ALIGNED_2048;
                            break;
                        case 4096:
                            alignqual = Q_ALIGNED_4096;
                            break;
                        case 8192:
                            alignqual = Q_ALIGNED_8192;
                            break;
                        default:
                            CError_FATAL(3288);
                    }

                    // the alignment goes on the innermost pointer the
                    // declarator makes, if any
                    t = declinfo->thetype;
                    while (IS_TYPE_ARRAY(t)) {
                        t = TPTR_TARGET(t);
                    }
                    switch (t->type) {
                        case TYPEPOINTER:
                            TPTR_QUAL(t) = (TPTR_QUAL(t) & ~Q_ALIGNED_MASK) | alignqual;
                            break;
                        case TYPEMEMBERPOINTER:
                            TYPE_MEMBER_POINTER(t)->qual =
                                (TYPE_MEMBER_POINTER(t)->qual & ~Q_ALIGNED_MASK) | alignqual;
                            break;
                        default:
                            declinfo->qual = (declinfo->qual & ~Q_ALIGNED_MASK) | alignqual;
                            break;
                    }
                } else {
                    CError_Error(0x103);
                }

                if (!packed && tk != ')') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
            } else if (!strcmp(name, "nothrow") || !strcmp(name, "__nothrow__")) {
                if (declinfo && declinfo->thetype && IS_TYPE_FUNC(declinfo->thetype)) {
                    TYPE_FUNC(declinfo->thetype)->flags |= FUNC_NOTHROW;
                } else {
                    CError_Error(0x103);
                }
            } else if (!strcmp(name, "noreturn") ||
                       !strcmp(name, "__noreturn__") ||
                       !strcmp(name, "unused") ||
                       !strcmp(name, "__unused__")) {
                // accepted, ignored
            } else if (!strcmp("function_summary", name)) {
                CParser_ParseAttributeFunctionSummary(declinfo);
            } else {
                if (copts.warn_illpragma) {
                    CError_Warning(0x103);
                }
                if (lookahead() == '(') {
                    depth = 1;
                    tk = lex();
                    do {
                        switch ((tk = lex())) {
                            case '(':
                                depth++;
                                break;
                            case ')':
                                depth--;
                                break;
                            case -7:
                            case TK_EOF:
                                CError_Error(ERR_RPAREN_EXPECTED);
                                depth = 0;
                                break;
                        }
                    } while (depth);
                }
            }
        } while ((tk = lex()) == ',');

        if (tk != ')') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        if ((tk = lex()) != ')') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        tk = lex();
    } while ((int)tk == TK_UU_ATTRIBUTE_UU);
#if MWCCPS2
    // b210 keeps 2.4.7's asm("reg") global register variables
    if ((int)tk == TK_ASM && declinfo) {
        CMach_ParseGlobalRegisterVariable(declinfo);
    }
#endif
}
#elif !MWCCPSP && !OLD_IS(OLD_233)
        void CParser_ParseAttribute(Type * type, DeclInfo * declinfo) {
            CInt64 val64;
            SInt32 val;
#if MWCC_OLD
            SInt32 section;
#endif

            do {
                if ((tk = lex()) != '(') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
                if ((tk = lex()) != '(') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
                do {
#if MWCC_OLD_LATE
                    // b52 (0x4319E0) also takes the const keyword, as the name "const"
                    if ((tk = lex()) == TK_CONST) {
                        tkidentifier = GetHashNameNodeExport("const");
                        tk = TK_IDENTIFIER;
                    }
                    if (tk != TK_IDENTIFIER) {
#else
                    if ((tk = lex()) != TK_IDENTIFIER) {
#endif
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        return;
                    }

                    if (!strcmp(tkidentifier->name, "aligned") ||
                        !strcmp(tkidentifier->name, "__aligned__")) {
                        if ((tk = lex()) != '(') {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            return;
                        }

                        tk = lex();
                        val64 = CExpr_IntegralConstExpr();
                        switch ((val = CInt64_GetULong(&val64))) {
                            case 1:
                            case 2:
                            case 4:
                            case 8:
                            case 0x10:
                            case 0x20:
                            case 0x40:
                            case 0x80:
                            case 0x100:
                            case 0x200:
                            case 0x400:
                            case 0x800:
                            case 0x1000:
                            case 0x2000:
                                break;
                            default:
                                CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                                return;
                        }
                        if (type) {
                            if (IS_TYPE_STRUCT(type)) {
                                if (val > TYPE_STRUCT(type)->align) {
                                    TYPE_STRUCT(type)->align = val;
                                    type->size += CABI_StructSizeAlignValue(type, type->size);
                                }
                            } else if (IS_TYPE_CLASS(type)) {
                                if (val > TYPE_CLASS(type)->align) {
                                    TYPE_CLASS(type)->align = val;
                                    type->size += CABI_StructSizeAlignValue(type, type->size);
                                }
                            } else {
                                CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
                            }
                        } else if (declinfo) {
#if MWCC_OLD_LATE
                            UInt32 savedqual = declinfo->qual;
#endif
                            declinfo->qual &= ~Q_ALIGNED_MASK;
                            switch (val) {
                                case 1:
                                    declinfo->qual |= Q_ALIGNED_1;
                                    break;
                                case 2:
                                    declinfo->qual |= Q_ALIGNED_2;
                                    break;
                                case 4:
                                    declinfo->qual |= Q_ALIGNED_4;
                                    break;
                                case 8:
                                    declinfo->qual |= Q_ALIGNED_8;
                                    break;
                                case 16:
                                    declinfo->qual |= Q_ALIGNED_16;
                                    break;
                                case 32:
                                    declinfo->qual |= Q_ALIGNED_32;
                                    break;
                                case 64:
                                    declinfo->qual |= Q_ALIGNED_64;
                                    break;
                                case 128:
                                    declinfo->qual |= Q_ALIGNED_128;
                                    break;
                                case 256:
                                    declinfo->qual |= Q_ALIGNED_256;
                                    break;
                                case 512:
                                    declinfo->qual |= Q_ALIGNED_512;
                                    break;
                                case 1024:
                                    declinfo->qual |= Q_ALIGNED_1024;
                                    break;
                                case 2048:
                                    declinfo->qual |= Q_ALIGNED_2048;
                                    break;
                                case 4096:
                                    declinfo->qual |= Q_ALIGNED_4096;
                                    break;
                                case 8192:
                                    declinfo->qual |= Q_ALIGNED_8192;
                                    break;
                                default:
                                    CError_FATAL(2828);
                                    break;
                            }
#if MWCC_OLD_LATE
                            // b52 (0x431C61 -> 0x431920): the alignment goes on the
                            // declarator's (element) pointer type when there is one
                            {
                                UInt32 bits = declinfo->qual & Q_ALIGNED_MASK;
                                declinfo->qual = savedqual;
                                CParser_ApplyQual52(
                                    declinfo->thetype, &declinfo->qual, bits, Q_ALIGNED_MASK
                                );
                            }
#endif
                        } else {
                            CError_Error(ERR_ILLEGAL_UNSUPPORTED_ATTRIBUTE);
                        }

                        if (tk != ')') {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            return;
                        }
                    } else if (!strcmp(tkidentifier->name, "nothrow") ||
                               !strcmp(tkidentifier->name, "__nothrow__")) {
                        if (declinfo && declinfo->thetype && IS_TYPE_FUNC(declinfo->thetype)) {
                            TYPE_FUNC(declinfo->thetype)->flags |= FUNC_NOTHROW;
                        } else {
                            CError_Error(ERR_ILLEGAL_UNSUPPORTED_ATTRIBUTE);
                        }
                    } else if (!strcmp(tkidentifier->name, "section") ||
                               !strcmp(tkidentifier->name, "__section__")) {
                        if ((tk = lex()) != '(') {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            return;
                        }
                        if ((tk = lex()) != TK_STRING) {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            return;
                        }
#if MWCC_OLD
                        if ((section = func_00464210(tkstring))) {
                            declinfo->section = section;
#else
                        if (declinfo) {
                            DoParseDeclSpec(tkstring, declinfo);
#endif
                        } else {
                            CError_Error(ERR_ILLEGAL_TYPE_QUALIFIERS);
                        }
                        if ((tk = lex()) != ')') {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            return;
                        }
#if MWCC_OLD
                    } else if (!strcmp(tkidentifier->name, "mode") ||
                               !strcmp(tkidentifier->name, "__mode__")) {
                        if ((tk = lex()) != '(') {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            return;
                        }
                        if ((tk = lex()) != TK_IDENTIFIER) {
                            CError_Error(ERR_IDENTIFIER_EXPECTED);
                            return;
                        }
                        if (copts.mips_option41 && !strcmp(tkidentifier->name, "TI")) {
                            declinfo->thetype = TYPE(&stint128);
                        } else {
                            CError_Error(ERR_ILLEGAL_TYPE_QUALIFIERS);
                        }
                        if ((tk = lex()) != ')') {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            return;
                        }
                    } else if (!strcmp(tkidentifier->name, "noreturn") ||
                               !strcmp(tkidentifier->name, "__noreturn__")) {
#if MWCC_OLD_LATE
                    } else if (!strcmp(tkidentifier->name, "unused") ||
                               !strcmp(tkidentifier->name, "__unused__")) {
#endif
#endif
                    } else if (!strcmp("function_summary", tkidentifier->name)) {
                        CParser_ParseAttributeFunctionSummary(declinfo);
                    } else {
#if MWCC_OLD_LATE
                        // b52 (0x431F47): any other attribute is ignored, a warning
                        // only under warn_illpragma, its argument list skipped
                        int depth;

                        if (copts.warn_illpragma) {
                            CError_Warning(ERR_ILLEGAL_UNSUPPORTED_ATTRIBUTE);
#else
                        CError_Error(ERR_ILLEGAL_UNSUPPORTED_ATTRIBUTE);
#endif
                        }
#if MWCC_OLD_LATE
                        if (lookahead() == '(') {
                            depth = 1;
                            tk = lex();
                            do {
                                tk = lex();
                                switch (tk) {
                                    case TK_EOL:
                                    case 0:
                                        CError_Error(ERR_RPAREN_EXPECTED);
                                        depth = 0;
                                        break;
                                    case '(':
                                        depth++;
                                        break;
                                    case ')':
                                        depth--;
                                        break;
                                }
                            } while (depth);
                        }
                    }
#endif
#if MWCC_OLD_011126_LINE
                    // 011126 (0x4306A0): one attribute per __attribute__((...)), no
                    // ',' list
                } while (0);
                tk = lex();
#else
                } while ((tk = lex()) == ',');
#endif

                if (tk != ')') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
                if ((tk = lex()) != ')') {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return;
                }
                tk = lex();
            } while ((int)tk == TK_UU_ATTRIBUTE_UU);
#if !MWCC_OLD

            if ((int)tk == TK_ASM && declinfo) {
                CMach_ParseGlobalRegisterVariable(declinfo);
#endif
            }
#if MWCC_OLD
#if defined(__MWERKS__)
#pragma dont_inline reset
#endif
#else
    }
#endif
#endif

#if OLD_IS(OLD_233)
// 2.3.3 (0x4301E0): one attribute per __attribute__((...)): aligned (an integer
// literal up to 4096), section, mode(TI) and noreturn; anything else is an
// error, its arguments not skipped
void CParser_ParseAttribute(Type* type, DeclInfo* declinfo) {
    SInt32 val;
    SInt32 section;

    do {
        if ((tk = lex()) != '(') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        if ((tk = lex()) != '(') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        if ((tk = lex()) != TK_IDENTIFIER) {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }

        if (!strcmp(tkidentifier->name, "aligned") || !strcmp(tkidentifier->name, "__aligned__")) {
            if ((tk = lex()) != '(') {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
            if ((tk = lex()) != TK_INTCONST) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
            switch ((val = CInt64_GetULong(&tkintconst))) {
                case 1:
                case 2:
                case 4:
                case 8:
                case 0x10:
                case 0x20:
                case 0x40:
                case 0x80:
                case 0x100:
                case 0x200:
                case 0x400:
                case 0x800:
                case 0x1000:
                    break;
                default:
                    CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                    return;
            }
            if (type) {
                if (IS_TYPE_STRUCT(type)) {
                    if (val > TYPE_STRUCT(type)->align) {
                        TYPE_STRUCT(type)->align = val;
                        type->size += CABI_StructSizeAlignValue(type, type->size);
                    }
                } else if (IS_TYPE_CLASS(type)) {
                    if (val > TYPE_CLASS(type)->align) {
                        TYPE_CLASS(type)->align = val;
                        type->size += CABI_StructSizeAlignValue(type, type->size);
                    }
                } else {
                    CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
                }
            } else if (declinfo) {
                declinfo->qual &= ~Q_ALIGNED_MASK;
                switch (CInt64_GetULong(&tkintconst)) {
                    case 1:
                        declinfo->qual |= Q_ALIGNED_1;
                        break;
                    case 2:
                        declinfo->qual |= Q_ALIGNED_2;
                        break;
                    case 4:
                        declinfo->qual |= Q_ALIGNED_4;
                        break;
                    case 8:
                        declinfo->qual |= Q_ALIGNED_8;
                        break;
                    case 16:
                        declinfo->qual |= Q_ALIGNED_16;
                        break;
                    case 32:
                        declinfo->qual |= Q_ALIGNED_32;
                        break;
                    case 64:
                        declinfo->qual |= Q_ALIGNED_64;
                        break;
                    case 128:
                        declinfo->qual |= Q_ALIGNED_128;
                        break;
                    case 256:
                        declinfo->qual |= Q_ALIGNED_256;
                        break;
                    case 512:
                        declinfo->qual |= Q_ALIGNED_512;
                        break;
                    case 1024:
                        declinfo->qual |= Q_ALIGNED_1024;
                        break;
                    case 2048:
                        declinfo->qual |= Q_ALIGNED_2048;
                        break;
                    case 4096:
                        declinfo->qual |= Q_ALIGNED_4096;
                        break;
                    default:
                        CError_FATAL(2430);
                        break;
                }
            } else {
                CError_Error(ERR_ILLEGAL_UNSUPPORTED_ATTRIBUTE);
            }
            if ((tk = lex()) != ')') {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
        } else if (!strcmp(tkidentifier->name, "section") ||
                   !strcmp(tkidentifier->name, "__section__")) {
            if ((tk = lex()) != '(') {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
            if ((tk = lex()) != TK_STRING) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
            if ((section = func_00464210(tkstring))) {
                declinfo->section = section;
            } else {
                CError_Error(ERR_ILLEGAL_TYPE_QUALIFIERS);
            }
            if ((tk = lex()) != ')') {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
        } else if (!strcmp(tkidentifier->name, "mode") || !strcmp(tkidentifier->name, "__mode__")) {
            if ((tk = lex()) != '(') {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
            if ((tk = lex()) != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return;
            }
            if (copts.mips_option41 && !strcmp(tkidentifier->name, "TI")) {
                declinfo->thetype = TYPE(&stint128);
            } else {
                CError_Error(ERR_ILLEGAL_TYPE_QUALIFIERS);
            }
            if ((tk = lex()) != ')') {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
        } else if (strcmp(tkidentifier->name, "noreturn") &&
                   strcmp(tkidentifier->name, "__noreturn__")) {
            CError_Error(ERR_ILLEGAL_UNSUPPORTED_ATTRIBUTE);
        }

        if ((tk = lex()) != ')') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        if ((tk = lex()) != ')') {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            return;
        }
        tk = lex();
    } while ((int)tk == TK_UU_ATTRIBUTE_UU);
}
#if defined(__MWERKS__)
#pragma dont_inline reset
#endif
#endif

static void CParser_ParseTypeOf(DeclInfo* declinfo) {
    DeclInfo subdi;
    ENode* expr;

    if ((tk = lex()) == '(' && islookaheaddeclaration()) {
        tk = lex();

        memclrw(&subdi, sizeof(DeclInfo));
        CParser_GetDeclSpecs(&subdi, FALSE);
        scandeclarator(&subdi);
        if (subdi.name != NULL) {
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
        }

        if (tk != ')') {
            CError_ErrorSkip(ERR_RPAREN_EXPECTED);
        } else {
            tk = lex();
        }

        TypedefDeclInfo(declinfo, subdi.thetype, subdi.qual);
    } else {
        expr = unary_expression();
        if (ENODE_IS(expr, EINDIRECT) && ENODE_IS(expr->data.monadic, EBITFIELD)) {
            CError_Error(ERR_ILLEGAL_OPERAND);
        }
#if MWCCPSP
        if (CTemplTool_IsTemplDepExpr(expr)) {
            TypeTemplDep* ttempl = CDecl_NewTemplDepType((TypeTemplDepType)TEMPLDEP_TYPEOF);
            ttempl->u.typeofexpr = CInline_CopyExpression(expr, CopyModeGlobal);
            TypedefDeclInfo(declinfo, TYPE(ttempl), 0);
        } else {
#if MWCC_ARM
            TypedefDeclInfo(declinfo, expr->rtype, ENODE_QUALS(expr));
#else
            TypedefDeclInfo(declinfo, expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
        }
#else
#if MWCC_ARM
        TypedefDeclInfo(declinfo, expr->rtype, ENODE_QUALS(expr));
#else
        TypedefDeclInfo(declinfo, expr->rtype, expr->flags & ENODE_FLAG_QUALS);
#endif
#endif
    }
}

#if MWCC_ARM
// b137 0x447D90: also align(n), noreturn, noinline and noinlining (not on a class), weak,
// force_export, override and final (0x447360), and novtable on a class
void CParser_ParseDeclSpec(DeclInfo* declinfo, Boolean isClass) {
    char* name;
    CInt64 val;

    if ((tk = lex()) != TK_IDENTIFIER) {
        if (tk != TK_EXPORT) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return;
        }
        declinfo->exportflags |= OBJECT_EXPORT;
        return;
    }
    name = tkidentifier->name;
    if (!strcmp("align", name)) {
        if ((tk = lex()) != '(') {
            CError_Error(22);
            return;
        }
        tk = lex();
        val = CExpr_IntegralConstExpr();
        CParser_SetAttributeQual(
            declinfo->thetype, &declinfo->qual, CParser_AlignQual(CInt64_GetULong(&val)), 0xF000000
        );
        if (tk != ')') {
            CError_Error(22);
        }
        return;
    }
    if (!strcmp("internal", name)) {
        declinfo->exportflags |= OBJECT_INTERNAL;
        return;
    }
    if (!strcmp("import", name) || !strcmp("dllimport", name)) {
        declinfo->exportflags |= OBJECT_IMPORT;
        return;
    }
    if (!strcmp("export", name) || !strcmp("dllexport", name)) {
        declinfo->exportflags |= OBJECT_EXPORT;
        return;
    }
    if (!strcmp("lib_export", name)) {
        declinfo->exportflags |= OBJECT_IMPORT | OBJECT_EXPORT;
        return;
    }
    if (!isClass) {
        if (!strcmp("noreturn", name)) {
            declinfo->unk7C |= 0x20;
            return;
        }
        if (!strcmp("noinline", name)) {
            declinfo->unk73 = 1;
            return;
        }
        if (!strcmp("noinlining", name)) {
            declinfo->unk74 = 1;
            return;
        }
    }
    if (CParser_ParseDeclAttribute(declinfo)) {
        return;
    }
    if (isClass && !strcmp("novtable", tkidentifier->name)) {
        declinfo->unk70[1] = 1;
        return;
    }
    CodeGen_ParseDeclSpec(tkidentifier, declinfo);
}
#else
void CParser_ParseDeclSpec(DeclInfo* declinfo, Boolean unused) {
    if ((tk = lex()) != TK_IDENTIFIER) {
        if (tk != TK_EXPORT) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return;
        }
        declinfo->exportflags |= OBJECT_EXPORT;
        return;
    }
    if (!strcmp("internal", tkidentifier->name)) {
        declinfo->exportflags |= OBJECT_INTERNAL;
        return;
    }
    if (!strcmp("import", tkidentifier->name) || !strcmp("dllimport", tkidentifier->name)) {
        declinfo->exportflags |= OBJECT_IMPORT;
        return;
    }
    if (!strcmp("export", tkidentifier->name) || !strcmp("dllexport", tkidentifier->name)) {
        declinfo->exportflags |= OBJECT_EXPORT;
        return;
    }
    if (!strcmp("lib_export", tkidentifier->name)) {
        declinfo->exportflags |= OBJECT_IMPORT | OBJECT_EXPORT;
        return;
    }
    if (!strcmp("weak", tkidentifier->name)) {
        declinfo->qual |= Q_WEAK;
        return;
    }
    CodeGen_ParseDeclSpec(tkidentifier, declinfo);
}
#endif

static int CParser_GetVectorDeclSpec(Type** type) {
    tk = lex();
    switch (tk) {
        case TK_CHAR:
            tk = lex();
            switch (tk) {
                case TK_BOOL:
                    *type = TYPE(&stvectorboolchar);
                    tk = lex();
                    return TRUE;
                case TK_UNSIGNED:
                    *type = TYPE(&stvectorunsignedchar);
                    tk = lex();
                    return TRUE;
                case TK_SIGNED:
                    *type = TYPE(&stvectorsignedchar);
                    tk = lex();
                    return TRUE;
                case TK_IDENTIFIER:
                    if (tkidentifier == GetHashNameNode("bool")) {
                        *type = TYPE(&stvectorboolchar);
                        tk = lex();
                        return TRUE;
                    }
                default:
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
        case TK_SIGNED:
            tk = lex();
            switch (tk) {
                case TK_CHAR:
                    *type = TYPE(&stvectorsignedchar);
                    tk = lex();
                    return TRUE;
                case TK_SHORT:
                    *type = TYPE(&stvectorsignedshort);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_LONG:
                    *type = TYPE(&stvectorsignedlong);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_INT:
                    tk = lex();
                    switch (tk) {
                        case TK_SHORT:
                            *type = TYPE(&stvectorsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_LONG:
                            *type = TYPE(&stvectorsignedlong);
                            tk = lex();
                            return TRUE;
                        default:
                            *type = TYPE(&stvectorsignedlong);
                            return TRUE;
                    }
                default:
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
        case TK_UNSIGNED:
            tk = lex();
            switch (tk) {
                case TK_CHAR:
                    *type = TYPE(&stvectorunsignedchar);
                    tk = lex();
                    return TRUE;
                case TK_SHORT:
                    *type = TYPE(&stvectorunsignedshort);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_LONG:
                    *type = TYPE(&stvectorunsignedlong);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_INT:
                    tk = lex();
                    switch (tk) {
                        case TK_SHORT:
                            *type = TYPE(&stvectorunsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_LONG:
                            *type = TYPE(&stvectorunsignedlong);
                            tk = lex();
                            return TRUE;
                        default:
                            *type = TYPE(&stvectorunsignedlong);
                            return TRUE;
                    }
                default:
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
        case TK_BOOL:
            tk = lex();
            switch (tk) {
                case TK_CHAR:
                    *type = TYPE(&stvectorboolchar);
                    tk = lex();
                    return TRUE;
                case TK_SHORT:
                    *type = TYPE(&stvectorboolshort);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_LONG:
                    *type = TYPE(&stvectorboollong);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_INT:
                    tk = lex();
                    switch (tk) {
                        case TK_SHORT:
                            *type = TYPE(&stvectorboolshort);
                            tk = lex();
                            return TRUE;
                        case TK_LONG:
                            *type = TYPE(&stvectorboollong);
                            tk = lex();
                            return TRUE;
                        default:
                            *type = TYPE(&stvectorboollong);
                            return TRUE;
                    }
                default:
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
        case TK_SHORT:
            tk = lex();
            switch (tk) {
                case TK_BOOL:
                    *type = TYPE(&stvectorboolshort);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_SIGNED:
                    *type = TYPE(&stvectorsignedshort);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_UNSIGNED:
                    *type = TYPE(&stvectorunsignedshort);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_INT:
                    tk = lex();
                    switch (tk) {
                        case TK_BOOL:
                            *type = TYPE(&stvectorboolshort);
                            tk = lex();
                            if (tk == TK_INT) {
                                tk = lex();
                            }
                            return TRUE;
                        case TK_SIGNED:
                            *type = TYPE(&stvectorsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_UNSIGNED:
                            *type = TYPE(&stvectorunsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_IDENTIFIER:
                            if (tkidentifier == GetHashNameNode("bool")) {
                                *type = TYPE(&stvectorboolshort);
                                tk = lex();
                                if (tk == TK_INT) {
                                    tk = lex();
                                }
                                return TRUE;
                            }
                        default:
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    }
                    break;
                case TK_IDENTIFIER:
                    if (tkidentifier == GetHashNameNode("bool")) {
                        *type = TYPE(&stvectorboolshort);
                        tk = lex();
                        if (tk == TK_INT) {
                            tk = lex();
                        }
                        return TRUE;
                    }
                default:
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
        case TK_LONG:
            tk = lex();
            switch (tk) {
                case TK_BOOL:
                    *type = TYPE(&stvectorboollong);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_SIGNED:
                    *type = TYPE(&stvectorsignedlong);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_UNSIGNED:
                    *type = TYPE(&stvectorunsignedlong);
                    tk = lex();
                    if (tk == TK_INT) {
                        tk = lex();
                    }
                    return TRUE;
                case TK_INT:
                    tk = lex();
                    switch (tk) {
                        case TK_BOOL:
                            *type = TYPE(&stvectorboollong);
                            tk = lex();
                            return TRUE;
                        case TK_SIGNED:
                            *type = TYPE(&stvectorsignedlong);
                            tk = lex();
                            return TRUE;
                        case TK_UNSIGNED:
                            *type = TYPE(&stvectorunsignedlong);
                            tk = lex();
                            return TRUE;
                        case TK_IDENTIFIER:
                            if (tkidentifier == GetHashNameNode("bool")) {
                                *type = TYPE(&stvectorboollong);
                                tk = lex();
                                return TRUE;
                            }
                        default:
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    }
                    break;
                case TK_IDENTIFIER:
                    if (tkidentifier == GetHashNameNode("bool")) {
                        *type = TYPE(&stvectorboollong);
                        tk = lex();
                        if (tk == TK_INT) {
                            tk = lex();
                        }
                        return TRUE;
                    }
                default:
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
        case TK_INT:
            tk = lex();
            switch (tk) {
                case TK_BOOL:
                    tk = lex();
                    switch (tk) {
                        case TK_SHORT:
                            *type = TYPE(&stvectorboolshort);
                            tk = lex();
                            return TRUE;
                        case TK_LONG:
                            *type = TYPE(&stvectorboollong);
                            tk = lex();
                            return TRUE;
                        default:
                            *type = TYPE(&stvectorboollong);
                            return TRUE;
                    }
                case TK_SIGNED:
                    tk = lex();
                    switch (tk) {
                        case TK_SHORT:
                            *type = TYPE(&stvectorsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_LONG:
                            *type = TYPE(&stvectorsignedlong);
                            tk = lex();
                            return TRUE;
                        default:
                            *type = TYPE(&stvectorsignedlong);
                            return TRUE;
                    }
                case TK_UNSIGNED:
                    tk = lex();
                    switch (tk) {
                        case TK_SHORT:
                            *type = TYPE(&stvectorunsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_LONG:
                            *type = TYPE(&stvectorunsignedlong);
                            tk = lex();
                            return TRUE;
                        default:
                            *type = TYPE(&stvectorunsignedlong);
                            return TRUE;
                    }
                case TK_SHORT:
                    tk = lex();
                    switch (tk) {
                        case TK_BOOL:
                            *type = TYPE(&stvectorboolshort);
                            tk = lex();
                            return TRUE;
                        case TK_SIGNED:
                            *type = TYPE(&stvectorsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_UNSIGNED:
                            *type = TYPE(&stvectorunsignedshort);
                            tk = lex();
                            return TRUE;
                        case TK_IDENTIFIER:
                            if (tkidentifier == GetHashNameNode("bool")) {
                                *type = TYPE(&stvectorboolshort);
                                tk = lex();
                                return TRUE;
                            }
                        default:
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    }
                    break;
                case TK_LONG:
                    tk = lex();
                    switch (tk) {
                        case TK_BOOL:
                            *type = TYPE(&stvectorboollong);
                            tk = lex();
                            return TRUE;
                        case TK_SIGNED:
                            *type = TYPE(&stvectorsignedlong);
                            tk = lex();
                            return TRUE;
                        case TK_UNSIGNED:
                            *type = TYPE(&stvectorunsignedlong);
                            tk = lex();
                            return TRUE;
                        case TK_IDENTIFIER:
                            if (tkidentifier == GetHashNameNode("bool")) {
                                *type = TYPE(&stvectorboollong);
                                tk = lex();
                                return TRUE;
                            }
                    }
                case TK_IDENTIFIER:
                    if (tkidentifier == GetHashNameNode("bool")) {
                        tk = lex();
                        switch (tk) {
                            case TK_LONG:
                                *type = TYPE(&stvectorboollong);
                                tk = lex();
                                return TRUE;
                            case TK_SHORT:
                                *type = TYPE(&stvectorboolshort);
                                tk = lex();
                                return TRUE;
                            default:
                                *type = TYPE(&stvectorboolshort);
                                return TRUE;
                        }
                    }
                default:
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            break;
        case TK_FLOAT:
            *type = TYPE(&stvectorfloat);
            tk = lex();
            return TRUE;
        case TK_IDENTIFIER:
            if (tkidentifier == GetHashNameNode("pixel") ||
                tkidentifier == GetHashNameNode("__pixel")) {
                *type = TYPE(&stvectorpixel);
                tk = lex();
                return TRUE;
            }
            if (tkidentifier == GetHashNameNode("bool")) {
                tk = lex();
                switch (tk) {
                    case TK_CHAR:
                        *type = TYPE(&stvectorboolchar);
                        tk = lex();
                        return TRUE;
                    case TK_SHORT:
                        *type = TYPE(&stvectorboolshort);
                        tk = lex();
                        if (tk == TK_INT) {
                            tk = lex();
                        }
                        return TRUE;
                    case TK_LONG:
                        *type = TYPE(&stvectorboollong);
                        tk = lex();
                        if (tk == TK_INT) {
                            tk = lex();
                        }
                        return TRUE;
                    case TK_INT:
                        tk = lex();
                        switch (tk) {
                            case TK_SHORT:
                                *type = TYPE(&stvectorboolshort);
                                tk = lex();
                                return TRUE;
                            case TK_LONG:
                                *type = TYPE(&stvectorboollong);
                                tk = lex();
                                return TRUE;
                            default:
                                *type = TYPE(&stvectorboollong);
                                return TRUE;
                        }
                }
            }
        default:
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
    }

    return FALSE;
}

#if MWCCPSP
Boolean CParser_CheckTemplateClassUsage(TypeClass* tclass, Boolean reportError) {
    NameSpace* nspace;

    if (CTemplTool_GetTemplClass(tclass)->templ__params) {
#define tmclass tclass
#else
Boolean CParser_CheckTemplateClassUsage(TemplClass* tmclass, Boolean reportError) {
    NameSpace* nspace;

    if (tmclass->templ__params) {
#endif
        nspace = cscope_current;
        while (1) {
            if (!nspace) {
                if (reportError) {
                    CError_Error(ERR_LESS_EXPECTED);
                }
                return FALSE;
            }
            if (nspace->theclass == TYPE_CLASS(tmclass)) {
                break;
            }
            nspace = nspace->parent;
        }
    }

    return TRUE;
#if MWCCPSP
#undef tmclass
#endif
}

static Boolean CParser_IsAltiVecPrefix(void) {
    HashNameNode* save = tkidentifier;

    switch (lookahead()) {
        case TK_CHAR:
        case TK_SHORT:
        case TK_INT:
        case TK_LONG:
        case TK_FLOAT:
        case TK_SIGNED:
        case TK_UNSIGNED:
        case TK_BOOL:
            return TRUE;
        case TK_IDENTIFIER:
            if (!strcmp(tkidentifier->name, "bool") ||
                !strcmp(tkidentifier->name, "pixel") ||
                !strcmp(tkidentifier->name, "__pixel")) {
                return TRUE;
            }
    }

    tkidentifier = save;
    return FALSE;
}

#if MWCCPSP
// 3.0.1: the Objective-C qualifiers and AltiVec/"id" identifiers are gone;
// repeated cv-qualifiers are tracked in DeclInfo.qualseen, friend is a
// storage class inside friend declarations, a type found through a base
// class path is queued for an access check (unk44list) and a declaration
// name may first be looked up in DeclInfo.unk10.
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -21 // b145 asserts
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 21 // b151 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 60 // b119 asserts
void CParser_GetDeclSpecs(DeclInfo* di, Boolean resolveMembers) {
    short typesize;
    short signedness;
    short typetoken;
    Boolean no_declspecs;
    Boolean check_implicit_int;
    SInt32 state;
    NameResult pr;

    di->file = CPrep_BrowserCurrentFile();
    CPrep_BrowserFilePosition(&di->file2, &di->sourceoffset);

    no_declspecs = TRUE;
    check_implicit_int = copts.cplusplus;
    typesize = signedness = typetoken = 0;

restart:
    switch (tk) {
        case TK_AUTO:
        case TK_REGISTER:
        case TK_STATIC:
        case TK_EXTERN:
        case TK_TYPEDEF:
        case TK_MUTABLE:
            if (di->storageclass) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            di->storageclass = tk;
            break;
        case TK_FRIEND:
            if (di->storageclass) {
                CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
            }
            if (!di->in_friend_decl) {
                CError_Error(ERR_ILLEGAL_FRIEND_DECLARATION);
                break;
            }
            di->storageclass = tk;
            break;
        case TK_CONST:
            if (di->qualseen & Q_CONST) {
                CError_QualifierCheck(Q_CONST);
            }
            di->qualseen |= Q_CONST;
            if (di->thetype) {
                switch (di->thetype->type) {
                    case TYPEPOINTER:
                        TYPE_POINTER(di->thetype)->qual |= Q_CONST;
                        break;
                    case TYPEMEMBERPOINTER:
                        TYPE_MEMBER_POINTER(di->thetype)->qual |= Q_CONST;
                        break;
                    case TYPEFUNC:
                        CError_QualifierCheck(Q_CONST);
                        break;
                    default:
                        goto add_const;
                }
                break;
            }
add_const:
            di->qual |= Q_CONST;
            break;
        case TK_VOLATILE:
            if (di->qualseen & Q_VOLATILE) {
                CError_QualifierCheck(Q_VOLATILE);
            }
            di->qualseen |= Q_VOLATILE;
            if (di->thetype) {
                switch (di->thetype->type) {
                    case TYPEPOINTER:
                        TYPE_POINTER(di->thetype)->qual |= Q_VOLATILE;
                        break;
                    case TYPEMEMBERPOINTER:
                        TYPE_MEMBER_POINTER(di->thetype)->qual |= Q_VOLATILE;
                        break;
                    case TYPEFUNC:
                        CError_QualifierCheck(Q_VOLATILE);
                        break;
                    default:
                        goto add_volatile;
                }
                break;
            }
add_volatile:
            di->qual |= Q_VOLATILE;
            break;
        case TK_PASCAL:
            if (di->qual & Q_PASCAL) {
                CError_QualifierCheck(Q_PASCAL);
            }
            di->qual |= Q_PASCAL;
            break;
        case TK_EXPLICIT:
            CError_QualifierCheck(di->qual & Q_EXPLICIT);
            di->qual |= Q_EXPLICIT;
            break;
        case TK_VIRTUAL:
            CError_QualifierCheck(di->qual & Q_VIRTUAL);
            di->qual |= Q_VIRTUAL;
            break;
        case TK_UU_DECLSPEC:
            if ((tk = lex()) != '(') {
                CError_Error(ERR_LPAREN_EXPECTED);
            }
            CParser_ParseDeclSpec(di, FALSE);
            if ((tk = lex()) != ')') {
                CError_Error(ERR_RPAREN_EXPECTED);
            }
            break;
#if MWCC_ARM
        case TK_UU_ATTRIBUTE_UU: // b137 (0x448723): a leading __attribute__((...)); it reads on
            CParser_ParseAttribute(NULL, di);
            goto bailOut;
#endif
        case TK_ASM:
            if (di->qual & Q_ASM) {
                CError_QualifierCheck(Q_ASM);
            }
            di->qual |= Q_ASM;
            break;
        case TK_INLINE:
            if (di->qual & Q_INLINE) {
                CError_QualifierCheck(Q_INLINE);
            }
            di->qual |= Q_INLINE;
            break;
        case TK_SHORT:
            if (typesize ||
                (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_DOUBLE)) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typesize = 1;
            break;
        case TK_LONG:
            if (copts.longlong) {
                if (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_DOUBLE) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                if (typesize) {
                    if (typesize != 2 || typetoken == TK_DOUBLE) {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    }
                    typesize = 3;
                } else {
                    typesize = 2;
                }
            } else {
                if (typesize ||
                    (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_DOUBLE)) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                typesize = 2;
            }
            break;
        case TK_CUSTOM_TYPE_113:
        case TK_CUSTOM_TYPE_114:
        case TK_UU_VEC2X32FLOAT_UU:
        case TK_CUSTOM_TYPE_116:
        case TK_CUSTOM_TYPE_117:
        case TK_CUSTOM_TYPE_118:
        case TK_CUSTOM_TYPE_119:
        case TK_CUSTOM_TYPE_11A:
            if (typetoken) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = tk;
            break;
        case TK_SIGNED:
            if (signedness ||
                (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_CHAR)) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            signedness = -1;
            break;
        case TK_UNSIGNED:
            if (signedness ||
                (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_CHAR)) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            signedness = 1;
            break;
        case TK_VOID:
            if (typetoken || typesize || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_VOID;
            break;
        case TK_FLOAT:
            if (typetoken || typesize || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_FLOAT;
            break;
        case TK_BOOL:
            if (typetoken || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_BOOL;
            break;
        case TK_CHAR:
            if (typetoken || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_CHAR;
            break;
        case TK_WCHAR_T:
            if (typetoken || typesize || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_WCHAR_T;
            break;
        case TK_INT:
            if (typetoken) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_INT;
            break;
        case TK_DOUBLE:
            if (typetoken || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_DOUBLE;
            break;
        case TK_STRUCT:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            di->isFriendDeclaration = TRUE; // +0x59: a class/enum specifier was seen
            scanstruct(di, STRUCT_TYPE_STRUCT);
            if (tk == TK_UU_ATTRIBUTE_UU) {
#if PS2_BEFORE(120)
                CParser_ParseAttribute(di->thetype, NULL); // b119
#else
                CParser_ParseAttribute(di->thetype, di);
#endif
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_CLASS:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            di->isFriendDeclaration = TRUE;
            CDecl_ParseClass(di, CLASS_MODE_CLASS, TRUE, 0);
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(di->thetype, NULL);
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_UNION:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            di->isFriendDeclaration = TRUE;
            scanstruct(di, STRUCT_TYPE_UNION);
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(di->thetype, NULL);
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_ENUM:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            di->isFriendDeclaration = TRUE;
            scanenum(di);
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(di->thetype, NULL);
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_TYPENAME:
            if (typetoken || signedness || typesize || di->hasTypename) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            di->hasTypename = TRUE;
            tk = lex();
            if (tk != TK_COLON_COLON && tk != TK_IDENTIFIER) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                break;
            }
            goto some_shared_label;
        case TK_COLON_COLON:
            if (typetoken || signedness || typesize) {
                goto switchDefault;
            }
            goto some_shared_label;
        case TK_UU_TYPEOF_UU:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            CParser_ParseTypeOf(di);
            typetoken = -1;
            goto bailOut;
        case TK_IDENTIFIER:
            if (!typetoken && !signedness && !typesize) {
some_shared_label:
                CPrep_TokenStreamGetState(&state);
                if ((di->unk10 && CScope_ParseDeclName(&pr, di->unk10)) ||
                    CScope_ParseDeclName(&pr, NULL)) {
                    if (pr.is_conv_operator) {
                        CPrep_TokenStreamSetState(&state);
                        CPrep_UnLex();
                        tk = lex();
                        check_implicit_int = FALSE;
                    } else if (pr.type) {
                        if (pr.basePath != NULL) {
                            DeclAccessCheck* check = lalloc(sizeof(DeclAccessCheck));
                            check->next = di->unk44list;
                            check->path = pr.basePath;
                            check->unk08 = pr.memberclass;
                            check->name = pr.name;
                            check->access = pr.access;
                            di->unk44list = check;
                        }

                        if (IS_TYPE_TEMPLATE(pr.type)) {
                            switch (TYPE_TEMPLATE(pr.type)->dtype) {
                                case TEMPLDEP_ARGUMENT:
                                    switch (TYPE_TEMPLATE(pr.type)->u.pid.type) {
                                        case TPT_TYPE:
                                            break;
                                        case TPT_NONTYPE:
                                            CError_Error(
                                                ERR_ILLEGAL_TEMPLATE_ARGUMENT_DEPENDENT_EXPRESSION
                                            );
                                            pr.type = TYPE(&stsignedint);
                                            break;
                                        case TPT_TEMPLATE:
                                            if (!di->allowTemplateName) {
                                                CError_Error(ERR_LESS_EXPECTED);
                                                pr.type = TYPE(&stsignedint);
                                            }
                                            break;
                                        default:
                                            CError_FATAL(4731);
                                    }
                                    break;
                                case TEMPLDEP_QUALNAME:
                                    if (!di->hasTypename && !pr.is_type) {
                                        if (di->isTypeID) {
                                            CError_Error(
                                                ERR_TYPENAME_MISSING_TEMPLATE_ARGUMENT_DEPENDENT_QUALIFIED
                                            );
                                        } else if (copts.warn_no_typename) {
                                            if (di->unk64) {
                                                di->unk64 = FALSE;
                                            } else {
                                                CError_Warning(
                                                    ERR_TYPENAME_MISSING_TEMPLATE_ARGUMENT_DEPENDENT_QUALIFIED
                                                );
                                            }
                                        }
                                    }
                                    break;
                                case TEMPLDEP_TEMPLATE:
                                case TEMPLDEP_ARRAY:
                                case TEMPLDEP_QUALTEMPL:
                                case TEMPLDEP_BITFIELD:
                                case 8:
                                    break;
                                default:
                                    CError_FATAL(4758);
                            }
                        }

                        if (IS_TYPE_CLASS(pr.type) &&
                            (TYPE_CLASS(pr.type)->flags & CLASS_IS_TEMPL) &&
                            !CParser_CheckTemplateClassUsage(TYPE_CLASS(pr.type), FALSE)) {
                            if (di->allowTemplateName) {
                                if (di->qual) {
                                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                                }
                                di->thetype = pr.type;
                                di->isTemplateName = TRUE;
                                tk = lex();
                                return;
                            }
                            CError_Error(ERR_LESS_EXPECTED);
                            pr.type = TYPE(&stsignedint);
                        }

                        TypedefDeclInfo(di, pr.type, pr.qual);
                        di->isType = pr.is_type;
                        typetoken = -1;
                        tk = lex();
                        goto bailOut;
                    } else if (pr.objects) {
                        if (pr.is_qualified) {
                            if ((resolveMembers &&
                                 OBJECT(pr.objects->object)->nspace == pr.nspace) ||
                                di->storageclass == TK_FRIEND) {
                                di->resolvedObjects = pr.objects;
                                if (IS_TYPE_FUNC(OBJECT(di->resolvedObjects->object)->type) &&
                                    ((TYPE_FUNC(OBJECT(di->resolvedObjects->object)->type)->flags &
                                      FUNC_IS_CTOR) |
                                     FUNC_IS_DTOR)) {
                                    check_implicit_int = FALSE;
                                }
                            } else {
                                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            }
                        }
                    } else if (pr.object) {
                        switch (pr.object->otype) {
                            case OT_OBJECT:
                                if (pr.is_qualified) {
                                    if ((resolveMembers &&
                                         OBJECT(pr.object)->nspace == pr.nspace) ||
                                        di->storageclass == TK_FRIEND) {
                                        di->resolvedObject = OBJECT(pr.object);
                                        if (IS_TYPE_FUNC(OBJECT(di->resolvedObject)->type) &&
                                            ((TYPE_FUNC(OBJECT(di->resolvedObject)->type)->flags &
                                              FUNC_IS_CTOR) |
                                             FUNC_IS_DTOR)) {
                                            check_implicit_int = FALSE;
                                        }
                                    } else {
                                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                                    }
                                }
                                break;
                            case OT_ENUMCONST:
                            case OT_MEMBERVAR:
                                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                                break;
                            default:
                                CError_FATAL(4839);
                        }
                    } else if (pr.name) {
                        if (copts.cplusplus) {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        }
                    } else {
                        CError_FATAL(4848);
                    }
                }
            }
        default:
switchDefault:
            if (!typetoken && !signedness && !typesize) {
                di->parserOption = TRUE;
                if (check_implicit_int) {
                    if (!di->storageclass && !di->qual && !di->exportflags) {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    } else {
                        CError_Warning(ERR_IMPLICIT_INT_NO_LONGER_SUPPORTED_C);
                    }
                }
            }
            if (typetoken >= 0) {
                di->thetype = getthetype(typetoken, typesize, signedness);
            }
            if (no_declspecs) {
                di->missingTypeSpecifier = TRUE;
            }
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(NULL, di);
            }
            return;
        case ';':
            if (!typetoken && !signedness && !typesize && copts.warn_emptydecl) {
                CError_Warning(ERR_ILLEGAL_EMPTY_DECLARATION);
            }
            if (typetoken >= 0) {
                di->thetype = getthetype(typetoken, typesize, signedness);
            }
            return;
    }

    tk = lex();
bailOut:
    no_declspecs = FALSE;
    goto restart;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 0
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#else
void CParser_GetDeclSpecs(DeclInfo* di, Boolean resolveMembers) {
    short typesize;
    short signedness;
    short typetoken;
    Boolean no_declspecs;
    Boolean check_implicit_int;
    SInt32 state;
    NameResult pr;

    di->file = CPrep_BrowserCurrentFile();
    CPrep_BrowserFilePosition(&di->file2, &di->sourceoffset);

    no_declspecs = TRUE;
    check_implicit_int = copts.cplusplus;
    typesize = signedness = typetoken = 0;

restart:
    switch (tk) {
        case TK_AUTO:
        case TK_REGISTER:
        case TK_STATIC:
        case TK_EXTERN:
        case TK_TYPEDEF:
        case TK_MUTABLE:
            if (di->storageclass) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            di->storageclass = tk;
            break;
        case TK_CONST:
            if (di->thetype) {
                if (di->thetype->type == TYPEPOINTER) {
                    if (TYPE_POINTER(di->thetype)->qual & Q_CONST) {
                        CError_QualifierCheck(Q_CONST);
                    }
                    TYPE_POINTER(di->thetype)->qual |= Q_CONST;
                    break;
                } else if (di->thetype->type == TYPEMEMBERPOINTER) {
                    if (TYPE_MEMBER_POINTER(di->thetype)->qual & Q_CONST) {
                        CError_QualifierCheck(Q_CONST);
                    }
                    TYPE_MEMBER_POINTER(di->thetype)->qual |= Q_CONST;
                    break;
                }
            }
            if (di->qual & Q_CONST) {
                CError_QualifierCheck(Q_CONST);
            }
            di->qual |= Q_CONST;
            break;
        case TK_VOLATILE:
            if (di->thetype) {
                if (di->thetype->type == TYPEPOINTER) {
                    if (TYPE_POINTER(di->thetype)->qual & Q_VOLATILE) {
                        CError_QualifierCheck(Q_VOLATILE);
                    }
                    TYPE_POINTER(di->thetype)->qual |= Q_VOLATILE;
                    break;
                } else if (di->thetype->type == TYPEMEMBERPOINTER) {
                    if (TYPE_MEMBER_POINTER(di->thetype)->qual & Q_VOLATILE) {
                        CError_QualifierCheck(Q_VOLATILE);
                    }
                    TYPE_MEMBER_POINTER(di->thetype)->qual |= Q_VOLATILE;
                    break;
                }
            }
            if (di->qual & Q_VOLATILE) {
                CError_QualifierCheck(Q_VOLATILE);
            }
            di->qual |= Q_VOLATILE;
            break;
        case TK_PASCAL:
            if (di->qual & Q_PASCAL) {
                CError_QualifierCheck(Q_PASCAL);
            }
            di->qual |= Q_PASCAL;
            break;
        case TK_EXPLICIT:
            CError_QualifierCheck(di->qual & Q_EXPLICIT);
            di->qual |= Q_EXPLICIT;
            break;
        case TK_VIRTUAL:
            CError_QualifierCheck(di->qual & Q_VIRTUAL);
            di->qual |= Q_VIRTUAL;
            break;
        case TK_IN:
            CError_QualifierCheck(di->qual & Q_IN);
            di->qual |= Q_IN;
            break;
        case TK_OUT:
            CError_QualifierCheck(di->qual & Q_OUT);
            di->qual |= Q_OUT;
            break;
        case TK_INOUT:
            CError_QualifierCheck(di->qual & Q_INOUT);
            di->qual |= Q_INOUT;
            break;
        case TK_BYCOPY:
            CError_QualifierCheck(di->qual & Q_BYCOPY);
            di->qual |= Q_BYCOPY;
            break;
        case TK_BYREF:
            CError_QualifierCheck(di->qual & Q_BYREF);
            di->qual |= Q_BYREF;
            break;
        case TK_ONEWAY:
            CError_QualifierCheck(di->qual & Q_ONEWAY);
            di->qual |= Q_ONEWAY;
            break;
        case TK_UU_DECLSPEC:
            if ((tk = lex()) != '(') {
                CError_Error(ERR_LPAREN_EXPECTED);
            }
            CParser_ParseDeclSpec(di, FALSE);
            if ((tk = lex()) != ')') {
                CError_Error(ERR_RPAREN_EXPECTED);
            }
            break;
        case TK_ASM:
            if (di->qual & Q_ASM) {
                CError_QualifierCheck(Q_ASM);
            }
            di->qual |= Q_ASM;
            break;
        case TK_INLINE:
            if (di->qual & Q_INLINE) {
                CError_QualifierCheck(Q_INLINE);
            }
            di->qual |= Q_INLINE;
            break;
        case TK_SHORT:
            if (typesize ||
                (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_DOUBLE)) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typesize = 1;
            break;
        case TK_LONG:
            if (copts.longlong) {
                if (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_DOUBLE) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                if (typesize) {
                    if (typesize != 2 || typetoken == TK_DOUBLE) {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    }
                    typesize = 3;
                } else {
                    typesize = 2;
                }
            } else {
                if (typesize ||
                    (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_DOUBLE)) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                typesize = 2;
            }
            break;
        case TK_CUSTOM_TYPE_113:
        case TK_CUSTOM_TYPE_114:
        case TK_UU_VEC2X32FLOAT_UU:
        case TK_CUSTOM_TYPE_116:
        case TK_CUSTOM_TYPE_117:
        case TK_CUSTOM_TYPE_118:
        case TK_CUSTOM_TYPE_119:
        case TK_CUSTOM_TYPE_11A:
            if (typetoken) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = tk;
            break;
        case TK_SIGNED:
            if (signedness ||
                (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_CHAR)) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            signedness = -1;
            break;
        case TK_UNSIGNED:
            if (signedness ||
                (typetoken && (int)typetoken != TK_INT && (int)typetoken != TK_CHAR)) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            signedness = 1;
            break;
        case TK_VOID:
            if (typetoken || typesize || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_VOID;
            break;
        case TK_FLOAT:
            if (typetoken || typesize || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_FLOAT;
            break;
        case TK_BOOL:
            if (typetoken || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_BOOL;
            break;
        case TK_CHAR:
            if (typetoken || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_CHAR;
            break;
        case TK_WCHAR_T:
            if (typetoken || typesize || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_WCHAR_T;
            break;
        case TK_INT:
            if (typetoken) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_INT;
            break;
        case TK_DOUBLE:
            if (typetoken || signedness) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            typetoken = TK_DOUBLE;
            break;
        case TK_STRUCT:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            scanstruct(di, STRUCT_TYPE_STRUCT);
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(di->thetype, NULL);
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_CLASS:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            CDecl_ParseClass(di, CLASS_MODE_CLASS, TRUE, 0);
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(di->thetype, NULL);
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_UNION:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            scanstruct(di, STRUCT_TYPE_UNION);
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(di->thetype, NULL);
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_ENUM:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            tk = lex();
            scanenum(di);
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(di->thetype, NULL);
            }
            if (!((int)tk != TK_CONST &&
                  (int)tk != TK_VOLATILE &&
                  (int)tk != TK_UU_FAR &&
                  (int)tk != TK_UU_DECLSPEC)) {
                typetoken = -1;
                goto restart;
            }
            return;
        case TK_TYPENAME:
            if (typetoken || signedness || typesize || di->hasTypename) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            di->hasTypename = TRUE;
            tk = lex();
            if (tk != TK_COLON_COLON && tk != TK_IDENTIFIER) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                break;
            }
            goto some_shared_label;
        case TK_COLON_COLON:
            if (typetoken || signedness || typesize) {
                goto switchDefault;
            }
            goto some_shared_label;
        case TK_UU_VECTOR:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
handle_vector:
            if (CParser_GetVectorDeclSpec(&di->thetype)) {
                if (tk == TK_CONST) {
                    if (di->qual == 0) {
                        di->qual |= Q_CONST;
                        tk = lex();
                    } else {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    }
                }
                if (tk == TK_VOLATILE) {
                    if (di->qual == 0) {
                        di->qual |= Q_VOLATILE;
                        tk = lex();
                    } else {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    }
                }
                return;
            }
            break;
        case TK_UU_TYPEOF_UU:
            if (typetoken || signedness || typesize) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            }
            CParser_ParseTypeOf(di);
            typetoken = -1;
            goto bailOut;
        case TK_IDENTIFIER:
#if MWCC_OLD
            if (COPTS_X.altivec_model &&
#else
            if (copts.altivec_model &&
#endif
                !typetoken &&
                !signedness &&
                !typesize &&
                !strcmp(tkidentifier->name, "vector")) {
                if (CParser_IsAltiVecPrefix()) {
                    goto handle_vector;
                }
            }
            if (!typetoken && !signedness && !typesize) {
#if MWCC_OLD
                if (COPTS_X.objective_c && !strcmp(tkidentifier->name, "id")) {
#else
                if (copts.objective_c && !strcmp(tkidentifier->name, "id")) {
#endif
                    di->thetype = CObjC_ParseID();
                    typetoken = -1;
                    goto bailOut;
                }
some_shared_label:
                CPrep_TokenStreamGetState(&state);
                if (CScope_ParseDeclName(&pr)) {
                    if (pr.type) {
                        if (IS_TYPE_TEMPLATE(pr.type)) {
                            switch (TYPE_TEMPLATE(pr.type)->dtype) {
                                case TEMPLDEP_ARGUMENT:
                                    switch (TYPE_TEMPLATE(pr.type)->u.pid.type) {
                                        case TPT_TYPE:
                                            break;
                                        case TPT_NONTYPE:
                                            CError_Error(
                                                ERR_ILLEGAL_TEMPLATE_ARGUMENT_DEPENDENT_EXPRESSION
                                            );
                                            pr.type = TYPE(&stsignedint);
                                            break;
                                        case TPT_TEMPLATE:
                                            CError_Error(ERR_LESS_EXPECTED);
                                            pr.type = TYPE(&stsignedint);
                                            break;
                                        default:
                                            CError_FATAL(4159);
                                    }
                                    break;
                                case TEMPLDEP_QUALNAME:
#if OLD_IS(OLD_233)
                                    if (!di->hasTypename && !pr.is_type && DI_ISTYPEID(di)) {
#else
                                    if (!di->hasTypename && !pr.is_type && di->isTypeID) {
#endif
                                        CError_Error(
                                            ERR_TYPENAME_MISSING_TEMPLATE_ARGUMENT_DEPENDENT_QUALIFIED
                                        );
                                    }
                                    break;
                                case TEMPLDEP_TEMPLATE:
                                case TEMPLDEP_ARRAY:
                                case TEMPLDEP_QUALTEMPL:
                                case TEMPLDEP_BITFIELD:
                                    break;
                                default:
                                    CError_FATAL(4186);
                            }
                        }

                        if (IS_TYPE_CLASS(pr.type) &&
                            (TYPE_CLASS(pr.type)->flags & CLASS_IS_TEMPL)) {
                            if (!CParser_CheckTemplateClassUsage(TEMPL_CLASS(pr.type), FALSE)) {
#if OLD_IS(OLD_233)
                                if (DI_ALLOWTEMPLATENAME(di)) {
#else
                                if (di->allowTemplateName) {
#endif
                                    if (di->qual) {
                                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                                    }
                                    di->thetype = pr.type;
#if !OLD_IS(OLD_233)
                                    di->isTemplateName = TRUE;
#endif
                                    tk = lex();
                                    return;
                                } else {
                                    CError_Error(ERR_LESS_EXPECTED);
                                    pr.type = TYPE(&stsignedint);
                                }
                            }
                        }

                        TypedefDeclInfo(di, pr.type, pr.qual);
                        di->isType = pr.is_type;
                        typetoken = -1;
                        tk = lex();
                        if (tk == '<' &&
#if MWCC_OLD
                            COPTS_X.objective_c &&
#else
                            copts.objective_c &&
#endif
                            IS_TYPE_CLASS(di->thetype) &&
#if MWCC_OLD
                            B69_OBJCINFO(TYPE_CLASS(di->thetype))) {
#else
                            TYPE_CLASS(di->thetype)->objcinfo) {
#endif
                            di->thetype = CObjC_ParseTypeProtocol(TYPE_CLASS(di->thetype));
                        }
                        goto bailOut;
                    } else if (pr.objects) {
                        if (pr.is_qualified) {
                            if (resolveMembers &&
                                (OBJECT(pr.objects->object)->nspace == pr.nspace ||
                                 di->in_friend_decl)) {
                                di->resolvedObjects = pr.objects;
                                if (IS_TYPE_FUNC(OBJECT(di->resolvedObjects->object)->type) &&
                                    ((TYPE_FUNC(OBJECT(di->resolvedObjects->object)->type)->flags &
                                      FUNC_IS_CTOR) |
                                     FUNC_IS_DTOR)) {
                                    check_implicit_int = FALSE;
                                }
                            } else {
                                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                            }
                        }
                    } else if (pr.object) {
                        switch (pr.object->otype) {
                            case OT_OBJECT:
                                if (pr.is_qualified) {
                                    if (resolveMembers &&
                                        (OBJECT(pr.object)->nspace == pr.nspace ||
                                         di->in_friend_decl)) {
                                        di->resolvedObject = OBJECT(pr.object);
                                        if (IS_TYPE_FUNC(OBJECT(di->resolvedObject)->type) &&
                                            ((TYPE_FUNC(OBJECT(di->resolvedObject)->type)->flags &
                                              FUNC_IS_CTOR) |
                                             FUNC_IS_DTOR)) {
                                            check_implicit_int = FALSE;
                                        }
                                    } else {
                                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                                    }
                                }
                                break;
                            case OT_ENUMCONST:
                            case OT_MEMBERVAR:
                                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                                break;
                            default:
                                CError_FATAL(4267);
                        }
                    } else if (pr.name) {
                        if (copts.cplusplus) {
                            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        }
                    } else if (pr.is_conv_operator) {
                        CPrep_TokenStreamSetState(&state);
                        CPrep_UnLex();
                        tk = lex();
                        check_implicit_int = FALSE;
                    } else {
                        CError_FATAL(4284);
                    }
                }
            }
        default:
switchDefault:
            if (!typetoken && !signedness && !typesize) {
                di->parserOption = TRUE;
                if (check_implicit_int) {
                    if (!di->storageclass && !di->qual && !di->exportflags) {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    } else {
                        CError_Warning(ERR_IMPLICIT_INT_NO_LONGER_SUPPORTED_C);
                    }
                }
            }
            if (typetoken >= 0) {
                di->thetype = getthetype(typetoken, typesize, signedness);
            }
            if (no_declspecs) {
                di->missingTypeSpecifier = TRUE;
            }
            if (tk == TK_UU_ATTRIBUTE_UU) {
                CParser_ParseAttribute(NULL, di);
            }
            return;
        case ';':
            if (!typetoken && !signedness && !typesize && copts.warn_emptydecl) {
                CError_Warning(ERR_ILLEGAL_EMPTY_DECLARATION);
            }
            if (typetoken >= 0) {
                di->thetype = getthetype(typetoken, typesize, signedness);
            }
            return;
    }

    tk = lex();
bailOut:
    no_declspecs = FALSE;
    goto restart;
}
#endif

#if !MWCC_ARM // b137 keeps these in CMiddleLayer.c
void CParser_RegisterNonGlobalClass(TypeClass* tclass) {
    struct ParentCleanup* p = lalloc(sizeof(struct ParentCleanup));
    p->next = cparser_parentcleanup;
    p->tclass = tclass;
    cparser_parentcleanup = p;
}

void CParser_RegisterSingleExprFunction(Object* func, ENode* expr) {
    struct SFuncList* p = lalloc(sizeof(struct SFuncList));
    p->next = cparser_sfunclist;
    p->func = func;
    p->obj = NULL;
    p->expr = expr;
    cparser_sfunclist = p;
}

void CParser_RegisterDummyCtorFunction(Object* func, Object* obj) {
    struct SFuncList* p = lalloc(sizeof(struct SFuncList));
    p->next = cparser_sfunclist;
    p->func = func;
    p->obj = obj;
    p->expr = NULL;
    cparser_sfunclist = p;
}

#if MWCCPSP
void CParser_FreeLocalHeap(void) { // 3.0.1: CTemplateNew.c calls it too
#else
static void CParser_FreeLocalHeap(void) {
#endif
    struct SFuncList* s;
    struct ParentCleanup* p;

    while (cparser_sfunclist) {
        s = cparser_sfunclist;
        cparser_sfunclist = s->next;
        if (s->expr) {
            CFunc_GenerateSingleExprFunc(s->func, s->expr);
        } else {
            CFunc_GenerateDummyCtorFunc(s->func, s->obj);
        }
    }

    if (cparser_parentcleanup) {
        if (!CInline_CanFreeLHeap()) {
            return;
        }

        for (p = cparser_parentcleanup; p; p = p->next) {
            while (!p->tclass->nspace->parent->is_global) {
                p->tclass->nspace->parent = p->tclass->nspace->parent->parent;
            }
        }

        cparser_parentcleanup = NULL;
    }

    freelheap();
}

#endif

static void CParser_GlobalCleanup(Boolean runClassActions) {
    Boolean working;

    do {
        CParser_FreeLocalHeap();
        working = FALSE;

        if (runClassActions) {
            if (cparser_classactions) {
                CClass_ClassAction(cparser_classactions->tclass);
                cparser_classactions = cparser_classactions->next;
                working = TRUE;
            } else if (CTempl_Instantiate()) {
                working = TRUE;
            }
        }

        while (CInline_GenerateDeferredFuncs()) {
            CParser_FreeLocalHeap();
            working = TRUE;
        }
    } while (working);
}

Boolean CParser_IsAnonymousUnion(DeclInfo* di, Boolean allowStruct) {
    return IS_TYPE_CLASS(di->thetype) &&
        ((TYPE_CLASS(di->thetype)->mode == CLASS_MODE_UNION ||
          (allowStruct && copts.cpp_extensions))) &&
        IsTempName(TYPE_CLASS(di->thetype)->classname);
}
#if MWCCPSP
#define CPARSER_ANON_UNION_NAME() CParser_AppendUniqueName("<anon-union>")
#else
#endif

void CParser_CheckAnonymousUnion(DeclInfo* di, Boolean isLocal) {
    ObjMemberVar* ivar;
    Object* obj;
    Object* ivar_obj;

    if (!CParser_IsAnonymousUnion(di, FALSE)) {
        if (copts.warn_emptydecl) {
            switch (di->thetype->type) {
                case TYPEENUM:
                case TYPESTRUCT:
                case TYPECLASS:
                    if (!di->storageclass && !di->qual) {
                        break;
                    }
                default:
                    CError_Warning(ERR_ILLEGAL_EMPTY_DECLARATION);
            }
        }
        return;
    }

    if (!isLocal && di->storageclass != TK_STATIC) {
        CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
    }

    if (isLocal && di->storageclass != TK_STATIC) {
        obj = CParser_NewLocalDataObject(di, TRUE);
#if MWCCPSP
        obj->name = CPARSER_ANON_UNION_NAME(); // 3.0.1: "<anon-union>$n"
#else
        obj->name = CParser_GetUniqueName();
#endif
        CFunc_SetupLocalVarInfo(obj);
        obj->u.var.info->noregister = TRUE;
    } else {
        obj = CParser_NewGlobalDataObject(di);
#if MWCCPSP
        obj->name = CPARSER_ANON_UNION_NAME(); // 3.0.1: "<anon-union>$n"
#else
        obj->name = CParser_GetUniqueName();
#endif
        obj->nspace = cscope_root;
        obj->sclass = TK_STATIC;
        CInit_DeclareData(obj, NULL, NULL, obj->type->size);
    }

    for (ivar = TYPE_CLASS(di->thetype)->ivars; ivar; ivar = ivar->next) {
        ivar_obj = galloc(sizeof(Object));
        *ivar_obj = *obj;
        ivar_obj->name = ivar->name;
        ivar_obj->type = ivar->type;
        ivar_obj->qual = ivar->qual;
        ivar_obj->datatype = DALIAS;
        ivar_obj->u.alias.object = obj;
        ivar_obj->u.alias.offset = ivar->offset;
#if !MWCCPSP // 3.0.1 keeps the field copied from obj
        ivar_obj->u.alias.member = NULL;
#endif
        CScope_AddObject(cscope_current, ivar_obj->name, OBJ_BASE(ivar_obj));
    }
}

void CParser_NewCallBackAction(Object* obj, TypeClass* tclass) {
    CallbackAction* act = galloc(sizeof(CallbackAction));
    act->next = callbackactions;
    act->obj = obj;
    act->tclass = tclass;
    callbackactions = act;
    obj->flags |= OBJECT_LAZY;
}

void CParser_NewClassAction(TypeClass* tclass) {
    struct ClassAction* act = galloc(sizeof(struct ClassAction));
    act->next = cparser_classactions;
    act->tclass = tclass;
    cparser_classactions = act;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (493)
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -21 // b145 asserts
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 60 // b119 asserts
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -140 // b95 asserts
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 21 // b151 asserts
#undef CError_B103_SHIFT
#define CError_B103_SHIFT -24 // b103 asserts
#undef CError_B87_SHIFT
#define CError_B87_SHIFT -1 // b87 asserts
void CParser_CallBackAction(Object* obj) {
    CallbackAction* act;

    for (act = callbackactions; act; act = act->next) {
        if (act->obj == obj) {
            CParser_NewClassAction(act->tclass);
            return;
        }
    }

#if MWCCPSP
    CError_FATAL(5167);
#elif OLD_IS(OLD_233)
    CError_FATAL(3912);
#else
        CError_FATAL(4601);
#endif
}
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 0
#undef CError_B103_SHIFT
#define CError_B103_SHIFT 0
#undef CError_B87_SHIFT
#define CError_B87_SHIFT 0
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

static Object* CParser_FindOverloadFunc(NameSpaceObjectList* list, TypeFunc* tfunc) {
    while (list) {
        if (list->object->otype == OT_OBJECT && IS_TYPE_FUNC(OBJECT(list->object)->type)) {
            if (CParser_CompareArgLists(tfunc->args, TYPE_FUNC(OBJECT(list->object)->type)->args) ==
                1) {
                return OBJECT(list->object);
            }
        }
        list = list->next;
    }

    return NULL;
}

Object* CParser_ParseObject(void) {
    DeclInfo di;
    NameResult pr;
    NameSpaceObjectList* list;

    memclrw(&di, sizeof(DeclInfo));
    CParser_GetDeclSpecs(&di, TRUE);
    scandeclarator(&di);

    if (di.name &&
        (list = CScope_FindObjectList(&pr, di.name)) &&
        list->object->otype == OT_OBJECT) {
        if (IS_TYPE_FUNC(di.thetype)) {
            return CParser_FindOverloadFunc(list, TYPE_FUNC(di.thetype));
        }

        if (is_typesame(di.thetype, OBJECT(list->object)->type) &&
            OBJECT(list->object)->qual == di.qual) {
            return OBJECT(list->object);
        }

        CError_Error(
            ERR_IDENTIFIER_REDECLARED_WAS_DECLARED_AS_NOW,
            CError_GetObjectName(OBJECT(list->object)),
            OBJECT(list->object)->type,
            OBJECT(list->object)->qual,
            di.thetype,
            di.qual
        );
    }

    return NULL;
}

void CParser_ParseGlobalDeclaration(void) {
    DeclInfo di;

    if (tk) {
        CPrep_NewFileOffsetInfo(&cparser_fileoffset, NULL);
        symdecloffset = cparser_fileoffset.tokenline;
        symdecltoken = *CPrep_CurStreamElement();

        memclrw(&di, sizeof(DeclInfo));
        CParser_GetDeclSpecs(&di, TRUE);
        if ((int)di.storageclass == TK_REGISTER || (int)di.storageclass == TK_AUTO) {
            CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
            di.storageclass = 0;
        }

        if (tk != ';') {
            scandeclaratorlist(&di);
        } else {
            CParser_CheckAnonymousUnion(&di, FALSE);
        }

        tk = lex();
    } else {
        CError_Error(ERR_UNEXPECTED_END_FILE);
    }
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-4)
#endif
static void CParser_ParseLinkageSpecification(DeclInfo* di) {
    UInt32 qual;
    UInt8 is_extern_c;

    if (!strcmp(tkstring, "C") || !strcmp(tkstring, "Objective C")) {
        qual = 0;
        is_extern_c = TRUE;
    } else if (!strcmp(tkstring, "C++")) {
        qual = 0;
        is_extern_c = FALSE;
    } else if (!strcmp(tkstring, "Pascal")) {
        qual = Q_PASCAL;
        is_extern_c = TRUE;
    } else {
        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
        qual = 0;
        is_extern_c = TRUE;
    }

    if ((tk = lex()) == '{') {
        while (1) {
            if ((tk = lex()) == 0) {
                CError_Error(ERR_RBRACE_EXPECTED);
                break;
            }

            if (tk == '}') {
                break;
            }

            CPrep_NewFileOffsetInfo(&cparser_fileoffset, NULL);
            symdecloffset = cparser_fileoffset.tokenline;
            symdecltoken = *CPrep_CurStreamElement();

            memclrw(di, sizeof(DeclInfo));
            di->is_extern_c = is_extern_c;
            di->qual = qual;
            CParser_ParseDeclaration(di);
        }
    } else if (tk == TK_EXTERN && copts.cpp_extensions && lookahead() == TK_STRING) {
        tk = lex();
        CParser_ParseLinkageSpecification(di);
        return;
    } else {
        memclrw(di, sizeof(DeclInfo));
        di->is_extern_c = is_extern_c;
        di->qual = qual;
        CParser_GetDeclSpecs(di, TRUE);

        if (di->storageclass != TK_TYPEDEF) {
            if (di->storageclass && copts.pedantic) {
                CError_Warning(ERR_ILLEGAL_STORAGE_CLASS);
            }
            if (!di->storageclass) {
                di->storageclass = TK_EXTERN;
            }
        }
        if (copts.cpp_extensions) {
            di->missingTypeSpecifier = FALSE;
        }
        if (tk != ';') {
            scandeclaratorlist(di);
        }
    }
}
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

static void CParser_ParseNameSpace(DeclInfo* di) {
    NameSpace* nspace;
    ObjNameSpace* objns;
    HashNameNode* name;
    Boolean isUnnamed;
    CScopeSave save;
    NameSpaceObjectList* list;
    NameSpaceList* nsl;

    if ((tk = lex()) == TK_IDENTIFIER) {
        name = tkidentifier;
        isUnnamed = FALSE;
        if ((tk = lex()) == '=') {
            CScope_ParseNameSpaceAlias(name);
            return;
        }
    } else {
        if (tk != '{') {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return;
        }
        name = CParser_GetUnnamedNameSpaceName();
        isUnnamed = TRUE;
    }

    nspace = cscope_current;
    if (!(list = CScope_FindName(nspace, name))) {
        objns = galloc(sizeof(ObjNameSpace));
        memclrw(objns, sizeof(ObjNameSpace));
        objns->otype = OT_NAMESPACE;
        objns->access = ACCESSPUBLIC;
        if (isUnnamed) {
            nspace = CScope_NewListNameSpace(name, TRUE);
            nspace->is_unnamed = TRUE;
            nsl = galloc(sizeof(NameSpaceList));
            nsl->next = cscope_current->usings;
            nsl->nspace = nspace;
            cscope_current->usings = nsl;
        } else {
            nspace = CScope_NewHashNameSpace(name);
            if (cscope_current->is_unnamed) {
                nspace->is_unnamed = TRUE;
            }
        }

        nspace->parent = cscope_current;
        objns->nspace = nspace;
        CScope_AddObject(cscope_current, name, OBJ_BASE(objns));
    } else {
        if (list->object->otype != OT_NAMESPACE) {
            CError_Error(ERR_ILLEGAL_NAMESPACE);
        } else {
            nspace = OBJ_NAMESPACE(list->object)->nspace;
        }
    }

    if (tk != '{') {
        CError_Error(ERR_LBRACE_EXPECTED);
        return;
    }

    CScope_SetNameSpaceScope(nspace, &save);
    while (1) {
        if ((tk = lex()) == 0) {
            CError_Error(ERR_RBRACE_EXPECTED);
            break;
        }

        if (tk == '}') {
            break;
        }

        CPrep_NewFileOffsetInfo(&cparser_fileoffset, NULL);
        symdecloffset = cparser_fileoffset.tokenline;
        symdecltoken = *CPrep_CurStreamElement();

        memclrw(di, sizeof(DeclInfo));
        CParser_ParseDeclaration(di);
    }
    CScope_RestoreScope(&save);
}

#if MWCCPSP
// 3.0.1 (0x447A70): no Objective-C; auto and register are both rejected at
// file scope, and every declaration ends with the global cleanup
#if MWCC_ARM
// 0x444590: whether a function's code is generated (always, in b137)
Boolean b137_func_00444590(Object* func) {
    return TRUE;
}

// 0x444C30: the same object (no source file names it; it sits among front-end code)
Boolean CParser_ObjectIsSame(Object* a, Object* b) {
    return a == b;
}

// 0x449950: a source position that is set
Boolean CParser_IsPosSet(TStreamPos* pos) {
    return pos && pos->tokenfile;
}

// 0x449A50: the position of the declaration being parsed (no position: the current token's), in
// CMiddleLayer's file offset and symdecltoken's position (DWARF2_DeclareData)
void CParser_SetDeclPos(FileOffsetInfo* foi) {
    if (foi) {
        b137_data_0063CCD0 = *foi;
    } else {
        CPrep_GetSourcePos((TStreamPos*)&b137_data_0063CCD0, NULL);
    }
    b137_data_0063BB7C = b137_data_0063CCD0;
}
#endif

static void CParser_ParseDeclaration(DeclInfo* di) {
#if MWCC_ARM
    CParser_SetDeclPos(NULL);
#endif
    switch (tk) {
        case TK_EXTERN:
            if (copts.cplusplus) {
                di->storageclass = TK_EXTERN;
                if ((tk = lex()) == TK_STRING) {
                    CParser_ParseLinkageSpecification(di);
                    break;
                }
            }
            goto declaration;
        case TK_TEMPLATE:
            CTempl_Parse(NULL, 0);
            break;
        case TK_NAMESPACE:
            CParser_ParseNameSpace(di);
            break;
        case TK_USING:
            if ((tk = lex()) == TK_NAMESPACE) {
                tk = lex();
                CScope_ParseUsingDirective(cscope_current);
            } else {
                CScope_ParseUsingDeclaration(cscope_current, 0, FALSE);
            }
            break;
        case TK_EXPORT:
            CError_Error(ERR_UNIMPLEMENTED_C_FEATURE);
            if ((tk = lex()) != TK_TEMPLATE) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                break;
            }
            CTempl_Parse(NULL, 0);
            break;
        default:
declaration:
            CParser_GetDeclSpecs(di, TRUE);
#if MWCCPS2
            // b210 (0x447CA0): register is allowed at file scope when the
            // declarator names a register (DeclInfo +0x7C's VarInfo)
            if (di->storageclass == TK_AUTO) {
                CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
                di->storageclass = 0;
            }
            if (tk == ';') {
                CParser_CheckAnonymousUnion(di, FALSE);
            } else {
                VarInfo* vi;

                scandeclaratorlist(di);
                if (di->storageclass == TK_REGISTER &&
                    (vi = *(VarInfo**)di->ps2_unk7C) &&
                    !vi->reg &&
                    vi->unk24[2] != 5 &&
                    vi->unk24[2] != 0) {
                    CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
                    di->storageclass = 0;
                }
            }
#else
            if ((UInt16)(di->storageclass - TK_AUTO) < 2) {
                CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
                di->storageclass = 0;
            }
            if (tk == ';') {
                CParser_CheckAnonymousUnion(di, FALSE);
            } else {
                scandeclaratorlist(di);
            }
#endif
            break;
    }
#if MWCC_ARM
    CMiddleLayer_GenerateSFuncs(); // b137: the middle layer's (0x450000)
#else
    CParser_GlobalCleanup(FALSE);
#endif
}
#else
static void CParser_ParseDeclaration(DeclInfo* di) {
    switch (tk) {
        case TK_AT_INTERFACE:
            CObjC_ParseInterface();
            return;
        case TK_AT_IMPLEMENTATION:
            CObjC_ParseImplementation();
            return;
        case TK_AT_PROTOCOL:
            CObjC_ParseProtocol();
            return;
        case TK_AT_CLASS:
            CObjC_ParseClassDeclaration();
            return;
        case TK_NAMESPACE:
            CParser_ParseNameSpace(di);
            return;
        case TK_EXPORT:
            CError_Error(ERR_UNIMPLEMENTED_C_FEATURE);
            if ((tk = lex()) != TK_TEMPLATE) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                return;
            }
        case TK_TEMPLATE:
            CTempl_Parse(NULL, 0);
            return;
        case TK_USING:
            if ((tk = lex()) == TK_NAMESPACE) {
                tk = lex();
                CScope_ParseUsingDirective(cscope_current);
            } else {
                CScope_ParseUsingDeclaration(cscope_current, 0, FALSE);
            }
            return;
        case TK_EXTERN:
            if (copts.cplusplus) {
                di->storageclass = TK_EXTERN;
                if ((tk = lex()) == TK_STRING) {
                    CParser_ParseLinkageSpecification(di);
                    return;
                }
            }
        default:
            CParser_GetDeclSpecs(di, TRUE);
#if MWCC_OLD
            if ((Boolean)(di->storageclass == TK_AUTO || di->storageclass == TK_REGISTER)) {
#else
            if ((Boolean)(di->storageclass == TK_AUTO)) {
#endif
                CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
                di->storageclass = 0;
            }
            if (tk != ';') {
                scandeclaratorlist(di);
#if !MWCC_OLD
                if (di->storageclass == TK_REGISTER && !di->reginfo.reg) {
                    CError_Error(ERR_ILLEGAL_STORAGE_CLASS);
                    di->storageclass = 0;
                }
#endif
            } else {
                CParser_CheckAnonymousUnion(di, FALSE);
            }
            CParser_GlobalCleanup(FALSE);
            return;
    }
}
#endif

#if MWCCPSP
extern void func_00439EA0(void); // FEInterface.c

// 3.0.1 (0x447930): no Objective-C module, tentative data defined once at
// the end; a crippled compiler resets the optimizer through the front end
#if MWCC_ARM
extern void b137_func_0046B050(CompilerLinkerParamBlk* params);
extern void b137_func_0046B080(CompilerLinkerParamBlk* params);

// b137 (0x44A190): the middle layer finishes the file (deferred code, thunks, static initializers)
void cparser(void) {
    DeclInfo di;

    if (copts.crippled && copts.optimizationlevel > 1) {
        CError_Warning(ERR_ILLEGAL_OPTIMIZATION_LEVEL_LIMITED);
        copts.optimizationlevel = 1;
        b137_func_0046B080(&cparams);
        b137_func_0046B050(&cparams);
    }

    if ((tk = lex())) {
        do {
            memclrw(&di, sizeof(DeclInfo));
            di.allowTemplateArguments = TRUE; // +0x64 (the field's name is provisional)
            CParser_ParseDeclaration(&di);
        } while (tk && (tk = lex()));
    } else {
        CParser_SetDeclPos(NULL);
        if (!copts.cplusplus && copts.ANSIstrict) {
            CError_Error(ERR_UNEXPECTED_END_FILE);
        }
    }

    CMiddleLayer_FinishFile();
    // b137 calls 0x4B4670() last (not placed yet)
}
#else
void cparser(void) {
    DeclInfo di;

#if OLD_IS(OLD_233)
    if (COPTS_T.crippled && copts.optimizationlevel > 1) {
#else
    if (copts.crippled && copts.optimizationlevel > 1) {
#endif
        CError_Warning(ERR_ILLEGAL_OPTIMIZATION_LEVEL_LIMITED);
        copts.optimizationlevel = 1;
        func_00439EA0();
        CodeGen_UpdateOptimizerOptions();
    }

    if ((tk = lex())) {
        while (TRUE) {
            CPrep_NewFileOffsetInfo(&cparser_fileoffset, NULL);
            symdecloffset = cparser_fileoffset.tokenline;
            symdecltoken = *CPrep_CurStreamElement();

            memclrw(&di, sizeof(DeclInfo));
            CParser_ParseDeclaration(&di);
            if (!tk) {
                break;
            }
            if (!(tk = lex())) {
                break;
            }
        }
    } else {
        if (!copts.cplusplus && copts.ANSIstrict) {
            CError_Error(ERR_UNEXPECTED_END_FILE);
        }
    }

    copts.defer_codegen = FALSE;
    CParser_GlobalCleanup(TRUE);

    if (cparamblkptr->precompile != 1) {
        CInline_Finish();
        CParser_GlobalCleanup(TRUE);
    }

    CClass_GenThunks();
    CSOM_Cleanup();
    CInit_DefineTentativeData();
}
#endif
#else
void cparser(void) {
    DeclInfo di;

    if (COPTS_T.crippled && copts.optimizationlevel > 1) {
        CError_Warning(ERR_ILLEGAL_OPTIMIZATION_LEVEL_LIMITED);
        copts.optimizationlevel = 1;
        CodeGen_UpdateOptimizerOptions();
        CodeGen_UpdateBackEndOptions();
    }

    if ((tk = lex())) {
        do {
            CPrep_NewFileOffsetInfo(&cparser_fileoffset, NULL);
            symdecloffset = cparser_fileoffset.tokenline;
            symdecltoken = *CPrep_CurStreamElement();

            memclrw(&di, sizeof(DeclInfo));
            CParser_ParseDeclaration(&di);
        } while (tk && (tk = lex()));
    } else {
        if (!copts.cplusplus && copts.ANSIstrict) {
            CError_Error(ERR_UNEXPECTED_END_FILE);
        }
    }

    CInit_DefineTentativeData();
    copts.defer_codegen = FALSE;
    CParser_GlobalCleanup(TRUE);

    if (cparamblkptr->precompile != 1) {
        CInline_Finish();
        CParser_GlobalCleanup(TRUE);
    }

    CClass_GenThunks();
#if !MWCC_OLD
    if (cparamblkptr->precompile != 1) {
        CObjC_GenerateModule();
    }
#endif

    CSOM_Cleanup();
    CInit_DefineTentativeData();
}
#endif
#if MWCCPSP

#endif
#if MWCCPSP
extern void func_00500ED0(
    void* a, void* b, void* c, AccessType access, void* obj, void* unk
); // CClass_CheckPathAccess

// 0x500E60 (3.0.1; CClass.c in the original): append list to di's access
// checks
void func_00500E60(DeclInfo* di, void* list) {
    DeclAccessCheck* check;
    DeclAccessCheck* last;

    if ((check = di->unk44list)) {
        do {
            last = check;
        } while ((check = check->next));
        last->next = list;
    } else {
        di->unk44list = list;
    }
}

// 0x500E90 (3.0.1; CClass.c in the original): check the access of every
// qualified name a declaration used
void func_00500E90(void* list) {
    DeclAccessCheck* check;

    for (check = list; check; check = check->next) {
        func_00500ED0(NULL, check->path, check->unk08, check->access, NULL, check->name);
    }
}
#endif
