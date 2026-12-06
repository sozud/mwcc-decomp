// mwccarm b137 0x46AD90..0x46B090: the target's panels ("ARM CodeGen", "Nintendo CodeGen") into
// copts, and the optimizer options MWC_main sets after them. They follow the compiler's entry
// (0x46AB60) in b137 and carry no assert, so the file name is ours.
#include "compiler/mwcc_core.h"
#include "driver/CWPlugins.h"
#include "driver/CWPluginsPrivate.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"

#define OPTIONS(params) ((CompilerLinkerOptions*)(params)->options)

typedef struct PNintendoCodeGen {
    SInt16 version;
    UInt8 flags[7]; // copts.nintendo029
    UInt8 renamestatics; // copts.rename_statics
    UInt8 reserved[6];
} PNintendoCodeGen; // 0x10

typedef struct PARMCodeGen {
    SInt16 version;
    UInt8 processor;
    UInt8 fpu;
    UInt8 bigendian;
    UInt8 pic;
    UInt8 pid;
    UInt8 ashla;
    UInt8 thumb;
    UInt8 interworking;
    UInt8 readonlystrings;
    UInt8 deadstripping;
    SInt32 sdatathreshold; // +0xC
    UInt8 unk10[4];
    UInt8 profile; // +0x14
    UInt8 reserved[11];
} PARMCodeGen; // 0x20

extern UInt32 b137_data_005DF74E[]; // a processor's feature bits, by its index
extern void IRO_UpdateOptimizerOptions(CompilerLinkerParamBlk* params);

#pragma auto_inline off

// 0x4F1A50: back end defaults (b137 places it near IrOptimizer.c; its file is not known)
void b137_func_004F1A50(CompilerLinkerOptions* options) {
    options->debuglisting = 0;
    options->unk003 = 1;
    options->unk004 = (SInt16)0xB010;
    options->unk00A = 150;
}

// 0x46AD90
static void GetNintendoCodeGenPrefs(CompilerLinkerParamBlk* params) {
    PNintendoCodeGen prefs = {0};
    void* ptr;
    CWMemHandle handle;

    if (!CWGetNamedPreferences(params->context, "Nintendo CodeGen", &handle)) {
        if (!CWLockMemHandle(params->context, handle, 0, &ptr)) {
            prefs = *(PNintendoCodeGen*)ptr;
            CWUnlockMemHandle(params->context, handle);
        }
        CWFreeMemHandle(params->context, handle);
    }
    OPTIONS(params)->nintendo029[0] = prefs.flags[0];
    OPTIONS(params)->nintendo029[1] = prefs.flags[1];
    OPTIONS(params)->nintendo029[2] = prefs.flags[2];
    OPTIONS(params)->nintendo029[3] = prefs.flags[3];
    OPTIONS(params)->nintendo029[4] = prefs.flags[4];
    OPTIONS(params)->nintendo029[5] = prefs.flags[5];
    OPTIONS(params)->nintendo029[6] = prefs.flags[6];
    OPTIONS(params)->rename_statics = prefs.renamestatics;
}

// 0x46AE80
void b137_func_0046AE80(CompilerLinkerParamBlk* params) {
    PARMCodeGen prefs = {0};
    void* ptr;
    CWMemHandle handle;

    if (!CWGetNamedPreferences(params->context, "ARM CodeGen", &handle)) {
        if (!CWLockMemHandle(params->context, handle, 0, &ptr)) {
            prefs = *(PARMCodeGen*)ptr;
            CWUnlockMemHandle(params->context, handle);
        }
        CWFreeMemHandle(params->context, handle);
    }
    OPTIONS(params)->processor = prefs.processor;
    OPTIONS(params)->processorfeatures = b137_data_005DF74E[prefs.processor];
    OPTIONS(params)->fpu = prefs.fpu;
    OPTIONS(params)->littleendian = !prefs.bigendian;
    OPTIONS(params)->PIC = prefs.pic;
    OPTIONS(params)->PID = prefs.pid;
    OPTIONS(params)->ASHLA = prefs.ashla;
    OPTIONS(params)->thumb = prefs.thumb;
    OPTIONS(params)->pace_native_object = 0;
    OPTIONS(params)->profile = prefs.profile;
    OPTIONS(params)->stack_alloc_vla = 1;
    OPTIONS(params)->interworking = prefs.thumb ? 1 : prefs.interworking;
    OPTIONS(params)->readonly_strings = prefs.readonlystrings;
    OPTIONS(params)->dead_stripping = prefs.deadstripping;
    OPTIONS(params)->sdata_threshold = prefs.sdatathreshold;
    OPTIONS(params)->fpu = 3;
    GetNintendoCodeGenPrefs(params);
    OPTIONS(params)->globaloptimizer = 1;
    OPTIONS(params)->opt_repositioncode = 0;
    OPTIONS(params)->unrolling = 0;
    OPTIONS(params)->opt_serializeassignments = 1;
    b137_func_004F1A50(OPTIONS(params));
}

// 0x46B050
void b137_func_0046B050(CompilerLinkerParamBlk* params) {
    OPTIONS(params)->opt_repositioncode = 0;
    OPTIONS(params)->unrolling = 0;
    OPTIONS(params)->opt_serializeassignments = 1;
}

// 0x46B080
void b137_func_0046B080(CompilerLinkerParamBlk* params) {
    IRO_UpdateOptimizerOptions(params);
}

#pragma auto_inline reset
