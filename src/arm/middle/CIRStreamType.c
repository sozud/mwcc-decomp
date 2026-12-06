#include "arm/CIRStream.h"
#include "compiler/CError.h"
#include "compiler/CMachine.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/CScope.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/types.h"
#include <string.h>

// mwccarm 3.0's IR stream primitives (0x5410E0..0x5413C0). b137 has no
// assert in them; they sit before CIRStreamType.c's first assert function.
// A value is written to CIRStream_Buffer, and read back from a byte pointer
// that each reader returns advanced:
//   byte      1 byte
//   16-bit    2 bytes, as they are in memory
//   SInt32    1 signed byte for -127..127, else 0x80 and the 4 bytes
//   UInt32    1 byte below 0xFF, else 0xFF and the 4 bytes
//   string    the length plus one as a UInt32 (0: NULL), then the
//             characters without the terminator

void CIRStream_WriteByte(char v) {
    AppendGListByte(&CIRStream_Buffer, v);
}

void CIRStream_WriteSInt16(SInt16 v) {
    AppendGListData(&CIRStream_Buffer, &v, 2);
}

char* CIRStream_ReadSInt16(char* p, SInt16* v) {
    char* d = (char*)v;

    d[0] = p[0];
    d[1] = p[1];
    return p + 2;
}

void CIRStream_WriteUInt16(UInt16 v) {
    AppendGListData(&CIRStream_Buffer, &v, 2);
}

char* CIRStream_ReadUInt16(char* p, UInt16* v) {
    char* d = (char*)v;

    d[0] = p[0];
    d[1] = p[1];
    return p + 2;
}

void CIRStream_WriteSInt32(SInt32 v) {
    if (v >= -127 && v <= 127) {
        AppendGListByte(&CIRStream_Buffer, v);
    } else {
        AppendGListByte(&CIRStream_Buffer, -128);
        AppendGListData(&CIRStream_Buffer, &v, 4);
    }
}

char* CIRStream_ReadSInt32(char* p, SInt32* v) {
    if (*p != (char)0x80) {
        *v = *p++;
    } else {
        ((char*)v)[0] = p[1];
        ((char*)v)[1] = p[2];
        ((char*)v)[2] = p[3];
        ((char*)v)[3] = p[4];
        p += 5;
    }
    return p;
}

void CIRStream_WriteUInt32(UInt32 v) {
    if (v < 0xFF) {
        AppendGListByte(&CIRStream_Buffer, v);
    } else {
        AppendGListByte(&CIRStream_Buffer, -1);
        AppendGListData(&CIRStream_Buffer, &v, 4);
    }
}

char* CIRStream_ReadUInt32(char* p, UInt32* v) {
    if (*p != (char)0xFF) {
        *v = (unsigned char)*p++;
    } else {
        ((char*)v)[0] = p[1];
        ((char*)v)[1] = p[2];
        ((char*)v)[2] = p[3];
        ((char*)v)[3] = p[4];
        p += 5;
    }
    return p;
}

void CIRStream_WriteData(const void* data, SInt32 size) {
    AppendGListData(&CIRStream_Buffer, data, size);
}

char* CIRStream_ReadData(char* p, void* data, SInt32 size) {
    memcpy(data, p, size);
    return p + size;
}

void CIRStream_WriteString(const char* str) {
    SInt32 len;

    if (str) {
        len = (strlen)(str);
        CIRStream_WriteUInt32(len + 1);
        CIRStream_WriteData(str, len);
    } else {
        CIRStream_WriteUInt32(0);
    }
}

char* CIRStream_ReadString(char* p, char** str, Boolean global) {
    UInt32 size;

    p = CIRStream_ReadUInt32(p, &size);
    if (size) {
        if (global) {
            *str = galloc(size);
        } else {
            *str = lalloc(size);
        }
        p = CIRStream_ReadData(p, *str, size - 1);
        (*str)[size - 1] = 0;
    } else {
        *str = NULL;
    }
    return p;
}

void CIRStream_WriteName(HashNameNode* name) {
    CIRStream_WriteString(name ? name->name : NULL);
}

char* CIRStream_ReadName(char* p, HashNameNode** name) {
    char* str;

    p = CIRStream_ReadString(p, &str, FALSE);
    *name = str ? GetHashNameNode(str) : NULL;
    return p;
}

// the namespaces the stream names (0x63A84C), each with its number (0x63CCA8 counts them)
CIRStreamScope* CIRStream_Scopes;
UInt32 CIRStream_NumScopes;

// 0x541500: a namespace: 0 none, 1 the global one, 2 one already written (its number), 3 a new
// one (its parent and its name), 4 a class's (the class)
void CIRStream_WriteScope(NameSpace* nspace) {
    CIRStreamScope* scope;

    if (!nspace) {
        CIRStream_WriteByte(0);
        return;
    }
    if (nspace == cscope_root) {
        CIRStream_WriteByte(1);
        return;
    }
    if (nspace->theclass) {
        CIRStream_WriteByte(4);
        CIRStream_WriteType(TYPE(nspace->theclass));
        return;
    }
    for (scope = CIRStream_Scopes; scope; scope = scope->next) {
        if (scope->nspace == nspace) {
            CIRStream_WriteByte(2);
            CIRStream_WriteUInt32(scope->id);
            return;
        }
    }
    scope = lalloc(sizeof(CIRStreamScope));
    scope->next = CIRStream_Scopes;
    scope->nspace = nspace;
    scope->id = CIRStream_NumScopes++;
    CIRStream_Scopes = scope;
    CIRStream_WriteByte(3);
    CIRStream_WriteScope(nspace->parent);
    CIRStream_WriteName(nspace->name);
}

// 0x5415D0: a new namespace is looked up by name in its parent, and made there if need be
char* CIRStream_ReadScope(char* p, NameSpace** result) {
    NameSpaceObjectList* list;
    NameSpaceObjectList* last;
    CIRStreamScope* scope;
    NameSpace* nspace;
    HashNameNode* name;
    NameSpace* parent;
    ObjNameSpace* obj;
    UInt32 id;
    Type* type;

    switch (*p++) {
        case 0:
            *result = NULL;
            break;
        case 1:
            *result = cscope_root;
            break;
        case 3:
            id = CIRStream_NumScopes++;
            p = CIRStream_ReadScope(p, &parent);
            p = CIRStream_ReadName(p, &name);
            for (list = CScope_FindQualName(parent, name); list; list = list->next) {
                if (list->object->otype == OT_NAMESPACE) {
                    nspace = OBJ_NAMESPACE(list->object)->nspace;
                    goto found;
                }
            }
            nspace = CScope_NewHashNameSpace(name);
            nspace->parent = parent;
            obj = galloc(sizeof(ObjNameSpace));
            memclrw(obj, sizeof(ObjNameSpace));
            obj->otype = OT_NAMESPACE;
            obj->nspace = nspace;
            if (list) {
                for (last = list; last->next; last = last->next) {}
                last->next = galloc(sizeof(NameSpaceObjectList));
                memclrw(last->next, sizeof(NameSpaceObjectList));
                list = last->next;
            } else {
                list = CScope_InsertName(parent, name);
            }
            list->object = OBJ_BASE(obj);
found:
            *result = nspace;
            scope = lalloc(sizeof(CIRStreamScope));
            scope->next = CIRStream_Scopes;
            scope->nspace = nspace;
            scope->id = id;
            CIRStream_Scopes = scope;
            break;
        case 2:
            p = CIRStream_ReadUInt32(p, &id);
            for (scope = CIRStream_Scopes;; scope = scope->next) {
                CError_ASSERT(261, scope);
                if (scope->id == id) {
                    break;
                }
            }
            *result = scope->nspace;
            break;
        case 4:
            p = CIRStream_ReadType(p, &type);
            *result = TYPE_CLASS(type)->nspace;
            break;
        default:
            CError_FATAL(276);
    }
    return p;
}

// the types the stream numbers: ids below CIRSTREAM_TYPE_FIRST are fixed, the others index this
// table (0x63A2AC), filled as the records are read (0x63A354 counts them)
Type** CIRStream_Types;
UInt32 CIRStream_NumTypes;

// 0x541B10: the next record's id is the type's
static UInt32 CIRStream_AddType(Type* type) {
    CIRStream_Types[CIRStream_NumTypes - CIRSTREAM_TYPE_FIRST] = type;
    return CIRStream_NumTypes++;
}

// 0x5428F0: a function type's result, qualifiers, flags and arguments (the arguments: 0 or 1, a
// named one and its is_array; 2 the ellipsis; 3 an old-style list)
static char* CIRStream_ReadFuncBody(char* p, TypeFunc* tfunc) {
    UInt32 count;
    FuncArg** link;
    FuncArg* arg;
    char kind;

    CIRStream_AddType(TYPE(tfunc));
    tfunc->type = TYPEFUNC;
    p = CIRStream_ReadType(p, &tfunc->functype);
    p = CIRStream_ReadUInt32(p, &tfunc->qual);
    p = CIRStream_ReadUInt32(p, &tfunc->flags);
    p = CIRStream_ReadUInt16(p, &tfunc->unk1A);
    p = CIRStream_ReadUInt16(p, &tfunc->unk1C);
    p = CIRStream_ReadUInt32(p, &count);
    link = &tfunc->args;
    for (; count; count--) {
        kind = *p++;
        switch (kind) {
            case 0:
            case 1:
                arg = galloc(sizeof(FuncArg));
                memclrw(arg, sizeof(FuncArg));
                arg->is_array = kind;
                p = CIRStream_ReadName(p, &arg->name);
                p = CIRStream_ReadType(p, &arg->type);
                p = CIRStream_ReadUInt32(p, &arg->qual);
                p = CIRStream_ReadSInt16(p, &arg->sclass);
                *link = arg;
                link = &arg->next;
                break;
            case 2:
                CError_ASSERT(1194, count == 1);
                *link = &elipsis;
                break;
            case 3:
                CError_ASSERT(1199, count == 1);
                *link = &oldstyle;
                break;
            default:
                CError_FATAL(1204);
        }
    }
    return p;
}

// 0x542A40
static char* CIRStream_ReadFuncType(char* p, Type** type) {
    TypeFunc* tfunc;

    tfunc = galloc(sizeof(TypeFunc));
    memclrw(tfunc, sizeof(TypeFunc));
    *type = TYPE(tfunc);
    return CIRStream_ReadFuncBody(p, tfunc);
}

// 0x542A70: a member function's type: a function's, then its class, vtable index and is_static
static char* CIRStream_ReadMethodType(char* p, Type** type) {
    TypeMemberFunc* tmeth;

    tmeth = galloc(sizeof(TypeMemberFunc));
    memclrw(tmeth, sizeof(TypeMemberFunc));
    *type = TYPE(tmeth);
    p = CIRStream_ReadFuncBody(p, TYPE_FUNC(tmeth));
    p = CIRStream_ReadType(p, (Type**)&tmeth->theclass);
    p = CIRStream_ReadSInt32(p, &tmeth->vtbl_index);
    tmeth->is_static = *p++;
    return p;
}

// 0x542AD0
static UInt32 CIRStream_WriteBitfieldType(TypeBitfield* tbitfield) {
    UInt32 id;

    id = CIRStream_NumTypes++;
    CIRStream_WriteByte(CIRSTREAM_TYPE_BITFIELD);
    CIRStream_WriteType(tbitfield->bitfieldtype);
    CIRStream_WriteByte(tbitfield->offset);
    CIRStream_WriteByte(tbitfield->bitlength);
    return id;
}

// 0x542B10
static char* CIRStream_ReadBitfieldType(char* p, Type** type) {
    TypeBitfield* tbitfield;

    tbitfield = galloc(CIRSTREAM_BITFIELD_SIZE);
    memclrw(tbitfield, CIRSTREAM_BITFIELD_SIZE);
    *type = TYPE(tbitfield);
    CIRStream_AddType(TYPE(tbitfield));
    tbitfield->type = TYPEBITFIELD;
    p = CIRStream_ReadType(p, &tbitfield->bitfieldtype);
    tbitfield->size = tbitfield->bitfieldtype->size;
    tbitfield->offset = p[0];
    tbitfield->bitlength = p[1];
    return p + 2;
}

// 0x542B70: a member pointer type, once per distinct type (the hash table at 0x63D7F2)
static UInt32 CIRStream_WriteMemberPointerType(TypeMemberPointer* tmptr) {
    int hash;
    CIRStreamTypeHashEntry* entry;
    UInt32 id;

    hash = CPrec_PointerHash(TYPE_POINTER(tmptr));
    if ((entry = b137_func_0049C6B0(&b137_data_0063D7F2, tmptr, hash))) {
        return entry->id;
    }
    id = CIRStream_NumTypes++;
    b137_func_0049C710(&b137_data_0063D7F2, tmptr, hash, id);
    CIRStream_WriteByte(CIRSTREAM_TYPE_MEMBERPOINTER);
    CIRStream_WriteSInt32(tmptr->size);
    CIRStream_WriteType(tmptr->ty1);
    CIRStream_WriteType(tmptr->ty2);
    CIRStream_WriteUInt32(tmptr->qual);
    return id;
}

// 0x542BF0
static char* CIRStream_ReadMemberPointerType(char* p, Type** type) {
    TypeMemberPointer* tmptr;

    tmptr = galloc(sizeof(TypeMemberPointer));
    memclrw(tmptr, sizeof(TypeMemberPointer));
    *type = TYPE(tmptr);
    CIRStream_AddType(TYPE(tmptr));
    tmptr->type = TYPEMEMBERPOINTER;
    p = CIRStream_ReadSInt32(p, &tmptr->size);
    p = CIRStream_ReadType(p, &tmptr->ty1);
    p = CIRStream_ReadType(p, &tmptr->ty2);
    p = CIRStream_ReadUInt32(p, &tmptr->qual);
    return p;
}

// 0x542C60: a pointer type, with its qualifiers when it has any but 0x100000
static UInt32 CIRStream_WritePointerType(TypePointer* tptr) {
    int hash;
    CIRStreamTypeHashEntry* entry;
    UInt32 qual;
    UInt32 id;

    hash = CPrec_PointerHash(tptr);
    if ((entry = b137_func_0049C6B0(&b137_data_0063D7F2, tptr, hash))) {
        return entry->id;
    }
    id = CIRStream_NumTypes++;
    b137_func_0049C710(&b137_data_0063D7F2, tptr, hash, id);
    if ((qual = tptr->qual & ~0x100000)) {
        CIRStream_WriteByte(CIRSTREAM_TYPE_QUALPOINTER);
        CIRStream_WriteUInt32(qual);
    } else {
        CIRStream_WriteByte(CIRSTREAM_TYPE_POINTER);
    }
    CIRStream_WriteType(tptr->target);
    return id;
}

// 0x542CE0
static char* CIRStream_ReadPointerType(char* p, Type** type, Boolean hasQual) {
    TypePointer* tptr;

    tptr = galloc(sizeof(TypePointer));
    memclrw(tptr, sizeof(TypePointer));
    *type = TYPE(tptr);
    CIRStream_AddType(TYPE(tptr));
    tptr->type = TYPEPOINTER;
    if (hasQual) {
        p = CIRStream_ReadUInt32(p, &tptr->qual);
    }
    p = CIRStream_ReadType(p, &tptr->target);
    tptr->size = b137_func_0047ECA0(tptr->target);
    return p;
}

// 0x542D40: an array type (b137's array type has more after the pointer's fields)
static UInt32 CIRStream_WriteArrayType(CIRStreamArrayType* tarray) {
    int hash;
    CIRStreamTypeHashEntry* entry;
    UInt32 id;

    hash = CPrec_PointerHash(TYPE_POINTER(tarray));
    if ((entry = b137_func_0049C6B0(&b137_data_0063D7F2, tarray, hash))) {
        return entry->id;
    }
    id = CIRStream_NumTypes++;
    b137_func_0049C710(&b137_data_0063D7F2, tarray, hash, id);
    CIRStream_WriteByte(CIRSTREAM_TYPE_ARRAY);
    CIRStream_WriteSInt32(tarray->size);
    CIRStream_WriteType(tarray->target);
    CIRStream_WriteUInt32(tarray->qual);
    CIRStream_WriteSInt32(tarray->xE);
    CIRStream_WriteByte(tarray->x12);
    CIRStream_WriteByte(tarray->x13);
    return id;
}

// 0x542DE0
static char* CIRStream_ReadArrayType(char* p, Type** type) {
    CIRStreamArrayType* tarray;

    tarray = galloc(sizeof(CIRStreamArrayType));
    memclrw(tarray, sizeof(CIRStreamArrayType));
    *type = TYPE(tarray);
    CIRStream_AddType(TYPE(tarray));
    tarray->type = TYPEARRAY;
    p = CIRStream_ReadSInt32(p, &tarray->size);
    p = CIRStream_ReadType(p, &tarray->target);
    p = CIRStream_ReadUInt32(p, &tarray->qual);
    p = CIRStream_ReadSInt32(p, &tarray->xE);
    tarray->x12 = p[0];
    tarray->x13 = p[1];
    return p + 2;
}

// 0x542E60: the type's record (written once), and its id
static UInt32 CIRStream_WriteTypeRecord(Type* type) {
    if (!type) {
        return CIRSTREAM_TYPE_NULL;
    }
    switch (type->type) {
        default:
            CError_FATAL(1463);
        case TYPELABEL:
        case TYPETEMPLATE:
        case TYPEOBJCID:
        case TYPETEMPLDEPEXPR:
            CError_FATAL(1469);
        case TYPEVOID:
            return CIRSTREAM_TYPE_VOID;
        case TYPEINT:
        case TYPEFLOAT:
            return TYPE_INTEGRAL(type)->integral;
        case TYPEENUM:
            return b137_func_005417B0(TYPE_ENUM(type));
        case TYPESTRUCT:
            return b137_func_00541B40(TYPE_STRUCT(type));
        case TYPECLASS:
            return b137_func_00541FF0(TYPE_CLASS(type));
        case TYPEFUNC:
            return b137_func_00542780(TYPE_FUNC(type));
        case TYPEBITFIELD:
            return CIRStream_WriteBitfieldType(TYPE_BITFIELD(type));
        case TYPEMEMBERPOINTER:
            return CIRStream_WriteMemberPointerType(TYPE_MEMBER_POINTER(type));
        case TYPEPOINTER:
            return CIRStream_WritePointerType(TYPE_POINTER(type));
        case TYPEARRAY:
            return CIRStream_WriteArrayType((CIRStreamArrayType*)type);
        case TYPEILLEGAL:
            return CIRSTREAM_TYPE_ILLEGAL;
    }
}

// 0x542F00: a type: its id (the void, illegal and integral types have fixed ones); in whole-program
// mode its record goes into the stream the first time, else the type is a reference (kind 0)
void CIRStream_WriteType(Type* type) {
    CIRStreamRef* ref;
    SInt32 size;
    UInt32 id;

    if (CIRStream_WriteTypeRecords) {
        size = CIRStream_Buffer.size;
        id = CIRStream_WriteTypeRecord(type);
        if (size == CIRStream_Buffer.size) {
            CIRStream_WriteUInt32(id);
        }
        return;
    }
    if (!type) {
        CIRStream_WriteUInt32(CIRSTREAM_TYPE_NULL);
        return;
    }
    switch (type->type) {
        case TYPEINT:
        case TYPEFLOAT:
            CIRStream_WriteUInt32(TYPE_INTEGRAL(type)->integral);
            return;
        case TYPEILLEGAL:
            CIRStream_WriteUInt32(CIRSTREAM_TYPE_ILLEGAL);
            return;
        case TYPEVOID:
            CIRStream_WriteUInt32(CIRSTREAM_TYPE_VOID);
            return;
    }
    for (ref = CIRStream_Refs;; ref = ref->next) {
        if (!ref) {
            ref = lalloc(sizeof(CIRStreamRef));
            ref->next = CIRStream_Refs;
            ref->id = CIRStream_NumRefs++;
            ref->kind = 0;
            ref->ptr = type;
            CIRStream_Refs = ref;
            break;
        }
        if (ref->ptr == type && ref->kind == 0) {
            break;
        }
    }
    CIRStream_WriteUInt32(CIRSTREAM_TYPE_REF);
    CIRStream_WriteUInt32(ref->id);
}

// 0x543000: a type; a record read before its class is complete (kind -2) keeps a list of the
// places that point to it
char* CIRStream_ReadType(char* p, Type** type) {
    UInt32 id;
    CIRStreamTypeFixup* fixup;

    p = CIRStream_ReadUInt32(p, &id);
    if (id >= CIRSTREAM_TYPE_FIRST) {
        CError_ASSERT(1634, id < CIRStream_NumTypes);
        *type = CIRStream_Types[id - CIRSTREAM_TYPE_FIRST];
        CError_ASSERT(1635, *type);
        if ((*type)->type == CIRSTREAM_TYPE_PENDING) {
            fixup = lalloc(sizeof(CIRStreamTypeFixup));
            fixup->next = ((CIRStreamPendingType*)*type)->fixups;
            fixup->type = type;
            ((CIRStreamPendingType*)*type)->fixups = fixup;
        }
        return p;
    }
    switch (id) {
        case IT_BOOL:
            *type = TYPE(&stbool);
            break;
        case IT_CHAR:
            *type = TYPE(&stchar);
            break;
        case IT_SCHAR:
            *type = TYPE(&stsignedchar);
            break;
        case IT_UCHAR:
            *type = TYPE(&stunsignedchar);
            break;
        case IT_WCHAR_T:
            *type = TYPE(&stwchar);
            break;
        case IT_SHORT:
            *type = TYPE(&stsignedshort);
            break;
        case IT_USHORT:
            *type = TYPE(&stunsignedshort);
            break;
        case IT_INT:
            *type = TYPE(&stsignedint);
            break;
        case IT_UINT:
            *type = TYPE(&stunsignedint);
            break;
        case IT_LONG:
            *type = TYPE(&stsignedlong);
            break;
        case IT_ULONG:
            *type = TYPE(&stunsignedlong);
            break;
        case IT_LONGLONG:
            *type = TYPE(&stsignedlonglong);
            break;
        case IT_ULONGLONG:
            *type = TYPE(&stunsignedlonglong);
            break;
        case IT_FLOAT:
            *type = TYPE(&stfloat);
            break;
        case IT_SHORTDOUBLE:
            *type = TYPE(&stshortdouble);
            break;
        case IT_DOUBLE:
            *type = TYPE(&stdouble);
            break;
        case IT_LONGDOUBLE:
            *type = TYPE(&stlongdouble);
            break;
        case 17:
        case 18:
        case 19:
        case 20:
        case 21:
        case 22:
        case 23:
        case 24:
            CError_FATAL(1682);
        case CIRSTREAM_TYPE_NULL:
            *type = NULL;
            break;
        case CIRSTREAM_TYPE_ILLEGAL:
            *type = TYPE(&stillegal);
            break;
        case CIRSTREAM_TYPE_VOID:
            *type = TYPE(&stvoid);
            break;
        case CIRSTREAM_TYPE_REF:
            p = CIRStream_ReadUInt32(p, &id);
            CError_ASSERT(
                1691, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 0
            );
            *type = CIRStream_ReadTable->refs[id].ptr;
            break;
        case CIRSTREAM_TYPE_POINTER:
            return CIRStream_ReadPointerType(p, type, FALSE);
        case CIRSTREAM_TYPE_QUALPOINTER:
            return CIRStream_ReadPointerType(p, type, TRUE);
        case CIRSTREAM_TYPE_ARRAY:
            return CIRStream_ReadArrayType(p, type);
        case CIRSTREAM_TYPE_ENUM:
            return b137_func_00541880(p, type);
        case CIRSTREAM_TYPE_STRUCT:
            return b137_func_00541CA0(p, type);
        case CIRSTREAM_TYPE_CLASS:
            return b137_func_00542200(p, type);
        case CIRSTREAM_TYPE_FUNC:
            return CIRStream_ReadFuncType(p, type);
        case CIRSTREAM_TYPE_METHOD:
            return CIRStream_ReadMethodType(p, type);
        case CIRSTREAM_TYPE_MEMBERPOINTER:
            return CIRStream_ReadMemberPointerType(p, type);
        case CIRSTREAM_TYPE_BITFIELD:
            return CIRStream_ReadBitfieldType(p, type);
        default:
            CError_FATAL(1740);
    }
    return p;
}
