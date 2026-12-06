#include "compiler/mwcc_core.h"
#include "compiler/CScope.h"
#include "compiler/CClass.h"
#include "compiler/CDecl.h"
#include "compiler/CError.h"
#include "compiler/CMangler.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CTemplateClass.h"
#include "compiler/CTemplateNew.h"
#include "compiler/CTemplateTools.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/templates.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include <string.h>

typedef enum ELookupType {
    Lookup_Object,
    Lookup_Tag,
#if MWCCPSP || MWCC_OLD_LATE
    Lookup_Type, // 3.0.1: a tag or a typedef name (CScope_ParseTypeName)
#endif
    Lookup_NameSpace
} ELookupType;

struct NameSpaceLookupList {
    NameSpaceLookupList* next;
    NameSpace* nspace;
    NameSpaceList* namespaces;
};

struct CScopeNSIterator {
    NameSpace* nspace;
    NameSpaceLookupList* lookup;
    NameResult* result;
};

static TypeClass* cscope_mostderived;
static HashNameNode* cscope_name;
static TypeClass* cscope_foundclass;
static TemplClass* cscope_foundtemplate;
static SInt32 cscope_foundclassoffset;
static ELookupType cscope_lookuptype;
static Boolean cscope_isambig;
Boolean cscope_is_member_func;
Object* cscope_currentfunc;
TypeClass* cscope_currentclass;
NameSpace* cscope_current;
NameSpace* cscope_root;

void CScope_Setup(void) {
    cscope_current = cscope_root = CScope_NewHashNameSpace(NULL);
    cscope_currentclass = NULL;
    cscope_currentfunc = NULL;
    cscope_is_member_func = FALSE;
}

#if MWCCPSP
void CScope_Cleanup(void) {
    cscope_currentfunc = NULL;
    cscope_currentclass = NULL;
}
#else
#if MWCC_OLD_LATE
void CScope_Cleanup(void) {
    cscope_currentfunc = NULL; // b52 (0x44CDE0)
    cscope_currentclass = NULL;
}
#else
void CScope_Cleanup(void) {}
#endif
#endif

void CScope_GetScope(CScopeSave* save) {
    save->current = cscope_current;
    save->currentclass = cscope_currentclass;
    save->currentfunc = cscope_currentfunc;
    save->is_member_func = cscope_is_member_func;
}

void CScope_SetNameSpaceScope(NameSpace* nspace, CScopeSave* save) {
    save->current = cscope_current;
    save->currentclass = cscope_currentclass;
    save->currentfunc = cscope_currentfunc;
    save->is_member_func = cscope_is_member_func;

    cscope_current = nspace;
    cscope_currentclass = nspace->theclass;
    cscope_currentfunc = NULL;
    cscope_is_member_func = FALSE;
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 2 // b137 asserts
#endif
void CScope_SetClassScope(TypeClass* cls, CScopeSave* save) {
    save->current = cscope_current;
    save->currentclass = cscope_currentclass;
    save->currentfunc = cscope_currentfunc;
    save->is_member_func = cscope_is_member_func;

    cscope_current = cls->nspace;
    cscope_currentclass = cls;
    cscope_currentfunc = NULL;
    cscope_is_member_func = FALSE;
#if MWCCPSP
    CError_ASSERT(250, cscope_current);
#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 2 // b137 asserts
#endif
void CScope_SetClassDefScope(TypeClass* cls, CScopeSave* save) {
    save->current = cscope_current;
    save->currentclass = cscope_currentclass;
    save->currentfunc = cscope_currentfunc;
    save->is_member_func = cscope_is_member_func;

    cscope_current = cls->nspace;
    cscope_currentclass = cls;
#if MWCCPSP
    CError_ASSERT(269, cscope_current);
#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

void CScope_SetFunctionScope(Object* function, CScopeSave* save) {
    save->current = cscope_current;
    save->currentclass = cscope_currentclass;
    save->currentfunc = cscope_currentfunc;
    save->is_member_func = cscope_is_member_func;

    cscope_currentfunc = function;
    cscope_currentclass = NULL;
    cscope_is_member_func = FALSE;

    if (TYPE_FUNC(function->type)->flags & FUNC_METHOD) {
        cscope_currentclass = TYPE_METHOD(function->type)->theclass;
        cscope_current = cscope_currentclass->nspace;
        cscope_is_member_func = !TYPE_METHOD(function->type)->is_static;
    } else {
        cscope_current = function->nspace;
    }
}

void CScope_SetMethodScope(Object* function, TypeClass* cls, Boolean is_static, CScopeSave* save) {
    save->current = cscope_current;
    save->currentclass = cscope_currentclass;
    save->currentfunc = cscope_currentfunc;
    save->is_member_func = cscope_is_member_func;

    cscope_currentfunc = function;
    cscope_currentclass = cls;
    cscope_current = cls->nspace;
    cscope_is_member_func = !is_static;
}

void CScope_RestoreScope(CScopeSave* saved) {
    cscope_current = saved->current;
    cscope_currentclass = saved->currentclass;
    cscope_currentfunc = saved->currentfunc;
    cscope_is_member_func = saved->is_member_func;
}

static Boolean CScope_ObjectIsFunction(Object* obj) {
    return obj->otype == OT_OBJECT && IS_TYPE_FUNC(obj->type);
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (123)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 2 // b137 asserts
#endif
Boolean CScope_IsEmptySymTable(void) {
    NameSpaceObjectList* scan;
    NameSpaceName* nsname;
    SInt32 i;

#if MWCCPSP
    CError_ASSERT(355, cscope_root->is_hash);
#else
    CError_ASSERT(232, cscope_root->is_hash);
#endif

    for (i = 0; i < 1024; i++) {
        for (nsname = cscope_root->data.hash[i]; nsname; nsname = nsname->next) {
            for (scan = &nsname->first; scan; scan = scan->next) {
                if (scan->object->otype != OT_OBJECT ||
                    !CParser_IsPublicRuntimeObject(OBJECT(scan->object))) {
                    return FALSE;
                }
            }
        }
    }

    return TRUE;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

Boolean CScope_IsInLocalNameSpace(NameSpace* nspace) {
    while (nspace) {
        if (!nspace->is_global && !nspace->is_templ) {
            return TRUE;
        }
        nspace = nspace->parent;
    }
    return FALSE;
}

static void CScope_AppendNameSpaceName(NameSpaceName* nsn) {
    if (nsn->next) {
        CScope_AppendNameSpaceName(nsn->next);
    }
    if (nsn->name) {
        AppendGListName(&name_mangle_list, nsn->name->name);
        AppendGListName(&name_mangle_list, "::");
    }
}

static void CScope_AmbigNameError(NameSpace* nspace1, NameSpace* nspace2, HashNameNode* name) {
    if (name && nspace1 != nspace2) {
        CError_Error(
            ERR_AMBIGUOUS_ACCESS_NAME_FOUND,
            CError_GetNameString(nspace1, name),
            CError_GetNameString(nspace2, name)
        );
    } else {
        CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
    }
}

NameSpaceObjectList* CScope_FindName(const NameSpace* nspace, HashNameNode* name) {
    NameSpaceName* scan;

#if MWCC_PS2_SHARED
    if (!nspace) {
        return NULL;
    }
#endif
#if MWCCPSP

#endif
    for (scan = nspace->tparams; scan; scan = scan->next) {
        if (scan->name == name) {
            return &scan->first;
        }
    }

    if (!nspace->is_hash) {
        scan = nspace->data.list;
    } else {
        scan = nspace->data.hash[name->hashval & 1023];
    }

    for (; scan; scan = scan->next) {
        if (scan->name == name) {
            return &scan->first;
        }
    }

    return NULL;
}

#if MWCC_ARM
NameSpaceObjectList* CScope_FindQualName(NameSpace* nspace, HashNameNode* name) { // CIRStreamType.c
#else
static NameSpaceObjectList* CScope_FindQualName(NameSpace* nspace, HashNameNode* name) {
#endif
    NameSpaceName* scan;

    if (!nspace->is_hash) {
        scan = nspace->data.list;
    } else {
        scan = nspace->data.hash[name->hashval & 1023];
    }

    for (; scan; scan = scan->next) {
        if (scan->name == name) {
            return &scan->first;
        }
    }

    return NULL;
}

NameSpaceName* CScope_FindNameSpaceName(NameSpace* nspace, HashNameNode* name) {
    NameSpaceName* scan;

    for (scan = nspace->tparams; scan; scan = scan->next) {
        if (scan->name == name) {
            return scan;
        }
    }

    if (!nspace->is_hash) {
        scan = nspace->data.list;
    } else {
        scan = nspace->data.hash[name->hashval & 1023];
    }

    for (; scan; scan = scan->next) {
        if (scan->name == name) {
            return scan;
        }
    }

    return NULL;
}

NameSpaceObjectList* CScope_InsertName(NameSpace* nspace, HashNameNode* name) {
    NameSpaceName** nsnptr;
    NameSpaceName* nsname;
    nsname = nspace->is_global ? galloc(sizeof(NameSpaceName)) : lalloc(sizeof(NameSpaceName));

    nsname->name = name;
    nsname->first.next = NULL;
    nsname->first.object = NULL;
    if (nspace->is_hash) {
        nsnptr = &nspace->data.hash[name->hashval & 0x3FF];
        nsname->next = *nsnptr;
        *nsnptr = nsname;
    } else {
        nsname->next = nspace->data.list;
        nspace->data.list = nsname;
    }
    nspace->names++;

    return &nsname->first;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (150)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 56 // b137 asserts
#endif
static NameSpaceObjectList* CScope_AppendName(NameSpace* nspace, HashNameNode* name) {
    NameSpaceName* nsname;
    NameSpaceName* scan;
#if MWCCPSP
    CError_ASSERT(537, !nspace->is_hash);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(369, !nspace->is_hash);
#else
    CError_ASSERT(387, !nspace->is_hash);
#endif
#endif

    if (nspace->is_global) {
        nsname = galloc(sizeof(NameSpaceName));
    } else {
        nsname = lalloc(sizeof(NameSpaceName));
    }

    nsname->next = NULL;
    nsname->name = name;
    nsname->first.next = NULL;
    nsname->first.object = NULL;
    if (nspace->data.list) {
        scan = nspace->data.list;
        while (scan->next) {
            scan = scan->next;
        }
        scan->next = nsname;
    } else {
        nspace->data.list = nsname;
    }
    nspace->names++;

    return &nsname->first;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

static NameSpaceList* CScope_AddNameSpaceToList(NameSpaceList* list, NameSpace* nspace) {
    NameSpaceList* scan;
    NameSpaceList* newlist;
    ClassList* clslist;

#if MWCC_OLD
    for (newlist = list; newlist; newlist = newlist->next) {
        if (newlist->nspace == nspace) {
#else
    for (scan = list; scan; scan = scan->next) {
        if (scan->nspace == nspace) {
#endif
            return list;
        }
    }

    newlist = lalloc(sizeof(NameSpaceList));
    newlist->next = list;
    newlist->nspace = nspace;
    list = newlist;

    if (nspace->theclass) {
        list = CScope_AddNameSpaceToList(list, nspace->parent);
        for (clslist = nspace->theclass->bases; clslist; clslist = clslist->next) {
            list = CScope_AddNameSpaceToList(list, clslist->base->nspace);
        }
    }

    return list;
}

static NameSpaceList* CScope_BuildTypeAssociatedNameSpaceList(NameSpaceList* list, Type* type) {
    FuncArg* arg;

restart:
    switch (type->type) {
        case TYPEVOID:
        case TYPEINT:
        case TYPEFLOAT:
        case TYPESTRUCT:
        case TYPEBITFIELD:
        case TYPETEMPLATE:
        case TYPETEMPLDEPEXPR:
            break;
        case TYPEPOINTER:
        case TYPEARRAY:
            type = TYPE_POINTER(type)->target;
            goto restart;
        case TYPEENUM:
            list = CScope_AddNameSpaceToList(list, TYPE_ENUM(type)->nspace);
            break;
        case TYPEFUNC:
            for (arg = TYPE_FUNC(type)->args; arg; arg = arg->next) {
                if (arg->type) {
                    list = CScope_BuildTypeAssociatedNameSpaceList(list, arg->type);
                }
            }
            type = TYPE_FUNC(type)->functype;
            goto restart;
        case TYPEMEMBERPOINTER:
            list = CScope_BuildTypeAssociatedNameSpaceList(list, TYPE_MEMBER_POINTER(type)->ty1);
            type = TYPE_MEMBER_POINTER(type)->ty2;
            if (!IS_TYPE_CLASS(type)) {
                break;
            }
        case TYPECLASS:
            list = CScope_AddNameSpaceToList(list, TYPE_CLASS(type)->nspace);
            break;
        default:
#if OLD_IS(OLD_233)
            CError_FATAL(476);
#else
            CError_FATAL(494);
#endif
    }

    return list;
}

static NameSpaceList* CScope_BuildAssociatedNameSpaceList(ENodeList* enodeList) {
    NameSpaceList* nslist = NULL;
    while (enodeList) {
        nslist = CScope_BuildTypeAssociatedNameSpaceList(nslist, enodeList->node->rtype);
        enodeList = enodeList->next;
    }
    return nslist;
}

static Boolean CScope_IsSameObject(Object* a, Object* b) {
    if (a == b) {
        return TRUE;
    }
    return (a->nspace == b->nspace) && (a->name == b->name) && is_typesame(a->type, b->type);
}

NameSpaceObjectList* CScope_ArgumentDependentNameLookup(
    NameSpaceObjectList* list, HashNameNode* name, ENodeList* argNodes, Boolean skipMethods
) {
    NameSpaceList* scan;
    NameSpaceObjectList* iscan;
    NameSpaceObjectList* iiscan;
    NameSpaceObjectList* newlist;

    for (scan = CScope_BuildAssociatedNameSpaceList(argNodes); scan; scan = scan->next) {
        for (iscan = CScope_FindQualName(scan->nspace, name); iscan; iscan = iscan->next) {
            if (iscan->object->otype != OT_OBJECT) {
                continue;
            }
            if (!IS_TYPE_FUNC(OBJECT(iscan->object)->type)) {
                continue;
            }
            if (skipMethods && (TYPE_FUNC(OBJECT(iscan->object)->type)->flags & FUNC_METHOD)) {
                continue;
            }

            for (iiscan = list; iiscan; iiscan = iiscan->next) {
                if (iiscan->object->otype == OT_OBJECT &&
                    CScope_IsSameObject(OBJECT(iiscan->object), OBJECT(iscan->object))) {
                    break;
                }
            }

            if (!iiscan) {
                newlist = lalloc(sizeof(NameSpaceObjectList));
                newlist->object = iscan->object;
                newlist->next = list;
                list = newlist;
            }
        }
    }

    return list;
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 2 // b137 asserts
#endif
NameSpace* CScope_NewHashNameSpace(HashNameNode* name) {
    NameSpace* nspace;
    void* buffer;

    buffer = galloc(0x400 * sizeof(void*));
    memclrw(buffer, 0x400 * sizeof(void*));
    nspace = galloc(sizeof(NameSpace));
    memclrw(nspace, sizeof(NameSpace));
    nspace->name = name;
    nspace->data.hash = buffer;
    nspace->is_hash = TRUE;
    nspace->is_global = TRUE;
    return nspace;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 2 // b137 asserts
#endif
NameSpace* CScope_NewListNameSpace(HashNameNode* name, Boolean is_global) {
    NameSpace* nspace;
    if (is_global) {
        nspace = galloc(sizeof(NameSpace));
        memclrw(nspace, sizeof(NameSpace));
    } else {
        nspace = lalloc(sizeof(NameSpace));
        memclrw(nspace, sizeof(NameSpace));
    }
    nspace->name = name;
    nspace->is_hash = FALSE;
    nspace->is_global = is_global;
    return nspace;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

NameSpace* CScope_FindNonClassNonFunctionNS(NameSpace* nspace) {
    while (nspace) {
#if MWCC_PS2_SHARED
        if (nspace->theclass == NULL && !nspace->is_templ) {
#else
        if (!nspace->theclass && !nspace->is_templ) {
#endif
            return nspace;
        }
        nspace = nspace->parent;
    }
    return cscope_root;
}

NameSpace* CScope_FindGlobalNS(NameSpace* nspace) {
    while (nspace) {
        if (nspace->name && !nspace->theclass && nspace->is_global) {
            return nspace;
        }
        nspace = nspace->parent;
    }
    return cscope_root;
}

Boolean CScope_IsStdNameSpace(NameSpace* nspace) {
    return nspace &&
        !nspace->theclass &&
        (nspace->parent == cscope_root) &&
        nspace->name &&
        !strcmp(nspace->name->name, "std");
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (202)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 61 // b137 asserts
#endif
Boolean CScope_IsEmptyNameSpace(NameSpace* nspace) {
#if MWCCPSP
    CError_ASSERT(866, !nspace->is_hash);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(646, !nspace->is_hash);
#else
    CError_ASSERT(664, !nspace->is_hash);
#endif
#endif
    return nspace->data.list == NULL;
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
#define CError_B52_SHIFT (202)
#endif
void CScope_MergeNameSpace(NameSpace* dst, NameSpace* src) {
    NameSpaceName* nsname;

#if MWCCPSP
    CError_ASSERT(880, !dst->is_hash && !src->is_hash);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(660, !dst->is_hash && !src->is_hash);
#else
    CError_ASSERT(678, !dst->is_hash && !src->is_hash);
#endif
#endif

    if ((nsname = dst->data.list)) {
        while (nsname->next) {
            nsname = nsname->next;
        }
        nsname->next = src->data.list;
    } else {
        dst->data.list = src->data.list;
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (202)
#endif
void CScope_AddObject(NameSpace* nspace, HashNameNode* name, ObjBase* obj) {
    UInt8 otype;
    NameSpaceObjectList* scan;
    NameSpaceObjectList* objlist;
    NameSpaceObjectList* newlist;
    Boolean isFunction;
    Boolean isExistingFunction;

    objlist = CScope_FindQualName(nspace, name);
    if ((scan = objlist)) {
        newlist = nspace->is_global ? (NameSpaceObjectList*)galloc(sizeof(NameSpaceObjectList))
                                    : (NameSpaceObjectList*)lalloc(sizeof(NameSpaceObjectList));
        if ((otype = obj->otype) == OT_NAMESPACE || objlist->object->otype == OT_NAMESPACE) {
            CError_Error(ERR_ILLEGAL_NAME_OVERLOADING);
            return;
        }
        if (otype == OT_TYPETAG) {
            do {
                if (scan->object->otype == OT_TYPETAG) {
                    CError_Error(ERR_ILLEGAL_NAME_OVERLOADING);
                    return;
                }
                if (copts.cplusplus &&
                    scan->object->otype == OT_TYPE &&
                    !is_typesame(OBJ_TYPE_TAG(obj)->type, OBJ_TYPE(scan->object)->type)) {
                    CError_Error(ERR_TYPENAME_REDEFINED);
                    return;
                }
                if (!scan->next) {
                    scan->next = newlist;
                    newlist->next = NULL;
                    newlist->object = obj;
                    return;
                }
                scan = scan->next;
            } while (1);
        }
        if (objlist->object->otype == OT_TYPETAG) {
            if (copts.cplusplus &&
                otype == OT_TYPE &&
                !is_typesame(OBJ_TYPE(obj)->type, OBJ_TYPE_TAG(objlist->object)->type)) {
                CError_Error(ERR_TYPENAME_REDEFINED);
                return;
            }
#if MWCCPSP
            CError_ASSERT(941, !objlist->next);
#else
            CError_ASSERT(739, !objlist->next);
#endif
            newlist->object = objlist->object;
            newlist->next = NULL;
            objlist->object = obj;
            objlist->next = newlist;
            goto done;
        }
#if MWCCPS2 // b210: a using-declaration object (sclass TK_USING) overloads like a function
        if (!copts.cplusplus ||
            !(isFunction = otype == OT_OBJECT &&
                  (IS_TYPE_FUNC(OBJECT(obj)->type) || OBJECT(obj)->sclass == TK_USING))) {
#else
        if (!copts.cplusplus ||
            !(isFunction = otype == OT_OBJECT && IS_TYPE_FUNC(OBJECT(obj)->type))) {
#endif
            CError_Error(ERR_ILLEGAL_NAME_OVERLOADING);
            return;
        }

        do {
            if (scan->object->otype == OT_TYPETAG) {
                scan->next = galloc(sizeof(NameSpaceObjectList));
                scan->next->next = NULL;
                scan->next->object = scan->object;
                scan->object = obj;
                return;
            }

#if MWCCPS2
            isExistingFunction = OBJECT(scan->object)->otype == OT_OBJECT &&
                (IS_TYPE_FUNC(OBJECT(scan->object)->type) ||
                 OBJECT(scan->object)->sclass == TK_USING);
#else
            isExistingFunction = OBJECT(scan->object)->otype == OT_OBJECT &&
                IS_TYPE_FUNC(OBJECT(scan->object)->type);
#endif
            if (!isExistingFunction) {
                CError_Error(ERR_ILLEGAL_NAME_OVERLOADING);
                return;
            }

            if (!scan->next) {
                scan->next = galloc(sizeof(NameSpaceObjectList));
                scan->next->next = NULL;
                scan->next->object = obj;
                return;
            }

            scan = scan->next;
        } while (1);
    } else if (nspace->theclass && TYPE_CLASS(nspace->theclass)->flags & CLASS_IS_TEMPL_ANY) {
        CScope_AppendName(nspace, name)->object = obj;
    } else {
        CScope_InsertName(nspace, name)->object = obj;
    }
done:;
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

void CScope_AddGlobalObject(Object* obj) {
    obj->nspace = cscope_root;
    CScope_AddObject(cscope_root, obj->name, OBJ_BASE(obj));
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 2 // b137 asserts
#endif
NameSpaceLookupList* CScope_BuildNameSpaceLookupList(NameSpace* nspace) {
    NameSpaceLookupList* lookup;
    NameSpaceList list;
    NameSpaceList* current2;
    NameSpaceList* current3;
    NameSpaceList* newlist;
    NameSpaceLookupList* currentL;
    NameSpaceList* current;
    NameSpace* currentNS;

    lookup = lalloc(sizeof(NameSpaceLookupList));
    memclrw(lookup, sizeof(NameSpaceLookupList));
    lookup->nspace = nspace;

    if (nspace->parent) {
        lookup->next = CScope_BuildNameSpaceLookupList(nspace->parent);
    }

    if (nspace->usings) {
        list.nspace = nspace;
        list.next = NULL;
        for (current2 = &list; current2; current2 = current2->next) {
            for (current = current2->nspace->usings; current; current = current->next) {
                for (current3 = &list; current3; current3 = current3->next) {
                    if (current3->nspace == current->nspace) {
                        break;
                    }
                }
                if (!current3) {
                    newlist = lalloc(sizeof(NameSpaceList));
                    newlist->nspace = current->nspace;
                    newlist->next = current2->next;
                    current2->next = newlist;
                }
            }
        }

        for (current = list.next; current; current = current->next) {
            for (currentL = lookup; currentL; currentL = currentL->next) {
                for (currentNS = current->nspace; currentNS; currentNS = currentNS->parent) {
                    if (currentL->nspace == currentNS) {
                        goto foundIt;
                    }
                }
            }
#if MWCCPSP || MWCC_OLD_LATE
            CError_FATAL(138);
#else
#if OLD_IS(OLD_233)
            CError_FATAL(835);
#else
            CError_FATAL(853);
#endif
#endif
foundIt:
            for (current2 = currentL->namespaces; current2; current2 = current2->next) {
                if (current2->nspace == current->nspace) {
                    break;
                }
            }
            if (!current2) {
                newlist = lalloc(sizeof(NameSpaceList));
                newlist->nspace = current->nspace;
                newlist->next = currentL->namespaces;
                currentL->namespaces = newlist;
            }
        }
    }

    return lookup;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

static Boolean CScope_IsInLookup(NameSpaceLookupList* list, NameSpace* nspace) {
    NameSpaceList* iscan;

    for (; list; list = list->next) {
        if (list->nspace == nspace) {
            return TRUE;
        }
        for (iscan = list->namespaces; iscan; iscan = iscan->next) {
            if (iscan->nspace == nspace) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

static NameSpaceLookupList* CScope_BuildNameSpaceMemberLookupList(NameSpace* nspace) {
    NameSpaceLookupList list;
    NameSpaceLookupList* current;
    NameSpaceList* scan;
    NameSpaceList* oscan;
    NameSpaceList* newlist;

    list.nspace = nspace;
    list.namespaces = NULL;
    list.next = NULL;

    for (current = &list; current; current = current->next) {
        if (current->nspace) {
            for (scan = current->nspace->usings; scan; scan = scan->next) {
                if (!CScope_IsInLookup(&list, scan->nspace)) {
                    if (!current->next) {
                        current->next = lalloc(sizeof(NameSpaceLookupList));
                        current->next->nspace = NULL;
                        current->next->namespaces = NULL;
                        current->next->next = NULL;
                    }
                    newlist = lalloc(sizeof(NameSpaceList));
                    newlist->nspace = scan->nspace;
                    newlist->next = current->next->namespaces;
                    current->next->namespaces = newlist;
                }
            }
        }

        for (oscan = current->namespaces; oscan; oscan = oscan->next) {
            for (scan = oscan->nspace->usings; scan; scan = scan->next) {
                if (!CScope_IsInLookup(&list, scan->nspace)) {
                    if (!current->next) {
                        current->next = lalloc(sizeof(NameSpaceLookupList));
                        current->next->nspace = NULL;
                        current->next->namespaces = NULL;
                        current->next->next = NULL;
                    }
                    newlist = lalloc(sizeof(NameSpaceList));
                    newlist->nspace = scan->nspace;
                    newlist->next = current->next->namespaces;
                    current->next->namespaces = newlist;
                }
            }
        }
    }

    return list.next;
}

#if MWCCPSP
// 3.0.1 (0x4ED0D0): the copy can be made in the global heap (CInline's
// enode_globalcopy)
NameSpaceObjectList* CScope_CopyNameSpaceObjectList(NameSpaceObjectList* list, Boolean global) {
    NameSpaceObjectList *current, *first;

#if MWCC_PS2_SHARED
    current = first =
        global ? galloc(sizeof(NameSpaceObjectList)) : lalloc(sizeof(NameSpaceObjectList));
#else
    first = current =
        global ? galloc(sizeof(NameSpaceObjectList)) : lalloc(sizeof(NameSpaceObjectList));
#endif
    do {
        current->object = list->object;
        list = list->next;
        if (!list) {
            current->next = NULL;
            break;
        } else {
            current->next =
                global ? galloc(sizeof(NameSpaceObjectList)) : lalloc(sizeof(NameSpaceObjectList));
            current = current->next;
        }
    } while (1);

    return first;
}
#else
static NameSpaceObjectList* CScope_CopyNameSpaceObjectList(NameSpaceObjectList* list) {
    NameSpaceObjectList *first, *current;

    first = current = lalloc(sizeof(NameSpaceObjectList));
    do {
        current->object = list->object;
        list = list->next;
        if (!list) {
            current->next = NULL;
            break;
        } else {
            current->next = lalloc(sizeof(NameSpaceObjectList));
            current = current->next;
        }
    } while (1);

    return first;
}
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (91)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -655 // b137 asserts
#endif
static NameSpace* CScope_ExtractNameSpace(NameSpaceObjectList* list, Boolean* fail) {
    Type* type;

restart:
    if (!list) {
        return NULL;
    }

    switch (list->object->otype) {
        case OT_TYPE:
            type = OBJ_TYPE(list->object)->type;
            break;
        case OT_TYPETAG:
            type = OBJ_TYPE_TAG(list->object)->type;
            break;
        case OT_NAMESPACE:
            return OBJ_NAMESPACE(list->object)->nspace;
        default:
#if MWCCPSP
            CError_FATAL(1143);
#else
#if OLD_IS(OLD_233)
            CError_FATAL(1032);
#else
            CError_FATAL(1052);
#endif
#endif
            break;
        case OT_ENUMCONST:
        case OT_MEMBERVAR:
        case OT_OBJECT:
            list = list->next;
            goto restart;
    }

    if (!IS_TYPE_CLASS(type)) {
        if (IS_TYPE_TEMPLATE(type)) {
            return NULL;
        }
        CError_Error(ERR_ILLEGAL_NAMESPACE);
        if (fail) {
            *fail = TRUE;
        }
        return NULL;
    } else {
        return TYPE_CLASS(type)->nspace;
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

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 274 // b137 asserts
#endif
static BClassList* CScope_RecFindClassMember(NameResult* result, TypeClass* tclass, SInt32 offset) {
    Boolean fail;
    NameSpace* nspace;
    NameSpaceObjectList* list;
    TypeClass* bestClass;
    ClassList* base;
    BClassList* bestBase;
    BClassList* n;
    BClassList* candidate;
    SInt32 thisoffset;
    BClassList* newlist;

    if ((list = CScope_FindName(tclass->nspace, cscope_name))) {
        if (cscope_foundclass) {
#if MWCCPSP
            if (CClass_ClassDominates(cscope_mostderived, cscope_foundclass, tclass)) {
#else
            if (CClass_ClassDominates(cscope_foundclass, tclass)) {
#endif
                return NULL;
            }
#if MWCCPSP
            if (CClass_ClassDominates(cscope_mostderived, tclass, cscope_foundclass)) {
#else
            if (CClass_ClassDominates(tclass, cscope_foundclass)) {
#endif
                cscope_foundclass = NULL;
            }
        }

        switch (cscope_lookuptype) {
            case Lookup_NameSpace:
                fail = FALSE;
                if ((nspace = CScope_ExtractNameSpace(list, &fail))) {
                    if (cscope_foundclass) {
                        if (cscope_foundclass != tclass) {
                            CScope_AmbigNameError(
                                cscope_foundclass->nspace, tclass->nspace, cscope_name
                            );
                            return NULL;
                        }
                        if (cscope_foundclassoffset != offset) {
                            cscope_isambig = TRUE;
                        }
                        return NULL;
                    }

                    cscope_foundclass = tclass;
                    cscope_foundclassoffset = offset;
                    result->nspace = nspace;

                    newlist = lalloc(sizeof(BClassList));
                    newlist->next = NULL;
                    newlist->type = TYPE(tclass);
                    return newlist;
                }

                if (fail) {
                    return NULL;
                }
                break;
            case Lookup_Object:
                if (cscope_foundclass) {
                    if (list->object->otype == OT_TYPETAG &&
                        result->objects->object->otype == OT_TYPETAG &&
                        IS_TYPE_CLASS(OBJ_TYPE_TAG(list->object)->type) &&
                        IS_TYPE_CLASS(OBJ_TYPE_TAG(result->objects->object)->type) &&
                        (TYPE_CLASS(OBJ_TYPE_TAG(list->object)->type)->flags &
                         CLASS_IS_TEMPL_INST) &&
                        (TYPE_CLASS(OBJ_TYPE_TAG(result->objects->object)->type)->flags &
                         CLASS_IS_TEMPL_INST) &&
                        TEMPL_CLASS_INST(OBJ_TYPE_TAG(list->object)->type)->templ ==
                            TEMPL_CLASS_INST(OBJ_TYPE_TAG(result->objects->object)->type)->templ) {
                        cscope_foundtemplate =
                            TEMPL_CLASS_INST(OBJ_TYPE_TAG(result->objects->object)->type)->templ;
                    } else {
                        if (cscope_foundclass != tclass) {
                            CScope_AmbigNameError(
                                cscope_foundclass->nspace, tclass->nspace, cscope_name
                            );
                            return NULL;
                        }
                        if (cscope_foundclassoffset != offset) {
                            cscope_isambig = TRUE;
                            return NULL;
                        }
                    }
                }

                cscope_foundclass = tclass;
                cscope_foundclassoffset = offset;
                result->objects = list;
                newlist = lalloc(sizeof(BClassList));
                newlist->next = NULL;
                newlist->type = TYPE(tclass);
                return newlist;
            case Lookup_Tag:
                for (; list; list = list->next) {
                    if (list->object->otype == OT_TYPETAG) {
                        if (cscope_foundclass) {
                            if (cscope_foundclass != tclass) {
                                CScope_AmbigNameError(
                                    cscope_foundclass->nspace, tclass->nspace, cscope_name
                                );
                                return NULL;
                            }
                            if (cscope_foundclassoffset != offset) {
                                cscope_isambig = TRUE;
                            }
                            return NULL;
                        }

                        cscope_foundclass = tclass;
                        cscope_foundclassoffset = offset;
                        result->type = OBJ_TYPE_TAG(list->object)->type;
                        newlist = lalloc(sizeof(BClassList));
                        newlist->next = NULL;
                        newlist->type = TYPE(tclass);
                        return newlist;
                    }
                }
                break;
#if MWCCPSP
            case Lookup_Type:
                for (; list; list = list->next) {
                    if (list->object->otype == OT_TYPE || list->object->otype == OT_TYPETAG) {
                        if (cscope_foundclass) {
                            if (cscope_foundclass != tclass) {
                                CScope_AmbigNameError(
                                    cscope_foundclass->nspace, tclass->nspace, cscope_name
                                );
                                return NULL;
                            }
                            if (cscope_foundclassoffset != offset) {
                                cscope_isambig = TRUE;
                            }
                            return NULL;
                        }

                        cscope_foundclass = tclass;
                        cscope_foundclassoffset = offset;
                        result->type = OBJ_TYPE_TAG(list->object)->type;
                        newlist = lalloc(sizeof(BClassList));
                        newlist->next = NULL;
                        newlist->type = TYPE(tclass);
                        return newlist;
                    }
                }
                break;
#endif
            default:
#if OLD_IS(OLD_233)
                CError_FATAL(1182);
#else
                CError_FATAL(1202);
#endif
        }
    }

    for (base = tclass->bases, bestBase = NULL; base; base = base->next) {
        thisoffset = base->is_virtual ? CClass_VirtualBaseOffset(cscope_mostderived, base->base)
                                      : offset + base->offset;
        if ((candidate = CScope_RecFindClassMember(result, base->base, thisoffset))) {
            n = lalloc(sizeof(BClassList));
            n->next = candidate;
            n->type = TYPE(tclass);
            if (bestBase && bestClass == cscope_foundclass) {
                if (CClass_IsMoreAccessiblePath(n, bestBase)) {
                    bestBase = n;
                }
            } else {
                bestClass = cscope_foundclass;
                bestBase = n;
            }
        }
    }

    return bestBase;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

static Boolean CScope_FindClassMember(
    NameResult* result, NameSpace* nspace, HashNameNode* name, ELookupType lookupType
) {
    BClassList* bcl;
    BClassList* scan;

    cscope_mostderived = nspace->theclass;
    cscope_foundclass = NULL;
    cscope_foundtemplate = NULL;
    cscope_name = name;
    cscope_lookuptype = lookupType;
    cscope_isambig = FALSE;

    if ((bcl = CScope_RecFindClassMember(result, cscope_mostderived, 0))) {
#if MWCCPSP
#if MWCCPSP_NATIVE
        if ((scan = result->path)) {
            while (scan->next) {
                scan = scan->next;
            }
            if (TYPE_CLASS(scan->type) != cscope_mostderived) {
                scan->next = bcl;
            } else {
                scan->next = bcl->next;
            }
        } else {
            result->path = bcl;
        }
#endif
        // 3.0.1 keeps the ends of the path: the most derived class and the
        // class the member is in
        result->basePath = (BClassList*)cscope_mostderived;
        while ((scan = bcl->next)) {
            bcl = scan;
        }
        result->memberclass = TYPE_CLASS(bcl->type);
        if (cscope_isambig) {
            result->isambig = TRUE;
        }
        return TRUE;
#else
        if (cscope_foundtemplate) {
            return TRUE;
        }

        if ((scan = result->basePath)) {
            while (scan->next) {
                scan = scan->next;
            }
            if (TYPE_CLASS(scan->type) != cscope_mostderived) {
                scan->next = bcl;
            } else {
                scan->next = bcl->next;
            }
        } else {
            result->basePath = bcl;
        }

        if (cscope_isambig) {
            result->isambig = TRUE;
        }
        return TRUE;
#endif
    } else {
        return FALSE;
    }
}

static BClassList* CScope_GetAccessPathRec(TypeClass* src, TypeClass* dest, SInt32 offset) {
    BClassList* list;
    ClassList* base;
    BClassList* best;
#if MWCC_OLD
    BClassList* b69_dead;
#endif

    if (src == dest) {
        if (cscope_foundclass && cscope_foundclassoffset != offset) {
            CError_Error(ERR_AMBIGUOUS_ACCESS_CLASS_STRUCT_UNION_MEMBER);
        }

#if MWCC_OLD
        best = lalloc(sizeof(BClassList));
        best->next = NULL;
        best->type = TYPE(src);
#else
        list = lalloc(sizeof(BClassList));
        list->next = NULL;
        list->type = TYPE(src);
#endif
        cscope_foundclass = src;
        cscope_foundclassoffset = offset;
#if MWCC_OLD
        return best;
#else
        return list;
#endif
    }

#if MWCC_OLD
    for (base = src->bases, b69_dead = best = NULL; base; base = base->next) {
#else
    for (base = src->bases, best = NULL; base; base = base->next) {
#endif
        if ((list = CScope_GetAccessPathRec(
                 base->base,
                 dest,
                 base->is_virtual ? CClass_VirtualBaseOffset(cscope_mostderived, base->base)
                                  : (offset + base->offset)
             ))) {
            best = list;
        }
    }

    if (best) {
        list = lalloc(sizeof(BClassList));
        list->next = best;
        list->type = TYPE(src);
        return list;
    }

    return NULL;
}

static BClassList* CScope_GetAccessPath(TypeClass* src, TypeClass* dest) {
    cscope_mostderived = src;
    cscope_foundclass = NULL;
    return CScope_GetAccessPathRec(src, dest, 0);
}

static NameSpace* CScope_FindLookupNameSpace(
    CScopeNSIterator* iterator, NameSpaceLookupList* lookup, HashNameNode* name
) {
    NameSpaceObjectList* list;
    NameSpaceList* scan;
    NameSpace* retnspace = NULL;
    NameSpace* candidate;
    Boolean fail = FALSE;

    if (lookup->nspace->theclass) {
        if (CScope_FindClassMember(iterator->result, lookup->nspace, name, Lookup_NameSpace)) {
            retnspace = iterator->result->nspace;
            iterator->result->nspace = NULL;
            return retnspace;
        } else {
            return NULL;
        }
    }

    if ((list = CScope_FindName(lookup->nspace, name))) {
        fail = FALSE;
        retnspace = CScope_ExtractNameSpace(list, &fail);
        if (fail) {
            return NULL;
        }
    }

    for (scan = lookup->namespaces; scan; scan = scan->next) {
        fail = FALSE;
        if ((list = CScope_FindName(scan->nspace, name)) &&
            (candidate = CScope_ExtractNameSpace(list, &fail))) {
            if (retnspace) {
                if (retnspace != candidate) {
                    CScope_AmbigNameError(retnspace, candidate, NULL);
                }
            } else {
                retnspace = candidate;
            }
        }
        if (fail) {
            return NULL;
        }
    }

    return retnspace;
}

static NameSpaceObjectList* CScope_FindLookupName(
    NameSpaceLookupList* list, HashNameNode* name, NameSpace** foundnspace
) {
    NameSpaceName* scanname;
    NameSpaceObjectList* found;
    NameSpaceObjectList* result;
    NameSpaceList* scan;
    NameSpace* resultnspace;
    Boolean copied;
    NameSpaceObjectList* check;
    NameSpaceObjectList* cand;
    NameSpaceObjectList* scanOL;
    NameSpaceObjectList* newlist;

    if (list->nspace) {
        for (scanname = list->nspace->tparams; scanname; scanname = scanname->next) {
            if (scanname->name == name) {
                return &scanname->first;
            }
        }

        if ((found = CScope_FindName(list->nspace, name))) {
            result = found;
            resultnspace = list->nspace;
        } else {
            result = NULL;
            resultnspace = NULL;
        }
    } else {
        result = NULL;
        resultnspace = NULL;
    }

    copied = FALSE;
    for (scan = list->namespaces; scan; scan = scan->next) {
        if ((found = CScope_FindName(scan->nspace, name))) {
            if (result) {
                for (cand = found; cand; cand = cand->next) {
                    for (check = result; check; check = check->next) {
                        if (check->object == cand->object) {
                            break;
                        }
                        if (check->object->otype == cand->object->otype) {
                            switch (check->object->otype) {
                                case OT_TYPE:
                                    if ((OBJ_TYPE(check->object)->type ==
                                         OBJ_TYPE(cand->object)->type) &&
                                        (OBJ_TYPE(check->object)->qual ==
                                         OBJ_TYPE(cand->object)->qual)) {
                                        goto break1;
                                    }
                                    break;
                                case OT_TYPETAG:
                                    if (OBJ_TYPE_TAG(check->object)->type ==
                                        OBJ_TYPE_TAG(cand->object)->type) {
                                        goto break1;
                                    }
                                    break;
                                case OT_ENUMCONST:
                                    if (OBJ_ENUM_CONST(check->object)->type ==
                                        OBJ_ENUM_CONST(cand->object)->type) {
                                        goto break1;
                                    }
                                    break;
                                case OT_OBJECT:
                                    if (OBJECT(check->object)->datatype == DALIAS) {
                                        if (OBJECT(cand->object)->datatype == DALIAS) {
                                            if (OBJECT(check->object)->u.alias.object ==
                                                OBJECT(cand->object)->u.alias.object) {
                                                goto break1;
                                            }
                                        } else {
                                            if (OBJECT(check->object)->u.alias.object ==
                                                OBJECT(cand->object)) {
                                                goto break1;
                                            }
                                        }
                                    } else {
                                        if ((OBJECT(cand->object)->datatype == DALIAS) &&
                                            OBJECT(check->object) ==
                                                OBJECT(cand->object)->u.alias.object) {
                                            goto break1;
                                        }
                                    }
                                    break;
                            }
                        }
                    }
break1:
                    if (!check) {
                        if (!copied) {
#if MWCCPSP
                            result = CScope_CopyNameSpaceObjectList(result, FALSE);
#else
                            result = CScope_CopyNameSpaceObjectList(result);
#endif
                            copied = TRUE;
                        }
                        if (CScope_ObjectIsFunction(OBJECT(cand->object))) {
                            for (scanOL = result; scanOL; scanOL = scanOL->next) {
                                if (!CScope_ObjectIsFunction(OBJECT(scanOL->object))) {
                                    if (scanOL->object->otype != OT_TYPETAG) {
                                        CScope_AmbigNameError(resultnspace, scan->nspace, name);
                                        break;
                                    }
                                }
                            }
                        } else if (cand->object->otype == OT_TYPETAG) {
                            for (scanOL = result; scanOL; scanOL = scanOL->next) {
                                if (scanOL->object->otype == OT_TYPETAG) {
                                    CScope_AmbigNameError(resultnspace, scan->nspace, name);
                                    break;
                                }
                            }
                        } else {
                            for (scanOL = result; scanOL; scanOL = scanOL->next) {
                                if (scanOL->object->otype != OT_TYPETAG) {
                                    CScope_AmbigNameError(resultnspace, scan->nspace, name);
                                    break;
                                }
                            }
                        }

                        if (!scanOL) {
                            newlist = lalloc(sizeof(NameSpaceObjectList));
                            newlist->object = cand->object;
                            newlist->next = result;
                            result = newlist;
                        }
                    }
                }
            } else {
                result = found;
                resultnspace = scan->nspace;
            }
        }
    }

    if (foundnspace) {
        *foundnspace = resultnspace;
    }
    return result;
}

static NameSpaceObjectList* CScope_NSIteratorFind(CScopeNSIterator* iterator, HashNameNode* name) {
    NameSpaceObjectList* list;

    if (iterator->lookup) {
        if (iterator->lookup->namespaces) {
            return CScope_FindLookupName(iterator->lookup, name, NULL);
        }
        if (iterator->lookup->nspace->theclass) {
            if (CScope_FindClassMember(
                    iterator->result, iterator->lookup->nspace, name, Lookup_Object
                )) {
                list = iterator->result->objects;
                iterator->result->objects = NULL;
                return list;
            } else {
                return NULL;
            }
        }

        if ((list = CScope_FindName(iterator->lookup->nspace, name))) {
            return list;
        }
    } else {
        if (iterator->nspace->theclass) {
            if (CScope_FindClassMember(iterator->result, iterator->nspace, name, Lookup_Object)) {
                list = iterator->result->objects;
                iterator->result->objects = NULL;
                return list;
            } else {
                return NULL;
            }
        }

        if ((list = CScope_FindName(iterator->nspace, name))) {
            return list;
        }
    }

    return NULL;
}

static NameSpaceObjectList* CScope_NSIteratorNonClassFind(
    CScopeNSIterator* iterator, HashNameNode* name
) {
    NameSpaceObjectList* list;

    if (iterator->lookup) {
        if (iterator->lookup->namespaces) {
            return CScope_FindLookupName(iterator->lookup, name, NULL);
        }
        if (iterator->lookup->nspace->theclass) {
            return NULL;
        }
        if ((list = CScope_FindName(iterator->lookup->nspace, name))) {
            return list;
        }
    } else {
        if (iterator->nspace->theclass) {
            return NULL;
        }
        if ((list = CScope_FindName(iterator->nspace, name))) {
            return list;
        }
    }

    return NULL;
}

static NameSpace* CScope_NSIteratorFindNameSpace(CScopeNSIterator* iterator, HashNameNode* name) {
    NameSpace* nspace;
    NameSpaceObjectList* list;

    if (iterator->lookup) {
        if (iterator->lookup->namespaces) {
            return CScope_FindLookupNameSpace(iterator, iterator->lookup, name);
        }
        if (iterator->lookup->nspace->theclass) {
            if (CScope_FindClassMember(
                    iterator->result, iterator->lookup->nspace, name, Lookup_NameSpace
                )) {
                nspace = iterator->result->nspace;
                iterator->result->nspace = NULL;
                return nspace;
            } else {
                return NULL;
            }
        }

        if ((list = CScope_FindName(iterator->lookup->nspace, name))) {
            return CScope_ExtractNameSpace(list, NULL);
        }
    } else {
        if (iterator->nspace->theclass) {
            if (CScope_FindClassMember(
                    iterator->result, iterator->nspace, name, Lookup_NameSpace
                )) {
                nspace = iterator->result->nspace;
                iterator->result->nspace = NULL;
                return nspace;
            } else {
                return NULL;
            }
        }

        if ((list = CScope_FindName(iterator->nspace, name))) {
            return CScope_ExtractNameSpace(list, NULL);
        }
    }

    return NULL;
}

static Boolean CScope_SetupParseNameResult(
    NameResult* result, NameSpaceObjectList* list, HashNameNode* name
) {
    if (!list->next || list->next->object->otype == OT_TYPETAG) {
        switch (list->object->otype) {
            case OT_NAMESPACE:
                CError_Error(ERR_ILLEGAL_USE_NAMESPACE_NAME);
                return FALSE;
            case OT_TYPE:
                result->type = OBJ_TYPE(list->object)->type;
                result->qual = OBJ_TYPE(list->object)->qual;
                result->object = list->object;
                result->name = name;
#if MWCCPSP
                result->access = list->object->access;
#endif
                result->is_type = TRUE;
                break;
            case OT_TYPETAG:
                result->type = OBJ_TYPE_TAG(list->object)->type;
                result->qual = 0;
                result->object = list->object;
                result->name = name;
#if MWCCPSP
                result->access = list->object->access;
#endif
                result->is_type = TRUE;
                break;
            default:
                result->object = list->object;
#if MWCCPSP
                result->objects = list;
#endif
        }
    } else {
        result->objects = list;
    }

    return TRUE;
}

Boolean CScope_FindQualifiedClassMember(NameResult* result, TypeClass* tclass, HashNameNode* name) {
    NameSpaceObjectList* list;

    memclrw(result, sizeof(NameResult));
    CDecl_CompleteType(TYPE(tclass));

    if (CScope_FindClassMember(result, tclass->nspace, name, Lookup_Object)) {
        list = result->objects;
        CError_ASSERT(1780, list);
        result->objects = NULL;

        if (CScope_SetupParseNameResult(result, list, name) && !result->type) {
            return TRUE;
        } else {
            CError_Error(ERR_ILLEGAL_USE_TEMPLATE_ARGUMENT_DEPENDENT_TYPE, name->name);
        }
    }

    return FALSE;
}

static NameSpace* CScope_FindQualifiedNameSpace(
    NameResult* result, NameSpace* nspace, HashNameNode* name
) {
    NameSpaceObjectList* list;
    NameSpace* cand;
    NameSpace* found;
    NameSpaceList* scan;
    NameSpaceLookupList* lookup;
    Boolean fail = FALSE;

    if (nspace->theclass) {
        if (CScope_FindClassMember(result, nspace, name, Lookup_NameSpace)) {
            nspace = result->nspace;
            result->nspace = NULL;
            return nspace;
        } else {
            return NULL;
        }
    }

    if ((list = CScope_FindQualName(nspace, name)) && CScope_ExtractNameSpace(list, &fail)) {
        return nspace;
    }

    if (!fail && nspace->usings) {
        found = NULL;
        for (lookup = CScope_BuildNameSpaceMemberLookupList(nspace); lookup;
             lookup = lookup->next) {
            for (scan = lookup->namespaces; scan; scan = scan->next) {
                if ((list = CScope_FindQualName(scan->nspace, name)) &&
                    (cand = CScope_ExtractNameSpace(list, &fail))) {
                    if (found && cand != found) {
                        CScope_AmbigNameError(found, cand, NULL);
                    }
                    found = cand;
                }

                if (fail) {
                    return NULL;
                }
            }

            if (found) {
                return found;
            }
        }
    }

    return NULL;
}

static NameSpaceObjectList* CScope_FindQualifiedName(
    NameResult* result, NameSpace* nspace, HashNameNode* name, NameSpace** foundnspace
) {
    NameSpaceObjectList* list;
    NameSpaceLookupList* lookup;

    if (nspace->theclass) {
        CDecl_CompleteType(TYPE(nspace->theclass));
        if (CScope_FindClassMember(result, nspace, name, Lookup_Object)) {
            list = result->objects;
            result->objects = NULL;
            return list;
        } else {
            return NULL;
        }
    }

    if ((list = CScope_FindQualName(nspace, name))) {
        *foundnspace = nspace;
        return list;
    }

    if (nspace->usings) {
        for (lookup = CScope_BuildNameSpaceMemberLookupList(nspace); lookup;
             lookup = lookup->next) {
            if ((list = CScope_FindLookupName(lookup, name, foundnspace))) {
                return list;
            }
        }
    }

    return NULL;
}

static Boolean CScope_FindQualifiedTag(NameResult* result, NameSpace* nspace, HashNameNode* name) {
#if !MWCC_OLD
    NameSpaceObjectList* list;
#endif
    NameSpaceLookupList* lookup;
#if MWCC_OLD
    NameSpaceObjectList* list;
#endif
    Type* best;
    NameSpace* bestnspace;
    NameSpaceList* scan;

    if (nspace->theclass) {
        CDecl_CompleteType(TYPE(nspace->theclass));
        if (CScope_FindClassMember(result, nspace, name, Lookup_Tag)) {
            return TRUE;
        }
        return FALSE;
    }

    if ((list = CScope_FindQualName(nspace, name))) {
        for (; list; list = list->next) {
            if (list->object->otype == OT_TYPETAG) {
                result->type = OBJ_TYPE_TAG(list->object)->type;
                return TRUE;
            }
        }
    }

    if (nspace->usings) {
        best = NULL;
        for (lookup = CScope_BuildNameSpaceMemberLookupList(nspace); lookup;
             lookup = lookup->next) {
            for (scan = lookup->namespaces; scan; scan = scan->next) {
                for (list = CScope_FindQualName(scan->nspace, name); list; list = list->next) {
                    if (list->object->otype == OT_TYPETAG) {
                        if (best && best != OBJ_TYPE_TAG(list->object)->type) {
                            CScope_AmbigNameError(scan->nspace, bestnspace, name);
                        }
                        best = OBJ_TYPE_TAG(list->object)->type;
                        bestnspace = scan->nspace;
                        break;
                    }
                }
            }

            if (best) {
                result->type = best;
                return TRUE;
            }
        }
    }

    return FALSE;
}

#if MWCCPSP
// 3.0.1: CScope_FindQualifiedTag for a tag or a typedef name
static Boolean CScope_FindQualifiedType(NameResult* result, NameSpace* nspace, HashNameNode* name) {
    NameSpaceObjectList* list;
    NameSpaceLookupList* lookup;
    Type* best;
    NameSpace* bestnspace;
    NameSpaceList* scan;

    if (nspace->theclass) {
        CDecl_CompleteType(TYPE(nspace->theclass));
        if (CScope_FindClassMember(result, nspace, name, Lookup_Type)) {
            return TRUE;
        }
        return FALSE;
    }

    if ((list = CScope_FindQualName(nspace, name))) {
        for (; list; list = list->next) {
            if ((list->object->otype == OT_TYPE || list->object->otype == OT_TYPETAG)) {
                result->type = OBJ_TYPE_TAG(list->object)->type;
                return TRUE;
            }
        }
    }

    if (nspace->usings) {
        best = NULL;
        for (lookup = CScope_BuildNameSpaceMemberLookupList(nspace); lookup;
             lookup = lookup->next) {
            for (scan = lookup->namespaces; scan; scan = scan->next) {
                for (list = CScope_FindQualName(scan->nspace, name); list; list = list->next) {
                    if ((list->object->otype == OT_TYPE || list->object->otype == OT_TYPETAG)) {
                        if (best && best != OBJ_TYPE_TAG(list->object)->type) {
                            CScope_AmbigNameError(scan->nspace, bestnspace, name);
                        }
                        best = OBJ_TYPE_TAG(list->object)->type;
                        bestnspace = scan->nspace;
                        break;
                    }
                }
            }

            if (best) {
                result->type = best;
                return TRUE;
            }
        }
    }

    return FALSE;
}
#endif
#if MWCCPSP

#endif
static void CScope_NSIteratorInit(
    CScopeNSIterator* iterator, NameSpace* nspace, NameResult* result
) {
    if (nspace->usings) {
        iterator->nspace = NULL;
        iterator->lookup = CScope_BuildNameSpaceLookupList(nspace);
    } else {
        iterator->nspace = nspace;
        iterator->lookup = NULL;
    }
    iterator->result = result;
}

static Boolean CScope_NSIteratorNext(CScopeNSIterator* iterator) {
    if (iterator->lookup) {
        return (iterator->lookup = iterator->lookup->next) != NULL;
    }
    if (iterator->result->is_qualified) {
        return FALSE;
    }

    if ((iterator->nspace = iterator->nspace->parent)) {
        if (iterator->nspace->usings && !iterator->result->is_qualified) {
            iterator->lookup = CScope_BuildNameSpaceLookupList(iterator->nspace);
            iterator->nspace = NULL;
        }
        return TRUE;
    } else {
        return FALSE;
    }
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
Type* CScope_GetType(NameSpace* nspace, HashNameNode* name, UInt32* qual) {
    CScopeNSIterator iterator;
    NameResult result;
    NameSpaceObjectList* list;

    memclrw(&result, sizeof(result));
    CScope_NSIteratorInit(&iterator, nspace, &result);

    do {
        for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
            if (list->object->otype == OT_TYPETAG) {
                if (qual) {
                    *qual = 0;
                }
                return OBJ_TYPE_TAG(list->object)->type;
            }
            if (list->object->otype == OT_TYPE) {
                if (qual) {
                    *qual = OBJ_TYPE(list->object)->qual;
                }
                return OBJ_TYPE(list->object)->type;
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    return NULL;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
Type* CScope_GetTagType(NameSpace* nspace, HashNameNode* name) {
    CScopeNSIterator iterator;
    NameResult result;
    NameSpaceObjectList* list;

    memclrw(&result, sizeof(result));
    CScope_NSIteratorInit(&iterator, nspace, &result);

    do {
        for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
            if (list->object->otype == OT_TYPETAG) {
                return OBJ_TYPE_TAG(list->object)->type;
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    return NULL;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 162 // b137 asserts
#endif
static Boolean CScope_DependentTemplateMember(
    NameResult* result, TypeTemplDep* ttempldep, Boolean allowOperator, Boolean noTemplateArgs
) {
    SInt32 streamstate;
    short token;
    TypeTemplDep* newtype;
    TypeTemplDep* newtype2;

    CPrep_TokenStreamGetState(&streamstate);
    token = lex();
#if MWCCPSP
    CError_ASSERT(2334, token == TK_COLON_COLON);
#else
    CError_ASSERT(2026, token == TK_COLON_COLON);
#endif

    while (1) {
        token = lex();
        if ((int)token == TK_OPERATOR && allowOperator) {
#if MWCCPSP
            if (!CPARSER_PARSEOPNAME(NULL, TRUE, TRUE)) {
#else
            if (!CParser_ParseOperatorName(NULL, TRUE, TRUE)) {
#endif
                return FALSE;
            }
            newtype = TYPE_TEMPLATE(CDecl_NewTemplDepType(TEMPLDEP_QUALNAME));
            newtype->u.qual.type = ttempldep;
            newtype->u.qual.name = tkidentifier;
            CPrep_TokenStreamSetState(&streamstate);
            lex();
            tk = lex();
            result->type = TYPE(newtype);
            return TRUE;
        }

        if ((int)token == TK_TEMPLATE) {
            if (lex() != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
            }

            CPrep_TokenStreamGetState(&streamstate);
            newtype = TYPE_TEMPLATE(CDecl_NewTemplDepType(TEMPLDEP_QUALNAME));
            newtype->u.qual.type = ttempldep;
            newtype->u.qual.name = tkidentifier;
            if ((token = lex()) != '<') {
                CError_Error(ERR_LESS_EXPECTED);
                return FALSE;
            }
            tk = token;
            ttempldep = newtype;
            newtype = TYPE_TEMPLATE(CDecl_NewTemplDepType(TEMPLDEP_QUALTEMPL));
            newtype->u.qualtempl.type = ttempldep;
            newtype->u.qualtempl.args = CTempl_ParseUncheckTemplArgs(NULL, TRUE);
            CPrep_TokenStreamGetState(&streamstate);
            if (lex() == TK_COLON_COLON) {
                ttempldep = newtype;
                continue;
            } else {
                CPrep_TokenStreamSetState(&streamstate);
                result->type = TYPE(newtype);
                return TRUE;
            }
        }

        if (token == TK_IDENTIFIER) {
            newtype = TYPE_TEMPLATE(CDecl_NewTemplDepType(TEMPLDEP_QUALNAME));
            newtype->u.qual.type = ttempldep;
            newtype->u.qual.name = tkidentifier;
            tk = token;

            CPrep_TokenStreamGetState(&streamstate);
            token = lex();
            tkidentifier = newtype->u.qual.name;
            if (token == TK_COLON_COLON) {
                ttempldep = newtype;
                continue;
            }

            if ((token == '<') && !noTemplateArgs) {
                tk = token;
                newtype2 = newtype;
                newtype = TYPE_TEMPLATE(CDecl_NewTemplDepType(TEMPLDEP_QUALTEMPL));
                newtype->u.qualtempl.type = newtype2;
                newtype->u.qualtempl.args = CTempl_ParseUncheckTemplArgs(NULL, TRUE);

                CPrep_TokenStreamGetState(&streamstate);
                if (lex() == TK_COLON_COLON) {
                    ttempldep = newtype;
                    continue;
                }
            }

            CPrep_TokenStreamSetState(&streamstate);
            result->type = TYPE(newtype);
            return TRUE;
        }

        CPrep_TokenStreamSetState(&streamstate);
        result->type = TYPE(ttempldep);
        return TRUE;
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCCPS2
extern TemplClassInst* CTemplTool_GetTemplClassInst(TypeClass* tclass);
#endif
static Boolean CScope_CheckDtorName(TypeClass* tclass, Boolean* noDtor) {
    if ((tk = lex()) != TK_IDENTIFIER) {
        CError_Error(ERR_IDENTIFIER_EXPECTED);
    }

    if (tclass) {
        *noDtor = FALSE;
        if ((tclass->classname == tkidentifier) ||
            (CScope_GetType(tclass->nspace, tkidentifier, NULL) == TYPE(tclass)) ||
            (CScope_GetType(cscope_current, tkidentifier, NULL) == TYPE(tclass))) {
            if (!CClass_Destructor(tclass)) {
                *noDtor = TRUE;
            }
            if ((tclass->flags & CLASS_IS_TEMPL_INST) && (lookahead() == '<')) {
                tk = lex();
#if MWCC_PS2_SHARED
                if (!CTemplTool_EqualArgs(
                        CTemplTool_GetTemplClassInst(tclass)->inst_args,
                        CTempl_ParseUncheckTemplArgs(NULL, FALSE)
                    )) {
#else
                if (!CTemplTool_EqualArgs(
                        TEMPL_CLASS_INST(tclass)->inst_args,
                        CTempl_ParseUncheckTemplArgs(NULL, FALSE)
                    )) {
#endif
                    CError_Error(ERR_TEMPLATE_PARAMETER_ARGUMENT_LIST_MISMATCH);
                }
            }
            return TRUE;
        }
    }

    CError_Error(ERR_EXPRESSION_SYNTAX_ERROR);
    return FALSE;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (2559)
#endif
static Boolean CScope_ParseQualifiedName(NameResult* result, NameSpace* nspace) {
    NameSpaceObjectList* list;
    HashNameNode* saveidentifier;
    TypeClass* tclass;
    Boolean isDtor = FALSE;

    do {
        switch (tk) {
            case TK_TEMPLATE:
                if ((tk = lex()) != TK_IDENTIFIER) {
                    CError_Error(ERR_IDENTIFIER_EXPECTED);
                    return FALSE;
                }
            case TK_IDENTIFIER:
                saveidentifier = tkidentifier;
                if (lookahead() == TK_COLON_COLON) {
                    tk = lex();
                    nspace = CScope_FindQualifiedNameSpace(result, nspace, saveidentifier);
                    if (!nspace) {
                        return FALSE;
                    }
                    result->is_qualified = TRUE;
                    tk = lex();
                    continue;
                }
                break;
            case TK_OPERATOR:
#if MWCCPSP
                if (!CPARSER_PARSEOPNAME(NULL, TRUE, TRUE)) {
#else
                if (!CParser_ParseOperatorName(NULL, TRUE, TRUE)) {
#endif
                    return FALSE;
                }
                CPrep_UnLex();
                saveidentifier = tkidentifier;
                break;
            case '~':
                if (!CScope_CheckDtorName(nspace->theclass, &isDtor)) {
                    return FALSE;
                }
                saveidentifier = destructor_name_node;
                isDtor = TRUE;
                break;
            default:
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
        }

        if (!(list = CScope_FindQualifiedName(result, nspace, saveidentifier, &result->nspace)) ||
            !CScope_SetupParseNameResult(result, list, saveidentifier)) {
            if (isDtor) {
                result->is_destructor = TRUE;
                return TRUE;
            }
            if (nspace->theclass && !(nspace->theclass->flags & CLASS_COMPLETED)) {
                CError_Error(ERR_ILLEGAL_USE_INCOMPLETE_STRUCT_UNION_CLASS, nspace->theclass, 0);
            } else {
                CError_Error(ERR_UNDEFINED_IDENTIFIER, saveidentifier->name);
            }
            return FALSE;
        }

        if (result->type && IS_TYPE_CLASS(result->type) && (lookahead() == '<')) {
            tclass = TYPE_CLASS(result->type);
            if (tclass->flags & CLASS_IS_TEMPL_INST) {
                tclass = TYPE_CLASS(TEMPL_CLASS_INST(tclass)->templ);
            } else if (!(tclass->flags & CLASS_IS_TEMPL)) {
                return TRUE;
            }

            tk = lex();
            result->type = CTempl_ClassGetType(TEMPL_CLASS(tclass));
            if (IS_TYPE_CLASS(result->type) && (lookahead() == TK_COLON_COLON)) {
                lex();
                tk = lex();
                result->is_qualified = TRUE;
                nspace = TYPE_CLASS(result->type)->nspace;
                result->type = NULL;
                result->object = NULL;
                continue;
            }
        }

        return TRUE;
    } while (1);
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

Boolean CScope_ParseExprName(NameResult* result) {
    CScopeNSIterator iterator;
    HashNameNode* name;
    NameSpaceObjectList* list;
    Boolean noDtor;

    if (!copts.cplusplus) {
        memclrw(result, sizeof(NameResult));
        if (tk != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }

        name = tkidentifier;
        CScope_NSIteratorInit(&iterator, cscope_current, result);
        do {
#if MWCCPSP
            list = CScope_NSIteratorFind(&iterator, name);
            if (list && (list->object->otype != OT_TYPETAG)) {
#else
            if ((list = CScope_NSIteratorFind(&iterator, name)) &&
                (list->object->otype != OT_TYPETAG)) {
#endif
                result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                return CScope_SetupParseNameResult(result, list, name);
            }
        } while (CScope_NSIteratorNext(&iterator));

        result->nspace = cscope_current;
        result->name = name;
        return TRUE;
    } else {
        if ((tk == TK_COLON_COLON || tk == TK_IDENTIFIER) &&
#if MWCCPSP
            CSCOPE_PARSEQUALNS(result, TRUE, TRUE)) {
#else
            CScope_ParseQualifiedNameSpace(result, TRUE, TRUE)) {
#endif
            if (result->type) {
                return TRUE;
            }
#if MWCCPSP
            CError_ASSERT(2657, result->nspace);
#else
            CError_ASSERT(2313, result->nspace);
#endif
        } else {
            memclrw(result, sizeof(NameResult));
            result->nspace = cscope_current;
        }

        switch (tk) {
            case TK_TEMPLATE:
                if (!result->is_qualified) {
                    CError_Error(ERR_ILLEGAL_TEMPLATE_PREFIX);
                }

                if ((tk = lex()) != TK_IDENTIFIER) {
                    CError_Error(ERR_IDENTIFIER_EXPECTED);
                    return FALSE;
                }
            case TK_IDENTIFIER:
                name = tkidentifier;
                break;
            case TK_OPERATOR:
#if MWCCPSP
                if (!CPARSER_PARSEOPNAME(NULL, TRUE, TRUE)) {
#else
                if (!CParser_ParseOperatorName(NULL, TRUE, TRUE)) {
#endif
                    return FALSE;
                }
                name = tkidentifier;
                CPrep_UnLex();
                break;
            case '~':
                if (!CScope_CheckDtorName(result->nspace->theclass, &noDtor)) {
                    return FALSE;
                }
                if (noDtor) {
                    result->is_destructor = TRUE;
                    return TRUE;
                }
                name = destructor_name_node;
                break;
            default:
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
        }

        if (result->is_qualified) {
#if MWCCPSP
            if ((list = CScope_FindQualifiedName(result, result->nspace, name, &result->nspace))) {
                return CScope_SetupParseNameResult(result, list, name);
            }
            CError_Error(ERR_UNDEFINED_IDENTIFIER, CError_GetNameString(result->nspace, name));
            return FALSE;
#else
            if (!(list = CScope_FindQualifiedName(result, result->nspace, name, &result->nspace))) {
                CError_Error(ERR_UNDEFINED_IDENTIFIER, CError_GetNameString(result->nspace, name));
                return FALSE;
            } else {
                return CScope_SetupParseNameResult(result, list, name);
            }
#endif
        }

        CScope_NSIteratorInit(&iterator, result->nspace, result);
        do {
            if ((list = CScope_NSIteratorFind(&iterator, name))) {
                result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                return CScope_SetupParseNameResult(result, list, name);
            }
        } while (CScope_NSIteratorNext(&iterator));

        if (result->is_qualified) {
            CError_Error(ERR_UNDEFINED_IDENTIFIER, name->name);
            return FALSE;
        } else {
            result->nspace = cscope_current;
            result->name = name;
            return TRUE;
        }
    }
}

#if MWCCPSP
Boolean CScope_ParseDeclName(NameResult* result, NameSpace* nspace) {
#else
Boolean CScope_ParseDeclName(NameResult* result) {
#endif
    CScopeNSIterator iterator;
    HashNameNode* name;
    NameSpaceObjectList* list;
#if !MWCCPSP
    NameSpace* nspace;
#endif
    CScopeSave save;
    short op;

    if (!copts.cplusplus) {
non_cpp_mode:
#if MWCCPSP
        if (!nspace) {
            nspace = cscope_current;
        }
#endif
        if (tk != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }
        memclrw(result, sizeof(NameResult));

        name = tkidentifier;
#if MWCCPSP
        CScope_NSIteratorInit(&iterator, nspace, result);
#else
        CScope_NSIteratorInit(&iterator, cscope_current, result);
#endif
        do {
#if MWCCPSP
            list = CScope_NSIteratorFind(&iterator, name);
            if (list && (copts.cplusplus || (list->object->otype != OT_TYPETAG))) {
#else
            if ((list = CScope_NSIteratorFind(&iterator, name)) &&
                (copts.cplusplus || (list->object->otype != OT_TYPETAG))) {
#endif
                result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                return CScope_SetupParseNameResult(result, list, name);
            }
        } while (CScope_NSIteratorNext(&iterator));

        result->nspace = cscope_current;
        result->name = name;
        return FALSE;
    } else {
        if ((tk != TK_COLON_COLON) && (tk != TK_IDENTIFIER)) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }

#if MWCCPSP
        if (!CScope_ParseQualifiedNameSpace(result, nspace, FALSE, FALSE)) {
#else
        if (!CScope_ParseQualifiedNameSpace(result, FALSE, FALSE)) {
#endif
            goto non_cpp_mode;
        }

        if (result->type) {
            return TRUE;
        }

        nspace = result->nspace;
#if MWCCPSP
        CError_ASSERT(2781, nspace);
#else
        CError_ASSERT(2435, nspace);
#endif

        switch (tk) {
            case TK_OPERATOR:
                CScope_SetNameSpaceScope(nspace, &save);
#if MWCCPSP
                if (!CPARSER_PARSEOPNAME(&op, TRUE, TRUE)) {
#else
                if (!CParser_ParseOperatorName(&op, TRUE, TRUE)) {
#endif
                    CScope_RestoreScope(&save);
                    return FALSE;
                }
                CScope_RestoreScope(&save);
                if (op) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                result->is_conv_operator = TRUE;
                return TRUE;
            case TK_IDENTIFIER:
                name = tkidentifier;
                if (nspace->theclass && nspace->theclass->classname == name) {
                    name = constructor_name_node;
                }
                break;
            case '~':
                if (!nspace->theclass) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                    return FALSE;
                }
                tk = lex();
                if (tk != TK_IDENTIFIER) {
                    CError_Error(ERR_IDENTIFIER_EXPECTED);
                    return FALSE;
                }
                if (nspace->theclass->classname != tkidentifier) {
                    CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                }
                name = destructor_name_node;
                break;
            default:
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
        }

        if (result->is_qualified) {
#if MWCCPSP
            if ((list = CScope_FindQualifiedName(result, result->nspace, name, &result->nspace))) {
                return CScope_SetupParseNameResult(result, list, name);
            }
            CError_Error(ERR_UNDEFINED_IDENTIFIER, name->name);
            return FALSE;
#else
            if (!(list = CScope_FindQualifiedName(result, result->nspace, name, &result->nspace))) {
                CError_Error(ERR_UNDEFINED_IDENTIFIER, name->name);
                return FALSE;
            } else {
                return CScope_SetupParseNameResult(result, list, name);
            }
#endif
        }

        CScope_NSIteratorInit(&iterator, nspace, result);
        do {
            if ((list = CScope_NSIteratorFind(&iterator, name))) {
                result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                return CScope_SetupParseNameResult(result, list, name);
            }
        } while (CScope_NSIteratorNext(&iterator));

        CError_Error(ERR_UNDEFINED_IDENTIFIER, name->name);
        return FALSE;
    }
}

#if MWCCPSP
#define CSCOPE_SET_QUALIFIED() (result->is_qualified = qualified = TRUE)
extern TemplClass* CTemplTool_GetInstTemplate(TypeClass* tclass);
#else
#endif
#if MWCCPSP
Boolean CScope_ParseQualifiedNameSpace(
    NameResult* result, NameSpace* nspace, Boolean allowOperator, Boolean noTemplateArgs
) {
    HashNameNode* name;
#else
Boolean CScope_ParseQualifiedNameSpace(
    NameResult* result, Boolean allowOperator, Boolean noTemplateArgs
) {
    HashNameNode* name;
    NameSpace* nspace;
#endif
    short t;
    Type* type;
    Type* type2;
    NameSpaceObjectList* list;
    CScopeNSIterator iterator;
#if MWCCPSP
    Boolean qualified = FALSE; // 3.0.1 tracks result->is_qualified in a local
#endif

    memclrw(result, sizeof(NameResult));
#if !MWCCPSP
    nspace = NULL;
#endif
    if (tk == TK_COLON_COLON) {
        result->nspace = nspace = cscope_root;
#if MWCCPSP
        CSCOPE_SET_QUALIFIED();
#else
        result->is_qualified = TRUE;
#endif
        tk = lex();
    }

restart:
    if (tk != TK_IDENTIFIER) {
        if (tk != TK_TEMPLATE) {
            return nspace != NULL;
        }
        if (!result->is_qualified) {
            CError_Error(ERR_ILLEGAL_TEMPLATE_PREFIX);
        }
        if ((tk = lex()) != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }
    }

    name = tkidentifier;
    t = lookahead();
    tkidentifier = name;

    if (t != TK_COLON_COLON && t != '<') {
#if MWCCPSP
        return qualified;
#else
        return nspace != NULL;
#endif
    }

    CScope_NSIteratorInit(&iterator, nspace ? nspace : cscope_current, result);
    do {
        for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
            if (list->object->otype == OT_NAMESPACE) {
#if MWCCPSP
                CError_ASSERT(2964, !nspace || !nspace->theclass);
#else
                CError_ASSERT(2565, !nspace || !nspace->theclass);
#endif

                result->nspace = nspace = OBJ_NAMESPACE(list->object)->nspace;
                if ((tk = lex()) != TK_COLON_COLON) {
                    CError_Error(ERR_ILLEGAL_USE_NAMESPACE_NAME);
                    return FALSE;
                }

#if MWCCPSP
                CSCOPE_SET_QUALIFIED();
#else
                result->is_qualified = TRUE;
#endif
                tk = lex();
                goto restart;
            }
            if (list->object->otype == OT_TYPETAG) {
                type = OBJ_TYPE_TAG(list->object)->type;
                if (type->type != TYPECLASS) {
                    if (t == '<') {
                        result->type = type;
                        return TRUE;
                    } else {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        return FALSE;
                    }
                }
parse_thing:
                if (t == '<') {
                    if (TYPE_CLASS(type)->flags & CLASS_IS_TEMPL_INST) {
#if MWCCPSP
                        type = TYPE(CTemplTool_GetInstTemplate(TYPE_CLASS(type)));
#else
                        type = TYPE(TEMPL_CLASS_INST(type)->templ);
#endif
                    } else if (!(TYPE_CLASS(type)->flags & CLASS_IS_TEMPL)) {
                        result->type = type;
                        return TRUE;
                    }
                }
                if ((tk = lex()) == '<') {
#if MWCCPSP
                    CError_ASSERT(3004, TYPE_CLASS(type)->flags & CLASS_IS_TEMPL);
#else
                    CError_ASSERT(2609, TYPE_CLASS(type)->flags & CLASS_IS_TEMPL);
#endif
                    type2 = CTempl_ClassGetType(TEMPL_CLASS(type));
                    if (IS_TYPE_TEMPLATE(type2)) {
                        if (lookahead() != TK_COLON_COLON) {
                            result->type = type2;
                            return TRUE;
                        }
                        return CScope_DependentTemplateMember(
                            result, TYPE_TEMPLATE(type2), allowOperator, noTemplateArgs
                        );
                    } else if (type2->type != TYPECLASS) {
                        return FALSE;
                    }

                    result->nspace = nspace = TYPE_CLASS(type2)->nspace;
                    if (lookahead() != TK_COLON_COLON) {
                        result->type = type2;
                        return TRUE;
                    }
                    tk = lex();
                    CDecl_CompleteType(type2);
                } else {
#if MWCCPSP
                    CError_ASSERT(3027, tk == TK_COLON_COLON);
#else
                    CError_ASSERT(2632, tk == TK_COLON_COLON);
#endif
                    if (!(TYPE_CLASS(type)->flags & CLASS_IS_TEMPL) ||
#if MWCCPSP
                        CPARSER_CHECKTEMPLCLASSUSAGE((type), TRUE)) {
#else
                        CParser_CheckTemplateClassUsage(TEMPL_CLASS(type), TRUE)) {
#endif
                        result->nspace = nspace = TYPE_CLASS(type)->nspace;
                    }
                    CDecl_CompleteType(type);
                }

#if MWCCPSP
                CSCOPE_SET_QUALIFIED();
#else
                result->is_qualified = TRUE;
#endif
                tk = lex();
                goto restart;
            }
            if (list->object->otype == OT_TYPE) {
                type2 = OBJ_TYPE(list->object)->type;
                if (!IS_TYPE_CLASS(type2)) {
                    if (IS_TYPE_TEMPLATE(type2)) {
                        if (TYPE_TEMPLATE(type2)->dtype == TEMPLDEP_ARGUMENT &&
                            TYPE_TEMPLATE(type2)->u.pid.type == TPT_TEMPLATE) {
                            type2 = CTempl_ParseTemplTemplParam(TYPE_TEMPLATE(type2));
                            if ((type2->type != TYPETEMPLATE) ||
                                ((t = lookahead()) != TK_COLON_COLON)) {
                                result->type = type2;
                                return TRUE;
                            }
                        }
                        if (t == TK_COLON_COLON) {
                            return CScope_DependentTemplateMember(
                                result, TYPE_TEMPLATE(type2), allowOperator, noTemplateArgs
                            );
                        }
                    }
                    if (t == '<') {
                        result->type = type2;
                        return TRUE;
                    } else {
                        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                        return FALSE;
                    }
                } else {
                    if ((t == '<') && (TYPE_CLASS(type2)->flags & CLASS_IS_TEMPL)) {
                        type = type2;
                        goto parse_thing;
                    }
                    if ((tk = lex()) == '<') {
                        result->type = type2;
                        return TRUE;
                    }
#if MWCCPSP
                    CError_ASSERT(3089, tk == TK_COLON_COLON);
#else
                    CError_ASSERT(2686, tk == TK_COLON_COLON);
#endif
                    if (!type2->size) {
                        CDecl_CompleteType(type2);
                    }
                    result->nspace = nspace = TYPE_CLASS(type2)->nspace;
#if MWCCPSP
                    CSCOPE_SET_QUALIFIED();
#else
                    result->is_qualified = TRUE;
#endif
                    tk = lex();
                    goto restart;
                }
            }
            if (t == '<') {
                return nspace != NULL;
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    CError_Error(ERR_UNDEFINED_IDENTIFIER, name->name);
    return FALSE;
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 309 // b137 asserts
#endif
Boolean CScope_ParseElaborateName(NameResult* result) {
    CScopeNSIterator iterator;
    HashNameNode* name;
    NameSpaceObjectList* list;

    if (!copts.cplusplus) {
        memclrw(result, sizeof(NameResult));
        if (tk != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }

        name = tkidentifier;
        CScope_NSIteratorInit(&iterator, cscope_current, result);
        do {
            for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
                if (list->object->otype == OT_TYPETAG) {
                    result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                    return CScope_SetupParseNameResult(result, list, name);
                }
            }
        } while (CScope_NSIteratorNext(&iterator));

        result->name = name;
        return TRUE;
    } else {
        if ((tk != TK_COLON_COLON) && (tk != TK_IDENTIFIER)) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }

#if MWCCPSP
        if (!CSCOPE_PARSEQUALNS(result, FALSE, FALSE)) {
#else
        if (!CScope_ParseQualifiedNameSpace(result, FALSE, FALSE)) {
#endif
            result->nspace = cscope_current;
            if (tk != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
            }
            name = tkidentifier;
        } else {
            if (result->type) {
                return TRUE;
            }
#if MWCCPSP
            CError_ASSERT(3163, result->nspace);
#else
            CError_ASSERT(2760, result->nspace);
#endif

            if (tk != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
            }
            name = tkidentifier;

            if (result->is_qualified) {
                if (result->nspace->theclass) {
                    if (CScope_FindClassMember(result, result->nspace, name, Lookup_Tag)) {
                        return TRUE;
                    }
                    return FALSE;
                } else {
                    return CScope_FindQualifiedTag(result, result->nspace, name);
                }
            }
        }

        CScope_NSIteratorInit(&iterator, result->nspace, result);
        do {
            for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
                if (list->object->otype == OT_TYPETAG || list->object->otype == OT_TYPE) {
                    result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                    return CScope_SetupParseNameResult(result, list, name);
                }
            }
        } while (CScope_NSIteratorNext(&iterator));

        result->name = name;
        return TRUE;
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCCPSP

#endif
#if MWCCPSP
// 3.0.1: CScope_ParseElaborateName for a tag or a typedef name (base class lists)
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 309 // b137 asserts
#endif
Boolean CScope_ParseTypeName(NameResult* result) {
    CScopeNSIterator iterator;
    HashNameNode* name;
    NameSpaceObjectList* list;

    if (!copts.cplusplus) {
        memclrw(result, sizeof(NameResult));
        if (tk != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }

        name = tkidentifier;
        CScope_NSIteratorInit(&iterator, cscope_current, result);
        do {
            for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
                if (list->object->otype == OT_TYPETAG || list->object->otype == OT_TYPE) {
                    result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                    return CScope_SetupParseNameResult(result, list, name);
                }
            }
        } while (CScope_NSIteratorNext(&iterator));

        result->name = name;
        return TRUE;
    } else {
        if ((tk != TK_COLON_COLON) && (tk != TK_IDENTIFIER)) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return FALSE;
        }

        if (!CSCOPE_PARSEQUALNS(result, FALSE, FALSE)) {
            result->nspace = cscope_current;
            if (tk != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
            }
            name = tkidentifier;
        } else {
            if (result->type) {
                return TRUE;
            }
            CError_ASSERT(3252, result->nspace);

            if (tk != TK_IDENTIFIER) {
                CError_Error(ERR_IDENTIFIER_EXPECTED);
                return FALSE;
            }
            name = tkidentifier;

            if (result->is_qualified) {
                if (result->nspace->theclass) {
                    if (CScope_FindClassMember(result, result->nspace, name, Lookup_Type)) {
                        return TRUE;
                    }
                    return FALSE;
                } else {
                    return CScope_FindQualifiedType(result, result->nspace, name);
                }
            }
        }

        CScope_NSIteratorInit(&iterator, result->nspace, result);
        do {
            for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
                if (list->object->otype == OT_TYPETAG || list->object->otype == OT_TYPE) {
                    result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                    return CScope_SetupParseNameResult(result, list, name);
                }
            }
        } while (CScope_NSIteratorNext(&iterator));

        result->name = name;
        return TRUE;
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#endif

Boolean CScope_FindObject(NameSpace* nspace, NameResult* result, HashNameNode* name) {
    CScopeNSIterator iterator;
    NameSpaceObjectList* list;

    memclrw(result, sizeof(NameResult));
    CScope_NSIteratorInit(&iterator, nspace, result);
    do {
        for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
            if (copts.cplusplus || list->object->otype != OT_TYPETAG) {
                result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                return CScope_SetupParseNameResult(result, list, name);
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    return FALSE;
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
Boolean CScope_FindNonClassObject(NameSpace* nspace, NameResult* result, HashNameNode* name) {
    CScopeNSIterator iterator;
    NameSpaceObjectList* list;

    memclrw(result, sizeof(NameResult));
    CScope_NSIteratorInit(&iterator, nspace, result);
    do {
        for (list = CScope_NSIteratorNonClassFind(&iterator, name); list; list = list->next) {
            if (copts.cplusplus || list->object->otype != OT_TYPETAG) {
                result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                return CScope_SetupParseNameResult(result, list, name);
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    return FALSE;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
NameSpaceObjectList* CScope_FindObjectList(NameResult* result, HashNameNode* name) {
    CScopeNSIterator iterator;
    NameSpaceObjectList* list;

    memclrw(result, sizeof(NameResult));
    CScope_NSIteratorInit(&iterator, cscope_current, result);
    do {
        for (list = CScope_NSIteratorFind(&iterator, name); list; list = list->next) {
            if (copts.cplusplus || list->object->otype != OT_TYPETAG) {
                result->nspace = iterator.lookup ? iterator.lookup->nspace : iterator.nspace;
                return list;
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    return NULL;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
Boolean CScope_PossibleTypeName(HashNameNode* name) {
    CScopeNSIterator iterator;
    NameResult result;
    NameSpaceObjectList* list;

    memclrw(&result, sizeof(NameResult));
    CScope_NSIteratorInit(&iterator, cscope_current, &result);
    do {
        if ((list = CScope_NSIteratorFind(&iterator, name)) != NULL) {
            switch (list->object->otype) {
                case OT_TYPE:
                case OT_NAMESPACE:
                    return TRUE;
                case OT_TYPETAG:
                    if (copts.cplusplus) {
                        return TRUE;
                    }
                    break;
                default:
                    return FALSE;
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    return FALSE;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
Boolean CScope_FindClassMemberObject(TypeClass* tclass, NameResult* result, HashNameNode* name) {
    NameSpaceObjectList* list;

    memclrw(result, sizeof(NameResult));

    if (CScope_FindClassMember(result, tclass->nspace, name, Lookup_Object)) {
        list = result->objects;
        result->objects = NULL;
        if (list && list->object->otype == OT_OBJECT) {
            return CScope_SetupParseNameResult(result, list, name);
        }
    }

    return FALSE;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

void CScope_InitObjectIterator(CScopeObjectIterator* iterator, NameSpace* nspace) {
    memclrw(iterator, sizeof(CScopeObjectIterator));
    iterator->nspace = nspace;
    if (!iterator->nspace->is_hash) {
        iterator->nextname = nspace->data.list;
    } else {
        iterator->nextname = nspace->data.hash[0];
    }
}

ObjBase* CScope_NextObjectIteratorObject(CScopeObjectIterator* iterator) {
    ObjBase* obj;

    do {
        if (iterator->currlist) {
            do {
                obj = iterator->currlist->object;
                if (obj->otype == OT_OBJECT) {
                    iterator->currlist = iterator->currlist->next;
                    return obj;
                }
            } while ((iterator->currlist = iterator->currlist->next));
        }

        if (iterator->nextname) {
            iterator->currlist = &iterator->nextname->first;
            iterator->nextname = iterator->nextname->next;
        } else {
            if (!iterator->nspace->is_hash || ++iterator->hashindex >= 1024) {
                return NULL;
            }
            iterator->nextname = iterator->nspace->data.hash[iterator->hashindex];
        }
    } while (1);
}

NameSpaceObjectList* CScope_NextObjectIteratorObjectList(CScopeObjectIterator* iterator) {
    NameSpaceName* nsname;

    do {
        if ((nsname = iterator->nextname)) {
            iterator->nextname = nsname->next;
            return &nsname->first;
        } else {
            if (!iterator->nspace->is_hash || ++iterator->hashindex >= 1024) {
                return NULL;
            }
            iterator->nextname = iterator->nspace->data.hash[iterator->hashindex];
        }
    } while (1);
}

#if MWCCPSP
ObjTypeTag* CScope_DefineTypeTag(NameSpace* nspace, HashNameNode* name, Type* type) {
#else
void CScope_DefineTypeTag(NameSpace* nspace, HashNameNode* name, Type* type) {
#endif
    ObjTypeTag* ott;

    ott = galloc(sizeof(ObjTypeTag));
    memclrw(ott, sizeof(ObjTypeTag));
    ott->otype = OT_TYPETAG;
#if MWCC_PS2_SHARED
    ott->access = (nspace->theclass != NULL) ? global_access : ACCESSPUBLIC;
#else
    ott->access = nspace->theclass ? global_access : ACCESSPUBLIC;
#endif
    ott->type = type;
    CScope_AddObject(nspace, name, OBJ_BASE(ott));
#if MWCCPSP
    return ott; // 3.0.1 returns the tag
#endif
}

Type* CScope_GetLocalTagType(NameSpace* nspace, HashNameNode* name) {
    NameSpaceObjectList* list;

    for (list = CScope_FindQualName(nspace, name); list; list = list->next) {
        if (list->object->otype == OT_TYPETAG) {
            return OBJ_TYPE_TAG(list->object)->type;
        }
    }

    return NULL;
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
Boolean CScope_FindTypeName(NameSpace* nspace, HashNameNode* name, NameResult* result) {
    CScopeNSIterator iterator;
    NameSpaceObjectList* list;
    NameSpaceObjectList* scan;

    memclrw(result, sizeof(NameResult));
    CScope_NSIteratorInit(&iterator, nspace, result);

    do {
        list = CScope_NSIteratorFind(&iterator, name);
        for (scan = list; scan; scan = scan->next) {
            switch (scan->object->otype) {
                case OT_NAMESPACE:
                    result->nspace = OBJ_NAMESPACE(scan->object)->nspace;
                    return TRUE;
                case OT_TYPE:
                case OT_TYPETAG:
                    return CScope_SetupParseNameResult(result, scan, name);
                default:
                    return FALSE;
            }
        }
    } while (CScope_NSIteratorNext(&iterator));

    return FALSE;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

static NameSpaceObjectList* CScope_GetLocalObjects(NameSpaceObjectList* objs) {
    NameSpaceObjectList* list;
    NameSpaceObjectList** ptr;

    list = objs;
    while (list) {
        if (list->object->otype == OT_OBJECT && OBJECT(list->object)->datatype == DALIAS) {
#if MWCCPSP
            list = CScope_CopyNameSpaceObjectList(objs, FALSE);
#else
            list = CScope_CopyNameSpaceObjectList(objs);
#endif
            ptr = &list;
            while (*ptr) {
                if ((*ptr)->object->otype == OT_OBJECT &&
                    OBJECT((*ptr)->object)->datatype == DALIAS) {
                    *ptr = (*ptr)->next;
                } else {
                    ptr = &(*ptr)->next;
                }
            }
            return list;
        } else {
            list = list->next;
        }
    }

    return objs;
}

NameSpaceObjectList* CScope_GetLocalObject(NameSpace* nspace, HashNameNode* name) {
    NameSpaceObjectList* list;

    if ((list = CScope_FindQualName(nspace, name))) {
        switch (list->object->otype) {
            case OT_OBJECT:
                return CScope_GetLocalObjects(list);
            default:
                CError_Error(ERR_IDENTIFIER_REDECLARED, name->name);
                return NULL;
            case OT_TYPETAG:
                break;
        }
    }

    return NULL;
}

static BClassList* CScope_GetBaseAccessPathEnd(BClassList* list) {
    BClassList* best = list;
    ClassList* scan;

    do {
        if (!list->next) {
            return best;
        }

        for (scan = TYPE_CLASS(list->type)->bases; scan; scan = scan->next) {
            if (TYPE_CLASS(list->next->type) == scan->base) {
                break;
            }
        }

        if (!scan) {
            best = list->next;
        }
        list = list->next;
    } while (1);
}

BClassList* CScope_GetClassAccessPath(BClassList* list, TypeClass* tclass) {
    BClassList* scan;
    BClassList* path;

    if (!list) {
        return NULL;
    }

    list = CScope_GetBaseAccessPathEnd(list);
    for (scan = list; scan; scan = scan->next) {
        if (scan->type == TYPE(tclass)) {
            return scan;
        }
    }

#if MWCC_OLD
    if ((scan = CScope_GetAccessPath(tclass, TYPE_CLASS(list->type)))) {
        for (path = scan; path; path = path->next) {
            if (path->type == list->type) {
                path->next = list->next;
                return scan;
#else
    if ((path = CScope_GetAccessPath(tclass, TYPE_CLASS(list->type)))) {
        for (scan = path; scan; scan = scan->next) {
            if (scan->type == list->type) {
                scan->next = list->next;
                return path;
#endif
            }
        }
#if OLD_IS(OLD_233)
        CError_FATAL(3053);
#else
        CError_FATAL(3217);
#endif
    }

    return NULL;
}

#if MWCCPSP
extern Boolean func_00501850(Type* type, Type* exprtype); // 3.0.1: class conversion is possible

// 3.0.1: the member must be in tclass or a class tclass converts to;
// otherwise say where it is
static Boolean CScope_FixMemberResult(TypeClass* tclass, NameResult* result) {
    TypeClass* found;
    NameSpace* nspace;

    if (!(found = result->memberclass)) {
        return FALSE;
    }
    if (found == tclass || func_00501850(TYPE(found), TYPE(tclass))) {
        return TRUE;
    }
    if (!result->name) {
        CError_Error(ERR_ILLEGAL_CLASS_MEMBER_ACCESS);
    } else if (!(nspace = found->nspace)) {
        CError_Error(ERR_NOT_STRUCT_UNION_CLASS_MEMBER, result->name->name);
    } else if (nspace->theclass) {
        CError_Error(ERR_NOT_MEMBER_OF_CLASS, result->name->name, nspace->theclass, 0);
    } else if (nspace != cscope_root && nspace->name) {
        CError_Error(ERR_NOT_MEMBER_OF_NAMESPACE, result->name->name, nspace->name->name);
    } else {
        CError_Error(ERR_NOT_MEMBER_OF_NAMESPACE, result->name->name, "::");
    }
    return FALSE;
}
#else
static Boolean CScope_FixMemberResult(TypeClass* tclass, NameResult* result) {
    if (!(result->basePath = CScope_GetClassAccessPath(result->basePath, tclass))) {
        if (result->name) {
            CError_Error(ERR_NOT_STRUCT_UNION_CLASS_MEMBER, result->name->name);
        } else {
            CError_Error(ERR_ILLEGAL_CLASS_MEMBER_ACCESS);
        }
        return FALSE;
    } else {
        return TRUE;
    }
}
#endif

Boolean CScope_ParseMemberName(TypeClass* tclass, NameResult* result, Boolean isTemplate) {
    HashNameNode* name;
    NameSpaceObjectList* list;
    short t;
    Boolean noDtor;

    if (tk == TK_COLON_COLON) {
restart:
        if (!CScope_ParseExprName(result)) {
            return FALSE;
        }

        if (result->type &&
            IS_TYPE_TEMPLATE(result->type) &&
            TYPE_TEMPLATE(result->type)->dtype == TEMPLDEP_QUALNAME) {
            if (isTemplate) {
                return TRUE;
            }
            CError_Error(
                ERR_ILLEGAL_USE_TEMPLATE_ARGUMENT_DEPENDENT_TYPE,
                TYPE_TEMPLATE(result->type)->u.qual.name->name
            );
            result->type = NULL;
            return FALSE;
        }

        if (result->is_destructor) {
            return TRUE;
        } else {
            return CScope_FixMemberResult(tclass, result);
        }
    }

    if (tk == TK_IDENTIFIER) {
        name = tkidentifier;
        t = lookahead();
        tkidentifier = name;
        switch (t) {
            case TK_COLON_COLON:
                memclrw(result, sizeof(NameResult));
                if (!CScope_FindClassMember(result, tclass->nspace, name, Lookup_NameSpace)) {
                    goto restart;
                }
                break;
            case '<':
                if (isTemplate) {
                    goto restart;
                }
                break;
        }
    } else if (tk == '~') {
        memclrw(result, sizeof(NameResult));
        if (CScope_CheckDtorName(tclass, &noDtor)) {
            if (noDtor) {
                result->is_destructor = TRUE;
                return TRUE;
            }

            if (!(list = CScope_FindQualifiedName(
                      result, tclass->nspace, destructor_name_node, &result->nspace
                  ))) {
                CError_Error(
                    ERR_UNDEFINED_IDENTIFIER,
                    CError_GetNameString(result->nspace, destructor_name_node)
                );
                return FALSE;
            } else {
                return CScope_SetupParseNameResult(result, list, destructor_name_node);
            }
        }
        return FALSE;
    }

    memclrw(result, sizeof(NameResult));
    return CScope_ParseQualifiedName(result, tclass->nspace);
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 4 // b137 asserts
#endif
static void CScope_AddUsingObject(
    BClassList* bcl, NameSpace* nspace, ObjBase* obj, HashNameNode* name, AccessType access
) {
    NameSpaceObjectList* list;
    TypeClass* tclass;
    ObjBase* copy;
    Object* objscan;

    if (bcl) {
        if (!nspace->theclass) {
            CError_Error(ERR_ILLEGAL_ACCESS_USING_DECLARATION);
        } else {
            CClass_CheckPathAccess(bcl, NULL, obj->access);
        }
    }

    if (obj->otype == OT_TYPE) {
        if (!nspace->theclass) {
            if ((list = CScope_FindQualName(nspace, name)) &&
                (list->object->otype == OT_TYPE) &&
                (OBJ_TYPE(obj)->type == OBJ_TYPE(list->object)->type) &&
                (OBJ_TYPE(obj)->qual == OBJ_TYPE(list->object)->qual)) {
                return;
            }
        }
        copy = galloc(sizeof(ObjType));
        *OBJ_TYPE(copy) = *OBJ_TYPE(obj);
        copy->access = access;
        CScope_AddObject(nspace, name, copy);
        return;
    }

    if (obj->otype == OT_TYPETAG) {
        if (!nspace->theclass) {
            if ((list = CScope_FindQualName(nspace, name)) &&
                (list->object->otype == OT_TYPETAG) &&
                (OBJ_TYPE_TAG(obj)->type == OBJ_TYPE_TAG(list->object)->type)) {
                return;
            }
        }
        copy = galloc(sizeof(ObjTypeTag));
        *OBJ_TYPE_TAG(copy) = *OBJ_TYPE_TAG(obj);
        copy->access = access;
        CScope_AddObject(nspace, name, copy);
        return;
    }

    if (obj->otype == OT_ENUMCONST) {
        copy = galloc(sizeof(ObjEnumConst));
        *OBJ_ENUM_CONST(copy) = *OBJ_ENUM_CONST(obj);
        copy->access = access;
        CScope_AddObject(nspace, OBJ_ENUM_CONST(copy)->name, copy);
        return;
    }

    if (obj->otype == OT_MEMBERVAR) {
        if (nspace->theclass) {
            copy = galloc(sizeof(ObjMemberVarPath));
            *OBJ_MEMBER_VAR(copy) = *OBJ_MEMBER_VAR(obj);
            copy->access = access;
            if ((bcl =
                     CScope_GetClassAccessPath(CClass_GetPathCopy(bcl, TRUE), nspace->theclass)) &&
                bcl->type == TYPE(nspace->theclass)) {
                OBJ_MEMBER_VAR_PATH(copy)->has_path = TRUE;
                OBJ_MEMBER_VAR_PATH(copy)->path = bcl;
            } else {
                CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
            }
            CScope_AddObject(nspace, OBJ_MEMBER_VAR(copy)->name, copy);
        } else {
            CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
        }
        return;
    }

    if (obj->otype == OT_OBJECT) {
        if (!nspace->theclass) {
            for (list = CScope_FindQualName(nspace, OBJECT(obj)->name); list; list = list->next) {
                if (list->object->otype == OT_OBJECT) {
                    objscan = OBJECT(list->object);
                    while (objscan->datatype == DALIAS) {
                        objscan = objscan->u.alias.object;
                    }
                    if (OBJECT(obj) == objscan) {
                        return;
                    }
                }
            }
        }

        copy = galloc(sizeof(Object));
        *OBJECT(copy) = *OBJECT(obj);
        copy->access = access;
        OBJECT(copy)->datatype = DALIAS;
        OBJECT(copy)->u.alias.object = OBJECT(obj);
        OBJECT(copy)->u.alias.member = NULL;
        OBJECT(copy)->u.alias.offset = 0;

        if (IS_TYPE_NONSTATIC_METHOD(OBJECT(copy)->type)) {
            if (!(tclass = nspace->theclass) ||
                !(OBJECT(copy)->u.alias.member =
                      CScope_GetClassAccessPath(CClass_GetPathCopy(bcl, TRUE), tclass)) ||
                (OBJECT(copy)->u.alias.member->type != TYPE(nspace->theclass))) {
                CError_Error(ERR_ILLEGAL_USE_NON_STATIC_MEMBER);
                OBJECT(copy)->u.alias.member = NULL;
            }
#if MWCCPSP_NATIVE
            // native build: the path can end in CScope_GetAccessPath's nodes on the
            // local heap, which a class template's alias outlives (its instances copy
            // the path later); the originals read them after they are freed, which
            // their 32-bit heap happens to leave intact
            OBJECT(copy)->u.alias.member = CClass_GetPathCopy(OBJECT(copy)->u.alias.member, TRUE);
#endif
        }

        CScope_AddObject(nspace, OBJECT(copy)->name, copy);
        return;
    }

    CError_Error(ERR_ILLEGAL_ACCESS_USING_DECLARATION);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

void CScope_AddClassUsingDeclaration(
    TypeClass* tclass, TypeClass* tclass2, HashNameNode* name, AccessType access
) {
    NameResult result;
    NameSpaceObjectList* scan;

    memclrw(&result, sizeof(NameResult));
    if (!CScope_FindClassMember(&result, tclass2->nspace, name, Lookup_Object) ||
        !CScope_FixMemberResult(tclass, &result)) {
        CError_Error(ERR_ILLEGAL_USE_TEMPLATE_ARGUMENT_DEPENDENT_TYPE, name->name);
        return;
    }

    if (result.objects) {
        for (scan = result.objects; scan; scan = scan->next) {
            switch (scan->object->otype) {
                case OT_ENUMCONST:
                case OT_MEMBERVAR:
                case OT_OBJECT:
                    CScope_AddUsingObject(
#if MWCCPSP
                        NAMERESULT_PATH(&result), tclass->nspace, scan->object, result.name, access
#else
                        result.basePath, tclass->nspace, scan->object, result.name, access
#endif
                    );
                    break;
            }
        }
    } else {
        if (result.object) {
            CScope_AddUsingObject(
#if MWCCPSP
                NAMERESULT_PATH(&result), tclass->nspace, result.object, result.name, access
#else
                result.basePath, tclass->nspace, result.object, result.name, access
#endif
            );
        } else {
            CError_Error(ERR_ILLEGAL_USE_TEMPLATE_ARGUMENT_DEPENDENT_TYPE, name->name);
        }
    }
}

void CScope_ParseUsingDeclaration(NameSpace* nspace, AccessType access, Boolean unused) {
    NameSpace* saveNSpace;
    Boolean isTemplate;
    Boolean isTypename;
    NameSpaceObjectList* scan;
    NameResult result;

    if (nspace->theclass) {
        isTemplate = (TYPE_CLASS(nspace->theclass)->flags & CLASS_IS_TEMPL) != 0;
        isTypename = FALSE;
        if (tk == TK_TYPENAME) {
            if (!isTemplate) {
                CError_Error(ERR_ILLEGAL_ACCESS_USING_DECLARATION);
            }
            isTypename = TRUE;
            tk = lex();
        }

        if (!CScope_ParseMemberName(nspace->theclass, &result, isTemplate)) {
            CError_Error(ERR_ILLEGAL_ACCESS_USING_DECLARATION);
            return;
        }

        if (result.type &&
            IS_TYPE_TEMPLATE(result.type) &&
            TYPE_TEMPLATE(result.type)->dtype == TEMPLDEP_QUALNAME) {
#if OLD_IS(OLD_233)
            CError_ASSERT(3390, isTemplate);
#else
            CError_ASSERT(3578, isTemplate);
#endif

            if (isTypename) {
                ObjType* objtype = galloc(sizeof(ObjType));
                memclrw(objtype, sizeof(ObjType));
                objtype->otype = OT_TYPE;
                objtype->access = access;
                objtype->type = result.type;
                CScope_AddObject(
                    nspace, TYPE_TEMPLATE(result.type)->u.qual.name, OBJ_BASE(objtype)
                );
            } else {
                CTemplClass_RegisterUsingDecl(
                    TEMPL_CLASS(nspace->theclass), TYPE_TEMPLATE(result.type), access
                );
            }

            if ((tk = lex()) != ';') {
                CError_Error(ERR_SEMICOLON_EXPECTED);
            }
            return;
        }

        if (!result.is_qualified) {
            CError_Error(ERR_ILLEGAL_ACCESS_USING_DECLARATION);
            return;
        }
    } else {
        saveNSpace = cscope_current;
        cscope_current = nspace;
        if (!CScope_ParseExprName(&result) || !result.is_qualified) {
            cscope_current = saveNSpace;
            CError_Error(ERR_ILLEGAL_ACCESS_USING_DECLARATION);
            return;
        } else {
            cscope_current = saveNSpace;
        }
    }

    if (result.objects) {
        for (scan = result.objects; scan; scan = scan->next) {
            if (scan->object->otype == OT_OBJECT) {
#if MWCCPSP
                CScope_AddUsingObject(
                    NAMERESULT_PATH(&result), nspace, scan->object, result.name, access
                );
#else
                CScope_AddUsingObject(result.basePath, nspace, scan->object, result.name, access);
#endif
            }
        }
    } else {
        if (result.object) {
#if MWCCPSP
            CScope_AddUsingObject(
                NAMERESULT_PATH(&result), nspace, result.object, result.name, access
            );
#else
            CScope_AddUsingObject(result.basePath, nspace, result.object, result.name, access);
#endif
        } else {
            CError_Error(ERR_ILLEGAL_ACCESS_USING_DECLARATION);
        }
    }

    if ((tk = lex()) != ';') {
        CError_Error(ERR_SEMICOLON_EXPECTED);
    }
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 8 // b137 asserts
#endif
static NameSpace* CScope_ParseQualifiedNamespaceSpecifier(NameSpace* nspace) {
    NameResult result;
    CScopeNSIterator iterator;
    NameSpaceObjectList* list;

    memclrw(&result, sizeof(NameResult));
    if (tk == TK_COLON_COLON) {
        nspace = cscope_root;
        result.is_qualified = TRUE;
        tk = lex();
    }

    do {
        if (tk != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            break;
        }

        CScope_NSIteratorInit(&iterator, nspace, &result);
        do {
            if ((list = CScope_NSIteratorFind(&iterator, tkidentifier)) &&
                list->object->otype == OT_NAMESPACE) {
                nspace = OBJ_NAMESPACE(list->object)->nspace;
                goto found;
            }
        } while (CScope_NSIteratorNext(&iterator));
        CError_Error(ERR_UNDEFINED_IDENTIFIER, tkidentifier->name);
found:
        if ((tk = lex()) != TK_COLON_COLON) {
            break;
        }
        result.is_qualified = TRUE;
        tk = lex();
    } while (1);

    return nspace;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

void CScope_ParseNameSpaceAlias(HashNameNode* name) {
    NameSpaceObjectList* list;
    ObjNameSpace* objns;

    if (!(list = CScope_FindQualName(cscope_current, name))) {
        tk = lex();
        objns = galloc(sizeof(ObjNameSpace));
        memclrw(objns, sizeof(ObjNameSpace));
        objns->otype = OT_NAMESPACE;
        objns->access = ACCESSPUBLIC;
        objns->nspace = CScope_ParseQualifiedNamespaceSpecifier(cscope_current);
        CScope_AddObject(cscope_current, name, OBJ_BASE(objns));
    } else if (list->object->otype != OT_NAMESPACE) {
        CError_Error(ERR_ILLEGAL_NAMESPACE);
        tk = lex();
        CScope_ParseQualifiedNamespaceSpecifier(cscope_current);
    } else {
        tk = lex();
        if (CScope_ParseQualifiedNamespaceSpecifier(cscope_current) !=
            OBJ_NAMESPACE(list->object)->nspace) {
            CError_Error(ERR_IDENTIFIER_REDECLARED, name->name);
        }
    }
    if (tk != ';') {
        CError_Error(ERR_SEMICOLON_EXPECTED);
    }
}

void CScope_ParseUsingDirective(NameSpace* nspace) {
    NameSpace* target;
    NameSpaceList* list;

    target = CScope_ParseQualifiedNamespaceSpecifier(nspace);
    if (target != nspace) {
        for (list = nspace->usings; list; list = list->next) {
            if (list->nspace == target) {
                break;
            }
        }
        if (!list) {
            list = galloc(sizeof(NameSpaceList));
            list->next = nspace->usings;
            list->nspace = target;
            nspace->usings = list;
        }
    } else {
        CError_Error(ERR_ILLEGAL_USE_NAMESPACE_NAME);
    }

    if (tk != ';') {
        CError_Error(ERR_SEMICOLON_EXPECTED);
    }
}

#pragma pack(2)
