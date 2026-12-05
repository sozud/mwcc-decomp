#include "compiler/mwcc_core.h"
#include "psp/ELFgen.h"
#include <string.h>
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"

// mwccpsp 3.0.1 ELFgen.c (0x5309D0..0x531730). Functions are in the order
// the original links them, except the section data helpers DWARF output
// uses (0x531420..0x531580), at the end.

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
// Store a word in the object file's byte order.
#define PUT32(p, v) \
    do { \
        UInt32 _v = (v); \
        if (elf_encoding == 1) { \
            (p)[0] = _v; \
            (p)[1] = _v >> 8; \
            (p)[2] = _v >> 16; \
            (p)[3] = _v >> 24; \
        } else { \
            (p)[0] = _v >> 24; \
            (p)[1] = _v >> 16; \
            (p)[2] = _v >> 8; \
            (p)[3] = _v; \
        } \
    } while (0)

#define PUT16(p, v) \
    do { \
        UInt16 _v = (v); \
        if (elf_encoding == 1) { \
            (p)[0] = _v; \
            (p)[1] = _v >> 8; \
        } else { \
            (p)[0] = _v >> 8; \
            (p)[1] = _v; \
        } \
    } while (0)
#endif

#if MWCC_CORE == MWCC_CORE_B52
// b52's .bss (0x59F200..0x59F270) holds all but elf_ehdr (a global,
// 0x5B4CC4), elf_nullsym lowest: statics declared in the reverse order
#else
static Elf32_Sym elf_nullsym;
static UInt8 elf_zeros[0x40];
static SInt32 elf_encoding; // 1: little endian
static ELFSymbol** elf_symtail;
ELFSymbol* elf_symbols;
ELFSection* elf_shstrtab;
ELFSection* elf_strtab;
ELFSection* elf_symtab;
ELFSection** elf_sections;
static SInt32 elf_sectioncapacity;
#endif
Elf32_Ehdr elf_ehdr;
#if MWCC_CORE == MWCC_CORE_B52
static SInt32 elf_sectioncapacity;
static ELFSection** elf_sections;
static ELFSection* elf_symtab;
static ELFSection* elf_strtab;
static ELFSection* elf_shstrtab;
static ELFSymbol* elf_symbols;
static ELFSymbol** elf_symtail;
static SInt32 elf_encoding; // 1: little endian
static UInt8 elf_zeros[0x40];
static Elf32_Sym elf_nullsym;
#endif

static void ELF_WriteRelocEntry(ELFSection* section, Elf32_Rela* rela);
static void ELF_WriteSymEntry(ELFSection* section, Elf32_Sym* sym);

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
void ELF_WriteShdr(GList* gl, Elf32_Shdr* shdr) {
    SInt32 offset;
    UInt8* p;

    offset = gl->size;
    AppendGListNoData(gl, sizeof(Elf32_Shdr));
    p = (UInt8*)&(*gl->data)[offset];
    PUT32(p, shdr->sh_name);
    p = (UInt8*)&(*gl->data)[offset + 4];
    PUT32(p, shdr->sh_type);
    p = (UInt8*)&(*gl->data)[offset + 8];
    PUT32(p, shdr->sh_flags);
    p = (UInt8*)&(*gl->data)[offset + 12];
    PUT32(p, shdr->sh_addr);
    p = (UInt8*)&(*gl->data)[offset + 16];
    PUT32(p, shdr->sh_offset);
    p = (UInt8*)&(*gl->data)[offset + 20];
    PUT32(p, shdr->sh_size);
    p = (UInt8*)&(*gl->data)[offset + 24];
    PUT32(p, shdr->sh_link);
    p = (UInt8*)&(*gl->data)[offset + 28];
    PUT32(p, shdr->sh_info);
    p = (UInt8*)&(*gl->data)[offset + 32];
    PUT32(p, shdr->sh_addralign);
    p = (UInt8*)&(*gl->data)[offset + 36];
    PUT32(p, shdr->sh_entsize);
}
#else
static inline void ELF_Put8(GList* gl, SInt32 offset, UInt8 value) {
    UInt8* p;

    p = (UInt8*)&(*gl->data)[offset];
    p[0] = value;
}

static inline void ELF_Put16(GList* gl, SInt32 offset, UInt16 value) {
    UInt8* p;

    p = (UInt8*)&(*gl->data)[offset];
    if (elf_encoding == 1) {
        p[0] = value;
        p[1] = value >> 8;
    } else {
        p[0] = value >> 8;
        p[1] = value;
    }
}

static inline void ELF_Put32(GList* gl, SInt32 offset, UInt32 value) {
    UInt8* p;

    p = (UInt8*)&(*gl->data)[offset];
    if (elf_encoding == 1) {
        p[0] = value;
        p[1] = value >> 8;
        p[2] = value >> 16;
        p[3] = value >> 24;
    } else {
        p[0] = value >> 24;
        p[1] = value >> 16;
        p[2] = value >> 8;
        p[3] = value;
    }
}

void ELF_WriteShdr(GList* gl, Elf32_Shdr* shdr) {
    SInt32 offset;

    offset = gl->size;
    AppendGListNoData(gl, sizeof(Elf32_Shdr));
    ELF_Put32(gl, offset, shdr->sh_name);
    ELF_Put32(gl, offset + 4, shdr->sh_type);
    ELF_Put32(gl, offset + 8, shdr->sh_flags);
    ELF_Put32(gl, offset + 12, shdr->sh_addr);
    ELF_Put32(gl, offset + 16, shdr->sh_offset);
    ELF_Put32(gl, offset + 20, shdr->sh_size);
    ELF_Put32(gl, offset + 24, shdr->sh_link);
    ELF_Put32(gl, offset + 28, shdr->sh_info);
    ELF_Put32(gl, offset + 32, shdr->sh_addralign);
    ELF_Put32(gl, offset + 36, shdr->sh_entsize);
}
#endif

void ELF_Init(UInt16 machine, UInt32 flags, SInt32 encoding) {
    elf_encoding = encoding;
    elf_ehdr.e_ident[0] = 0x7F;
    elf_ehdr.e_ident[1] = 'E';
    elf_ehdr.e_ident[2] = 'L';
    elf_ehdr.e_ident[3] = 'F';
    elf_ehdr.e_ident[4] = 1; // ELFCLASS32
    elf_ehdr.e_ident[5] = encoding;
    elf_ehdr.e_ident[6] = 1; // EV_CURRENT
    elf_ehdr.e_type = 1; // ET_REL
    elf_ehdr.e_machine = machine;
    elf_ehdr.e_version = 1;
    elf_ehdr.e_flags = flags;
    elf_ehdr.e_ehsize = sizeof(Elf32_Ehdr);
    elf_ehdr.e_shentsize = sizeof(Elf32_Shdr);
    elf_ehdr.e_shnum = 0;
    elf_sectioncapacity = 0;
    elf_sections = NULL;
    elf_symbols = NULL;
    elf_symtail = &elf_symbols;
    ELF_NewSection("", SHT_NULL, 0);
    elf_symtab = ELF_NewSection(".symtab", SHT_SYMTAB, 0);
    elf_strtab = ELF_NewSection(".strtab", SHT_STRTAB, 0);
    elf_shstrtab = ELF_NewSection(".shstrtab", SHT_STRTAB, 0);
}

#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
static inline SInt32 ELF_AppendString(ELFSection* section, char* str) {
    SInt32 len;
    SInt32 offset;

    len = strlen(str) + 1;
    offset = section->shdr.sh_size;
    section->shdr.sh_size += len;
    AppendGListData(&section->data, str, len);
    return offset;
}
#endif

void ELF_WriteRelocs(ELFSection* relsection) {
    ELFReloc* reloc;

    for (reloc = relsection->relocs; reloc; reloc = reloc->next) {
        reloc->rela.r_info = (reloc->symbol->index << 8) + (UInt8)reloc->rela.r_info;
        ELF_WriteRelocEntry(relsection, &reloc->rela);
    }
}

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
static void ELF_WriteRelocEntry(ELFSection* section, Elf32_Rela* rela) {
    GList* gl;
    SInt32 type;
    SInt32 offset;
    SInt32 size;
    UInt8* p;

    gl = &section->data;
    type = section->shdr.sh_type;
    offset = gl->size;
    size = (type == SHT_RELA) ? sizeof(Elf32_Rela) : 8;
    section->shdr.sh_size += size;
    AppendGListNoData(gl, size);
    p = (UInt8*)&(*gl->data)[offset];
    PUT32(p, rela->r_offset);
    p = (UInt8*)&(*gl->data)[offset + 4];
    PUT32(p, rela->r_info);
    if (type == SHT_RELA) {
        p = (UInt8*)&(*gl->data)[offset + 8];
        PUT32(p, rela->r_addend);
    }
}
#else
static void ELF_WriteRelocEntry(ELFSection* section, Elf32_Rela* rela) {
    GList* gl;
    SInt32 type;
    SInt32 offset;
    SInt32 size;

    gl = &section->data;
    type = section->shdr.sh_type;
    offset = gl->size;
    size = (type == SHT_RELA) ? sizeof(Elf32_Rela) : 8;
    section->shdr.sh_size += size;
    AppendGListNoData(gl, size);
    ELF_Put32(gl, offset, rela->r_offset);
    ELF_Put32(gl, offset + 4, rela->r_info);
    if (type == SHT_RELA) {
        ELF_Put32(gl, offset + 8, rela->r_addend);
    }
}
#endif

void ELF_AddReloc(UInt8 type, ELFSymbol* at, UInt32 offset, ELFSymbol* to, SInt32 addend) {
    ELFSection* relsection;
    ELFReloc* reloc;

    relsection = elf_sections[at->sym.st_shndx]->relsection;
    reloc = galloc(sizeof(ELFReloc));
    reloc->next = NULL;
    reloc->symbol = to;
    reloc->rela.r_offset = at->sym.st_value + offset;
    reloc->rela.r_info = type;
    reloc->rela.r_addend = addend;
    *relsection->reltail = reloc;
    relsection->reltail = &reloc->next;
}

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
void ELF_BuildSymtab(void) {
    ELFSymbol* sym;
    SInt32 index;

    elf_symtab->shdr.sh_link = elf_strtab->index;
    index = 1;
    elf_strtab->shdr.sh_size += 1;
    AppendGListData(&elf_strtab->data, "", 1);
    for (sym = elf_symbols; sym; sym = sym->next) {
        sym->sym.st_name = ELF_AddString(elf_strtab, sym->name);
    }

    ELF_WriteSymEntry(elf_symtab, &elf_nullsym);
    for (sym = elf_symbols; sym; sym = sym->next) {
        if ((sym->sym.st_info >> 4) == 0) { // STB_LOCAL first, as ELF requires
            sym->index = index++;
            ELF_WriteSymEntry(elf_symtab, &sym->sym);
        }
    }
    elf_symtab->shdr.sh_info = index;
    for (sym = elf_symbols; sym; sym = sym->next) {
        if ((sym->sym.st_info >> 4) != 0) {
            sym->index = index++;
            ELF_WriteSymEntry(elf_symtab, &sym->sym);
        }
    }
}

static void ELF_WriteSymEntry(ELFSection* section, Elf32_Sym* sym) {
    GList* gl;
    SInt32 offset;
    UInt8* p;

    gl = &section->data;
    offset = gl->size;
    section->shdr.sh_size += sizeof(Elf32_Sym);
    AppendGListNoData(gl, sizeof(Elf32_Sym));
    p = (UInt8*)&(*gl->data)[offset];
    PUT32(p, sym->st_name);
    p = (UInt8*)&(*gl->data)[offset + 4];
    PUT32(p, sym->st_value);
    p = (UInt8*)&(*gl->data)[offset + 8];
    PUT32(p, sym->st_size);
    (*gl->data)[offset + 12] = sym->st_info;
    (*gl->data)[offset + 13] = sym->st_other;
    p = (UInt8*)&(*gl->data)[offset + 14];
    PUT16(p, sym->st_shndx);
}
#else
void ELF_BuildSymtab(void) {
    ELFSymbol* sym;
    SInt32 index;

    index = 1;
    elf_symtab->shdr.sh_link = elf_strtab->index;
    ELF_AppendString(elf_strtab, "");
    for (sym = elf_symbols; sym; sym = sym->next) {
        sym->sym.st_name = ELF_AppendString(elf_strtab, sym->name);
    }

    ELF_WriteSymEntry(elf_symtab, &elf_nullsym);
    for (sym = elf_symbols; sym; sym = sym->next) {
        if ((sym->sym.st_info >> 4) == 0) {
            sym->index = index++;
            ELF_WriteSymEntry(elf_symtab, &sym->sym);
        }
    }
    elf_symtab->shdr.sh_info = index;
    for (sym = elf_symbols; sym; sym = sym->next) {
        if ((sym->sym.st_info >> 4) != 0) {
            sym->index = index++;
            ELF_WriteSymEntry(elf_symtab, &sym->sym);
        }
    }
}

static void ELF_WriteSymEntry(ELFSection* section, Elf32_Sym* sym) {
    GList* gl;
    SInt32 offset;

    gl = &section->data;
    offset = gl->size;
    section->shdr.sh_size += sizeof(Elf32_Sym);
    AppendGListNoData(gl, sizeof(Elf32_Sym));
    ELF_Put32(gl, offset, sym->st_name);
    ELF_Put32(gl, offset + 4, sym->st_value);
    ELF_Put32(gl, offset + 8, sym->st_size);
    ELF_Put8(gl, offset + 12, sym->st_info);
    ELF_Put8(gl, offset + 13, sym->st_other);
    ELF_Put16(gl, offset + 14, sym->st_shndx);
}
#endif

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
ELFSymbol* ELF_NewSymbol(
    char* name, UInt16 shndx, UInt8 bind, UInt8 type, UInt32 size, void* data, UInt32 align
) {
#else
ELFSymbol* ELF_NewSymbol(
    char* name, UInt16 shndx, UInt8 bind, UInt8 type, UInt32 size, void* data, UInt32 align
) {
#endif
    ELFSymbol* sym;

    sym = galloc(sizeof(ELFSymbol));
    memclrw(sym, sizeof(ELFSymbol));
    sym->name = name;
    sym->sym.st_shndx = 0;
    sym->sym.st_info = 0x10; // STB_GLOBAL, STT_NOTYPE
    sym->sym.st_size = 0;
    sym->sym.st_value = 0;
    *elf_symtail = sym;
    elf_symtail = &sym->next;
    ELF_DefineSymbol(sym, shndx, bind, type, size, data, align);
    return sym;
}

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -2 // b119 asserts
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
void ELF_DefineSymbol(
    ELFSymbol* sym, UInt16 shndx, UInt8 bind, UInt8 type, UInt32 size, void* data, UInt32 align
) {
#else
void ELF_DefineSymbol(
    ELFSymbol* sym, UInt16 shndx, UInt8 bind, UInt8 type, UInt32 size, void* data, UInt32 align
) {
#endif
    ELFSection* section;
    UInt32 misalign;
    UInt32 offset;

    CError_ASSERT(470, sym->sym.st_shndx == 0);
    CError_ASSERT(474, shndx < 0xFF00);
    sym->sym.st_shndx = shndx;
    sym->sym.st_info = (bind << 4) + (type & 0xF);
    sym->sym.st_size = size;
    section = elf_sections[shndx];

#if MWCCPS2 // b210 (0x540B30) tests the alignment signed
    if ((SInt32)align > 1 && (misalign = section->shdr.sh_size & (align - 1))) {
#else
    if (align > 1 && (misalign = section->shdr.sh_size & (align - 1))) {
#endif
        if (section->shdr.sh_type != SHT_NOBITS) {
            AppendGListData(&section->data, elf_zeros, align - misalign);
        }
        section->shdr.sh_size += align - misalign;
    }
    if (align > section->shdr.sh_addralign) {
        section->shdr.sh_addralign = align;
    }

    if (section->shdr.sh_type == SHT_NOBITS) {
        sym->sym.st_value = section->shdr.sh_size;
        section->shdr.sh_size += size;
    } else if (data) {
        offset = section->shdr.sh_size;
        section->shdr.sh_size += size;
        AppendGListData(&section->data, data, size);
        sym->sym.st_value = offset;
    } else {
        offset = section->shdr.sh_size;
        section->shdr.sh_size += size;
        while (size > sizeof(elf_zeros)) {
            AppendGListData(&section->data, elf_zeros, sizeof(elf_zeros));
            size -= sizeof(elf_zeros);
        }
        AppendGListData(&section->data, elf_zeros, size);
        sym->sym.st_value = offset;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
ELFSymbol* ELF_NewUndefinedSymbol(
    char* name, UInt16 shndx, UInt8 bind, UInt8 type, UInt32 size, UInt32 value
) {
#else
ELFSymbol* ELF_NewUndefinedSymbol(
    char* name, UInt16 shndx, UInt8 bind, UInt8 type, UInt32 size, UInt32 value
) {
#endif
    ELFSymbol* sym;

    sym = galloc(sizeof(ELFSymbol));
    memclrw(sym, sizeof(ELFSymbol));
    sym->name = name;
    sym->sym.st_shndx = shndx;
    sym->sym.st_info = (bind << 4) + (type & 0xF);
    sym->sym.st_size = size;
    sym->sym.st_value = value;
    *elf_symtail = sym;
    elf_symtail = &sym->next;
    return sym;
}

SInt32 ELF_AddString(ELFSection* section, char* str) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    SInt32 len;
    SInt32 offset;

    len = strlen(str) + 1;
    offset = section->shdr.sh_size;
    section->shdr.sh_size += len;
    AppendGListData(&section->data, str, len);
    return offset;
#else
    return ELF_AppendString(section, str);
#endif
}

void ELF_SetRelSection(ELFSection* section, ELFSection* relsection) {
    section->relsection = relsection;
    relsection->shdr.sh_info = section->index;
    relsection->shdr.sh_link = elf_symtab->index;
}

ELFSection* ELF_NewSection(char* name, SInt32 type, SInt32 flags) {
    ELFSection* section;
    ELFSection** old;
    int i;

    if (elf_ehdr.e_shnum == elf_sectioncapacity) {
        old = elf_sections;
        elf_sections = galloc((elf_sectioncapacity + 0x400) * sizeof(ELFSection*));
        for (i = 0; i < elf_sectioncapacity; i++) {
            elf_sections[i] = old[i];
        }
        elf_sectioncapacity += 0x400;
    }

    section = galloc(sizeof(ELFSection));
    memclrw(section, sizeof(ELFSection));
    section->name = name;
    section->index = elf_ehdr.e_shnum;
    section->reltail = &section->relocs;
    section->shdr.sh_type = type;
    section->shdr.sh_flags = flags;
    if (InitGList(&section->data, 0x200)) {
        CError_NoMem();
    }
    if (type == SHT_RELA) {
        section->shdr.sh_entsize = sizeof(Elf32_Rela);
    } else if (type == SHT_REL) {
        section->shdr.sh_entsize = 8;
    } else if (type == SHT_SYMTAB) {
        section->shdr.sh_entsize = sizeof(Elf32_Sym);
    }
    elf_sections[section->index] = section;
    elf_ehdr.e_shnum++;
    return section;
}

// ---------------------------------------------------------------------------
// Writing the object file (0x5302D0..0x5309D0, before the functions above in
// the link).

// Code, initialized and uninitialized data sizes, for the IDE's statistics.
void func_005302D0(SInt32* codesize, SInt32* idatasize, SInt32* udatasize) {
    int i;
    ELFSection* section;

    *codesize = 0;
    *idatasize = 0;
    *udatasize = 0;
    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        section = elf_sections[i];
        if (section->shdr.sh_flags & 4) {
            *codesize += section->shdr.sh_size;
        } else if (section->shdr.sh_type == SHT_NOBITS && (section->shdr.sh_flags & 2)) {
            *udatasize += section->shdr.sh_size;
        } else if (section->shdr.sh_type == SHT_PROGBITS && (section->shdr.sh_flags & 2)) {
            *idatasize += section->shdr.sh_size;
        }
    }
}

void func_00530360(void) {
    int i;

    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        FreeGList(&elf_sections[i]->data);
    }
}

// The ELF header, over the space reserved at the start of the file.
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
void func_00530600(GList* gl, Elf32_Ehdr* ehdr) {
    int i;
    UInt8* p;

    for (i = 0; i < 16; i++) {
        (*gl->data)[i] = ehdr->e_ident[i];
    }
    p = (UInt8*)*gl->data + 0x10;
    PUT16(p, ehdr->e_type);
    p = (UInt8*)*gl->data + 0x12;
    PUT16(p, ehdr->e_machine);
    p = (UInt8*)*gl->data + 0x14;
    PUT32(p, ehdr->e_version);
    p = (UInt8*)*gl->data + 0x18;
    PUT32(p, ehdr->e_entry);
    p = (UInt8*)*gl->data + 0x1C;
    PUT32(p, ehdr->e_phoff);
    p = (UInt8*)*gl->data + 0x20;
    PUT32(p, ehdr->e_shoff);
    p = (UInt8*)*gl->data + 0x24;
    PUT32(p, ehdr->e_flags);
    p = (UInt8*)*gl->data + 0x28;
    PUT16(p, ehdr->e_ehsize);
    p = (UInt8*)*gl->data + 0x2A;
    PUT16(p, ehdr->e_phentsize);
    p = (UInt8*)*gl->data + 0x2C;
    PUT16(p, ehdr->e_phnum);
    p = (UInt8*)*gl->data + 0x2E;
    PUT16(p, ehdr->e_shentsize);
    p = (UInt8*)*gl->data + 0x30;
    PUT16(p, ehdr->e_shnum);
    p = (UInt8*)*gl->data + 0x32;
    PUT16(p, ehdr->e_shstrndx);
}

// The file: section contents (16-aligned), section headers, ELF header.
void func_005303A0(GList* gl) {
    int i;
    ELFSection* section;
    SInt32 len;
    SInt32 offset;

    ELF_BuildSymtab();
    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        section = elf_sections[i];
        if (section->shdr.sh_type == SHT_REL || section->shdr.sh_type == SHT_RELA) {
            ELF_WriteRelocs(section);
        }
    }
    elf_ehdr.e_shstrndx = elf_shstrtab->index;
    elf_shstrtab->shdr.sh_size += 1;
    AppendGListData(&elf_shstrtab->data, "", 1);
    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        section = elf_sections[i];
        len = strlen(section->name) + 1;
        offset = elf_shstrtab->shdr.sh_size;
        elf_shstrtab->shdr.sh_size += len;
        AppendGListData(&elf_shstrtab->data, section->name, len);
        elf_sections[i]->shdr.sh_name = offset;
    }

    AppendGListNoData(gl, sizeof(Elf32_Ehdr));
    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        section = elf_sections[i];
        if (gl->size & 0xF) {
            AppendGListData(gl, elf_zeros, 16 - (gl->size & 0xF));
        }
        offset = gl->size;
        if (section->shdr.sh_type != SHT_NOBITS) {
            LockGList(&section->data);
            AppendGListData(gl, *section->data.data, section->data.size);
            UnlockGList(&section->data);
            FreeGList(&section->data);
        }
        elf_sections[i]->shdr.sh_offset = offset;
    }
    if (gl->size & 0xF) {
        AppendGListData(gl, elf_zeros, 16 - (gl->size & 0xF));
    }
    elf_ehdr.e_shoff = gl->size;
    for (i = 0; i < elf_ehdr.e_shnum; i++) {
        ELF_WriteShdr(gl, &elf_sections[i]->shdr);
    }
    func_00530600(gl, &elf_ehdr);
    ShrinkGList(gl);
}
#else
void func_00530600(GList* gl, Elf32_Ehdr* ehdr) {
    int i;

    for (i = 0; i < 16; i++) {
        ELF_Put8(gl, i, ehdr->e_ident[i]);
    }
    ELF_Put16(gl, 0x10, ehdr->e_type);
    ELF_Put16(gl, 0x12, ehdr->e_machine);
    ELF_Put32(gl, 0x14, ehdr->e_version);
    ELF_Put32(gl, 0x18, ehdr->e_entry);
    ELF_Put32(gl, 0x1C, ehdr->e_phoff);
    ELF_Put32(gl, 0x20, ehdr->e_shoff);
    ELF_Put32(gl, 0x24, ehdr->e_flags);
    ELF_Put16(gl, 0x28, ehdr->e_ehsize);
    ELF_Put16(gl, 0x2A, ehdr->e_phentsize);
    ELF_Put16(gl, 0x2C, ehdr->e_phnum);
    ELF_Put16(gl, 0x2E, ehdr->e_shentsize);
    ELF_Put16(gl, 0x30, ehdr->e_shnum);
    ELF_Put16(gl, 0x32, ehdr->e_shstrndx);
}

void func_005303A0(GList* gl) {
    int i;
    ELFSection* section;
    SInt32 offset;

    ELF_BuildSymtab();
    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        if (elf_sections[i]->shdr.sh_type == SHT_REL || elf_sections[i]->shdr.sh_type == SHT_RELA) {
            ELF_WriteRelocs(elf_sections[i]);
        }
    }
    elf_ehdr.e_shstrndx = elf_shstrtab->index;
    ELF_AppendString(elf_shstrtab, "");
    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        section = elf_sections[i];
        elf_sections[i]->shdr.sh_name = ELF_AppendString(elf_shstrtab, section->name);
    }

    AppendGListNoData(gl, sizeof(Elf32_Ehdr));
    for (i = 1; i < elf_ehdr.e_shnum; i++) {
        section = elf_sections[i];
        if (gl->size & 0xF) {
            AppendGListData(gl, elf_zeros, 16 - (gl->size & 0xF));
        }
        offset = gl->size;
        if (section->shdr.sh_type != SHT_NOBITS) {
            LockGList(&section->data);
            AppendGListData(gl, *section->data.data, section->data.size);
            UnlockGList(&section->data);
            FreeGList(&section->data);
        }
        elf_sections[i]->shdr.sh_offset = offset;
    }
    if (gl->size & 0xF) {
        AppendGListData(gl, elf_zeros, 16 - (gl->size & 0xF));
    }
    elf_ehdr.e_shoff = gl->size;
    for (i = 0; i < elf_ehdr.e_shnum; i++) {
        ELF_WriteShdr(gl, &elf_sections[i]->shdr);
    }
    func_00530600(gl, &elf_ehdr);
    ShrinkGList(gl);
}
#endif

// 0x531420: store a halfword at offset in a section's data
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
void func_00531420(ELFSection* section, SInt32 offset, UInt16 value) {
    UInt8* p = (UInt8*)*section->data.data + offset;
    PUT16(p, value);
}

// 0x531460: store a word at offset in a section's data
void func_00531460(ELFSection* section, SInt32 offset, UInt32 value) {
    UInt8* p = (UInt8*)*section->data.data + offset;
    PUT32(p, value);
}
#else
void func_00531420(ELFSection* section, SInt32 offset, UInt16 value) {
    ELF_Put16(&section->data, offset, value);
}

void func_00531460(ELFSection* section, SInt32 offset, UInt32 value) {
    ELF_Put32(&section->data, offset, value);
}
#endif

// 0x5314F0: append a byte; its offset
SInt32 func_005314F0(ELFSection* section, UInt8 value) {
    SInt32 offset = section->shdr.sh_size++;
    AppendGListNoData(&section->data, 1);
    (*section->data.data)[offset] = value;
    return offset;
}

// 0x531520: append a halfword; its offset
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
SInt32 func_00531520(ELFSection* section, UInt16 value) {
    SInt32 offset = section->shdr.sh_size;
    UInt8* p;

    section->shdr.sh_size += 2;
    AppendGListNoData(&section->data, 2);
    p = (UInt8*)*section->data.data + offset;
    PUT16(p, value);
    return offset;
}

// 0x531580: append a word; its offset
SInt32 func_00531580(ELFSection* section, UInt32 value) {
    SInt32 offset = section->shdr.sh_size;
    UInt8* p;

    section->shdr.sh_size += 4;
    AppendGListNoData(&section->data, 4);
    p = (UInt8*)*section->data.data + offset;
    PUT32(p, value);
    return offset;
}
#else
SInt32 func_00531520(ELFSection* section, UInt16 value) {
    SInt32 offset = section->shdr.sh_size;

    section->shdr.sh_size += 2;
    AppendGListNoData(&section->data, 2);
    ELF_Put16(&section->data, offset, value);
    return offset;
}

SInt32 func_00531580(ELFSection* section, UInt32 value) {
    SInt32 offset = section->shdr.sh_size;

    section->shdr.sh_size += 4;
    AppendGListNoData(&section->data, 4);
    ELF_Put32(&section->data, offset, value);
    return offset;
}
#endif

// 0x5302C0: the section with this index
ELFSection* func_005302C0(UInt16 index) {
    return elf_sections[index];
}
