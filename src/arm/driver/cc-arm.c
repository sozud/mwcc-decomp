// mwccarm 3.0 build 137: the static compiler and linker plugins (0x41A8B0..0x41AA40, data at
// 0x5BCC00..0x5BD060), src/psp/driver/cc-psp.c for the DS. The compiler plugin's own descriptor
// callbacks sit next to its entry point (0x4336B0..0x433740): they are in CCompilerARM.c. Unlike 3.0.1, b137 registers its resources without
// tables: the strings are the exe's string table resources (COS_GetString reads them).
#include "driver/CCompiler.h"
#include "driver/ClientGlue.h"
#include "driver/CWPlugins.h"
#include "driver/DropInCompilerLinker.h"

extern CWPLUGIN_ENTRY(MWC_main)(CWPluginContext context);

// the compiler plugin's descriptors (0x4336B0..0x433740, CCompilerARM.c)
extern CWPLUGIN_ENTRY(CWPlugin_GetDropInFlags)(const DropInFlags** flags, SInt32* flagsSize);
extern CWPLUGIN_ENTRY(CWPlugin_GetTargetList)(const CWTargetList** targetList);
extern CWPLUGIN_ENTRY(CWPlugin_GetDropInName)(const char** dropinName);
extern CWPLUGIN_ENTRY(CWPlugin_GetDisplayName)(const char** displayName);
extern CWPLUGIN_ENTRY(CWPlugin_GetDefaultMappingList)(const CWExtMapList** defaultMappingList);
extern CWPLUGIN_ENTRY(CWPlugin_GetPanelList)(const CWPanelList** panelList);

// 0x41A8B0 (the linker shares it)
static CWPLUGIN_ENTRY(CWPlugin_GetVersionInfo)(const VersionInfo** versionInfo) {
    static const VersionInfo vi = {1, 0, 0, 2};

    *versionInfo = &vi;
    return cwNoErr;
}

// 0x41A8C0
static CWPLUGIN_ENTRY(CWPlugin_GetFileTypeMappings)(const OSFileTypeMappingList** mappings) {
    // clang-format off
    static const OSFileTypeMapping ftmes[4] = {
        {'MMCH', "\xBE\xEF\xFA\xCE", 4, 0, NULL},
        {'MMCH', "\xCE\xFA\xEF\xBE", 4, 0, NULL},
        {'IROb', "\xBA\xCE\xEC\xAB", 4, 0, NULL},
        {'IROb', "\xAB\xEC\xCE\xBA", 4, 0, NULL}
    };
    // clang-format on
    static const OSFileTypeMappingList ftml = {4, ftmes};

    *mappings = &ftml;
    return cwNoErr;
}

// clang-format off
static BasePluginCallbacks plugin_cb = {
    MWC_main,
    CWPlugin_GetDropInFlags,
    CWPlugin_GetDisplayName,
    CWPlugin_GetDropInName,
    CWPlugin_GetPanelList,
    NULL,
    NULL,
    CWPlugin_GetVersionInfo,
    CWPlugin_GetFileTypeMappings
};
// clang-format on

// 0x41A8D0
static CWPLUGIN_ENTRY(CmdLine_GetObjectFlags)(const CWObjectFlags** objectFlags) {
    // clang-format off
    static const CWObjectFlags myFlags = {2,      0x80000000, "o",    ".b",   "i",    "s",    "d",    "mch",
                                          'CWIE', 'ELF ',     'CWIE', 'BRWS', 'CWIE', 'TEXT', 'CWIE', 'TEXT',
                                          'CWIE', 'TEXT'};
    // clang-format on

    *objectFlags = &myFlags;
    return cwNoErr;
}

// clang-format off
static CompilerLinkerPluginCallbacks plugin_cl_cb = {
    CWPlugin_GetTargetList,
    CWPlugin_GetDefaultMappingList,
    NULL,
    NULL,
    CmdLine_GetObjectFlags,
    NULL
};
// clang-format on

// 0x41A8E0
static CWPLUGIN_ENTRY(Linker_GetDropInFlags)(const DropInFlags** flags, SInt32* flagsSize) {
    static const DropInFlags lsFlags = {
        kCurrentDropInFlagsVersion,
        CWDROPINLINKERTYPE,
        DROPINCOMPILERLINKERAPIVERSION_8,
        1,
        '****',
        15
    };

    *flags = &lsFlags;
    *flagsSize = sizeof(lsFlags);
    return cwNoErr;
}

// 0x41A900
static CWPLUGIN_ENTRY(Linker_GetDropInName)(const char** dropinName) {
    const char* name = "mwldarm";

    *dropinName = name;
    return cwNoErr;
}

// 0x41A910
static CWPLUGIN_ENTRY(Linker_GetDisplayName)(const char** displayName) {
    const char* name = "Linker Tool Stub";

    *displayName = name;
    return cwNoErr;
}

// 0x41A920
static CWPLUGIN_ENTRY(Linker_GetPanelList)(const CWPanelList** panelList) {
    // clang-format off
    static const char* lsPanelNames[6] = {"C/C++ Compiler", "ELF Disassembler Panel", "MW ARM Linker Panel",
                                          "ARM CodeGen", "MW ARM Project Panel", "Nintendo CodeGen"};
    // clang-format on
    static CWPanelList lsPanelList = {kCurrentCWPanelListVersion, 6, lsPanelNames};

    *panelList = &lsPanelList;
    return cwNoErr;
}

// 0x41A930
static CWPLUGIN_ENTRY(Linker_GetTargetList)(const CWTargetList** targetList) {
    static SInt32 lsCPU[1] = {'arm '};
    static SInt32 lsOS[1] = {'****'};
    static CWTargetList lsTargetList = {kCurrentCWTargetListVersion, 1, lsCPU, 1, lsOS};

    *targetList = &lsTargetList;
    return cwNoErr;
}

// 0x41A940
static CWPLUGIN_ENTRY(Linker_GetDefaultMappingList)(const CWExtMapList** defaultMappingList) {
    // clang-format off
    static CWExtensionMapping lsExtension[4] = {
        {0, ".doc", kLaunchable | kIgnored},
        {'TEXT', ".cmd", 0},
        {'TEXT', ".txt", 0},
        {'TEXT', ".lcf", 0}
    };
    // clang-format on
    static CWExtMapList lsExtensionMapList = {kCurrentCWExtMapListVersion, 4, lsExtension};

    *defaultMappingList = &lsExtensionMapList;
    return cwNoErr;
}

// clang-format off
static BasePluginCallbacks lk_cb = {
    NULL,
    Linker_GetDropInFlags,
    Linker_GetDisplayName,
    Linker_GetDropInName,
    Linker_GetPanelList,
    NULL,
    NULL,
    CWPlugin_GetVersionInfo,
    NULL
};
// clang-format on

// clang-format off
static CompilerLinkerPluginCallbacks lk_cl_cb = {
    Linker_GetTargetList,
    Linker_GetDefaultMappingList,
    NULL,
    NULL,
    NULL,
    NULL
};
// clang-format on

// 0x41A950
int RegisterStaticCompilerPlugin(void) {
    return RegisterStaticCompilerLinkerPlugin(&plugin_cb, &plugin_cl_cb) &&
        RegisterStaticCompilerLinkerPlugin(&lk_cb, &lk_cl_cb);
}

// 0x41A990
int RegisterCompilerResources(void) {
    return RegisterResource("Compiler Errors", 10000, NULL) &&
        RegisterResource("ARM Compiler Errors", 11000, NULL) &&
        RegisterResource("Compiler Strings", 10100, NULL);
}
