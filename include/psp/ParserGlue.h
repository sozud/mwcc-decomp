#ifndef PSP_PARSERGLUE_H
#define PSP_PARSERGLUE_H

#include "compiler/common.h"
#include "driver/parser.h"

#ifdef __cplusplus
extern "C" {
#endif

#if MWCCPS2 && (!MWCC_CORE || MWCC_CORE > MWCC_CORE_B52)
extern Boolean compilerEnvFlag;
extern Pragma ps2_targetPragmas[];
#endif

#ifdef __cplusplus
}
#endif

#endif
