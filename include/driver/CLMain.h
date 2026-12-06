#include "compiler/mwcc_core.h"
#ifndef DRIVER_CLMAIN_H
#define DRIVER_CLMAIN_H

#include "compiler/common.h"
#include "driver/CLProj.h"
#include "driver/CLTarg.h"
#include "driver/cmdline.h"
#include "driver/CWPlugins.h"
#include "driver/Memory.h"
#include "driver/MsDos.h"
#include "driver/oslib.h"
#include "driver/pref_structs.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CLState {
    int argc;
    char** argv;
#if !MWCC_OLD
#if MWCCPSP
    char** envp; // 3.0.1: a copy of the environment (Main_CopyEnvironment)
#endif
#endif
    OSType cpu;
    OSType os;
    OSType plugintype;
    OSType language;
    OSType parserstyle;
    OSSpec programSpec;
    const char* programName;
    SInt16 countWarnings;
    SInt16 countErrors;
    Boolean pluginDebug;
    Boolean userBreak;
    Boolean withholdWarnings;
    Boolean withholdErrors;
    OSSpec makefileSpec;
    OSPathSpec sbmPathSpec;
    OSHandle browseTableHandle;
    char* stdout_base;
    Boolean stdout_written;
#if MWCC_ARM
    // mwccarm's special options (CLMain.c): 0x958 bytes
    Boolean baMode; // +0x545: --ba
    char* pluginPath; // +0x548: --plugin-path
    Boolean ideDirSet; // +0x54C
    Boolean pluginDirSet; // +0x54D
    OSSpec ideDir; // +0x54E: --ide-dir
    OSSpec pluginDir; // +0x752: --plugin-dir
#endif
} CLState;

extern int numPlugins;
extern struct CLPluginInfo* pluginInfo;
extern int numPanels;
extern const char** panelNames;
extern CWCommandLineArgs* panel_args;
extern CWCommandLineArgs* plugin_args;
extern Target* gTarg;
extern PCmdLine optsCmdLine;
extern PCmdLineEnvir optsEnvir;
extern PCmdLineCompiler optsCompiler;
extern PCmdLineLinker optsLinker;
extern CLState clState;
extern char cmdline_build_date[32];
extern char cmdline_build_time[32];

enum {
    Result_Success = 0,
    Result_Failed = 1,
    Result_Cancelled = 2
};

extern void Main_PassSpecialArgs(int* argc, char*** argv);
extern int Main_Initialize(int argc, char** argv);
extern int Main_Terminate(int exitcode);
extern int Main_Driver(void);

#ifdef __cplusplus
}
#endif

#endif
