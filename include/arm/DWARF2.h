#ifndef ARM_DWARF2_H
#define ARM_DWARF2_H
#include "compiler/tokens.h"
#include "compiler/objects.h"
#include "psp/ELFgen.h"

// mwccarm b137 DWARF2.c (src/arm/obj/DWARF2.c)
extern void DWARF2_InitPositions(void);
extern TStreamPos* DWARF2_InternPosition(TStreamPos* pos);
extern void DWARF2_Setup(void);
extern void DWARF2_DeclareFunction(
    Object* func, TStreamPos* funcinfo, int global, ELFSymbol* sym, SInt32 size, SInt32 offset
);
extern void DWARF2_DeclareData(Object* obj, Boolean global, ELFSymbol* sym, SInt32 size);

#endif
