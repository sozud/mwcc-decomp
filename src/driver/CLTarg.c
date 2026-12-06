#include "driver/CLTarg.h"
#include "driver/CLAccessPaths.h"
#include "driver/CLDependencies.h"
#include "driver/CLFiles.h"
#include "driver/CLOverlays.h"
#include "driver/CLSegs.h"
#include "driver/cmdline.h"
#include "driver/DropInCompilerLinker.h"
#include "driver/MemUtils.h"
#include "driver/MsDos.h"
#include "driver/oslib.h"
#include <string.h>

#if MWCC_ARM
static void Target_InitPathCache(Target* targ);
static void Target_TermPathCache(Target* targ);
#endif

Target* Target_New(const char* name, OSType cpu, OSType os, OSType lang) {
    Target* targ;

    targ = xcalloc("target", sizeof(Target));

    strncpy(targ->targetName, name, sizeof(targ->targetName));
#if MWCCPSP
    targ->targetinfo = xcalloc("target info", sizeof(TARGET_INFO));
#else
    targ->targetinfo = xcalloc("target info", sizeof(CWTargetInfo));
#endif
    targ->cpu = cpu;
    targ->os = os;
    targ->lang = lang;

    OS_GetCWD(&targ->outputDirectory);
#if MWCC_ARM
    targ->outputDirectory2 = targ->outputDirectory;
    Target_InitPathCache(targ);
#endif

#if MWCCPSP
    // 0x41E7D0: no assertions in 3.0.1
    Segments_Initialize(&targ->linkage.segs);
    Overlays_Initialize(&targ->linkage.overlays);
    Files_Initialize(&targ->files);
    Files_Initialize(&targ->pchs);
    VFiles_Initialize(&targ->virtualFiles);
    Paths_Initialize(&targ->sysPaths);
    Paths_Initialize(&targ->userPaths);
    Incls_Initialize(&targ->incls, targ);
#else
    OS_ASSERT(25, Segments_Initialize(&targ->linkage.segs));
    OS_ASSERT(28, Overlays_Initialize(&targ->linkage.overlays));
    OS_ASSERT(
        36,
        Files_Initialize(&targ->files) && Files_Initialize(&targ->pchs) &&
            VFiles_Initialize(&targ->virtualFiles) && Paths_Initialize(&targ->sysPaths) &&
            Paths_Initialize(&targ->userPaths) && Incls_Initialize(&targ->incls, targ)
    );
#endif

    return targ;
}

#if MWCC_ARM
void Target_Free(Target* targ) {
    Segments_Terminate(&targ->linkage.segs);
    Overlays_Terminate(&targ->linkage.overlays);
    Target_TermPathCache(targ);
    Paths_Terminate(&targ->sysPaths);
    Paths_Terminate(&targ->userPaths);
    Files_Terminate(&targ->files);
    Files_Terminate(&targ->pchs);
    VFiles_Terminate(&targ->virtualFiles);
    Incls_Terminate(&targ->incls);
    xfree(targ->targetinfo);
    xfree(targ);
}

static void Target_InitPathCache(Target* targ) {
    memset(targ->pathCache, 0, sizeof(targ->pathCache));
}

static void Target_TermPathCache(Target* targ) {
    TargetPathCacheEntry* entry;
    TargetPathCacheEntry* next;
    int i;

    for (i = 0; i < 997; i++) {
        for (entry = targ->pathCache[i]; entry; entry = next) {
            next = entry->next;
            if (entry->name) {
                xfree(entry->name);
            }
            xfree(entry);
        }
    }
}
#else
void Target_Free(Target* targ) {
    Segments_Terminate(&targ->linkage.segs);
    Overlays_Terminate(&targ->linkage.overlays);
    Paths_Terminate(&targ->sysPaths);
    Paths_Terminate(&targ->userPaths);
    Files_Terminate(&targ->files);
    Files_Terminate(&targ->pchs);
    VFiles_Terminate(&targ->virtualFiles);
    Incls_Terminate(&targ->incls);
    xfree(targ);
}
#endif

void Targets_Term(Target* list) {
    Target* scan;
    Target* next;

    for (scan = list; scan; scan = next) {
        next = scan->next;
        Target_Free(scan);
    }
}

void Target_Add(Target** list, Target* targ) {
    Target** scan;

    for (scan = list; *scan; scan = &(*scan)->next) {}

    *scan = targ;
}
