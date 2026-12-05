#include "compiler/mwcc_core.h"
#ifndef DRIVER_CLCOMPILERLINKERDROPIN_V10_H
#define DRIVER_CLCOMPILERLINKERDROPIN_V10_H

#include "compiler/common.h"
#include "driver/CWPlugins.h"
#include "driver/DropInCompilerLinker.h"

#ifdef __cplusplus
extern "C" {
#endif

extern CW_CALLBACK UCBCachePrecompiledHeader(
    CWPluginContext context, const CWFileSpec* filespec, CWMemHandle pchhandle
);
extern CW_CALLBACK UCBLoadObjectData(
    CWPluginContext context, SInt32 whichfile, CWMemHandle* objectdata
);
extern CW_CALLBACK UCBStoreObjectData(
    CWPluginContext context, SInt32 whichfile, CWObjectData* object
);
extern CW_CALLBACK UCBFreeObjectData(
    CWPluginContext context, SInt32 whichfile, CWMemHandle objectdata
);
extern CW_CALLBACK UCBDisplayLines(CWPluginContext context, SInt32 nlines);
extern CW_CALLBACK UCBBeginSubCompile(
    CWPluginContext context, SInt32 whichfile, CWPluginContext* subContext
);
extern CW_CALLBACK UCBEndSubCompile(CWPluginContext subContext);
extern CW_CALLBACK UCBGetPrecompiledHeaderSpec(
    CWPluginContext context, CWFileSpec* pchspec, const char* intarget
);
extern CW_CALLBACK UCBGetResourceFile(CWPluginContext context, CWFileSpec* filespec);
extern CW_CALLBACK UCBPutResourceFile(
    CWPluginContext context, const char* prompt, const char* name, CWFileSpec* filespec
);
extern CW_CALLBACK UCBLookUpUnit(
    CWPluginContext context,
    const char* name,
    Boolean isdependency,
    const void** unitdata,
    SInt32* unitdatalength
);
extern CW_CALLBACK UCBSBMfiles(CWPluginContext context, short libref);
extern CW_CALLBACK UCBStoreUnit(
    CWPluginContext context,
    const char* inunitname,
    CWMemHandle unitdata,
    CWDependencyTag dependencytag
);
extern CW_CALLBACK UCBReleaseUnit(CWPluginContext context, void* unitdata);
extern CW_CALLBACK UCBUnitNameToFileName(
    CWPluginContext context, const char* unitname, char* filename
);
extern CW_CALLBACK UCBOSAlert(CWPluginContext context, const char* message, OSErr errorcode);
extern CW_CALLBACK UCBOSErrorMessage(CWPluginContext context, const char* message, OSErr errorcode);
extern CW_CALLBACK UCBGetModifiedFiles(
    CWPluginContext context, SInt32* modifiedFileCount, const SInt32** modifiedFiles
);
extern CW_CALLBACK UCBGetSuggestedObjectFileSpec(
    CWPluginContext context, SInt32 whichfile, CWFileSpec* fileSpec
);
extern CW_CALLBACK UCBGetStoredObjectFileSpec(
    CWPluginContext context, SInt32 whichfile, CWFileSpec* fileSpec
);
#if MWCCPSP
extern CW_CALLBACK UCBGetRuntimeSettings(CWPluginContext context);
#endif

#ifdef __cplusplus
}
#endif

#endif
