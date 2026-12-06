#include "driver/CWPluginsPrivate.h"
#include "driver/CLDropinCallbacks_V10.h"
#include "driver/CWPlugins.h"
#include "driver/Files.h"
#include "driver/MsDos.h"
#if MWCCPSP
#include "driver/PluginSpecs.h"
#include <string.h>
#endif

extern "C" {
#if MWCCPSP
#pragma pack(push, 2)
// a CWPLUGIN_API 2 plugin's file info: the file is a Windows path
typedef struct PluginFileInfo2 {
    Boolean fullsearch;
    char dependencyType;
    SInt32 isdependentoffile;
    Boolean suppressload;
    Boolean padding;
    const char* filedata;
    SInt32 filedatalength;
    short filedatatype;
    short fileID;
    char filespec[260]; // +0x14
    Boolean alreadyincluded; // +0x118
    Boolean recordbrowseinfo; // +0x119
#if MWCC_ARM
    SInt32 unk11A; // +0x11A
    UInt8 reservedARM[12];
#endif
} PluginFileInfo2;

// a CWPLUGIN_API 1 plugin's file info: the file is a Mac FSSpec
typedef struct PluginFileInfo1 {
    Boolean fullsearch;
    char dependencyType;
    SInt32 isdependentoffile;
    Boolean suppressload;
    Boolean padding;
    const char* filedata;
    SInt32 filedatalength;
    short filedatatype;
    short fileID;
    char filespec[70]; // +0x14
    Boolean alreadyincluded; // +0x5A
    Boolean recordbrowseinfo; // +0x5B
#if MWCC_ARM
    SInt32 unk5C; // +0x5C
#endif
} PluginFileInfo1;

// a CWPLUGIN_API 2 plugin's message ref
typedef struct PluginMessageRef2 {
    char sourcefile[260];
    SInt32 linenumber; // +0x104
    short tokenoffset;
    short tokenlength;
    SInt32 selectionoffset;
    SInt32 selectionlength;
} PluginMessageRef2;

// a CWPLUGIN_API 2 plugin's project file info: a Windows path and FILETIMEs
typedef struct PluginProjectFileInfo2 {
    char filespec[260];
    OSTime moddate; // +0x104
    short segment; // +0x10C
    Boolean hasobjectcode;
    Boolean hasresources;
    Boolean isresourcefile;
    Boolean weakimport;
    Boolean initbefore;
    Boolean gendebug;
    OSTime objmoddate; // +0x114
    char dropinname[256]; // +0x11C
    short fileID; // +0x21C
    Boolean recordbrowseinfo;
    Boolean reserved;
    OSType filetype; // +0x220
    OSType filecreator;
    Boolean hasunitdata; // +0x228
    Boolean mergeintooutput;
    UInt32 unitdatadependencytag; // +0x22A
} PluginProjectFileInfo2;

// a CWPLUGIN_API 1 plugin's project file info: a Mac FSSpec and Mac times
typedef struct PluginProjectFileInfo1 {
    char filespec[70];
    UInt32 moddate; // +0x46
    short segment; // +0x4A
    Boolean hasobjectcode;
    Boolean hasresources;
    Boolean isresourcefile;
    Boolean weakimport;
    Boolean initbefore;
    Boolean gendebug;
    UInt32 objmoddate; // +0x52
    char dropinname[32]; // +0x56
    short fileID; // +0x76
    Boolean recordbrowseinfo;
    Boolean reserved;
    OSType filetype; // +0x7A
    OSType filecreator;
    Boolean hasunitdata; // +0x82
    Boolean mergeintooutput;
    UInt32 unitdatadependencytag; // +0x84
} PluginProjectFileInfo1;
#pragma pack(pop)

typedef struct ShellMessageRef {
    OSSpec sourcefile;
    SInt32 linenumber;
    short tokenoffset;
    short tokenlength;
    SInt32 selectionoffset;
    SInt32 selectionlength;
} ShellMessageRef;

static void func_004163E0(
    CWPluginContext context, ShellMessageRef* out, const PluginMessageRef2* in
);
static void func_00416440(CWPluginContext context, const ShellFileInfo* in, PluginFileInfo2* out);
static void func_004164A0(CWPluginContext context, const ShellFileInfo* in, PluginFileInfo1* out);
static void func_00416500(
    CWPluginContext context, const CWProjectFileInfo* in, PluginProjectFileInfo2* out
);
static void func_00416630(
    CWPluginContext context, const CWProjectFileInfo* in, PluginProjectFileInfo1* out
);
#endif

static Boolean ValidateContext(CWPluginContext context) {
    return (context && context->shellSignature == 'CWIE') &&
        !(context->request == reqInitialize ||
          context->request == reqTerminate ||
          context->request == reqIdle);
}

static Boolean ValidateInitTermContext(CWPluginContext context) {
    return context &&
        (context->shellSignature == 'CWIE') &&
        ((context->request == reqInitialize) ||
         (context->request == reqTerminate) ||
         (context->request == reqIdle));
}

static Boolean IsVCSContext(CWPluginContext context) {
    return context && (context->pluginType == CWDROPINVCSTYPE);
}

#if MWCCPSP
// 0x415710: a shell spec for this plugin
int func_00415710(CWPluginContext context, const OSSpec* spec, void* pluginspec) {
    return func_004246F0(func_00424690(context), spec, pluginspec);
}

// 0x415730: a plugin's spec for the shell
int func_00415730(CWPluginContext context, const CWFileSpec* pluginspec, OSSpec* spec) {
    return func_004246A0(func_00424690(context), pluginspec, spec);
}

// 0x415750: a shell time for this plugin
void func_00415750(CWPluginContext context, OSTime time, void* filetime) {
    func_004247F0(func_00424690(context), &time, filetime);
}

// 0x415770: a plugin's time for the shell
void func_00415770(CWPluginContext context, const void* filetime, OSTime* time) {
    func_00424750(func_00424690(context), filetime, time);
}
#endif

CW_CALLBACK CWGetPluginRequest(CWPluginContext context, SInt32* request) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (request == NULL) {
        return cwErrInvalidParameter;
    }

    *request = context->request;
    return cwNoErr;
}

CW_CALLBACK CWGetAPIVersion(CWPluginContext context, SInt32* version) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (version == NULL) {
        return cwErrInvalidParameter;
    }

    *version = context->apiVersion;
    return cwNoErr;
}
#if MWCCPSP
CW_CALLBACK CWGetCallbackOSError(CWPluginContext context, SInt32* error) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (error == NULL) {
        return cwErrInvalidParameter;
    }
    if (func_00424690(context) == 1) {
        *(SInt16*)error = (SInt16)context->callbackOSError;
    } else {
        *error = context->callbackOSError;
    }
    return cwNoErr;
}

// 0x415890
CW_CALLBACK CWSetPluginOSError(CWPluginContext context, SInt32 err) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (func_00424690(context) == 1) {
        context->pluginOSError = (SInt16)err;
    } else {
        context->pluginOSError = err;
    }
    return cwNoErr;
}
#endif

CW_CALLBACK CWGetProjectFile(CWPluginContext context, CWFileSpec* projectSpec) {
    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (projectSpec == NULL) {
        return cwErrInvalidParameter;
    }

#if MWCCPSP
    func_00415710(context, &context->projectFile, projectSpec);
#else
    *projectSpec = context->projectFile;
#endif
    return cwNoErr;
}

CW_CALLBACK CWGetTargetName(CWPluginContext context, char* name, short maxLength) {
    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }

    if (context->apiVersion >= 8) {
        return context->callbacks->cbGetTargetName(context, name, maxLength);
    } else {
        return cwErrRequestFailed;
    }
}

CW_CALLBACK CWGetProjectFileCount(CWPluginContext context, SInt32* count) {
    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (count == NULL) {
        return cwErrInvalidParameter;
    }

    *count = context->numFiles;
    return cwNoErr;
}

#if !MWCCPSP
CW_CALLBACK CWGetFileInfo(
    CWPluginContext context,
    SInt32 whichfile,
    Boolean checkFileLocation,
    CWProjectFileInfo* fileinfo
) {
    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (fileinfo == NULL) {
        return cwErrInvalidParameter;
    }

    return context->callbacks->cbGetFileInfo(context, whichfile, checkFileLocation, fileinfo);
}
#endif

#if MWCCPSP
// 0x4159F0: the shell's project file info, converted for this plugin
CW_CALLBACK CWGetFileInfo(
    CWPluginContext context,
    SInt32 whichfile,
    Boolean checkFileLocation,
    CWProjectFileInfo* fileinfo
) {
    CWProjectFileInfo info; // the shell's
    CWResult result;

    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (fileinfo == NULL) {
        return cwErrInvalidParameter;
    }

    result = context->callbacks->cbGetFileInfo(context, whichfile, checkFileLocation, &info);
    if (!result) {
        if (func_00424690(context) == 1) {
            func_00416630(context, &info, reinterpret_cast<PluginProjectFileInfo1*>(fileinfo));
        } else {
            func_00416500(context, &info, reinterpret_cast<PluginProjectFileInfo2*>(fileinfo));
        }
    }
    return result;
}

// 0x415AB0: the shell looks the file up with its own file info
CW_CALLBACK CWFindAndLoadFile(CWPluginContext context, const char* filename, CWFileInfo* fileinfo) {
    ShellFileInfo info;
    CWResult result;

    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (filename == NULL) {
        return cwErrInvalidParameter;
    }
    if (fileinfo == NULL) {
        return cwErrInvalidParameter;
    }

    memset(&info, 0, sizeof(info));
    info.fullsearch = fileinfo->fullsearch;
    info.dependencyType = fileinfo->dependencyType;
    info.isdependentoffile = fileinfo->isdependentoffile;
    info.suppressload = fileinfo->suppressload;
#if MWCC_ARM
    // b137 reads it at the API 2 offset whatever the plugin API
    info.unk21A = reinterpret_cast<PluginFileInfo2*>(fileinfo)->unk11A;
#endif
    result = context->callbacks->cbFindAndLoadFile(
        context, filename, reinterpret_cast<CWFileInfo*>(&info)
    );
    if (!result) {
        if (func_00424690(context) == 1) {
            func_004164A0(context, &info, reinterpret_cast<PluginFileInfo1*>(fileinfo));
        } else {
            func_00416440(context, &info, reinterpret_cast<PluginFileInfo2*>(fileinfo));
        }
    }
    return result;
}
#else
CW_CALLBACK CWFindAndLoadFile(CWPluginContext context, const char* filename, CWFileInfo* fileinfo) {
    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (filename == NULL) {
        return cwErrInvalidParameter;
    }
    if (fileinfo == NULL) {
        return cwErrInvalidParameter;
    }

    return context->callbacks->cbFindAndLoadFile(context, filename, fileinfo);
}
#endif

static CWResult EnsureCachedAccessPaths(CWPluginContext context) {
    if (!context->accessPathList) {
        CWResult res = context->callbacks->cbCacheAccessPathList(context);
        if (res) {
            return res;
        }
        if (!context->accessPathList) {
            return cwErrRequestFailed;
        }
    }
    return cwNoErr;
}

CW_CALLBACK CWGetAccessPathListInfo(CWPluginContext context, CWAccessPathListInfo* pathListInfo) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (pathListInfo == NULL) {
        return cwErrInvalidParameter;
    }
    if (context->apiVersion < 10) {
        return cwErrInvalidCallback;
    }
    CWResult res = EnsureCachedAccessPaths(context);
    if (res) {
        return res;
    }
    pathListInfo->systemPathCount = context->accessPathList->systemPathCount;
    pathListInfo->userPathCount = context->accessPathList->userPathCount;
    pathListInfo->alwaysSearchUserPaths = context->accessPathList->alwaysSearchUserPaths;
    pathListInfo->convertPaths = context->accessPathList->convertPaths;
    return cwNoErr;
}

#if MWCCPSP
// 0x415C90: the shell takes its own spec
CW_CALLBACK CWGetFileText(
    CWPluginContext context,
    const CWFileSpec* filespec,
    const char** text,
    SInt32* textLength,
    short* filedatatype
) {
    OSSpec spec;

    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!filespec) {
        return cwErrInvalidParameter;
    }
    if (!text) {
        return cwErrInvalidParameter;
    }
    if (!textLength) {
        return cwErrInvalidParameter;
    }
    if (!filedatatype) {
        return cwErrInvalidParameter;
    }
    func_00415730(context, filespec, &spec); // the shell's spec
    return context->callbacks->cbGetFileText(
        context, reinterpret_cast<const CWFileSpec*>(&spec), text, textLength, filedatatype
    );
}
#else
CW_CALLBACK CWGetFileText(
    CWPluginContext context,
    const CWFileSpec* filespec,
    const char** text,
    SInt32* textLength,
    short* filedatatype
) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!filespec) {
        return cwErrInvalidParameter;
    }
    if (!text) {
        return cwErrInvalidParameter;
    }
    if (!textLength) {
        return cwErrInvalidParameter;
    }
    if (!filedatatype) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbGetFileText(context, filespec, text, textLength, filedatatype);
}
#endif

#if MWCC_ARM
// 0x41F180: a file's text mapped into memory by the shell (handled: it is text); API 15 on
CW_CALLBACK CWPluginCallbackC0(
    CWPluginContext context,
    const CWFileSpec* filespec,
    const char** text,
    SInt32* textLength,
    Boolean* handled,
    CWMemHandle* handle
) {
    OSSpec spec;

    if (context->apiVersion < 15) {
        return cwErrRequestFailed;
    }
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!filespec) {
        return cwErrInvalidParameter;
    }
    if (!text) {
        return cwErrInvalidParameter;
    }
    if (!textLength) {
        return cwErrInvalidParameter;
    }
    if (!handled) {
        return cwErrInvalidParameter;
    }
    if (!handle) {
        return cwErrInvalidParameter;
    }
    func_00415730(context, filespec, &spec); // the shell's spec
    return context->callbacks->cbGetFileTextExtended(
        context, reinterpret_cast<const CWFileSpec*>(&spec), text, textLength, handled, handle
    );
}

// 0x41F2B0: and released
CW_CALLBACK CWPluginCallbackC4(CWPluginContext context, CWMemHandle handle) {
    if (context->apiVersion < 15) {
        return cwErrRequestFailed;
    }
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!handle) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbReleaseFileTextExtended(context, handle);
}
#endif

CW_CALLBACK CWReleaseFileText(CWPluginContext context, const char* text) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }

    if (!text) {
        return cwNoErr;
    }
    return context->callbacks->cbReleaseFileText(context, text);
}
CW_CALLBACK CWReportMessage(
    CWPluginContext context,
    const CWMessageRef* msgRef,
    const char* line1,
    const char* line2,
    short errorlevel,
    SInt32 errorNumber
) {
#if MWCCPSP
    // 0x415DC0: the shell's callbacks take a message ref with its own spec
    ShellMessageRef ref;

    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (msgRef) {
        func_004163E0(context, &ref, reinterpret_cast<const PluginMessageRef2*>(msgRef));
    }
    return context->callbacks->cbReportMessage(
        context, msgRef ? (const CWMessageRef*)&ref : NULL, line1, line2, errorlevel, errorNumber
    );
#else
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbReportMessage(
        context, msgRef, line1, line2, errorlevel, errorNumber
    );
#endif
}

CW_CALLBACK CWAlert(
    CWPluginContext context, const char* msg1, const char* msg2, const char* msg3, const char* msg4
) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbAlert(context, msg1, msg2, msg3, msg4);
}

CW_CALLBACK CWShowStatus(CWPluginContext context, const char* line1, const char* line2) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbShowStatus(context, line1, line2);
}

CW_CALLBACK CWUserBreak(CWPluginContext context) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbUserBreak(context);
}

CW_CALLBACK CWGetNamedPreferences(
    CWPluginContext context, const char* prefsname, CWMemHandle* prefsdata
) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!prefsname) {
        return cwErrInvalidParameter;
    }
    if (!prefsdata) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbGetNamedPreferences(context, prefsname, prefsdata);
}

#if MWCCPSP
// 0x415F60: the shell takes its own spec and time (converted from the plugin's)
CW_CALLBACK CWSetModDate(
    CWPluginContext context, const CWFileSpec* filespec, CWFileTime* moddate, Boolean isGenerated
) {
    OSSpec spec;
    OSTime time;

    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!filespec) {
        return cwErrInvalidParameter;
    }
    func_00415730(context, filespec, &spec);
    func_00415770(context, moddate, &time);
    return context->callbacks->cbSetModDate(
        context,
        reinterpret_cast<CWFileSpec*>(&spec),
        reinterpret_cast<CWFileTime*>(&time),
        isGenerated
    );
}
#else
CW_CALLBACK CWSetModDate(
    CWPluginContext context, const CWFileSpec* filespec, CWFileTime* moddate, Boolean isGenerated
) {
    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!filespec) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbSetModDate(context, filespec, moddate, isGenerated);
}
#endif

CW_CALLBACK CWAddProjectEntry(
    CWPluginContext context,
    const CWFileSpec* fileSpec,
    Boolean isGenerated,
    const CWNewProjectEntryInfo* projectEntryInfo,
    SInt32* whichfile
) {
    if (IsVCSContext(context) || !ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!fileSpec) {
        return cwErrInvalidParameter;
    }
    if (context->apiVersion < 8) {
        return cwErrRequestFailed;
    }
#if MWCCPSP
    // 0x416010: the shell takes an OSSpec
    {
        OSSpec spec;
        func_00415730(context, fileSpec, &spec);
        return context->callbacks->cbAddProjectEntry(
            context,
            reinterpret_cast<const CWFileSpec*>(&spec),
            isGenerated,
            projectEntryInfo,
            whichfile
        );
    }
#else
    return context->callbacks->cbAddProjectEntry(
        context, fileSpec, isGenerated, projectEntryInfo, whichfile
    );
#endif
}

CW_CALLBACK CWCreateNewTextDocument(CWPluginContext context, const CWNewTextDocumentInfo* docinfo) {
    if (!ValidateContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!docinfo) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbCreateNewTextDocument(context, docinfo);
}

#if MWCCPSP
// 0x416110
CW_CALLBACK CWAllocateMemory(
    CWPluginContext context, SInt32 size, Boolean isPermanent, void** ptr
) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!ptr) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbAllocateMemory(context, size, isPermanent, ptr);
}
#endif
#if MWCC_ARM
// mwccarm b137 0x41F6E0
CW_CALLBACK CWFreeMemory(CWPluginContext context, void* ptr, Boolean isPermanent) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!ptr) {
        return cwNoErr;
    }
    return context->callbacks->cbFreeMemory(context, ptr, isPermanent);
}
#endif

CW_CALLBACK CWAllocMemHandle(
    CWPluginContext context, SInt32 size, Boolean useTempMemory, CWMemHandle* handle
) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!handle) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbAllocMemHandle(context, size, useTempMemory, handle);
}

CW_CALLBACK CWFreeMemHandle(CWPluginContext context, CWMemHandle handle) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbFreeMemHandle(context, handle);
}

#if MWCCPSP || MWCC_OLD_LATE
// 0x416210
CW_CALLBACK CWResizeMemHandle(CWPluginContext context, CWMemHandle handle, SInt32 newSize) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbResizeMemHandle(context, handle, newSize);
}
#endif

CW_CALLBACK CWLockMemHandle(
    CWPluginContext context, CWMemHandle handle, Boolean moveHi, void** ptr
) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!ptr) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbLockMemHandle(context, handle, moveHi, ptr);
}

CW_CALLBACK CWUnlockMemHandle(CWPluginContext context, CWMemHandle handle) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbUnlockMemHandle(context, handle);
}

CW_CALLBACK CWDonePluginRequest(CWPluginContext, CWResult resultCode) {
    return resultCode;
}

CW_CALLBACK CWCheckoutLicense(
    CWPluginContext context,
    const char* featureName,
    const char* licenseVersion,
    SInt32 flags,
    void* reserved,
    SInt32* cookie
) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbCheckoutLicense(
        context, featureName, licenseVersion, flags, reserved, cookie
    );
}

CW_CALLBACK CWCheckinLicense(CWPluginContext context, SInt32 cookie) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    return context->callbacks->cbCheckinLicense(context, cookie);
}

#if MWCCPSP
// 0x416390: a plugin tells which CWPLUGIN_API its file specs follow
CW_CALLBACK CWSetPluginAPI(CWPluginContext context, SInt32 api) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
#if MWCC_PS2_SHARED
    shellContextType* sc = static_cast<shellContextType*>(context->shellContext);
    if (api == 1) {
        goto set;
    }
    if (api == 2) {
        goto set;
    }
    return cwErrInvalidParameter;
set:
    sc->pluginAPI = api;
    return cwNoErr;
#else
    if (api == 1 || api == 2) {
        static_cast<shellContextType*>(context->shellContext)->pluginAPI = api;
        return cwNoErr;
    }
    return cwErrInvalidParameter;
#endif
}

#if MWCC_ARM
// 0x41FA60: whether the shell runs under the IDE on this host
CW_CALLBACK b137_func_0041FA60(CWPluginContext context, Boolean* value) {
    if (!ValidateContext(context) && !ValidateInitTermContext(context)) {
        return cwErrInvalidParameter;
    }
    if (!value) {
        return cwErrInvalidParameter;
    }
    *value = context->ideLocal;
    return cwNoErr;
}
#endif

static void func_004163E0(
    CWPluginContext context, ShellMessageRef* out, const PluginMessageRef2* in
) {
    func_00415730(context, reinterpret_cast<const CWFileSpec*>(in->sourcefile), &out->sourcefile);
    out->linenumber = in->linenumber;
    out->tokenoffset = in->tokenoffset;
    out->tokenlength = in->tokenlength;
    out->selectionoffset = in->selectionoffset;
    out->selectionlength = in->selectionlength;
}

static void func_00416440(CWPluginContext context, const ShellFileInfo* in, PluginFileInfo2* out) {
    out->filedata = in->filedata;
    out->filedatalength = in->filedatalength;
    out->filedatatype = in->filedatatype;
    out->fileID = in->fileID;
    func_00415710(context, &in->filespec, out->filespec);
    out->alreadyincluded = in->alreadyincluded;
    out->recordbrowseinfo = in->recordbrowseinfo;
#if MWCC_ARM
    out->unk11A = in->unk21A;
#endif
}

static void func_004164A0(CWPluginContext context, const ShellFileInfo* in, PluginFileInfo1* out) {
    out->filedata = in->filedata;
    out->filedatalength = in->filedatalength;
    out->filedatatype = in->filedatatype;
    out->fileID = in->fileID;
    func_00415710(context, &in->filespec, out->filespec);
    out->alreadyincluded = in->alreadyincluded;
    out->recordbrowseinfo = in->recordbrowseinfo;
#if MWCC_ARM
    out->unk5C = in->unk21A;
#endif
}

static void func_00416500(
    CWPluginContext context, const CWProjectFileInfo* in, PluginProjectFileInfo2* out
) {
    func_00415710(context, &in->filespec, out->filespec);
    func_00415750(context, in->moddate, &out->moddate);
    out->segment = in->segment;
    out->hasobjectcode = in->hasobjectcode;
    out->hasresources = in->hasresources;
    out->isresourcefile = in->isresourcefile;
    out->weakimport = in->weakimport;
    out->initbefore = in->initbefore;
    out->gendebug = in->gendebug;
    func_00415750(context, in->objmoddate, &out->objmoddate);
    OS_NameSpecToString(&in->dropinname, out->dropinname, 260);
    out->fileID = in->fileID;
    out->recordbrowseinfo = in->recordbrowseinfo;
    out->filetype = in->filetype;
    out->filecreator = in->filecreator;
    out->hasunitdata = in->hasunitdata;
    out->mergeintooutput = in->mergeintooutput;
    out->unitdatadependencytag = in->unitdatadependencytag;
}

static void func_00416630(
    CWPluginContext context, const CWProjectFileInfo* in, PluginProjectFileInfo1* out
) {
    func_00415710(context, &in->filespec, out->filespec);
    func_00415750(context, in->moddate, &out->moddate);
    out->segment = in->segment;
    out->hasobjectcode = in->hasobjectcode;
    out->hasresources = in->hasresources;
    out->isresourcefile = in->isresourcefile;
    out->weakimport = in->weakimport;
    out->initbefore = in->initbefore;
    out->gendebug = in->gendebug;
    func_00415750(context, in->objmoddate, &out->objmoddate);
    OS_NameSpecToString(&in->dropinname, out->dropinname, 260);
    out->fileID = in->fileID;
    out->recordbrowseinfo = in->recordbrowseinfo;
    out->filetype = in->filetype;
    out->filecreator = in->filecreator;
    out->hasunitdata = in->hasunitdata;
    out->mergeintooutput = in->mergeintooutput;
    out->unitdatadependencytag = in->unitdatadependencytag;
}
#endif
}
