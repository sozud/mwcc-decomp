// mwccarm 3.0 build 137: the target's optimizer option hooks (0x4344D0..0x434500), which
// OptimizerHelpers.c calls. The ARM target adds nothing to the global optimizer's options.
#include "driver/TargetOptimizerHelpers-eabi-ppc.h"

int TargetSetOptFlags(short val, Boolean set) {
    return FALSE;
}

void TargetDisplayOptimizationOptions(Handle txt) {}

void TargetSetPragmaOptimizationsToUnspecified(void) {}
