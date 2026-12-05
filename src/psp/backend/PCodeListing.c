#include "compiler/mwcc_core.h"
#include "compiler/common.h"

// 0x4AFF90..0x4AFFE0: listing hooks, empty in the release build.
int func_004AFF90() {
    return 0;
}

int func_004AFFA0() {
    return 0;
}

void func_004AFFB0() {}

void func_004AFFC0() {}

void func_004AFFD0() {}

void func_004AFFE0() {}

// 0x4AFFF0: the pcode listing (empty in the release compiler)
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
void BE_DumpPCode(char* name, char* title) {}

void func_004B0000(void) {}
#endif
