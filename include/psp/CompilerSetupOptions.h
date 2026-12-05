#ifndef PSP_COMPILERSETUPOPTIONS_H
#define PSP_COMPILERSETUPOPTIONS_H

#include "compiler/common.h"
#include "driver/parser.h"

#ifdef __cplusplus
extern "C" {
#endif

#if MWCCPS2 && !MWCC_CORE
extern Boolean ppDumpFlag;
extern Handle compilerAdditionalDefines;
extern Boolean localCompilerFlag0;
extern Boolean localCompilerFlag1;
extern Boolean localCompilerFlag2;
extern Boolean localCompilerFlag3;
extern Boolean localCompilerFlag4;
extern Boolean cppPS2Includes;
extern Pragma additionalPragmas[];

extern int func_00412770(const char* opt, void* var, const char* arg, int flags);
extern int func_00412800(void);
extern int func_004128B0(void);
extern int func_004129E0(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
