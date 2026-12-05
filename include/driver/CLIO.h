#include "compiler/mwcc_core.h"
#ifndef DRIVER_CLIO_H
#define DRIVER_CLIO_H

#include "compiler/common.h"
#include "driver/cmdline.h"
#include "driver/oslib.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    Msg_Note = 1,
    Msg_Warning = 2,
    Msg_Error = 3,
    Msg_Alert = 4,
    Msg_Status = 5
};

typedef struct MessageRef {
    OSSpec sourcefile;
    OSSpec errorfile;
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    char* sourceline;
    SInt32 linenumber;
    SInt32 tokenoffset;
    SInt16 tokenlength;
    SInt32 selectionoffset;
    SInt16 selectionlength;
} MessageRef;

extern void SetupDebuggingTraps(void);
extern Boolean IO_Initialize(void);
extern Boolean IO_Terminate(void);
extern Boolean ShowHandle(Handle text, UInt32 size, Boolean decorate);
extern Boolean WriteHandleToFile(
    OSSpec* spec, Handle text, UInt32 size, OSType creator, OSType type
);
extern Boolean WriteBinaryHandleToFile(
    OSSpec* spec, OSType maccreator, OSType mactype, OSHandle* text
);
extern Boolean AppendHandleToFile(
    OSSpec* spec, Handle text, UInt32 size, OSType maccreator, OSType mactype
);
#else
    char* sourceline;
    SInt32 linenumber;
    SInt32 tokenoffset;
    SInt16 tokenlength;
    SInt32 selectionoffset;
    SInt16 selectionlength;
} MessageRef;

extern void SetupDebuggingTraps(void);
extern Boolean IO_Initialize(void);
extern Boolean IO_Terminate(void);
#if MWCCPSP
extern Boolean WriteBinaryHandleToFile(
    OSSpec* spec, OSType maccreator, OSType mactype, OSHandle* text
);
#endif
#if MWCCPSP // 3.0.1: text is an OS handle that knows its size
extern Boolean ShowHandle(OSHandle* text, Boolean decorate);
extern Boolean func_00416B10(const OSSpec* spec, Boolean decorate);
extern Boolean WriteHandleToFile(OSSpec* spec, OSHandle* text, OSType creator, OSType type);
extern Boolean AppendHandleToFile(OSSpec* spec, OSHandle* text, OSType maccreator, OSType mactype);
#else
extern Boolean ShowHandle(Handle text, UInt32 size, Boolean decorate);
extern Boolean WriteHandleToFile(
    OSSpec* spec, Handle text, UInt32 size, OSType creator, OSType type
);
extern Boolean WriteBinaryHandleToFile(
    OSSpec* spec, OSType maccreator, OSType mactype, OSHandle* text
);
extern Boolean AppendHandleToFile(
    OSSpec* spec, Handle text, UInt32 size, OSType maccreator, OSType mactype
);
#endif
#endif
extern void ShowWorking(int x);
extern Boolean CheckForUserBreak(void);
extern void CLPrint(const char* format, ...);
extern void CLPrintErr(const char* format, ...);
extern SInt16 CLStyledMessageDispatch(
    Plugin* plugin, MessageRef* ref, SInt32 errorNumber, SInt16 msgType, const char* format, ...
);

#ifdef __cplusplus
}
#endif

#endif
