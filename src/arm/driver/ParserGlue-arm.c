// mwccarm 3.0 build 137: the ARM command-line parser tool (0x408080..0x4083B0), the counterpart of
// src/psp/driver/ParserGlue-psp.c. b137 has one option set (no GCC-compatible tool and no
// dispatcher): RegisterStaticParserToolInfo installs parser_arm (0x5B9868) directly.
//
// The tool record, its option lists and its preference panels are data in the exe. The native
// build generates them (tools/mwccarm/native_build.py, with tools/mwccpsp/gen_parser_psp.py).
// b137's front-end panels are larger than 3.0.1's and start out zeroed: PreParse fills in their
// defaults. Their fields are written by offset until the front end (stream B) names them.
#include "driver/Arguments.h"
#include "driver/IO.h"
#include "driver/option_system.h"
#include "driver/parser.h"
#include "driver/ParserFace.h"
#include "driver/cmdline.h"
#include "driver/ParserHelpers.h"
#include "driver/pref_structs.h"
#include "driver/Projects.h"
#include "driver/ToolHelpers.h"
#include "driver/ToolHelpers-cc.h"
#include <string.h>

extern PCmdLine pCmdLine; // 0x5AF6E8, "CmdLine Panel"
extern Handle definesHandle;
extern ParserTool parser_arm; // 0x5B9868

// b137's panels (PrefDataPanel table at 0x5B9718): pref_structs.h declares the 3.0.1 types of
// pFrontEndC (b137: 0x14C bytes at 0x63BBB0, "C/C++ Compiler") and pWarningC (0x20 bytes at
// 0x6398E8, "C/C++ Warnings"); their b137 fields are reached by offset
extern UInt8 pPreprocessorC[0x8016]; // 0x63E306, "C/C++ Preprocessor"
extern UInt8 pLinkerARM[0x154]; // 0x5AFA0A, "MW ARM Linker Panel"
#define FRONTENDC ((UInt8*)&pFrontEndC)
#define WARNINGC ((UInt8*)&pWarningC)
extern UInt8 armEolTokens; // 0x64641D (an option sets it; PostParse copies it to the linker panel)

Boolean useDefaultIncludes = TRUE; // 0x5AFC10
extern Boolean setLinkerOutputFilename; // 0x64632C (ToolHelpers.c)
extern char linkerOutputFilename[]; // 0x631FA0

// the preprocessor panel's prefix text (+0x16)
#define PREP_PREFIX ((char*)pPreprocessorC + 0x16)

static void FrontEndC_Defaults(UInt8* p) {
    memset(p, 0, 0x14C);
    *(SInt16*)p = 0x12;
    p[2] = 0;
    p[3] = 0;
    p[4] = 0;
    p[5] = 0;
    p[6] = 0;
    p[7] = 0;
    p[0x40] = 0;
    p[9] = 0;
    p[0x29] = 0;
    p[0x2B] = 1;
    p[0x2C] = 1;
    p[0x2D] = 0;
    p[0x2E] = 0;
    p[0x2F] = 0;
    p[0x30] = 1;
    p[0x32] = 0;
    p[0x33] = 0;
    p[0x34] = 1;
    *(SInt16*)(p + 0x38) = 0;
    p[0x3A] = 0;
    p[0x3D] = 0;
    p[0x3E] = 0;
    p[0x3F] = 1;
    p[0x140] = 0x12;
    p[0x141] = 0;
    p[0x142] = 0;
    p[0x143] = 0;
    p[0x144] = 0;
}

static void PreprocessorC_Defaults(UInt8* p) {
    memset(p, 0, 0x8016);
    *(SInt16*)p = 3;
    p[6] = 1;
    p[9] = 1;
    p[2] = 1;
    p[3] = 1;
    p[7] = 1;
    p[8] = 1;
    p[0xA] = 0;
    p[4] = 0;
    memset(p + 0xB, 0, 0xB);
    p[0x16] = 0;
}

static void WarningC_Defaults(UInt8* p) {
    memset(p, 0, 0x20);
    *(SInt16*)p = 6;
    p[0x2] = 0;
    p[0x3] = 0;
    p[0x4] = 0;
    p[0x5] = 0;
    p[0x6] = 0;
    p[0x7] = 0;
    p[0x8] = 0;
    p[0x9] = 0;
    p[0xA] = 0;
    p[0xB] = 0;
    p[0xC] = 0;
    p[0xD] = 0;
    p[0xE] = 0;
    p[0xF] = 0;
    p[0x10] = 0;
    p[0x11] = 0;
    p[0x12] = 0;
    p[0x13] = 0;
    p[0x14] = 0;
    p[0x15] = 0;
    p[0x16] = 0;
    p[0x17] = 0;
    p[0x18] = 0;
}

int PreParse(void) {
    setLinkerOutputFilename = FALSE;
    linkerOutputFilename[0] = 0;
    definesHandle = NULL;
    useDefaultIncludes = TRUE;
    FrontEndC_Defaults(FRONTENDC);
    FRONTENDC[0x32] = 1;
    PreprocessorC_Defaults(pPreprocessorC);
    WarningC_Defaults(WARNINGC);
    return TRUE;
}

int MidParse(void) {
    const char* match;
    const char* env;

    if (pCmdLine.state == OptsCmdLineState_Unset) {
        pCmdLine.state = OptsCmdLineState_CompileAndLink;
    }
    if (parseopts.possibleFiles > 0 && useDefaultIncludes) {
        if ((env = GetEnvVar("MWCARMIncludes\0MWCIncludes\0", TRUE, &match))) {
            if (!AddAccessPathList(env, ';', ':', 1, (char*)match, TRUE, -1, FALSE)) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

int PostParse(void) {
    static const char* name = "(command-line defines)";

    if (definesHandle) {
        if (pCmdLine.verbose) {
            ShowTextHandle(name, definesHandle);
        }
        AddVirtualFile(name, &definesHandle);
        strcpy(PREP_PREFIX, "#include \"(command-line defines)\"\n");
    } else {
        PREP_PREFIX[0] = 0;
    }
    pLinkerARM[2] = pCmdLine.debugInfo;
    pLinkerARM[3] = armEolTokens;
    FinishCompilerTool();
    if (!ValidateToolState(TRUE)) {
        return FALSE;
    }
    if (linkerOutputFilename[0]) {
        Arg_AddToToolArgs(&linkargs, ATK_ARG_END, NULL);
        Arg_AddToToolArgs(&linkargs, ATK_ARG, "-o");
        Arg_AddToToolArgs(&linkargs, ATK_ARG_END, NULL);
        Arg_AddToToolArgs(&linkargs, ATK_ARG, linkerOutputFilename);
        Arg_AddToToolArgs(&linkargs, ATK_ARG_END, NULL);
    }
    return TRUE;
}

int RegisterStaticParserToolInfo(void) {
    return SetParserToolInfo(&parser_arm);
}
