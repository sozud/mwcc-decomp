// mwccarm 3.0 build 137: the C/C++ compiler plugin's entry point (0x433490), the counterpart of
// src/psp/driver/CCompilerPSP.c, and its license helpers. b137's compile request is its own: the
// parameter block (0x30E bytes, b137_func_00431FB0), the license, the message table, the
// preference panels, then the compiler (b137_func_0046AB60) and the results. Callees without
// source yet are named by address; the native build stubs them, so a native compile stops in the
// first one it reaches (tools/mwccarm/native_build.py --compiler).
#include "compiler/mwcc_core.h"
#include "driver/CWPlugins.h"
#include "driver/CWPluginsPrivate.h"
#include "driver/DropInCompilerLinker.h"
#include "driver/CCompiler.h"
#include "driver/ClientGlue.h"
#include "driver/pref_structs.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"

#include <string.h>

extern CW_CALLBACK CWSetPluginAPI(CWPluginContext context, SInt32 api);
extern void COS_SetPluginContext(CWPluginContext context);
extern void COS_ClearPluginContext(void);
extern void func_00439EA0(void);

extern CW_CALLBACK b137_func_0041FA60(CWPluginContext context, Boolean* value);
extern CW_CALLBACK b137_func_00442D40(CWPluginContext context, Boolean* value);
extern CW_CALLBACK b137_func_00442D80(CWPluginContext context, Boolean* value);
extern CW_CALLBACK b137_func_00443670(CWPluginContext context, Boolean* value);
extern CW_CALLBACK b137_func_004436B0(CWPluginContext context, Boolean* value);
extern CWResult b137_func_00433120(CWPluginContext context, void* request, SInt32 size);
extern CW_CALLBACK b137_func_00443550(CWPluginContext context, void* request, SInt32* size);
extern void CPrep_InitPragmas(void);
extern Boolean b137_func_0046AB60(CompilerLinkerParamBlk* params);
extern void b137_func_0046AE80(CompilerLinkerParamBlk* params);
extern void b137_func_0046B050(CompilerLinkerParamBlk* params);
extern void b137_func_0046B080(CompilerLinkerParamBlk* params);
extern void b137_func_00471680(void);
extern void b137_func_00471690(void);
extern void preprocessor_init(void);
extern void b137_func_00472BB0(void);
extern void b137_func_00473E00(void);
extern void* b137_func_00473E20(
    CWPluginContext context,
    SInt32 base,
    SInt32 a,
    SInt32 count,
    SInt32 b,
    SInt32 c,
    SInt32 d,
    SInt32 e,
    SInt32 f
);
extern void b137_func_00473F00(void* messages);
extern void b137_func_00473F40(void* messages, void* handler);
extern void b137_func_00473F80(void** messages);
extern void b137_func_0044C210(void);

extern void* b137_data_0063A730; // the message table (b137_func_00473E20)

Boolean crippled; // 0x64642B
SInt32 license_cookie;
static Boolean using_license_manager;

#pragma auto_inline off

extern char* func_004393A0(const CWFileSpec* spec);
extern int tolower(int c);
extern const char* COS_GetFileExtension(const char* name);
extern void CTool_PtoCstr(void* str);
extern void b137_func_0044D6C0(UInt8 level);
extern void b137_func_00452690(const char* encoding, Boolean flag);
extern UInt8 b137_data_0064642D;

static char extension[256]; // 0x606178

// 0x431D80
static void SetupDefaultFrontEndPrefs(PFrontEndC* prefs) {
    memset(prefs, 0, sizeof(PFrontEndC));
    prefs->version = 0x12;
    prefs->cplusplus = 0;
    prefs->checkprotos = 0;
    prefs->arm = 0;
    prefs->trigraphs = 0;
    prefs->onlystdkeywords = 0;
    prefs->enumsalwaysint = 0;
    prefs->prefixname[0] = 0;
    prefs->oldprefixname[0] = 0;
    prefs->ansistrict = 0;
    prefs->wchar_type = 1;
    prefs->enableexceptions = 1;
    prefs->dontreusestrings = 0;
    prefs->poolstrings = 0;
    prefs->dontinline = 0;
    prefs->useRTTI = 1;
    prefs->unsignedchars = 0;
    prefs->autoinline = 0;
    prefs->booltruefalse = 1;
    prefs->inlinelevel = 0;
    prefs->ecplusplus = 0;
    prefs->templateparser = 0;
    prefs->c99 = 0;
    prefs->bottomupinline = 1;
    prefs->version2 = 0x12;
    prefs->unk141 = 0;
    prefs->gccextensions = 0;
    prefs->unk143 = 0;
    prefs->unk144 = 0;
}

// 0x431E20
static int CopyFrontEndPrefs(const PFrontEndC* src, PFrontEndC* dst) {
    memcpy(dst, src, sizeof(PFrontEndC));
    return 0;
}

// 0x431E40
static void SetupDefaultWarningPrefs(PWarningC* prefs) {
    memset(prefs, 0, sizeof(PWarningC));
    prefs->version = 6;
    prefs->warn_illpragma = 0;
    prefs->warn_emptydecl = 0;
    prefs->warn_possunwant = 0;
    prefs->warn_unusedvar = 0;
    prefs->warn_unusedarg = 0;
    prefs->warn_extracomma = 0;
    prefs->pedantic = 0;
    prefs->warningerrors = 0;
    prefs->warn_hidevirtual = 0;
    prefs->warn_implicitconv = 0;
    prefs->warn_notinlined = 0;
    prefs->warn_structclass = 0;
    prefs->warn_missingreturn = 0;
    prefs->warn_no_side_effect = 0;
    prefs->warn_resultnotused = 0;
    prefs->warn_padding = 0;
    prefs->warn_impl_i2f_conv = 0;
    prefs->warn_impl_f2i_conv = 0;
    prefs->warn_impl_s2u_conv = 0;
    prefs->warn_illtokenpasting = 0;
    prefs->warn_filenamecaps = 0;
    prefs->warn_filenamecapssystem = 0;
    prefs->warn_undefmacro = 0;
}

// 0x431EC0
static int CopyWarningPrefs(const PWarningC* src, PWarningC* dst) {
    memcpy(dst, src, sizeof(PWarningC));
    return 0;
}

// 0x431EE0
static void SetupDefaultPreprocessorPrefs(PPreprocessorC* prefs) {
    memset(prefs, 0, sizeof(PPreprocessorC));
    prefs->version = 3;
    prefs->pchUsesPrefixText = 1;
    prefs->emitFile = 1;
    prefs->emitLine = 1;
    prefs->emitFullPath = 1;
    prefs->emitPragmas = 1;
    prefs->keepWhiteSpace = 1;
    prefs->encoding = 0;
    prefs->keepComments = 0;
    memset(prefs->reserved, 0, sizeof(prefs->reserved));
    prefs->prefixText[0] = 0;
}

// 0x431F30
static int CopyPreprocessorPrefs(const PPreprocessorC* src, PPreprocessorC* dst) {
    memcpy(dst, src, strlen(src->prefixText) + 0x18);
    return 0;
}

// 0x431F60: the source file's extension in lower case
static char* GetFileExtension(const CWFileSpec* spec) {
    const char* p;
    char* q;

    p = COS_GetFileExtension(func_004393A0(spec));
    q = extension;
    while (*p) {
        *q++ = tolower(*p++);
    }
    *q = 0;
    return extension;
}

// b137's CWGetTargetInfo buffer (0xB2C bytes): API 2's file specs, then the target
#pragma pack(push, 2)
typedef struct ARMTargetInfo {
    short outputType;
    char specs[3][0x104];
    SInt16 linkType; // +0x30E
    UInt8 canRun;
    UInt8 canDebug;
    UInt32 targetCPU; // +0x312
    UInt32 targetOS; // +0x316
    char rest[0xB2C - 0x31A];
} ARMTargetInfo;
#pragma pack(pop)

// 0x431FB0: the parameter block, from the plugin context; main: the file being compiled (else
// only the project's settings)
Boolean setup_param_block(
    CompilerLinkerParamBlk* params, CWPluginContext context, void* options, Boolean main
) {
    ARMTargetInfo tinfo;

    memclrw(params, sizeof(CompilerLinkerParamBlk));
    params->context = context;
    params->options = options;
    params->main = main;
    if (CWGetPluginRequest(params->context, &params->request) != cwNoErr) {
        return 0;
    }
    if (CWGetAPIVersion(params->context, &params->version) != cwNoErr) {
        return 0;
    }
    if (CWGetProjectFile(params->context, &params->targetfile) != cwNoErr) {
        return 0;
    }
    if (CWGetProjectFileCount(params->context, &params->numfiles) != cwNoErr) {
        return 0;
    }
    if (params->main) {
        if (CWGetMainFileNumber(params->context, &params->whichfile) != cwNoErr) {
            return 0;
        }
        if (CWGetMainFileSpec(params->context, &params->sourcefile) != cwNoErr) {
            return 0;
        }
        if (CWGetMainFileText(params->context, &params->sourcetext, &params->sourcetextsize) !=
            cwNoErr) {
            return 0;
        }
        if (CWIsPrecompiling(params->context, &params->precompile) != cwNoErr) {
            return 0;
        }
        if (CWIsAutoPrecompiling(params->context, &params->autoprecompile) != cwNoErr) {
            return 0;
        }
        if (CWIsPreprocessing(params->context, &params->preprocess) != cwNoErr) {
            return 0;
        }
        if (CWIsGeneratingDebugInfo(params->context, &params->SYMinfo) != cwNoErr) {
            return 0;
        }
        if (b137_func_00442D40(params->context, &params->noStage) != cwNoErr) {
            return 0;
        }
        if (params->preprocess == 2 || params->precompile == 2) {
            params->noStage = 1;
        }
    }
    if (CWIsCachingPrecompiledHeaders(params->context, &params->caching_includes) != cwNoErr) {
        return 0;
    }
    if (CWGetBrowseOptions(params->context, &params->browseoptions) != cwNoErr) {
        return 0;
    }
    params->recordbrowseinfo = !params->preprocess;
    if (CWGetMainFileID(params->context, &params->browserfileID) != cwNoErr) {
        return 0;
    }
    if (CWGetTargetInfo(params->context, (CWTargetInfo*)&tinfo) != cwNoErr) {
        return 0;
    }
    if (b137_func_00442D80(params->context, &params->srcrelincludes) != cwNoErr) {
        return 0;
    }
    params->linkType = tinfo.linkType;
    params->targetOS = tinfo.targetOS;
    params->targetCPU = tinfo.targetCPU;
    if (CWGetTargetName(params->context, params->idetargetname, sizeof(params->idetargetname)) !=
        cwNoErr) {
        return 0;
    }
    if (b137_func_0041FA60(params->context, &params->ideLocal) != cwNoErr) {
        return 0;
    }
    if (b137_func_00443670(params->context, &params->stage10) != cwNoErr) {
        return 0;
    }
    if (b137_func_004436B0(params->context, &params->flag6C5) != cwNoErr) {
        return 0;
    }
    return 1;
}

// 0x4327E0
static void ConvertFrontEndPrefs(const PFrontEndC* src, PFrontEndC* dst) {
    int err = 0;

    if (src) {
        if (src->version > 0x12) {
            memcpy(dst, src, sizeof(PFrontEndC));
        } else {
            err = CopyFrontEndPrefs(src, dst);
        }
    }
    if (!src || err) {
        SetupDefaultFrontEndPrefs(dst);
    }
}

// 0x432830
static void ConvertWarningPrefs(const PWarningC* src, PWarningC* dst) {
    int err = 0;

    if (src) {
        if (src->version > 6) {
            memcpy(dst, src, sizeof(PWarningC));
        } else {
            err = CopyWarningPrefs(src, dst);
        }
    }
    if (!src || err) {
        SetupDefaultWarningPrefs(dst);
    }
}

// 0x432880
static void ConvertPreprocessorPrefs(const PPreprocessorC* src, PPreprocessorC* dst) {
    int err = 0;

    if (src) {
        if (src->version > 3) {
            memcpy(dst, src, strlen(src->prefixText) + 0x19);
        } else {
            err = CopyPreprocessorPrefs(src, dst);
        }
    }
    if (!src || err) {
        SetupDefaultPreprocessorPrefs(dst);
    }
}

// 0x4328E0: a preference panel, through its converter (or zeros)
static CWResult GetPanelPrefs(
    CWPluginContext context,
    const char* name,
    void* prefs,
    SInt32 size,
    void (*convert)(const void*, void*)
) {
    CWMemHandle handle;
    void* ptr;
    CWResult err;

    if (!(err = CWGetNamedPreferences(context, name, &handle)) &&
        !(err = CWLockMemHandle(context, handle, 0, &ptr))) {
        if (convert) {
            convert(ptr, prefs);
        } else {
            memcpy(prefs, ptr, size);
        }
        CWUnlockMemHandle(context, handle);
        CWFreeMemHandle(context, handle);
    } else if (convert) {
        convert(NULL, prefs);
    } else {
        memset(prefs, 0, size);
    }
    return err;
}

// 0x432990: copts from the plugin's panels
void initialize_compiler_options(CompilerLinkerParamBlk* params) {
    void* ptr;
    PGlobalOptimizer pGlobalOptimizer;
    CWResult err;
    PPreprocessorC pPreprocessor;
    PWarningC pWarningC;
    PFrontEndC pFrontEnd;
    CompilerLinkerOptions* options;
    CWPluginContext context;
    char* ext;
    Boolean pp;

    options = params->options;
    context = params->context;
    memclrw(options, 0x26A);
    err = GetPanelPrefs(
        context,
        "C/C++ Preprocessor",
        &pPreprocessor,
        sizeof(PPreprocessorC),
        (void (*)(const void*, void*))ConvertPreprocessorPrefs
    );
    GetPanelPrefs(
        context,
        "C/C++ Compiler",
        &pFrontEnd,
        sizeof(PFrontEndC),
        (void (*)(const void*, void*))ConvertFrontEndPrefs
    );
    options->littleendian = 0;
    options->cplusplus = 1;
    ext = GetFileExtension(&params->sourcefile);
    if (!strcmp(ext, ".c") || !strcmp(ext, ".h") || !strcmp(ext, ".pch")) {
        options->cplusplus = pFrontEnd.cplusplus;
    }
    options->checkprotos = pFrontEnd.checkprotos;
    options->ARMscoping = pFrontEnd.arm;
    options->onlystdkeywords = pFrontEnd.onlystdkeywords;
    options->enumsalwaysint = pFrontEnd.enumsalwaysint;
    options->ANSIstrict = pFrontEnd.ansistrict;
    options->exceptions = pFrontEnd.enableexceptions;
    options->dont_reuse_strings = pFrontEnd.dontreusestrings;
    options->poolstrings = pFrontEnd.poolstrings;
    options->dontinline = pFrontEnd.dontinline;
    options->RTTI = pFrontEnd.useRTTI;
    if (pFrontEnd.version2 < 0x11 && err) {
        CTool_PtoCstr(pFrontEnd.prefixname);
        strcpy((char*)options->oldprefixname, pFrontEnd.prefixname);
    } else {
        options->oldprefixname[0] = 0;
    }
    options->unsigned_char = pFrontEnd.unsignedchars;
    options->auto_inline = pFrontEnd.autoinline;
    options->booltruefalse = pFrontEnd.booltruefalse;
    options->inlinelevel = pFrontEnd.inlinelevel;
    options->wchar_type = pFrontEnd.wchar_type;
    options->ecplusplus = pFrontEnd.ecplusplus;
    options->defer_codegen = 0;
    b137_func_0044D6C0(pFrontEnd.unk144);
    options->trigraphs = pFrontEnd.trigraphs;
    if (pFrontEnd.version2 < 0x11 && err) {
        options->multibyteaware = pFrontEnd.multibyteaware;
        options->mpwc_relax = pFrontEnd.mpwpointerstyle;
        options->mpwc_newline = pFrontEnd.mpwcnewline;
    }
    if (pFrontEnd.templateparser) {
        options->parse_func_templ = 1;
        options->parse_mfunc_templ = 1;
        options->warn_no_typename = 1;
    }
    options->c9x = pFrontEnd.c99;
    options->inline_bottom_up = pFrontEnd.bottomupinline;
    options->unknown52 = 15;
    options->inline_bottom_up_once = 1;
    options->unk24A = 0x7FFFFFFF;
    options->inlinemaxsize = 256;
    options->inlinemaxtotalsize = 10000;
    options->unk246 = 0;
    options->unk1BE[0] = pFrontEnd.unk143;
    options->gcc_extensions = pFrontEnd.gccextensions;

    GetPanelPrefs(
        context,
        "C/C++ Warnings",
        &pWarningC,
        sizeof(PWarningC),
        (void (*)(const void*, void*))ConvertWarningPrefs
    );
    options->warn_illpragma = pWarningC.warn_illpragma;
    options->warn_emptydecl = pWarningC.warn_emptydecl;
    options->warn_possunwant = pWarningC.warn_possunwant;
    options->warn_unusedvar = pWarningC.warn_unusedvar;
    options->warn_unusedarg = pWarningC.warn_unusedarg;
    options->warn_extracomma = pWarningC.warn_extracomma;
    options->pedantic = pWarningC.pedantic;
    options->warn_missingreturn = pWarningC.pedantic;
    options->warningerrors = pWarningC.warningerrors;
    options->warn_hidevirtual = pWarningC.warn_hidevirtual;
    options->warn_implicitconv = pWarningC.warn_implicitconv;
    options->warn_notinlined = pWarningC.warn_notinlined;
    options->warn_structclass = pWarningC.warn_structclass;
    options->warn_missingreturn = pWarningC.warn_missingreturn;
    options->warn_no_side_effect = pWarningC.warn_no_side_effect;
    options->warn_resultnotused = pWarningC.warn_resultnotused;
    options->warn_padding = pWarningC.warn_padding;
    options->warn_impl_i2f_conv = pWarningC.warn_impl_i2f_conv;
    options->warn_impl_f2i_conv = pWarningC.warn_impl_f2i_conv;
    options->warn_impl_s2u_conv = pWarningC.warn_impl_s2u_conv;
    options->warn_illtokenpasting = pWarningC.warn_illtokenpasting;
    options->warn_filenamecaps = pWarningC.warn_filenamecaps;
    options->warn_filenamecaps_system = pWarningC.warn_filenamecapssystem;
    options->warn_undefmacro = pWarningC.warn_undefmacro;
    options->warn_ptr_int_conv = pWarningC.warn_ptr_int_conv;

    b137_func_00452690(NULL, 0);
    if (err) {
        params->prefixtext = NULL;
    } else {
        pp = params->preprocess && params->stage10;
        options->line_prepdump = pPreprocessor.emitLine || pp;
        options->fullpath_prepdump = pPreprocessor.emitFullPath || pp;
        options->keepcomments = pPreprocessor.keepComments;
        options->pragma_prepdump = pPreprocessor.emitPragmas || pp;
        options->space_prepdump = pPreprocessor.keepWhiteSpace || pp;
        b137_data_0064642D = pPreprocessor.pchUsesPrefixText && !params->stage10;
        options->simple_prepdump = !(pPreprocessor.emitFile || pp);
        options->multibyteaware = 0;
        switch (pPreprocessor.encoding) {
            case 1:
                options->multibyteaware = 1;
                b137_func_00452690(NULL, 0);
                break;
            case 2:
                b137_func_00452690("system", 0);
                break;
            case 3:
                b137_func_00452690("UTF-8", 0);
                break;
            case 4:
                b137_func_00452690("Shift-JIS", 0);
                break;
            case 5:
                b137_func_00452690("EUC-JP", 0);
                break;
            case 6:
                b137_func_00452690("ISO-2022-JP", 0);
                break;
            default:
                b137_func_00452690(NULL, 0);
                break;
        }
        if (!CWAllocMemHandle(
                context, strlen(pPreprocessor.prefixText) + 1, 0, &params->prefixtext
            ) &&
            !CWLockMemHandle(context, params->prefixtext, 0, &ptr)) {
            strcpy(ptr, pPreprocessor.prefixText);
            CWUnlockMemHandle(context, params->prefixtext);
        }
    }

    GetPanelPrefs(
        context, "ARM Global Optimizer", &pGlobalOptimizer, sizeof(PGlobalOptimizer), NULL
    );
    options->optimization_level = pGlobalOptimizer.optimizationlevel;
    options->optimizesize = pGlobalOptimizer.optfor == 1;
    options->inlineforsize = 1;
    if (options->optimizesize) {
        options->inline_bottom_up_once = 0;
    }
    options->crippled = crippled;
    options->unrollfactor = 8;
    options->unknownF6 = 8;
    options->unrollinstrfactor = 100;
    options->srcrelincludes = params->srcrelincludes;
    options->filesyminfo = params->SYMinfo;
    options->filesyminfo |= params->request == -14;
    options->appltype = 'CWIE';
    options->headtype = 'MMCH';
    options->texttype = 'TEXT';
}

// 0x433010
void GetLicense(void) {
    if (!license_cookie) {
        crippled = 0;
        CWCheckoutLicense(cparams.context, "Win32_Plugins_ARM", "2.0", 0, NULL, &license_cookie);
        using_license_manager = 1;
    }
}

// 0x433050
void ReleaseLicense(void) {
    if (license_cookie && using_license_manager) {
        CWCheckinLicense(cparams.context, license_cookie);
    }
    using_license_manager = 0;
    license_cookie = 0;
}

#pragma auto_inline reset

// 0x433470 (3.0.1's func_004234E0): the browse data handed to the plugin context (CBrowse_Finish
// calls it): the list shrunk, its handle stored as params->object.browsedata
extern void ShrinkGList(GList* gl);
extern CWMemHandle COS_DetachHandle(Handle* handle);

void func_004234E0(CompilerLinkerParamBlk* params, GList* gl) {
    ShrinkGList(gl);
    params->object.browsedata = COS_DetachHandle((Handle*)gl); // gl->data, its first field
}

extern Boolean b137_data_0063D739; // copts+0x1BF: the object is written to its own file
extern UInt8 b137_data_006464B4; // the deferred code generation level (CMiddleLayer.c)
extern CW_CALLBACK CWGetSuggestedObjectFileSpec(
    CWPluginContext context, SInt32 whichfile, CWFileSpec* fileSpec
);
extern CW_CALLBACK CWGetMemHandleSize(CWPluginContext context, CWMemHandle handle, SInt32* size);
extern int COS_FileNew(const CWFileSpec* spec, void** refNum);
extern int COS_FileWrite(void* refNum, const void* buffPtr, SInt32 count);
extern void COS_FileClose(void* refNum);
extern int COS_FileTest(const CWFileSpec* spec);
extern int COS_FileDelete(const CWFileSpec* spec);
extern int COS_FileChangeExtension(CWFileSpec* spec, const char* ext, Boolean flag);
extern Boolean COS_EqualFileNames(const CWFileSpec* a, const CWFileSpec* b);
extern void CError_SetNullErrorToken(void);
extern void CError_Error(int code, ...);

// 0x4322F0 (inlined into MWC_main in 3.0.1): the preprocessed text, or the object with the
// dependencies the compile added; the object goes to its own file with copts+0x1BF, and a
// stale IR object next to it is deleted
static short store_compile_results(Boolean compiled) {
    CWNewTextDocumentInfo docinfo;
    CompilerDependencyLink* link;
    struct CWDependencyInfo* deps;
    CWFileSpec objspec;
    CWFileSpec irspec;
    void* ref;
    void* ptr;
    SInt32 size;
    int count;
    int i;
    CWResult result;

    result = cwErrRequestFailed;
    if (cparams.preprocess) {
        if (cparams.object.objectdata) {
            memset(&docinfo, 0, sizeof(docinfo));
            docinfo.text = cparams.object.objectdata;
            cparams.object.objectdata = NULL;
            result = CWCreateNewTextDocument(cparams.context, &docinfo);
        }
        return result;
    }
    if (!compiled) {
        return result;
    }

    if (cparams.extradependencies) {
        count = cparams.object.dependencyCount;
        for (link = cparams.extradependencies; link; link = link->next) {
            count++;
        }
        result = CWAllocateMemory(cparams.context, count * 0x10C, FALSE, (void**)&deps);
        if (result) {
            return result;
        }
        for (i = 0; i < cparams.object.dependencyCount; i++) {
            memcpy((char*)deps + i * 0x10C, (char*)cparams.object.dependencies + i * 0x10C, 0x10C);
        }
        for (link = cparams.extradependencies; link; link = link->next, i++) {
            memcpy((char*)deps + i * 0x10C, link, 0x10C);
        }
        cparams.object.dependencyCount = count;
        cparams.object.dependencies = deps;
    }

    if (cparams.precompile || cparams.noStage) {
        cparams.object.objectdata = NULL;
        cparams.object.objectfile = NULL;
        result = CWStoreObjectData(cparams.context, cparams.whichfile, &cparams.object);
    } else if (b137_data_0063D739) {
        if (cparams.object.objectdata) {
            result = CWGetSuggestedObjectFileSpec(cparams.context, cparams.whichfile, &objspec);
            if (!result) {
                if (!COS_FileNew(&objspec, &ref)) {
                    CWLockMemHandle(cparams.context, cparams.object.objectdata, FALSE, &ptr);
                    CWGetMemHandleSize(cparams.context, cparams.object.objectdata, &size);
                    if (COS_FileWrite(ref, ptr, size)) {
                        CError_SetNullErrorToken();
                        CError_Error(0x106, &objspec);
                        result = cwErrRequestFailed;
                    }
                    COS_FileClose(ref);
                    CWUnlockMemHandle(cparams.context, cparams.object.objectdata);
                } else {
                    CError_SetNullErrorToken();
                    CError_Error(0x105, &objspec);
                    result = cwErrRequestFailed;
                }
                cparams.object.objectdata = NULL;
                cparams.object.objectfile = &objspec;
                if (result) {
                    return result;
                }
            }
        }
        if (cparams.object.objectfile && !COS_FileTest(cparams.object.objectfile)) {
            result = cwNoErr;
        }
        if (!result) {
            result = CWStoreObjectData(cparams.context, cparams.whichfile, &cparams.object);
        }
    } else {
        result = CWStoreObjectData(cparams.context, cparams.whichfile, &cparams.object);
        if (b137_data_006464B4 != 2 &&
            !CWGetSuggestedObjectFileSpec(cparams.context, cparams.whichfile, &irspec) &&
            !COS_FileChangeExtension(&irspec, ".irobj", FALSE) &&
            !COS_FileTest(&irspec) &&
            !COS_EqualFileNames(&irspec, &cparams.sourcefile)) {
            COS_FileDelete(&irspec);
        }
    }

    if (result) {
        CError_Error(0x19A, result, func_004393A0(&cparams.sourcefile));
    }
    return result;
}

CWPLUGIN_ENTRY(MWC_main)(CWPluginContext context) {
    char request_data[0x10C];
    SInt32 request;
    SInt32 size;
    CWResult result;
    Boolean compiled;

    result = cwNoErr;
    CWGetPluginRequest(context, &request);
    switch (request) {
        case reqInitialize:
            CWSetPluginAPI(context, 2);
            cparams.context = context;
            cparamblkptr = &cparams;
            license_cookie = 0;
            b137_func_00471680();
            preprocessor_init();
            CPrep_InitPragmas();
            break;
        case reqTerminate:
            cparams.context = context;
            cparamblkptr = &cparams;
            b137_func_00472BB0();
            b137_func_00471690();
            ReleaseLicense();
            break;
        case reqCompile:
        case -14:
            cparams.context = context;
            cparamblkptr = &cparams;
            COS_SetPluginContext(context);
            setup_param_block(&cparams, context, &copts, 1);
            GetLicense();
            if (license_cookie) {
                b137_func_00473E00();
                b137_data_0063A730 =
                    b137_func_00473E20(cparams.context, 10000, 1, 463, 100, 10099, 0, 0x145, 0x147);
                b137_func_00473F40(b137_data_0063A730, b137_func_0044C210);
                initialize_compiler_options(&cparams);
                b137_func_0046B080(&cparams);
                b137_func_0046AE80(&cparams);
                b137_func_0046B080(&cparams);
                b137_func_0046B050(&cparams);
                compiled = b137_func_0046AB60(&cparams);
                if (request) {
                    result = compiled ? cwNoErr : cwErrRequestFailed;
                } else {
                    result = store_compile_results(compiled);
                }
                if (cparams.prefixtext) {
                    CWFreeMemHandle(cparams.context, cparams.prefixtext);
                    cparams.prefixtext = NULL;
                }
                b137_func_00473F00(b137_data_0063A730);
                b137_func_00473F80(&b137_data_0063A730);
                func_00439EA0();
            } else {
                result = cwErrSilent;
            }
            COS_ClearPluginContext();
            break;
        case -18:
            if (!(result = b137_func_00443550(context, request_data, &size))) {
                result = b137_func_00433120(context, request_data, size);
            }
            break;
    }
    return CWDonePluginRequest(context, result);
}

// the plugin's descriptors (cc-arm.c registers them)
// 0x4336B0
CWPLUGIN_ENTRY(CWPlugin_GetDropInFlags)(const DropInFlags** flags, SInt32* flagsSize) {
    static const DropInFlags sFlags = {
        kCurrentDropInFlagsVersion,
        CWDROPINCOMPILERTYPE,
        DROPINCOMPILERLINKERAPIVERSION_8,
        0xB0C006C0,
        Lang_C_CPP,
        15
    };

    *flags = &sFlags;
    *flagsSize = sizeof(sFlags);
    return cwNoErr;
}

// 0x4336D0
CWPLUGIN_ENTRY(CWPlugin_GetTargetList)(const CWTargetList** targetList) {
    static SInt32 sCPU[1] = {'arm '};
    static SInt32 sOS[1] = {'****'};
    static CWTargetList sTargetList = {kCurrentCWTargetListVersion, 1, sCPU, 1, sOS};

    *targetList = &sTargetList;
    return cwNoErr;
}

// 0x4336E0
CWPLUGIN_ENTRY(CWPlugin_GetDropInName)(const char** dropinName) {
    static const char* sDropInName = "MW C/C++ ARM";
    *dropinName = sDropInName;
    return cwNoErr;
}

// 0x433700
CWPLUGIN_ENTRY(CWPlugin_GetDisplayName)(const char** displayName) {
    static const char* sDisplayName = "Metrowerks C/C++";
    *displayName = sDisplayName;
    return cwNoErr;
}

// 0x433720
CWPLUGIN_ENTRY(CWPlugin_GetDefaultMappingList)(const CWExtMapList** defaultMappingList) {
    // clang-format off
    static CWExtensionMapping sExtension[13] = {
        {'TEXT', ".c", 0},
        {'TEXT', ".c++", 0},
        {'TEXT', ".cc", 0},
        {'TEXT', ".cp", 0},
        {'TEXT', ".cpp", 0},
        {'TEXT', ".cxx", 0},
        {'TEXT', ".h", kIgnored},
        {'TEXT', ".h++", kIgnored},
        {'TEXT', ".hxx", kIgnored},
        {'TEXT', ".hpp", kIgnored},
        {'TEXT', ".pch", kPrecompile},
        {'TEXT', ".pch++", kPrecompile},
        {'IROb', ".irobj", 0}
    };
    // clang-format on
    static CWExtMapList sExtensionMapList = {kCurrentCWExtMapListVersion, 13, sExtension};

    *defaultMappingList = &sExtensionMapList;
    return cwNoErr;
}

// 0x433730
CWPLUGIN_ENTRY(CWPlugin_GetPanelList)(const CWPanelList** panelList) {
    // clang-format off
    static const char* sPanelNames[6] = {"ARM Codegen", "Nintendo CodeGen", "ARM Global Optimizer",
                                         "C/C++ Compiler", "C/C++ Warnings", "C/C++ Preprocessor"};
    // clang-format on
    static CWPanelList sPanelList = {kCurrentCWPanelListVersion, 6, sPanelNames};

    *panelList = &sPanelList;
    return cwNoErr;
}
