#include "compiler/mwcc_core.h"
#ifndef COMPILER_IROTRANSFORM_H
#define COMPILER_IROTRANSFORM_H

#include "compiler/common.h"
#include "compiler/enode.h"
#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(push, 2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#if MWCCPSP
extern ENodeType ComplementaryOp[IRO_MAXEXPR];
#endif
extern void IRO_InitializeAssignmentOpArray(void);
extern void IRO_InitializeComplementaryOpArray(void);
extern void IRO_InitializeComplementaryOpLogicalArray(void);
extern void IRO_DoTransformations(void);
extern Boolean IRO_TransformSelfAssignmentToAssignment(IROLinear* nd);
extern void IRO_TransformTree(Statement* statements);
#if MWCC_OLD
#if !MWCC_OLD_LATE
extern void IRO_NarrowExpressions(Statement* statements);
#endif
#endif

#ifdef __cplusplus
}
#endif

#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(pop)
#endif
#endif
