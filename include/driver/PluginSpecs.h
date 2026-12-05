#ifndef DRIVER_PLUGINSPECS_H
#define DRIVER_PLUGINSPECS_H

#include "driver/CWPlugins.h"
#include "driver/Files.h"
#include "driver/oslib.h"
#include "psp/CLPluginAPI.h"

#ifdef __cplusplus
extern "C" {
#endif

extern int func_00415710(
    struct CWPluginPrivateContext* context, const OSSpec* spec, void* pluginspec
);
extern int func_00415730(
    struct CWPluginPrivateContext* context, const CWFileSpec* pluginspec, OSSpec* spec
);
extern void func_00415750(struct CWPluginPrivateContext* context, OSTime time, void* filetime);
extern void func_00415770(
    struct CWPluginPrivateContext* context, const void* filetime, OSTime* time
);

#ifdef __cplusplus
}
#endif

#endif
