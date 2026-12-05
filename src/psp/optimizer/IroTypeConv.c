// mwccpsp 3.0.1 optimizer type conversions (0x55A3F0..0x55A620): they sit
// between IroVars.c's checks and IroEval.c in the original.
#include "compiler/IroDump.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroUtil.h"
#include "compiler/CParser.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include <stdio.h>
#include <string.h>

// a conversion between integer types that keeps every value: to a type at
// least as wide with the same signedness, or from unsigned to a wider signed
Boolean func_0055A3F0(IROLinear* conv) {
    Type* from = conv->u.monadic->rtype;
    Type* to = conv->rtype;
    SInt32 fromsize;
    SInt32 tosize;
    Boolean fromunsigned;
    Boolean tounsigned;

    if (!IS_TYPE_INT(from) ||
        TYPE_INTEGRAL(from)->integral >= 0x11 ||
        !IS_TYPE_INT(to) ||
        TYPE_INTEGRAL(to)->integral >= 0x11) {
        return FALSE;
    }
    fromsize = from->size;
    tosize = to->size;
    fromunsigned = is_unsigned(from);
    tounsigned = is_unsigned(to);
    if (fromunsigned == tounsigned && tosize >= fromsize) {
        return TRUE;
    }
    if (fromunsigned == TRUE && !tounsigned && tosize > fromsize) {
        return TRUE;
    }
    return FALSE;
}

// linear converted to type: !!linear for bool, else a typecast (folded into an
// inner widening cast). Added to list, or pasted after linear.
IROLinear* IRO_MakeTypeConversion(IROLinear* linear, Type* type, IROList* list) {
    IROLinear* not1;
    IROLinear* not2;
    IROLinear* conv;

    if (IS_TYPE_INT(type) && TYPE_INTEGRAL(type)->integral == IT_BOOL) {
        not1 = IRO_NewLinear(IROLinearOp1Arg);
        *not1 = *linear;
        not1->type = IROLinearOp1Arg;
        not1->nodetype = ELOGNOT;
        not1->index = IRO_NumLinear++;
        not1->rtype = type;
        not1->u.monadic = linear;
        not2 = IRO_NewLinear(IROLinearOp1Arg);
        not1->next = not2;
        *not2 = *linear;
        not2->type = IROLinearOp1Arg;
        not2->nodetype = ELOGNOT;
        not2->index = IRO_NumLinear++;
        not2->rtype = type;
        not2->u.monadic = not1;
        not2->next = NULL;
        if (list) {
            IRO_AddToList(not1, list);
        } else {
            IRO_PasteAfter(not1, not2, linear);
        }
        return not2;
    }

    conv = IRO_NewLinear(IROLinearOp1Arg);
    *conv = *linear;
    conv->type = IROLinearOp1Arg;
    conv->nodetype = ETYPCON;
    conv->index = IRO_NumLinear++;
    conv->rtype = type;
    conv->u.monadic = linear;
    conv->next = NULL;
#if !MWCCPS2 || MWCCPS2_BUILD >= 198 // b145 does not fold into an inner cast
    if (func_0055A3F0(conv) && linear->nodetype == ETYPCON && func_0055A3F0(linear)) {
        linear->rtype = type;
        return linear;
    }
#endif
    if (list) {
        IRO_AddToList(conv, list);
    } else {
        IRO_PasteAfter(conv, conv, linear);
    }
    return conv;
}

void IRO_DumpType(Type* type) {
    char buf[256];

    IRO_SpellType(type, buf);
    IRO_Dump(" (%s)", buf);
}

void IRO_SpellType(Type* type, char* buf) {
    char mybuf[256];
    char mybuf2[256];

    switch (type->type) {
        case TYPEVOID:
            strcpy(buf, "void");
            return;
        case TYPEINT:
            switch (TYPE_INTEGRAL(type)->integral) {
                case IT_BOOL:
                    strcpy(buf, "bool");
                    break;
                case IT_CHAR:
                    strcpy(buf, "char");
                    break;
                case IT_WCHAR_T:
                    strcpy(buf, "wchar_t");
                    break;
                case IT_SCHAR:
                    strcpy(buf, "signed char");
                    break;
                case IT_UCHAR:
                    strcpy(buf, "unsigned char");
                    break;
                case IT_SHORT:
                    strcpy(buf, "short");
                    break;
                case IT_USHORT:
                    strcpy(buf, "unsigned short");
                    break;
                case IT_INT:
                    strcpy(buf, "int");
                    break;
                case IT_UINT:
                    strcpy(buf, "unsigned int");
                    break;
                case IT_LONG:
                    strcpy(buf, "long");
                    break;
                case IT_ULONG:
                    strcpy(buf, "unsigned long");
                    break;
                case IT_LONGLONG:
                    strcpy(buf, "long long");
                    break;
                case IT_ULONGLONG:
                    strcpy(buf, "unsigned long long");
                    break;
            }
            break;
        case TYPEFLOAT:
            switch (TYPE_INTEGRAL(type)->integral) {
                case IT_FLOAT:
                    strcpy(buf, "float");
                    break;
                case IT_SHORTDOUBLE:
                    strcpy(buf, "short double");
                    break;
                case IT_DOUBLE:
                    strcpy(buf, "double");
                    break;
                case IT_LONGDOUBLE:
                    strcpy(buf, "long double");
                    break;
            }
            break;
        case TYPEENUM:
            strcpy(buf, "enum ");
            if (TYPE_ENUM(type)->enumname) {
                strcat(buf, TYPE_ENUM(type)->enumname->name);
            }
            break;
        case TYPESTRUCT:
            strcpy(buf, "struct ");
            if (TYPE_STRUCT(type)->name) {
                strcat(buf, TYPE_STRUCT(type)->name->name);
            }
            break;
        case TYPECLASS:
            strcpy(buf, "class ");
            if (TYPE_CLASS(type)->classname) {
                strcat(buf, TYPE_CLASS(type)->classname->name);
            }
            break;
        case TYPEFUNC:
            IRO_SpellType(TYPE_FUNC(type)->functype, mybuf);
            strcpy(buf, "freturns(");
            strcat(buf, mybuf);
            strcat(buf, ")");
            break;
        case TYPEBITFIELD:
            IRO_SpellType(TYPE_BITFIELD(type)->bitfieldtype, mybuf);
            sprintf(
                buf,
                "bitfield(%s){%d:%d}",
                mybuf,
                TYPE_BITFIELD(type)->offset,
                TYPE_BITFIELD(type)->bitlength
            );
            break;
        case TYPELABEL:
            strcpy(buf, "label");
            break;
        case TYPEPOINTER:
            IRO_SpellType(TPTR_TARGET(type), mybuf);
            strcpy(buf, "pointer(");
            strcat(buf, mybuf);
            strcat(buf, ")");
            break;
        case TYPEARRAY:
            IRO_SpellType(TPTR_TARGET(type), mybuf);
            strcpy(buf, "array(");
            strcat(buf, mybuf);
            strcat(buf, ")");
            break;
        case TYPEMEMBERPOINTER:
            IRO_SpellType(TYPE_MEMBER_POINTER(type)->ty2, mybuf);
            IRO_SpellType(TYPE_MEMBER_POINTER(type)->ty1, mybuf2);
            strcpy(buf, "memberpointer(");
            strcat(buf, mybuf);
            strcat(buf, ",");
            strcat(buf, mybuf2);
            strcat(buf, ")");
            break;
        default:
            break;
    }
}
