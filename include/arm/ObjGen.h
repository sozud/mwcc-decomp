#include "compiler/mwcc_core.h"
#ifndef ARM_OBJGEN_H
#define ARM_OBJGEN_H

#include "compiler/common.h"
#include "psp/ELFgen.h"

// mwccarm b137 ObjGen.c (0x4EA3B0..0x4EC1A0): the ARM object builder on top of ELFgen.c. A
// new design, not 3.0.1's: a table of up to 100 named sections (#pragma section and the
// built-in ones), each with a relocation kind and access flags.

// how a section's objects are addressed (the addressing argument of #pragma section)
enum {
    OBJGEN_FAR_ABS = 0, // "far_abs"
    OBJGEN_ABS32 = 1, // "abs32"
    OBJGEN_PCREL32 = 2, // "pcrel32": position-independent code (-pic)
    OBJGEN_SBREL32 = 3, // "sbrel32": static-base relative data (-pid)
    OBJGEN_SBREL12 = 4 // "sbrel12"
};

// which part of a section an object goes in (ObjGen_GetELFSection)
enum {
    OBJGEN_PART_SECT = 0,
    OBJGEN_PART_BSS = 1,
    OBJGEN_PART_RO = 2
};

#pragma pack(push, 2)
typedef struct ObjSectionPart {
    char* name;
    SInt32 type; // sh_type
    ELFSection* section; // created when first used
} ObjSectionPart;

typedef struct ObjSectionInfo {
    char* name; // "text", "data", ...
    UInt8 reloc; // OBJGEN_*
    SInt32 flags; // sh_flags: 2 R, 3 RW, 6 RX, 7 RWX
    ObjSectionPart sect; // +0x0A: initialized data or code
    ObjSectionPart bss; // +0x16: uninitialized counterpart, if any
    ObjSectionPart ro; // +0x22: read-only counterpart, if any
    ObjSectionPart rel; // +0x2E: ".rela" + sect.name
} ObjSectionInfo; // 0x3A; index 0 unused
#pragma pack(pop)

// A relocation in a function's code (PCodeAssembly.c collects them).
typedef struct ObjCodeReloc {
    struct ObjCodeReloc* next;
    Object* target;
    SInt32 offset;
    SInt32 addend;
    UInt8 type; // R_ARM_*
} ObjCodeReloc;

// A relocation in an object's data.
typedef struct ObjDataReloc {
    struct ObjDataReloc* next;
    Object* target;
    SInt32 offset;
    SInt32 addend;
} ObjDataReloc; // 0x10

// A second entry point into a function's code.
typedef struct ObjCodeAlias {
    struct ObjCodeAlias* next;
    char* name;
    SInt32 offset;
} ObjCodeAlias;

extern SInt32 objgen_pinit; // .ctor
extern SInt32 objgen_init; // .init
extern SInt32 objgen_framereg; // the base register of locals
extern SInt32 objgen_sbreg; // the static base register

extern Boolean ObjGen_IsVTable(Object* obj);
extern void ObjGen_GetSectionRelative(Object* obj, Object** base, SInt32* offset);
extern SInt32 ObjGen_FindSection(char* name);
extern SInt32 ObjGen_DeclareSection(
    char* name, char* elfname, char* bssname, char* roname, char* reloc, char* access
);
extern void ObjGen_InitSections(void);
extern SInt32 ObjGen_GetObjectSection(Object* obj);
extern UInt8 ObjGen_GetObjectReloc(Object* obj);
extern UInt8 ObjGen_GetSectionReloc(SInt32 sec);
extern void ObjGen_GetBaseReg(Object* obj, SInt32* basereg);
extern ELFSection* ObjGen_GetELFSection(SInt32 sec, UInt8 part);
extern ELFSection* ObjGen_GetRelSection(SInt32 sec, UInt8 part);
extern void ObjGen_Setup(void);
extern void ObjGen_Finish(void);
extern void ObjGen_Cleanup(void);
extern ELFSymbol* ObjGen_GetELFSymbol(Object* obj);
extern void ObjGen_NewSectionObject(ELFSection* section);
extern void ObjGen_EmitPICPID(ELFSymbol* sym, ObjDataReloc* relocs);
extern void ObjGen_EmitData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size);
extern void ObjGen_DeferData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size);
extern void ObjGen_FlushDeferred(void);
extern void ObjGen_RenameStatic(Object* obj);
extern void ObjGen_DeclareData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size);
extern void ObjGen_DeclareReadOnlyData(Object* obj, void* data, ObjDataReloc* relocs, SInt32 size);
extern void ObjGen_EmitCode(
    Object* func,
    void* funcinfo,
    void* code,
    SInt32 size,
    ObjCodeReloc* relocs,
    ObjCodeAlias* aliases
);
extern void ObjGen_DeclareExceptionTables(
    Object* func, SInt32 codesize, void* data, SInt32 datasize, ObjDataReloc* refs
);
extern void ObjGen_SrcBreakName(HashNameNode* name);
extern void ObjGen_SegmentName(void);
extern void ObjGen_CodeCleanup(void);
extern void ObjGen_GetObjectAddress(
    Object* obj, SInt32* basereg, SInt32* offset, SInt32* reloctype
);

#endif
