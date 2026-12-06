#ifndef PSP_LIVENESS_H
#define PSP_LIVENESS_H

#include "compiler/common.h"
#include "psp/BE.h"

void func_004C34A0(void);
void func_004C3460(MPCodeBlock* block);
SInt32 func_004C3310(MPCode* pc); // nonzero if pc is dead
void func_004C33C0(MPCode* pc);

#endif
