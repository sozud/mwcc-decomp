#include "compiler/mwcc_core.h"
// Native only (tools/mwccarm/native_build.py --compiler): the 3.0.1 back end hooks that the front
// end's 3.0.1 code still names, as weak no-ops (Runtime.c and CodeGen.c define the runtime objects and CodeGen_UpdateObject). b137's own back end (streams C and D) replaces each
// one as it lands; none of them is called on b137's preprocessor and parser path today.
#if MWCC_ARM && MWCCPSP_NATIVE
#include "compiler/CParser.h"
#include "compiler/CodeGen.h"

#define WEAK __attribute__((weak))

WEAK void CodeGen_ParsePragma(HashNameNode* name) {}
WEAK void CodeGen_UpdateOptimizerOptions(void) {}
WEAK void SetupAssembler(void) {}
WEAK void CleanupAssembler(void) {}
WEAK void CSOM_Setup(Boolean isPrecompiler) {}
WEAK void CSOM_Cleanup(void) {}
#endif
