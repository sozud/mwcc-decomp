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
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -13 // b95 asserts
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
#if MWCC_OLD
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
#if MWCC_OLD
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
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#elif MWCC_ARM
extern int func_00466720(UInt32 qual);
// b137 (0x477C30): a qualifier's alignment first; integers are aligned by their size up to 4
// (long long to 4), floats to 4, and there is no maximum alignment
SInt16 CMach_GetTypeAlign(Type* type, UInt32 qual) {
    SInt16 align;

    if ((align = func_00466720(qual))) {
        return align;
    }
restart:
    switch (type->type) {
        case TYPEVOID:
            return 0;
        case TYPEENUM:
            type = TYPE_ENUM(type)->enumtype;
        case TYPEINT:
            switch (type->size) {
                case 1:
                    return 1;
                case 2:
                    return 2;
                default:
                    return 4;
            }
        case TYPEFLOAT:
            return 4;
        case TYPESTRUCT:
            return TYPE_STRUCT(type)->align;
        case TYPECLASS:
            return TYPE_CLASS(type)->align;
        case TYPEFUNC:
            return 0;
        case TYPEBITFIELD:
            type = TYPE_BITFIELD(type)->bitfieldtype;
            goto restart;
        case TYPETEMPLATE:
            return 1;
        case TYPEMEMBERPOINTER:
        case TYPEPOINTER:
            return 4;
        case TYPEARRAY:
            type = TYPE_POINTER(type)->target;
            goto restart;
        default:
            CError_Internal("CMachine.c", 989);
            return 0;
    }
}
#else
#undef CError_B87_SHIFT
#define CError_B87_SHIFT -13 // b87 asserts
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
#undef CError_B87_SHIFT
#define CError_B87_SHIFT 0
#endif

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
// The alignment an __attribute__((aligned)) qualifier asks for, or 0.
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-234)
#endif
#if MWCC_PS2_SHARED && !MWCC_OLD && !MWCC_ARM
// mwccps2 (b198 0x471DA0, b210): the masked bits in a local and an if-chain (the PS2 b198
// decompilation's)
#undef CError_B103_SHIFT
#define CError_B103_SHIFT -6 // b103 asserts
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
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
#undef CError_B103_SHIFT
#define CError_B103_SHIFT 0
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#elif MWCC_ARM
// b137 (0x4766C0): the alignment field is the five bits from bit 24, n giving 1 << (n - 1)
int func_00466720(UInt32 qual) {
    switch (qual & 0x1F000000) {
        case 0:
            return 0;
        case 0x1000000:
            return 1;
        case 0x2000000:
            return 2;
        case 0x3000000:
            return 4;
        case 0x4000000:
            return 8;
        case 0x5000000:
            return 0x10;
        case 0x6000000:
            return 0x20;
        case 0x7000000:
            return 0x40;
        case 0x8000000:
            return 0x80;
        case 0x9000000:
            return 0x100;
        case 0xA000000:
            return 0x200;
        case 0xB000000:
            return 0x400;
        case 0xC000000:
            return 0x800;
        case 0xD000000:
            return 0x1000;
        case 0xE000000:
            return 0x2000;
        default:
            return 0;
    }
}
#else
#undef CError_B87_SHIFT
#define CError_B87_SHIFT -10 // b87 asserts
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
#undef CError_B87_SHIFT
#define CError_B87_SHIFT 0
#endif
#if MWCC_OLD_LATE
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
    align = CMACH_TYPE_ALIGN(type);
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
#if MWCC_OLD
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
#if MWCC_ARM
    // 0x4767C0: nothing (wchar_t keeps its two bytes: #pragma ushort_wchar_t changes no option)
#elif MWCC_OLD_EARLY
    // b69 (0x457400), 011126, 2.3.3: wchar_t keeps its two bytes
#elif MWCC_OLD_LATE
    stwchar.size = COPTS_WCHAR.ushort_wchar_t ? stunsignedshort.size : stsignedint.size;
#else
    stwchar.size = copts.ushort_wchar_t ? stunsignedshort.size : stsignedint.size;
#endif
#if !MWCC_ARM
    if (copts.mips_long64) {
        stsignedlong.size = 8;
        stunsignedlong.size = 8;
    }
    data_00624FD4 = 0;
#endif
}

#if !MWCC_OLD
static SInt32 cmach_structstart;
static SInt16 cmach_curbfsize;
static SInt32 cmach_structoffset;
#endif

#if MWCC_OLD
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
#if MWCC_ARM // b137: jumps to one return (not matched yet)
    if (Type_RequiresMemoryReturn(tfunc->functype)) {
#else
    if (func_00436B30(tfunc->functype) == 1) {
#endif
        return 1;
    }
    return 0;
}

#if MWCC_OLD_011126_LINE
// 011126 0x459100 (b69 0x458EA0): is a value of the type returned through memory? The
// front end's test for a call result it must copy to a temporary (CExpr_LValue, a '.'
// on a call, a call through a member function pointer): a quadword class returned in a
// VU0 register (func_00436B30's 2) is copied
Boolean b011126_ResultInMemory(Type* type) {
    return func_00436B30(type) == 1;
}
#endif

#if MWCC_ARM
// b137 keeps the classic layout: a run of bitfields shares one unit of its type's size while the
// next one fits and has a type of the same size; a member after a bitfield starts past the unit
static SInt32 cmach_curbfoffset; // 0x607CF0: the current bitfield unit's offset
static SInt16 cmach_curbfbasesize; // 0x607CF4: its size

// b137 0x477D30
SInt32 CMach_StructLayoutGetOffset(Type* type, UInt32 qual) {
    SInt32 align;
    SInt32 offset;
    UInt32 q;

    cmach_curbfsize = 0;
    q = CParser_GetTypeQualifiers(type, qual);
    if (q & 0x1F000000) {
        align = func_00466720(q);
        offset = (cmach_structoffset + align - 1) & ~(align - 1);
    } else {
        offset = cmach_structoffset + CMach_MemberAlignValue(type, cmach_structoffset);
    }
    cmach_structoffset = offset + type->size;
    return offset;
}

// b137 0x477D20
SInt32 CMach_StructLayoutGetCurSize(void) {
    return cmach_structoffset;
}

// b137 0x477D00
void CMach_StructLayoutInitOffset(SInt32 offset) {
    cmach_structoffset = offset;
    cmach_curbfsize = 0;
}

// b137 0x477DA0: the byte offset of the field's unit; tbitfield->offset gets the bit offset in it
SInt32 CMach_StructLayoutBitfield(TypeBitfield* tbitfield, UInt32 qual) {
    SInt16 pad;
    SInt16 basesize;
    SInt16 bits;

    pad = cmach_structoffset & 1;
    switch (tbitfield->bitfieldtype->size) {
        case 1:
            pad = 0;
            basesize = 1;
            bits = 8;
            break;
        case 2:
            basesize = 2;
            bits = 16;
            break;
        case 4:
            pad = (cmach_structoffset & 3) ? 4 - (cmach_structoffset & 3) : 0;
            basesize = 4;
            bits = 32;
            break;
        default:
            CError_Internal("CMachine.c", 1090);
    }

    if (cmach_curbfsize) {
        if (tbitfield->bitlength &&
            (UInt8)tbitfield->bitlength + cmach_curbfsize <= bits &&
            cmach_curbfbasesize == basesize) {
            tbitfield->offset = cmach_curbfsize;
            cmach_curbfsize += (UInt8)tbitfield->bitlength;
            return cmach_curbfoffset;
        }
        cmach_structoffset += pad;
        cmach_curbfsize = 0;
        cmach_curbfbasesize = basesize;
        if (!tbitfield->bitlength) {
            return cmach_structoffset;
        }
        cmach_curbfoffset = cmach_structoffset;
        cmach_structoffset += basesize;
        tbitfield->offset = cmach_curbfsize;
        cmach_curbfsize += (UInt8)tbitfield->bitlength;
        return cmach_curbfoffset;
    }

    cmach_structoffset += pad;
    if (!tbitfield->bitlength) {
        return cmach_structoffset;
    }
    cmach_curbfsize = (UInt8)tbitfield->bitlength;
    cmach_curbfbasesize = basesize;
    cmach_curbfoffset = cmach_structoffset;
    cmach_structoffset += basesize;
    tbitfield->offset = 0;
    return cmach_curbfoffset;
}
#else
SInt32 CMach_StructLayoutGetOffset(Type* type, UInt32 qual) {
    SInt32 align;
    SInt32 mask;
    SInt16 pad;
    SInt32 offset;
    UInt32 q;

#if PS2_BEFORE(103) // b95 tests the pointer first
    if (type->type == TYPEPOINTER || type->type == TYPEMEMBERPOINTER) {
#else
    if (type->type == TYPEMEMBERPOINTER || type->type == TYPEPOINTER) {
#endif
        q = 0;
    } else {
        q = CParser_GetTypeQualifiers(type, qual);
    }
    cmach_curbfsize = 0;
    align = func_00466720(q);
    offset = cmach_structoffset;
    if (align <= 0 && (align = CMACH_TYPE_ALIGN(type)) <= 1) {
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
#if MWCC_OLD_LATE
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
        if (align <= 0 && (a = CMACH_TYPE_ALIGN(tbitfield->bitfieldtype)) <= 1) {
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
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#endif // MWCC_ARM
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0

// 0x464EE0: is a function result of this type returned through memory?
// Aggregates and the 12-byte member function pointers are.
Boolean Type_RequiresMemoryReturn(Type* type) {
#if MWCC_ARM
    // b137 (0x477F10): a struct larger than a word, a class that is not POD or larger than a
    // word, a member pointer that is not a word; an array is not returned
    switch (type->type) {
        case TYPESTRUCT:
            return type->size > 4;
        case TYPECLASS:
            if (!CClass_IsPODClass(TYPE_CLASS(type))) {
                return TRUE;
            }
            return type->size > 4;
        case TYPEMEMBERPOINTER:
            return type->size != 4;
        default:
            return FALSE;
    }
#endif
    if (IS_TYPE_CLASS(type) && !CClass_IsPODClass(TYPE_CLASS(type))) {
        return TRUE;
    }
#if MWCC_PS2_SHARED
    // b210 tests a 4-byte member pointer that is not 4 bytes (never true)
    if (IS_TYPE_MEMBERPOINTER(type) && type->size == 4 && type->size != 4) {
        return TRUE;
    }
#endif
#if MWCC_OLD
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

    if ((align = CMACH_TYPE_ALIGN(type)) <= 1) {
        return 0;
    }
    return (align - 1) & (align - (offset & (align - 1)));
}

#if MWCC_ARM
// b137 0x477B80: the most aligned member's alignment, counting a qualifier's, but the first member
// aligned to exactly 4 ends the search
int CMach_GetStructAlign(TypeStruct* tstruct) {
    int best;
    int align;
    StructMember* member;

    best = 1;
    for (member = tstruct->members; member; member = member->next) {
        align = CMach_GetTypeAlign(member->type, member->qual);
        if (align > best) {
            if (align == 4) {
                return 4;
            }
            best = align;
        }
    }
    return best;
}

// b137 0x477BC0: the same over the bases and the data members; a vtable pointer adds nothing
SInt16 CMach_GetClassAlign(TypeClass* tclass) {
    ClassList* base;
    ObjMemberVar* ivar;
    int align;
    int best;

    best = 1;
    for (base = tclass->bases; base; base = base->next) {
        align = base->base->align;
        if (align > best) {
            if (align == 4) {
                return 4;
            }
            best = align;
        }
    }
    for (ivar = tclass->ivars; ivar; ivar = ivar->next) {
        align = CMach_GetTypeAlign(ivar->type, ivar->qual);
        if (align > best) {
            if (align == 4) {
                return 4;
            }
            best = align;
        }
    }
    return best;
}
#define CMACH_ARM_SKIP_ALIGN 1
#endif
#if !CMACH_ARM_SKIP_ALIGN
// The alignment of a struct: its most aligned member.
int CMach_GetStructAlign(TypeStruct* tstruct) {
    int best;
    int align;
    StructMember* member;

    best = 1;
#if COPTS_B151_FIELDS
    if ((tstruct->size <= 1 && copts.mwabi_bitfields) || tstruct->size < 1) {
#else
    if (tstruct->size <= 1) { // b145: no #pragma mwabi_bitfields
#endif
        return 1;
    }
    for (member = tstruct->members; member; member = member->next) {
#if PS2_BEFORE(103) // b95 tests the pointer first
        if (member->type->type == TYPEPOINTER || member->type->type == TYPEMEMBERPOINTER) {
#else
        if (member->type->type == TYPEMEMBERPOINTER || member->type->type == TYPEPOINTER) {
#endif
            align = CMACH_TYPE_ALIGN(member->type);
        } else if (!(align = func_00466720(member->qual))) {
            align = CMACH_TYPE_ALIGN(member->type);
        }
        if (align > best) {
            best = align;
        }
    }
    return best;
}

#if !MWCC_OLD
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
#if MWCC_OLD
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
#if PS2_BEFORE(103) // b95 tests the pointer first
        if (ivar->type->type == TYPEPOINTER || ivar->type->type == TYPEMEMBERPOINTER) {
#else
        if (ivar->type->type == TYPEMEMBERPOINTER || ivar->type->type == TYPEPOINTER) {
#endif
            align = CMACH_TYPE_ALIGN(ivar->type);
        } else if (!(align = func_00466720(ivar->qual))) {
            align = CMACH_TYPE_ALIGN(ivar->type);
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
#if PS2_BEFORE(103) // b95 tests the pointer first
        if (ivar->type->type == TYPEPOINTER || ivar->type->type == TYPEMEMBERPOINTER) {
#else
        if (ivar->type->type == TYPEMEMBERPOINTER || ivar->type->type == TYPEPOINTER) {
#endif
            align = CMACH_TYPE_ALIGN(ivar->type);
        } else if (!(align = func_00466720(ivar->qual))) {
            align = CMACH_TYPE_ALIGN(ivar->type);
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
#endif // !CMACH_ARM_SKIP_ALIGN

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
// 2.4.7's, plus the 3.0.1 64-bit conversions and 16-byte check; division
// by zero is an error here.
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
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
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

// 3.0.1 converts 8-byte values as well (0x465AF0)
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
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
#if OLD_IS(OLD_233)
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
#if OLD_IS(OLD_233)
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
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

// 3.0.1 (0x465A60 down to 0x465510; addresses from the reverse link order)
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
#if MWCC_ARM
// b137 0x477370: only a 64-bit type is converted as 64 bits; anything narrower takes the value as
// an x86 conversion to a 32-bit integer gives it (for unsigned, the low half of the 64-bit
// truncation; for signed, 0x80000000 when it is out of range), not cut to the type's size
CInt64 CMach_CalcIntConvertFromFloat(Type* type, Float fval) {
    CInt64 result;
    double value = fval.data.value;

    if (type->size == 8) {
        if (is_unsigned(type)) {
            CInt64_ConvertUFromLongDouble(&result, value);
        } else {
            CInt64_ConvertFromLongDouble(&result, value);
        }
    } else if (is_unsigned(type)) {
        long long v;
        if (value != value || value >= 9223372036854775808.0 || value < -9223372036854775808.0) {
            v = (long long)0x8000000000000000ULL;
        } else {
            v = (long long)value;
        }
        CInt64_SetULong(&result, (UInt32)v);
    } else {
        SInt32 v;
        if (value != value || value >= 2147483648.0 || value <= -2147483649.0) {
            v = (SInt32)0x80000000U;
        } else {
            v = (SInt32)value;
        }
        CInt64_SetLong(&result, v);
    }
    return result;
}
#else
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
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

extern void func_00455A20(void* mem, void* src, int len);

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-234)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
void CMach_InitIntMem(Type* type, CInt64 val, void* mem) {
    UInt32 lg;
#if MWCC_ARM // b137 (0x4774A0): in the target's byte order
    UInt8 b;
    UInt16 h;

    if (type->type != TYPEINT) {
        CError_Internal("CMachine.c", 578);
        return;
    }
    switch (type->size) {
        case 1:
            b = CInt64_GetULong(&val);
            memcpy(mem, &b, 1);
            break;
        case 2:
            h = CTool_EndianConvertWord16(CInt64_GetULong(&val));
            memcpy(mem, &h, 2);
            break;
        case 4:
            lg = CTool_EndianConvertWord32(CInt64_GetULong(&val));
            memcpy(mem, &lg, 4);
            break;
        case 8:
            CTool_EndianConvertWord64(val, mem);
            break;
        default:
            CError_Internal("CMachine.c", 574);
    }
    return;
#endif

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
#if OLD_IS(OLD_011126)
                    func_00455A20(mem, &val, 4); // 011126 (0x4587F0): four bytes (020123: 16)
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
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCC_ARM
// b137 (0x477590): the integer of type stored at mem, in the target's byte order (IroEval reads
// constant data with it); a char or short is sign-extended whatever its signedness
CInt64 CMach_MemIntValue(Type* type, void* mem) {
    CInt64 val;
    CInt64 raw;
    UInt32 lg;
    UInt16 h;
    SInt8 b;

    switch (type->type) {
        case TYPEINT:
        case TYPEENUM:
            switch (type->size) {
                case 1:
                    memcpy(&b, mem, 1);
                    CInt64_SetULong(&val, b);
                    return val;
                case 2:
                    memcpy(&h, mem, 2);
                    h = CTool_EndianConvertWord16(h);
                    CInt64_SetULong(&val, (SInt16)h);
                    return val;
                case 4:
                    memcpy(&lg, mem, 4);
                    lg = CTool_EndianConvertWord32(lg);
                    CInt64_SetULong(&val, lg);
                    return val;
                case 8:
                    memcpy(&raw, mem, 8);
                    CTool_EndianConvertWord64(raw, (char*)&val);
                    return val;
            }
            CError_Internal("CMachine.c", 626);
            return cint64_zero;
    }
    CError_Internal("CMachine.c", 630);
    return cint64_zero;
}
#endif

// 3.0.1 inlines this into CalcFloatDiadic/Monadic, which link before it
#if MWCC_OLD
// 3.0.1 inlines this into CalcFloatDiadic/Monadic, which link before it
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -76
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
#if OLD_IS(OLD_233)
            CError_FATAL(771);
#else
            CError_FATAL(818);
#endif
    }
    return fval;
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif

#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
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
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0

#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
Float CMach_CalcFloatMonadic(Type* type, short op, Float fval) {
    if (op != '-') {
        CError_FATAL(741);
    }

    fval.data.value = -fval.data.value;
    return CMach_CalcFloatConvert(type, fval);
}
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-247)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (13)
#endif
#endif
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
#undef CError_B103_SHIFT
#define CError_B103_SHIFT -6 // b103 asserts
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
#if OLD_IS(OLD_233)
            CError_FATAL(716);
#else
            CError_FATAL(763);
#endif
            return FALSE;
    }
}
#undef CError_B103_SHIFT
#define CError_B103_SHIFT 0
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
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

#if !MWCC_OLD_LATE
Boolean CMach_FloatIsZero(Float fval) {
#if OLD_IS(OLD_233) // 2.3.3 loads the argument first (0x45CD30)
    return 0.0 == fval.data.value;
#else
    return fval.data.value == 0.0;
#endif
}
#endif

Boolean CMach_FloatIsOne(Float fval) {
#if OLD_IS(OLD_233) // 2.3.3 loads the argument first (0x45CD30)
    return 1.0 == fval.data.value;
#else
    return fval.data.value == 1.0;
#endif
}

#if MWCC_OLD_LATE
Boolean CMach_FloatIsZero(Float fval) {
    return fval.data.value == 0.0;
}

#endif
extern const double data_005CCB50; // -1.0 (ours would land in writable .data)

Boolean CMach_FloatIsNegOne(Float fval) {
    return data_005CCB50 == fval.data.value;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (-234)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -4 // b119 asserts
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -10 // b95 asserts
void CMach_InitFloatMem(Type* type, Float val, void* mem) {
    float f;

#if MWCC_ARM // b137 (0x477A00): in the target's byte order
    double d;

    if (type->type == TYPEFLOAT) {
        switch (type->size) {
            case 4:
                f = val.data.value;
                memcpy(mem, &f, 4);
                CTool_EndianConvertMem(mem, 4);
                return;
            case 8:
                d = val.data.value;
                memcpy(mem, &d, 8);
                CTool_EndianConvertMem(mem, 8);
                return;
        }
    }
    CError_Internal("CMachine.c", 838);
    return;
#endif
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
#if OLD_IS(OLD_233)
                CError_FATAL(589);
#else
                CError_FATAL(883);
#endif
        }
        return;
    }
#if OLD_IS(OLD_233)
    CError_FATAL(594);
#else
    CError_FATAL(888);
#endif
}
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#if MWCC_ARM
// b137 (0x477AA0): the floating value of type stored at mem, in the target's byte order
Float CMach_MemFloatValue(Type* type, void* mem) {
    Float val;
    float f;
    double d;

    if (type->type == TYPEFLOAT) {
        switch (type->size) {
            case 4:
                memcpy(&f, mem, 4);
                CTool_EndianConvertMem(&f, 4);
                val.data.value = f;
                return val;
            case 8:
                memcpy(&d, mem, 8);
                CTool_EndianConvertMem(&d, 8);
                val.data.value = d;
                return val;
        }
    }
    CError_Internal("CMachine.c", 870);
    val.data.value = 0.0;
    return val;
}
#endif

void CMach_PrintFloat(char* buf, Float val) {
    sprintf(buf, "%g", val.data.value);
}

extern char volatileasm; // 0x625E8E (inline asm)
#include "compiler/CInline.h"

// 0x464D50 / 0x464CE0: an inline function's back-end options are a
// snapshot of the first 0x144 bytes of copts plus volatileasm; restoring
// puts back the first 0x140 bytes and volatileasm
#if PS2_BEFORE(119) || (MWCCPS2 && MWCC_OLD && !MWCC_OLD_BE145)
// b95 (0x4721F0 / 0x472000): the copts fields b69 copies and four more (0x38 bytes)
struct B95BackEndOptions {
    UInt32 mips_option3B; // 0x00
    SInt16 mips_flags02; // 0x04
    UInt8 optimizationlevel; // 0x06
    UInt8 force_active; // 0x07
    UInt8 unsigned_char; // 0x08
    UInt8 interrupt; // 0x09
    UInt8 debuglisting; // 0x0A
    UInt8 dumpir; // 0x0B
    UInt8 optimizesize; // 0x0C
    UInt8 far_call; // 0x0D
    UInt8 inline_intrinsics; // 0x0E
    UInt8 schedule; // 0x0F
    UInt8 tailcall; // 0x10
    UInt8 unknown36; // 0x11
    UInt8 commonsubs; // 0x12
    UInt8 loopinvariants; // 0x13
    UInt8 propagation; // 0x14
    UInt8 deadstore; // 0x15
    UInt8 strengthreduction; // 0x16
    UInt8 pad17[1];
    UInt8 unknownEE; // 0x18
    UInt8 unrolling; // 0x19
    UInt8 multiplepasses; // 0x1A
    UInt8 unrollfactor; // 0x1B
    UInt8 unrollinstrfactor; // 0x1C
    UInt8 peephole; // 0x1D
    UInt8 trunc; // 0x1E
    UInt8 fast_fptosi; // 0x1F
    UInt8 prefetch; // 0x20
    UInt8 sqrt; // 0x21
    UInt8 mips_option23; // 0x22
    UInt8 asmsemicolcomment; // 0x23
    UInt8 asmpoundcomment; // 0x24
    UInt8 mips_option3C; // 0x25
    UInt8 nofpregforblkmv; // 0x26
    UInt8 mips_option33; // 0x27
    UInt8 divbyzerocheck; // 0x28
    UInt8 mips_option3A; // 0x29
    UInt8 padloop; // 0x2A
    UInt8 cats; // 0x2B
    UInt8 nomacro; // 0x2C
    UInt8 dividefix; // 0x2D
    UInt8 usefloatacc; // 0x2E
    UInt8 warn_inlineasm; // 0x2F
    UInt8 irocseglobaladdresses; // 0x30
    UInt8 pad31[1];
    UInt8 fastmath; // 0x32
    UInt8 pad33[1];
    UInt8 mips_option43; // 0x34
    UInt8 function_align16; // 0x35
    UInt8 volatileasm; // 0x36
    UInt8 memoryrewrite; // 0x37
};
#endif
#if !(PS2_SINCE(103) && PS2_BEFORE(119))
#if MWCC_PS2_SHARED
// b210 saves all of copts (0x14C bytes); restoring keeps the current
// oldprefixname and cursegmentname (pointers)
void CMach_GetBackEndOptions(struct CInlineBackendOptions* options) {
#if MWCC_OLD
    options->interrupt = copts.interrupt;
    options->debuglisting = copts.debuglisting;
    options->dumpir = copts.dumpir;
#if OLD_IS(OLD_233)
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
#if !OLD_IS(OLD_233) // 2.3.3's copts has no unknown66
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
#if MWCC_OLD_011126_LINE
    // 011126 (0x459402): the VU0 register options are saved too (+0x31, +0x33)
    options->unused31 = copts.enable_vu0_registers;
    options->fastmath = COPTS_T.fastmath;
    (&options->fastmath)[1] = copts.vu0_register_number;
#else
    options->fastmath = COPTS_T.fastmath;
#endif
#elif PS2_BEFORE(119) || (MWCCPS2 && MWCC_OLD && !MWCC_OLD_BE145)
    struct B95BackEndOptions* opts = (struct B95BackEndOptions*)options;

    opts->interrupt = copts.interrupt;
    opts->debuglisting = copts.debuglisting;
    opts->dumpir = copts.dumpir;
    opts->mips_option3B = copts.mips_option3B;
    opts->optimizationlevel = copts.optimizationlevel;
    opts->force_active = copts.force_active;
    opts->unsigned_char = copts.unsigned_char;
    opts->optimizesize = copts.optimizesize;
    opts->far_call = copts.far_call;
    opts->inline_intrinsics = copts.inline_intrinsics;
    opts->mips_flags02 = copts.mips_flags02;
    opts->schedule = copts.schedule;
    opts->tailcall = copts.tailcall;
    opts->unknown36 = copts.unknown36[0];
    opts->commonsubs = copts.commonsubs;
    opts->loopinvariants = copts.loopinvariants;
    opts->propagation = copts.propagation;
    opts->deadstore = copts.deadstore;
    opts->strengthreduction = copts.strengthreduction;
    opts->unknownEE = copts.unknownEE[0];
    opts->unrolling = copts.unrolling;
    opts->peephole = copts.peephole;
    opts->multiplepasses = copts.multiplepasses;
    opts->unrollfactor = copts.unrollfactor;
    opts->unrollinstrfactor = copts.unrollinstrfactor;
    opts->trunc = copts.trunc;
    opts->fast_fptosi = copts.fast_fptosi;
    opts->prefetch = copts.prefetch;
    opts->sqrt = copts.sqrt;
    opts->mips_option23 = copts.mips_option23;
    opts->mips_option3C = copts.mips_option3C;
    opts->asmsemicolcomment = copts.asmsemicolcomment;
    opts->asmpoundcomment = copts.asmpoundcomment;
    opts->nofpregforblkmv = copts.nofpregforblkmv;
    opts->mips_option33 = copts.mips_option33;
    opts->divbyzerocheck = copts.divbyzerocheck;
    opts->mips_option3A = copts.mips_option3A;
    opts->padloop = copts.padloop;
    opts->cats = copts.cats;
    opts->dividefix = copts.dividefix;
    opts->nomacro = copts.nomacro;
    opts->usefloatacc = copts.usefloatacc;
    opts->warn_inlineasm = copts.warn_inlineasm;
    opts->irocseglobaladdresses = copts.irocseglobaladdresses;
    opts->fastmath = copts.fastmath;
    opts->mips_option43 = copts.mips_option43;
    opts->function_align16 = copts.function_align16;
    opts->volatileasm = copts.volatileasm;
    COPTS_B95(opts->memoryrewrite = copts.memoryrewrite;)
#else
    *(CompilerLinkerOptions*)options->copts = copts;
    options->volatileasm = volatileasm;
#endif
}

#if !MWCC_OLD
void CMach_SetBackEndOptions(struct CInlineBackendOptions* options) {
#if !MWCC_ARM // b137: copts holds the prefix file name itself
    StringPtr oldprefixname;
#endif
    struct HashNameNode* cursegmentname;
#endif

#if MWCC_OLD
    void CMach_SetBackEndOptions(struct CInlineBackendOptions * options) {
        copts.interrupt = options->interrupt;
        copts.debuglisting = options->debuglisting;
        copts.dumpir = options->dumpir;
#if OLD_IS(OLD_233)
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
#if !OLD_IS(OLD_233) // 2.3.3's copts has no unknown66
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
#if MWCC_OLD_011126_LINE
        // 011126 (0x4595B1): and restored (fastmath still is not)
        copts.enable_vu0_registers = options->unused31;
        copts.vu0_register_number = (&options->fastmath)[1];
#endif
#elif PS2_BEFORE(119) || (MWCCPS2 && MWCC_OLD && !MWCC_OLD_BE145)
// fastmath is saved but not restored
struct B95BackEndOptions* opts = (struct B95BackEndOptions*)options;

copts.interrupt = opts->interrupt;
copts.debuglisting = opts->debuglisting;
copts.dumpir = opts->dumpir;
copts.mips_option3B = opts->mips_option3B;
copts.optimizationlevel = opts->optimizationlevel;
copts.force_active = opts->force_active;
copts.unsigned_char = opts->unsigned_char;
copts.optimizesize = opts->optimizesize;
copts.far_call = opts->far_call;
copts.inline_intrinsics = opts->inline_intrinsics;
copts.mips_flags02 = opts->mips_flags02;
copts.schedule = opts->schedule;
copts.tailcall = opts->tailcall;
copts.unknown36[0] = opts->unknown36;
copts.commonsubs = opts->commonsubs;
copts.loopinvariants = opts->loopinvariants;
copts.propagation = opts->propagation;
copts.deadstore = opts->deadstore;
copts.strengthreduction = opts->strengthreduction;
copts.unknownEE[0] = opts->unknownEE;
copts.unrolling = opts->unrolling;
copts.peephole = opts->peephole;
copts.multiplepasses = opts->multiplepasses;
copts.unrollfactor = opts->unrollfactor;
copts.unrollinstrfactor = opts->unrollinstrfactor;
copts.trunc = opts->trunc;
copts.fast_fptosi = opts->fast_fptosi;
copts.prefetch = opts->prefetch;
copts.sqrt = opts->sqrt;
copts.mips_option23 = opts->mips_option23;
copts.mips_option3C = opts->mips_option3C;
copts.asmsemicolcomment = opts->asmsemicolcomment;
copts.asmpoundcomment = opts->asmpoundcomment;
copts.nofpregforblkmv = opts->nofpregforblkmv;
copts.mips_option33 = opts->mips_option33;
copts.divbyzerocheck = opts->divbyzerocheck;
copts.mips_option3A = opts->mips_option3A;
copts.padloop = opts->padloop;
copts.cats = opts->cats;
copts.dividefix = opts->dividefix;
copts.nomacro = opts->nomacro;
copts.usefloatacc = opts->usefloatacc;
copts.warn_inlineasm = opts->warn_inlineasm;
copts.irocseglobaladdresses = opts->irocseglobaladdresses;
copts.mips_option43 = opts->mips_option43;
copts.function_align16 = opts->function_align16;
copts.volatileasm = opts->volatileasm;
COPTS_B95(copts.memoryrewrite = opts->memoryrewrite;)
#else
#if !MWCC_ARM
oldprefixname = copts.oldprefixname;
#endif
cursegmentname = copts.cursegmentname;
copts = *(CompilerLinkerOptions*)options->copts;
volatileasm = options->volatileasm;
#if !MWCC_ARM
copts.oldprefixname = oldprefixname;
#endif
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
#if MWCC_OLD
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
#if !MWCC_OLD // 3.0.1: called from ObjGen.c's func_00464BE0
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
#if MWCC_OLD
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

#if MWCC_OLD // 3.0.1: in ObjGen.c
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

#if MWCC_OLD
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

    // 0x464C90: aggregates larger than a word are passed by address (b137: none, a struct goes
    // in the argument registers and on the stack)
    Boolean CMach_PassResultInHiddenArg(Type * type) {
#if MWCC_ARM
#elif MWCCPS2
#if MWCC_OLD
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

#if PS2_SINCE(103) && PS2_BEFORE(119)
    // b103 (0x4760B0 / 0x475EC0): field by field, as b52; restoring leaves fastmath alone
    void CMach_GetBackEndOptions(struct CInlineBackendOptions * options) {
        options->interrupt = copts.interrupt;
        options->debuglisting = copts.debuglisting;
        options->dumpir = copts.dumpir;
        options->unknown3D = copts.mips_option3B;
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
        options->lifetimes = copts.unknownEE[0];
        options->unrolling = copts.unrolling;
        options->peephole = copts.peephole;
        options->multiplepasses = copts.multiplepasses;
        options->unrollfactor = copts.unrollfactor;
        options->unrollinstrfactor = copts.unrollinstrfactor;
        options->trunc = copts.trunc;
        options->fast_fptosi = copts.fast_fptosi;
        options->prefetch = copts.prefetch;
        options->sqrt = copts.sqrt;
        options->mips_option23 = copts.mips_option23;
        options->unknown66 = copts.mips_option3C;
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
        options->irocseglobaladdresses = copts.irocseglobaladdresses;
        options->fastmath = copts.fastmath;
        options->mips_option43 = copts.mips_option43;
        options->function_align16 = copts.function_align16;
        options->volatileasm = copts.volatileasm;
        options->memoryrewrite = copts.memoryrewrite;
    }

    void CMach_SetBackEndOptions(struct CInlineBackendOptions * options) {
        copts.interrupt = options->interrupt;
        copts.debuglisting = options->debuglisting;
        copts.dumpir = options->dumpir;
        copts.mips_option3B = options->unknown3D;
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
        copts.unknownEE[0] = options->lifetimes;
        copts.unrolling = options->unrolling;
        copts.peephole = options->peephole;
        copts.multiplepasses = options->multiplepasses;
        copts.unrollfactor = options->unrollfactor;
        copts.unrollinstrfactor = options->unrollinstrfactor;
        copts.trunc = options->trunc;
        copts.fast_fptosi = options->fast_fptosi;
        copts.prefetch = options->prefetch;
        copts.sqrt = options->sqrt;
        copts.mips_option23 = options->mips_option23;
        copts.mips_option3C = options->unknown66;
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
        copts.irocseglobaladdresses = options->irocseglobaladdresses;
        copts.mips_option43 = options->mips_option43;
        copts.function_align16 = options->function_align16;
        copts.volatileasm = options->volatileasm;
        copts.memoryrewrite = options->memoryrewrite;
    }
#endif

#if MWCC_ARM
    // b137 (0x477880): the float constant at the text, an error if there is none
    char* CMach_ScanFloat(char* input, Float* result, Boolean* fail) {
        double resultval;
        char* outpos;

        if (!(outpos = ScanFloat(input, &resultval, fail))) {
            CError_ErrorTerm(ERR_NUMBER_OUT_RANGE);
        }

        if (*fail) {
            result->data.value = 0.0;
        } else {
            result->data.value = resultval;
        }

        return outpos;
    }
#endif
