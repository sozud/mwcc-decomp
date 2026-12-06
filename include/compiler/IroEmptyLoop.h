#include "compiler/mwcc_core.h"
#ifndef COMPILER_IROEMPTYLOOP_H
#define COMPILER_IROEMPTYLOOP_H
#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(push, 2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern void IRO_FindEmptyLoops(void);

#ifdef __cplusplus
}
#endif

#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(pop)
#endif
#endif
