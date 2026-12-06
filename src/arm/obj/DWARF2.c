#include "compiler/mwcc_core.h"
#include "compiler/CError.h"
#include "psp/ELFgen.h"
#include "arm/ObjGen.h"
#include "arm/PCode.h"
#include <string.h>
#include "compiler/CABI.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CMangler.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/types.h"
#include "compiler/tokens.h"
#include "arm/CPreprocessor.h"
#include "arm/CMiddleLayer.h"
#include "arm/DWARF2.h"
#include "arm/EnodeInfoHandler.h"
#include "driver/COSToolsCLT.h"

// mwccarm b137 DWARF2.c (0x554BC0..0x559000): the DWARF 2 debugging information of the ARM
// object file (.debug_info, .debug_abbrev, .debug_line, .debug_pubnames), and the table of
// interned source positions the code generator keeps for it. Functions are in link order.
//
// Entry points: ObjGen calls the setup (0x558950), a data object's entry (0x5587E0), a function's
// entry (0x558340) and the finish (0x558D00). Every entry is made first (a list per scope: the
// compile unit's, and one per function), then written at the finish: its abbreviation is found
// or made as its attributes are written, each reference to another entry is a relocation against
// a symbol made for that entry (".dwarf_type.", ".dwarf_typedef.", ".dwarf."), and each function
// gets its own line program (".dwarf_line.").

// an interned source position (TStreamPos): one per distinct position, so positions compare by
// address
typedef struct DWARF2PosEntry {
    struct DWARF2PosEntry* next;
    TStreamPos* pos;
} DWARF2PosEntry;

#define DWARF2_POS_BUCKETS 997

static DWARF2PosEntry* dwarf2_postable[DWARF2_POS_BUCKETS]; // 0x6282D0

static TStreamPos dwarf2_lastpos; // 0x63A838: the last position the line program saw
extern void sourcetext_setpos(TStreamPos* pos, struct PrepFile* file, SInt32 line);

// 0x554BC0
void DWARF2_InitPositions(void) {
    int i;

    for (i = 0; i < DWARF2_POS_BUCKETS; i++) {
        dwarf2_postable[i] = NULL;
    }
    sourcetext_setpos(&dwarf2_lastpos, NULL, -1);
}

// 0x554C70
static UInt32 DWARF2_HashPosition(TStreamPos* pos) {
    return (UInt32)pos->tokenoffset % DWARF2_POS_BUCKETS;
}

// 0x554CA0: the interned copy of a source position
TStreamPos* DWARF2_InternPosition(TStreamPos* pos) {
    UInt32 hash;
    DWARF2PosEntry* entry;
    TStreamPos* p;

    hash = DWARF2_HashPosition(pos);
    for (entry = dwarf2_postable[hash]; entry; entry = entry->next) {
        if (entry->pos->tokenfile == pos->tokenfile &&
            entry->pos->tokenoffset == pos->tokenoffset) {
            return entry->pos;
        }
    }
    p = galloc(sizeof(TStreamPos));
    *p = *pos;
    entry = galloc(sizeof(DWARF2PosEntry));
    memclrw(entry, sizeof(DWARF2PosEntry));
    entry->next = dwarf2_postable[hash];
    dwarf2_postable[hash] = entry;
    entry->pos = p;
    return p;
}

struct DWARF2Type;

#pragma pack(push, 2)

// a line of a function's line table (0xC bytes)
typedef struct DWARF2Line {
    TStreamPos* pos;
    SInt32 offset; // the code offset
    UInt32 flags; // bit 0: a statement (557EF0 also reads bit 2, which is never set)
} DWARF2Line;

// a debugging information entry (0x68 bytes); what follows the tag depends on it. The b137
// offsets of the fields are noted; "pos" fields are the offsets in .debug_info where a
// reference or an address goes, relocated at the finish.
typedef struct DWARF2Die {
    struct DWARF2Die* next;
    struct DWARF2Die* prev;
    SInt32 offset; // +0x08: its offset in .debug_info, once written
    SInt32 size; // +0x0C: its size, once written
    UInt8 unk10[4];
    UInt16 tag; // +0x14
    union {
        struct { // DW_TAG_array_type
            struct DWARF2Type* type; // +0x16
            SInt32 typepos; // +0x1A
            SInt32 size; // +0x1E
            struct DWARF2Die* end; // +0x22
            ELFSymbol* sym; // +0x26
        } array;
        struct { // DW_TAG_subrange_type
            SInt32 upper; // +0x16
        } subrange;
        struct { // DW_TAG_enumeration_type
            HashNameNode* name; // +0x16
            SInt32 size; // +0x1A
            struct DWARF2Die* end; // +0x1E
            ELFSymbol* sym; // +0x22
        } enumtype;
        struct { // DW_TAG_enumerator
            HashNameNode* name; // +0x16
            SInt32 value; // +0x1A
        } enumerator;
        struct { // DW_TAG_class_type, DW_TAG_structure_type, DW_TAG_union_type
            HashNameNode* name; // +0x16
            HashNameNode* mangled; // +0x1A
            UInt8 anonymous; // +0x1E
            SInt32 size; // +0x20
            struct DWARF2Die* end; // +0x24
            struct DWARF2Die* typedef_; // +0x28: its first typedef
            ELFSymbol* sym; // +0x2C
        } structure;
        struct { // DW_TAG_member
            HashNameNode* name; // +0x16
            struct DWARF2Type* type; // +0x1A
            struct DWARF2Type* bftype; // +0x1E: a bitfield's base type
            SInt32 typepos; // +0x22
            UInt16 access; // +0x26
            SInt32 offset; // +0x28
            UInt16 bytesize; // +0x2C
            UInt16 bitsize; // +0x2E
            UInt16 bitoffset; // +0x30
            UInt8 flag32; // +0x32
        } member;
        struct { // DW_TAG_inheritance
            struct DWARF2Type* type; // +0x16
            SInt32 typepos; // +0x1A
            SInt32 offset; // +0x1E
            UInt16 access; // +0x22
            UInt16 virtuality; // +0x24
        } inheritance;
        struct { // DW_TAG_base_type
            HashNameNode* name; // +0x16
            SInt32 encoding; // +0x1A
            SInt32 size; // +0x1E
            struct DWARF2Die* typedef_; // +0x22
            ELFSymbol* sym; // +0x26
        } base;
        struct { // DW_TAG_typedef
            HashNameNode* name; // +0x16
            SInt32 typepos; // +0x1A
            struct DWARF2Type* type; // +0x1E
            ELFSymbol* sym; // +0x22
        } typedef_;
        struct { // DW_TAG_pointer_type
            struct DWARF2Type* type; // +0x16
            SInt32 typepos; // +0x1A
            ELFSymbol* sym; // +0x1E
        } pointer;
        struct { // DW_TAG_ptr_to_member_type
            void* unk16;
            struct DWARF2Type* type; // +0x1A
            SInt32 typepos; // +0x1E
            SInt32 containingpos; // +0x22
            ELFSymbol* sym; // +0x26
        } ptrmember;
        struct { // DW_TAG_subroutine_type
            struct DWARF2Type* type; // +0x16
            SInt32 typepos; // +0x1A
            ELFSymbol* sym; // +0x1E
            struct DWARF2Die* end; // +0x22
        } subroutine;
        struct { // DW_TAG_variable, DW_TAG_formal_parameter
            HashNameNode* name; // +0x16
            HashNameNode* linkname; // +0x1A
            struct DWARF2Type* type; // +0x1E
            SInt32 typepos; // +0x22
            UInt16 location; // +0x26: 0 a register, 1 a register pair, 3 a base register and
            // offset, 4 an address
            UInt8 unk28[0xC];
            UInt16 basereg; // +0x34: or the register
            UInt16 reghi; // +0x36: a register pair's second
            SInt32 offset; // +0x38
            SInt32 reloctype; // +0x3C
            ELFSymbol* sym; // +0x40
            UInt8 unk44[4];
            TStreamPos pos; // +0x48
            UInt8 local; // +0x54: a function's
            UInt8 subrparam; // +0x55: a subroutine type's parameter
            struct DWARF2Die* func; // +0x56
            UInt8 external; // +0x5A: 0 internal, 1 external, 0xD weak (implicit), 0xE weak
        } variable;
        struct { // DW_TAG_subprogram
            HashNameNode* name; // +0x16
            HashNameNode* linkname; // +0x1A
            struct DWARF2Type* type; // +0x1E
            SInt32 typepos; // +0x22
            ELFSymbol* sym; // +0x26
            UInt8 unk2A[4];
            SInt32 size; // +0x2E
            UInt8 unk32[4];
            UInt16 virtuality; // +0x36: a member function's
            UInt8 member; // +0x38
            HashNameNode* file; // +0x3A
            SInt32 lowpos; // +0x3E
            SInt32 highpos; // +0x42
            SInt32 line; // +0x46
            struct DWARF2Die* nextfunc; // +0x4A: the next function's entry (DWARF2_Finish)
            SInt32 siblingpos; // +0x4E: where its sibling's offset goes
            UInt8 unk52[8];
            UInt32 nlines; // +0x5A
            DWARF2Line* lines; // +0x5E
            struct DWARF2Die* end; // +0x62
            UInt8 external; // +0x66
        } subprogram;
        struct { // DW_TAG_lexical_block
            ELFSymbol* sym; // +0x16
            SInt32 lowpos; // +0x1A
            SInt32 highpos; // +0x1E
            SInt32 siblingpos; // +0x22
            SInt32 lowpc; // +0x26
            SInt32 highpc; // +0x2A
            struct DWARF2Die* sibling; // +0x2E
            UInt8 haschildren; // +0x32
        } block;
        struct { // DW_TAG_compile_unit
            SInt32 stmtlistpos; // +0x16: where the line table's offset goes
            SInt32 lowpcpos; // +0x1A: where the first function's address goes
            SInt32 highpcpos; // +0x1E: where the end of the last one's goes
            SInt32 macinfopos; // +0x22
            UInt8 unk26[0xC];
            HashNameNode* name; // +0x32: the main file
            HashNameNode* compdir; // +0x36: its directory
            struct DWARF2Die* lastfunc; // +0x3A
        } compileunit;
    } u;
} DWARF2Die;

// a scope the entries are made in: the compile unit, a function (0x12 bytes)
typedef struct DWARF2Scope {
    struct DWARF2Scope* next;
    DWARF2Die* first;
    DWARF2Die* last;
    UInt16 kind; // +0xC: 1 the compile unit, 2 a function
    HashNameNode* srcfile; // +0xE
} DWARF2Scope;

// a type the entries name, once (0xE bytes)
typedef struct DWARF2Type {
    struct DWARF2Type* next;
    Type* type;
    DWARF2Die* die; // +8: its entry
    UInt8 written; // +0xC: its entry is made
} DWARF2Type;

// a global typedef of the type being looked for (0xA bytes)
typedef struct DWARF2Global {
    HashNameNode* name;
    UInt8 done; // +4: its entry is made
    struct DWARF2Global* next; // +6
} DWARF2Global;

// an attribute of an abbreviation
typedef struct DWARF2Attr {
    SInt32 attr;
    SInt32 form;
} DWARF2Attr;

// an abbreviation (0x16 bytes)
typedef struct DWARF2Abbrev {
    SInt32 code;
    SInt32 tag; // +4
    UInt8 children; // +8
    SInt32 nattrs; // +0xA
    DWARF2Attr* attrs; // +0xE
    struct DWARF2Abbrev* next; // +0x12
} DWARF2Abbrev;

#define DWARF2_ABBREV_BUCKETS 37
#define DWARF2_MAX_ATTRS 0x50

// a directory of the line table (0xC bytes)
typedef struct DWARF2Dir {
    HashNameNode* name;
    struct DWARF2Dir* next;
    SInt32 index; // +8
} DWARF2Dir;

// a file of the line table (0x18 bytes)
typedef struct DWARF2File {
    HashNameNode* name;
    struct DWARF2File* next;
    SInt32 mtime; // +8
    SInt32 length; // +0xC
    SInt32 index; // +0x10
    SInt32 dir; // +0x14
} DWARF2File;

// a line's first and last code offsets in the function (0x10 bytes)
typedef struct DWARF2LineRange {
    struct DWARF2LineRange* next;
    SInt32 line; // +4
    SInt32 first; // +8
    SInt32 last; // +0xC
} DWARF2LineRange;

// the abbreviation of the entry being written, with room for its attributes (0x296 bytes)
typedef struct DWARF2CurAbbrev {
    SInt32 code;
    SInt32 tag; // +4
    UInt8 children; // +8
    SInt32 nattrs; // +0xA
    DWARF2Attr* attrs; // +0xE: buf
    struct DWARF2Abbrev* next; // +0x12
    DWARF2Attr buf[DWARF2_MAX_ATTRS]; // +0x16
} DWARF2CurAbbrev;

#pragma pack(pop)

static char dwarf2_basename[0x400]; // 0x629268
static char dwarf2_dirname[0x400]; // 0x629668
static SInt32 dwarf2_unpositioned; // 0x629A68: instructions without a new position
static DWARF2LineRange* dwarf2_lineranges[0x200]; // 0x629A74
static SInt32 dwarf2_lineheader; // 0x62A274: where the line table's length goes
static SInt32 dwarf2_defaultstmt; // 0x62A278
static SInt32 dwarf2_lineaddr; // 0x62A27C: the line program's address (in halfwords)
static SInt32 dwarf2_linefile; // 0x62A280
static SInt32 dwarf2_lineline; // 0x62A284
static SInt32 dwarf2_linecolumn; // 0x62A288: a column is to be set
static SInt32 dwarf2_linestmt; // 0x62A28C
static SInt32 dwarf2_lineblock; // 0x62A290
static SInt32 dwarf2_linex294; // 0x62A294
static DWARF2Abbrev* dwarf2_abbrevs[DWARF2_ABBREV_BUCKETS]; // 0x62A298
static DWARF2CurAbbrev dwarf2_curabbrev; // 0x62A32C: the abbreviation of the entry being written
static SInt32 dwarf2_nextabbrev; // 0x62A5C2
static SInt32 dwarf2_x5c6; // 0x62A5C6
static ELFSection* dwarf2_abbrev; // 0x62A5CA
static ELFSection* dwarf2_pubnames; // 0x62A5CE
static ELFSection* dwarf2_aranges; // 0x62A5D2
static ELFSection* dwarf2_loc; // 0x62A5D6
static ELFSection* dwarf2_macinfo; // 0x62A5DA
static ELFSection* dwarf2_relframe; // 0x62A5DE
static ELFSection* dwarf2_frame; // 0x62A5E2
static ELFSection* dwarf2_relline; // 0x62A5E6
static ELFSection* dwarf2_linesec; // 0x62A5EA
static ELFSection* dwarf2_relloc; // 0x62A5EE
static ELFSection* dwarf2_relinfo; // 0x62A5F2
static ELFSection* dwarf2_info; // 0x62A5F6
static DWARF2Type* dwarf2_lasttype; // 0x62A5FA
static DWARF2Type* dwarf2_types; // 0x62A5FE
DWARF2Scope* dwarf2_cuscope; // 0x62A606: the compile unit's scope
DWARF2Scope* dwarf2_scope; // 0x62A60A: the scope entries are made in
DWARF2Scope* dwarf2_lastscope; // 0x62A60E
DWARF2Scope* dwarf2_scopes; // 0x62A612
static SInt32 dwarf2_x616; // 0x62A616
static DWARF2Global* dwarf2_globals; // 0x62A61A
static DWARF2Global* dwarf2_lastglobal; // 0x62A61E
static ObjectList* dwarf2_statics; // 0x62A622: the function's static locals (nothing sets it)
static Type* dwarf2_globaltype; // 0x63A7A0

static DWARF2Die* dwarf2_cu; // 0x63A6D0: the compile unit's entry
static ELFSymbol* dwarf2_infosym; // 0x63A82C: .debug_info's section symbol
static ELFSymbol* dwarf2_linesym; // 0x63A320: .debug_line's
static ELFSymbol* dwarf2_framesym; // 0x63A7E8: .debug_frame's
static ELFSymbol* dwarf2_abbrevsym; // 0x63CCFC: .debug_abbrev's
static DWARF2Dir* dwarf2_dirs; // 0x63A274
static DWARF2Dir* dwarf2_lastdir; // 0x63CD10
static SInt32 dwarf2_ndirs; // 0x63A834
static DWARF2File* dwarf2_files; // 0x63BAE8
static DWARF2File* dwarf2_lastfile; // 0x63CCF8
static SInt32 dwarf2_nfiles; // 0x63CF84
static DWARF2Die* dwarf2_firstfunc; // 0x63BAE4
static DWARF2Die* dwarf2_lastfunc; // 0x63AA90

static const Boolean dwarf2_rela = 1; // 0x5EF29F: relocations carry the addend in the data too

extern void NameHashExportReset(void); // CompilerTools.c
extern HashNameNode* objgen_srcfile; // ObjGen.c
extern SInt32 frame_pointer; // StackFrame.c
extern int is_register_variable(Object* obj); // CodeGenExprs.c
extern int Exceptions_IsSavedRegisterLocal(Object* obj); // Exceptions.c
extern SInt32 b137_data_0063CF8C; // the incoming arguments' base
extern SInt32 b137_data_0063A278; // the locals' base
extern SInt32 b137_data_0063A17C; // the size of the area between (outgoing arguments, spills)
extern void b137_func_00444650(
    void (*func)(NameSpace* nspace, HashNameNode* name, Type* type, UInt32 qual)
); // CParser.c: every type name
extern Boolean b137_func_004D4570(TStreamPos* a, TStreamPos* b); // CPrepLexer.c: the same position
int DWARF2_IsRegisterPair(Object* obj);

// 0x554D30: a new entry, the last of the current scope's
DWARF2Die* DWARF2_NewDie(int tag) {
    DWARF2Die* die;

    CError_ASSERT(544, tag > 0);
    die = galloc(sizeof(DWARF2Die));
    memclrw(die, sizeof(DWARF2Die));
    die->tag = tag;
    if (dwarf2_scope->last) {
        dwarf2_scope->last->next = die;
        die->prev = dwarf2_scope->last;
        dwarf2_scope->last = die;
    } else {
        dwarf2_scope->last = die;
        dwarf2_scope->first = dwarf2_scope->last;
    }
    dwarf2_scope->last = die;
    return dwarf2_scope->last;
}

// 0x554DB0: a new scope, after the others
void DWARF2_NewScope(int kind) {
    DWARF2Scope* scope;

    scope = galloc(sizeof(DWARF2Scope));
    memclrw(scope, sizeof(DWARF2Scope));
    scope->kind = kind;
    scope->srcfile = objgen_srcfile;
    if (dwarf2_lastscope) {
        dwarf2_lastscope->next = scope;
    } else {
        dwarf2_scopes = scope;
    }
    dwarf2_lastscope = scope;
}

// 0x554E00: a type's record, and those of the types it names
DWARF2Type* DWARF2_GetType(Type* type) {
    DWARF2Type* t;
    StructMember* member;
    ClassList* base;
    ObjMemberVar* ivar;
    FuncArg* arg;

    for (t = dwarf2_types; t; t = t->next) {
        if (t->type == type) {
            return t;
        }
    }
    t = galloc(sizeof(DWARF2Type));
    memclrw(t, sizeof(DWARF2Type));
    if (dwarf2_lasttype) {
        dwarf2_lasttype->next = t;
    } else {
        dwarf2_types = t;
    }
    dwarf2_lasttype = t;
    t->type = type;
    t->written = 0;
    t->die = NULL;
    switch (type->type) {
        case TYPEARRAY:
            DWARF2_GetType(TYPE_POINTER(type)->target);
            break;
        case TYPEPOINTER:
            DWARF2_GetType(TYPE_POINTER(type)->target);
            break;
        case TYPESTRUCT:
            for (member = TYPE_STRUCT(type)->members; member; member = member->next) {
                DWARF2_GetType(member->type);
            }
            break;
        case TYPECLASS:
            for (base = TYPE_CLASS(type)->bases; base; base = base->next) {
                DWARF2_GetType(TYPE(base->base));
            }
            for (ivar = TYPE_CLASS(type)->ivars; ivar; ivar = ivar->next) {
                DWARF2_GetType(ivar->type);
            }
            break;
        case TYPEFUNC:
            DWARF2_GetType(TYPE_FUNC(type)->functype);
            for (arg = TYPE_FUNC(type)->args; arg && arg != &elipsis && arg != &oldstyle;
                 arg = arg->next) {
                DWARF2_GetType(arg->type);
            }
            break;
        case TYPEBITFIELD:
            DWARF2_GetType(TYPE_BITFIELD(type)->bitfieldtype);
            break;
        case TYPEVOID:
        case TYPEINT:
        case TYPEFLOAT:
        case TYPEENUM:
        case TYPELABEL:
        case TYPETEMPLATE:
        case TYPEMEMBERPOINTER:
            break;
    }
    return t;
}

// 0x554F30: a type's mangled name
HashNameNode* DWARF2_TypeName(Type* type) {
    HashNameNode* name;

    CMangler_MangleType(type, 0, 0);
    AppendGListByte(&name_mangle_list, 0);
    COS_LockHandle(name_mangle_list.data);
    name = GetHashNameNode(*name_mangle_list.data);
    COS_UnlockHandle(name_mangle_list.data);
    return name;
}

// 0x554F80: a type name of the type being looked for
static void DWARF2_NoteGlobal(NameSpace* nspace, HashNameNode* name, Type* type, UInt32 qual) {
    DWARF2Global* global;

    if (dwarf2_globaltype == type) {
        if (dwarf2_globals) {
            global = galloc(sizeof(DWARF2Global));
            memclrw(global, sizeof(DWARF2Global));
            dwarf2_lastglobal->next = global;
            global->name = name;
            dwarf2_lastglobal = global;
        } else {
            dwarf2_globals = galloc(sizeof(DWARF2Global));
            memclrw(dwarf2_globals, sizeof(DWARF2Global));
            dwarf2_lastglobal = dwarf2_globals;
            dwarf2_lastglobal->name = name;
        }
    }
}

// 0x554FF0: the type names of a type (added to those found before)
void DWARF2_FindGlobals(Type* type) {
    dwarf2_globaltype = type;
    b137_func_00444650(DWARF2_NoteGlobal);
}

// 0x555010: a typedef
DWARF2Die* DWARF2_Typedef(Type* type, HashNameNode* name) {
    DWARF2Die* die;

    die = DWARF2_NewDie(0x16); // DW_TAG_typedef
    die->u.typedef_.name = name;
    die->u.typedef_.type = DWARF2_GetType(type);
    return die;
}

// 0x555040: an array type's entry
static DWARF2Die* DWARF2_ArrayType(Type* type) {
    Type* target;
    DWARF2Die* die;
    DWARF2Die* sub;

    target = TYPE_POINTER(type)->target;
    die = DWARF2_NewDie(1); // DW_TAG_array_type
    die->u.array.type = DWARF2_GetType(target);
    die->u.array.size = type->size;
    sub = DWARF2_NewDie(0x21); // DW_TAG_subrange_type
    if (target->size) {
        sub->u.subrange.upper = type->size / target->size - 1;
    } else {
        sub->u.subrange.upper = 0;
    }
    die->u.array.end = DWARF2_NewDie(0xFFFF);
    return die;
}

// 0x5550B0: an enumeration type's entry
static DWARF2Die* DWARF2_EnumType(TypeEnum* type) {
    DWARF2Die* die;
    DWARF2Die* e;
    ObjEnumConst* oec;

    die = DWARF2_NewDie(4); // DW_TAG_enumeration_type
    die->u.enumtype.name = type->enumname;
    die->u.enumtype.size = type->enumtype->size;
    for (oec = type->enumlist; oec; oec = oec->next) {
        e = DWARF2_NewDie(0x28); // DW_TAG_enumerator
        e->u.enumerator.name = oec->name;
        e->u.enumerator.value = CInt64_GetULong(&oec->val);
    }
    die->u.enumtype.end = DWARF2_NewDie(0xFFFF);
    return die;
}

// 0x555110: a structure or union type's entry
static DWARF2Die* DWARF2_StructType(TypeStruct* type) {
    DWARF2Die* die;
    DWARF2Die* m;
    StructMember* member;
    TypeBitfield* bf;
    TypeBitfield copy;
    DWARF2Global* g;

    die = DWARF2_NewDie(type->stype == STRUCT_TYPE_UNION ? 0x17 : 0x13);
    die->u.structure.name = type->name;
    if (die->u.structure.name) {
        die->u.structure.anonymous = 0;
        die->u.structure.mangled = DWARF2_TypeName(TYPE(type));
    } else {
        die->u.structure.anonymous = 1;
    }
    die->u.structure.size = type->size;
    for (member = type->members; member; member = member->next) {
        m = DWARF2_NewDie(0xD); // DW_TAG_member
        m->u.member.name = member->name;
        m->u.member.offset = member->offset;
        if (member->type->type == TYPEBITFIELD) {
            bf = TYPE_BITFIELD(member->type);
            if (copts.littleendian) {
                copy = *bf;
                bf = &copy;
                CABI_ReverseBitField(bf);
            }
            m->u.member.type = DWARF2_GetType(member->type);
            m->u.member.bftype = DWARF2_GetType(bf->bitfieldtype);
            m->u.member.bitoffset = (UInt8)bf->offset;
            m->u.member.bitsize = (UInt8)bf->bitlength;
            m->u.member.bytesize = (UInt16)bf->bitfieldtype->size;
        } else {
            m->u.member.type = DWARF2_GetType(member->type);
        }
    }
    die->u.structure.end = DWARF2_NewDie(0xFFFF);
    DWARF2_FindGlobals(TYPE(type));
    for (g = dwarf2_globals; g; g = g->next) {
        if (!g->done) {
            die->u.structure.typedef_ = DWARF2_Typedef(TYPE(type), g->name);
            g->done = 1;
        }
    }
    return die;
}

// 0x555270: a class's base classes
static void DWARF2_BaseClasses(TypeClass* tclass) {
    ClassList* base;
    VClassList* vbase;
    DWARF2Die* die;

    for (base = tclass->bases; base; base = base->next) {
        die = DWARF2_NewDie(0x1C); // DW_TAG_inheritance
        die->u.inheritance.offset = base->offset;
        die->u.inheritance.type = DWARF2_GetType(TYPE(base->base));
        switch ((UInt8)base->access) {
            case 0:
                die->u.inheritance.access = 1;
                break;
            case 1:
                die->u.inheritance.access = 3;
                break;
            case 2:
                die->u.inheritance.access = 2;
                break;
        }
        if (base->is_virtual) {
            die->u.inheritance.virtuality = 1;
        }
        if (base->is_virtual) {
            for (vbase = tclass->vbases; vbase; vbase = vbase->next) {
                if (!strcmp(base->base->classname->name, vbase->base->classname->name)) {
                    break;
                }
            }
            die = DWARF2_NewDie(0xD); // DW_TAG_member
            die->u.member.name = base->base->classname;
            die->u.member.offset = vbase->offset;
            die->u.member.flag32 = 1;
            die->u.member.access = 3;
            die->u.member.type = DWARF2_GetType(TYPE(base->base));
        }
    }
}

// 0x555410: a class's members
static void DWARF2_ClassMembers(TypeClass* tclass, Boolean bases, SInt32 offset) {
    ObjMemberVar* ivar;
    DWARF2Die* die;
    TypeBitfield* bf;
    TypeBitfield copy;

    if (bases) {
        DWARF2_BaseClasses(tclass);
    }
    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        if (ivar->name == vptr_name_node) {
            continue;
        }
        if (ivar->otype == OT_MEMBERVAR) {
            die = DWARF2_NewDie(0xD); // DW_TAG_member
            die->u.member.name = ivar->name;
            die->u.member.offset = ivar->offset + offset;
            die->u.member.flag32 = 1;
            switch ((UInt8)ivar->access) {
                case 0:
                    die->u.member.access = 1;
                    break;
                case 1:
                    die->u.member.access = 3;
                    break;
                case 2:
                    die->u.member.access = 2;
                    break;
            }
            if (ivar->type->type == TYPEBITFIELD) {
                bf = TYPE_BITFIELD(ivar->type);
                if (copts.littleendian) {
                    copy = *bf;
                    bf = &copy;
                    CABI_ReverseBitField(bf);
                }
                die->u.member.type = DWARF2_GetType(ivar->type);
                die->u.member.bftype = DWARF2_GetType(bf->bitfieldtype);
                die->u.member.bitoffset = (UInt8)bf->offset;
                die->u.member.bitsize = (UInt8)bf->bitlength;
                die->u.member.bytesize = (UInt16)bf->bitfieldtype->size;
            } else {
                die->u.member.type = DWARF2_GetType(ivar->type);
            }
        } else {
            die = DWARF2_NewDie(0x2E); // DW_TAG_subprogram
            die->u.subprogram.name = ivar->name;
            die->u.subprogram.virtuality = (tclass->flags & 8) ? 2 : 1;
            die->u.subprogram.type = DWARF2_GetType(TYPE_FUNC(ivar->type)->functype);
            die->u.subprogram.member = 1;
        }
    }
}

// 0x555350: a base type's entry
static DWARF2Die* DWARF2_BaseType(Type* type) {
    DWARF2Die* die;
    UInt8 encoding;
    DWARF2Global* g;

    die = DWARF2_NewDie(0x24); // DW_TAG_base_type
    die->u.base.name = GetHashNameNode(CError_GetTypeName(type, 0, 1));
    die->u.base.size = type->size;
    encoding = 0;
    if (type->size == 1) {
        encoding = is_unsigned(type) ? 8 : 6; // DW_ATE_unsigned_char, DW_ATE_signed_char
    } else {
        switch (type->type) {
            case TYPEINT:
            case TYPEENUM:
                encoding = is_unsigned(type) ? 7 : 5; // DW_ATE_unsigned, DW_ATE_signed
                break;
            case TYPEFLOAT:
                encoding = 4; // DW_ATE_float
                break;
            case TYPEVOID:
                encoding = 0;
                break;
        }
    }
    die->u.base.encoding = encoding;
    DWARF2_FindGlobals(type);
    for (g = dwarf2_globals; g; g = g->next) {
        if (!g->done) {
            die->u.base.typedef_ = DWARF2_Typedef(type, g->name);
            g->done = 1;
        }
    }
    return die;
}

// 0x555580: a class type's entry
static DWARF2Die* DWARF2_ClassType(TypeClass* type) {
    DWARF2Die* die;
    DWARF2Global* g;

    die = DWARF2_NewDie(2); // DW_TAG_class_type
    die->u.structure.name = type->classname;
    if (die->u.structure.name) {
        die->u.structure.anonymous = 0;
        die->u.structure.mangled = DWARF2_TypeName(TYPE(type));
    } else {
        die->u.structure.anonymous = 1;
    }
    die->u.structure.size = type->size;
    DWARF2_ClassMembers(type, 1, 0);
    die->u.structure.end = DWARF2_NewDie(0xFFFF);
    DWARF2_FindGlobals(TYPE(type));
    for (g = dwarf2_globals; g; g = g->next) {
        if (!g->done) {
            die->u.structure.typedef_ = DWARF2_Typedef(TYPE(type), g->name);
            g->done = 1;
        }
    }
    return die;
}

// 0x555610: a pointer to member type's entry (the member type goes where the containing type
// does)
static DWARF2Die* DWARF2_MemberPointerType(TypeMemberPointer* type) {
    DWARF2Die* die;

    die = DWARF2_NewDie(0x1F); // DW_TAG_ptr_to_member_type
    die->u.ptrmember.type = DWARF2_GetType(type->ty2);
    return die;
}

// 0x555640: a function type's entry
static DWARF2Die* DWARF2_FuncType(TypeFunc* type) {
    DWARF2Die* die;
    DWARF2Die* p;
    FuncArg* arg;

    die = DWARF2_NewDie(0x15); // DW_TAG_subroutine_type
    die->u.subroutine.type = DWARF2_GetType(type->functype);
    for (arg = type->args; arg; arg = arg->next) {
        if (arg == &elipsis || arg == &oldstyle) {
            DWARF2_NewDie(0x18); // DW_TAG_unspecified_parameters
            break;
        }
        p = DWARF2_NewDie(5); // DW_TAG_formal_parameter
        p->u.variable.name = arg->name;
        p->u.variable.type = DWARF2_GetType(arg->type);
        p->u.variable.subrparam = 1;
    }
    if (type->args) {
        die->u.subroutine.end = DWARF2_NewDie(0xFFFF);
    }
    return die;
}

// 0x5556D0: a pointer type's entry
static DWARF2Die* DWARF2_PointerType(TypePointer* type) {
    Type* target;
    DWARF2Die* die;

    target = type->target;
    die = DWARF2_NewDie(0xF); // DW_TAG_pointer_type
    die->u.pointer.type = DWARF2_GetType(target);
    return die;
}

// 0x555700: a type's entry, once
static void DWARF2_TypeEntry(DWARF2Type* t) {
    Type* type;

    type = t->type;
    if (t->written) {
        return;
    }
    t->written = 1;
    switch (type->type) {
        case TYPEVOID:
        case TYPEINT:
        case TYPEFLOAT:
            t->die = DWARF2_BaseType(type);
            break;
        case TYPEENUM:
            t->die = DWARF2_EnumType(TYPE_ENUM(type));
            break;
        case TYPESTRUCT:
            t->die = DWARF2_StructType(TYPE_STRUCT(type));
            break;
        case TYPECLASS:
            t->die = DWARF2_ClassType(TYPE_CLASS(type));
            break;
        case TYPEFUNC:
            t->die = DWARF2_FuncType(TYPE_FUNC(type));
            break;
        case TYPEMEMBERPOINTER:
            t->die = DWARF2_MemberPointerType(TYPE_MEMBER_POINTER(type));
            break;
        case TYPEPOINTER:
            t->die = DWARF2_PointerType(TYPE_POINTER(type));
            break;
        case TYPEARRAY:
            t->die = DWARF2_ArrayType(type);
            break;
        default:
            break;
    }
}

// 0x555780: a signed LEB128 number, appended (pos -1) or written at pos
static void DWARF2_SLEB(ELFSection* sec, SInt32 pos, SInt32 value) {
    Boolean more;
    UInt8 byte;

    more = 1;
    do {
        byte = value & 0x7F;
        value >>= 7;
        if ((value == 0 && !(byte & 0x40)) || (value == -1 && (byte & 0x40))) {
            more = 0;
        } else {
            byte |= 0x80;
        }
        if (pos != -1) {
            ELF_Set8(sec, pos++, byte);
        } else {
            ELF_Append8(sec, byte);
        }
    } while (more);
}

// 0x555820
static void DWARF2_AppendSLEB(ELFSection* sec, SInt32 value) {
    DWARF2_SLEB(sec, -1, value);
}

// 0x555840: an unsigned LEB128 number, appended (pos -1) or written at pos
static void DWARF2_ULEB(ELFSection* sec, SInt32 pos, UInt32 value) {
    UInt8 byte;

    do {
        byte = value & 0x7F;
        value >>= 7;
        if (value) {
            byte |= 0x80;
        }
        if (pos != -1) {
            ELF_Set8(sec, pos++, byte);
        } else {
            ELF_Append8(sec, byte);
        }
    } while (value);
}

// 0x5558B0
static void DWARF2_AppendULEB(ELFSection* sec, UInt32 value) {
    DWARF2_ULEB(sec, -1, value);
}

static SInt32 DWARF2_AttrBlock2(UInt16 attr);
static void DWARF2_EndBlock2(SInt32 pos);

// 0x5558D0: a function's frame base (0x598B90: the frame pointer, at offset 0)
static SInt32 DWARF2_FrameBase(DWARF2Die* die) {
    SInt32 start;
    SInt32 reg;
    SInt32 offset;
    SInt32 pos;

    start = dwarf2_info->shdr.sh_size;
    reg = frame_pointer;
    offset = 0;
    pos = DWARF2_AttrBlock2(0x40); // DW_AT_frame_base
    if (reg <= 0x1F) {
        if (!offset) {
            ELF_Append8(dwarf2_info, reg + 0x50); // DW_OP_reg
        } else {
            ELF_Append8(dwarf2_info, reg + 0x70); // DW_OP_breg
        }
    } else if (!offset) {
        ELF_Append8(dwarf2_info, 0x90); // DW_OP_regx
        ELF_Append8(dwarf2_info, reg);
    } else {
        ELF_Append8(dwarf2_info, 0x92); // DW_OP_bregx
        ELF_Append8(dwarf2_info, reg);
    }
    if (offset) {
        DWARF2_AppendULEB(dwarf2_info, offset);
    }
    DWARF2_EndBlock2(pos);
    return start;
}

// a register operation: DW_OP_reg, or DW_OP_regx
static void DWARF2_RegOp(UInt32 reg) {
    if ((SInt32)reg <= 0x1F) {
        ELF_Append8(dwarf2_info, reg + 0x50);
    } else {
        ELF_Append8(dwarf2_info, 0x90);
        DWARF2_AppendULEB(dwarf2_info, reg);
    }
}

// 0x555990: a variable's or parameter's location
static void DWARF2_Location(DWARF2Die* die) {
    SInt32 pos;
    UInt32 reg;

    if (die->tag != 0x34 && die->tag != 5) {
        CError_Internal("DWARF2.c", 0x672);
    }
    pos = DWARF2_AttrBlock2(2); // DW_AT_location
    switch (die->u.variable.location) {
        case 0:
            DWARF2_RegOp(die->u.variable.basereg);
            break;
        case 1:
            DWARF2_RegOp(die->u.variable.reghi);
            ELF_Append8(dwarf2_info, 0x93); // DW_OP_piece
            DWARF2_AppendULEB(dwarf2_info, 4);
            DWARF2_RegOp(die->u.variable.basereg);
            ELF_Append8(dwarf2_info, 0x93);
            DWARF2_AppendULEB(dwarf2_info, 4);
            break;
        case 3:
            reg = die->u.variable.basereg;
            if ((SInt32)reg == frame_pointer) {
                ELF_Append8(dwarf2_info, 0x91); // DW_OP_fbreg
            } else if ((SInt32)reg <= 0x1F) {
                ELF_Append8(dwarf2_info, reg + 0x70); // DW_OP_breg
            } else {
                ELF_Append8(dwarf2_info, 0x92); // DW_OP_bregx
                DWARF2_AppendULEB(dwarf2_info, reg);
            }
            DWARF2_AppendSLEB(dwarf2_info, die->u.variable.offset);
            if (die->u.variable.reloctype) {
                ELF_Append8(dwarf2_info, 0xC); // DW_OP_const4u
                ELF_Append32(dwarf2_info, 0);
                ELF_AddReloc(
                    (UInt8)die->u.variable.reloctype,
                    dwarf2_infosym,
                    dwarf2_info->shdr.sh_size - 4,
                    die->u.variable.sym,
                    0
                );
                ELF_Append8(dwarf2_info, 0x22); // DW_OP_plus
            }
            break;
        case 4:
            ELF_Append8(dwarf2_info, 3); // DW_OP_addr
            ELF_Append32(dwarf2_info, 0);
            ELF_AddReloc(
                (UInt8)die->u.variable.reloctype,
                dwarf2_infosym,
                dwarf2_info->shdr.sh_size - 4,
                die->u.variable.sym,
                0
            );
            break;
    }
    DWARF2_EndBlock2(pos);
}

// 0x555C20: a path's file name
static char* DWARF2_BaseName(char* path) {
    SInt32 i;

    strcpy(dwarf2_basename, path);
    for (i = strlen(path); i > 0; i--) {
        if (dwarf2_basename[i] == '\\') {
            break;
        }
    }
    return dwarf2_basename + i + 1;
}

// 0x555C60: a file's number in the line table (0: none)
static SInt32 DWARF2_FileIndex(HashNameNode* name) {
    DWARF2File* file;

    if (name) {
        for (file = dwarf2_files; file; file = file->next) {
            if (file->name == name) {
                return file->index;
            }
        }
    }
    return 0;
}

// 0x555C90: the number of a path's directory in the line table (the main file's is the compile
// unit's directory)
static SInt32 DWARF2_DirIndex(char* path, Boolean mainfile) {
    SInt32 i;
    HashNameNode* name;
    DWARF2Dir* dir;

    strcpy(dwarf2_dirname, path);
    for (i = strlen(path); i > 0; i--) {
        if (dwarf2_dirname[i] == '\\') {
            break;
        }
    }
    dwarf2_dirname[i + 1] = 0;
#if MWCCPSP_NATIVE
    // the original runs under wibo, where a full path starts with its drive ("Z:\"); the
    // native's start at the separator
    if (dwarf2_dirname[0] == '\\' && strlen(dwarf2_dirname) + 2 < sizeof(dwarf2_dirname)) {
        memmove(dwarf2_dirname + 2, dwarf2_dirname, strlen(dwarf2_dirname) + 1);
        dwarf2_dirname[0] = 'Z';
        dwarf2_dirname[1] = ':';
    }
#endif
    name = GetHashNameNodeExport(dwarf2_dirname);
    if (mainfile) {
        dwarf2_cu->u.compileunit.compdir = name;
    }
    for (dir = dwarf2_dirs; dir; dir = dir->next) {
        if (dir->name == name) {
            return dir->index;
        }
    }
    dir = galloc(sizeof(DWARF2Dir));
    memclrw(dir, sizeof(DWARF2Dir));
    dir->name = name;
    dir->index = ++dwarf2_ndirs;
    if (dwarf2_lastdir) {
        dwarf2_lastdir->next = dir;
        dwarf2_lastdir = dir;
    } else {
        dwarf2_lastdir = dir;
        dwarf2_dirs = dir;
    }
    return dir->index;
}

// 0x555D60: an entry's abbreviation begins
static void DWARF2_BeginAbbrev(UInt16 tag) {
    if (dwarf2_curabbrev.tag) {
        CError_Internal("DWARF2.c", 0x733);
    }
    dwarf2_curabbrev.tag = tag;
    dwarf2_curabbrev.children = 0;
    dwarf2_curabbrev.code = -1;
    dwarf2_curabbrev.nattrs = 0;
}

// 0x555DB0: an attribute of the entry's abbreviation
static void DWARF2_AddAttr(UInt16 attr, UInt8 form) {
    if (dwarf2_curabbrev.nattrs < DWARF2_MAX_ATTRS) {
        dwarf2_curabbrev.buf[dwarf2_curabbrev.nattrs].attr = attr;
        dwarf2_curabbrev.buf[dwarf2_curabbrev.nattrs].form = form;
        dwarf2_curabbrev.nattrs++;
    } else {
        CError_Internal("DWARF2.c", 0x742);
    }
}

// 0x555E00: the same abbreviation (b137 compares the forms of the attributes, not the
// attributes themselves)
static Boolean DWARF2_SameAbbrev(DWARF2Abbrev* a, DWARF2Abbrev* b) {
    SInt32 i;

    if (a->tag != b->tag || a->children != b->children || a->nattrs != b->nattrs) {
        return 0;
    }
    for (i = 0; i < a->nattrs; i++) {
        if (a->attrs[i].form != b->attrs[i].form) {
            return 0;
        }
        if (a->attrs[i].form != b->attrs[i].form) {
            return 0;
        }
    }
    return 1;
}

// 0x555E90: the code of the entry's abbreviation: an equal one's, or a new one's
static SInt32 DWARF2_EndAbbrev(Boolean children) {
    SInt32 hash;
    SInt32 i;
    DWARF2Abbrev* abbrev;

    hash = dwarf2_curabbrev.tag % DWARF2_ABBREV_BUCKETS;
    for (i = 0; i < dwarf2_curabbrev.nattrs; i++) {
        hash = (dwarf2_curabbrev.buf[i].form * 11 + dwarf2_curabbrev.buf[i].attr * 7 + hash * 3) %
            DWARF2_ABBREV_BUCKETS;
    }
    dwarf2_curabbrev.children = children;
    for (abbrev = dwarf2_abbrevs[hash]; abbrev; abbrev = abbrev->next) {
        if (DWARF2_SameAbbrev((DWARF2Abbrev*)&dwarf2_curabbrev, abbrev)) {
            break;
        }
    }
    if (!abbrev) {
        abbrev = galloc(sizeof(DWARF2Abbrev));
        abbrev->attrs = galloc(dwarf2_curabbrev.nattrs * sizeof(DWARF2Attr));
        for (i = 0; i < dwarf2_curabbrev.nattrs; i++) {
            abbrev->attrs[i].attr = dwarf2_curabbrev.buf[i].attr;
            abbrev->attrs[i].form = dwarf2_curabbrev.buf[i].form;
        }
        abbrev->tag = dwarf2_curabbrev.tag;
        abbrev->children = dwarf2_curabbrev.children;
        abbrev->nattrs = dwarf2_curabbrev.nattrs;
        abbrev->code = dwarf2_nextabbrev++;
        abbrev->next = dwarf2_abbrevs[hash];
        dwarf2_abbrevs[hash] = abbrev;
    }
    dwarf2_curabbrev.tag = 0;
    return abbrev->code;
}

// 0x556230: .debug_abbrev
static void DWARF2_WriteAbbrevs(void) {
    SInt32 i;
    SInt32 j;
    DWARF2Abbrev* abbrev;

    for (i = 0; i < DWARF2_ABBREV_BUCKETS; i++) {
        for (abbrev = dwarf2_abbrevs[i]; abbrev; abbrev = abbrev->next) {
            DWARF2_AppendULEB(dwarf2_abbrev, abbrev->code);
            DWARF2_AppendULEB(dwarf2_abbrev, abbrev->tag);
            DWARF2_AppendULEB(dwarf2_abbrev, abbrev->children ? 1 : 0);
            for (j = 0; j < abbrev->nattrs; j++) {
                DWARF2_AppendULEB(dwarf2_abbrev, abbrev->attrs[j].attr);
                DWARF2_AppendULEB(dwarf2_abbrev, abbrev->attrs[j].form);
            }
            DWARF2_AppendULEB(dwarf2_abbrev, 0);
            DWARF2_AppendULEB(dwarf2_abbrev, 0);
        }
    }
    DWARF2_AppendULEB(dwarf2_abbrev, 0);
}

// 0x556310: the compile unit's header
static void DWARF2_InfoHeader(void) {
    ELF_Append32(dwarf2_info, 0);
    ELF_Append16(dwarf2_info, 2);
    ELF_Append32(dwarf2_info, 0);
    ELF_Append8(dwarf2_info, 4);
    ELF_AddReloc(2, dwarf2_infosym, 6, dwarf2_abbrevsym, 0);
}

// 0x556370: .debug_pubnames' header
static void DWARF2_PubnamesHeader(void) {
    ELF_Append32(dwarf2_pubnames, 0);
    ELF_Append16(dwarf2_pubnames, 2);
    ELF_Append32(dwarf2_pubnames, 0);
    ELF_Append32(dwarf2_pubnames, 0);
}

static char* DWARF2_Name(HashNameNode* name);

// 0x5563B0: a public name
static void DWARF2_Pubname(HashNameNode* name, SInt32 offset) {
    if (name->id != dwarf2_x5c6) {
        ELF_Append32(dwarf2_pubnames, offset);
        ELF_AddString(dwarf2_pubnames, DWARF2_Name(name));
    }
}

// 0x5563F0: a DW_FORM_block2 attribute; its length is set by DWARF2_EndBlock2
static SInt32 DWARF2_AttrBlock2(UInt16 attr) {
    DWARF2_AddAttr(attr, 3);
    return ELF_Append16(dwarf2_info, 0);
}

// 0x556410
static void DWARF2_EndBlock2(SInt32 pos) {
    ELF_Set16(dwarf2_info, pos, dwarf2_info->shdr.sh_size - pos - 2);
}

// 0x556440: a DW_FORM_string attribute
static void DWARF2_AttrString(UInt16 attr, char* str) {
    DWARF2_AddAttr(attr, 8);
    ELF_AddString(dwarf2_info, str);
}

// 0x556470: a DW_FORM_ref_addr attribute, relocated at the finish
static SInt32 DWARF2_AttrRef(UInt16 attr) {
    DWARF2_AddAttr(attr, 0x10);
    return ELF_Append32(dwarf2_info, 0);
}

// 0x556490: a DW_FORM_flag attribute
static void DWARF2_AttrFlag(UInt16 attr, Boolean value) {
    DWARF2_AddAttr(attr, 0xC);
    ELF_Append8(dwarf2_info, value ? 1 : 0);
}

// 0x5564D0: a DW_FORM_data1 attribute
static void DWARF2_AttrData1(UInt16 attr, UInt8 value) {
    DWARF2_AddAttr(attr, 0xB);
    ELF_Append8(dwarf2_info, value);
}

// 0x556500: a DW_FORM_data2 attribute
static void DWARF2_AttrData2(UInt16 attr, UInt16 value) {
    DWARF2_AddAttr(attr, 5);
    ELF_Append16(dwarf2_info, value);
}

// 0x556530: a DW_FORM_data4 attribute
static SInt32 DWARF2_AttrData4(UInt16 attr, UInt32 value) {
    DWARF2_AddAttr(attr, 6);
    return ELF_Append32(dwarf2_info, value);
}

// 0x556560: a DW_FORM_udata attribute
static void DWARF2_AttrUData(UInt16 attr, UInt32 value) {
    DWARF2_AddAttr(attr, 0xF);
    DWARF2_AppendULEB(dwarf2_info, value);
}

// 0x556590: an entry begins: its abbreviation code goes at the offset returned (two bytes)
static SInt32 DWARF2_BeginEntry(UInt16 tag) {
    SInt32 pos;

    DWARF2_BeginAbbrev(tag);
    pos = dwarf2_info->shdr.sh_size;
    DWARF2_AppendULEB(dwarf2_info, 0x80);
    return pos;
}

// 0x5565C0: an entry ends: its abbreviation code
static void DWARF2_EndEntry(SInt32 pos, Boolean children) {
    SInt32 code;

    code = DWARF2_EndAbbrev(children);
    if (code < 0x80 || code >= 0x4000) {
        CError_Internal("DWARF2.c", 0x890);
    }
    DWARF2_ULEB(dwarf2_info, pos, code);
}

// 0x556610: a name as written: up to its '$'
static char* DWARF2_Name(HashNameNode* name) {
    char* p;
    SInt32 len;
    char* buf;

    if ((p = strchr(name->name, '$'))) {
        len = p - name->name;
        buf = lalloc(len + 1);
        strncpy(buf, name->name, len);
        buf[len] = 0;
        return buf;
    }
    return name->name;
}

// 0x556660: the DW_AT_name attribute
static void DWARF2_AttrName(HashNameNode* name) {
    DWARF2_AttrString(3, DWARF2_Name(name));
}

// 0x556680: a symbol for an entry or a line program: prefix and name
static ELFSymbol* DWARF2_NewSymbol(
    ELFSection* sec, char* prefix, HashNameNode* name, UInt8 bind, SInt32 size, SInt32 value
) {
    SInt32 plen;
    SInt32 nlen;
    char* str;
    SInt32 i;
    SInt32 j;

    plen = strlen(prefix);
    nlen = strlen(name->name);
    str = galloc(plen + nlen + 1);
    for (i = 0; i < plen; i++) {
        str[i] = prefix[i];
    }
    for (j = 0; j < nlen; j++, i++) {
        str[i] = name->name[j];
    }
    str[i] = 0;
    return ELF_NewUndefinedSymbol(str, sec->index, bind, 1, size, value);
}

// 0x556730: a type entry's symbol: global by name (weak), or local by a unique number
static ELFSymbol* DWARF2_TypeSymbol(HashNameNode* name, SInt32 size, SInt32 value) {
    char buf[16];
    UInt8 bind;
    HashNameNode* hname;

    name_mangle_list.size = 0;
    if (name) {
        AppendGListID(&name_mangle_list, name->name);
        bind = 2;
    } else {
        CParser_PrintUniqueID(buf);
        AppendGListID(&name_mangle_list, buf);
        bind = 0;
    }
    COS_LockHandle(name_mangle_list.data);
    hname = GetHashNameNode(*name_mangle_list.data);
    COS_UnlockHandle(name_mangle_list.data);
    return DWARF2_NewSymbol(dwarf2_info, ".dwarf_type.", hname, bind, size, value);
}

// 0x5567D0: a typedef entry's symbol
static ELFSymbol* DWARF2_TypedefSymbol(HashNameNode* name, SInt32 size, SInt32 value) {
    char buf[16];
    UInt8 bind;
    HashNameNode* hname;

    name_mangle_list.size = 0;
    if (name) {
        AppendGListID(&name_mangle_list, name->name);
        bind = 2;
    } else {
        CParser_PrintUniqueID(buf);
        AppendGListID(&name_mangle_list, buf);
        bind = 0;
    }
    COS_LockHandle(name_mangle_list.data);
    hname = GetHashNameNode(*name_mangle_list.data);
    COS_UnlockHandle(name_mangle_list.data);
    return DWARF2_NewSymbol(dwarf2_info, ".dwarf_typedef.", hname, bind, size, value);
}

// 0x556870: the linkage name (not written)
static void DWARF2_AttrLinkName(HashNameNode* name) {}

// 0x556880: an entry's attributes
static void DWARF2_WriteEntry(DWARF2Die* die) {
    SInt32 pos;

    if (die->tag == 0xFFFF) {
        die->offset = ELF_Append8(dwarf2_info, 0);
        return;
    }
    die->offset = dwarf2_info->shdr.sh_size;
    switch (die->tag) {
        case 1: // DW_TAG_array_type
            pos = DWARF2_BeginEntry(1);
            DWARF2_AttrData4(0xB, die->u.array.size); // DW_AT_byte_size
            die->u.array.typepos = DWARF2_AttrRef(0x49); // DW_AT_type
            DWARF2_EndEntry(pos, 1);
            break;
        case 2: // DW_TAG_class_type
        case 0x13: // DW_TAG_structure_type
        case 0x17: // DW_TAG_union_type
            pos = DWARF2_BeginEntry(die->tag);
            DWARF2_AttrData4(0xB, die->u.structure.size);
            if (die->u.structure.name) {
                DWARF2_AttrName(die->u.structure.name);
            }
            DWARF2_EndEntry(pos, 1);
            break;
        case 4: // DW_TAG_enumeration_type
            pos = DWARF2_BeginEntry(4);
            DWARF2_AttrData4(0xB, die->u.enumtype.size);
            if (die->u.enumtype.name) {
                DWARF2_AttrName(die->u.enumtype.name);
            }
            DWARF2_EndEntry(pos, 1);
            break;
        case 5: // DW_TAG_formal_parameter
        case 0x34: // DW_TAG_variable
            pos = DWARF2_BeginEntry(die->tag);
            if (die->u.variable.subrparam) {
                if (die->u.variable.name) {
                    DWARF2_AttrName(die->u.variable.name);
                }
            } else {
                DWARF2_AttrData2(0x3B, die->u.variable.pos.tokenline); // DW_AT_decl_line
                DWARF2_AttrData2(
                    0x3A, DWARF2_FileIndex(((PrepFile*)die->u.variable.pos.tokenfile)->name)
                ); // DW_AT_decl_file
                die->u.variable.typepos = DWARF2_AttrRef(0x49);
                DWARF2_AttrFlag(0x3F, die->u.variable.external != 0); // DW_AT_external
                DWARF2_Location(die);
                DWARF2_AttrName(die->u.variable.name);
                if (copts.cplusplus &&
                    die->u.variable.linkname &&
                    die->u.variable.name != die->u.variable.linkname) {
                    DWARF2_AttrLinkName(die->u.variable.linkname);
                }
                DWARF2_EndEntry(pos, 0);
                break;
            }
            die->u.variable.typepos = DWARF2_AttrRef(0x49);
            DWARF2_EndEntry(pos, 0);
            break;
        case 0xB: // DW_TAG_lexical_block
            pos = DWARF2_BeginEntry(0xB);
            die->u.block.lowpos = DWARF2_AttrRef(0x11); // DW_AT_low_pc
            die->u.block.highpos = DWARF2_AttrRef(0x12); // DW_AT_high_pc
            if (die->u.block.sibling) {
                die->u.block.siblingpos = DWARF2_AttrRef(1); // DW_AT_sibling
            }
            DWARF2_EndEntry(pos, die->u.block.haschildren ? 1 : 0);
            break;
        case 0xD: { // DW_TAG_member
            SInt32 bpos;

            pos = DWARF2_BeginEntry(0xD);
            bpos = DWARF2_AttrBlock2(0x38); // DW_AT_data_member_location
            ELF_Append8(dwarf2_info, 0xC); // DW_OP_const4u
            ELF_Append32(dwarf2_info, die->u.member.offset);
            DWARF2_EndBlock2(bpos);
            die->u.member.typepos = DWARF2_AttrRef(0x49);
            DWARF2_AttrName(die->u.member.name);
            if (die->u.member.type->type->type == TYPEBITFIELD) {
                DWARF2_AttrData4(0xB, die->u.member.bytesize); // DW_AT_byte_size
                DWARF2_AttrUData(0xD, die->u.member.bitsize); // DW_AT_bit_size
                DWARF2_AttrUData(0xC, die->u.member.bitoffset); // DW_AT_bit_offset
            }
            DWARF2_EndEntry(pos, 0);
            break;
        }
        case 0xF: // DW_TAG_pointer_type
            pos = DWARF2_BeginEntry(0xF);
            die->u.pointer.typepos = DWARF2_AttrRef(0x49);
            DWARF2_EndEntry(pos, 0);
            break;
        case 0x11: // DW_TAG_compile_unit
            pos = DWARF2_BeginEntry(0x11);
            DWARF2_AttrUData(0x13, copts.cplusplus ? 4 : 2); // DW_AT_language
            die->u.compileunit.lowpcpos = DWARF2_AttrRef(0x11);
            die->u.compileunit.highpcpos = DWARF2_AttrRef(0x12);
            die->u.compileunit.stmtlistpos = DWARF2_AttrData4(0x10, 0); // DW_AT_stmt_list
            die->u.compileunit.macinfopos = DWARF2_AttrData4(0x43, 0); // DW_AT_macro_info
            DWARF2_AttrString(
                3,
                die->u.compileunit.compdir ? DWARF2_BaseName(die->u.compileunit.name->name)
                                           : die->u.compileunit.name->name
            );
            DWARF2_AttrString(0x25, "Metrowerks C/C++ for ARM"); // DW_AT_producer
            DWARF2_AttrString(0x1B, die->u.compileunit.compdir->name); // DW_AT_comp_dir
            DWARF2_EndEntry(pos, 1);
            break;
        case 0x15: // DW_TAG_subroutine_type
            pos = DWARF2_BeginEntry(0x15);
            die->u.subroutine.typepos = DWARF2_AttrRef(0x49);
            DWARF2_EndEntry(pos, die->u.subroutine.end ? 1 : 0);
            break;
        case 0x16: // DW_TAG_typedef
            pos = DWARF2_BeginEntry(0x16);
            die->u.typedef_.typepos = DWARF2_AttrRef(0x49);
            DWARF2_AttrName(die->u.typedef_.name);
            DWARF2_EndEntry(pos, 0);
            break;
        case 0x18: // DW_TAG_unspecified_parameters
            pos = DWARF2_BeginEntry(die->tag);
            DWARF2_EndEntry(pos, 0);
            break;
        case 0x1C: { // DW_TAG_inheritance
            SInt32 bpos;

            pos = DWARF2_BeginEntry(0x1C);
            DWARF2_AttrData1(0x32, die->u.inheritance.access); // DW_AT_accessibility
            if (!die->u.inheritance.virtuality) {
                bpos = DWARF2_AttrBlock2(0x38);
                ELF_Append8(dwarf2_info, 0xC); // DW_OP_const4u
                ELF_Append32(dwarf2_info, die->u.inheritance.offset);
                DWARF2_EndBlock2(bpos);
            } else {
                bpos = DWARF2_AttrBlock2(0x38);
                ELF_Append8(dwarf2_info, 0x12); // DW_OP_dup
                ELF_Append8(dwarf2_info, 6); // DW_OP_deref
                ELF_Append8(dwarf2_info, 0x3C); // DW_OP_lit12
                ELF_Append8(dwarf2_info, 0x1C); // DW_OP_minus
                ELF_Append8(dwarf2_info, 6); // DW_OP_deref
                ELF_Append8(dwarf2_info, 0x22); // DW_OP_plus
                DWARF2_EndBlock2(bpos);
            }
            die->u.inheritance.typepos = DWARF2_AttrRef(0x49);
            DWARF2_AttrData1(0x4C, die->u.inheritance.virtuality); // DW_AT_virtuality
            DWARF2_EndEntry(pos, 0);
            break;
        }
        case 0x1F: // DW_TAG_ptr_to_member_type
            pos = DWARF2_BeginEntry(0x1F);
            die->u.ptrmember.typepos = DWARF2_AttrRef(0x49);
            die->u.ptrmember.containingpos = DWARF2_AttrRef(0x1D); // DW_AT_containing_type
            DWARF2_EndEntry(pos, 0);
            break;
        case 0x21: // DW_TAG_subrange_type
            pos = DWARF2_BeginEntry(0x21);
            DWARF2_AttrData4(0x2F, die->u.subrange.upper); // DW_AT_upper_bound
            DWARF2_EndEntry(pos, 0);
            break;
        case 0x24: // DW_TAG_base_type
            pos = DWARF2_BeginEntry(0x24);
            DWARF2_AttrData4(0xB, die->u.base.size);
            DWARF2_AttrData1(0x3E, die->u.base.encoding); // DW_AT_encoding
            DWARF2_AttrString(3, die->u.base.name->name);
            DWARF2_EndEntry(pos, 0);
            break;
        case 0x28: // DW_TAG_enumerator
            pos = DWARF2_BeginEntry(0x28);
            DWARF2_AttrString(3, die->u.enumerator.name->name);
            DWARF2_AttrData4(0x1C, die->u.enumerator.value); // DW_AT_const_value
            DWARF2_EndEntry(pos, 0);
            break;
        case 0x2E: // DW_TAG_subprogram
            pos = DWARF2_BeginEntry(0x2E);
            die->u.subprogram.lowpos = DWARF2_AttrRef(0x11);
            die->u.subprogram.highpos = DWARF2_AttrRef(0x12);
            DWARF2_AttrData2(0x3B, die->u.subprogram.line);
            DWARF2_AttrData2(0x3A, DWARF2_FileIndex(die->u.subprogram.file));
            die->u.subprogram.typepos = DWARF2_AttrRef(0x49);
            DWARF2_AttrFlag(0x3F, die->u.subprogram.external != 0);
            DWARF2_FrameBase(die);
            DWARF2_AttrString(3, die->u.subprogram.name->name);
            die->u.subprogram.siblingpos = DWARF2_AttrRef(1);
            DWARF2_EndEntry(pos, die->u.subprogram.end ? 1 : 0);
            break;
        default:
            CError_Internal("DWARF2.c", 0xB0D);
            break;
    }
    die->size = dwarf2_info->shdr.sh_size - die->offset;
}

// 0x556F20: a relocated reference in .debug_info (the addend is written in the data too)
static void DWARF2_Reloc(SInt32 pos, ELFSymbol* sym, SInt32 offset) {
    ELF_AddReloc(2, dwarf2_infosym, pos, sym, dwarf2_rela ? offset : 0);
    if (dwarf2_rela) {
        *(UInt32*)(*dwarf2_info->data.data + pos) = CTool_EndianConvertWord32(offset);
    }
}

// 0x556FF0's helper 0x556F90: the symbol of a type's entry
static ELFSymbol* DWARF2_EntrySymbol(DWARF2Die* die) {
    switch (die->tag) {
        case 1:
            return die->u.array.sym;
        case 2:
        case 0x13:
        case 0x17:
            if (die->u.structure.anonymous && die->u.structure.typedef_) {
                return die->u.structure.typedef_->u.typedef_.sym;
            }
            return die->u.structure.sym;
        case 4:
            return die->u.enumtype.sym;
        case 0xF:
            return die->u.pointer.sym;
        case 0x15:
            return die->u.subroutine.sym;
        case 0x1F:
            return die->u.ptrmember.sym;
        case 0x24:
            return die->u.base.sym;
        default:
            CError_Internal("DWARF2.c", 0xB63);
            return NULL;
    }
}

// a reference to a type's entry
static void DWARF2_TypeReloc(SInt32 pos, DWARF2Type* type, int line) {
    if (!type->die) {
        CError_Internal("DWARF2.c", line);
    }
    DWARF2_Reloc(pos, DWARF2_EntrySymbol(type->die), 0);
}

// 0x556FF0: an entry's references
static void DWARF2_EntryRelocs(DWARF2Die* die) {
    DWARF2Die* t;

    switch (die->tag) {
        case 1:
            DWARF2_TypeReloc(die->u.array.typepos, die->u.array.type, 0xBA1);
            break;
        case 0x1C:
            DWARF2_TypeReloc(die->u.inheritance.typepos, die->u.inheritance.type, 0xBA8);
            break;
        case 0xD:
            if (die->u.member.type->type->type == TYPEBITFIELD) {
                DWARF2_TypeReloc(die->u.member.typepos, die->u.member.bftype, 0xBB0);
            } else {
                DWARF2_TypeReloc(die->u.member.typepos, die->u.member.type, 0xBB4);
            }
            break;
        case 5:
        case 0x34:
            DWARF2_TypeReloc(die->u.variable.typepos, die->u.variable.type, 0xBBD);
            break;
        case 0xF:
            DWARF2_TypeReloc(die->u.pointer.typepos, die->u.pointer.type, 0xBD8);
            break;
        case 0x1F:
            DWARF2_TypeReloc(die->u.ptrmember.containingpos, die->u.ptrmember.type, 0xBDF);
            break;
        case 0x2E:
            DWARF2_TypeReloc(die->u.subprogram.typepos, die->u.subprogram.type, 0xBE6);
            DWARF2_Reloc(die->u.subprogram.lowpos, die->u.subprogram.sym, 0);
            DWARF2_Reloc(die->u.subprogram.highpos, die->u.subprogram.sym, die->u.subprogram.size);
            break;
        case 0x15:
            DWARF2_TypeReloc(die->u.subroutine.typepos, die->u.subroutine.type, 0xBF4);
            break;
        case 0x16:
            t = die->u.typedef_.type->die;
            switch (t->tag) {
                case 2:
                case 0x13:
                case 0x17:
                    DWARF2_Reloc(die->u.typedef_.typepos, t->u.structure.sym, 0);
                    break;
                case 0x24:
                    DWARF2_Reloc(die->u.typedef_.typepos, t->u.base.sym, 0);
                    break;
                default:
                    CError_Internal("DWARF2.c", 0xC09);
                    break;
            }
            break;
        case 0xB:
            DWARF2_Reloc(die->u.block.lowpos, die->u.block.sym, die->u.block.lowpc);
            DWARF2_Reloc(die->u.block.highpos, die->u.block.sym, die->u.block.highpc);
            if (die->u.block.sibling) {
                DWARF2_Reloc(die->u.block.siblingpos, dwarf2_infosym, die->u.block.sibling->offset);
            }
            break;
    }
}

// 0x557340: an entry's symbol
static void DWARF2_EntrySymbols(DWARF2Die* die) {
    SInt32 size;

    switch (die->tag) {
        case 1:
            die->u.array.sym =
                DWARF2_TypeSymbol(NULL, die->u.array.end->offset - die->offset + 1, die->offset);
            break;
        case 0x24:
            die->u.base.sym = DWARF2_TypeSymbol(die->u.base.name, die->size, die->offset);
            break;
        case 4:
            die->u.enumtype.sym = DWARF2_TypeSymbol(
                die->u.enumtype.name, die->u.enumtype.end->offset - die->offset + 1, die->offset
            );
            break;
        case 0xF:
            die->u.pointer.sym = DWARF2_TypeSymbol(NULL, die->size, die->offset);
            break;
        case 0x1F:
            die->u.ptrmember.sym = DWARF2_TypeSymbol(NULL, die->size, die->offset);
            break;
        case 0x2E:
            if (die->u.subprogram.end) {
                size = die->u.subprogram.end->offset - die->offset + 1;
            } else {
                size = die->size;
            }
            DWARF2_NewSymbol(
                dwarf2_info,
                ".dwarf.",
                die->u.subprogram.linkname,
                die->u.subprogram.external,
                size,
                die->offset
            );
            break;
        case 2:
        case 0x13:
        case 0x17:
            die->u.structure.sym = DWARF2_TypeSymbol(
                copts.cplusplus ? die->u.structure.mangled : die->u.structure.name,
                die->u.structure.end->offset - die->offset + 1,
                die->offset
            );
            break;
        case 0x16:
            die->u.typedef_.sym =
                DWARF2_TypedefSymbol(die->u.typedef_.name, die->size, die->offset);
            break;
        case 0x15:
            if (die->u.subroutine.end) {
                size = die->u.subroutine.end->offset - die->offset + 1;
            } else {
                size = die->size;
            }
            die->u.subroutine.sym = DWARF2_TypeSymbol(NULL, size, die->offset);
            break;
        case 5:
        case 0x34:
            if (!die->u.variable.subrparam && !die->u.variable.local) {
                DWARF2_NewSymbol(
                    dwarf2_info,
                    ".dwarf.",
                    die->u.variable.linkname,
                    die->u.variable.external,
                    die->size,
                    die->offset
                );
            }
            break;
    }
}

// 0x5574C0: DW_LNS_negate_stmt, when a statement
static void DWARF2_LineNotStmt(void) {
    if (dwarf2_linestmt) {
        ELF_Append8(dwarf2_linesec, 6);
        dwarf2_linestmt = 0;
    }
}

// 0x5574F0: DW_LNS_negate_stmt, when not a statement
static void DWARF2_LineStmt(void) {
    if (!dwarf2_linestmt) {
        ELF_Append8(dwarf2_linesec, 6);
        dwarf2_linestmt = 1;
    }
}

// 0x557520: no basic block (a DW_LNS_copy)
static void DWARF2_LineNotBlock(void) {
    if (dwarf2_lineblock) {
        ELF_Append8(dwarf2_linesec, 1);
        dwarf2_lineblock = 0;
    }
}

// 0x557550: DW_LNS_set_basic_block
static void DWARF2_LineBlock(void) {
    if (!dwarf2_lineblock) {
        ELF_Append8(dwarf2_linesec, 7);
        dwarf2_lineblock = 1;
    }
}

// 0x557580: an extended opcode begins; its length goes at the offset returned
static SInt32 DWARF2_BeginExtended(void) {
    SInt32 pos;

    ELF_Append8(dwarf2_linesec, 0);
    pos = dwarf2_linesec->shdr.sh_size;
    ELF_Append8(dwarf2_linesec, 0);
    return pos;
}

// 0x5575B0
static void DWARF2_EndExtended(SInt32 pos) {
    UInt32 len;

    len = dwarf2_linesec->shdr.sh_size - pos - 1;
    if (len >= 0x80) {
        CError_Internal("DWARF2.c", 0xCF0);
    }
    DWARF2_ULEB(dwarf2_linesec, pos, len);
}

// 0x5575F0: DW_LNS_set_file (again only when forced)
static void DWARF2_LineFile(SInt32 file, Boolean force) {
    if (dwarf2_linefile == file) {
        if (force) {
            ELF_Append8(dwarf2_linesec, 4);
            DWARF2_AppendULEB(dwarf2_linesec, file);
        }
    } else {
        dwarf2_linefile = file;
        ELF_Append8(dwarf2_linesec, 4);
        DWARF2_AppendULEB(dwarf2_linesec, file);
    }
}

extern Boolean b137_data_0063D594; // Thumb
// the line table's address unit: halfwords (b114 .. b131: words in ARM code)
#if ARM_BEFORE(136)
#define DWARF2_MIN_INSN (b137_data_0063D594 ? 2 : 4)
#else
#define DWARF2_MIN_INSN 2
#endif

// 0x557650: a row of the line program (line_base -1, line_range 4, opcode_base 12; addresses in
// halfwords)
static void DWARF2_LineRow(SInt32 file, SInt32 line, SInt32 offset, Boolean stmt, Boolean block) {
    SInt32 addr;
    SInt32 dline;
    SInt32 daddr;
    SInt32 op;

    if (dwarf2_linecolumn) {
        ELF_Append8(dwarf2_linesec, 5);
        DWARF2_AppendULEB(dwarf2_linesec, 0);
        dwarf2_linecolumn = 0;
    }
    if (file && file != dwarf2_linefile) {
        DWARF2_LineNotStmt();
        DWARF2_LineFile(file, 0);
    }
    addr = offset / DWARF2_MIN_INSN;
    dline = line - dwarf2_lineline;
    daddr = addr - dwarf2_lineaddr;
    if (daddr < 0) {
        return;
    }
    op = daddr * 4 + dline + 0xD;
    if (dline >= -1 && dline <= 2 && op <= 0xFF) {
        ELF_Append8(dwarf2_linesec, op);
        dwarf2_lineblock = 0;
    } else {
        if (dline != 0) {
            ELF_Append8(dwarf2_linesec, 3); // DW_LNS_advance_line
            DWARF2_AppendSLEB(dwarf2_linesec, dline);
        }
        if (daddr) {
            ELF_Append8(dwarf2_linesec, 2); // DW_LNS_advance_pc
            DWARF2_AppendULEB(dwarf2_linesec, daddr);
        }
        ELF_Append8(dwarf2_linesec, 1); // DW_LNS_copy
    }
    if (stmt) {
        DWARF2_LineStmt();
    } else {
        DWARF2_LineNotStmt();
    }
    if (block) {
        DWARF2_LineBlock();
    } else {
        DWARF2_LineNotBlock();
    }
    dwarf2_lineaddr = addr;
    dwarf2_lineline = line;
}

// 0x5577C0: DW_LNE_set_address: the current function's
static void DWARF2_LineSetAddress(ELFSymbol* sym) {
    SInt32 pos;

    pos = DWARF2_BeginExtended();
    ELF_Append8(dwarf2_linesec, 2);
    ELF_Append32(dwarf2_linesec, 0);
    ELF_AddReloc(
        2,
        dwarf2_linesym,
        dwarf2_linesec->shdr.sh_size - 4,
        dwarf2_scope->first->u.subprogram.sym,
        0
    );
    DWARF2_EndExtended(pos);
    dwarf2_lineaddr = 0;
}

// 0x557830: the line program's registers
static void DWARF2_LineReset(void) {
    dwarf2_lineaddr = 0;
    dwarf2_linefile = 1;
    dwarf2_lineline = 1;
    dwarf2_linecolumn = 0;
    dwarf2_linestmt = dwarf2_defaultstmt;
    dwarf2_lineblock = 0;
    dwarf2_linex294 = 0;
}

// 0x557880: DW_LNE_end_sequence
static void DWARF2_LineEndSequence(void) {
    SInt32 pos;

    pos = DWARF2_BeginExtended();
    ELF_Append8(dwarf2_linesec, 1);
    DWARF2_EndExtended(pos);
    DWARF2_LineReset();
}

// 0x5578B0: a file of the line table
static void DWARF2_AddFile(HashNameNode* name, Boolean mainfile) {
    DWARF2File* file;

    if (!copts.filesyminfo) {
        return;
    }
    if (!strlen(name->name)) {
        return;
    }
    file = galloc(sizeof(DWARF2File));
    memclrw(file, sizeof(DWARF2File));
    if (dwarf2_lastfile) {
        dwarf2_lastfile->next = file;
        dwarf2_lastfile = file;
    } else {
        dwarf2_lastfile = file;
        dwarf2_files = file;
    }
    file->name = name;
    if (mainfile) {
        dwarf2_cu->u.compileunit.name = name;
    }
    file->mtime = 0;
    file->length = 0;
    file->dir = copts.unk254[3] ? 0 : DWARF2_DirIndex(name->name, mainfile);
    file->index = ++dwarf2_nfiles;
}

// 0x557980: a path's file name, in place
static char* DWARF2_FileName(char* path) {
    SInt32 i;

    i = strlen(path);
    if (i) {
        while (path[i] != '\\') {
            if (--i == 0) {
                break;
            }
        }
    }
    return path + i + 1;
}

// 0x5579B0: the line table's header (version 2, minimum instruction length 2)
static void DWARF2_LineHeader(void) {
    SInt32 pos;
    PrepFile* pf;
    DWARF2Dir* dir;
    DWARF2File* file;

    dwarf2_lineheader = ELF_Append32(dwarf2_linesec, 0);
    ELF_Append16(dwarf2_linesec, 2);
    pos = ELF_Append32(dwarf2_linesec, 0);
    ELF_Append8(dwarf2_linesec, DWARF2_MIN_INSN); // minimum_instruction_length
    dwarf2_defaultstmt = 1;
    ELF_Append8(dwarf2_linesec, 1); // default_is_stmt
    ELF_Append8(dwarf2_linesec, 0xFF); // line_base
    ELF_Append8(dwarf2_linesec, 4); // line_range
    ELF_Append8(dwarf2_linesec, 0xC); // opcode_base
    ELF_Append8(dwarf2_linesec, 0); // standard_opcode_lengths
    ELF_Append8(dwarf2_linesec, 1);
    ELF_Append8(dwarf2_linesec, 1);
    ELF_Append8(dwarf2_linesec, 1);
    ELF_Append8(dwarf2_linesec, 1);
    ELF_Append8(dwarf2_linesec, 0);
    ELF_Append8(dwarf2_linesec, 0);
    ELF_Append8(dwarf2_linesec, 0);
    ELF_Append8(dwarf2_linesec, 1);
    ELF_Append8(dwarf2_linesec, 0);
    ELF_Append8(dwarf2_linesec, 0);
    for (pf = preprocessor_files; pf; pf = pf->next) {
        if (pf->kind != PREPFILE_FILE) {
            CError_Internal("DWARF2.c", 0xDE4);
        }
        if (!pf->notfound) {
            DWARF2_AddFile(pf->name, pf->mainfile);
        }
    }
    for (dir = dwarf2_dirs; dir; dir = dir->next) {
        ELF_AddString(dwarf2_linesec, dir->name->name);
    }
    ELF_Append8(dwarf2_linesec, 0);
    for (file = dwarf2_files; file; file = file->next) {
        ELF_AddString(dwarf2_linesec, DWARF2_FileName(file->name->name));
        DWARF2_AppendULEB(dwarf2_linesec, file->dir);
        DWARF2_AppendULEB(dwarf2_linesec, file->mtime);
        DWARF2_AppendULEB(dwarf2_linesec, file->length);
    }
    ELF_Append8(dwarf2_linesec, 0);
    ELF_Set32(dwarf2_linesec, pos, dwarf2_linesec->shdr.sh_size - 10);
    DWARF2_LineReset();
}

// 0x557C00: a function's line program begins
static void DWARF2_LineBegin(ELFSymbol* sym) {
    SInt32 file;

    if ((file = DWARF2_FileIndex(dwarf2_scope->first->u.subprogram.file))) {
        DWARF2_LineFile(file, 1);
    }
    DWARF2_LineSetAddress(sym);
}

// 0x557C30
static void DWARF2_LineEnd(void) {
    DWARF2_LineEndSequence();
}

// 0x557C40: a line's code offsets: the first, and the last so far
static DWARF2LineRange* DWARF2_LineRange(SInt32 line, SInt32 offset) {
    SInt32 hash;
    DWARF2LineRange* r;

    hash = ((UInt32)line >> 2) & 0x1FF;
    for (r = dwarf2_lineranges[hash]; r; r = r->next) {
        if (r->line == line) {
            r->last = offset;
            return r;
        }
    }
    r = lalloc(sizeof(DWARF2LineRange));
    memclrw(r, sizeof(DWARF2LineRange));
    r->next = dwarf2_lineranges[hash];
    dwarf2_lineranges[hash] = r;
    r->line = line;
    r->last = offset;
    r->first = r->last;
    return r;
}

// 0x557CB0: a line of the function's line table
static void DWARF2_SetLine(
    DWARF2Die* die, UInt32 index, TStreamPos* pos, SInt32 offset, UInt8 a, UInt8 b, UInt8 c
) {
    DWARF2Line* l;

    l = &die->u.subprogram.lines[index];
    l->pos = pos;
    l->offset = offset;
    l->flags |= a;
    l->flags |= b;
    l->flags |= c;
}

// 0x557CF0: a function's line table: an entry for each instruction at a new source position
static void DWARF2_FunctionLines(DWARF2Die* die) {
    TStreamPos* prev;
    UInt32 count;
    UInt32 index;
    SInt32 i;
    PCodeBlock* block;
    PCode* pc;
    TStreamPos* pos;
    DWARF2LineRange* r;
    UInt8 first;

    prev = NULL;
    count = 0;
    for (i = 0; i < 0x200; i++) {
        dwarf2_lineranges[i] = NULL;
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->flags & 0x100) {
            continue;
        }
        for (pc = block->firstPCode; pc; pc = pc->nextPCode) {
            pos = (TStreamPos*)pc->srcpos;
            if (CParser_IsPosSet(pos) && !b137_func_004D4570(pos, prev)) {
                prev = pos;
                DWARF2_LineRange(pos->tokenline, pc->offset);
                count++;
            } else {
                dwarf2_unpositioned++;
            }
        }
    }
    die->u.subprogram.lines = galloc(count * sizeof(DWARF2Line));
    die->u.subprogram.nlines = count;
    prev = NULL;
    index = 0;
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->flags & 0x100) {
            continue;
        }
        first = 1;
        for (pc = block->firstPCode; pc; pc = pc->nextPCode) {
            pos = (TStreamPos*)pc->srcpos;
            if (CParser_IsPosSet(pos) && !b137_func_004D4570(pos, prev)) {
                prev = pos;
                r = DWARF2_LineRange(pos->tokenline, pc->offset);
                DWARF2_SetLine(
                    die,
                    index++,
                    pos,
                    pc->offset,
                    (r->first == pc->offset) ^ dwarf2_linestmt,
                    (r->last == pc->offset) ^ dwarf2_linex294,
                    first
                );
                first = 0;
            }
        }
    }
    if (count != index) {
        CError_Internal("DWARF2.c", 0xEA4);
    }
}

// 0x557EF0: a function's line program
static void DWARF2_LineProgram(DWARF2Die* die) {
    DWARF2Line* lines;
    UInt32 n;
    SInt32 start;
    UInt32 i;

    lines = die->u.subprogram.lines;
    n = die->u.subprogram.nlines;
    start = dwarf2_linesec->shdr.sh_size;
    DWARF2_LineBegin(die->u.subprogram.sym);
    for (i = 0; i < n; i++) {
        DWARF2_LineRow(
            DWARF2_FileIndex(((PrepFile*)lines[i].pos->tokenfile)->name),
            lines[i].pos->tokenline,
            lines[i].offset,
            lines[i].flags & 1,
            (lines[i].flags & 4) != 0
        );
    }
    ELF_Append8(dwarf2_linesec, 2); // DW_LNS_advance_pc
#if ARM_BEFORE(136)
    DWARF2_AppendSLEB(
        dwarf2_linesec, (UInt32)die->u.subprogram.size / DWARF2_MIN_INSN - dwarf2_lineaddr
    );
#else
    DWARF2_AppendSLEB(dwarf2_linesec, ((UInt32)die->u.subprogram.size >> 1) - dwarf2_lineaddr);
#endif
    DWARF2_LineEnd();
    DWARF2_NewSymbol(
        dwarf2_linesec,
        ".dwarf_line.",
        die->u.subprogram.linkname,
        0,
        dwarf2_linesec->shdr.sh_size - start,
        start
    );
}

// a variable of a lexical scope, as the front end records it
typedef InfoVar DWARF2ScopeVar;
typedef InfoScope DWARF2LexScope;

// 0x557FC0: the local a scope variable is
static Object* DWARF2_FindLocal(DWARF2ScopeVar* var) {
    ObjectList* list;

    for (list = locals; list; list = list->next) {
        if (var->name == list->object->name &&
            list->object->varptr == (struct VarRecord*)var->scope) {
            return list->object;
        }
    }
    return NULL;
}

// 0x598BB0: a local's offset from the stack pointer (a header inline, out of line)
static SInt32 local_offset(Object* obj) {
    if (Exceptions_IsSavedRegisterLocal(obj)) {
        return b137_data_0063CF8C - 0x10 + obj->u.var.offset;
    }
    if (obj->u.var.info->flags & 0x80) {
        return b137_data_0063A278 + obj->u.var.offset;
    }
    return b137_data_0063A278 + b137_data_0063A17C + obj->u.var.offset;
}

// a parameter's or local's location
static void DWARF2_LocalLocation(DWARF2Die* die, Object* obj, VarInfo* vi) {
    if (DWARF2_IsRegisterPair(obj)) {
        die->u.variable.location = 1;
        die->u.variable.reghi = vi->regHi;
        die->u.variable.basereg = vi->reg;
    } else if (is_register_variable(obj)) {
        die->u.variable.location = 0;
        die->u.variable.basereg = vi->reg;
    } else {
        die->u.variable.location = 3;
        die->u.variable.basereg = frame_pointer;
        die->u.variable.offset = local_offset(obj);
        die->u.variable.sym = NULL;
    }
    die->u.variable.pos = vi->deftoken;
}

// 0x558000: a local's entry
static void DWARF2_LocalVar(DWARF2ScopeVar* var, DWARF2Die* func) {
    Object* obj;
    VarInfo* vi;
    DWARF2Die* die;

    obj = DWARF2_FindLocal(var);
    if (!obj) {
        return;
    }
    vi = obj->u.var.info;
    if (!vi) {
        return;
    }
    if (!vi->used || obj->name->name[0] == '@') {
        return;
    }
    die = DWARF2_NewDie(0x34); // DW_TAG_variable
    die->u.variable.name = obj->name;
    die->u.variable.type = DWARF2_GetType(obj->type);
    die->u.variable.local = 1;
    die->u.variable.subrparam = 0;
    die->u.variable.external = 0;
    die->u.variable.func = func;
    DWARF2_LocalLocation(die, obj, vi);
}

// 0x5580F0: whether a local lives in a register pair
int DWARF2_IsRegisterPair(Object* obj) {
    VarInfo* vi;

    vi = obj->datatype == DLOCAL ? obj->u.var.info : NULL;
    return vi && (vi->flags & 6) == 6;
}

// 0x558120: the code offset of the first instruction at or after a scope's position (b137
// compares the position's fields at +8 and +4: an InfoPosition's offset and line, a
// TStreamPos's line and offset)
static SInt32 DWARF2_CodeOffset(InfoPosition* pos) {
    PCodeBlock* block;
    PCode* pc;
    TStreamPos* srcpos;

    if (!pos) {
        CError_Internal("DWARF2.c", 0xF4A);
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->flags & 0x100) {
            continue;
        }
        for (pc = block->firstPCode; pc; pc = pc->nextPCode) {
            if (CParser_IsPosSet((TStreamPos*)pc->srcpos)) {
                srcpos = (TStreamPos*)pc->srcpos;
                if ((UInt32)srcpos->tokenline >= (UInt32)pos->sourceoffset &&
                    (UInt32)srcpos->tokenoffset >= (UInt32)pos->sourceline) {
                    return pc->offset;
                }
            }
        }
    }
    return 0;
}

// 0x5581A0: the lexical blocks and their variables
static void DWARF2_LexicalBlocks(
    DWARF2LexScope* scope, ELFSymbol* sym, DWARF2Die* func, Boolean top
) {
    DWARF2Die* prev;
    DWARF2Die* die;
    DWARF2ScopeVar* var;
    Boolean hasvars;
    InfoPosition* end;
    InfoPosition last;
    TStreamPos* lastpos;

    prev = NULL;
    for (; scope; scope = scope->next) {
        die = DWARF2_NewDie(0xB); // DW_TAG_lexical_block
        die->u.block.sym = sym;
        die->u.block.lowpc = DWARF2_CodeOffset(scope->begin);
        end = scope->end;
        if (!end) {
            // the first block's last instruction's position, read as a scope position
            lastpos = (TStreamPos*)pcbasicblocks->lastPCode->srcpos;
            last.next = NULL;
            last.sourceline = lastpos->tokenoffset;
            last.sourceoffset = lastpos->tokenline;
            end = &last;
        }
        die->u.block.highpc = DWARF2_CodeOffset(end);
        if (scope->vars || scope->children) {
            die->u.block.haschildren = 1;
        }
        if (prev) {
            prev->u.block.sibling = die;
        }
        hasvars = 0;
        if (scope->vars) {
            hasvars = 1;
            for (var = scope->vars; var; var = var->next) {
                DWARF2_LocalVar(var, func);
            }
        }
        if (!scope->children && hasvars) {
            DWARF2_NewDie(0xFFFF);
        }
        if (scope->children) {
            DWARF2_LexicalBlocks(scope->children, sym, func, 0);
        }
        prev = die;
    }
    if (!top) {
        DWARF2_NewDie(0xFFFF);
    }
}

// 0x5582C0: the function's locals: those declared outside every scope, or all of them without
// scopes
static ObjectList* DWARF2_Locals(void) {
    ObjectList* list;
    ObjectList* item;
    DWARF2ScopeVar* var;

    list = NULL;
    if (!info_unscoped_vars && !info_scopes) {
        list = locals;
    } else if (!info_unscoped_vars && info_scopes) {
        list = NULL;
    } else if (info_unscoped_vars) {
        for (var = info_unscoped_vars; var; var = var->next) {
            item = galloc(sizeof(ObjectList));
            memclrw(item, sizeof(ObjectList));
            item->object = DWARF2_FindLocal(var);
            item->next = list;
            list = item;
        }
    }
    return list;
}

// 0x558340: a function's entry, its parameters, locals, blocks and static locals, and its lines
void DWARF2_DeclareFunction(
    Object* func, TStreamPos* funcinfo, int global, ELFSymbol* sym, SInt32 size, SInt32 offset
) {
    DWARF2Die* fdie;
    DWARF2Die* die;
    ObjectList* list;
    Object* obj;
    VarInfo* vi;
    SInt32 basereg;
    SInt32 objoffset;
    SInt32 reloctype;

    if (!copts.filesyminfo || !dwarf2_cu) {
        return;
    }
    DWARF2_NewScope(2);
    dwarf2_scope = dwarf2_lastscope;
    fdie = DWARF2_NewDie(0x2E); // DW_TAG_subprogram
    if ((func->qual & 0x80000) && strcmp(func->name->name, "main")) {
        fdie->u.subprogram.name = GetHashNameNode(CError_GetObjectName(func));
    } else {
        fdie->u.subprogram.name = func->name;
    }
    fdie->u.subprogram.member = 0;
    fdie->u.subprogram.linkname = CMangler_GetLinkName(func);
    fdie->u.subprogram.type = DWARF2_GetType(TYPE_FUNC(func->type)->functype);
    fdie->u.subprogram.sym = sym;
    fdie->u.subprogram.size = size;
    if (CParser_HasInternalLinkage(func)) {
        fdie->u.subprogram.external = 0;
    } else if (func->qual & Q_IMPLICIT_WEAK) {
        fdie->u.subprogram.external = 0xD;
    } else if (func->qual & Q_WEAK) {
        fdie->u.subprogram.external = 0xE;
    } else {
        fdie->u.subprogram.external = 1;
    }
    if (!dwarf2_firstfunc) {
        dwarf2_firstfunc = fdie;
    }
    dwarf2_lastfunc = fdie;

    for (list = arguments; list; list = list->next) {
        obj = list->object;
        vi = obj->u.var.info;
        if (!vi->used || obj->name->name[0] == '@') {
            continue;
        }
        die = DWARF2_NewDie(5); // DW_TAG_formal_parameter
        die->u.variable.name = obj->name;
        die->u.variable.type = DWARF2_GetType(obj->type);
        die->u.variable.local = 1;
        die->u.variable.subrparam = 0;
        die->u.variable.external = 0;
        die->u.variable.func = fdie;
        die->u.variable.pos = vi->deftoken;
        DWARF2_LocalLocation(die, obj, vi);
    }

    for (list = DWARF2_Locals(); list; list = list->next) {
        obj = list->object;
        if (!obj) {
            continue;
        }
        vi = obj->u.var.info;
        if (!vi || !vi->used || obj->name->name[0] == '@') {
            continue;
        }
        die = DWARF2_NewDie(0x34); // DW_TAG_variable
        die->u.variable.name = obj->name;
        die->u.variable.type = DWARF2_GetType(obj->type);
        die->u.variable.local = 1;
        die->u.variable.subrparam = 0;
        die->u.variable.external = 0;
        die->u.variable.func = fdie;
        DWARF2_LocalLocation(die, obj, vi);
    }

    DWARF2_LexicalBlocks(info_scopes, sym, fdie, 1);

    for (list = dwarf2_statics; list; list = list->next) {
        obj = list->object;
        if (obj->debugInfo.entry || !obj->u.var.info) {
            continue;
        }
        vi = obj->u.var.info;
        die = DWARF2_NewDie(0x34);
        die->u.variable.name = obj->name;
        die->u.variable.type = DWARF2_GetType(obj->type);
        obj->debugInfo.entry = (struct DwarfNode*)die;
        die->u.variable.name = obj->name;
        die->u.variable.linkname = CMangler_GetLinkName(obj);
        die->u.variable.type = DWARF2_GetType(obj->type);
        ObjGen_GetObjectAddress(obj, &basereg, &objoffset, &reloctype);
        if (basereg != -1) {
            die->u.variable.location = 3;
            die->u.variable.reloctype = reloctype;
        } else {
            die->u.variable.location = 4;
            die->u.variable.reloctype = reloctype;
        }
        die->u.variable.offset = 0;
        die->u.variable.sym = ObjGen_GetELFSymbol(obj);
        die->u.variable.pos = vi->deftoken;
    }

    if (dwarf2_scope->last != fdie) {
        fdie->u.subprogram.end = DWARF2_NewDie(0xFFFF);
    }
    dwarf2_statics = NULL;
    if (CParser_IsPosSet(funcinfo)) {
        fdie->u.subprogram.file = ((PrepFile*)funcinfo->tokenfile)->name;
        fdie->u.subprogram.line = funcinfo->tokenline;
    } else {
        fdie->u.subprogram.file = NULL;
        fdie->u.subprogram.line = 0;
    }
    dwarf2_cu->u.compileunit.lastfunc = fdie;
    DWARF2_FunctionLines(fdie);
}

// 0x5587E0: a global variable's entry, once
void DWARF2_DeclareData(Object* obj, Boolean global, ELFSymbol* sym, SInt32 size) {
    DWARF2Die* die;
    TStreamPos pos;
    SInt32 reloctype;
    SInt32 offset;
    SInt32 basereg;

    if (!copts.filesyminfo || !dwarf2_cuscope) {
        return;
    }
    if (obj->debugInfo.entry) {
        return;
    }
    if (obj->name->name[0] == '@') {
        return;
    }
    if (obj->type->type == TYPEMEMBERPOINTER) {
        return;
    }
    dwarf2_scope = dwarf2_cuscope;
    die = DWARF2_NewDie(0x34); // DW_TAG_variable
    obj->debugInfo.entry = (struct DwarfNode*)die;
    die->u.variable.name = obj->name;
    die->u.variable.linkname = CMangler_GetLinkName(obj);
    die->u.variable.type = DWARF2_GetType(obj->type);
    die->u.variable.local = 0;
    if (CParser_HasInternalLinkage(obj)) {
        die->u.variable.external = 0;
    } else if (obj->qual & Q_IMPLICIT_WEAK) {
        die->u.variable.external = 0xD;
    } else if (obj->qual & Q_WEAK) {
        die->u.variable.external = 0xE;
    } else {
        die->u.variable.external = 1;
    }
    die->u.variable.func = NULL;
    ObjGen_GetObjectAddress(obj, &basereg, &offset, &reloctype);
    if (basereg != -1) {
        die->u.variable.location = 3;
        die->u.variable.basereg = basereg;
    } else {
        die->u.variable.location = 4;
    }
    die->u.variable.offset = offset;
    die->u.variable.reloctype = reloctype;
    die->u.variable.sym = sym;
    pos = *(TStreamPos*)&symdecltoken.tokenfile;
    CPrep_FlattenSourcePos(&pos);
    die->u.variable.pos = pos;
}

// 0x558950: the setup, when the object gets debugging information
void DWARF2_Setup(void) {
    int i;

    if (!copts.filesyminfo) {
        return;
    }
    dwarf2_scopes = NULL;
    dwarf2_lastscope = NULL;
    dwarf2_scope = NULL;
    dwarf2_x5c6 = 0;
    dwarf2_x616 = 0;
    dwarf2_globals = NULL;
    DWARF2_NewScope(1);
    dwarf2_scope = dwarf2_cuscope = dwarf2_lastscope;
    dwarf2_cu = DWARF2_NewDie(0x11); // DW_TAG_compile_unit
    dwarf2_info = ELF_NewSection(".debug_info", SHT_PROGBITS, 0);
    dwarf2_relinfo = ELF_NewSection(".rel.debug_info", SHT_RELA, 0);
    dwarf2_macinfo = ELF_NewSection(".debug_macinfo", SHT_PROGBITS, 0);
    dwarf2_loc = ELF_NewSection(".debug_loc", SHT_PROGBITS, 0);
    dwarf2_relloc = ELF_NewSection(" rel.debug_loc", SHT_RELA, 0);
    dwarf2_linesec = ELF_NewSection(".debug_line", SHT_PROGBITS, 0);
    dwarf2_relline = ELF_NewSection(".rel.debug_line", SHT_RELA, 0);
    dwarf2_frame = ELF_NewSection(".debug_line", SHT_PROGBITS, 0); // b137's name for it
    dwarf2_relframe = ELF_NewSection(".rel.debug_line", SHT_RELA, 0);
    dwarf2_pubnames = ELF_NewSection(".debug_pubnames", SHT_PROGBITS, 0);
    dwarf2_aranges = ELF_NewSection(".debug_aranges", SHT_PROGBITS, 0);
    dwarf2_abbrev = ELF_NewSection(".debug_abbrev", SHT_PROGBITS, 0);
    ELF_SetRelSection(dwarf2_info, dwarf2_relinfo);
    dwarf2_info->shdr.sh_addralign = 0;
    ELF_SetRelSection(dwarf2_loc, dwarf2_relloc);
    dwarf2_linesec->shdr.sh_addralign = 0;
    ELF_SetRelSection(dwarf2_linesec, dwarf2_relline);
    dwarf2_linesec->shdr.sh_addralign = 0;
    ELF_SetRelSection(dwarf2_frame, dwarf2_relframe);
    dwarf2_frame->shdr.sh_addralign = 0;
    dwarf2_infosym = ELF_NewUndefinedSymbol(".debug_info", dwarf2_info->index, 0, 3, 0, 0);
    dwarf2_linesym = ELF_NewUndefinedSymbol(".debug_line", dwarf2_linesec->index, 0, 3, 0, 0);
    dwarf2_framesym = ELF_NewUndefinedSymbol(".debug_frame", dwarf2_frame->index, 0, 3, 0, 0);
    dwarf2_abbrevsym = ELF_NewUndefinedSymbol(".debug_abbrev", dwarf2_abbrev->index, 0, 3, 0, 0);
    dwarf2_types = dwarf2_lasttype = NULL;
    dwarf2_nextabbrev = 0x80;
    dwarf2_curabbrev.code = -1;
    dwarf2_curabbrev.tag = 0;
    dwarf2_curabbrev.children = 0;
    dwarf2_curabbrev.nattrs = 0;
    dwarf2_curabbrev.attrs = dwarf2_curabbrev.buf;
    dwarf2_curabbrev.next = NULL;
    for (i = 0; i < DWARF2_ABBREV_BUCKETS; i++) {
        dwarf2_abbrevs[i] = NULL;
    }
    dwarf2_dirs = dwarf2_lastdir = NULL;
    dwarf2_ndirs = 0;
    dwarf2_files = dwarf2_lastfile = NULL;
    dwarf2_nfiles = 0;
    dwarf2_firstfunc = dwarf2_lastfunc = NULL;
}

// 0x558D00: the entries of every scope, the public names and the lengths of the sections
void DWARF2_Finish(void) {
    DWARF2Scope* scope;
    DWARF2Type* type;
    DWARF2Die* cu;
    DWARF2Die* die;
    DWARF2Die* end;
    UInt32 size;

    dwarf2_scope = dwarf2_cuscope;
    if (!copts.filesyminfo || !dwarf2_scope) {
        return;
    }
    if (!preprocessor_files) {
        return;
    }

    for (type = dwarf2_types; type; type = type->next) {
        if (!type->written) {
            DWARF2_TypeEntry(type);
        }
    }
    cu = dwarf2_scope->first;
    NameHashExportReset();
    DWARF2_InfoHeader();
    DWARF2_LineHeader();

    for (scope = dwarf2_scopes; scope; scope = scope->next) {
        dwarf2_scope = scope;
        if (scope->kind == 2) {
            die = scope->first;
            if (scope->next) {
                die->u.subprogram.nextfunc = scope->next->first;
            }
            DWARF2_LineProgram(die);
        }
        for (die = scope->first; die; die = die->next) {
            DWARF2_WriteEntry(die);
        }
        for (die = scope->first; die; die = die->next) {
            DWARF2_EntrySymbols(die);
        }
        for (die = scope->first; die; die = die->next) {
            DWARF2_EntryRelocs(die);
        }
    }

    dwarf2_scope = dwarf2_cuscope;
    end = DWARF2_NewDie(0xFFFF);
    DWARF2_WriteEntry(end);
    for (scope = dwarf2_scopes; scope; scope = scope->next) {
        dwarf2_scope = scope;
        if (scope->kind == 2) {
            die = scope->first;
            DWARF2_Reloc(
                die->u.subprogram.siblingpos,
                dwarf2_infosym,
                die->u.subprogram.nextfunc ? die->u.subprogram.nextfunc->offset : end->offset
            );
        }
    }

    if (dwarf2_firstfunc) {
        ELF_AddReloc(
            2, dwarf2_infosym, cu->u.compileunit.lowpcpos, dwarf2_firstfunc->u.subprogram.sym, 0
        );
        size = dwarf2_rela ? dwarf2_lastfunc->u.subprogram.size : 0;
        ELF_AddReloc(
            2, dwarf2_infosym, cu->u.compileunit.highpcpos, dwarf2_lastfunc->u.subprogram.sym, size
        );
        if (dwarf2_rela) {
            *(UInt32*)(*dwarf2_info->data.data + cu->u.compileunit.highpcpos) =
                CTool_EndianConvertWord32(size);
        }
    }
    DWARF2_Reloc(cu->u.compileunit.stmtlistpos, dwarf2_linesym, 0);
    DWARF2_WriteAbbrevs();
    ELF_Set32(dwarf2_linesec, dwarf2_lineheader, dwarf2_linesec->shdr.sh_size - 4);
    DWARF2_PubnamesHeader();

    dwarf2_scope = dwarf2_cuscope;
    for (die = dwarf2_scope->first; die; die = die->next) {
        if (die->tag == 0x34 && die->u.variable.external) {
            DWARF2_Pubname(die->u.variable.name, die->offset);
        }
    }
    ELF_Append32(dwarf2_pubnames, 0);
    ELF_Set32(dwarf2_info, 0, dwarf2_info->shdr.sh_size - 4);
    ELF_Set32(dwarf2_pubnames, 0, dwarf2_pubnames->shdr.sh_size - 4);
    ELF_Set32(dwarf2_pubnames, 10, dwarf2_info->shdr.sh_size - 4);
}
