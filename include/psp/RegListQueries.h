#ifndef PSP_REGLISTQUERIES_H
#define PSP_REGLISTQUERIES_H

#include "compiler/common.h"

Boolean func_004C5A00(Object* obj);
#if MWCCPS2
Boolean ps2_IsQuadwordClass(Type* type);
Boolean ps2_IsQuadwordClassLocal(Object* obj);
Boolean ps2_IsQuadwordClassPointer(Type* type);
#endif

#endif
