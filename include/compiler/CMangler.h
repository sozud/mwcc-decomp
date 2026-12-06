#include "compiler/mwcc_core.h"
#ifndef COMPILER_CMANGLER_H
#define COMPILER_CMANGLER_H

#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

extern HashNameNode* constructor_name_node;
extern HashNameNode* destructor_name_node;
extern HashNameNode* asop_name_node;

extern void CMangler_Setup(void);
#if MWCCPSP
extern void func_004A16C0(Statement* stmts, char* name, char* title);
extern void func_004A16D0(void);
extern void func_004A16E0(void);
#endif
#if MWCC_ARM
// b137 (CManglerIA64.c, the Itanium C++ ABI's names): constructor_name_node is C1 and
// destructor_name_node D1; the other variants are names of their own
extern HashNameNode* base_ctor_name_node;
extern HashNameNode* deleting_dtor_name_node;
extern HashNameNode* base_dtor_name_node;
// b137 has no functions for the layered destructors' names; our CABI.c still asks for them
// (which variant each one is in b137's CABI.c is not established)
#define CMangler_DeleteDtorName() (destructor_name_node)
#define CMangler_SDeleteDtorName() (deleting_dtor_name_node)
#define CMangler_VBaseDtorName() (base_dtor_name_node)
extern HashNameNode* CMangler_CtorVTableName(TypeClass* tclass, Type* type, SInt32 offset);
extern HashNameNode* CMangler_VTTName(TypeClass* tclass);
extern HashNameNode* CMangler_RTTINameName(Type* type, UInt32 qual);
#else
extern HashNameNode* CMangler_VBaseDtorName(void);
extern HashNameNode* CMangler_SDeleteDtorName(void);
extern HashNameNode* CMangler_DeleteDtorName(void);
#endif
extern char* CMangler_GetOperator(HashNameNode* name);
extern HashNameNode* CMangler_OperatorName(short token);
extern HashNameNode* CMangler_VTableName(TypeClass* theclass);
extern HashNameNode* CMangler_RTTIObjectName(Type* type, UInt32 qual);
extern HashNameNode* CMangler_ThunkName(
    Object* vfunc, SInt32 this_delta, SInt32 return_delta, SInt32 ctoroffset
#if MWCC_OLD
);
extern HashNameNode* CMangler_TemplateInstanceName(HashNameNode* basename, TemplArg* args);
extern void CMangler_MangleType(Type* type, UInt32 qual);
#else
);
extern HashNameNode* CMangler_TemplateInstanceName(HashNameNode* basename, TemplArg* args);
#if MWCCPSP
extern void CMangler_MangleType(Type* type, UInt32 qual, Boolean append);
#else
extern void CMangler_MangleType(Type* type, UInt32 qual);
#endif
#endif
extern HashNameNode* CMangler_ConversionFuncName(Type* type, UInt32 qual);
extern HashNameNode* CMangler_GetCovariantFunctionName(Object* dobj, TypeClass* theclass);
extern HashNameNode* CMangler_GetLinkName(Object* obj);

#ifdef __cplusplus
}
#endif

#endif
