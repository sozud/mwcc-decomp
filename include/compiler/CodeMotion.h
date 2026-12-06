#include "compiler/mwcc_core.h"
#ifndef COMPILER_CODEMOTION_H
#define COMPILER_CODEMOTION_H

#ifdef __cplusplus
extern "C" {
#endif

extern int movedloopinvariantcode;

#if MWCC_ARM
extern void moveloopinvariantcode(Object* proc); // b137 is passed the function (and ignores it)
#else
extern void moveloopinvariantcode(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
