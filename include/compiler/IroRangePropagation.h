#include "compiler/mwcc_core.h"
#ifndef COMPILER_IRORANGEPROPAGATION_H
#define COMPILER_IRORANGEPROPAGATION_H

#include "compiler/common.h"
#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(push, 2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern Boolean IRO_RangePropagateInFNode(void);
#if MWCCPSP
extern CInt64 func_0055A710(Type* type);
#endif

#ifdef __cplusplus
}
#endif

#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(pop)
#endif
#endif
