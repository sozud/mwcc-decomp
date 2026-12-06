#include "compiler/mwcc_core.h"
#ifndef COMPILER_TYPES_H
#define COMPILER_TYPES_H

#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

#if MWCCPSP && defined(__cplusplus)
// C++ (b137's .cpp files): the typedef below takes the name, so the tag cannot have it
typedef enum TypeTypeEnum {
#else
typedef enum TypeType {
#endif
    TYPEVOID = 0,
    TYPEINT,
    TYPEFLOAT,
    TYPEENUM,
    TYPESTRUCT,
    TYPECLASS,
    TYPEFUNC,
    TYPEBITFIELD,
    TYPELABEL,
    TYPETEMPLATE,
    TYPEMEMBERPOINTER,
    TYPEPOINTER,
    TYPEARRAY,
    TYPEOBJCID,
#if MWCC_OLD
    TYPETEMPLDEPEXPR,
    TYPEILLEGAL = -1
} TypeType;

#pragma pack(push, 2)
#else
    TYPETEMPLDEPEXPR,
    TYPEILLEGAL = -1
#if MWCCPSP
} TypeTypeEnum;
typedef SInt8
    TypeType; // a signed byte in 3.0.1 (CDecl_NewPointerType writes one byte; optimizecomm compares it signed)
#else
} TypeType;
#endif

#if !MWCCPSP || MWCC_ARM // 3.0.1 uses natural alignment here (Type.size stays at +4)
#pragma pack(push, 2)
#endif
#endif

struct Type {
    TypeType type;
    SInt32 size;
};

typedef enum IntegralType {
    IT_BOOL = 0,
    IT_CHAR = 1,
    IT_SCHAR = 2,
    IT_UCHAR = 3,
    IT_WCHAR_T = 4,
    IT_SHORT = 5,
    IT_USHORT = 6,
    IT_INT = 7,
    IT_UINT = 8,
    IT_LONG = 9,
    IT_ULONG = 10,
    IT_LONGLONG = 11,
    IT_ULONGLONG = 12,
    IT_FLOAT = 13,
    IT_SHORTDOUBLE = 14,
    IT_DOUBLE = 15,
    IT_LONGDOUBLE = 16,
    IT_17 = 17,
    IT_18 = 18,
    IT_VEC2X32FLOAT = 19,
    IT_20 = 20,
    IT_21 = 21,
    IT_22 = 22,
    IT_23 = 23,
    IT_24 = 24
} IntegralType;

struct TypeIntegral {
    TypeType type;
    SInt32 size;
    unsigned char integral;
};

struct TypeEnum {
    TypeType type;
    SInt32 size;
    NameSpace* nspace;
    ObjEnumConst* enumlist;
    Type* enumtype;
    HashNameNode* enumname;
};

struct TypeStruct {
    TypeType type;
    SInt32 size;
    HashNameNode* name;
    StructMember* members;
#if MWCC_ARM
    // b137: 0x12 bytes, align before stype, and a flag byte (CParser_Setup sets bit 0 of
    // catchinfostruct's and ptmstruct's)
    SInt16 align;
    char stype;
    UInt8 flags;
#else
    char stype;
    SInt16 align;
#endif
};

struct StructMember {
    StructMember* next;
    Type* type;
    HashNameNode* name;
    SInt32 offset;
    UInt32 qual;
};

enum {
    STRUCT_TYPE_STRUCT = 0,
    STRUCT_TYPE_UNION = 1,
    STRUCT_TYPE_CLASS = 2,
    STRUCT_TYPE_MAX = 3,
    STRUCT_VECTOR_UCHAR = 4,
    STRUCT_VECTOR_SCHAR = 5,
    STRUCT_VECTOR_BCHAR = 6,
    STRUCT_VECTOR_USHORT = 7,
    STRUCT_VECTOR_SSHORT = 8,
    STRUCT_VECTOR_BSHORT = 9,
    STRUCT_VECTOR_UINT = 10,
    STRUCT_VECTOR_SINT = 11,
    STRUCT_VECTOR_BINT = 12,
    STRUCT_VECTOR_FLOAT = 13,
    STRUCT_VECTOR_PIXEL = 14
};

struct ClassList {
    ClassList* next;
    TypeClass* base;
    SInt32 offset;
    SInt32 voffset;
#if MWCC_ARM
    UInt32 unk10; // b137: access at +0x14 (CClass_GetPathAccess); not known yet
#endif
    AccessType access;
    Boolean is_virtual;
};

struct VClassList {
    VClassList* next;
    TypeClass* base;
    SInt32 offset;
    SInt32 voffset;
    Boolean has_override;
#if MWCC_ARM
    UInt8 unk11
        [0xF]; // b137: 0x20 bytes (AddVBaseToList); base at +4 and offset at +8, the rest not known yet
#endif
};

struct ClassFriend {
    ClassFriend* next;
    union {
        TypeClass* theclass;
        Object* obj;
    } u;
    Boolean isclass;
};

struct BClassList {
    BClassList* next;
    Type* type;
};

struct VTable {
    Object* object;
    TypeClass* owner;
    SInt32 offset;
    SInt32 size;
#if MWCC_ARM
    UInt8 unk10[0x12]; // b137: 0x22 bytes (CABI_AddVTable); the new fields are not known yet
#endif
};

struct TypeClass {
    TypeType type;
    SInt32 size;
    NameSpace* nspace;
    HashNameNode* classname;
    ClassList* bases;
#if MWCC_OLD
    VClassList* vbases;
    ObjMemberVar* ivars;
#if !MWCC_OLD_LATE
    ClassFriend* friends;
#endif
#else
    VClassList* vbases;
    ObjMemberVar* ivars;
#if !MWCCPSP
    ClassFriend* friends;
#endif
#endif
    VTable* vtable;
    SOMInfo* sominfo;
#if !MWCC_OLD || OLD_IS(OLD_233)
// b69: no Objective-C (CDecl_CompleteType reads flags at +0x26); 2.3.3 has it
// (flags at +0x2A, dispmap.py: CABI/CClass), its back end too
#if OLD_IS(OLD_233)
    ObjCInfo* objcinfo;
#endif
#endif
#if MWCC_ARM
    UInt32 flags; // b137: 32 bits at +0x22 (CClass_IsTrivialCopyClass tests 0x20000)
#else
    UInt16 flags;
#endif
    SInt8 mode;
    SInt8 action;
    SInt16 align;
    UInt8 eflags;
#if MWCC_ARM
    UInt8 unk2B[6]; // b137: 0x32 bytes (TemplClass's templ__params at +0x3E); not known yet
#endif
#if MWCC_OLD
};

#else
#if MWCCPSP
    // 3.0.1 has no friends (kept in a list in CClass.c) or objcinfo (no
    // Objective-C): vtable is at +0x1C, flags at +0x24, size 0x2C
#endif
};
#if MWCCPSP

#define CLASS_OBJCINFO(tclass) ((ObjCInfo*)NULL)
#endif

#endif
enum {
    CLASS_MODE_STRUCT = 0,
    CLASS_MODE_UNION = 1,
    CLASS_MODE_CLASS = 2
};

enum {
    CLASS_HANDLEOBJECT = 1,
    CLASS_COMPLETED = 2,
    CLASS_ABSTRACT = 8,
    CLASS_SINGLE_OBJECT = 0x10,
    CLASS_HAS_VBASES = 0x20,
    CLASS_IS_CONVERTIBLE = 0x40,
    CLASS_IS_TEMPL = 0x100,
    CLASS_IS_TEMPL_INST = 0x800,
    CLASS_IS_TEMPL_ANY = CLASS_IS_TEMPL | CLASS_IS_TEMPL_INST,
    CLASS_EMPTY = 0x1000,
    CLASS_COM_OBJECT = 0x2000,
    CLASS_VBASE_CTOR_OFFSET = 0x8000
};

enum {
    CLASS_EFLAGS_INTERNAL = 1,
    CLASS_EFLAGS_IMPORT = 2,
    CLASS_EFLAGS_EXPORT = 4,
    CLASS_EFLAGS_STRUCT_ALIGN = 0xF0
};

enum {
    CLASS_ACTION_NONE = 0,
    CLASS_ACTION_KEY_FUNCTION = 1,
    CLASS_ACTION_UNUSED = 2,
    CLASS_ACTION_JAVA = 3
};

struct ExceptSpecList {
    ExceptSpecList* next;
    Type* type;
    UInt32 qual;
};

struct FuncArg {
    FuncArg* next;
    HashNameNode* name;
    ENode* dexpr;
    Type* type;
    UInt32 qual;
    SInt16 sclass;
    Boolean is_array;
#if !MWCC_OLD
#if MWCCPSP
    Boolean is_deferred; // 3.0.1: the default argument is parsed later
#endif
#endif
};

struct TypeFunc {
    TypeType type;
    SInt32 size;
    FuncArg* args;
    ExceptSpecList* exspecs;
    Type* functype;
    UInt32 qual;
    UInt32 flags;
#if MWCC_ARM
    // b137: TypeMethod's theclass at +0x1E (CScope_SetFunctionScope); CDecl_ParseDirectFuncDecl
    // ors DeclInfo's +0x7C into the second half
    UInt16 unk1A;
    UInt16 unk1C;
#endif
};

enum {
    FUNC_PASCAL = 1,
    FUNC_DEFINED = 2,
    FUNC_KEY_FUNCTION = 4,
    FUNC_PURE = 8,
    FUNC_METHOD = 0x10,
    FUNC_OVERRIDE = 0x20,
    FUNC_CONVERSION = 0x40,
    FUNC_PTM = 0x80,
    FUNC_AUTO_GENERATED = 0x100,
    FUNC_INTRINSIC = 0x200,
#if OLD_IS(OLD_233)
    // 2.3.3 tests 0x400 where GC 2.0 tests FUNC_IS_TEMPL (CExpr_IsTemplateFunc
    // 0x46F7F0 and 15 more aligned sites); NOTHROW takes the freed value (unverified)
    FUNC_NOTHROW = 0x100000,
#else
    FUNC_NOTHROW = 0x400,
#endif
    FUNC_AUTO_INLINE = 0x800,
#if OLD_IS(OLD_233)
    // 2.3.3: CClass_IsConstructor (0x462CA0) tests 0x2000, CClass_IsDestructor
    // (0x462CD0) 0x4000; FUNC_OBJC_METHOD's value is unverified
    FUNC_OBJC_METHOD = 0x1000,
    FUNC_IS_CTOR = 0x2000,
    FUNC_IS_DTOR = 0x4000,
#else
    FUNC_IS_CTOR = 0x1000,
    FUNC_IS_DTOR = 0x2000,
    FUNC_OBJC_METHOD = 0x4000,
#endif
    FUNC_CONST = 0x8000,
    FUNC_VOLATILE = 0x10000,
    FUNC_FLAGS_CV = FUNC_CONST | FUNC_VOLATILE,
#if OLD_IS(OLD_233)
    FUNC_IS_TEMPL = 0x400,
#else
    FUNC_IS_TEMPL = 0x100000,
#endif
#if OLD_IS(OLD_233)
    // 2.3.3: CInline_AddInlineFunctionAction (0x46D2C0) sets 0x800000 and 0x8000000,
    // CClass_FindOVFunc (0x463AD0) and CClass_GetCovariantType 0x20000000
    FUNC_TEMPLATE_ACTION = 0x800000,
    FUNC_COVARIANT = 0x20000000,
    FUNC_IS_TEMPL_INSTANCE = 0x8000000,
#else
    FUNC_TEMPLATE_ACTION = 0x200000,
    FUNC_COVARIANT = 0x400000,
    FUNC_IS_TEMPL_INSTANCE = 0x800000,
#endif
    FUNC_IS_TEMPL_ANY = FUNC_IS_TEMPL | FUNC_IS_TEMPL_INSTANCE,
    FUNC_FLAGS_4000000 = 0x4000000,
#if MWCC_ARM
    FUNC_FLAGS_ARM_40000000 =
        0x40000000, // b137 sets it on new function types (CDecl_NewConvFuncType)
#endif
#if MWCC_OLD
    FUNC_FLAGS_10000000 = 0x10000000
};
#if MWCC_OLD_LATE
// b52 (is_typeequal 0x4F...: and 0xF0018001): the cv qualifiers count too
#define FUNC_CALL_CONV_MASK (0xF0000000 | FUNC_PASCAL | FUNC_FLAGS_CV)
#elif OLD_IS(OLD_233)
// 2.3.3 (is_typeequal 0x42EEA0: and 0x17000001): FUNC_COVARIANT's 0x20000000 is not among them
#define FUNC_CALL_CONV_MASK (0x17000000 | FUNC_PASCAL)
#else
#define FUNC_CALL_CONV_MASK (0xF0000000 | FUNC_PASCAL)
#endif
#else
    FUNC_FLAGS_10000000 = 0x10000000
};
#if MWCCPSP
#define FUNC_CALL_CONV_MASK 0xF0018001 // 3.0.1: every comparison in the exe uses this
#else
#define FUNC_CALL_CONV_MASK (0xF0000000 | FUNC_PASCAL)
#endif
#endif

struct TypeMemberFunc {
    TypeType type;
    SInt32 size;
    FuncArg* args;
    ExceptSpecList* exspecs;
    Type* functype;
    UInt32 qual;
    UInt32 flags;
#if MWCC_ARM
    UInt16 unk1A; // as TypeFunc's
    UInt16 unk1C;
#endif
    TypeClass* theclass;
    SInt32 vtbl_index;
    SInt32 funcid;
    Boolean is_static;
};

struct TypeBitfield {
    TypeType type;
    SInt32 size;
    Type* bitfieldtype;
    char offset;
    char bitlength;
#if !MWCC_OLD
    char suppressAlignment;
#endif
#if VERSION == VERSION_GC_2_5
    char declsize;
    char x0e;
#endif
};

typedef enum TypeTemplDepType {
    TEMPLDEP_ARGUMENT,
    TEMPLDEP_QUALNAME,
    TEMPLDEP_TEMPLATE,
    TEMPLDEP_ARRAY,
    TEMPLDEP_QUALTEMPL,
    TEMPLDEP_BITFIELD
} TypeTemplDepType;

struct TypeTemplDep {
#if MWCC_OLD
    TypeType type;
    SInt32 size;
    TypeTemplDepType dtype;
#else
    TypeType type;
    SInt32 size;
#if MWCCPSP
    UInt8 dtype; // a byte in 3.0.1 (CParser_ParseTypeID)
#else
    TypeTemplDepType dtype;
#endif
#endif
    union {
        TemplParamID pid;
        struct {
            TypeTemplDep* type;
            HashNameNode* name;
        } qual;
        struct {
            TemplClass* templ;
            TemplArg* args;
        } templ;
        struct {
            Type* type;
            ENode* index;
        } array;
        struct {
            TypeTemplDep* type;
            TemplArg* args;
        } qualtempl;
        struct {
            Type* type;
            ENode* size;
        } bitfield;
#if !MWCC_OLD
#if MWCCPSP
        ENode* typeofexpr; // TEMPLDEP_TYPEOF
#endif
#endif
    } u;
};
#if !MWCC_OLD
#if MWCCPSP
#define TEMPLDEP_TYPEOF 8 // 3.0.1: __typeof__ of a template-dependent expression
#endif
#endif

#if !MWCC_OLD
#if MWCCPSP
// 3.0.1 array types (CDecl_NewArrayType, 0x4C3110) carry the element count
typedef struct TypeArray301 {
    TypeType type;
    SInt32 size;
    Type* target;
    UInt32 qual;
    SInt32 count; // size / target->size, 0 if the element size is unknown
#if MWCC_ARM
    UInt8 unk12[2]; // b137: 0x14 bytes (CDecl_NewArrayType); not known yet
#endif
} TypeArray301;
#endif
#if MWCCPSP

#endif
#endif
struct TypeMemberPointer {
    TypeType type;
    SInt32 size;
    Type* ty1;
    Type* ty2;
    UInt32 qual;
};

struct TypePointer {
    TypeType type;
    SInt32 size;
    Type* target;
    UInt32 qual;
};

struct TypeObjCID {
    TypePointer pointer;
    ObjCProtocolList* protocols;
    short x12;
};

struct TypeList {
    TypeList* next;
    Type* type;
#if MWCC_OLD
};

#pragma pack(pop)
#else
};

#if !MWCCPSP || MWCC_ARM
#pragma pack(pop)
#endif
#endif

#define TYPE(ty) ((Type*)(ty))
#define TYPE_INTEGRAL(ty) ((TypeIntegral*)(ty))
#define TYPE_ENUM(ty) ((TypeEnum*)(ty))
#define TYPE_STRUCT(ty) ((TypeStruct*)(ty))
#define TYPE_CLASS(ty) ((TypeClass*)(ty))
#define TYPE_FUNC(ty) ((TypeFunc*)(ty))
#define TYPE_METHOD(ty) ((TypeMemberFunc*)(ty))
#define TYPE_BITFIELD(ty) ((TypeBitfield*)(ty))
#define TYPE_TEMPLATE(ty) ((TypeTemplDep*)(ty))
#define TYPE_MEMBER_POINTER(ty) ((TypeMemberPointer*)(ty))
#define TYPE_POINTER(ty) ((TypePointer*)(ty))
#define TPTR_TARGET(ty) (TYPE_POINTER(ty)->target)
#define TPTR_QUAL(ty) (TYPE_POINTER(ty)->qual)
#define TYPE_OBJC_ID(ty) ((TypeObjCID*)(ty))

#define IS_TYPE_VOID(ty) ((ty)->type == TYPEVOID)
#define IS_TYPE_INT(ty) ((ty)->type == TYPEINT)
#define IS_TYPE_ENUM(ty) ((ty)->type == TYPEENUM)
#define IS_TYPE_INT_OR_ENUM(ty) (IS_TYPE_INT(ty) || IS_TYPE_ENUM(ty))
#define IS_TYPE_FLOAT(ty) ((ty)->type == TYPEFLOAT)
#define IS_TYPE_INT_OR_FLOAT(ty) (IS_TYPE_INT(ty) || IS_TYPE_FLOAT(ty))
#define IS_TYPE_STRUCT(ty) ((ty)->type == TYPESTRUCT)
#define IS_TYPE_CLASS(ty) ((ty)->type == TYPECLASS)
#define IS_TYPE_SOM_CLASS(ty) ((ty)->type == TYPECLASS && TYPE_CLASS(ty)->sominfo)
#if MWCC_OLD
#if OLD_IS(OLD_233)
#define B69_OBJCINFO(tclass) ((tclass)->objcinfo)
#else // no Objective-C in b69 (TypeClass has no objcinfo)
#define B69_OBJCINFO(tclass) ((ObjCInfo*)0)
#endif
#define IS_TYPE_OBJC_CLASS(ty) ((ty)->type == TYPECLASS && B69_OBJCINFO(TYPE_CLASS(ty)))
#else
#define IS_TYPE_OBJC_CLASS(ty) ((ty)->type == TYPECLASS && TYPE_CLASS(ty)->objcinfo)
#endif
#define IS_TYPE_FUNC(ty) ((ty)->type == TYPEFUNC)
#define IS_TYPEFUNC_METHOD(ty) ((ty)->flags & FUNC_METHOD)
#define IS_TYPE_METHOD(ty) (IS_TYPE_FUNC(ty) && IS_TYPEFUNC_METHOD(TYPE_FUNC(ty)))
#define IS_TYPE_NONMETHOD(ty) (IS_TYPE_FUNC(ty) && !IS_TYPEFUNC_METHOD(TYPE_FUNC(ty)))
#define IS_TYPE_NONSTATIC_METHOD(ty) (IS_TYPE_METHOD(ty) && !TYPE_METHOD(ty)->is_static)
#define IS_TYPE_STATIC_METHOD(ty) (IS_TYPE_METHOD(ty) && TYPE_METHOD(ty)->is_static)
#if MWCC_OLD
#define IS_TYPEFUNC_NONSTATIC_METHOD(ty) (IS_TYPEFUNC_METHOD(ty) && !TYPE_METHOD(ty)->is_static)
#define IS_TYPE_TEMPLATE(ty) ((ty)->type == TYPETEMPLATE)
#define IS_TYPE_POINTER(ty) ((ty)->type == TYPEPOINTER || (ty)->type == TYPEARRAY)
#else
#define IS_TYPEFUNC_NONSTATIC_METHOD(ty) (IS_TYPEFUNC_METHOD(ty) && !TYPE_METHOD(ty)->is_static)
#define IS_TYPE_TEMPLATE(ty) ((ty)->type == TYPETEMPLATE)
#if MWCCPSP
#define IS_TYPE_POINTER(ty) ((ty)->type == TYPEPOINTER)
#else
#define IS_TYPE_POINTER(ty) ((ty)->type == TYPEPOINTER || (ty)->type == TYPEARRAY)
#endif
#endif
#define IS_TYPE_POINTER_ONLY(ty) ((ty)->type == TYPEPOINTER)
#define IS_TYPE_REFERENCE(ty) ((ty)->type == TYPEPOINTER && (TYPE_POINTER(ty)->qual & Q_REFERENCE))
#define IS_TYPEPOINTER_REFERENCE(ty) ((ty)->qual & Q_REFERENCE)
#define IS_TYPE_ARRAY(ty) ((ty)->type == TYPEARRAY)
#define IS_TYPE_BITFIELD(ty) ((ty)->type == TYPEBITFIELD)
#define IS_TYPE_TEMPLDEPEXPR(ty) ((ty)->type == TYPETEMPLDEPEXPR)
#if !MWCC_OLD
#if MWCCPSP
extern unsigned char CTemplTool_IsTemplDepExpr(struct ENode* expr); // 3.0.1
#define ENODE_IS_TEMPLDEPEXPR(expr) CTemplTool_IsTemplDepExpr(expr)
#else
#endif
#endif
#define IS_TYPESTRUCT_VECTOR(ty) \
    ((ty)->stype >= STRUCT_VECTOR_UCHAR && (ty)->stype <= STRUCT_VECTOR_PIXEL)
#define IS_TYPE_VECTOR(ty) ((ty)->type == TYPESTRUCT && IS_TYPESTRUCT_VECTOR(TYPE_STRUCT(ty)))
#define IS_TYPE_NONVECTOR_STRUCT(ty) \
    ((ty)->type == TYPESTRUCT && !IS_TYPESTRUCT_VECTOR(TYPE_STRUCT(ty)))
#define IS_TYPE_MEMBERPOINTER(ty) ((ty)->type == TYPEMEMBERPOINTER)
#define IS_TYPE_4BYTES_MEMBERPOINTER(ty) (((ty)->type == TYPEMEMBERPOINTER) && ((ty)->size == 4u))
#define IS_TYPE_12BYTES_MEMBERPOINTER(ty) (((ty)->type == TYPEMEMBERPOINTER) && ((ty)->size == 12u))
#define TYPE_FITS_IN_REGISTER(ty) \
    (((ty)->type == TYPEINT) || \
     ((ty)->type == TYPEENUM) || \
     (IS_TYPE_POINTER(ty) && ((ty)->type != TYPEARRAY)) || \
     IS_TYPE_4BYTES_MEMBERPOINTER(ty))
#define TYPE_IS_8BYTES(ty) \
    ((((ty)->type == TYPEINT) || ((ty)->type == TYPEENUM)) && ((ty)->size == 8))
#define TYPE_FITS_IN_REGISTER_2(ty) \
    (((ty)->type == TYPEINT) || \
     ((ty)->type == TYPEENUM) || \
     IS_TYPE_POINTER(ty) || \
     IS_TYPE_4BYTES_MEMBERPOINTER(ty))
#define IS_TYPE_VEC2X32FLOAT(ty) \
    (IS_TYPE_FLOAT(ty) && TYPE_INTEGRAL(ty)->integral == IT_VEC2X32FLOAT)
#define IS_TYPE_FLOAT_NOT_VEC2X32FLOAT(ty) ((ty)->type == TYPEFLOAT && !IS_TYPE_VEC2X32FLOAT(ty))
#if MWCC_OLD
#define TYPE_IS_SOFT_FLOAT(ty) (COPTS_X.soft_float && IS_TYPE_FLOAT_NOT_VEC2X32FLOAT(ty))
#else
#if MWCCPSP
#define TYPE_IS_SOFT_FLOAT(ty) (COPTS_GONE(soft_float) && IS_TYPE_FLOAT_NOT_VEC2X32FLOAT(ty))
#else
#define TYPE_IS_SOFT_FLOAT(ty) (copts.soft_float && IS_TYPE_FLOAT_NOT_VEC2X32FLOAT(ty))
#endif
#endif
#define TYPE_IS_GPR_PAIR(ty) (TYPE_IS_8BYTES(ty) || (TYPE_IS_SOFT_FLOAT(ty) && (ty)->size != 4))

#define OBJ_GET_TARGET_VOLATILE(obj) \
    (IS_TYPE_POINTER((obj)->type) ? (TYPE_POINTER((obj)->type)->qual & Q_VOLATILE) \
                                  : ((obj)->qual & Q_VOLATILE))
#define OBJ_GET_TARGET_CONST(obj) \
    (IS_TYPE_POINTER((obj)->type) ? (TYPE_POINTER((obj)->type)->qual & Q_CONST) \
                                  : ((obj)->qual & Q_CONST))

#ifdef __cplusplus
}
#endif

#endif
