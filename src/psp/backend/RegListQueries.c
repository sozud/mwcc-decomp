#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CFunc.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include "psp/RegListQueries.h"

// 0x4C5A00: is obj one of the function's arguments
Boolean func_004C5A00(Object* obj) {
    ObjectList* list;

    for (list = arguments; list; list = list->next) {
#if MWCCPS2 && !MWCC_CORE
        // mwccps2 (b198 0x4D1D10, b210): the test is written twice (the PS2 b198
        // decompilation's; the compiler keeps both compares)
        if (list->object == obj && list->object == obj) {
#else
        if (list->object == obj) {
#endif
            return TRUE;
        }
    }
    return FALSE;
}

#if MWCCPS2 && MWCC_CORE != MWCC_CORE_B52
// b210-only (0x4D20B0): a local variable of such a class
Boolean ps2_IsQuadwordClassLocal(Object* obj) {
    ObjectList* list;

    if (!obj) {
        return FALSE;
    }
    if (obj->datatype != DLOCAL) {
        return FALSE;
    }
    for (list = locals; list; list = list->next) {
        if (list->object == obj) {
            return ps2_IsQuadwordClass(obj->type);
        }
    }
    return FALSE;
}

// b210-only (0x4D20F0): a pointer to such a class
Boolean ps2_IsQuadwordClassPointer(Type* type) {
    if (type != NULL && IS_TYPE_POINTER(type)) {
        if (ps2_IsQuadwordClass(TPTR_TARGET(type))) {
            return TRUE;
        }
        return FALSE;
    }
    return FALSE;
}

// b210-only (0x4D2120): a class that only wraps one 128-bit integer, directly
// or through a single base class
Boolean ps2_IsQuadwordClass(Type* type) {
    TypeClass* tclass;
    ObjMemberVar* ivar;
    ClassList* base;

    if (type == NULL) {
        return FALSE;
    }
    if (IS_TYPE_CLASS(type) && TYPE_CLASS(type)->vtable == NULL) {
        tclass = TYPE_CLASS(type);
        if ((ivar = tclass->ivars) != NULL) {
            if (ivar->next != NULL) {
                return FALSE;
            }
        } else {
            if ((base = tclass->bases) != NULL) {
                if (base->base != NULL && base->next == NULL) {
                    return ps2_IsQuadwordClass(TYPE(base->base));
                }
                return FALSE;
            }
            return FALSE;
        }
        if (ivar != NULL && (ivar->type->type != TYPEINT || ivar->type->size != 16)) {
            return FALSE;
        }
        return TRUE;
    }
    return FALSE;
}
#endif
