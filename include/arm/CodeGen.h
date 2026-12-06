#ifndef ARM_CODEGEN_H
#define ARM_CODEGEN_H

// mwccarm b137's back-end entry (CodeGen.c)
#include "compiler/common.h"
#include "compiler/tokens.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)

// what the middle layer hands the back end for one function (CMiddleLayer.c 0x44E130 fills it
// and calls CodeGen_Generator)
struct CodeGenFunction {
    Statement* stmts; // +0x00: the function's statements
    Object* func; // +0x04
    UInt8 oldStyleParameters; // +0x08
    Boolean callOnModuleBind; // +0x09: the file's static initializer: the function is made here
    ObjectList* arguments; // +0x0A
    ObjectList* locals; // +0x0E
    FileOffsetInfo info; // +0x12: the function's position (the object writer, assemblefunction)
    FileOffsetInfo prologue_info; // +0x1E: the prologue's
    FileOffsetInfo epilogue_info; // +0x2A: the epilogue's
};
typedef struct CodeGenFunction CodeGenFunction;

#pragma pack(pop)

extern void CodeGen_Generator(CodeGenFunction* fn);

// b137's register variables (0x63A814): a data object in a register takes over its entry
// (CodeGen_UpdateObject); InterferenceGraph.c reads the class
typedef struct RegVarEntry {
    struct RegVarEntry* next;
    Object* object;
    SInt32 unk8;
    UInt8 rclass; // +0xC
    UInt8 reg; // +0xD
} RegVarEntry;
extern RegVarEntry* b137_data_0063A814;
extern void CodeGen_UpdateObject(Object* obj);
#define Q_ARM_20000000 0x20000000 // b137: CodeGen_UpdateObject sets the function's byte at +0x48

#ifdef __cplusplus
}
#endif

#endif
