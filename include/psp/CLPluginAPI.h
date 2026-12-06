#ifndef PSP_CLPLUGINAPI_H
#define PSP_CLPLUGINAPI_H

#include "driver/oslib.h"

#ifdef __cplusplus
extern "C" {
#endif

struct CWPluginPrivateContext;

extern SInt32 func_00424690(struct CWPluginPrivateContext* context);
extern int func_004246A0(SInt32 api, const void* pluginspec, OSSpec* spec);
extern int func_004246F0(SInt32 api, const OSSpec* spec, void* pluginspec);
extern void func_00424750(SInt32 api, const void* filetime, OSTime* time);
extern void func_004247F0(SInt32 api, const OSTime* time, void* filetime);

#ifdef __cplusplus
}
#endif

#endif
