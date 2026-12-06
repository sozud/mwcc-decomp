#ifndef COMPILER_IROLOOPVECTOR_H
#define COMPILER_IROLOOPVECTOR_H

#include "compiler/common.h"
#include "compiler/enode.h"

#if MWCCPSP
extern Boolean IRO_IsArithmeticOp[];

extern Boolean func_004C3EC0(IROLinear* nd);
extern Boolean IRO_DefaultIsAddressMultiply(IROLinear* linear);
extern void IRO_InitializeIsArithmeticOpArray(void);
extern Boolean func_004C43C0(IROLinear* nd);
extern void func_004C4590(IROLinear* target, IROLinear* sum);
extern IROLinear* func_004C46C0(IROLinear* target, IROLinear* sum, Boolean* inLeft);
extern Boolean func_004C47F0(IROLinear* linear);
#endif

#endif
