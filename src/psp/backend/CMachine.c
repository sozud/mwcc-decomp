#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include "compiler/CMachine.h"
#include "compiler/CClass.h"
#include "compiler/CInt64.h"
#include "compiler/tokens.h"
#include "compiler/ScanFloat.h"
#include "compiler/CompilerTools.h"
#include <stdio.h>
#include <string.h>
#ifndef __MWERKS__
#include "x87.h" // native: x87 extended-precision constant folding in software
#endif

// mwccpsp 3.0.1 CMachine.c (MIPS)

extern SInt32 data_00624FD4; // maximum alignment, if any

#if MWCCPS2
// b210: integral 17 (the 128-bit int) is aligned by size and has no float
// special case; the case bodies follow b210's layout
SInt16 CMach_GetTypeAlign(Type* type) {
    SInt32 align;

restart:
    switch (type->type) {
        case TYPEVOID:
            return 4;
        case TYPEFUNC:
            return 0;
        case TYPEENUM:
            type = TYPE_ENUM(type)->enumtype;
        case TYPEINT:
            switch (TYPE_INTEGRAL(type)->integral) {
                case IT_BOOL:
                case IT_CHAR:
                case IT_SCHAR:
                case IT_UCHAR:
                case IT_WCHAR_T:
                case IT_SHORT:
                case IT_USHORT:
                case IT_INT:
                case IT_UINT:
                case IT_LONG:
                case IT_ULONG:
                case IT_LONGLONG:
                case IT_ULONGLONG:
                case 17:
                case 18:
                    align = type->size;
                    break;
                default:
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
                    CError_Internal("CMachine.c", 707); // b69's line
#else
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
                    CError_Internal("CMachine.c", CError_B145_LINE(957));
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#endif
            }
            break;
        case TYPEFLOAT:
            align = (type->size > 4) ? 8 : 4;
            break;
        case TYPEMEMBERPOINTER:
        case TYPEPOINTER:
            align = 4;
            break;
        case TYPEARRAY:
            type = TYPE_POINTER(type)->target;
            goto restart;
        case TYPESTRUCT:
            align = TYPE_STRUCT(type)->align;
            break;
        case TYPECLASS:
            align = TYPE_CLASS(type)->align;
            break;
        case TYPEBITFIELD:
            type = TYPE_BITFIELD(type)->bitfieldtype;
            goto restart;
        case TYPETEMPLATE:
            return 1;
        default:
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
            CError_Internal("CMachine.c", 741); // b69's line
#else
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -10 // b119 asserts
            CError_Internal("CMachine.c", CError_B145_LINE(997));
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#endif
            return 0;
    }
    if (data_00624FD4 && align > data_00624FD4) {
        align = data_00624FD4;
    }
    return align;
}
#else
SInt16 CMach_GetTypeAlign(Type* type) {
    SInt32 align;

restart:
    switch (type->type) {
        case TYPEVOID:
            return 4;
        case TYPEENUM:
            type = TYPE_ENUM(type)->enumtype;
        case TYPEINT:
            switch (TYPE_INTEGRAL(type)->integral) {
                case IT_BOOL:
                case IT_CHAR:
                case IT_SCHAR:
                case IT_UCHAR:
                case IT_WCHAR_T:
                case IT_SHORT:
                case IT_USHORT:
                case IT_INT:
                case IT_UINT:
                case IT_LONG:
                case IT_ULONG:
                case IT_LONGLONG:
                case IT_ULONGLONG:
                case 18:
                case 19:
                    align = type->size;
                    break;
                default:
                    CError_Internal("CMachine.c", CError_B145_LINE(957));
            }
            break;
        case TYPEFLOAT:
            switch (TYPE_INTEGRAL(type)->integral) {
                case 17:
                    return 16;
                default:
                    align = (type->size > 4) ? 8 : 4;
            }
            break;
        case TYPESTRUCT:
            align = TYPE_STRUCT(type)->align;
            break;
        case TYPECLASS:
            align = TYPE_CLASS(type)->align;
            break;
        case TYPEFUNC:
            return 0;
        case TYPEBITFIELD:
            type = TYPE_BITFIELD(type)->bitfieldtype;
            goto restart;
        case TYPETEMPLATE:
            return 1;
        case TYPEMEMBERPOINTER:
        case TYPEPOINTER:
            align = 4;
            break;
        case TYPEARRAY:
            type = TYPE_POINTER(type)->target;
            goto restart;
        default:
            CError_Internal("CMachine.c", CError_B145_LINE(997));
            return 0;
    }
    if (data_00624FD4 && align > data_00624FD4) {
        align = data_00624FD4;
    }
    return align;
}
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
// The alignment an __attribute__((aligned)) qualifier asks for, or 0.
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-234)
#endif
#if MWCCPS2 && !MWCC_CORE
// mwccps2 (b198 0x471DA0, b210): the masked bits in a local and an if-chain (the PS2 b198
// decompilation's)
int func_00466720(UInt32 qual) {
    UInt32 align = 0;
    UInt32 masked = qual & Q_ALIGNED_MASK;

    if (masked) {
        if (masked == Q_ALIGNED_1) {
            align = 0x1;
        } else if (masked == Q_ALIGNED_2) {
            align = 0x2;
        } else if (masked == Q_ALIGNED_4) {
            align = 0x4;
        } else if (masked == Q_ALIGNED_8) {
            align = 0x8;
        } else if (masked == Q_ALIGNED_16) {
            align = 0x10;
        } else if (masked == Q_ALIGNED_32) {
            align = 0x20;
        } else if (masked == Q_ALIGNED_64) {
            align = 0x40;
        } else if (masked == Q_ALIGNED_128) {
            align = 0x80;
        } else if (masked == Q_ALIGNED_256) {
            align = 0x100;
        } else if (masked == Q_ALIGNED_512) {
            align = 0x200;
        } else if (masked == Q_ALIGNED_1024) {
            align = 0x400;
        } else if (masked == Q_ALIGNED_2048) {
            align = 0x800;
        } else if (masked == Q_ALIGNED_4096) {
            align = 0x1000;
        } else if (masked == Q_ALIGNED_8192) {
            align = 0x2000;
        } else {
            CError_Internal("CMachine.c", CError_B145_LINE(340));
        }
    }
    return align;
}
#else
int func_00466720(UInt32 qual) {
    int align = 0;

    switch ((SInt32)(qual & Q_ALIGNED_MASK)) {
        case 0:
            break;
        case Q_ALIGNED_1:
            align = 1;
            break;
        case Q_ALIGNED_2:
            align = 2;
            break;
        case Q_ALIGNED_4:
            align = 4;
            break;
        case Q_ALIGNED_8:
            align = 8;
            break;
        case Q_ALIGNED_16:
            align = 0x10;
            break;
        case Q_ALIGNED_32:
            align = 0x20;
            break;
        case Q_ALIGNED_64:
            align = 0x40;
            break;
        case Q_ALIGNED_128:
            align = 0x80;
            break;
        case Q_ALIGNED_256:
            align = 0x100;
            break;
        case Q_ALIGNED_512:
            align = 0x200;
            break;
        case Q_ALIGNED_1024:
            align = 0x400;
            break;
        case Q_ALIGNED_2048:
            align = 0x800;
            break;
        case Q_ALIGNED_4096:
            align = 0x1000;
            break;
        case Q_ALIGNED_8192:
            align = 0x2000;
            break;
        default:
            CError_Internal("CMachine.c", CError_B145_LINE(340));
    }
    return align;
}
#endif
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

// The alignment of a variable.
SInt16 func_00464E20(Object* obj) {
    Type* type = obj->type;
    SInt16 align;

    if ((align = func_00466720(obj->qual))) {
        return align;
    }
    align = CMach_GetTypeAlign(type);
    if (type->type == TYPESTRUCT || type->type == TYPECLASS || type->type == TYPEARRAY) {
        align = (align < 4) ? 4 : align;
    }
#if MWCCPS2 // b210 tests copts+0x41 here too (see StructMoves.c)
    if (type->size >= 16 && copts.mips_option41) {
#else
    if (type->size >= 16 && copts.function_align16) {
#endif
        align = (align <= 16) ? 16 : align;
    }
    if (type->size > 4) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
        if (align <= ((copts.mips_isa >= 3) ? 8 : 4)) {
            align = (copts.mips_isa >= 3) ? 8 : 4;
        }
#else
        align =
            (align <= ((copts.mips_isa >= 3) ? 8 : 4)) ? ((copts.mips_isa >= 3) ? 8 : 4) : align;
#endif
    }
    if (type->size == 4) {
        align = (align < 4) ? 4 : align;
    }
    return align;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

void CMach_Configure(void) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    stwchar.size = COPTS_WCHAR.ushort_wchar_t ? stunsignedshort.size : stsignedint.size;
#else
    stwchar.size = copts.ushort_wchar_t ? stunsignedshort.size : stsignedint.size;
#endif
    if (copts.mips_long64) {
        stsignedlong.size = 8;
        stunsignedlong.size = 8;
    }
    data_00624FD4 = 0;
}

#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
static SInt32 cmach_structstart;
static SInt16 cmach_curbfsize;
static SInt32 cmach_structoffset;
#endif

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
// 0x54D648, the short at 0x54D64C and 0x54D64E): one 2-byte-packed record
#pragma pack(push, 2)
static struct {
    SInt32 structstart;
    SInt16 curbfsize;
    SInt32 structoffset;
} cmach_layout;
#pragma pack(pop)
#define cmach_structstart cmach_layout.structstart
#define cmach_curbfsize cmach_layout.curbfsize
#define cmach_structoffset cmach_layout.structoffset

#endif
extern UInt8 func_00436B30(Type* type); // how a value of the type is returned

Boolean CMach_IsUnsignedType(Type* type) {
    switch ((char)type->type) {
        case TYPEINT:
            switch (TYPE_INTEGRAL(type)->integral) {
                case IT_BOOL:
                case IT_UCHAR:
                case IT_WCHAR_T:
                case IT_USHORT:
                case IT_UINT:
                case IT_ULONG:
                case IT_ULONGLONG:
                    return 1;
                case IT_CHAR:
                    return copts.unsigned_char;
                default:
                    return 0;
            }
        case TYPEPOINTER:
            return 1;
        default:
            return 0;
    }
}

Boolean CMach_GetFunctionResultClass(TypeFunc* tfunc) {
    if (func_00436B30(tfunc->functype) == 1) {
        return 1;
    }
    return 0;
}

#if MWCC_CORE == MWCC_CORE_B011126
// 011126 0x459100 (b69 0x458EA0): is a value of the type returned through memory? The
// front end's test for a call result it must copy to a temporary (CExpr_LValue, a '.'
// on a call, a call through a member function pointer): a quadword class returned in a
// VU0 register (func_00436B30's 2) is copied
Boolean b011126_ResultInMemory(Type* type) {
    return func_00436B30(type) == 1;
}
#endif

SInt32 CMach_StructLayoutGetOffset(Type* type, UInt32 qual) {
    SInt32 align;
    SInt32 mask;
    SInt16 pad;
    SInt32 offset;
    UInt32 q;

    if (type->type == TYPEMEMBERPOINTER || type->type == TYPEPOINTER) {
        q = 0;
    } else {
        q = CParser_GetTypeQualifiers(type, qual);
    }
    cmach_curbfsize = 0;
    align = func_00466720(q);
    offset = cmach_structoffset;
    if (align <= 0 && (align = CMach_GetTypeAlign(type)) <= 1) {
        pad = 0;
    } else {
        mask = align - 1;
        pad = (align - (offset & mask)) & mask;
    }
    offset = pad + cmach_structoffset;
    cmach_structoffset = offset + type->size;
    return offset;
}

SInt32 CMach_StructLayoutGetCurSize(void) {
    return cmach_structoffset;
}

void CMach_StructLayoutInitOffset(SInt32 offset) {
    cmach_structoffset = offset;
    cmach_curbfsize = 0;
    cmach_structstart = offset;
}

#undef CError_B145_SHIFT
#define CError_B145_SHIFT -4 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -10 // b119 asserts
// 0x464F60: GCC-style bitfield layout. A field never straddles a boundary
// of its declared type's size; a zero-width field aligns to it. Returns the
// byte offset of the field's storage unit; tbitfield->offset gets the bit
// offset within it.
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-247)
#endif
SInt32 CMach_StructLayoutBitfield(TypeBitfield* tbitfield, UInt32 qual) {
    int align;
    int basesize;
    int bits;
    int unit;
    int a;
    int pos;
    int off;
    SInt16 pad;
    UInt32 mask;
    SInt32 offset;

    align = func_00466720(qual);
    unit = 0;
    switch (tbitfield->bitfieldtype->size) {
        case 1:
        case 2:
        case 4:
        case 8:
        case 16:
            basesize = tbitfield->bitfieldtype->size;
            bits = basesize * 8;
            break;
        default:
            CError_FATAL(1208);
    }

    a = basesize;
    if (align) {
        cmach_curbfsize = 0;
        offset = cmach_structoffset;
        a = align;
        if (align <= 0 && (a = CMach_GetTypeAlign(tbitfield->bitfieldtype)) <= 1) {
            pad = 0;
        } else {
            mask = a - 1;
            pad = (a - (offset & mask)) & mask;
        }
        cmach_structoffset += pad;
        a = align;
    }

    if (!cmach_curbfsize && cmach_structoffset) {
        cmach_structstart = cmach_structoffset;
    }

    if (!tbitfield->bitlength) {
        cmach_structstart += a - 1;
        cmach_structstart &= ~(a - 1);
        if (cmach_structoffset < cmach_structstart) {
            cmach_structoffset = cmach_structstart;
        }
        cmach_curbfsize = 0;
        return cmach_structstart;
    }

    if (cmach_structstart & (a - 1)) {
        while (cmach_curbfsize >= 8) {
            cmach_structstart++;
            cmach_curbfsize -= 8;
            if (cmach_structoffset < cmach_structstart) {
                cmach_structoffset = cmach_structstart;
            }
        }
    }

    pos = cmach_structstart * 8 + cmach_curbfsize;
    if (pos / bits != (pos + (UInt8)tbitfield->bitlength - 1) / bits) {
        do {
            if (cmach_curbfsize < 1) {
                cmach_curbfsize = 1;
            }
            cmach_structstart += (cmach_curbfsize + 7) / 8;
            cmach_curbfsize = 0;
            if (cmach_structoffset < cmach_structstart) {
                cmach_structoffset = cmach_structstart;
            }
        } while ((cmach_structstart * 8) / bits !=
                 (cmach_structstart * 8 + (UInt8)tbitfield->bitlength - 1) / bits);
    }

    off = cmach_curbfsize;
    cmach_curbfsize += (UInt8)tbitfield->bitlength;
    cmach_structoffset = (cmach_curbfsize + 7) / 8 + cmach_structstart;
    for (; off >= bits; off -= bits) {
        unit += basesize;
    }
    tbitfield->offset = off;
    return cmach_structstart + unit;
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0

// 0x464EE0: is a function result of this type returned through memory?
// Aggregates and the 12-byte member function pointers are.
Boolean Type_RequiresMemoryReturn(Type* type) {
    if (IS_TYPE_CLASS(type) && !CClass_IsPODClass(TYPE_CLASS(type))) {
        return TRUE;
    }
#if MWCCPS2
    // b210 tests a 4-byte member pointer that is not 4 bytes (never true)
    if (IS_TYPE_MEMBERPOINTER(type) && type->size == 4 && type->size != 4) {
        return TRUE;
    }
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    if (type &&
        (IS_TYPE_ARRAY(type) ||
         IS_TYPE_STRUCT(type) ||
         IS_TYPE_CLASS(type) ||
#else
    if (type &&
        (IS_TYPE_ARRAY(type) ||
         IS_TYPE_STRUCT(type) ||
         IS_TYPE_CLASS(type) ||
#endif
         (IS_TYPE_MEMBERPOINTER(type) && type->size == 12))) {
        return TRUE;
    }
    return FALSE;
}

// 0x4652D0: the padding to put before a member of this type at offset
SInt16 CMach_MemberAlignValue(Type* type, SInt32 offset) {
    int align;

    if ((align = CMach_GetTypeAlign(type)) <= 1) {
        return 0;
    }
    return (align - 1) & (align - (offset & (align - 1)));
}

// The alignment of a struct: its most aligned member.
int CMach_GetStructAlign(TypeStruct* tstruct) {
    int best;
    int align;
    StructMember* member;

    best = 1;
#if COPTS_B210_FIELDS
    if ((tstruct->size <= 1 && copts.mwabi_bitfields) || tstruct->size < 1) {
#else
    if (tstruct->size <= 1) { // b145: no #pragma mwabi_bitfields
#endif
        return 1;
    }
    for (member = tstruct->members; member; member = member->next) {
        if (member->type->type == TYPEMEMBERPOINTER || member->type->type == TYPEPOINTER) {
            align = CMach_GetTypeAlign(member->type);
        } else if (!(align = func_00466720(member->qual))) {
            align = CMach_GetTypeAlign(member->type);
        }
        if (align > best) {
            best = align;
        }
    }
    return best;
}

#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
static inline Boolean hasvptr(TypeClass* tclass) {
    ClassList* base;

    if (tclass->vtable != NULL) {
        return TRUE;
    }
    for (base = tclass->bases; base; base = base->next) {
        if (base->is_virtual) {
            return TRUE;
        }
    }
    return FALSE;
}
#endif

// 0x465380: the alignment of a class: its most aligned base or member, and at
// least a pointer's if it has a vtable pointer
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
SInt16 CMach_GetClassAlign(TypeClass* tclass) {
    int best;
    int align;
    Boolean hasvptr;
    ClassList* base;
    ObjMemberVar* ivar;

    best = 1;
    for (base = tclass->bases; base; base = base->next) {
        if (base->base->align > best) {
            best = base->base->align;
        }
    }
    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        if (ivar->type->type == TYPEMEMBERPOINTER || ivar->type->type == TYPEPOINTER) {
            align = CMach_GetTypeAlign(ivar->type);
        } else if (!(align = func_00466720(ivar->qual))) {
            align = CMach_GetTypeAlign(ivar->type);
        }
        if (align > best) {
            best = align;
        }
    }
    if (tclass->vtable) {
        hasvptr = TRUE;
    } else {
        hasvptr = FALSE;
        for (base = tclass->bases; base; base = base->next) {
            if (base->is_virtual) {
                hasvptr = TRUE;
                break;
            }
        }
    }
    if (hasvptr && best <= 4) {
        best = 4;
    }
    return best;
}
#else
SInt16 CMach_GetClassAlign(TypeClass* tclass) {
    ClassList* base;
    int align;
    ObjMemberVar* ivar;
    int best;

    best = 1;
    for (base = tclass->bases; base; base = base->next) {
        align = base->base->align;
        if (align > best) {
            best = align;
        }
    }
    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        if (ivar->type->type == TYPEMEMBERPOINTER || ivar->type->type == TYPEPOINTER) {
            align = CMach_GetTypeAlign(ivar->type);
        } else if (!(align = func_00466720(ivar->qual))) {
            align = CMach_GetTypeAlign(ivar->type);
        }
        if (align > best) {
            best = align;
        }
    }
    if (hasvptr(tclass)) {
        best = best > 4 ? best : 4;
    }
    return best;
}
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
// 2.4.7's, plus the 3.0.1 64-bit conversions and 16-byte check; division
// by zero is an error here.
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
CInt64 CMach_CalcIntDiadic(Type* type, CInt64 left, short op, CInt64 right) {
    if (is_unsigned(type)) {
        switch (type->size) {
            case 1:
                CInt64_ConvertUInt8(&left);
                CInt64_ConvertUInt8(&right);
                break;
            case 2:
                CInt64_ConvertUInt16(&left);
                CInt64_ConvertUInt16(&right);
                break;
            case 4:
                CInt64_ConvertUInt32(&left);
                CInt64_ConvertUInt32(&right);
                break;
            case 8:
                CInt64_ConvertUInt64(&left);
                CInt64_ConvertUInt64(&right);
                break;
            case 16:
                CError_Error(ERR_ILLEGAL_DATA_SIZE);
                break;
            default:
                CError_FATAL(388);
        }

        switch (op) {
            case '*':
                left = CInt64_MulU(left, right);
                break;
            case '/':
                if (CInt64_IsZero(&right)) {
                    CError_Error(ERR_DIVISION_BY_0);
                } else {
                    left = CInt64_DivU(left, right);
                }
                break;
            case '%':
                if (CInt64_IsZero(&right)) {
                    CError_Error(ERR_DIVISION_BY_0);
                } else {
                    left = CInt64_ModU(left, right);
                }
                break;
            case '+':
                left = CInt64_Add(left, right);
                break;
            case '-':
                left = CInt64_Sub(left, right);
                break;
            case TK_SHL:
                left = CInt64_Shl(left, right);
                break;
            case TK_SHR:
                left = CInt64_ShrU(left, right);
                break;
            case '<':
                CInt64_SetLong(&left, CInt64_LessU(left, right));
                break;
            case '>':
                CInt64_SetLong(&left, CInt64_GreaterU(left, right));
                break;
            case TK_LESS_EQUAL:
                CInt64_SetLong(&left, CInt64_LessEqualU(left, right));
                break;
            case TK_GREATER_EQUAL:
                CInt64_SetLong(&left, CInt64_GreaterEqualU(left, right));
                break;
            case TK_LOGICAL_EQ:
                CInt64_SetLong(&left, CInt64_Equal(left, right));
                break;
            case TK_LOGICAL_NE:
                CInt64_SetLong(&left, CInt64_NotEqual(left, right));
                break;
            case '&':
                left = CInt64_And(left, right);
                break;
            case '^':
                left = CInt64_Xor(left, right);
                break;
            case '|':
                left = CInt64_Or(left, right);
                break;
            case TK_LOGICAL_AND:
                CInt64_SetLong(&left, (!CInt64_IsZero(&left) && !CInt64_IsZero(&right)));
                break;
            case TK_LOGICAL_OR:
                CInt64_SetLong(&left, (!CInt64_IsZero(&left) || !CInt64_IsZero(&right)));
                break;
            default:
                CError_Error(ERR_UNEXPECTED_TOKEN);
        }

        switch (type->size) {
            case 1:
                CInt64_ConvertUInt8(&left);
                break;
            case 2:
                CInt64_ConvertUInt16(&left);
                break;
            case 4:
                CInt64_ConvertUInt32(&left);
                break;
            case 8:
                CInt64_ConvertUInt64(&left);
                break;
        }
    } else {
        switch (type->size) {
            case 1:
                CInt64_ConvertInt8(&left);
                CInt64_ConvertInt8(&right);
                break;
            case 2:
                CInt64_ConvertInt16(&left);
                CInt64_ConvertInt16(&right);
                break;
            case 4:
                CInt64_ConvertInt32(&left);
                CInt64_ConvertInt32(&right);
                break;
            case 8:
                CInt64_ConvertInt64(&left);
                CInt64_ConvertInt64(&right);
                break;
            case 16:
                CError_Error(ERR_ILLEGAL_DATA_SIZE);
                break;
            default:
                CError_FATAL(462);
        }

        switch (op) {
            case '*':
                left = CInt64_Mul(left, right);
                break;
            case '/':
                if (CInt64_IsZero(&right)) {
                    CError_Error(ERR_DIVISION_BY_0);
                } else {
                    left = CInt64_Div(left, right);
                }
                break;
            case '%':
                if (CInt64_IsZero(&right)) {
                    CError_Error(ERR_DIVISION_BY_0);
                } else {
                    left = CInt64_Mod(left, right);
                }
                break;
            case '+':
                left = CInt64_Add(left, right);
                break;
            case '-':
                left = CInt64_Sub(left, right);
                break;
            case TK_SHL:
                left = CInt64_Shl(left, right);
                break;
            case TK_SHR:
                left = CInt64_Shr(left, right);
                break;
            case '<':
                CInt64_SetLong(&left, CInt64_Less(left, right));
                break;
            case '>':
                CInt64_SetLong(&left, CInt64_Greater(left, right));
                break;
            case TK_LESS_EQUAL:
                CInt64_SetLong(&left, CInt64_LessEqual(left, right));
                break;
            case TK_GREATER_EQUAL:
                CInt64_SetLong(&left, CInt64_GreaterEqual(left, right));
                break;
            case TK_LOGICAL_EQ:
                CInt64_SetLong(&left, CInt64_Equal(left, right));
                break;
            case TK_LOGICAL_NE:
                CInt64_SetLong(&left, CInt64_NotEqual(left, right));
                break;
            case '&':
                left = CInt64_And(left, right);
                break;
            case '^':
                left = CInt64_Xor(left, right);
                break;
            case '|':
                left = CInt64_Or(left, right);
                break;
            case TK_LOGICAL_AND:
                CInt64_SetLong(&left, (!CInt64_IsZero(&left) && !CInt64_IsZero(&right)));
                break;
            case TK_LOGICAL_OR:
                CInt64_SetLong(&left, (!CInt64_IsZero(&left) || !CInt64_IsZero(&right)));
                break;
            default:
                CError_Error(ERR_UNEXPECTED_TOKEN);
        }

        switch (type->size) {
            case 1:
                CInt64_ConvertInt8(&left);
                break;
            case 2:
                CInt64_ConvertInt16(&left);
                break;
            case 4:
                CInt64_ConvertInt32(&left);
                break;
            case 8:
                CInt64_ConvertInt64(&left);
                break;
        }
    }

    return left;
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

// 3.0.1 converts 8-byte values as well (0x465AF0)
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
CInt64 CMach_CalcIntMonadic(Type* type, short op, CInt64 val) {
    if (is_unsigned(type)) {
        switch (type->size) {
            case 1:
                CInt64_ConvertUInt8(&val);
                break;
            case 2:
                CInt64_ConvertUInt16(&val);
                break;
            case 4:
                CInt64_ConvertUInt32(&val);
                break;
            case 8:
                CInt64_ConvertUInt64(&val);
                break;
            default:
#if MWCC_CORE == MWCC_CORE_B233
                CError_FATAL(501);
#else
                CError_FATAL(529);
#endif
        }

        switch (op) {
            case '-':
                val = CInt64_Neg(val);
                break;
            case '~':
                val = CInt64_Inv(val);
                break;
            case '!':
                val = CInt64_Not(val);
                break;
            default:
                CError_Error(ERR_UNEXPECTED_TOKEN);
        }

        switch (type->size) {
            case 1:
                CInt64_ConvertUInt8(&val);
                break;
            case 2:
                CInt64_ConvertUInt16(&val);
                break;
            case 4:
                CInt64_ConvertUInt32(&val);
                break;
            case 8:
                CInt64_ConvertUInt64(&val);
                break;
        }
    } else {
        switch (type->size) {
            case 1:
                CInt64_ConvertInt8(&val);
                break;
            case 2:
                CInt64_ConvertInt16(&val);
                break;
            case 4:
                CInt64_ConvertInt32(&val);
                break;
            case 8:
                CInt64_ConvertInt64(&val);
                break;
            default:
#if MWCC_CORE == MWCC_CORE_B233
                CError_FATAL(531);
#else
                CError_FATAL(567);
#endif
        }

        switch (op) {
            case '-':
                val = CInt64_Neg(val);
                break;
            case '~':
                val = CInt64_Inv(val);
                break;
            case '!':
                val = CInt64_Not(val);
                break;
            default:
                CError_Error(ERR_UNEXPECTED_TOKEN);
        }

        switch (type->size) {
            case 1:
                CInt64_ConvertInt8(&val);
                break;
            case 2:
                CInt64_ConvertInt16(&val);
                break;
            case 4:
                CInt64_ConvertInt32(&val);
                break;
            case 8:
                CInt64_ConvertInt64(&val);
                break;
        }
    }

    return val;
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

// 3.0.1 (0x465A60 down to 0x465510; addresses from the reverse link order)
CInt64 CMach_CalcIntConvertFromFloat(Type* type, Float fval) {
    CInt64 result;
    long double value = fval.data.value;

    if (is_unsigned(type)) {
        CInt64_ConvertUFromLongDouble(&result, value);
        switch (type->size) {
            case 1:
                CInt64_ConvertUInt8(&result);
                break;
            case 2:
                CInt64_ConvertUInt16(&result);
                break;
            case 4:
                CInt64_ConvertUInt32(&result);
                break;
            case 8:
                CInt64_ConvertUInt64(&result);
                break;
            case 16:
                break;
            default:
                CError_FATAL(623);
        }
    } else {
        CInt64_ConvertFromLongDouble(&result, value);
        switch (type->size) {
            case 1:
                CInt64_ConvertInt8(&result);
                break;
            case 2:
                CInt64_ConvertInt16(&result);
                break;
            case 4:
                CInt64_ConvertInt32(&result);
                break;
            case 8:
                CInt64_ConvertInt64(&result);
                break;
            case 16:
                break;
            default:
                CError_FATAL(641);
        }
    }

    return result;
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

extern void func_00455A20(void* mem, void* src, int len);

#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-234)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
void CMach_InitIntMem(Type* type, CInt64 val, void* mem) {
    UInt32 lg;

    switch (type->type) {
        case TYPEINT:
            switch (type->size) {
                case 1:
                    lg = val.lo;
                    *(UInt8*)mem = *(UInt8*)&lg;
                    break;
                case 2:
                    lg = val.lo;
                    *(UInt16*)mem = *(UInt16*)&lg;
                    break;
                case 4:
                    lg = val.lo;
                    memcpy(mem, &lg, 4);
                    break;
                case 8:
                    CTool_EndianConvertWord64(val, mem);
                    break;
                case 16:
#if MWCC_CORE == MWCC_CORE_B011126
                    func_00455A20(mem, &val, 4); // 011126 (0x4587F0): four bytes
#else
                    func_00455A20(mem, &val, 16);
#endif
                    break;
                default:
                    CError_FATAL(704);
            }
            break;
        default:
            CError_FATAL(709);
    }
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

// 3.0.1 inlines this into CalcFloatDiadic/Monadic, which link before it
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
// 3.0.1 inlines this into CalcFloatDiadic/Monadic, which link before it
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
Float CMach_CalcFloatConvert(Type* type, Float fval) {
    switch (type->size) {
        case 4:
            fval.data.value = (float)fval.data.value;
            break;
        case 8:
            fval.data.value = (double)fval.data.value;
            break;
        default:
#if MWCC_CORE == MWCC_CORE_B233
            CError_FATAL(771);
#else
            CError_FATAL(818);
#endif
    }
    return fval;
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

Float CMach_CalcFloatDiadic(Type* type, Float left, short op, Float right) {
    switch (op) {
        case '+':
#ifdef __MWERKS__
            left.data.value += right.data.value;
#else
            left.data.value = X87_Arithmetic(left.data.value, X87_ADD, right.data.value);
#endif
            break;
        case '-':
#ifdef __MWERKS__
            left.data.value -= right.data.value;
#else
            left.data.value = X87_Arithmetic(left.data.value, X87_SUB, right.data.value);
#endif
            break;
        case '*':
#ifdef __MWERKS__
            left.data.value *= right.data.value;
#else
            left.data.value = X87_Arithmetic(left.data.value, X87_MUL, right.data.value);
#endif
            break;
        case '/':
#ifdef __MWERKS__
            left.data.value /= right.data.value;
#else
            left.data.value = X87_Arithmetic(left.data.value, X87_DIV, right.data.value);
#endif
            break;
        default:
            CError_FATAL(728);
    }

    return CMach_CalcFloatConvert(type, left);
}

Float CMach_CalcFloatMonadic(Type* type, short op, Float fval) {
    if (op != '-') {
        CError_FATAL(741);
    }

    fval.data.value = -fval.data.value;
    return CMach_CalcFloatConvert(type, fval);
}

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
Boolean CMach_CalcFloatDiadicBool(Type* type, Float left, short op, Float right) {
    switch (op) {
        case TK_LOGICAL_EQ:
            return left.data.value == right.data.value;
        case TK_LOGICAL_NE:
            return left.data.value != right.data.value;
        case TK_LESS_EQUAL:
            return left.data.value <= right.data.value;
        case TK_GREATER_EQUAL:
            return left.data.value >= right.data.value;
        case '>':
            return left.data.value > right.data.value;
        case '<':
            return left.data.value < right.data.value;
        default:
#if MWCC_CORE == MWCC_CORE_B233
            CError_FATAL(716);
#else
            CError_FATAL(763);
#endif
            return FALSE;
    }
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

char* CMach_FloatScan(char* input, Float* result, Boolean* fail) {
    double resultval;
    char* outpos;

    outpos = ScanFloat(input, &resultval, fail);
    if (*fail) {
        result->data.value = 0.0;
    } else {
        result->data.value = resultval;
    }

    return outpos;
}

Float CMach_CalcFloatConvertFromInt(Type* type, CInt64 val) {
    Float result;

    if (is_unsigned(type)) {
        result.data.value = CInt64_ConvertUToLongDouble(&val);
    } else {
        result.data.value = CInt64_ConvertToLongDouble(&val);
    }

    return result;
}

#if MWCC_CORE != MWCC_CORE_B52
Boolean CMach_FloatIsZero(Float fval) {
#if MWCC_CORE == MWCC_CORE_B233 // 2.3.3 loads the argument first (0x45CD30)
    return 0.0 == fval.data.value;
#else
    return fval.data.value == 0.0;
#endif
}
#endif

Boolean CMach_FloatIsOne(Float fval) {
#if MWCC_CORE == MWCC_CORE_B233 // 2.3.3 loads the argument first (0x45CD30)
    return 1.0 == fval.data.value;
#else
    return fval.data.value == 1.0;
#endif
}

#if MWCC_CORE == MWCC_CORE_B52
Boolean CMach_FloatIsZero(Float fval) {
    return fval.data.value == 0.0;
}

#endif
extern const double data_005CCB50; // -1.0 (ours would land in writable .data)

Boolean CMach_FloatIsNegOne(Float fval) {
    return data_005CCB50 == fval.data.value;
}

#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-234)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
void CMach_InitFloatMem(Type* type, Float val, void* mem) {
    float f;

    if (type->type == TYPEFLOAT) {
        switch (type->size) {
            case 4:
                f = val.data.value;
                *(float*)mem = f;
                break;
            case 8:
                *(Float*)mem = val;
                break;
            default:
#if MWCC_CORE == MWCC_CORE_B233
                CError_FATAL(589);
#else
                CError_FATAL(883);
#endif
        }
        return;
    }
#if MWCC_CORE == MWCC_CORE_B233
    CError_FATAL(594);
#else
    CError_FATAL(888);
#endif
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

void CMach_PrintFloat(char* buf, Float val) {
    sprintf(buf, "%g", val.data.value);
}

extern char volatileasm; // 0x625E8E (inline asm)
#include "compiler/CInline.h"

// 0x464D50 / 0x464CE0: an inline function's back-end options are a
// snapshot of the first 0x144 bytes of copts plus volatileasm; restoring
// puts back the first 0x140 bytes and volatileasm
#if MWCCPS2
// b210 saves all of copts (0x14C bytes); restoring keeps the current
// oldprefixname and cursegmentname (pointers)
void CMach_GetBackEndOptions(struct CInlineBackendOptions* options) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    options->interrupt = copts.interrupt;
    options->debuglisting = copts.debuglisting;
    options->dumpir = copts.dumpir;
#if MWCC_CORE == MWCC_CORE_B233
    options->unknown3D = copts.unknown3D_b233;
#else
    options->unknown3D = copts.unknown3D[0];
#endif
    options->optimizationlevel = copts.optimizationlevel;
    options->force_active = copts.force_active;
    options->unsigned_char = copts.unsigned_char;
    options->optimizesize = copts.optimizesize;
    options->far_call = copts.far_call;
    options->inline_intrinsics = copts.inline_intrinsics;
    options->mips_flags02 = copts.mips_flags02;
    options->schedule = copts.schedule;
    options->tailcall = copts.tailcall;
    options->unknown36 = copts.unknown36[0];
    options->commonsubs = copts.commonsubs;
    options->loopinvariants = copts.loopinvariants;
    options->propagation = copts.propagation;
    options->deadstore = copts.deadstore;
    options->strengthreduction = copts.strengthreduction;
    options->lifetimes = copts.lifetimes;
    options->unrolling = copts.unrolling;
    options->peephole = copts.peephole;
    options->multiplepasses = copts.multiplepasses;
    options->unrollfactor = copts.unrollfactor;
    options->unrollinstrfactor = copts.unrollinstrfactor;
    options->trunc = copts.trunc;
    options->fast_fptosi = COPTS_T.fast_fptosi;
    options->prefetch = copts.prefetch;
    options->sqrt = copts.sqrt;
    options->mips_option23 = copts.mips_option23;
#if MWCC_CORE != MWCC_CORE_B233 // 2.3.3's copts has no unknown66
    options->unknown66 = copts.unknown66[0];
#endif
    options->asmsemicolcomment = copts.asmsemicolcomment;
    options->asmpoundcomment = copts.asmpoundcomment;
    options->nofpregforblkmv = copts.nofpregforblkmv;
    options->mips_option33 = copts.mips_option33;
    options->divbyzerocheck = copts.divbyzerocheck;
    options->mips_option3A = copts.mips_option3A;
    options->padloop = copts.padloop;
    options->cats = copts.cats;
    options->dividefix = copts.dividefix;
    options->nomacro = copts.nomacro;
    options->usefloatacc = copts.usefloatacc;
    options->warn_inlineasm = copts.warn_inlineasm;
    options->irocseglobaladdresses = COPTS_T.irocseglobaladdresses;
#if MWCC_CORE == MWCC_CORE_B011126
    // 011126 (0x459402): the VU0 register options are saved too (+0x31, +0x33)
    options->unused31 = copts.enable_vu0_registers;
    options->fastmath = COPTS_T.fastmath;
    (&options->fastmath)[1] = copts.vu0_register_number;
#else
    options->fastmath = COPTS_T.fastmath;
#endif
#else
    *(CompilerLinkerOptions*)options->copts = copts;
    options->volatileasm = volatileasm;
#endif
}

#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
void CMach_SetBackEndOptions(struct CInlineBackendOptions* options) {
    StringPtr oldprefixname;
    struct HashNameNode* cursegmentname;
#endif

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    void CMach_SetBackEndOptions(struct CInlineBackendOptions * options) {
        copts.interrupt = options->interrupt;
        copts.debuglisting = options->debuglisting;
        copts.dumpir = options->dumpir;
#if MWCC_CORE == MWCC_CORE_B233
        copts.unknown3D_b233 = options->unknown3D;
#else
        copts.unknown3D[0] = options->unknown3D;
#endif
        copts.optimizationlevel = options->optimizationlevel;
        copts.force_active = options->force_active;
        copts.unsigned_char = options->unsigned_char;
        copts.optimizesize = options->optimizesize;
        copts.far_call = options->far_call;
        copts.inline_intrinsics = options->inline_intrinsics;
        copts.mips_flags02 = options->mips_flags02;
        copts.schedule = options->schedule;
        copts.tailcall = options->tailcall;
        copts.unknown36[0] = options->unknown36;
        copts.commonsubs = options->commonsubs;
        copts.loopinvariants = options->loopinvariants;
        copts.propagation = options->propagation;
        copts.deadstore = options->deadstore;
        copts.strengthreduction = options->strengthreduction;
        copts.lifetimes = options->lifetimes;
        copts.unrolling = options->unrolling;
        copts.peephole = options->peephole;
        copts.multiplepasses = options->multiplepasses;
        copts.unrollfactor = options->unrollfactor;
        copts.unrollinstrfactor = options->unrollinstrfactor;
        copts.trunc = options->trunc;
        COPTS_T.fast_fptosi = options->fast_fptosi;
        copts.prefetch = options->prefetch;
        copts.sqrt = options->sqrt;
        copts.mips_option23 = options->mips_option23;
#if MWCC_CORE != MWCC_CORE_B233 // 2.3.3's copts has no unknown66
        copts.unknown66[0] = options->unknown66;
#endif
        copts.asmsemicolcomment = options->asmsemicolcomment;
        copts.asmpoundcomment = options->asmpoundcomment;
        copts.nofpregforblkmv = options->nofpregforblkmv;
        copts.mips_option33 = options->mips_option33;
        copts.divbyzerocheck = options->divbyzerocheck;
        copts.mips_option3A = options->mips_option3A;
        copts.padloop = options->padloop;
        copts.cats = options->cats;
        copts.dividefix = options->dividefix;
        copts.nomacro = options->nomacro;
        copts.usefloatacc = options->usefloatacc;
        copts.warn_inlineasm = options->warn_inlineasm;
        COPTS_T.irocseglobaladdresses = options->irocseglobaladdresses;
#if MWCC_CORE == MWCC_CORE_B011126
        // 011126 (0x4595B1): and restored (fastmath still is not)
        copts.enable_vu0_registers = options->unused31;
        copts.vu0_register_number = (&options->fastmath)[1];
#endif
#else
oldprefixname = copts.oldprefixname;
cursegmentname = copts.cursegmentname;
copts = *(CompilerLinkerOptions*)options->copts;
volatileasm = options->volatileasm;
copts.oldprefixname = oldprefixname;
copts.cursegmentname = cursegmentname;
#endif
    }
#else
void CMach_GetBackEndOptions(struct CInlineBackendOptions* options) {
    int i;

    for (i = 0; i < 0x140; i += 0x10) {
        *(UInt32*)(options->copts + i) = *(UInt32*)((UInt8*)&copts + i);
        *(UInt32*)(options->copts + i + 4) = *(UInt32*)((UInt8*)&copts + i + 4);
        *(UInt32*)(options->copts + i + 8) = *(UInt32*)((UInt8*)&copts + i + 8);
        *(UInt32*)(options->copts + i + 12) = *(UInt32*)((UInt8*)&copts + i + 12);
    }
    *(UInt32*)(options->copts + 0x140) = *(UInt32*)((UInt8*)&copts + 0x140);
    options->volatileasm = volatileasm;
}

void CMach_SetBackEndOptions(struct CInlineBackendOptions* options) {
    int i;

    for (i = 0; i < 0x140; i += 0x10) {
        *(UInt32*)((UInt8*)&copts + i) = *(UInt32*)(options->copts + i);
        *(UInt32*)((UInt8*)&copts + i + 4) = *(UInt32*)(options->copts + i + 4);
        *(UInt32*)((UInt8*)&copts + i + 8) = *(UInt32*)(options->copts + i + 8);
        *(UInt32*)((UInt8*)&copts + i + 12) = *(UInt32*)(options->copts + i + 12);
    }
    volatileasm = options->volatileasm;
}
#endif

#if MWCCPS2
    // b210 0x470290: no custom integer conversions (the value as is)
    CInt64 CMach_CustomIntConvert(Type * type, Type * oldtype, CInt64 value) {
        return value;
    }

    // b210 0x4702C0: the custom type token names the 16-byte integer type
    extern TypeIntegral ps2_int128_5E5EF4; // 0x5E5EF4: {TYPEINT, 16, 0x12}
    Type* CMach_GetCustomType(short token, short size, short signedness) {
        if (token == TK_CUSTOM_TYPE_114) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
            // b69 0x458FC0: stint128 (0x536128), the type atomtype gives
            return TYPE(&stint128);
#else
        return TYPE(&ps2_int128_5E5EF4);
#endif
        }
        CError_Error(ERR_ILLEGAL_TYPE);
        return TYPE(&stsignedint);
    }
#endif

    extern SInt32 data_00624788; // word size (InstrSelection.c)
    extern Boolean CClass_ReferenceArgument(TypeClass * tclass);

    // 0x464C30: a class's only member variable, if it is a float and no base
    // class has member variables
#if MWCCPSP && \
    !(MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52) // 3.0.1: called from ObjGen.c's func_00464BE0
    Type* CMach_ClassSingleFloat(TypeClass * tclass) {
#else
static Type* CMach_ClassSingleFloat(TypeClass* tclass) {
#endif
        ObjMemberVar* ivar;
        ClassList* base;

        if (!(ivar = tclass->ivars)) {
            return NULL;
        }
        if (ivar->next) {
            return NULL;
        }
        for (base = tclass->bases; base; base = base->next) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
            if (base->base->ivars && base->base->ivars->access < 3) {
#else
        if (base->base->ivars &&
            (base->base->ivars->access == ACCESSPUBLIC ||
             base->base->ivars->access == ACCESSPRIVATE ||
             base->base->ivars->access == ACCESSPROTECTED)) {
#endif
                return NULL;
            }
        }
        if (ivar->type->type == TYPEFLOAT) {
            return ivar->type;
        }
        return NULL;
    }

#if !(MWCCPSP && !(MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52)) // 3.0.1: in ObjGen.c
    // 0x464BE0: the type of a struct's (or class's) only member, if a float
    Type* func_00464BE0(Type * type) {
        StructMember* member;
        Type* t;

        if (type->type == TYPESTRUCT) {
            member = TYPE_STRUCT(type)->members;
            if (!member) {
                t = NULL;
            } else if (!member->next) {
                t = member->type;
                if (t->type != TYPEFLOAT) {
                    t = NULL;
                }
            } else {
                t = NULL;
            }
            return t;
        }
        if (type->type != TYPECLASS) {
            return NULL;
        }
        return CMach_ClassSingleFloat(TYPE_CLASS(type));
    }

    // 0x464B40: as above, but only for float sizes the floating-point library
    // passes in registers (copts.fp_library bit 0: single, bit 1: double)
    Type* func_00464B40(Type * type) {
        StructMember* member;
        Type* t;

#if MWCCPS2
        // b210 (0x46FFC0): only with 64-bit longs (copts+0x15)
        if (!copts.mips_long64) {
            return NULL;
        }
#endif
        if (type->type == TYPESTRUCT) {
            member = TYPE_STRUCT(type)->members;
            if (!member) {
                t = NULL;
            } else if (!member->next) {
                t = member->type;
                if (t->type != TYPEFLOAT) {
                    t = NULL;
                }
            } else {
                t = NULL;
            }
        } else if (type->type == TYPECLASS) {
            t = CMach_ClassSingleFloat(TYPE_CLASS(type));
        } else {
            t = NULL;
        }

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
        if (t &&
            t->type == TYPEFLOAT &&
#else
    if (t &&
        t->type == TYPEFLOAT &&
#endif
            (((TYPE_INTEGRAL(t)->integral == IT_FLOAT || t->size == 4) && (copts.fp_library & 1)) ||
             ((TYPE_INTEGRAL(t)->integral == IT_DOUBLE || t->size == 8) &&
              (copts.fp_library & 2)))) {
            return t;
        }
        return NULL;
    }

#endif

    // 0x464C90: aggregates larger than a word are passed by address
    Boolean CMach_PassResultInHiddenArg(Type * type) {
#if MWCCPS2
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
        if (copts.mips_long64 &&
            type &&
            (type->type == TYPEARRAY ||
             type->type == TYPESTRUCT ||
             type->type == TYPECLASS ||
#else
    if (copts.mips_long64 &&
        type &&
        (type->type == TYPEARRAY ||
         type->type == TYPESTRUCT ||
         type->type == TYPECLASS ||
#endif
             (type->type == TYPEMEMBERPOINTER && type->size == 12)) &&
            type->size > data_00624788) {
            return TRUE;
        }
#else
    if (type &&
        (type->type == TYPEARRAY ||
         type->type == TYPESTRUCT ||
         type->type == TYPECLASS ||
         (type->type == TYPEMEMBERPOINTER && type->size == 12)) &&
        type->size > data_00624788) {
        return TRUE;
    }
#endif
        if (type->type == TYPECLASS && CClass_ReferenceArgument(TYPE_CLASS(type))) {
            return TRUE;
        }
        return FALSE;
    }

#if !MWCCPS2 // b210: above (0x470290, 0x4702C0)
    // 0x464DB0: no custom integer types to convert
    CInt64 CMach_CustomIntConvert(Type * type, Type * oldtype, CInt64 value) {
        return value;
    }

    // 0x464DC0: the only custom type is __int128
    Type* CMach_GetCustomType(short token, short size, short signedness) {
        if (token == 0x114) {
            return TYPE(&stint128);
        }
        CError_Error(ERR_ILLEGAL_TYPE);
        return TYPE(&stsignedint);
    }
#endif

#include "compiler/CPrep.h"
#include "compiler/CPrepTokenizer.h"

    // 0x465510: #pragma parameter is not supported: skip the line
    void CMach_PragmaParams(void) {
        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        while (notendofline()) {
            lex();
        }
    }
