#include "driver/LowMem.h"
#include "driver/MsDos.h"
#include "driver/oslib.h"

#if !(MWCCPS2 && MWCCPS2_BUILD >= 198 && MWCCPS2_BUILD < 210)
static OSErr memErr;
#endif

UInt32 LMGetTicks(void) {
    return (OS_GetMilliseconds() * 60) / 1000;
}

#if !(MWCCPS2 && MWCCPS2_BUILD >= 198 && MWCCPS2_BUILD < 210)
UInt32 LMGetTime(void) {
    return OS_GetMilliseconds() / 1000;
}

OSErr LMGetMemErr(void) {
    return memErr;
}

void LMSetMemErr(OSErr value) {
    memErr = value;
}
#endif
