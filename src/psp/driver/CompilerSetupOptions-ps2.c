#include "compiler/mwcc_core.h"
#include "psp/CompilerSetupOptions.h"
#include "psp/ParserGlue.h"
#include "compiler/common.h"
#include "driver/Arguments.h"
#include "driver/IO.h"
#include "driver/Memory.h"
#include "driver/OptimizerHelpers.h"
#include "driver/ParserFace.h"
#include "driver/ParserHelpers.h"
#include "driver/ParserHelpers-cc.h"
#include "driver/Projects.h"
#include "driver/StdTargetWarningHelpers-cc.h"
#include "driver/StringUtils.h"
#include "driver/ToolHelpers.h"
#include "driver/ToolHelpers-cc.h"
#include "driver/pref_structs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if MWCCPS2 && !MWCC_CORE
Boolean ppDumpFlag;
Handle compilerAdditionalDefines;
Boolean localCompilerFlag2;
Boolean localCompilerFlag3;
Boolean localCompilerFlag4;
Boolean cppPS2Includes = TRUE;
Boolean localCompilerFlag0 = TRUE;
Boolean localCompilerFlag1 = TRUE;
extern Boolean useDefaultIncludes;

int func_00412770(const char* opt, void* var, const char* arg, int flags) {
    char buffer[1024];
    const char* comma;
    int length;

    while (*arg) {
        comma = strchr(arg, ',');
        if (comma) {
            length = comma - arg;
            strncpy(buffer, arg, length);
            buffer[length] = '\0';
            arg = &comma[1];
        } else {
            strcpy(buffer, arg);
            arg = "";
        }
        Arg_AddToToolArgs(&linkargs, ATK_ARG_END, NULL);
        Arg_AddToToolArgs(&linkargs, ATK_ARG, buffer);
    }
    return TRUE;
}

Pragma additionalPragmas[] = {
    {&localCompilerFlag2, "dollar_identifiers", 0},
    {&localCompilerFlag4, "cpp_extensions", 0},
    {NULL, NULL, 0}
};

int func_00412800(void) {
    parseopts.ignoreUnknown = TRUE;
    setLinkerOutputFilename = FALSE;
    linkerOutputFilename[0] = 0;
    definesHandle = NULL;
    compilerAdditionalDefines = NULL;
    useDefaultIncludes = TRUE;
    cppPS2Includes = TRUE;
    compilerEnvFlag = TRUE;
    localCompilerFlag0 = FALSE;
    localCompilerFlag1 = FALSE;
    ppDumpFlag = FALSE;
    namingSysPaths = TRUE;
    dashIMinusMovesPaths = TRUE;
    pCmdLineCompiler.includeSearch = IncludeSearch_Include;
    localCompilerFlag2 = PR_UNSET;
    localCompilerFlag3 = PR_ON;
    localCompilerFlag4 = PR_UNSET;
    pCmdLine.stderr2stdout = FALSE;
    pCmdLine.msgStyle = 1;
    Opt_SavePrefs(NULL, NULL, NULL, 0);
    return TRUE;
}

int func_004128B0(void) {
    const char* match1;
    const char* match2;
    char* value;

    if (ppDumpFlag) {
        if (!(pCmdLine.stages & 1)) {
            pCmdLine.state = 2;
            pCmdLine.toDisk |= 1;
            if (!Opt_SetStage("-P", "Pp", NULL, 0)) {
                return 0;
            }
        } else {
            if (!Opt_AddStringToDefines("-P", "#pragma simple_prepdump on\n", NULL, 0)) {
                return 0;
            }
        }
    }

    if ((int)pCmdLine.state == 0) {
        pCmdLine.state = 3;
    }

    if (cppPS2Includes) {
        value = GetEnvVar("MWCppPS2Includes\0MWCppIncludes\0", 0, &match1);
        if (value && !AddAccessPathList(value, ';', ':', 0, NULL, 1, -1, 0)) {
            return 0;
        }
    }

    if (useDefaultIncludes) {
        value = GetEnvVar("MWCPS2Includes\0MWCIncludes\0", 0, &match2);
        if (value && !AddAccessPathList(value, ';', ':', 0, NULL, 1, -1, 0)) {
            return 0;
        }
    }
    return 1;
}

int func_004129E0(void) {
    static const char* name = "(command-line defines)";

    if (!SetupPragmas(warningPragmas) ||
        !SetupPragmas(ps2_targetPragmas) ||
        !SetupPragmas(additionalPragmas) ||
        !SetupPragmas(irPragmas)) {
        return FALSE;
    }

    if (!definesHandle && !compilerAdditionalDefines) {
        pFrontEndC.prefixname[0] = 0;
    } else {
        if (definesHandle && compilerAdditionalDefines) {
            SetHandleSize(definesHandle, GetHandleSize(definesHandle) - 1);
            if (MemError()) {
                fprintf(stderr, "\n*** Out of memory\n");
                exit(-23);
            }
        }
        if (compilerAdditionalDefines && HandAndHand(compilerAdditionalDefines, definesHandle)) {
            fprintf(stderr, "\n*** Out of memory\n");
            exit(-23);
        }
        if (pCmdLine.verbose) {
            ShowTextHandle(name, definesHandle);
        }
        AddVirtualFile(name, &definesHandle);
        c2pstrcpy((StringPtr)pFrontEndC.prefixname, name);
    }
    FinishCompilerTool();
    if (!ValidateToolState(TRUE)) {
        return FALSE;
    }
    if (pCmdLine.state == OptsCmdLineState_CompileAndLink && setLinkerOutputFilename) {
        Arg_AddToToolArgs(&linkargs, ATK_ARG_END, NULL);
        Arg_AddToToolArgs(&linkargs, ATK_ARG, "-o");
        Arg_AddToToolArgs(&linkargs, ATK_ARG_END, NULL);
        Arg_AddToToolArgs(&linkargs, ATK_ARG, linkerOutputFilename);
    }
    return TRUE;
}
#endif
