#include "compiler/mwcc_core.h"
#include "compiler/CBrowse.h"
#include "compiler/CDecl.h"
#include "compiler/CError.h"
#include "compiler/CMangler.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CTemplateTools.h"
#include "compiler/objects.h"
#if MWCC_ARM
#include "arm/CPreprocessor.h"
#endif
#include "compiler/templates.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include "compiler/Unmangle.h"
#include "driver/COSToolsCLT.h"
#include "driver/CWPlugins.h"
#include "driver/CWSecretPluginCallbacks.h"
#include <string.h>

Boolean gForceSourceLoc;
Boolean gUseNameTable;
static GList gBrowseData;
static GList gClassData;
static GList gMemberFuncList;
static int gNextMemberFuncID;

enum ELanguage {
    langUnknown,
    langC,
    langCPlus,
    langPascal,
    langObjectPascal,
    langJava,
    langAssembler,
    langFortran,
    langRez
};

enum EBrowserItem {
    browseFunction,
    browseGlobal,
    browseClass,
    browseMacro,
    browseEnum,
    browseTypedef,
    browseConstant,
    browseTemplate,
    browsePackage,
    browseCompSymbolStart = 0x70,
    browseEnd = 0xFF
};

enum {
    kAbstract = 1,
    kStatic = 2,
    kFinal = 4,
    kMember = 8,

    kInterface = 0x80,
    kPublic = 0x100,

    kInline = 0x80,
    kPascal = 0x100,
    kAsm = 0x200,
    kVirtual = 0x400,
    kCtor = 0x800,
    kDtor = 0x1000,
    kNative = 0x2000,
    kSynch = 0x4000,
    kIntrinsic = 0x8000,
    kConst = 0x10000,

    kTransient = 0x80,
    kVolatile = 0x100
};

enum EAccess {
    accessNone = 0,
    accessPrivate = 1,
    accessProtected = 2,
    accessPublic = 4
};

enum EMember {
    memberFunction,
    memberData,
    memberEnd = 0xFF
};

enum ETemplateType {
    templateClass,
    templateFunction
};

static enum EAccess gFromAccessType[] = {accessPublic, accessPrivate, accessProtected, accessNone};

typedef struct BrowseHeader {
    SInt32 browse_header;
    SInt32 browse_version;
    SInt16 browse_language;
    SInt16 uses_name_table;
    SInt32 earliest_compatible_version;
    SInt32 reserved[15];
} BrowseHeader;

static void RecordUndefinedMemberFunctions(void);

void CBrowse_Setup(CompilerLinkerParamBlk* params) {
    BrowseHeader hdr;

#if MWCCPSP
    CError_ASSERT(122, params != NULL);
#else
    CError_ASSERT(123, params != NULL);
#endif

    params->object.browsedata = NULL;

#if MWCCPSP
    if (InitGList(&gBrowseData, 0x10000)) {
        CError_NoMem();
    }
    if (InitGList(&gMemberFuncList, 1024)) {
        CError_NoMem();
    }
#else
    InitGList(&gBrowseData, 0x10000);
    InitGList(&gMemberFuncList, 1024);
#endif

    gNextMemberFuncID = 1;
    gForceSourceLoc = FALSE;
    gUseNameTable = FALSE;

    memclrw(&hdr, sizeof(hdr));
    hdr.browse_header = 0xBEABBAEB;
    hdr.browse_version = 2;
    hdr.earliest_compatible_version = 2;
#if MWCCPSP
    hdr.browse_language = copts.cplusplus ? (UInt8)langCPlus : (UInt8)langC;
#else
    hdr.browse_language = copts.cplusplus ? langCPlus : langC;
#endif
    hdr.uses_name_table = gUseNameTable;

    AppendGListData(&gBrowseData, &hdr, sizeof(hdr));
}

#if MWCCPSP
// shrinks the list and stores its handle as params->object.browsedata
extern void func_004234E0(CompilerLinkerParamBlk* params, GList* gl);

// (3.0.1 0x4234E0, CCompilerPSP.c)

void CBrowse_Finish(CompilerLinkerParamBlk* params) {
    CError_ASSERT(155, params != NULL);

    if (gBrowseData.size >= sizeof(BrowseHeader)) {
        RecordUndefinedMemberFunctions();
        AppendGListByte(&gBrowseData, -1);
        func_004234E0(params, &gBrowseData);
    }
}
#else
void CBrowse_Finish(CompilerLinkerParamBlk* params) {
    CWMemHandle hnd;

#if OLD_IS(OLD_233)
    CError_ASSERT(149, params != NULL);
#else
    CError_ASSERT(151, params != NULL);
#endif

    if (gBrowseData.size >= sizeof(BrowseHeader)) {
        RecordUndefinedMemberFunctions();
        AppendGListByte(&gBrowseData, -1);

        COS_ResizeHandle(gBrowseData.data, gBrowseData.size);

        if (CWSecretAttachHandle(params->context, gBrowseData.data, &hnd) == cwNoErr) {
            params->object.browsedata = hnd;
            gBrowseData.data = NULL;
        }
    }
}
#endif

void CBrowse_Cleanup(CompilerLinkerParamBlk* params) {
    FreeGList(&gBrowseData);
    FreeGList(&gClassData);
    FreeGList(&gMemberFuncList);
}

static void AppendGList(GList* dst, GList* src) {
    SInt32 offset = dst->size;

    AppendGListNoData(dst, src->size);
    memcpy(*dst->data + offset, *src->data, src->size);
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-1)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 22 // b137 asserts
#endif
static void RecordName(GList* gl, const char* str, SInt32 id) {
    HashNameNode* name;

#if MWCCPSP
    CError_ASSERT(189, gl && str && *str);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(188, gl && str && *str);
#else
    CError_ASSERT(190, gl && str && *str);
#endif
#endif

    if (id < 0 && gUseNameTable) {
        for (name = name_hash_nodes[CHash(str)]; name; name = name->next) {
            if (!strcmp(str, name->name)) {
                id = name->id;
                break;
            }
        }
    }

    if (id >= 0 && gUseNameTable) {
        AppendGListWord(gl, -1);
        AppendGListLong(gl, id);
    } else {
        int len = strlen(str);
        AppendGListWord(gl, len);
        if (len) {
            AppendGListData(gl, str, len + 1);
        }
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCCPS2 // b210/b198: the names from CError_GetTypeName, the GList checked
void CBrowse_BeginClass(DeclInfo* di, GList* gl) {
    ClassList* base;
    SInt32 i;
    TypeClass* tclass;
    char* baseName;

    CError_ASSERT(226, di && di->thetype && gl);

    *gl = gClassData;

    if (!di->file ||
        !di->file->fileID ||
        !CPREP_RECORDSBROWSEINFO(di->file) ||
        !di->file2 ||
        !di->file2->fileID ||
        di->sourceoffset <= 0) {
        memclrw(&gClassData, sizeof(gClassData));
        return;
    }

    if (IsTempName(TYPE_CLASS(di->thetype)->classname)) {
        memclrw(&gClassData, sizeof(gClassData));
        return;
    }

    if (InitGList(&gClassData, 0x4000)) {
        CError_NoMem();
    }

    AppendGListByte(&gClassData, browseClass);
    AppendGListWord(&gClassData, di->file->fileID);
    AppendGListWord(&gClassData, di->file2->fileID);
    AppendGListLong(&gClassData, di->sourceoffset - 1);
    CError_ASSERT(269, gClassData.size == 9);
    AppendGListLong(&gClassData, di->sourceoffset - 1);
    AppendGListLong(&gClassData, 0);
    RecordName(
        &gClassData,
        TYPE_CLASS(di->thetype)->classname->name,
        TYPE_CLASS(di->thetype)->classname->id
    );

    baseName = CError_GetTypeName(di->thetype, 0, 0);

    if (strcmp(TYPE_CLASS(di->thetype)->classname->name, baseName)) {
        RecordName(&gClassData, baseName, -1);
    } else {
        AppendGListWord(&gClassData, 0);
    }

    AppendGListLong(&gClassData, 0);

    i = 0;
    {
        ClassList* countBase;
        for (countBase = TYPE_CLASS(di->thetype)->bases; countBase; countBase = countBase->next) {
            i++;
        }
    }

    AppendGListByte(&gClassData, i);

    for (base = TYPE_CLASS(di->thetype)->bases; base; base = base->next) {
        AppendGListByte(&gClassData, gFromAccessType[base->access]);
        AppendGListByte(&gClassData, base->is_virtual);

        tclass = base->base;
        if (tclass->flags & CLASS_IS_TEMPL_INST) {
            TemplClassInst* inst = CTemplTool_GetTemplClassInst(tclass);
            if (!inst->is_specialized) {
#if MWCCPS2_TEMPL_HEADERS
                tclass = TYPE_CLASS(CTemplTool_TemplClassFromHeader(inst->parent)); // the header
#else
                tclass = TYPE_CLASS(inst->templ);
#endif
            }
        }

        baseName = CError_GetTypeName(TYPE(tclass), 0, 0);
        while (*baseName && *baseName >= '0' && *baseName <= '9') {
            baseName++;
        }

        i = base->base->classname->id;
        while (*baseName && *baseName >= '0' && *baseName <= '9') {
            baseName++;
            i = -1;
        }

        RecordName(&gClassData, baseName, i);
    }
}
#else
void CBrowse_BeginClass(DeclInfo* di, GList* gl) {
    ClassList* base;
    SInt32 i;
    TypeClass* tclass;
    char* baseName;
    char* buf;

#if OLD_IS(OLD_233)
    CError_ASSERT(225, di && di->thetype && gl);
#else
    CError_ASSERT(227, di && di->thetype && gl);
#endif

    *gl = gClassData;

    if (!di->file ||
        !di->file->fileID ||
        !CPREP_RECORDSBROWSEINFO(di->file) ||
        !di->file2 ||
        !di->file2->fileID ||
        di->sourceoffset <= 0) {
        memclrw(&gClassData, sizeof(gClassData));
        return;
    }

    if (IsTempName(TYPE_CLASS(di->thetype)->classname)) {
        memclrw(&gClassData, sizeof(gClassData));
        return;
    }

    InitGList(&gClassData, 0x4000);
    AppendGListByte(&gClassData, browseClass);
    AppendGListWord(&gClassData, di->file->fileID);
    AppendGListWord(&gClassData, di->file2->fileID);
    AppendGListLong(&gClassData, di->sourceoffset - 1);
#if OLD_IS(OLD_233)
    CError_ASSERT(268, gClassData.size == 9);
#else
    CError_ASSERT(270, gClassData.size == 9);
#endif
    AppendGListLong(&gClassData, di->sourceoffset - 1);
    AppendGListLong(&gClassData, 0);
    RecordName(
        &gClassData,
        TYPE_CLASS(di->thetype)->classname->name,
        TYPE_CLASS(di->thetype)->classname->id
    );

#if MWCCPSP
    CMangler_MangleType(di->thetype, 0, FALSE);
#else
    CMangler_MangleType(di->thetype, 0);
#endif
    AppendGListByte(&name_mangle_list, 0);

    buf = lalloc(name_mangle_list.size + 1);
    strcpy(buf, *name_mangle_list.data);

    while (*buf && *buf >= '0' && *buf <= '9') {
        buf++;
    }

    if (strcmp(TYPE_CLASS(di->thetype)->classname->name, buf)) {
        RecordName(&gClassData, buf, -1);
    } else {
        AppendGListWord(&gClassData, 0);
    }

    AppendGListLong(&gClassData, 0);

    i = 0;
    for (base = TYPE_CLASS(di->thetype)->bases; base; base = base->next) {
        i++;
    }

    AppendGListByte(&gClassData, i);

    for (base = TYPE_CLASS(di->thetype)->bases; base; base = base->next) {
        AppendGListByte(&gClassData, gFromAccessType[base->access]);
        AppendGListByte(&gClassData, base->is_virtual);

        tclass = base->base;
        if ((tclass->flags & CLASS_IS_TEMPL_INST) && !TEMPL_CLASS_INST(tclass)->is_specialized) {
            tclass = TYPE_CLASS(TEMPL_CLASS_INST(tclass)->templ);
        }

#if MWCCPSP
        CMangler_MangleType(TYPE(tclass), 0, FALSE);
#else
        CMangler_MangleType(TYPE(tclass), 0);
#endif
        AppendGListByte(&name_mangle_list, 0);

        baseName = lalloc(name_mangle_list.size + 1);
        strcpy(baseName, *name_mangle_list.data);

        while (*baseName && *baseName >= '0' && *baseName <= '9') {
            baseName++;
        }

        i = base->base->classname->id;
        while (*baseName && *baseName >= '0' && *baseName <= '9') {
            baseName++;
            i = -1;
        }

        RecordName(&gClassData, baseName, i);
    }
}
#endif

void CBrowse_AddClassMemberVar(ObjMemberVar* ivar, SInt32 startOffset, SInt32 endOffset) {
    short len;

#if MWCCPSP
    CError_ASSERT(372, ivar);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(358, ivar);
#else
    CError_ASSERT(360, ivar);
#endif
#endif

    if (gClassData.data && startOffset > 0 && endOffset >= startOffset) {
        if (tk == ';') {
            endOffset++;
        }

        AppendGListByte(&gClassData, memberData);
        AppendGListByte(&gClassData, gFromAccessType[ivar->access]);
        AppendGListLong(&gClassData, 0);
        AppendGListLong(&gClassData, startOffset - 1);
        AppendGListLong(&gClassData, endOffset - 1);

        len = strlen(ivar->name->name);
        AppendGListWord(&gClassData, len);
        AppendGListData(&gClassData, ivar->name->name, len + 1);
    }
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 18 // b137 asserts
#endif
void CBrowse_AddClassMemberFunction(Object* object, SInt32 startOffset, SInt32 endOffset) {
    SInt32 flags;
    SInt32 id;
    TypeMemberFunc* tfunc;

#if MWCCPSP
    CError_ASSERT(392, object);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(378, object);
#else
    CError_ASSERT(380, object);
#endif
#endif

// mwccps2 (b198, b210): temporaries are recorded too
#if PSP_BEFORE(PSP_SHARED_FIRST) || MWCC_OLD
    if (IsTempName(object->name)) {
        return;
    }
#endif

    if (gClassData.data && startOffset > 0 && endOffset >= startOffset) {
        flags = 0;
#if MWCCPSP
        CError_ASSERT(403, object->type && IS_TYPE_FUNC(object->type));
#else
#if OLD_IS(OLD_233)
        CError_ASSERT(389, object->type && IS_TYPE_FUNC(object->type));
#else
        CError_ASSERT(391, object->type && IS_TYPE_FUNC(object->type));
#endif
#endif
        tfunc = TYPE_METHOD(object->type);

        if (!(tfunc->flags & FUNC_AUTO_GENERATED)) {
            if (object->datatype == DVFUNC) {
                flags |= kVirtual;
            }
            if (tfunc->flags & FUNC_PURE) {
                flags |= kAbstract;
            }
            if (tfunc->is_static) {
                flags |= kStatic;
            }
            if (tfunc->flags & FUNC_IS_CTOR) {
                flags |= kCtor;
            }
            if (tfunc->flags & FUNC_IS_DTOR) {
                flags |= kDtor;
            }

            AppendGListByte(&gClassData, memberFunction);
            AppendGListByte(&gClassData, gFromAccessType[object->access]);
            AppendGListLong(&gClassData, flags);

            id = tfunc->funcid;
            if (id <= 0) {
                if (!(tfunc->flags & FUNC_DEFINED) || id == -1) {
                    AppendGListLong(&gMemberFuncList, (SInt32)object);
                }
                id = gNextMemberFuncID++;
                tfunc->funcid = id;
            }

            AppendGListLong(&gClassData, id);
            AppendGListLong(&gClassData, startOffset - 1);
            AppendGListLong(&gClassData, endOffset);
        }
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

void CBrowse_AddClassMemberData(Object* object, SInt32 startOffset, SInt32 endOffset) {
    short len;

#if MWCCPSP
    CError_ASSERT(447, object);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(433, object);
#else
    CError_ASSERT(435, object);
#endif
#endif

    if (gClassData.data &&
        startOffset > 0 &&
        endOffset >= startOffset &&
#if MWCC_PS2_SHARED
        CParser_IsDataObject(object)) {
#else
        object->datatype == DDATA) {
#endif
        if (tk == ';') {
            endOffset++;
        }

        AppendGListByte(&gClassData, memberData);
        AppendGListByte(&gClassData, gFromAccessType[object->access]);
        AppendGListLong(&gClassData, kStatic);
        AppendGListLong(&gClassData, startOffset - 1);
        AppendGListLong(&gClassData, endOffset - 1);

        len = strlen(object->name->name);
        AppendGListWord(&gClassData, len);
        AppendGListData(&gClassData, object->name->name, len + 1);
    }
}

void CBrowse_EndClass(SInt32 offset, GList* gl) {
#if MWCCPSP
    CError_ASSERT(465, gl);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(451, gl);
#else
    CError_ASSERT(453, gl);
#endif
#endif

    if (gClassData.data) {
        if (gClassData.size > 0) {
            if (tk == ';') {
                offset++;
            }
            memcpy(*gClassData.data + 9, &offset, 4);
            AppendGList(&gBrowseData, &gClassData);
            AppendGListByte(&gBrowseData, (SInt8)memberEnd);
        }
        FreeGList(&gClassData);
    }

    gClassData = *gl;
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 18 // b137 asserts
#endif
void CBrowse_BeginStruct(DeclInfo* di, TypeStruct* tstruct, GList* gl) {
    HashNameNode* name;

#if MWCCPSP
    CError_ASSERT(492, di && gl);
#else
    CError_ASSERT(480, di && gl);
#endif

    *gl = gClassData;

    if (!di->file ||
        !di->file->fileID ||
        !CPREP_RECORDSBROWSEINFO(di->file) ||
        !di->file2 ||
        !di->file2->fileID ||
        di->sourceoffset <= 0) {
        memclrw(&gClassData, sizeof(gClassData));
        return;
    }

    name = tstruct->name;
    if (!name || IsTempName(name)) {
        memclrw(&gClassData, sizeof(gClassData));
        return;
    }

#if MWCC_PS2_SHARED && !MWCC_OLD
    if (InitGList(
            &gClassData, 0x4000
        )) { // mwccps2 (b198, b210): checked (the PS2 b198 decompilation's)
        CError_NoMem();
    }
#else
    InitGList(&gClassData, 0x4000);
#endif
    AppendGListByte(&gClassData, browseClass);
    AppendGListWord(&gClassData, di->file->fileID);
    AppendGListWord(&gClassData, di->file2->fileID);
    AppendGListLong(&gClassData, di->sourceoffset - 1);
#if MWCCPSP
    CError_ASSERT(533, gClassData.size == 9);
#else
    CError_ASSERT(521, gClassData.size == 9);
#endif
    AppendGListLong(&gClassData, di->sourceoffset - 1);
    AppendGListLong(&gClassData, 0);
    RecordName(&gClassData, name->name, name->id);
    AppendGListWord(&gClassData, 0);
    AppendGListLong(&gClassData, 0);
    AppendGListByte(&gClassData, 0);
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

void CBrowse_AddStructMember(StructMember* member, SInt32 startOffset, SInt32 endOffset) {
    short len;

    if (tk == ';') {
        endOffset++;
    }

    if (gClassData.data && member && startOffset > 0 && endOffset >= startOffset) {
        AppendGListByte(&gClassData, memberData);
        AppendGListByte(&gClassData, accessPublic);
        AppendGListLong(&gClassData, 0);
        AppendGListLong(&gClassData, startOffset - 1);
        AppendGListLong(&gClassData, endOffset - 1);

        len = strlen(member->name->name);
        AppendGListWord(&gClassData, len);
        AppendGListData(&gClassData, member->name->name, len + 1);
    }
}

#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 14 // b137 asserts
#endif
void CBrowse_EndStruct(SInt32 offset, GList* gl) {
#if MWCCPSP
    CError_ASSERT(570, gl);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(556, gl);
#else
    CError_ASSERT(558, gl);
#endif
#endif

    if (gClassData.data) {
        if (offset > 0 && gClassData.size > 0) {
            memcpy(*gClassData.data + 9, &offset, 4);
            AppendGList(&gBrowseData, &gClassData);
            AppendGListByte(&gBrowseData, (SInt8)memberEnd);
        }
        FreeGList(&gClassData);
    }

    gClassData = *gl;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (12)
#endif
static void EmitStandardData(
    enum EBrowserItem item,
    int fileID1,
    int fileID2,
    SInt32 startOffset,
    SInt32 endOffset,
    const char* str,
    SInt32 id,
    const char* str2,
    SInt32 id2
) {
#if MWCCPSP
    CError_ASSERT(596, str);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(582, str);
#else
    CError_ASSERT(584, str);
#endif
#endif

    AppendGListByte(&gBrowseData, item);
    AppendGListWord(&gBrowseData, fileID1);
    AppendGListWord(&gBrowseData, fileID2);
    AppendGListLong(&gBrowseData, startOffset - 1);
    AppendGListLong(&gBrowseData, endOffset - 1);
    AppendGListLong(&gBrowseData, 0);

    RecordName(&gBrowseData, str, id);
    if (str2 && str2 != str) {
        RecordName(&gBrowseData, str2, id2);
    } else {
        AppendGListWord(&gBrowseData, 0);
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT 0
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (12)
#endif
void CBrowse_NewTypedef(
    NameSpace* nspace,
    HashNameNode* name,
    CPrepFileInfo* file1,
    CPrepFileInfo* file2,
    SInt32 startOffset,
    SInt32 endOffset
) {
#if MWCCPSP
    CError_ASSERT(630, file1 && file1->recordbrowseinfo);
#else
    CError_ASSERT(618, file1 && file1->recordbrowseinfo);
#endif

    if (file2 && file2->fileID && startOffset > 0 && endOffset >= startOffset) {
#if MWCC_PS2_SHARED && !MWCC_OLD
        // mwccps2 (b198, b210): the qualified name made first (the PS2 b198 decompilation's)
        char* qname = CError_GetQualifiedName(nspace, name);
        EmitStandardData(
            browseTypedef,
            file1->fileID,
            file2->fileID,
            startOffset,
            endOffset,
            name->name,
            name->id,
            qname,
            -1
        );
#else
        EmitStandardData(
            browseTypedef,
            file1->fileID,
            file2->fileID,
            startOffset,
            endOffset,
            name->name,
            name->id,
            CError_GetQualifiedName(nspace, name),
            -1
        );
#endif
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (12)
#endif
void CBrowse_NewEnum(
    NameSpace* nspace,
    HashNameNode* name,
    CPrepFileInfo* file1,
    CPrepFileInfo* file2,
    SInt32 startOffset,
    SInt32 endOffset
) {
#if MWCCPSP
    CError_ASSERT(644, file1 && file1->recordbrowseinfo);
#else
    CError_ASSERT(632, file1 && file1->recordbrowseinfo);
#endif

    if (file2 && file2->fileID && startOffset > 0 && endOffset >= startOffset) {
#if MWCC_PS2_SHARED && !MWCC_OLD
        // mwccps2 (b198, b210): the qualified name made first (the PS2 b198 decompilation's)
        char* qname = CError_GetQualifiedName(nspace, name);
        EmitStandardData(
            browseEnum,
            file1->fileID,
            file2->fileID,
            startOffset,
            endOffset,
            name->name,
            name->id,
            qname,
            -1
        );
#else
        EmitStandardData(
            browseEnum,
            file1->fileID,
            file2->fileID,
            startOffset,
            endOffset,
            name->name,
            name->id,
            CError_GetQualifiedName(nspace, name),
            -1
        );
#endif
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (12)
#endif
void CBrowse_NewEnumConstant(
    NameSpace* nspace,
    HashNameNode* name,
    CPrepFileInfo* file1,
    CPrepFileInfo* file2,
    SInt32 startOffset,
    SInt32 endOffset
) {
#if MWCCPSP
    CError_ASSERT(658, file1 && file1->recordbrowseinfo);
#else
    CError_ASSERT(646, file1 && file1->recordbrowseinfo);
#endif

    if (tk == ',') {
        endOffset++;
    }

    if (file2 && file2->fileID && startOffset > 0 && endOffset >= startOffset) {
        EmitStandardData(
            browseConstant,
            file1->fileID,
            file2->fileID,
            startOffset,
            endOffset,
            name->name,
            name->id,
            CError_GetQualifiedName(nspace, name),
            -1
        );
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

static HashNameNode* CBrowse_GetLinkName(Object* object) {
#if MWCC_PS2_SHARED
    // b210: the export name of the object's display name
    return GetHashNameNodeExport(CError_GetObjectName(object));
#else
    return CMangler_GetLinkName(object);
#endif
}

#if MWCC_PS2_SHARED && !MWCC_OLD
// mwccps2 (b198 0x004D25A0, b210): the PS2 b198 decompilation's RecordFunction
static void RecordFunction(
    Object* object, int fileID1, int fileID2, SInt32 startOffset, SInt32 endOffset
) {
    TypeMemberFunc* tfunc;
    SInt32 flags;
    SInt32 funcid;
    char* namestr;
    SInt32 nameid;
    char* namestr2;
    SInt32 nameid2;
    HashNameNode* objname;
    char dtorname[256];
    char* opname;

    CError_ASSERT(761, object->type && IS_TYPE_FUNC(object->type));

    tfunc = TYPE_METHOD(object->type);
    if ((tfunc->flags & (FUNC_AUTO_GENERATED | FUNC_INTRINSIC)) && (!fileID2 || startOffset < 0)) {
        return;
    }

    objname = GetHashNameNodeExport(CError_GetObjectName(object));
    namestr2 = objname->name;
    nameid2 = objname->id;

    if (tfunc->flags & FUNC_IS_CTOR) {
        namestr = tfunc->theclass->classname->name;
        nameid = tfunc->theclass->classname->id;
    } else if (tfunc->flags & FUNC_IS_DTOR) {
        dtorname[0] = '~';
        strncpy(&dtorname[1], tfunc->theclass->classname->name, sizeof(dtorname) - 1);
        dtorname[255] = 0;
        namestr = dtorname;
        nameid = -1;
    } else if ((opname = CMangler_GetOperator(object->name)) != NULL) {
        namestr = opname;
        nameid = -1;
    } else if (!IsTempName(object->name)) {
        namestr = object->name->name;
        nameid = object->name->id;
    } else {
        namestr = namestr2;
        nameid = nameid2;
    }

    EmitStandardData(
        browseFunction, fileID1, fileID2, startOffset, endOffset, namestr, nameid, namestr2, nameid2
    );

    flags = 0;
    if (object->qual & Q_INLINE) {
        flags |= kInline;
    }
    if (object->qual & Q_PASCAL) {
        flags |= kPascal;
    }
    if (object->qual & Q_ASM) {
        flags |= kAsm;
    }
    if (object->sclass == TK_STATIC) {
        flags |= kStatic;
    }
    if (tfunc->flags & FUNC_METHOD) {
        flags |= kMember;
    }
    AppendGListLong(&gBrowseData, flags);

    funcid = 0;
    if (tfunc->flags & FUNC_METHOD) {
        funcid = tfunc->funcid;
        if (funcid <= 0) {
            funcid = gNextMemberFuncID++;
            tfunc->funcid = funcid;
        }
    }
    AppendGListLong(&gBrowseData, funcid);
}
#else
static void RecordFunction(
    Object* object, int fileID1, int fileID2, SInt32 startOffset, SInt32 endOffset
) {
    SInt32 flags;
    SInt32 funcid;
    char* namestr;
    char* ptr;
    char* namestr2;
    Boolean unmangle;
    TypeMemberFunc* tfunc;
    SInt32 nameid2;
    char buf[2048];
    char dtorname[256];
    HashNameNode* linkname;
    SInt32 nameid;

    CError_ASSERT(740, object->type && IS_TYPE_FUNC(object->type));

    if (IsTempName(object->name)) {
        return;
    }

    tfunc = TYPE_METHOD(object->type);
    if ((tfunc->flags & (FUNC_AUTO_GENERATED | FUNC_INTRINSIC)) && (!fileID2 || startOffset < 0)) {
        return;
    }

    if (object->name->name[0] != '_' || object->name->name[1] != '_') {
        namestr = object->name->name;
        nameid = object->name->id;
        switch (*namestr) {
            case '.':
                namestr++;
                nameid = -1;
                break;
            case '_':
                switch (namestr[1]) {
                    case '#':
                    case '%':
                    case '@':
                        namestr += 2;
                        nameid = -1;
                        break;
                }
                break;
        }
    } else {
        unmangle = TRUE;
        if (tfunc->flags & (FUNC_IS_CTOR | FUNC_IS_DTOR)) {
            ptr = tfunc->theclass->classname->name;
            while (*ptr >= '0' && *ptr <= '9') {
                ptr++;
            }
            MWUnmangleClassName(ptr, buf, sizeof(buf));

            namestr = buf;
            if ((ptr = strrchr(buf, ':'))) {
                namestr = ptr + 1;
            }

            if (tfunc->flags & FUNC_IS_DTOR) {
                dtorname[0] = '~';
                strncpy(&dtorname[1], namestr, sizeof(dtorname) - 1);
                namestr = dtorname;
            }

            unmangle = FALSE;
        }

        if (unmangle) {
            MWUnmangle(object->name->name, buf, sizeof(buf));
            namestr = buf;
        }

        nameid = -1;
    }

    while (*namestr >= '0' && *namestr <= '9') {
        namestr++;
        nameid = -1;
    }

    namestr2 = NULL;
    nameid2 = -1;

    linkname = CBrowse_GetLinkName(object);
    if (object->name != linkname) {
        namestr2 = linkname->name;
        if (*namestr2 == '.') {
            namestr2++;
        } else {
            nameid2 = linkname->id;
        }
    }

    EmitStandardData(
        browseFunction, fileID1, fileID2, startOffset, endOffset, namestr, nameid, namestr2, nameid2
    );

    flags = 0;
    if (object->qual & Q_INLINE) {
        flags |= kInline;
    }
    if (object->qual & Q_PASCAL) {
        flags |= kPascal;
    }
    if (object->qual & Q_ASM) {
        flags |= kAsm;
    }
    if (object->sclass == TK_STATIC) {
        flags |= kStatic;
    }
    if (tfunc->flags & FUNC_METHOD) {
        flags |= kMember;
    }
    AppendGListLong(&gBrowseData, flags);

    funcid = 0;
    if (tfunc->flags & FUNC_METHOD) {
        funcid = tfunc->funcid;
        if (funcid <= 0) {
            funcid = gNextMemberFuncID++;
            tfunc->funcid = funcid;
        }
    }
    AppendGListLong(&gBrowseData, funcid);
}
#endif

#if MWCC_ARM
// b137 (0x4F2DF0): the checks are its own, over b137's files; the end stays within the first file
void CBrowse_NewFunction(
    Object* object, CPrepFileInfo* file1, CPrepFileInfo* file2, SInt32 startOffset, SInt32 endOffset
) {
    PrepFile* f1 = (PrepFile*)file1;
    PrepFile* f2 = (PrepFile*)file2;

    if (f1 &&
        f1->kind == PREPFILE_FILE &&
        f1->recordbrowseinfo &&
        f2 &&
        f2->kind == PREPFILE_FILE &&
        f2->u.f.fileID &&
        startOffset > 0 &&
        endOffset >= startOffset) {
        if (endOffset < f1->length) {
            endOffset++;
        }
        RecordFunction(object, f1->u.f.fileID, f2->u.f.fileID, startOffset, endOffset);
    }
}
#else
void CBrowse_NewFunction(
    Object* object, CPrepFileInfo* file1, CPrepFileInfo* file2, SInt32 startOffset, SInt32 endOffset
) {
#if MWCCPSP
    CError_ASSERT(952, file1 && file1->recordbrowseinfo);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(888, file1 && file1->recordbrowseinfo);
#else
    CError_ASSERT(890, file1 && file1->recordbrowseinfo);
#endif
#endif

    if (file2 && file2->fileID && startOffset > 0 && (endOffset + 1) >= startOffset) {
        RecordFunction(object, file1->fileID, file2->fileID, startOffset, endOffset + 1);
    }
}
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (62)
#endif
void CBrowse_NewData(
    Object* object, CPrepFileInfo* file1, CPrepFileInfo* file2, SInt32 startOffset, SInt32 endOffset
) {
    char* namestr = NULL;
    SInt32 flags = 0;
    Boolean is_const = is_const_object(object);
    SInt32 linkid;
    SInt32 nameid;

#if MWCCPSP
    CError_ASSERT(974, file1 && file1->recordbrowseinfo);
    CError_ASSERT(975, object);
#else
    CError_ASSERT(912, file1 && file1->recordbrowseinfo);
    CError_ASSERT(913, object);
#endif

    if (tk == ';') {
        endOffset++;
    }

    if (file2 && file2->fileID && startOffset > 0 && endOffset >= startOffset) {
        HashNameNode* name = CBrowse_GetLinkName(object);
        if (object->name != name) {
            namestr = name->name;
        }

        linkid = name->id;
        nameid = object->name->id;
        EmitStandardData(
            is_const ? browseConstant : browseGlobal,
            file1->fileID,
            file2->fileID,
            startOffset,
            endOffset,
            object->name->name,
            nameid,
            namestr,
            linkid
        );

        if (!is_const) {
            if (object->sclass == TK_STATIC) {
                flags |= kStatic;
            }
            AppendGListLong(&gBrowseData, flags);
        }
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (62)
#endif
void CBrowse_NewMacro(Macro* macro, CPrepFileInfo* file, SInt32 startOffset, SInt32 endOffset) {
#if MWCCPSP
    CError_ASSERT(1013, !file || (file->recordbrowseinfo && !macro->is_special));
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(949, !file || (file->recordbrowseinfo && !macro->is_special));
#else
    CError_ASSERT(951, !file || (file->recordbrowseinfo && !macro->is_special));
#endif
#endif

    if (file && file->fileID && startOffset > 0 && endOffset >= startOffset) {
        EmitStandardData(
            browseMacro,
            file->fileID,
            file->fileID,
            startOffset,
            endOffset,
            macro->name->name,
            macro->name->id,
            NULL,
            -1
        );
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

void CBrowse_NewTemplateClass(
    TemplClass* tmclass, CPrepFileInfo* file, SInt32 startOffset, SInt32 endOffset
) {
#if MWCC_PS2_SHARED && !MWCC_OLD
    CError_ASSERT(1025, !file || file->recordbrowseinfo);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(963, !file || file->recordbrowseinfo);
#else
    CError_ASSERT(965, !file || file->recordbrowseinfo);
#endif
#endif

    if (file && file->fileID && startOffset > 0 && endOffset >= startOffset) {
#if MWCC_PS2_SHARED && !MWCC_OLD
        // mwccps2 (b198 0x004D20C0, b210): recorded under its full type name (the PS2 b198
        // decompilation's)
        HashNameNode* objname =
            GetHashNameNodeExport(CError_GetTypeName(TYPE(&tmclass->theclass), 0, 0));
        EmitStandardData(
            browseTemplate,
            file->fileID,
            file->fileID,
            startOffset,
            endOffset,
            objname->name,
            objname->id,
            NULL,
            -1
        );
#else
        EmitStandardData(
            browseTemplate,
            file->fileID,
            file->fileID,
            startOffset,
            endOffset,
            tmclass->theclass.classname->name,
            tmclass->theclass.classname->id,
            NULL,
            -1
        );
#endif
        AppendGListByte(&gBrowseData, templateClass);
    }
}

void CBrowse_NewTemplateFunc(TemplateFunction* tmfunc) {
#if MWCC_PS2_SHARED && !MWCC_OLD
    CError_ASSERT(1047, !tmfunc->srcfile || tmfunc->srcfile->recordbrowseinfo);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(977, !tmfunc->srcfile || tmfunc->srcfile->recordbrowseinfo);
#else
    CError_ASSERT(979, !tmfunc->srcfile || tmfunc->srcfile->recordbrowseinfo);
#endif
#endif

    if (tmfunc->srcfile &&
        tmfunc->srcfile->fileID &&
        tmfunc->startoffset > 0 &&
        tmfunc->endoffset >= tmfunc->startoffset) {
#if MWCC_PS2_SHARED && !MWCC_OLD
        // mwccps2 (b198 0x004D1F90, b210): recorded under its full name (the PS2 b198 decompilation's)
        HashNameNode* objname = GetHashNameNodeExport(CError_GetObjectName(tmfunc->tfunc));
        EmitStandardData(
            browseTemplate,
            tmfunc->srcfile->fileID,
            tmfunc->srcfile->fileID,
            tmfunc->startoffset,
            tmfunc->endoffset,
            objname->name,
            objname->id,
            NULL,
            -1
        );
#else
        EmitStandardData(
            browseTemplate,
            tmfunc->srcfile->fileID,
            tmfunc->srcfile->fileID,
            tmfunc->startoffset,
            tmfunc->endoffset,
            tmfunc->name->name,
            tmfunc->name->id,
            NULL,
            -1
        );
#endif
        AppendGListByte(&gBrowseData, templateFunction);
    }
}

static void RecordUndefinedMemberFunctions(void) {
    int i;
    int count;
    Object** array;

    COS_LockHandleHi(gMemberFuncList.data);

    count = gMemberFuncList.size / sizeof(Object*);
    array = (Object**)*gMemberFuncList.data;
    for (i = 0; i < count; i++, array++) {
        if (IS_TYPE_FUNC((*array)->type) && !(TYPE_FUNC((*array)->type)->flags & FUNC_DEFINED)) {
#if MWCCPSP // 3.0.1 reads the entry again for the call
            RecordFunction(*(Object* volatile*)array, 0, 0, -1, -1);
#else
            RecordFunction(*array, 0, 0, -1, -1);
#endif
        }
    }

    COS_UnlockHandle(gMemberFuncList.data);
}
