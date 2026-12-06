#include "compiler/mwcc_core.h"
#include "arm/ObjGen.h"
#include "arm/DWARF2.h"
#include "compiler/CError.h"
#include "compiler/CMachine.h"
#include "compiler/CMangler.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CompilerTools.h"
#include "compiler/IrOptimizer.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include <stdlib.h>
#include <string.h>
#include "compiler/CInit.h"

// mwccarm b137 ObjGen.c (0x4EA3B0..0x4EC1A0): sections, symbols and relocations of the ARM
// object file, written through ELFgen.c. Functions are in link order. Callees and data that
// have no name yet are named by their b137 address (b137_func_/b137_data_XXXXXXXX).

typedef struct ObjSectionObject {
    struct ObjSectionObject* next;
    ELFSection* section;
    Object* object;
} ObjSectionObject; // the section symbol's object of a shared section

typedef struct ObjSymCache {
    struct ObjSymCache* next;
    HashNameNode* name;
    ELFSymbol* sym;
} ObjSymCache;

typedef struct ObjStaticName {
    struct ObjStaticName* next;
    HashNameNode* name;
    HashNameNode* unique;
} ObjStaticName;

typedef struct ObjDeferredData {
    struct ObjDeferredData* next;
    Object* obj;
    UInt32 qual;
    SInt32 size;
    void* data;
    ObjDataReloc* relocs;
} ObjDeferredData; // 0x18

// the hooks the optimizer calls back into the code generator (IRO_Setup, 0x4F4E90)
typedef struct ObjGenIROHooks {
    void* hooks[21];
} ObjGenIROHooks;

extern UInt8 b137_data_006464B4;
extern Boolean b137_func_005015F0(Object* obj);
extern void b137_func_00513F30(void);
extern void b137_func_00527370(void);
extern void b137_func_005273D0(void);
extern char** b137_func_00473590(void);
extern void b137_func_00521D30(SInt32 code, char* arg);
extern void b137_func_004FB510(void);
extern void b137_func_004FB520(void);
extern void cleanupstatistics(void); // Coloring.c
extern void b137_func_00558950(void);
extern void b137_func_004F4E90(ObjGenIROHooks* hooks);
extern Boolean CodeGen_IsSubableExpression(struct IROLinear* nd); // CodeGen.c
extern Boolean CodeGen_IsAddressMultiply(struct IROLinear* nd); // CodeGen.c
extern void b137_func_00514940(void);
extern void DWARF2_Finish(void); // DWARF2.c
extern SInt32 b137_func_004725C0(Object* func);
extern void func_00461EE0(void);
extern CWMemHandle COS_DetachHandle(Handle* handle);

SInt32 objgen_framereg;
SInt32 objgen_sbreg;
SInt32 objgen_pinit;
SInt32 objgen_init;
HashNameNode* objgen_srcfile;
SInt32 objgen_symnorename; // set when symbolics turned rename_statics off

static SInt32 objgen_deferredcount;
static ObjDeferredData* objgen_deferred;
static Boolean objgen_deferring;
static ObjSectionObject* objgen_sectionobjects;
static GList objgen_objectdata;
static SInt32 objgen_idatasize;
static SInt32 objgen_udatasize;
static SInt32 objgen_codesize;
static ObjStaticName* objgen_statics[0x800];
static ObjSymCache* objgen_symbols[0x800];
static SInt32 objgen_piddynrel;
static SInt32 objgen_picdynrel;
static SInt32 objgen_exceptlist;
static SInt32 objgen_exception;
static SInt32 objgen_nprodata;
static SInt32 objgen_strrodata;
static SInt32 objgen_rodata;
static SInt32 objgen_sdata;
static SInt32 objgen_npdata;
static SInt32 objgen_strdata;
static SInt32 objgen_data;
static SInt32 objgen_text;
static SInt32 objgen_numsections;
static ObjSectionInfo objgen_sections[100];

// an array of char (a string literal's type)
static inline int ObjGen_IsCharArray(Type* type) {
    if (type->type == TYPEARRAY) {
        return TPTR_TARGET(type)->type == TYPEINT && TPTR_TARGET(type)->size == 1;
    }
    return 0;
}

// 0x4EA3B0
Boolean ObjGen_IsWeakTemplate(Object* obj) {
    CError_ASSERT(249, b137_data_006464B4 >= 1);
    if (obj->flags & 2) {
        return 1;
    }
    return 0;
}

// 0x4EA3F0: an object that must not be pooled with others: a template instance's, a vtable
// or a weak object (and from b138 one of 64 bytes or more)
Boolean ObjGen_IsVTable(Object* obj) {
    if (b137_data_006464B4 >= 1) {
        if (!ObjGen_IsWeakTemplate(obj)) {
            return 1;
        }
#if ARM_SINCE(138)
        if (obj->type->size >= 64) { // b138 (0x4EA420): a large object gets its own section too
            return 1;
        }
#endif
        if (!strncmp(obj->name->name, "_ZTV", strlen("_ZTV"))) {
            return 1;
        }
        if (obj->qual & 0x20000) {
            return 1;
        }
    }
    return 0;
}

// 0x4EA450: an object naming a shared section (its section symbol)
void ObjGen_NewSectionObject(ELFSection* section) {
    Object* obj;
    ELFSymbol* sym;
    ObjSectionObject* so;

    obj = galloc(sizeof(Object));
    memclrw(obj, sizeof(Object));
    obj->otype = OT_OBJECT;
    obj->datatype = DDATA;
    obj->name = GetHashNameNodeExport(section->name);
    obj->type = TYPE(&stvoid);
    sym = ObjGen_GetELFSymbol(obj);
    sym->sym.st_shndx = section->index;
    sym->sym.st_info = 3; // STB_LOCAL, STT_SECTION
    so = galloc(sizeof(ObjSectionObject));
    so->object = obj;
    so->section = section;
    so->next = objgen_sectionobjects;
    objgen_sectionobjects = so;
}

// 0x4EA4C0
Object* ObjGen_FindSectionObject(SInt32 index) {
    ObjSectionObject* so;

    for (so = objgen_sectionobjects; so; so = so->next) {
        if (so->section->index == index) {
            return so->object;
        }
    }
    return NULL;
}

// 0x4EA4F0: an object as an offset from its section's symbol, when it is in a shared section
void ObjGen_GetSectionRelative(Object* obj, Object** base, SInt32* offset) {
    ELFSymbol* sym;
    Object* sectobj;

    if ((obj->flags & 4) && !(obj->qual & 0x20000)) {
        sym = ObjGen_GetELFSymbol(obj);
        *base = (sectobj = ObjGen_FindSectionObject(sym->sym.st_shndx)) ? sectobj : obj;
        *offset = sym->sym.st_value;
    } else {
        *base = obj;
        *offset = 0;
    }
}

// 0x4EA550
SInt32 ObjGen_FindSection(char* name) {
    SInt32 i;

    for (i = 1; i < objgen_numsections; i++) {
        if (!strcmp(name, objgen_sections[i].name)) {
            return i;
        }
    }
    return 0;
}

// 0x4EA5A0: #pragma section, and the built-in sections; 0 when an argument is not known
SInt32 ObjGen_DeclareSection(
    char* name, char* elfname, char* bssname, char* roname, char* reloc, char* access
) {
    UInt8 kind;
    SInt32 flags;
    ObjSectionInfo* info;
    SInt32 i;
    char* relname;

    if (!reloc) {
        reloc = "abs32";
    }
    if (!access) {
        access = "RWX";
    }

    if (!strcmp(reloc, "abs32")) {
        kind = OBJGEN_ABS32;
    } else if (!strcmp(reloc, "far_abs")) {
        kind = OBJGEN_FAR_ABS;
    } else if (!strcmp(reloc, "pcrel32")) {
        kind = OBJGEN_PCREL32;
    } else if (!strcmp(reloc, "sbrel32")) {
        kind = OBJGEN_SBREL32;
    } else if (!strcmp(reloc, "sbrel12")) {
        kind = OBJGEN_SBREL12;
    } else {
        return 0;
    }

    if (!strcmp(access, "R")) {
        flags = 2;
    } else if (!strcmp(access, "RW")) {
        flags = 3;
    } else if (!strcmp(access, "RX")) {
        flags = 6;
    } else if (!strcmp(access, "RWX")) {
        flags = 7;
    } else {
        return 0;
    }

    for (i = 1; i < objgen_numsections; i++) {
        info = &objgen_sections[i];
        if (!strcmp(name, info->name)) {
            break;
        }
    }
    if (i == objgen_numsections) {
        if (objgen_numsections == 100) {
            return 0;
        }
        objgen_numsections++;
    }

    info = &objgen_sections[i];
    info->name = name;
    info->reloc = kind;
    info->flags = flags;
    info->sect.name = elfname;
    info->sect.type = SHT_PROGBITS;
    info->sect.section = NULL;
    info->bss.name = bssname;
    info->bss.type = SHT_NOBITS;
    info->bss.section = NULL;
    info->ro.name = roname;
    info->ro.type = SHT_PROGBITS;
    info->ro.section = NULL;
    relname = galloc(strlen(".rela") + strlen(elfname) + 1);
    strcpy(relname, ".rela");
    strcat(relname, elfname);
    info->rel.name = relname;
    info->rel.type = SHT_RELA;
    info->rel.section = NULL;
    return i;
}

// 0x4EA800: the built-in sections
void ObjGen_InitSections(void) {
    char* coderel;
    char* datarel;

    coderel = copts.PIC ? "pcrel32" : "abs32";
    datarel = (copts.PID && !copts.pace_native_object) ? "sbrel32" : "abs32";
    objgen_numsections = 1;
    objgen_text = ObjGen_DeclareSection("text", ".text", NULL, NULL, coderel, "RX");
    objgen_data = ObjGen_DeclareSection("data", ".data", ".bss", NULL, datarel, "RW");
    objgen_strdata = ObjGen_DeclareSection("strdata", ".data", ".bss", NULL, datarel, "RW");
    objgen_npdata = ObjGen_DeclareSection("npdata", ".data", ".bss", NULL, datarel, "RW");
    objgen_sdata = ObjGen_DeclareSection("sdata", ".sdata", NULL, NULL, datarel, "RW");
    if (copts.pace_native_object) {
        objgen_rodata = ObjGen_DeclareSection("rodata", ".rodata", NULL, NULL, datarel, "R");
    } else {
        objgen_rodata = ObjGen_DeclareSection("rodata", ".rodata", NULL, NULL, coderel, "R");
        objgen_strrodata = ObjGen_DeclareSection("strrodata", ".rodata", NULL, NULL, coderel, "R");
        objgen_nprodata = ObjGen_DeclareSection("nprodata", ".rodata", NULL, NULL, coderel, "R");
    }
    objgen_pinit = ObjGen_DeclareSection("pinit", ".ctor", NULL, NULL, datarel, "RW");
    objgen_init = ObjGen_DeclareSection("init", ".init", NULL, NULL, coderel, "RX");
    if (copts.PIC) {
        objgen_picdynrel =
            ObjGen_DeclareSection("picdynrel", ".picdynrel", NULL, NULL, "pcrel32", "R");
    }
    if (copts.PID && !copts.pace_native_object) {
        objgen_piddynrel =
            ObjGen_DeclareSection("piddynrel", ".piddynrel", NULL, NULL, "sbrel32", "R");
    }
}

// 0x4EAA30: which section an object goes in
SInt32 ObjGen_GetObjectSection(Object* obj) {
    SInt32 sec;
    Type* type;

    sec = obj->section;
    if (obj->datatype == DFUNC || obj->datatype == DVFUNC) {
        if (!sec || !(objgen_sections[sec].flags & 4)) {
            sec = objgen_text;
        }
    } else {
        if (sec && !(objgen_sections[sec].flags & 1) && !b137_func_005015F0(obj)) {
            sec = 0;
        }
        if (!sec) {
            type = obj->type;
            sec = type->size;
            if (sec && sec <= copts.sdata_threshold && copts.PID && !copts.pace_native_object) {
                sec = objgen_sdata;
            } else if (ObjGen_IsCharArray(type) && !copts.poolstrings) {
                sec = objgen_strdata;
            } else if (ObjGen_IsVTable(obj)) {
                sec = objgen_npdata;
            } else {
                sec = objgen_data;
            }
        }
    }
    return sec;
}

// 0x4EAB20
UInt8 ObjGen_GetObjectReloc(Object* obj) {
    CError_ASSERT(602, obj);
    return objgen_sections[ObjGen_GetObjectSection(obj)].reloc;
}

// 0x4EAB60
UInt8 ObjGen_GetSectionReloc(SInt32 sec) {
    return objgen_sections[sec].reloc;
}

// 0x4EAB80: the register an object is addressed from: -1 absolute, 15 (pc), the static base
// or the frame register
void ObjGen_GetBaseReg(Object* obj, SInt32* basereg) {
    if (!obj) {
        *basereg = -1;
        return;
    }
    if (obj->datatype == DLOCAL) {
        *basereg = objgen_framereg;
        return;
    }
    switch (ObjGen_GetObjectReloc(obj)) {
        case OBJGEN_FAR_ABS:
        case OBJGEN_ABS32:
            *basereg = -1;
            return;
        case OBJGEN_PCREL32:
            *basereg = 15;
            return;
        case OBJGEN_SBREL32:
        case OBJGEN_SBREL12:
            *basereg = objgen_sbreg;
            return;
        default:
            CError_FATAL(652);
    }
}

// 0x4EABF0: whether the objects of a section share one ELF section (else each gets its own,
// for dead stripping)
Boolean ObjGen_ShareSection(ObjSectionInfo* info, Boolean isstr, Boolean isnp) {
    Boolean share;

    share = 0;
    if (!copts.dead_stripping) {
        share = 1;
    }
    if (!share) {
        share = (info->flags & 2) && !(info->flags & 4);
    }
    if (share && isstr && !copts.poolstrings) {
        share = 0;
    }
    if (isnp) {
        share = 0;
    }
    return share;
}

// 0x4EAC40
ELFSection* ObjGen_GetELFSection(SInt32 sec, UInt8 part) {
    ObjSectionInfo* info;
    SInt32 flags;
    ObjSectionPart* p;
    Boolean isstr;
    Boolean isnp;

    info = &objgen_sections[sec];
    flags = info->flags;
    p = &info->sect;
    isstr = sec == objgen_strdata || sec == objgen_strrodata;
    isnp = sec == objgen_npdata || sec == objgen_nprodata;
    switch (part) {
        case OBJGEN_PART_BSS:
            if (info->bss.name) {
                p = &info->bss;
            }
            break;
        case OBJGEN_PART_RO:
            if (info->ro.name) {
                p = &info->ro;
                flags &= ~1;
            }
            break;
    }
    if (!p->section || !ObjGen_ShareSection(info, isstr, isnp)) {
        p->section = ELF_NewSection(p->name, p->type, flags);
        if (ObjGen_ShareSection(info, isstr, isnp)) {
            ObjGen_NewSectionObject(p->section);
        }
    }
    return p->section;
}

// 0x4EAD20
ELFSection* ObjGen_GetRelSection(SInt32 sec, UInt8 part) {
    ObjSectionInfo* info;
    ObjSectionPart* p;
    ObjSectionPart* rel;
    Boolean isstr;
    Boolean isnp;

    info = &objgen_sections[sec];
    p = &info->sect;
    rel = &info->rel;
    isstr = sec == objgen_strdata || sec == objgen_strrodata;
    isnp = sec == objgen_npdata || sec == objgen_nprodata;
    switch (part) {
        case OBJGEN_PART_BSS:
            if (info->bss.name) {
                p = &info->bss;
            }
            break;
        case OBJGEN_PART_RO:
            if (info->ro.name) {
                p = &info->ro;
            }
            break;
    }
    if (!rel->section || !ObjGen_ShareSection(info, isstr, isnp)) {
        rel->section = ELF_NewSection(rel->name, rel->type, 0);
        ELF_SetRelSection(p->section, rel->section);
    }
    return rel->section;
}

// the .comment string names the build: "3.0.0.137" in b137, "3.0.0.131" in b131
#if ARM_BEFORE(126)
#define OBJGEN_BUILD "114"
#elif ARM_BEFORE(131)
#define OBJGEN_BUILD "126"
#elif ARM_BEFORE(136)
#define OBJGEN_BUILD "131"
#elif ARM_BEFORE(137)
#define OBJGEN_BUILD "136"
#elif ARM_SINCE(139)
#define OBJGEN_BUILD "139"
#elif ARM_SINCE(138)
#define OBJGEN_BUILD "138"
#else
#define OBJGEN_BUILD "137"
#endif

// 0x4EADE0
void ObjGen_Setup(void) {
    ObjGenIROHooks hooks = {{CodeGen_IsSubableExpression, CodeGen_IsAddressMultiply}};
    SInt32 i;
    UInt32 flags;
    char* p;

    copts.unk024 = 0;
    objgen_srcfile = NULL;
    func_00461EE0();
    objgen_deferring = 1;
    objgen_deferred = NULL;
    objgen_deferredcount = 0;
    objgen_sectionobjects = NULL;
    b137_func_00513F30();
    DWARF2_InitPositions();
    b137_func_00527370();
    if (copts.filesyminfo && copts.rename_statics) {
        if ((p = *b137_func_00473590())[10]) {
            b137_func_00521D30(0x11, &p[10]);
        }
        copts.rename_statics = 0;
        objgen_symnorename = 1;
    } else {
        objgen_symnorename = 0;
    }
    objgen_codesize = objgen_udatasize = objgen_idatasize = 0;
    objgen_objectdata.data = NULL;
    ObjGen_InitSections();
    for (i = 0; i < 0x800;) {
        SInt32 base = i;
        i += 8;
        objgen_symbols[base] = NULL;
        objgen_symbols[base + 1] = NULL;
        objgen_symbols[base + 2] = NULL;
        objgen_symbols[base + 3] = NULL;
        objgen_symbols[base + 4] = NULL;
        objgen_symbols[base + 5] = NULL;
        objgen_symbols[base + 6] = NULL;
        objgen_symbols[base + 7] = NULL;
    }
    if (copts.rename_statics) {
        for (i = 0; i < 0x800;) {
            SInt32 base = i;
            i += 8;
            objgen_statics[base] = NULL;
            objgen_statics[base + 1] = NULL;
            objgen_statics[base + 2] = NULL;
            objgen_statics[base + 3] = NULL;
            objgen_statics[base + 4] = NULL;
            objgen_statics[base + 5] = NULL;
            objgen_statics[base + 6] = NULL;
            objgen_statics[base + 7] = NULL;
        }
    }
    b137_func_004FB510();
    flags = 0x2000000; // EF_ARM_EABI_VER2
    if (copts.interworking) {
        flags |= 0x100000;
    }
    ELF_Init(40, flags, !copts.littleendian ? 2 : 1); // EM_ARM
    ELF_AddString(
        ELF_NewSection(".comment", SHT_PROGBITS, 0), "Metrowerks C/C++ for ARM 3.0.0." OBJGEN_BUILD
    );
    DWARF2_Setup();
    DWARF2_InitPositions();
    IRO_Setup((IROHooks*)&hooks);
}

// 0x4EB060: the object file, handed to the driver
void ObjGen_Finish(void) {
    if (!copts.dead_stripping) {
        b137_func_00514940();
    }
    ObjGen_FlushDeferred();
    CInit_DeclarePooledStrings();
    DWARF2_Finish();
    if (InitGList(&objgen_objectdata, 0x8000)) {
        CError_NoMem();
    }
    ELF_WriteFile(&objgen_objectdata);
    cparamblkptr->object.codesize = objgen_codesize;
    cparamblkptr->object.udatasize = objgen_udatasize;
    cparamblkptr->object.idatasize = objgen_idatasize;
    cparamblkptr->object.objectdata = COS_DetachHandle((Handle*)&objgen_objectdata);
    objgen_objectdata.data = NULL;
    b137_func_005273D0();
}

// 0x4EB100
void ObjGen_Cleanup(void) {
    FreeGList(&objgen_objectdata);
    ELF_FreeSections();
    IRO_Cleanup();
    b137_func_004FB520();
    cleanupstatistics();
}

// 0x4EB120: an object's ELF symbol, by link name
ELFSymbol* ObjGen_GetELFSymbol(Object* obj) {
    HashNameNode* name;
    ObjSymCache* entry;

    name = CMangler_GetLinkName(obj);
    for (entry = objgen_symbols[name->hashval]; entry; entry = entry->next) {
        if (entry->name == name) {
            return entry->sym;
        }
    }

    entry = galloc(sizeof(ObjSymCache));
    memclrw(entry, sizeof(ObjSymCache));
    entry->next = objgen_symbols[name->hashval];
    objgen_symbols[name->hashval] = entry;
    entry->name = name;
    entry->sym = ELF_NewUndefinedSymbol(name->name, 0, 1, 0, 0, 0); // STB_GLOBAL, STT_NOTYPE
    return entry->sym;
}

// 0x4EB1B0: a static gets a unique link name (copts.rename_statics)
void ObjGen_RenameStatic(Object* obj) {
    HashNameNode* name;
    HashNameNode* unique;
    ObjStaticName* entry;

    name = CMangler_GetLinkName(obj);
    unique = NULL;
    if (name->name[0] == '@') {
        return;
    }
    for (entry = objgen_statics[name->hashval]; entry; entry = entry->next) {
        if (entry->name == name) {
            unique = entry->unique;
        }
    }
    if (!unique) {
        unique = CParser_GetUniqueName();
        entry = galloc(sizeof(ObjStaticName));
        memclrw(entry, sizeof(ObjStaticName));
        entry->next = objgen_statics[name->hashval];
        objgen_statics[name->hashval] = entry;
        entry->name = name;
        entry->unique = unique;
    }
    obj->name = unique;
    switch (obj->datatype) {
        case DFUNC:
        case DVFUNC:
            obj->u.func.linkname = unique;
            break;
        case DDATA:
            obj->u.data.linkname = unique;
            break;
    }
}

// 0x4EB250: the position-independent fixups of an object's relocations: a ".pic_" table of
// the pc-relative ones and a ".pid_" table of the static-base relative ones
void ObjGen_EmitPICPID(ELFSymbol* sym, ObjDataReloc* relocs) {
    SInt32 basereg;
    ELFSection* picsec;
    ELFSection* pidsec;
    ELFSymbol* pidsym;
    ELFSymbol* picsym;
    UInt32* pictable;
    UInt32* pidtable;
    SInt32 piccount;
    SInt32 pidcount;
    ObjDataReloc* r;
    char* name;

    piccount = 0;
    pidcount = 0;
    for (r = relocs; r; r = r->next) {
        ObjGen_GetBaseReg(r->target, &basereg);
        if ((copts.PID && !copts.pace_native_object && basereg == objgen_sbreg) ||
            (copts.PIC && basereg == 15)) {
            if (basereg == objgen_sbreg) {
                pidcount++;
            }
            if (basereg == 15) {
                piccount++;
            }
        }
    }

    if (piccount) {
        pictable = lalloc(piccount * stunsignedlong.size);
        memset(pictable, 0, piccount * stunsignedlong.size);
        name = galloc(strlen(sym->name) + strlen(".pic_") + 1);
        strcpy(name, ".pic_");
        strcat(name, sym->name);
        picsec = ObjGen_GetELFSection(objgen_picdynrel, OBJGEN_PART_SECT);
        ObjGen_GetRelSection(objgen_picdynrel, OBJGEN_PART_SECT);
        picsym = ELF_NewUndefinedSymbol(name, 0, 0, 3, 0, 0);
    }
    if (pidcount) {
        pidtable = lalloc(pidcount * stunsignedlong.size);
        memset(pidtable, 0, pidcount * stunsignedlong.size);
        name = galloc(strlen(sym->name) + strlen(".pid_") + 1);
        strcpy(name, ".pid_");
        strcat(name, sym->name);
        pidsec = ObjGen_GetELFSection(objgen_piddynrel, OBJGEN_PART_SECT);
        ObjGen_GetRelSection(objgen_piddynrel, OBJGEN_PART_SECT);
        pidsym = ELF_NewUndefinedSymbol(name, 0, 0, 3, 0, 0);
    }

    if (piccount + pidcount) {
        piccount = pidcount = 0;
        for (r = relocs; r; r = r->next) {
            ObjGen_GetBaseReg(r->target, &basereg);
            if (copts.PIC && basereg == 15) {
                pictable[piccount++] = CTool_EndianConvertWord32(r->offset);
            }
            if (copts.PID && !copts.pace_native_object && basereg == objgen_sbreg) {
                pidtable[pidcount++] = CTool_EndianConvertWord32(r->offset);
            }
        }
    }
    if (piccount) {
        ELF_DefineSymbol(
            picsym,
            picsec->index,
            0,
            3,
            piccount * stunsignedlong.size,
            pictable,
            stunsignedlong.size
        );
    }
    if (pidcount) {
        ELF_DefineSymbol(
            pidsym,
            pidsec->index,
            0,
            3,
            pidcount * stunsignedlong.size,
            pidtable,
            stunsignedlong.size
        );
    }

    piccount = pidcount = 0;
    for (r = relocs; r; r = r->next) {
        ObjGen_GetBaseReg(r->target, &basereg);
        if (copts.PIC && basereg == 15) {
            pictable[piccount] = r->offset;
            ELF_AddReloc(2, picsym, piccount * stunsignedlong.size, sym, r->offset);
            piccount++;
        }
        if (copts.PID && !copts.pace_native_object && basereg == objgen_sbreg) {
            pidtable[pidcount] = r->offset;
            ELF_AddReloc(2, pidsym, pidcount * stunsignedlong.size, sym, r->offset);
            pidcount++;
        }
    }
}

// 0x4EB5D0: an object's data, now
void ObjGen_EmitData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size) {
    UInt8 part;
    SInt32 sec;
    ELFSection* section;
    UInt32 symsize;
    SInt32 bind;
    ELFSymbol* sym;
    SInt32 align;
    ObjDataReloc* r;

    sec = ObjGen_GetObjectSection(obj);
    sym = ObjGen_GetELFSymbol(obj);
    if (obj->qual & Q_CONST) {
        part = OBJGEN_PART_RO;
    } else if (data) {
        part = OBJGEN_PART_SECT;
    } else {
        part = OBJGEN_PART_BSS;
    }
    section = ObjGen_GetELFSection(sec, part);
    if (copts.force_active) {
        section->shdr.sh_flags |= 0x20000000;
    }
    if (CParser_HasInternalLinkage(obj)) {
        bind = 0; // STB_LOCAL
    } else if (obj->qual & 0x20000) {
        bind = 13;
    } else if (obj->qual & 0x40000) {
        bind = 14;
    } else {
        bind = 1; // STB_GLOBAL
    }
    //! b137's CMach_GetTypeAlign takes the qualifiers too; CMachine.h still declares 3.0.1's
    align = ((SInt16 (*)(Type*, UInt32))CMach_GetTypeAlign)(obj->type, obj->qual);
    symsize = size;
    ELF_DefineSymbol(sym, section->index, bind, 1, symsize, data, align); // STT_OBJECT
    if (relocs) {
        r = relocs;
        ObjGen_GetRelSection(sec, part);
        do {
            if (copts.rename_statics && CParser_HasInternalLinkage(r->target)) {
                ObjGen_RenameStatic(r->target);
            }
            ELF_AddReloc(2, sym, r->offset, ObjGen_GetELFSymbol(r->target), r->addend);
        } while ((r = r->next));
    }
    DWARF2_DeclareData(obj, bind != 0, sym, symsize);
    if ((copts.PID && !copts.pace_native_object) || copts.PIC) {
        ObjGen_EmitPICPID(sym, relocs);
    }
    objgen_idatasize += size;
}

// 0x4EB7A0: an object's data, kept until ObjGen_FlushDeferred
void ObjGen_DeferData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size) {
    ObjDeferredData* d;
    ObjDataReloc** link;

    d = galloc(sizeof(ObjDeferredData));
    memclrw(d, sizeof(ObjDeferredData));
    d->obj = obj;
    d->qual = obj->qual;
    d->size = size;
    if (data) {
        memcpy(d->data = galloc(size), data, size);
    }
    for (link = &d->relocs; relocs; relocs = relocs->next) {
        *link = galloc(sizeof(ObjDataReloc));
        memclrw(*link, sizeof(ObjDataReloc));
        **link = *relocs;
        link = &(*link)->next;
    }
    CMangler_GetLinkName(obj);
    d->next = objgen_deferred;
    objgen_deferred = d;
    objgen_deferredcount++;
}

static int ObjGen_CompareDeferred(const void* a, const void* b) {
    return (*(ObjDeferredData**)a)->size - (*(ObjDeferredData**)b)->size;
}

// 0x4EB880: the deferred data, smallest first
void ObjGen_FlushDeferred(void) {
    ObjDeferredData** array;
    ObjDeferredData* d;
    SInt32 i;

    if (objgen_deferring && objgen_deferred) {
        array = lalloc(objgen_deferredcount * sizeof(ObjDeferredData*));
        for (i = 0, d = objgen_deferred; d; d = d->next) {
            array[i++] = d;
        }
        qsort(array, objgen_deferredcount, sizeof(ObjDeferredData*), ObjGen_CompareDeferred);
        for (i = 0; i < objgen_deferredcount; i++) {
            d = array[i];
            d->obj->qual |= d->qual;
            ObjGen_EmitData(d->obj, d->data, d->relocs, d->size);
        }
    }
    objgen_deferring = 0;
}

// 0x4EB930
void ObjGen_DeclareData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size) {
    if (copts.rename_statics && CParser_HasInternalLinkage(obj)) {
        ObjGen_RenameStatic(obj);
    }
    if (objgen_deferring) {
        ObjGen_DeferData(obj, data, relocs, size);
    } else {
        ObjGen_EmitData(obj, data, relocs, size);
    }
}

// 0x4EB990: constant data goes in a read-only section
void ObjGen_DeclareReadOnlyData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size) {
    SInt32 sec;

    obj->qual |= Q_CONST;
    if ((sec = obj->section)) {
        if (!objgen_sections[sec].ro.name) {
            obj->section = objgen_rodata;
        }
    } else {
        obj->section = objgen_rodata;
        if (ObjGen_IsCharArray(obj->type) && !copts.poolstrings) {
            obj->section = objgen_strrodata;
        }
        if (ObjGen_IsVTable(obj)) {
            obj->section = objgen_nprodata;
        }
    }
    ObjGen_DeclareData(obj, data, relocs, size);
}

// 0x4EBA40: a function's code
void ObjGen_EmitCode(
    Object* func,
    void* funcinfo,
    void* code,
    SInt32 size,
    ObjCodeReloc* relocs,
    ObjCodeAlias* aliases
) {
    SInt32 bind;
    SInt32 sec;
    UInt32 symsize;
    SInt32 align;
    ELFSection* section;
    ELFSymbol* sym;

    sec = ObjGen_GetObjectSection(func);
    section = ObjGen_GetELFSection(sec, OBJGEN_PART_SECT);
    align = b137_func_004725C0(func);
    if (align <= 2) {
        align = 4;
    }
    if (copts.rename_statics && CParser_HasInternalLinkage(func)) {
        ObjGen_RenameStatic(func);
    }
    sym = ObjGen_GetELFSymbol(func);
    if (copts.force_active) {
        section->shdr.sh_flags |= 0x20000000;
    }
    if (CParser_HasInternalLinkage(func)) {
        bind = 0;
    } else if (func->qual & 0x20000) {
        bind = 13;
    } else if (func->qual & 0x40000) {
        bind = 14;
    } else {
        bind = 1;
    }
    symsize = size;
    ELF_DefineSymbol(sym, section->index, bind, 2, symsize, code, align); // STT_FUNC
    DWARF2_DeclareFunction(func, funcinfo, bind != 0, sym, symsize, objgen_codesize);
    if (relocs) {
        ObjGen_GetRelSection(sec, OBJGEN_PART_SECT);
        do {
            if (copts.rename_statics && CParser_HasInternalLinkage(relocs->target)) {
                ObjGen_RenameStatic(relocs->target);
            }
            ELF_AddReloc(
                relocs->type,
                sym,
                relocs->offset,
                ObjGen_GetELFSymbol(relocs->target),
                relocs->addend
            );
        } while ((relocs = relocs->next));
    }
    for (; aliases; aliases = aliases->next) {
        ELF_NewUndefinedSymbol(
            aliases->name, section->index, 0, 2, 0, sym->sym.st_value + aliases->offset
        );
    }
    objgen_codesize += size;
    if (bind == 1 && !strcmp(sym->name, "main")) {
        ELF_NewUndefinedSymbol("_main", 0, 1, 2, 0, 0);
        ELF_NewUndefinedSymbol("__main", 0, 1, 2, 0, 0);
    }
}

// 0x4EBC60: a function's exception index entry ("@EX@name" in .exceptix: its address, size
// and table) and, unless the table fits in the entry, the table ("@ET@name" in .exception)
void ObjGen_DeclareExceptionTables(
    Object* func, SInt32 codesize, void* data, SInt32 datasize, ObjDataReloc* refs
) {
    SInt32 rec[3];
    UInt32* table;
    char* reloc;
    char* name;
    char* etname;
    char* exname;
    ELFSection* ixsec;
    ELFSection* sec;
    ELFSymbol* exsym;
    ELFSymbol* ixsym;
    ELFSymbol* fixsym;
    ObjDataReloc* r;

    reloc = (copts.PID && !copts.pace_native_object) ? "sbrel32" : "abs32";
    if (copts.rename_statics && CParser_HasInternalLinkage(func)) {
        ObjGen_RenameStatic(func);
    }
    name = CMangler_GetLinkName(func)->name;
    etname = galloc(strlen(name) + strlen("@ET@") + 1);
    strcpy(etname, "@ET@");
    strcat(etname, name);
    exname = galloc(strlen(name) + strlen("@EX@") + 1);
    strcpy(exname, "@EX@");
    strcat(exname, name);
    objgen_exceptlist = ObjGen_DeclareSection("exceptlist", ".exceptix", NULL, NULL, reloc, "R");
    objgen_exception = ObjGen_DeclareSection("ex", ".exception", NULL, NULL, reloc, "R");
    ixsec = ObjGen_GetELFSection(objgen_exceptlist, OBJGEN_PART_SECT);
    ObjGen_GetRelSection(objgen_exceptlist, OBJGEN_PART_SECT);

    if ((UInt32)datasize > 4) {
        exsym = ELF_NewSymbol(
            etname,
            ObjGen_GetELFSection(objgen_exception, OBJGEN_PART_SECT)->index,
            0,
            1,
            datasize,
            data,
            1
        );
        if (refs) {
            ObjGen_GetRelSection(objgen_exception, OBJGEN_PART_SECT);
            for (r = refs; r; r = r->next) {
                if (copts.rename_statics && CParser_HasInternalLinkage(r->target)) {
                    ObjGen_RenameStatic(r->target);
                }
                ELF_AddReloc(2, exsym, r->offset, ObjGen_GetELFSymbol(r->target), r->addend);
            }
        }
        rec[0] = 0;
        rec[1] = CTool_EndianConvertWord32(codesize);
        rec[2] = 0;
        ixsym = ELF_NewSymbol(exname, ixsec->index, 0, 1, 12, rec, 4);
        ELF_AddReloc(2, ixsym, 0, ObjGen_GetELFSymbol(func), 0);
        ELF_AddReloc(2, ixsym, 8, exsym, 0);
        if (copts.PID && !copts.pace_native_object) {
            table = lalloc(stunsignedlong.size);
            memset(table, 0, stunsignedlong.size);
            name = galloc(strlen(ixsym->name) + strlen(".pid_") + 1);
            strcpy(name, ".pid_");
            strcat(name, ixsym->name);
            sec = ObjGen_GetELFSection(objgen_piddynrel, OBJGEN_PART_SECT);
            ObjGen_GetRelSection(objgen_piddynrel, OBJGEN_PART_SECT);
            fixsym = ELF_NewUndefinedSymbol(name, 0, 0, 3, 0, 0);
            ELF_DefineSymbol(
                fixsym, sec->index, 0, 3, stunsignedlong.size, table, stunsignedlong.size
            );
            ELF_AddReloc(2, fixsym, 0, ixsym, 8);
        }
        if (copts.PIC) {
            ObjGen_EmitPICPID(exsym, refs);
        }
    } else {
        rec[0] = 0;
        rec[1] = CTool_EndianConvertWord32(codesize | 1);
        rec[2] = 0;
        memcpy(&rec[2], data, datasize);
        ixsym = ELF_NewSymbol(exname, ixsec->index, 0, 1, 12, rec, 4);
        ELF_AddReloc(2, ixsym, 0, ObjGen_GetELFSymbol(func), 0);
    }

    if (copts.PIC) {
        table = lalloc(stunsignedlong.size);
        memset(table, 0, stunsignedlong.size);
        name = galloc(strlen(ixsym->name) + strlen(".pic_") + 1);
        strcpy(name, ".pic_");
        strcat(name, ixsym->name);
        sec = ObjGen_GetELFSection(objgen_picdynrel, OBJGEN_PART_SECT);
        ObjGen_GetRelSection(objgen_picdynrel, OBJGEN_PART_SECT);
        fixsym = ELF_NewUndefinedSymbol(name, 0, 0, 3, 0, 0);
        ELF_DefineSymbol(fixsym, sec->index, 0, 3, stunsignedlong.size, table, stunsignedlong.size);
        ELF_AddReloc(2, fixsym, 0, ixsym, 0);
    }
}

// 0x4EC0D0
void b137_func_004EC0D0(void) {}

// 0x4EC0E0: the source file the following code comes from
void ObjGen_SrcBreakName(HashNameNode* name) {
    objgen_srcfile = name;
}

// 0x4EC0F0: #pragma segment has no effect
void ObjGen_SegmentName(void) {}

// 0x4EC100
void ObjGen_CodeCleanup(void) {}

// 0x4EC110: how an object is addressed: base register, offset and relocation type
void ObjGen_GetObjectAddress(Object* obj, SInt32* basereg, SInt32* offset, SInt32* reloctype) {
    switch (ObjGen_GetObjectReloc(obj)) {
        case OBJGEN_FAR_ABS:
        case OBJGEN_ABS32:
            *basereg = copts.pace_native_object ? 10 : -1;
            *offset = 0;
            *reloctype = 2; // R_ARM_ABS32
            break;
        case OBJGEN_PCREL32:
            *basereg = 15;
            *offset = 0;
            *reloctype = 3; // R_ARM_REL32
            break;
        case OBJGEN_SBREL32:
            *basereg = objgen_sbreg;
            *offset = 0;
            *reloctype = 9; // R_ARM_SBREL32
            break;
        case OBJGEN_SBREL12:
            *basereg = objgen_sbreg;
            *offset = 0;
            *reloctype = 0x23;
            break;
    }
}
