#ifndef PSP_REGCLASSES_H
#define PSP_REGCLASSES_H

#include "compiler/common.h"
#include "psp/BE.h"

extern SInt32 data_00625478[7];
extern SInt32 data_00624670[7];
extern SInt32 data_00624744[7];
extern SInt32 data_006241E0[7];
extern SInt32 data_00624C1C[7];
extern SInt32 data_0060EF70[7][BE_MAX_CLASS_REGS];
extern SInt32 data_0060E038[7][BE_MAX_CLASS_REGS];
extern UInt8 data_0060FEE8[7][BE_MAX_CLASS_REGS];
extern char* data_006242D8[7];
extern char* data_00625214[7];
extern char data_00625EAE;
extern SInt16 data_00625E3E;

void func_00461E40(UInt32* written);

#endif
