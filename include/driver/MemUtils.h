#ifndef DRIVER_MEMUTILS_H
#define DRIVER_MEMUTILS_H

#include "compiler/mwcc_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#if OLD_IS(OLD_233)
// 2.3.3: cdecl (its callers pop the arguments: Path_Init 0x4280FA, ret without imm16)
#define MEMUTILS_CC
#else
#define MEMUTILS_CC __stdcall
#endif

extern void* MEMUTILS_CC xmalloc(const char* what, int size);
extern void* MEMUTILS_CC xcalloc(const char* what, int size);
extern void* MEMUTILS_CC xrealloc(const char* what, void* old, int size);
extern char* MEMUTILS_CC xstrdup(const char* str);
extern void MEMUTILS_CC xfree(void* ptr);
#if MWCC_ARM
extern void* __stdcall xglobalalloc(int size);
extern void* __stdcall xglobalalloc2(int size);
#endif

#ifdef __cplusplus
}
#endif

#endif
