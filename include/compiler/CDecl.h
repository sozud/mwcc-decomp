#include "compiler/mwcc_core.h"
#ifndef COMPILER_CDECL_H
#define COMPILER_CDECL_H

#include "compiler/common.h"
#include "compiler/types.h"

#if MWCC_OLD
#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)
#else
#ifdef __cplusplus
extern "C" {
#endif
#if MWCCPSP

#endif
#if MWCCPSP
// 3.0.1: a type named through a base class path, queued by
// CParser_GetDeclSpecs and access-checked once the declaration is added
// (func_00500E90 -> CClass_CheckPathAccess).
typedef struct DeclAccessCheck {
    struct DeclAccessCheck* next;
    BClassList* path;
    void* unk08; // NameResult.memberclass
    HashNameNode* name;
    UInt8 access;
} DeclAccessCheck;
#endif

#pragma pack(push, 2)
#endif
struct ClassLayout {
    ObjBase** objlist;
    ObjMemberVar* vtable_ivar;
    UInt16 lex_order_count;
    UInt16 firstVirtualSlot;
    Boolean has_vtable;
};

struct DeclInfo {
#if MWCC_ARM
    // b137: 0x94 bytes (CDecl_UnpackDeclInfo). Placed by CDecl_UnpackDeclInfo (nspace +0x10, name
    // +0x18, expltargs +0x38, storageclass +0x4E, section +0x56, exportflags +0x57,
    // has_expltargs +0x66), CParser_NewGlobalDataObject (is_extern_c +0x61),
    // CDecl_NewConvFuncType (isType +0x5C) and CParser_UpdateObject (interruptflags +0x91,
    // reginfo +0x92); the fields between them keep 3.0.1's order, and unk0C, operator_token,
    // missingTypeSpecifier and the unknown runs are placed provisionally
    Type* thetype;
    UInt32 qual;
    UInt32 qualseen;
    UInt32 unk0C;
    NameSpace* nspace;
    void* unk10;
    HashNameNode* name;
    Object* resolvedObject;
    NameSpaceObjectList* resolvedObjects;
    FuncArg* parameterNames;
    NameSpace* parameterScope;
    Type* templateType;
    ENode* arrayBound;
    TemplClass* pendingClass;
    TemplArg* expltargs;
    TemplParam* templateParameters;
    struct TemplateScopeState* templateScope;
    TemplateFunction* templateFunction;
    void* unk44list;
    SInt16 operator_token; // +0x4C (CDecl_ParseOperatorDecl)
    SInt16 storageclass;
    UInt8 requireTemplateClassMember;
    UInt8 unk51[5];
    UInt8 section;
    UInt8 exportflags;
    Boolean hasParameterNames;
    Boolean oldStyleParameters;
    Boolean isNewExpression;
    Boolean hasArrayDimension;
    Boolean isType;
    Boolean parserOption;
    Boolean isConstructor;
    Boolean in_friend_decl;
    Boolean isFriendDeclaration;
    Boolean is_extern_c;
    Boolean isNewTypeId;
    Boolean allowZeroLengthArray;
    Boolean allowTemplateArguments;
    Boolean missingTypeSpecifier;
    Boolean has_expltargs;
    Boolean hasTypename;
    Boolean isConversionOperator;
    Boolean isTypeID;
    Boolean allowTemplateName;
    Boolean isTemplateName;
    Boolean unk64;
    Boolean defines_tag;
    UInt8 unk66[2];
    UInt8 unk70[3];
    Boolean unk73; // +0x73: the function type gets 0x20000 (CDecl_ParseDirectFuncDecl)
    Boolean unk74; // +0x74: the function type gets 0x80000
    UInt8 unk75[7];
    UInt16 unk7C; // +0x7C: or-ed into the function type's +0x1C
    UInt8 unk7E[2];
    CPrepFileInfo* file; // +0x80 (CBrowse_BeginClass)
    CPrepFileInfo* file2; // +0x84
    SInt32 sourceoffset; // +0x88
    Boolean firstDeclaration;
    UInt8 unk8D;
    UInt16 interruptkind; // +0x8E: interrupt("IRQ") 1, FIQ 2, SWI 4, ABORT 8, UNDEF 0x20
    UInt8 unk90;
#if ARM_SINCE(136) // b131 has none: reginfo is at +0x91 (CParser_UpdateObject)
    UInt8 interruptflags;
#endif
    ObjRegInfo reginfo;
#else
#if MWCC_OLD
    Type* thetype;
    UInt32 qual;
#if MWCC_OLD_LATE
    // b52 has 3.0.1's head (CDecl_UnpackDeclInfo 0x44A090: nspace +0x0C, name
    // +0x14, expltargs +0x34, storageclass +0x4C, has_expltargs +0x5E; sizeof 0x78)
    UInt32 qualseen;
#endif
    NameSpace* nspace;
#if MWCC_OLD_LATE
    void* unk10;
#endif
#else
    Type* thetype;
    UInt32 qual;
#if MWCCPSP
    UInt32 qualseen; // 3.0.1: cv-qualifiers already seen (CParser_GetDeclSpecs)
    NameSpace* nspace;
    void* unk10; // 3.0.1
#else
    NameSpace* nspace;
#endif
#endif
    HashNameNode* name;
    Object* resolvedObject;
    NameSpaceObjectList* resolvedObjects;
    FuncArg* parameterNames;
    NameSpace* parameterScope;
    Type* templateType;
    ENode* arrayBound;
    TemplClass* pendingClass;
    TemplArg* expltargs;
    TemplParam* templateParameters;
#if !OLD_IS(OLD_233)
    struct TemplateScopeState* templateScope;
#endif
    TemplateFunction* templateFunction;
#if MWCC_OLD_LATE
    void* unk44list; // 3.0.1's
#endif
#if !MWCC_OLD
#if MWCCPSP
    void* unk44list; // 3.0.1: a list CDecl_TypedefDeclarator hands to func_00500E90
#endif
#endif
#if !OLD_IS(OLD_233)
    UInt8 requireTemplateClassMember;
#endif
#if MWCC_OLD
    SInt16 operator_token;
    SInt16 storageclass;
    UInt8 section;
#else
    SInt16 operator_token;
    SInt16 storageclass;
#if MWCCPSP
    UInt8 section; // 3.0.1: a byte
#else
    SInt16 section;
#endif
#endif
    UInt8 exportflags;
    Boolean hasParameterNames;
    Boolean oldStyleParameters;
    Boolean isNewExpression;
    Boolean hasArrayDimension;
    Boolean missingTypeSpecifier;
    Boolean isType;
    Boolean parserOption;
    Boolean isConstructor;
    Boolean in_friend_decl;
    Boolean isFriendDeclaration;
    Boolean is_extern_c;
    Boolean isNewTypeId;
#if OLD_IS(OLD_233)
    // 2.3.3: requireTemplateClassMember at +0x4A (0x47D410, the explicit
    // specialization: set with allowTemplateArguments +0x4C, tested after
    // scandeclaratorlist); allowZeroLengthArray +0x4B (scandirectdecl1),
    // has_expltargs +0x4D (CDecl_PackDeclInfo), hasTypename +0x4E
    // (CParser_GetDeclSpecs), file +0x50; nothing reads +0x4F (GetDeclSpecs
    // has no isTypeID/allowTemplateName, CDecl_ParseOperatorDecl 0x448030 sets
    // no isConversionOperator), and 0x5C bytes end at sourceoffset
    // (CDecl_UnpackDeclInfo memclrw 0x5C)
    UInt8 requireTemplateClassMember;
#endif
    Boolean allowZeroLengthArray;
    Boolean allowTemplateArguments;
    Boolean has_expltargs;
    Boolean hasTypename;
#if !OLD_IS(OLD_233)
    Boolean isConversionOperator;
    Boolean isTypeID;
    Boolean allowTemplateName;
    Boolean isTemplateName;
#endif
#if MWCC_OLD_LATE
    // b52's six more bytes before file (sizeof 0x78); 3.0.1 has unk64,
    // defines_tag, 2 bytes, unk68 here. Placement unverified
    Boolean unk64;
    Boolean defines_tag;
    SInt32 unk68;
#endif
#if !MWCC_OLD
#if MWCCPSP
    // 3.0.1: file at +0x6C, firstDeclaration at +0x78, sizeof 0x7C
    // (CDecl_FunctionDeclarator, CParser_ParseObject)
    Boolean unk64;
    Boolean defines_tag; // +0x65: set when a tag's body follows (scanenum)
    UInt8 unk66[2];
    SInt32 unk68;
#endif
#endif
    CPrepFileInfo* file;
    CPrepFileInfo* file2;
    SInt32 sourceoffset;
#if !OLD_IS(OLD_233)
    Boolean firstDeclaration;
#endif
#if OLD_IS(OLD_233)
    // 2.3.3: storage class at +0x3A (CParser_NewLocalDataObject 0x42E8DA), the
    // export flags at +0x3D (dispmap.py: 0x40/0x43 -> 0x3A/0x3D): one pointer and
    // the byte before operator_token fewer; which pointer is unverified, these two
    // are gone (requireTemplateClassMember moved to +0x4A)
#endif
#if !MWCC_OLD
    UInt8 interruptflags;
    ObjRegInfo reginfo;
#if MWCCPS2
#if MWCCPSP_NATIVE
    char* ps2_unk7C; // natively a pointer's room: CParser_UpdateObject reads a pointer here
#else
    UInt8 ps2_unk7C
        [4]; // mwccps2 b210: sizeof 0x80 (CDecl_UnpackDeclInfo clears 0x80); placement unverified
#endif
#endif
#endif
#endif
};

#if OLD_IS(OLD_233)
// DeclInfo fields 2.3.3 does not have: reading them gives FALSE/NULL
#define DI_ISCONVERSIONOPERATOR(d) 0
#define DI_ISTYPEID(d) 0
#define DI_ALLOWTEMPLATENAME(d) 0
#define DI_ISTEMPLATENAME(d) 0
#define DI_FIRSTDECLARATION(d) 0
#define DI_TEMPLATESCOPE(d) ((struct TemplateScopeState*)0)
#else
#define DI_ISCONVERSIONOPERATOR(d) ((d)->isConversionOperator)
#define DI_ISTYPEID(d) ((d)->isTypeID)
#define DI_ALLOWTEMPLATENAME(d) ((d)->allowTemplateName)
#define DI_ISTEMPLATENAME(d) ((d)->isTemplateName)
#define DI_FIRSTDECLARATION(d) ((d)->firstDeclaration)
#define DI_TEMPLATESCOPE(d) ((d)->templateScope)
#endif

struct BigDeclInfo {
    DeclInfo declinfo;
    DeclInfo declinfo2;
    Boolean unused;
    Boolean valid;
#if !MWCC_OLD
#if MWCCPS2
    UInt8 ps2_pad[2]; // mwccps2 b210: sizeof 0x104 (scanstructdeclarationlist clears 0x104)
#endif
#endif
};
#pragma pack(pop)

extern AccessType global_access;

extern Type* CDecl_NewStructType(SInt32 size, SInt16 align);
extern Type* CDecl_NewArrayType(Type* type, SInt32 size);
extern Type* CDecl_NewPointerType(Type* type);
extern Type* CDecl_NewRefPointerType(Type* type);
extern TypeTemplDep* CDecl_NewTemplDepType(TypeTemplDepType tdt);
extern void CDecl_SetResultReg(TypeFunc* tfunc);
extern void CDecl_SetFuncFlags(TypeFunc* tfunc, UInt32 flags);
extern void CDecl_NewConvFuncType(DeclInfo* declinfo);
extern void CDecl_CompleteType(Type* type);
extern Boolean IsCompleteType(Type* type);
extern Boolean CanAllocObject(Type* type);
extern Boolean CanCreateObject(Type* type);
extern void makethetypepointer(DeclInfo* declinfo, UInt32 qual);
extern void CDecl_AddThisPointerArgument(TypeFunc* tfunc, TypeClass* tclass);
extern void CDecl_MakePTMFuncType(TypeFunc* tfunc);
extern void CDecl_AddArgument(TypeFunc* tfunc, Type* argtype);
extern Boolean CDecl_CheckArrayIntegr(Type* type);
extern void CDecl_ParseDirectFuncDecl(DeclInfo* declinfo);
extern void makememberpointertype(DeclInfo* declinfo, TypeClass* tclass, UInt32 qual);
extern void scandeclarator(DeclInfo* declinfo);
extern void conversion_type_name(DeclInfo* declinfo);
extern Object* CDecl_GetFunctionObject(
#if MWCC_OLD
    DeclInfo* declinfo, NameSpace* nspace, Boolean* firstDecl, Boolean matchTemplate
);
extern void CDecl_TypedefDeclarator(DeclInfo* declinfo);
#else
    DeclInfo* declinfo, NameSpace* nspace, Boolean* firstDecl, Boolean matchTemplate
);
#if MWCCPSP
extern void CDecl_TypedefDeclarator(DeclInfo* declinfo, AccessType access); // 3.0.1
#else
extern void CDecl_TypedefDeclarator(DeclInfo* declinfo);
#endif
#endif
extern Boolean CDecl_FunctionDeclarator(
    DeclInfo* declinfo, NameSpace* nspace, Boolean allowDefinition, Boolean unused
);
extern void scandeclaratorlist(DeclInfo* declinfo);
extern void CDecl_ComputeUnderlyingEnumType(TypeEnum* tenum);
extern void scanenum(DeclInfo* declinfo);
extern void CDecl_ScanStructDeclarator(BigDeclInfo* bde);
extern void scanstruct(DeclInfo* declinfo, short structtype);
extern TypeMemberFunc* CDecl_MakeTypeMemberFunc(
    TypeFunc* tfunc, TypeClass* tclass, Boolean isStatic
);
#if MWCC_OLD
extern void CDecl_PackDeclInfo(PackedDeclInfo* packed, DeclInfo* declinfo);
extern void CDecl_UnpackDeclInfo(DeclInfo* declinfo, PackedDeclInfo* packed);
#if MWCC_OLD_LATE
#define CDecl_AddFriend CClass_AddFriend // b52 keeps friends in CClass.c, like 3.0.1
extern void CClass_AddFriend(TypeClass* tclass, Object* friendfunc, TypeClass* friendclass);
#else
extern void CDecl_AddFriend(TypeClass* tclass, Object* friendfunc, TypeClass* friendclass);
#endif
#else
extern void CDecl_PackDeclInfo(PackedDeclInfo* packed, DeclInfo* declinfo);
extern void CDecl_UnpackDeclInfo(DeclInfo* declinfo, PackedDeclInfo* packed);
#if MWCCPSP
#define CDecl_AddFriend CClass_AddFriend // 3.0.1 keeps friends in CClass.c
extern void CClass_AddFriend(TypeClass* tclass, Object* friendfunc, TypeClass* friendclass);
#else
extern void CDecl_AddFriend(TypeClass* tclass, Object* friendfunc, TypeClass* friendclass);
#endif
#endif
extern Boolean CDecl_CheckCtorIntegrity(FuncArg* args, TypeClass* tclass);
extern void CDecl_MakeVBaseList(TypeClass* tclass);
extern Boolean CDecl_CheckNewBase(TypeClass* tclass, TypeClass* baseclass, Boolean is_virtual);
extern TypeMemberFunc* CDecl_MakeDefaultDtorType(TypeClass* tclass, Boolean is_virtual);
extern void CDecl_CompleteClass(ClassLayout* decle, TypeClass* tclass);
extern TypeClass* CDecl_DefineClass(
    NameSpace* nspace,
    HashNameNode* name,
    TypeClass* tclass,
    short mode,
    Boolean asTypeName,
    Boolean addName
);
extern void CDecl_ParseClassDeclSpec(UInt8* declspec);
extern void CDecl_ParseClass(
    DeclInfo* declinfo, short mode, Boolean lexAfterBody, UInt8 class_declspec
);

#ifdef __cplusplus
}
#endif

#endif
