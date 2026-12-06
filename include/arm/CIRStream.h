#ifndef ARM_CIRSTREAM_H
#define ARM_CIRSTREAM_H

// mwccarm 3.0's IR stream (CIRStream.c, CIRStreamType.c, CIRStreamCallGraph.c):
// the middle layer writes a function's statements, expressions, types and
// scopes into one byte buffer and reads them back.
#include "compiler/common.h"
#include "compiler/CompilerTools.h"
#include "compiler/CFunc.h"
#include "compiler/types.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/tokens.h"

#ifdef __cplusplus
extern "C" {
#endif

extern GList CIRStream_Buffer; // 0x6302D8: what the writers append to
extern void CIRStream_Init(void);
extern void CIRStream_Term(void);

extern void CIRStream_WriteByte(char v);
extern void CIRStream_WriteSInt16(SInt16 v);
extern char* CIRStream_ReadSInt16(char* p, SInt16* v);
extern void CIRStream_WriteUInt16(UInt16 v);
extern char* CIRStream_ReadUInt16(char* p, UInt16* v);
extern void CIRStream_WriteSInt32(SInt32 v);
extern char* CIRStream_ReadSInt32(char* p, SInt32* v);
extern void CIRStream_WriteUInt32(UInt32 v);
extern char* CIRStream_ReadUInt32(char* p, UInt32* v);
extern void CIRStream_WriteData(const void* data, SInt32 size);
extern char* CIRStream_ReadData(char* p, void* data, SInt32 size);
extern void CIRStream_WriteString(const char* str);
extern char* CIRStream_ReadString(char* p, char** str, Boolean global);
extern void CIRStream_WriteName(HashNameNode* name);
extern char* CIRStream_ReadName(char* p, HashNameNode** name);

// the table the reader resolves references in (0x63A6E8 points to it); 2-byte packing
#pragma pack(push, 2)
typedef struct CIRStreamTableEntry {
    void* ptr;
    UInt8 kind;
    UInt8 x5;
    UInt16 x6;
} CIRStreamTableEntry;

// a function's block: the data (CIRStreamBlock) with the counts the reader allocates for
typedef struct CIRStreamTable {
    char* data; // +0x00
    SInt32 size; // +0x04
    UInt32 numLocals; // +0x08
    UInt32 numLabels; // +0x0C
    UInt32 numTypes; // +0x10: the type records beyond the fixed ids
    UInt32 numRefs; // +0x14: the last index
    Boolean owned; // +0x18: CIRStream_FreeBlock frees it
    UInt8 x19;
    CIRStreamTableEntry refs[1]; // +0x1A
} CIRStreamTable;
#pragma pack(pop)

// a kind 2 reference and 8 bytes that go with it (0x4B4C00)
typedef struct CIRStreamRefPair {
    void* ptr;
    char data[8];
} CIRStreamRefPair;

// a name lookup's result as the stream keeps it (0x4B4FC0)
typedef struct CIRStreamLookup {
    NameSpaceObjectList* list; // kind 5
    Type* type1;
    Type* type2;
    void* x0C; // kind 6
    void* x10; // kind 4
    ENode* x14; // an expression of type void
    UInt8 x18;
    UInt8 x19;
    UInt8 bit0 : 1;
    UInt8 bit1 : 1;
    UInt8 bit2 : 1;
} CIRStreamLookup;

extern CIRStreamTable* CIRStream_ReadTable;

extern void CIRStream_WriteLabel(CLabel* label);
extern char* CIRStream_ReadLabel(char* p, CLabel** label);
extern void CIRStream_WriteRef2(void* ptr);
extern char* CIRStream_ReadRef2(char* p, void** ptr);
extern void CIRStream_WriteRef4(void* ptr);
extern char* CIRStream_ReadRef4(char* p, void** ptr);
extern void CIRStream_WriteRef5(NameSpaceObjectList* list);
extern char* CIRStream_ReadRef5(char* p, void** ptr);
extern void CIRStream_WriteRef6(void* ptr);
extern char* CIRStream_ReadRef6(char* p, void** ptr);
extern void CIRStream_WriteRef7(void* ptr);
extern char* CIRStream_ReadRef7(char* p, void** ptr);
extern void CIRStream_WriteRef8(void* ptr);
extern char* CIRStream_ReadRef8(char* p, void** ptr);

#define CIRSTREAM_END 0x51 // ends an expression list

// two expressions and a kind 4 reference (0x4B5370)
typedef struct CIRStreamRange {
    ENode* lo;
    ENode* hi;
    void* x8;
} CIRStreamRange;

// 0x1C bytes (0x4B5430)
typedef struct CIRStreamInitTree {
    struct CIRStreamInitTree* left;
    struct CIRStreamInitTree* right;
    ENode* expr;
    CIRStreamRange* range;
    CIRStreamRefPair pair;
} CIRStreamInitTree;

// 6 bytes, 2-byte packing (0x4B5510)
#pragma pack(push, 2)
typedef struct CIRStreamInit {
    union {
        ENode* expr;
        ENodeList* list;
        CIRStreamInitTree* tree;
    } u;
    UInt8 kind;
} CIRStreamInit;

// 0xE bytes (0x4B5650)
typedef struct CIRStreamInitList {
    struct CIRStreamInitList* next;
    union {
        ENode* expr;
        ENodeList* list;
    } value;
    Type* type;
    Boolean isRef; // type is a kind 8 reference
    Boolean isExpr;
} CIRStreamInitList;
#pragma pack(pop)

typedef struct CIRStreamObjectList {
    struct CIRStreamObjectList* next;
    Object* object;
    SInt32 x8;
    SInt32 xC;
} CIRStreamObjectList;

typedef struct CIRStreamNameList {
    struct CIRStreamNameList* next;
    char* name;
    CIRStreamRefPair* pair;
} CIRStreamNameList;

extern void CIRStream_WriteObject(Object* obj, Boolean use, Boolean mark);
extern char* CIRStream_ReadObject(char* p, Object** obj);
extern void CIRStream_WriteExprList(ENodeList* list);
extern char* CIRStream_ReadExprList(char* p, ENodeList** list);
extern void CIRStream_WriteRange(CIRStreamRange* range);
extern char* CIRStream_ReadRange(char* p, CIRStreamRange** range);
extern void CIRStream_WriteInitTree(CIRStreamInitTree* tree);
extern char* CIRStream_ReadInitTree(char* p, CIRStreamInitTree** tree);
extern void CIRStream_WriteInit(CIRStreamInit* init);
extern char* CIRStream_ReadInit(char* p, CIRStreamInit** init);
extern void CIRStream_WriteInitList(CIRStreamInitList* list);
extern char* CIRStream_ReadInitList(char* p, CIRStreamInitList** list);
extern void CIRStream_WriteObjectList(CIRStreamObjectList* list);
extern char* CIRStream_ReadObjectList(char* p, CIRStreamObjectList** list);
extern void CIRStream_WriteNameList(CIRStreamNameList* list);
extern char* CIRStream_ReadNameList(char* p, CIRStreamNameList** list);

// an asm operand (0x14 bytes, 0x4B58E0)
typedef struct CIRStreamAsmOperand {
    struct CIRStreamAsmOperand* next;
    char* constraint;
    ENode* expr;
    void* x0C; // kind 4
    CIRStreamRefPair* pair;
} CIRStreamAsmOperand;

// an asm statement (0x16 bytes, 2-byte packing; 0x4B59E0)
#pragma pack(push, 2)
typedef struct CIRStreamAsm {
    char* text;
    CIRStreamAsmOperand* outputs;
    CIRStreamAsmOperand* inputs;
    CIRStreamNameList* clobbers;
    UInt8 x10;
    CIRStreamRefPair* pair; // +0x12
} CIRStreamAsm;
#pragma pack(pop)

extern void CIRStream_WriteAsmOperands(CIRStreamAsmOperand* op);
extern char* CIRStream_ReadAsmOperands(char* p, CIRStreamAsmOperand** list);
extern void CIRStream_WriteAsm(CIRStreamAsm* as);
extern char* CIRStream_ReadAsm(char* p, CIRStreamAsm* as);

// An expression's operands (ENode data, +0x18) for the kinds the stream reads differently from
// what enode.h's union says (b137's fields there are not named yet).
#pragma pack(push, 2)
typedef union CIRStreamTemplDep {
    struct {
        UInt16 index;
        UInt8 x2;
        UInt8 x3;
    } param; // 0
    struct {
        void* operand; // an expression when isexpr, else a type
        UInt32 qual;
        UInt8 kind;
        UInt8 isexpr;
    } typeop; // 1
    struct {
        ENodeList* args;
        Type* type;
        UInt32 qual;
    } cast; // 2
    struct {
        Type* type;
        void* name; // kind 4
        void* templargs; // kind 6
    } qual; // 3, 4
    CIRStreamLookup lookup; // 5
    struct {
        ENode* expr;
        CIRStreamRefPair token;
    } sourceref; // 6
    struct {
        ENode* func;
        ENodeList* args;
    } funccall; // 7
    Object* obj; // 8, 25
    ENode* monadic; // 9, 10, 11, 21
    struct {
        Type* type;
        UInt32 qual;
        ENode* x8;
        ENodeList* xC;
        ENodeList* x10;
        UInt8 x14;
        UInt8 x15;
    } x12; // 12
    struct {
        ENode* expr;
        UInt8 x4;
        UInt8 x5;
    } x13; // 13
    struct {
        ENode* left;
        ENode* right;
    } diadic; // 14
    struct {
        ENode* expr;
        Type* type;
        UInt32 qual;
    } typedexpr; // 15..19
    struct {
        ENode* expr;
        void* x4; // kind 7
        UInt8 x8;
    } x20; // 20
    struct {
        Object* obj1;
        Object* obj2;
    } objs; // 22
    struct {
        Object* obj;
        CIRStreamInit* init;
    } objinit; // 23, 24
    struct {
        ENode* expr;
        void* x4; // kind 4
    } x26; // 26
    void* x27; // 27, kind 7
} CIRStreamTemplDep;

typedef union CIRStreamENodeData {
    struct {
        SInt32 size;
        char* data;
        SInt32 inlineid;
        UInt8 ispascal;
        UInt8 x25;
    } string; // ESTRINGCONST
    struct {
        ENode* expr;
        UInt8 kind;
    } info; // EINFO
    CIRStreamAsm gccasm; // EGCCASM
    CIRStreamLookup objaccess; // EOBJACCESS
    struct {
        ENode* initexpr;
        ENode* tryexpr;
        ENode* pointertemp;
        Object* deletefunc;
    } newexception; // ENEWEXCEPTION, ENEWEXCEPTIONARRAY
    CIRStreamInitList* ctorinit; // ECTORINIT
    struct {
        char* data;
        SInt32 size;
        CIRStreamObjectList* objects;
    } e80; // E80
    CIRStreamTemplDep templdep; // ETEMPLDEP (the kind is templdep.subtype)
} CIRStreamENodeData;
#pragma pack(pop)

// the statement stream's markers (0x4B72A0, 0x4B7430)
#define CIRSTREAM_ENDSTMTS 0x14
#define CIRSTREAM_FILE 0x15 // the position's file changes
#define CIRSTREAM_LINE 0x16 // its line and offset change
#define CIRSTREAM_NOPOS 0x17 // no position from here on
#define CIRSTREAM_ACTIONS 0x18 // the exception actions change

// a switch statement's cases as b137 keeps them (Statement label points to it; 0x4B7050)
typedef struct CIRStreamSwitchCase {
    struct CIRStreamSwitchCase* next;
    CLabel* label;
    CInt64 value;
} CIRStreamSwitchCase;

typedef struct CIRStreamSwitchExpr {
    struct CIRStreamSwitchExpr* next;
    CLabel* label;
    ENode* expr;
} CIRStreamSwitchExpr;

typedef struct CIRStreamSwitch {
    CIRStreamSwitchCase* cases;
    CIRStreamSwitchExpr* exprs;
    CLabel* defaultlabel;
    Type* type;
} CIRStreamSwitch;

extern void CIRStream_WriteAction(ExceptionAction* act);
extern char* CIRStream_ReadAction(char* p, ExceptionAction** act);
extern void CIRStream_WriteActions(ExceptionAction* act);
extern char* CIRStream_ReadActions(char* p, ExceptionAction** list);
extern void CIRStream_WriteSwitch(CIRStreamSwitch* sw);
extern char* CIRStream_ReadSwitch(char* p, CIRStreamSwitch** sw);
extern void CIRStream_WritePosition(FileOffsetInfo* pos);
extern void CIRStream_WriteStatements(Statement* stmt);
extern char* CIRStream_ReadStatements(char* p, Statement** list);
extern void CIRStream_WriteLocals(ObjectList* list);
extern char* CIRStream_ReadLocals(char* p, ObjectList** list, Boolean global);

// called from here, not decompiled yet
extern Boolean b137_func_00449950(FileOffsetInfo* pos); // CParser.c: pos && pos->file
extern void InlineAsm_SetObjectRefs(Statement* stmt, void* objs); // 0x4E2350
extern UInt8 CInline_GetObjectSFlags(Object* object); // 0x4A1930
extern void CInline_SetObjectSFlags(Object* object, UInt8 sflags); // 0x4A1990

#define CIRSTREAM_DATA(expr) ((CIRStreamENodeData*)&(expr)->data)

extern void CIRStream_WriteExpr(ENode* expr, Type* type);
extern char* CIRStream_ReadExpr(char* p, Type* type, ENode** expr);

// not decompiled yet
extern void* CIRStream_Copy6(void* ptr); // 0x4BAB30
extern void* CIRStream_Copy7(void* ptr); // 0x4B2570
// a whole function (arm/CodeGen.h), into a block of its own and back
struct CodeGenFunction;
struct CIRStreamBlock;
extern CIRStreamTable* CIRStream_WriteFunc(struct CodeGenFunction* fd);
extern void CIRStream_ReadFunc(
    struct CIRStreamBlock* block, struct CodeGenFunction* fd, Boolean global
);
// types (CIRStreamType.c): the fixed ids, then CIRSTREAM_TYPE_FIRST onwards for the records
// (integral types have their IT_ value)
enum {
    CIRSTREAM_TYPE_NULL = 0x19,
    CIRSTREAM_TYPE_ILLEGAL = 0x1A,
    CIRSTREAM_TYPE_VOID = 0x1B,
    CIRSTREAM_TYPE_REF = 0x1C, // a reference (kind 0)
    CIRSTREAM_TYPE_POINTER = 0x1D,
    CIRSTREAM_TYPE_QUALPOINTER = 0x1E,
    CIRSTREAM_TYPE_ARRAY = 0x1F,
    CIRSTREAM_TYPE_ENUM = 0x20,
    CIRSTREAM_TYPE_STRUCT = 0x21,
    CIRSTREAM_TYPE_CLASS = 0x22,
    CIRSTREAM_TYPE_FUNC = 0x23,
    CIRSTREAM_TYPE_METHOD = 0x24,
    CIRSTREAM_TYPE_MEMBERPOINTER = 0x25,
    CIRSTREAM_TYPE_BITFIELD = 0x26,
    CIRSTREAM_TYPE_FIRST = 0x27
};
#define CIRSTREAM_TYPE_PENDING -2 // a class record not complete yet (its type byte)
#define CIRSTREAM_BITFIELD_SIZE 0xC // b137's TypeBitfield (ours has a byte more)

// the writer's numbered pointers (0x10 bytes, natural alignment; CIRStream.c)
typedef struct CIRStreamRef {
    struct CIRStreamRef* next;
    void* ptr;
    UInt8 kind;
    UInt8 flags; // objects: 1 marked
    UInt16 uses; // objects: the uses written, up to 0xFFFF
    UInt32 id;
} CIRStreamRef;
extern CIRStreamRef* CIRStream_Refs;
extern UInt32 CIRStream_NumRefs;

#pragma pack(push, 2)
// b137's array type: a pointer type's fields and more (0x14 bytes)
typedef struct CIRStreamArrayType {
    TypeType type;
    SInt32 size;
    Type* target;
    UInt32 qual;
    SInt32 xE;
    UInt8 x12;
    UInt8 x13;
} CIRStreamArrayType;

// a class record read before it is complete: the places that point to it
typedef struct CIRStreamTypeFixup {
    struct CIRStreamTypeFixup* next;
    Type** type;
} CIRStreamTypeFixup;
typedef struct CIRStreamPendingType {
    TypeType type; // CIRSTREAM_TYPE_PENDING
    SInt32 size;
    CIRStreamTypeFixup* fixups; // +6
} CIRStreamPendingType;
#pragma pack(pop)

// the hash table of the pointer types written (0x49C6B0 finds, 0x49C710 adds)
typedef struct CIRStreamTypeHashEntry {
    void* x0;
    void* type;
    UInt32 id; // +8
} CIRStreamTypeHashEntry;
extern char b137_data_0063D7F2;
extern CIRStreamTypeHashEntry* b137_func_0049C6B0(void* table, void* type, int hash);
extern void b137_func_0049C710(void* table, void* type, int hash, UInt32 id);
extern int CPrec_PointerHash(TypePointer* type); // CPrec.c
extern SInt32 b137_func_0047ECA0(Type* target); // a pointer's size
extern Boolean CIRStream_WriteTypeRecords; // 0x646422: whole-program mode writes the records
extern Type** CIRStream_Types;
extern UInt32 CIRStream_NumTypes;
extern void CIRStream_WriteType(Type* type); // 0x542F00
extern char* CIRStream_ReadType(char* p, Type** type); // 0x543000
// not decompiled yet: the enum, struct, class and function records
extern UInt32 b137_func_005417B0(TypeEnum* tenum);
extern UInt32 b137_func_00541B40(TypeStruct* tstruct);
extern UInt32 b137_func_00541FF0(TypeClass* tclass);
extern UInt32 b137_func_00542780(TypeFunc* tfunc);
extern char* b137_func_00541880(char* p, Type** type);
extern char* b137_func_00541CA0(char* p, Type** type);
extern char* b137_func_00542200(char* p, Type** type);

// the namespaces written or read (CIRStreamType.c)
typedef struct CIRStreamScope {
    struct CIRStreamScope* next;
    NameSpace* nspace;
    UInt32 id;
} CIRStreamScope;
extern CIRStreamScope* CIRStream_Scopes;
extern UInt32 CIRStream_NumScopes;
extern void CIRStream_WriteScope(NameSpace* nspace);
extern char* CIRStream_ReadScope(char* p, NameSpace** nspace);
extern NameSpaceObjectList* CScope_FindQualName(NameSpace* nspace, HashNameNode* name); // CScope.c
extern NameSpaceObjectList* CScope_CopyNameSpaceObjectList(
    NameSpaceObjectList* list, Boolean global
);

#ifdef __cplusplus
}
#endif

#endif
