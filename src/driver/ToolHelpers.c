#include "driver/ToolHelpers.h"
#if MWCCPSP
#include "driver/PluginSpecs.h"
#endif
#include "driver/CWParserPluginsPrivate.h"
#include "driver/CWPlugins.h"
#include "driver/CWPluginsPrivate.h"
#include "driver/Files.h"
#include "driver/Generic.h"
#include "driver/IO.h"
#include "driver/MacSpecs.h"
#include "driver/MsDos.h"
#include "driver/option_system.h"
#include "driver/oslib.h"
#include "driver/ParserErrors.h"
#include "driver/ParserFace.h"
#include "driver/ParserHelpers.h"
#include "driver/pref_structs.h"
#include "driver/Projects.h"
#include "driver/Targets.h"
#include <errno.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

static Boolean setStage;
char linkerOutputFilename[256];
Boolean setLinkerOutputFilename;
Boolean setOutputDirectory;
SInt16 outputOrdering;

int Opt_HandleOutputName(const char* opt, void* var, const char* filename, int flags) {
    OSSpec spec;
    int err;
    SInt32 result;
    Boolean isfile;

    if (!filename) {
        filename = opt;
    }

    if ((pCmdLine.state == OptsCmdLineState_CompileAndLink ||
         (pCmdLine.state == OptsCmdLineState_Unset && pTool->TYPE == CWDROPINLINKERTYPE)) &&
        pCmdLine.toDisk != 4) {
        if (setLinkerOutputFilename) {
            CLPReportError(CLPStr41, filename);
            return FALSE;
        }
        setLinkerOutputFilename = TRUE;
        if (pTool->TYPE == CWDROPINCOMPILERTYPE) {
            strncpy(linkerOutputFilename, filename, 256);
        } else {
            OSSpec spec;
            int err;
            Boolean isfile;
            err = OS_MakeSpec(filename, &spec, &isfile);
            if (err) {
                CLPOSAlert(CLPStr64, err, filename);
                return FALSE;
            }
            if (isfile) {
                OS_NameSpecToString(&spec.name, linkerOutputFilename, 260);
            }
            SetOutputFileDirectory(&spec.path);
        }
        return TRUE;
    } else {
        err = OS_MakeSpec(filename, &spec, &isfile);
        if (err) {
            CLPOSAlert(CLPStr64, err, filename);
            return FALSE;
        }

        if (!err && !isfile) {
#if MWCCPSP
#if CW_PLUGIN_PATHSPEC
            CWFileSpec ofd;
#else
            FSSpec ofd;
#endif
#else
            FSSpec ofd;
#endif
            if (setOutputDirectory) {
                CLPReportError(CLPStr59, filename);
                return FALSE;
            }
            setOutputDirectory = TRUE;

#if MWCCPSP
#if CW_PLUGIN_PATHSPEC
            func_004246F0(2, &spec, &ofd);
#else
            OS_OSSpec_To_FSSpec(&spec, &ofd);
#endif
#else
            OS_OSSpec_To_FSSpec(&spec, &ofd);
#endif
            result = CWParserSetOutputFileDirectory(parseopts.context, &ofd);
            if (result) {
                failedCallback = "CWParserSetOutputFileDirectory";
                longjmp(exit_plugin, result);
            }
            return TRUE;
        } else {
            SInt32 index;
            CWProjectFileInfo pfi;
            if (parseopts.lastoutputname[0]) {
                CLPReportError(CLPStr41, filename);
                return FALSE;
            }
            strncpy(parseopts.lastoutputname, filename, 256);
            if (pCmdLine.stages == CmdLineStageMask_Dp) {
                return TRUE;
            }

            if (outputOrdering == OutputOrdering_None || outputOrdering == OutputOrdering_After) {
                CWGetProjectFileCount(parseopts.context, &index);
                while (index-- > 0) {
                    if (!CWGetFileInfo(parseopts.context, index, FALSE, &pfi) &&
                        pfi.filetype == 'TEXT') {
                        outputOrdering = OutputOrdering_After;
                        break;
                    }
                }

                if (index <= 0) {
                    CWGetProjectFileCount(parseopts.context, &index);
                    if (index > 0) {
                        outputOrdering = OutputOrdering_After;
                    }
                    --index;
                }

                if (outputOrdering == OutputOrdering_None) {
                    outputOrdering = OutputOrdering_Before;
                    return TRUE;
                }

                SetFileOutputName(index, lastStage, parseopts.lastoutputname);
                parseopts.lastoutputname[0] = 0;
            }

            return TRUE;
        }
    }
}

int ValidateToolState(Boolean mustHaveFiles) {
    if (parseopts.noOptions) {
        pCmdLine.state = OptsCmdLineState_NoAction;
        ShowVersion(TRUE);
        return TRUE;
    }

    if (parseopts.success) {
        if (!parseopts.userSpecifiedFiles) {
            if (!parseopts.hadAnyOutput) {
                if (mustHaveFiles) {
                    CLPReportError(CLPStr70);
                    return FALSE;
                }
            } else {
                if (mustHaveFiles) {
                    pCmdLine.state = OptsCmdLineState_NoAction;
                }
                return TRUE;
            }
        } else if (parseopts.unusedFiles > 0) {
            CLPReportError(CLPStr69);
            return FALSE;
        }
    }

    if (pCmdLine.state == OptsCmdLineState_Unset ||
        (parseopts.userSpecifiedFiles > 0 && pCmdLine.state == OptsCmdLineState_NoAction)) {
        pCmdLine.state = OptsCmdLineState_CompileAndLink;
    }

    if (!setStage) {
        pCmdLine.stages = CmdLineStageMask_Cg;
        if (pCmdLine.state == OptsCmdLineState_Compile) {
            pCmdLine.toDisk |= 2;
        }
    }

    if (pCmdLine.state == OptsCmdLineState_CompileAndLink &&
        !(pCmdLine.stages & CmdLineStageMask_Cg)) {
        pCmdLine.state = OptsCmdLineState_Compile;
    }

    return TRUE;
}

int Opt_IncreaseVerbosity(const char* opt, void* var, const char* arg, int flags) {
    if (pCmdLine.verbose) {
        pCmdLine.verbose++;
    } else {
        pCmdLine.verbose = 2;
    }

    Parser_StorePanels(parseopts.context);
    return TRUE;
}

//! @matching_workaround no ^ FALSE reads no as an integer, as the original does
int Opt_SetStage(const char* opt, void* str, const char* arg, int flags) {
    unsigned char* ptr;
    Boolean set;
    Boolean no;
    UInt16 flag;

    ptr = (unsigned char*)str;
    if (flags & PARAMPARSEFLAGS_NEGATED) {
        no = TRUE;
    } else {
        no = FALSE;
    }
    set = no ^ TRUE;

    while (*ptr) {
        if (*ptr == '+') {
            set = !no;
        } else if (*ptr == '-') {
            set = no ^ FALSE;
        } else if (*ptr == '|') {
            set = no ^ TRUE;
        } else {
            flag = (ptr[0] << 8) | ptr[1];
            setStage = TRUE;

            switch (flag) {
                case 'Cg':
                    if (set) {
                        pCmdLine.stages |= CmdLineStageMask_Cg;
                    } else {
                        pCmdLine.stages &= ~CmdLineStageMask_Cg;
                    }
                    lastStage = CmdLineStage_Cg;
                    break;
                case 'Ds':
                    if (set) {
                        pCmdLine.stages |= CmdLineStageMask_Ds;
                    } else {
                        pCmdLine.stages &= ~CmdLineStageMask_Ds;
                    }
                    lastStage = CmdLineStage_Ds;
                    break;
                case 'Pp':
                    if (set) {
                        pCmdLine.stages |= CmdLineStageMask_Pp;
                    } else {
                        pCmdLine.stages &= ~CmdLineStageMask_Pp;
                    }
                    lastStage = CmdLineStage_Pp;
                    break;
                case 'Dp':
                    if (set) {
                        pCmdLine.stages |= CmdLineStageMask_Dp;
                    } else {
                        pCmdLine.stages &= ~CmdLineStageMask_Dp;
                    }
                    break;
                default:
                    CLPFatalError("Bad stage settings in %s (%c%c)\n", str, ptr[0], ptr[1]);
            }

            ++ptr;
        }

        ++ptr;
    }

    return TRUE;
}

int Opt_RedirectStream(const char* opt, void* file, const char* filename) {
    OSSpec spec;
    int err;
    FILE* nw;

    err = OS_MakeFileSpec(filename, &spec);
    if (err) {
        CLPReportError(CLPStr78, filename, OS_GetErrText(err));
        return FALSE;
    }

    nw = freopen(OS_SpecToString(&spec, STSbuf, sizeof(STSbuf)), "wt", (FILE*)file);
    if (!nw) {
        CLPReportError(CLPStr78, filename, strerror(errno));
        return FALSE;
    }

    return TRUE;
}

#if MWCC_ARM
// b137 0x41C7CA: -fullLicenseSearch's handler (its SET_T sets the flag already). It returns no
// value: the caller sees what eax holds, the handler's address, so a success
int Opt_FullLicenseSearch(const char* opt, void* var, const char* arg, int flags) {
    if (!pCmdLine.fullLicenseSearch) {
        pCmdLine.fullLicenseSearch = TRUE;
    }
#if MWCCPSP_NATIVE
    return TRUE;
#endif
}
#endif
