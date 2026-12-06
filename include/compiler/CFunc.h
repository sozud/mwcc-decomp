#include "compiler/mwcc_core.h"
#ifndef COMPILER_CFUNC_H
#define COMPILER_CFUNC_H

#include "compiler/common.h"
#if MWCC_ARM
#include "compiler/tokens.h" // FileOffsetInfo (InitExpr)
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum StatementType {
    ST_NOP = 1,
    ST_LABEL,
    ST_GOTO,
    ST_EXPRESSION,
    ST_SWITCH,
    ST_IFGOTO,
    ST_IFNGOTO,
    ST_RETURN,
    ST_OVF,
    ST_EXIT,
    ST_ENTRY,
    ST_BEGINCATCH,
    ST_ENDCATCH,
    ST_ENDCATCHDTOR,
    ST_GOTOEXPR,
    ST_ASM,
    ST_BEGINLOOP,
#if MWCC_OLD
    ST_ENDLOOP,
    ST_ILLEGAL
} StatementType;
enum {
    StmtFlag_KeepLabel = 1,
    StmtFlag_EndsConstruction = 2,
    StmtFlag_LoopBranch = 4,
    StmtFlag_AfterNoReturn = 8,
    StmtFlag_Unrolled = 0x10
};
#pragma pack(push, 2)
typedef struct DeclBlock {
    struct DeclBlock* next;
    struct ExceptionAction* dobjstack;
    NameSpace* parent_nspace;
    UInt16 index;
} DeclBlock;
#else
    ST_ENDLOOP,
    ST_ILLEGAL
} StatementType;
enum {
    StmtFlag_KeepLabel = 1,
    StmtFlag_EndsConstruction = 2,
    StmtFlag_LoopBranch = 4,
    StmtFlag_AfterNoReturn = 8,
    StmtFlag_Unrolled = 0x10
};
#if !MWCCPSP || MWCC_ARM // 3.0.1: natural alignment (current_statement->sourceoffset is at +0x18)
#pragma pack(push, 2)
#endif
#if MWCCPSP
// 3.0.1: blocks form a stack (CFunc.c's current block); each block ends
// with an ESCOPEEND statement per entry of its scope list
typedef struct DeclBlockScope {
    struct DeclBlockScope* next;
    void* scope;
} DeclBlockScope;
#if MWCC_ARM
// b137 (0x20 bytes, CFunc_NewDeclBlock 0x4A3D50): where the block begins, so that a block with locals
// can be bracketed by EINFO statements when it ends, and the #pragma STDC switches it restores
typedef struct DeclBlock {
    struct DeclBlock* prev;
    struct ExceptionAction* dobjstack;
    NameSpace* parent_nspace;
    HashNameNode* sourcefilepath; // +0xC: the position its first statement takes
    SInt32 sourceline;
    SInt32 sourceoffset;
    struct Statement* before_stmt; // +0x18: the statement before it
    Boolean haslocals; // +0x1C: a local was declared in it
    Boolean stdc_fp_contract; // +0x1D
    Boolean stdc_fenv_access;
    Boolean stdc_cx_limitedr;
} DeclBlock;
#else
typedef struct DeclBlock {
    struct DeclBlock* prev;
    struct ExceptionAction* dobjstack;
    NameSpace* parent_nspace;
    DeclBlockScope* scopes;
} DeclBlock;
#endif
#else
typedef struct DeclBlock {
    struct DeclBlock* next;
    struct ExceptionAction* dobjstack;
    NameSpace* parent_nspace;
    UInt16 index;
} DeclBlock;
#endif
#endif
typedef struct LoopInfo {
    int unused0;
    int unused4;
    short unused8;
    Statement* stmt;
} LoopInfo;
#if MWCC_OLD
struct Statement {
    Statement* next;
    StatementType type;
#else
struct Statement {
    Statement* next;
#if MWCCPSP
    UInt8 type; // 3.0.1: one byte at +4; value at +8, sourceoffset at +0x18
#else
    StatementType type;
#endif
#endif
    UInt8 marked;
    UInt8 flags;
    UInt16 value;
    ENode* expr;
    CLabel* label;
    struct ExceptionAction* dobjstack;
#if MWCC_ARM
    // b137: 0x22 bytes, with a file offset's 0xC bytes at +0x16 (the IR stream writes them as a
    // reference and 8 bytes, 0x4B72A0); the file's type is provisional
    HashNameNode* sourcefilepath;
    SInt32 sourceline;
    SInt32 sourceoffset;
#else
    SInt32 sourceoffset;
#endif
#if MWCC_OLD
// 2.3.3: Statement is 0x1A bytes (CFunc_AppendStatement lalloc(0x1A)), no file path
#if !OLD_IS(OLD_233)
    HashNameNode* sourcefilepath;
#endif
};
#pragma pack(pop)
#else
#if !MWCC_ARM
    HashNameNode* sourcefilepath;
#endif
};
#if !MWCCPSP || MWCC_ARM
#pragma pack(pop)
#endif
#endif
struct InitExpr {
    struct InitExpr* next;
    ENode* expr;
    Object* object;
#if MWCC_ARM
    FileOffsetInfo fileoffset; // b137: +0xC, where the initialization is (0x44F060)
#endif
};
struct CLabel {
    struct CLabel* next;
    struct Statement* stmt;
    struct HashNameNode* uniquename;
    struct HashNameNode* name;
#if MWCC_ARM
    void* unk10; // b137: CLabel is 0x1C bytes (newlabel), its PCode label at +0x14 (CodeGen.c)
#endif
    struct PCodeLabel* pclabel;
#if MWCC_ARM
    void* unk18;
#endif
};
typedef enum CtorChainType {
    CtorChain_Base = 0,
    CtorChain_VBase = 1,
    CtorChain_MemberVar = 2
} CtorChainType;
#pragma pack(push, 2)
struct CtorChain {
    struct CtorChain* next;
    CtorChainType what;
    ENode* objexpr;
    union {
        ClassList* base;
        VClassList* vbase;
        ObjMemberVar* membervar;
    } u;
};
#pragma pack(pop)
struct DeclThing {
    Type* thetype;
    UInt32 qual;
    SwitchInfo* switchinfo;
    CLabel* loopContinue;
    CLabel* loopBreak;
};
struct DefArgCtorInfo {
    Object* default_func;
    ENode* default_arg;
};

extern FuncArg elipsis;
extern FuncArg oldstyle;
extern ObjectList* arguments;
extern ObjectList* locals;
extern short localcount;
extern SInt32 curstmtvalue;
extern SInt32 sourceoffset;
extern HashNameNode* sourcefilepath;
extern SInt32 functionbodyoffset;
extern HashNameNode* functionbodypath;
extern InitExpr* init_expressions;
extern CLabel* Labels;
extern CtorChain* ctor_chain;
extern Statement* curstmt;
extern SInt32 symdecloffset;
extern SInt32 symdeclend;

extern DeclBlock* CFunc_NewDeclBlock(void);
extern void CFunc_RestoreBlock(DeclBlock* block);
extern void CFunc_SetupLocalVarInfo(Object* obj);
#if MWCC_OLD_LATE
extern void CFunc_AppendLocal(Object* object);
#endif
extern Boolean CFunc_ParseFakeArgList(Boolean stopAtComma);
extern FuncArg* parameter_type_list(DeclInfo* declinfo);
extern CLabel* findlabel(void);
extern CLabel* newlabel(void);
extern Statement* CFunc_AppendStatement(StatementType sttype);
extern Statement* CFunc_InsertStatement(StatementType sttype, Statement* after);
extern Statement* CFunc_InsertBeforeStatement(StatementType sttype, Statement* before);
extern void CheckCLabels(void);
extern Object* create_temp_object(Type* type);
extern ENode* create_temp_node(Type* type);
extern ENode* create_temp_node2(Type* type);
extern void CFunc_WarnUnused(void);
extern void CFunc_CodeCleanup(Statement* stmt);
extern Statement* CFunc_GenerateLoop(
    Statement* stmt,
    Type* type,
    ENode* lowerBound,
    ENode* upperBound,
    ENode* increment1,
    ENode* increment2,
    ENode* (*callback)(ENode*, ENode*)
);
extern void CFunc_CompoundStatement(DeclThing* thing);
extern void CFunc_SetupNewFuncArgs(Object* func, FuncArg* args);
extern NameSpace* CFunc_FuncGenSetup(Statement* stmt, Object* func);
extern void CFunc_Gen(Statement* stmt, Object* func, UInt8 oldStyleParameters);
extern void CFunc_CheckClassCtors(TypeClass* tclass);
extern void CFunc_ParseFuncDef(
    Object* func,
    DeclInfo* di,
    TypeClass* tclass,
    Boolean is_method,
    Boolean is_static,
    NameSpace* nspace
);
extern void InitExpr_Register(ENode* expr, Object* object);
extern void CFunc_GenerateDummyFunction(Object* func);
extern void CFunc_GenerateSingleExprFunc(Object* func, ENode* expr);
extern void CFunc_GenerateDummyCtorFunc(Object* func, Object* real_ctor);
#if !MWCC_OLD
#if MWCCPSP
extern void CFunc_AppendLocal(Object* object);
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif
