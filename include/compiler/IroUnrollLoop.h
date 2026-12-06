#include "compiler/mwcc_core.h"
#ifndef COMPILER_IROUNROLLLOOP_H
#define COMPILER_IROUNROLLLOOP_H
#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(push, 2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern void IRO_LoopUnroller(void);

#ifdef __cplusplus
}
#endif

#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(pop)
#endif
#endif
