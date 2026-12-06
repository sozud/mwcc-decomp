#ifndef ARM_CMIDDLELAYER_H
#define ARM_CMIDDLELAYER_H

// mwccarm 3.0's middle layer (CMiddleLayer.c)
#include "compiler/common.h"
#include "compiler/tokens.h"

#ifdef __cplusplus
extern "C" {
#endif

// b137's object qualifier 0x800000 (between Q_IS_TEMPLATED and Q_TENTATIVE): such a function's
// u.func.u holds something other than its middle-layer data
#define Q_ARM_800000 0x800000

// what the middle layer keeps of a function (0xE8 bytes; Object u.func.u.mlfuncdata)
// the parser state saved with a function and restored to generate it later (0xD8 bytes;
// 0x477F80 saves, 0x4785D0 restores)
typedef struct CMiddleLayerParserState {
    char data[0xD8];
} CMiddleLayerParserState;

typedef struct CMiddleLayerFuncData {
    void* block; // its IR stream block (CIRStream_FreeBlock)
    struct CI_PackRecord*
        records; // +0x4: what the analysis for inlining for size found (CInlineARM.c)
    SInt32 size; // +0x8: its size as the inliner counts it
    CMiddleLayerParserState state; // +0xC
    char xE4[4];
} CMiddleLayerFuncData;

extern CMiddleLayerFuncData* CMiddleLayer_GetFuncData(Object* func);
extern void CMiddleLayer_SetFuncData(Object* func, CMiddleLayerFuncData* data);
extern void CMiddleLayer_FreeFuncData(Object* func);
extern void* CMiddleLayer_GetMarkedData(Object* func);
extern void CMiddleLayer_RegisterObject(Object* obj);
extern void CMiddleLayer_DeferFunc(Object* func);

#define CMIDDLELAYER_PRECOMPILING (cparamblkptr->precompile) // +0x258 in b137's CPrep.h layout
#define ERR_ARM_405 405 // given the function (CMiddleLayer_DeferFunc, 0x44E270)
// whole-program mode (0x646427): functions go to the call graph instead of the deferred list
extern Boolean cmiddlelayer_wholeprogram;

#pragma pack(push, 2)
// what declaredata keeps of a data object to emit later (0x1A bytes; Object u.data.mlinit)
typedef struct CMiddleLayerDataInit {
    FileOffsetInfo fileoffset; // +0x00: where it is declared (copts.filesyminfo)
    void* data; // +0x0C: a copy of its initial value
    OLinkList* refs; // +0x10: the objects it points to
    SInt32 size; // +0x14
    Boolean is_readonly; // +0x18
} CMiddleLayerDataInit;
#pragma pack(pop)

extern CMiddleLayerDataInit* CMiddleLayer_GetDataInit(Object* obj);
extern void declaredata(
    Object* obj, void* data, OLinkList* list, SInt32 size, Boolean is_readonly, Boolean defer
);
extern void CInit_AddTentative(Object* obj);
extern void CInit_DefineTentativeData(void);
extern void CInit_DeclareDeferredData(void);
#define OBJECT_ARM_TENTATIVE 0x200 // b137: on the tentative list (CInit_AddTentative)
extern OLinkList* CInit_CopyOLinkList(OLinkList* list); // CInit.c, 0x444BE0
extern Boolean b137_func_00446CB0(Type* type, UInt32 qual); // CParser.c: read-only data?
extern Boolean b137_data_006463A3; // fatal errors: no more data is emitted
extern void CMiddleLayer_RegisterObjRef(ENode* expr);

// the function the front end hands over is arm/CodeGen.h's CodeGenFunction (0x36 bytes):
// CodeGen_Generator takes it, and the IR stream writes it (0x4B7880) and reads it back (0x4B78F0)
struct CodeGenFunction;

#pragma pack(push, 2)
// what 0x4B8940 (CTemplateTools.c) finds for a function still to be instantiated
typedef struct CMiddleLayerTemplInst {
    void* x0;
    TemplClass* templ;
    FileOffsetInfo fileoffset;
    TokenStream stream;
    void* member; // a template class's member function
} CMiddleLayerTemplInst;
#pragma pack(pop)

extern Boolean CMiddleLayer_CheckDependencies(Statement* stmts, ENode* expr);
extern void CMiddleLayer_GenerateCode(struct CodeGenFunction* fd);
extern void CMiddleLayer_GenFunc(struct CodeGenFunction* fd);
extern void CMiddleLayer_GenerateDeferredFunc(Object* func);
extern void CMiddleLayer_FinishFile(void);
extern Boolean CMiddleLayer_GenerateSFuncs(void); // 0x450000: CParser_ParseDeclaration calls it
extern void CMiddleLayer_Init(void);
extern void CMiddleLayer_GenThunks(void);
extern Object* CMiddleLayer_ThunkObject(
    Object* obj, SInt32 this_delta, SInt32 return_delta, SInt32 ctoroffset
);

// a thunk's target and adjustments (0x10 bytes; the thunk object's u.func.u)
typedef struct CMiddleLayerThunk {
    Object* obj;
    SInt32 this_delta;
    SInt32 return_delta;
    SInt32 ctoroffset;
} CMiddleLayerThunk;

extern ObjectList* cmiddlelayer_thunks;
extern void CodeGen_GenVDispatchThunk(
    Object* thunkobj, Object* func, SInt32 this_delta, SInt32 returnDelta, SInt32 ctoroffset
); // 0x471F60
extern ObjectList* b137_data_0063A1E0; // the deferred data (declaredata)
extern ObjectList* b137_data_0063CC9C; // the tentative definitions (CInit_AddTentative)
extern void CMiddleLayer_Term(void);
// not b137's: the 3.0.1 paths CInline.c keeps generate their statements through here
extern void CMiddleLayer_GenerateStatements(
    Statement* stmts, Object* func, UInt8 oldStyleParameters, Boolean callOnModuleBind
);

#define ERR_ARM_81 81 // CMiddleLayer_GenerateCode without a function
#define ERR_ARM_243 243 // a call not inlined: the callee and the caller (warn_notinlined)

// called through the middle layer, not decompiled yet
extern Boolean CInline_CanInlineFunc(Object* func, Statement* stmts, Boolean* flag); // 0x4A0550
extern void CInline_NameStrings(Statement* stmts); // CInline.c
extern void CInline_PackFuncData(
    struct CodeGenFunction* fd, CMiddleLayerFuncData* data
); // 0x4A1D60
extern void CInline_ExpandFunc(struct CodeGenFunction* fd); // 0x4A39F0
extern Boolean b137_func_00444590(Object* func); // CParser.c: generate it at all?
extern void b137_func_004A1850(Statement* stmt); // CInline.c
extern void b137_func_004E5A10(Statement* stmt); // an asm statement
extern void b137_func_00495FF0(ENode* expr, int x); // CInit.c: an E80 node's data object
extern CMiddleLayerTemplInst* CTemplTool_PendingInstance(
    Object* obj
); // 0x4B8940 (CTemplateTools.c)
// the end-of-file path's callees, not decompiled yet
extern void b137_func_00477F80(CMiddleLayerParserState* state); // save the parser state
extern void b137_func_004785D0(CMiddleLayerParserState* state); // restore it
extern void b137_func_004EC0D0(void);
extern NameSpace* b137_func_004A9790(
    void* x, Statement* first, Object* func, int y
); // CFunc.cpp: CFunc_FuncGenSetup
extern void CInline_UnpackFuncData(
    Object* func, CMiddleLayerFuncData* data, Statement* first, int x
);
extern UInt8 CInline_IsOldStyle(Object* func); // CFunc: old-style parameters?
extern void CParser_SetFuncPositions(
    FileOffsetInfo* info, FileOffsetInfo* prologue, FileOffsetInfo* epilogue
); // 0x449860 (CParser.c; written in CInlineARM.c)
extern void b137_func_004AAF40(Object* func); // a default function (CFunc.cpp)
extern void b137_func_004AB0E0(
    Object* func,
    TypeClass* tclass,
    void* inststack,
    TokenStream* stream,
    FileOffsetInfo* foi,
    int x
); // an inline member function's deferred body (CFunc.cpp)
extern void b137_func_004ED3F0(
    void* templ, void* inst, void* tmemb, void* inststack, Object* func, int x
); // CTemplateFuncInst.c: a template class's member
extern void* func_004AF640(void* x); // 0x4B8790, CTemplateTools.c
extern void b137_func_004ED130(void* x, void* inst, int y); // CTemplateFuncInst.c
extern void b137_func_004AB2B0(void* a, void* b); // CFunc.cpp
extern void b137_func_004AAC40(Object* func, ENode* expr); // CFunc_GenerateSingleExprFunc
extern void b137_func_004AAD30(Object* func, Object* obj); // CFunc_GenerateDummyCtorFunc
extern void CInit_ResetFreeNodes(void); // CInit.c
extern Boolean b137_func_0049A2F0(void); // CClass.c: the class actions
extern Boolean b137_func_004EDA20(void); // template instantiation
// whole-program mode (0x44EC40..0x44FE70)
struct CCallGraphNode;
#define CI_ActionClass 4 // b137: a deferred 0x4AB2B0 call (CMiddleLayer_AddClassAction)
#define ERR_ARM_234 234 // an inline function's body twice (CMiddleLayer_AddInlineFuncAction)
#define ERR_ARM_433 433 // a static object used and not defined (whole-program mode)
extern void CMiddleLayer_AddInlineFuncAction(
    Object* object,
    TypeClass* tclass,
    FileOffsetInfo* fileoffset,
    Boolean isTemplate,
    TokenStream* stream
);
extern void CMiddleLayer_AddClassAction(void* a, void* b);
extern void CMiddleLayer_AddTemplateFuncAction(Object* object, void* func, void* inst);
extern void CMiddleLayer_GenerateNode(struct CCallGraphNode* node);
extern void CMiddleLayer_LinkProgram(void);
extern Boolean CMiddleLayer_ReturnFalse(void);
extern void CMiddleLayer_WholeProgram(void);
extern void b137_func_0044F6B0(void); // every file's stream read back (not decompiled yet)
extern void b137_func_0044FC40(void); // the stream saved to a .irobj file (not decompiled yet)
extern SInt32 b137_data_0063BAC0; // the ticks at the start of each phase
extern SInt32 b137_data_0063A1D4;
extern SInt32 b137_data_0063A140;
extern UInt8 b137_data_006464B4; // 2: -ipa program
extern void CInline_ExpandProgram(void); // 0x4A3BD0 (CInlineARM.c): the program's inlining
extern void b137_func_004E9780(void); // the program's exceptions
extern void b137_func_004724C0(Boolean save); // CodeGen.c: the program's code
extern void b137_func_004916C0(void);
extern struct CodeGenFunction
    b137_data_0063D3DE; // the record a deferred function is generated with
extern FileOffsetInfo b137_data_0063BA7C;
// the static initializer's (CInline_Finish, 0x44F060)
extern void CInline_Finish(void);
extern FileOffsetInfo b137_data_0063BA58; // the position of the initialization being generated
extern FileOffsetInfo b137_data_0063CCD0;
extern FileOffsetInfo b137_data_0063CD18;
extern FileOffsetInfo b137_data_0063A7B8;
#if MWCCPSP_NATIVE
// symdecltoken's position (b137 0x63BB7C: its tokenfile, offset and line)
#define b137_data_0063BB7C (*(FileOffsetInfo*)&symdecltoken.tokenfile)
#else
extern FileOffsetInfo b137_data_0063BB7C;
#endif

// CParser.c (CParser_SetFuncPositions: CInlineARM.c)
extern void CParser_SetDeclPos(FileOffsetInfo* foi);
extern Boolean CParser_IsPosSet(TStreamPos* pos);
extern void CParser_SetFuncPositions(
    FileOffsetInfo* info, FileOffsetInfo* prologue, FileOffsetInfo* epilogue
);
extern void b137_func_004672D0(FileOffsetInfo* foi); // CPrep.c
extern void b137_func_004A4B20(Statement* stmt); // CFunc.cpp: CFunc_CodeCleanup
extern Object* CABI_CreateGuard(Object* obj);
extern ENode* CABI_GuardTest(Object* guard, Boolean unused);
extern ENode* CABI_GuardSet(Object* guard, Boolean unused);

// what InlineAsm.c's 0x4E21C0 reports of an asm statement: where its
// operands are, and each operand that names an object (or a label)
#pragma pack(push, 2)
typedef struct CMiddleLayerAsmRef {
    struct CMiddleLayerAsmRef* next;
    SInt32 offset; // from base
    Boolean isLabel;
} CMiddleLayerAsmRef;
#pragma pack(pop)

typedef struct CMiddleLayerAsmObjects {
    void* base;
    SInt32 size;
    CMiddleLayerAsmRef* refs;
} CMiddleLayerAsmObjects;

extern void CMiddleLayer_RegisterStatementObjects(Statement* stmt);
extern void InlineAsm_GetObjectRefs(Statement* stmt, CMiddleLayerAsmObjects* objs); // 0x4E21C0

// b137's CompilerTools.c: a global allocation from size-class free lists, and its release
extern void* CTool_PoolAlloc(SInt32 size); // 0x4423C0
extern void CTool_PoolFree(void* ptr, SInt32 size); // 0x442440
// CIRStream.c (0x4B4650)
extern void CIRStream_FreeBlock(void* block);

#ifdef __cplusplus
}
#endif

#endif
