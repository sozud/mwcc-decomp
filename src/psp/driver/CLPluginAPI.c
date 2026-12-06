#include "psp/CLPluginAPI.h"
#include "driver/CLDropinCallbacks_V10.h"
#include "driver/CLErrors.h"
#include "driver/CWPlugins.h"
#include "driver/CWPluginsPrivate.h"
#include "driver/MacSpecs.h"
#include "driver/MsDos.h"
#include "driver/oslib.h"
#include <string.h>

#pragma auto_inline off

SInt32 func_00424690(CWPluginContext context) {
    return ((shellContextType*)context->shellContext)->pluginAPI;
}

int func_004246A0(SInt32 api, const void* pluginspec, OSSpec* spec) {
    switch (api) {
        case 1:
            return OS_FSSpec_To_OSSpec((const FSSpec*)pluginspec, spec);
        case 2:
            return OS_MakeSpec((const char*)pluginspec, spec, NULL);
        default:
            CLFatalError("Unsupported CWPLUGIN_API %d\n", api);
            return -1;
    }
}

int func_004246F0(SInt32 api, const OSSpec* spec, void* pluginspec) {
    switch (api) {
        case 1:
            return OS_OSSpec_To_FSSpec(spec, (FSSpec*)pluginspec);
        case 2:
            if (OS_SpecToString(spec, (char*)pluginspec, 260)) {
                return 0;
            }
            return 111;
        default:
            CLFatalError("Unsupported CWPLUGIN_API %d\n", api);
            return -1;
    }
}

void func_00424750(SInt32 api, const void* filetime, OSTime* time) {
    switch (api) {
        case 1:
            if (!filetime || !memcmp(filetime, "\0\0\0\0\0\0\0\0", 8)) {
                OS_GetTime(time);
            } else {
                OS_MacToTime(*(const UInt32*)filetime, time);
            }
            return;
        case 2:
            if (!filetime || !memcmp(filetime, "\0\0\0\0\0\0\0\0", 8)) {
                OS_GetTime(time);
            } else {
                time->dwLowDateTime = ((const OSTime*)filetime)->dwLowDateTime;
                time->dwHighDateTime = ((const OSTime*)filetime)->dwHighDateTime;
            }
            return;
        default:
            CLFatalError("Unsupported CWPLUGIN_API %d\n", api);
            return;
    }
}

void func_004247F0(SInt32 api, const OSTime* time, void* filetime) {
    switch (api) {
        case 1:
            OS_TimeToMac(*time, (UInt32*)filetime);
            return;
        case 2:
            ((OSTime*)filetime)->dwLowDateTime = time->dwLowDateTime;
            ((OSTime*)filetime)->dwHighDateTime = time->dwHighDateTime;
            return;
        default:
            CLFatalError("Unsupported CWPLUGIN_API %d\n", api);
            return;
    }
}
