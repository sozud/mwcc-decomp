#include "compiler/mwcc_core.h"
#ifndef COMPILER_IROJUMP_H
#define COMPILER_IROJUMP_H

#include "compiler/common.h"
#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(push, 2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern Boolean IRO_DoJumpChaining(void);
extern void IRO_MakeReachable(IRONode* node);
extern Boolean IRO_RemoveUnreachable(void);
extern Boolean IRO_RemoveRedundantJumps(void);
extern Boolean IRO_RemoveLabels(void);

#ifdef __cplusplus
}
#endif

#if MWCC_OLD_LATE || MWCC_ARM
#pragma pack(pop)
#endif
#endif
