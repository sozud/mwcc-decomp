#include "compiler/mwcc_core.h"
#ifndef COMPILER_IRODUMP_H
#define COMPILER_IRODUMP_H

#include "compiler/common.h"
#if MWCC_CORE == MWCC_CORE_B52
#pragma pack(push, 2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern void IRO_InitializeNodeNamesArray(void);
extern void IRO_DumpBits(char* name, BitVector* bv);
extern void IRO_DumpAfterPhase(char* str, Boolean dumpGraph);
#if MWCC_CORE == MWCC_CORE_B52
extern void IRO_DumpBeforePhase(char* str, Boolean dumpGraph);
#endif
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
#if MWCCPSP
extern void IRO_DumpBeforePhase(char* str, Boolean dumpGraph);
#endif
#endif
extern void IRO_DumpFlowgraph(void);
extern void IRO_DumpExprs(void);
extern void IRO_SetupDump(void);
extern void IRO_CleanupDump(void);
extern void IRO_Dump(char* format, ...);
extern void IRO_SpellType(Type* type, char* buf);
#if MWCCPSP
extern Boolean func_00557340(void);
extern void IRO_FlushDump(void);
#endif
#if MWCCPSP && MWCC_CORE != MWCC_CORE_B52
extern void IRO_DumpType(Type* type);
extern void DumpLinearNode(IROLinear* linear);
extern void IRO_DumpIntTree(IROLinear* linear);
extern void IRO_DumpNode(IRONode* node);
#endif

#ifdef __cplusplus
}
#endif

#if MWCC_CORE == MWCC_CORE_B52
#pragma pack(pop)
#endif
#endif
