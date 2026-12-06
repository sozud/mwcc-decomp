#include "driver/LowMem.h"
#include "driver/MsDos.h"
#include "driver/oslib.h"

#if !(PS2_SINCE(198) && PS2_BEFORE(210))
static OSErr memErr;
#endif

UInt32 LMGetTicks(void) {
    return (OS_GetMilliseconds() * 60) / 1000;
}

#if !(PS2_SINCE(198) && PS2_BEFORE(210))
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
