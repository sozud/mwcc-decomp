// mwccarm b137's CodeGenUtils.c (0x537700..0x539360): helpers of the expression code generator.
#include "arm/CodeGenExprs.h"
#include "arm/PCode.h"
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/enode.h"
#include "compiler/types.h"
#include "compiler/Alias.h"
#include "compiler/CMachine.h"
#include "compiler/objects.h"

extern UInt8 b137_data_0063D5A2; // copts +0x28: the processor has LDRD/STRD

static void emit_load_word(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags);
static void emit_load_word_indexed(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags);

// 0x537700: n when value is 2^n (0 < n < 31), else 0
int ispowerof2(SInt32 value) {
    int bit = getbit(value);
    return (bit > 0 && bit < 31) ? bit : 0;
}

// 0x537720: a constant in a new register
SInt32 gen_load_constant(SInt32 value) {
    SInt32 reg = ALLOC_REG();
    emitpcode(PC_ILDC, reg, value);
    return reg;
}

// 0x537750: a location as one address register
SInt32 loc_to_register(CGLocation* loc) {
    SInt32 reg = ALLOC_REG();
    switch (loc->kind) {
        case LOC_OBJECT:
            emitpcode(PC_ILDA, reg, loc->obj, loc->offset);
            break;
        case LOC_REGISTER:
            if (loc->offset) {
                emitpcode(PC_IADDI, reg, loc->reg, loc->offset);
            } else {
                emitpcode(PC_ICOPY, reg, loc->reg);
            }
            break;
        case LOC_INDEXED:
            emitpcode(PC_IADD, reg, loc->reg, loc->index);
            break;
    }
    return reg;
}

// 0x5377C0: a value of a type narrower than a word, sign- or zero-extended into a new register
SInt32 gen_extend(SInt32 reg, Type* type) {
    SInt32 result;
    short op;

    switch (type->size) {
        case 1:
            op = is_unsigned(type) ? PC_IEXTBU : PC_IEXTB;
            emitpcode(op, result = ALLOC_REG(), reg);
            break;
        case 2:
            op = is_unsigned(type) ? PC_IEXTHU : PC_IEXTH;
            emitpcode(op, result = ALLOC_REG(), reg);
            break;
        case 4:
            result = reg;
            break;
        default:
            CError_Internal("CodeGenUtils.c", 107);
    }
    return result;
}

// 0x537870: a word-sized value sign- or zero-extended into a new register pair
void gen_extend64(SInt32* first, SInt32* second, SInt32 reg, Type* type) {
    short op;

    switch (type->size) {
        case 1:
        case 2:
        case 4:
            op = is_unsigned(type) ? PC_LEXTWU : PC_LEXTW;
            *first = ALLOC_REG();
            *second = ALLOC_REG();
            emitpcode(op, *second, *first, reg);
            break;
        default:
            CError_Internal("CodeGenUtils.c", 133);
    }
}

// 0x537900: a unary operation
void gen_unary_op(ENode* expr, short op) {
    ENode* operand = expr->data.monadic;
    SInt32 reg = ALLOC_REG();
    GEN_EXPR(operand);
    emitpcode(op, reg, operand->reg);
    expr->reg = reg;
}

// 0x537940: a unary operation on a 64-bit value
void gen_unary_op64(ENode* expr, short op) {
    ENode* operand = expr->data.monadic;
    SInt32 lo = ALLOC_REG();
    SInt32 hi = ALLOC_REG();

    GEN_EXPR(operand);
    if (copts.littleendian) {
        emitpcode(op, hi, lo, operand->regHi, operand->reg);
    } else {
        emitpcode(op, lo, hi, operand->reg, operand->regHi);
    }
    expr->reg = lo;
    expr->regHi = hi;
}

// 0x5379C0: a binary operation: op on two registers, opi with a constant right operand, and
// opi_left with a constant left one (PC_NOP, 0x64: none, both operands go to registers)
void gen_binary_op(ENode* expr, short op, short opi, short opi_left) {
    ENode* left = expr->data.diadic.left;
    ENode* right = expr->data.diadic.right;
    SInt32 reg = ALLOC_REG();

    if (right->type == EINTCONST && opi != PC_NOP) {
        GEN_EXPR(left);
        emitpcode(opi, reg, left->reg, CInt64_GetULong(&right->data.intval));
    } else if (left->type == EINTCONST && opi_left != PC_NOP) {
        GEN_EXPR(right);
        emitpcode(opi_left, reg, right->reg, CInt64_GetULong(&left->data.intval));
    } else {
        GEN_EXPR(left);
        GEN_EXPR(right);
        emitpcode(op, reg, left->reg, right->reg);
    }
    expr->reg = reg;
}

// 0x537F80: a location plus a constant
void loc_add_offset(CGLocation* loc, SInt32 offset) {
    SInt32 reg;

    switch (loc->kind) {
        case LOC_OBJECT:
            loc->offset += offset;
            break;
        case LOC_REGISTER:
            loc->offset += offset;
            break;
        case LOC_INDEXED:
            reg = ALLOC_REG();
            emitpcode(PC_IADD, reg, loc->reg, loc->index);
            loc->kind = LOC_REGISTER;
            loc->reg = reg;
            loc->offset = offset;
            break;
    }
}

// 0x537FD0: the sum of two locations
void loc_add(CGLocation* out, CGLocation* a, CGLocation* b) {
    CGLocation* t;
    SInt32 r1;
    SInt32 r2;

    switch (a->kind * 3 + b->kind) {
        case LOC_OBJECT * 3 + LOC_OBJECT:
            r1 = ALLOC_REG();
            emitpcode(PC_ILDA, r1, a->obj, a->offset);
            r2 = ALLOC_REG();
            emitpcode(PC_ILDA, r2, b->obj, b->offset);
            out->kind = LOC_INDEXED;
            out->reg = r1;
            out->index = r2;
            break;
        case LOC_REGISTER * 3 + LOC_OBJECT:
            t = a;
            a = b;
            b = t;
        case LOC_OBJECT * 3 + LOC_REGISTER:
            r1 = ALLOC_REG();
            emitpcode(PC_ILDA, r1, a->obj, a->offset + b->offset);
            out->kind = LOC_INDEXED;
            out->reg = r1;
            out->index = b->reg;
            break;
        case LOC_INDEXED * 3 + LOC_OBJECT:
            t = a;
            a = b;
            b = t;
        case LOC_OBJECT * 3 + LOC_INDEXED:
            r1 = ALLOC_REG();
            emitpcode(PC_ILDA, r1, a->obj, a->offset);
            r2 = ALLOC_REG();
            emitpcode(PC_IADD, r2, b->reg, b->index);
            out->kind = LOC_INDEXED;
            out->reg = r1;
            out->index = r2;
            break;
        case LOC_REGISTER * 3 + LOC_REGISTER:
            if (a->offset + b->offset != 0) {
                r1 = ALLOC_REG();
                emitpcode(PC_IADD, r1, a->reg, b->reg);
                out->kind = LOC_REGISTER;
                out->reg = r1;
                out->offset = a->offset + b->offset;
            } else {
                out->kind = LOC_INDEXED;
                out->reg = a->reg;
                out->index = b->reg;
            }
            break;
        case LOC_INDEXED * 3 + LOC_REGISTER:
            t = a;
            a = b;
            b = t;
        case LOC_REGISTER * 3 + LOC_INDEXED:
            if (a->offset == 0) {
                r2 = ALLOC_REG();
                emitpcode(PC_IADD, r2, b->reg, b->index);
                out->kind = LOC_INDEXED;
                out->reg = a->reg;
                out->index = r2;
            } else {
                r1 = ALLOC_REG();
                emitpcode(PC_IADD, r1, b->reg, b->index);
                r2 = ALLOC_REG();
                emitpcode(PC_IADD, r2, a->reg, r1);
                out->kind = LOC_REGISTER;
                out->reg = r2;
                out->offset = a->offset;
            }
            break;
        case LOC_INDEXED * 3 + LOC_INDEXED:
            r1 = ALLOC_REG();
            emitpcode(PC_IADD, r1, a->reg, a->index);
            r2 = ALLOC_REG();
            emitpcode(PC_IADD, r2, b->reg, b->index);
            out->kind = LOC_INDEXED;
            out->reg = r1;
            out->index = r2;
            break;
    }
    // the object the sum points into, when only one side has one
    if (a->obj && !b->obj) {
        out->obj = a->obj;
    } else if (a->obj) {
        out->obj = NULL;
    } else {
        out->obj = b->obj;
    }
}

// 0x538230: the location of the value an address expression points at
void gen_address(ENode* expr, CGLocation* loc) {
    CGLocation l;
    CGLocation r;
    ENode* left;
    ENode* right;
    ENode* t;

    if (expr->type == EADD) {
        left = expr->data.diadic.left;
        right = expr->data.diadic.right;
        if (left->type == EINTCONST && right->type == EINTCONST) {
            if (CInt64_GetULong(&left->data.intval) < CInt64_GetULong(&right->data.intval)) {
                t = left;
                left = right;
                right = t;
            }
            gen_address(left, loc);
            loc_add_offset(loc, CInt64_GetULong(&right->data.intval));
        } else if (left->type == EINTCONST) {
            gen_address(right, loc);
            loc_add_offset(loc, CInt64_GetULong(&left->data.intval));
        } else if (right->type == EINTCONST) {
            gen_address(left, loc);
            loc_add_offset(loc, CInt64_GetULong(&right->data.intval));
        } else {
            gen_address(left, &l);
            gen_address(right, &r);
            loc_add(loc, &l, &r);
        }
    } else if (expr->type == EOBJREF) {
        loc->kind = LOC_OBJECT;
        loc->obj = expr->data.addr.objref;
        loc->offset = (expr->flags & 0x200) ? expr->data.addr.offset : 0;
    } else {
        GEN_EXPR(expr);
        loc->kind = LOC_REGISTER;
        loc->obj = NULL;
        loc->reg = expr->reg;
        loc->offset = 0;
    }
}

// 0x538380: whether an access is volatile or const
UInt32 gen_access_flags(ENode* expr) {
    UInt32 flags = 0;
    if (CParser_IsVolatile(expr->rtype, ENode_GetQuals(expr))) {
        flags |= ACCESS_VOLATILE;
    }
    if (CParser_IsConst(expr->rtype, ENode_GetQuals(expr))) {
        flags |= ACCESS_CONST;
    }
    return flags;
}

// 0x5383B0: a load or store takes the access flags and, when it may alias, the object's alias
void set_memory_info(PCode* pcode, Object* obj, Type* type, UInt32 flags) {
    pcode->flags |= (SInt32)flags;
    if ((pcode->flags & 0x20) && obj) {
        pcode->alias = make_alias(obj, 0, obj->type->size);
        pcode->flags &= ~0x20;
    }
}

// 0x5383F0: an indexed location becomes a register one
void loc_flatten(CGLocation* loc) {
    SInt32 reg;
    if (loc->kind == LOC_INDEXED) {
        reg = ALLOC_REG();
        emitpcode(PC_IADD, reg, loc->reg, loc->index);
        loc->kind = LOC_REGISTER;
        loc->reg = reg;
        loc->offset = 0;
    }
}

// 0x538430: a load of a value of 2 to 4 bytes aligned to fewer bytes, from bytes (align 1) or
// halfwords (align 2) shifted and or-ed together little-endian into *reg; FALSE for an indexed
// location (the caller loads it otherwise)
Boolean gen_load_unaligned(SInt16 align, CGLocation* loc, Type* type, SInt32* reg) {
    SInt32 part = ALLOC_REG();
    SInt32 shifted = ALLOC_REG();
    SInt32 value = *reg;

    switch (loc->kind * 4 + type->size - 2) {
        case LOC_OBJECT * 4 + 0:
            if (align == 1) {
                emitpcode(PC_ILDB, value, loc->obj, loc->offset);
                emitpcode(PC_ILDB, part, loc->obj, loc->offset + 1);
                emitpcode(PC_ISHLI, shifted, part, 8);
                emitpcode(PC_IOR, value, value, shifted);
            }
            break;
        case LOC_OBJECT * 4 + 1:
            if (align == 1) {
                emitpcode(PC_ILDB, part, loc->obj, loc->offset + 1);
                emitpcode(PC_ILDB, value, loc->obj, loc->offset);
                emitpcode(PC_ISHLI, shifted, part, 8);
                emitpcode(PC_IOR, value, value, shifted);
                emitpcode(PC_ILDB, part, loc->obj, loc->offset + 2);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
            } else if (align == 2) {
                emitpcode(PC_ILDH, value, loc->obj, loc->offset);
                emitpcode(PC_ILDH, part, loc->obj, loc->offset + 2);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
            } else {
                CError_Internal("CodeGenUtils.c", 650);
            }
            break;
        case LOC_OBJECT * 4 + 2:
            if (align == 1) {
                emitpcode(PC_ILDB, value, loc->obj, loc->offset);
                emitpcode(PC_ILDB, part, loc->obj, loc->offset + 1);
                emitpcode(PC_ISHLI, shifted, part, 8);
                emitpcode(PC_IOR, value, value, shifted);
                emitpcode(PC_ILDB, part, loc->obj, loc->offset + 2);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
                emitpcode(PC_ILDB, part, loc->obj, loc->offset + 3);
                emitpcode(PC_ISHLI, shifted, part, 24);
                emitpcode(PC_IOR, value, value, shifted);
            } else if (align == 2) {
                emitpcode(PC_ILDH, part, loc->obj, loc->offset + 2);
                emitpcode(PC_ILDH, value, loc->obj, loc->offset);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
            } else {
                CError_Internal("CodeGenUtils.c", 675);
            }
            break;
        case LOC_REGISTER * 4 + 0:
            if (align == 1) {
                emitpcode(PC_ILDBD, part, loc->reg, loc->offset + 1);
                emitpcode(PC_ILDBD, value, loc->reg, loc->offset);
                emitpcode(PC_ISHLI, shifted, part, 8);
                emitpcode(PC_IOR, value, value, shifted);
            }
            break;
        case LOC_REGISTER * 4 + 1:
            if (align == 1) {
                emitpcode(PC_ILDBD, part, loc->reg, loc->offset + 1);
                emitpcode(PC_ILDBD, value, loc->reg, loc->offset);
                emitpcode(PC_ISHLI, shifted, part, 8);
                emitpcode(PC_IOR, value, value, shifted);
                emitpcode(PC_ILDBD, part, loc->reg, loc->offset + 2);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
            } else if (align == 2) {
                emitpcode(PC_ILDHD, value, loc->reg, loc->offset);
                emitpcode(PC_ILDHD, part, loc->reg, loc->offset + 2);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
            } else {
                CError_Internal("CodeGenUtils.c", 705);
            }
            break;
        case LOC_REGISTER * 4 + 2:
            if (align == 1) {
                emitpcode(PC_ILDBD, part, loc->reg, loc->offset + 1);
                emitpcode(PC_ILDBD, value, loc->reg, loc->offset);
                emitpcode(PC_ISHLI, shifted, part, 8);
                emitpcode(PC_IOR, value, value, shifted);
                emitpcode(PC_ILDBD, part, loc->reg, loc->offset + 2);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
                emitpcode(PC_ILDBD, part, loc->reg, loc->offset + 3);
                emitpcode(PC_ISHLI, shifted, part, 24);
                emitpcode(PC_IOR, value, value, shifted);
            } else if (align == 2) {
                emitpcode(PC_ILDHD, part, loc->reg, loc->offset + 2);
                emitpcode(PC_ILDHD, value, loc->reg, loc->offset);
                emitpcode(PC_ISHLI, shifted, part, 16);
                emitpcode(PC_IOR, value, value, shifted);
            } else {
                CError_Internal("CodeGenUtils.c", 730);
            }
            break;
        case LOC_INDEXED * 4 + 0:
        case LOC_INDEXED * 4 + 1:
        case LOC_INDEXED * 4 + 2:
            return 0;
        default:
            CError_Internal("CodeGenUtils.c", 744);
    }
    *reg = value;
    return 1;
}

// 0x538900: load a value of up to 4 bytes (a signed one sets flag 0x2000000)
SInt32 gen_load(CGLocation* loc, Type* type, UInt32 flags) {
    SInt32 reg = ALLOC_REG();
    Boolean done = 0;

    if (CMach_GetTypeAlign(type, 0) < type->size) {
        done = gen_load_unaligned(CMach_GetTypeAlign(type, 0), loc, type, &reg); // unaligned
    }
    if (!done) {
        switch (loc->kind * 4 + type->size - 1) {
            case LOC_OBJECT * 4 + 0:
                emitpcode(PC_ILDB, reg, loc->obj, loc->offset);
                break;
            case LOC_OBJECT * 4 + 1:
                emitpcode(PC_ILDH, reg, loc->obj, loc->offset);
                break;
            case LOC_OBJECT * 4 + 2:
            case LOC_OBJECT * 4 + 3:
                emitpcode(PC_ILDW, reg, loc->obj, loc->offset);
                break;
            case LOC_REGISTER * 4 + 0:
                emitpcode(PC_ILDBD, reg, loc->reg, loc->offset);
                break;
            case LOC_REGISTER * 4 + 1:
                emitpcode(PC_ILDHD, reg, loc->reg, loc->offset);
                break;
            case LOC_REGISTER * 4 + 2:
            case LOC_REGISTER * 4 + 3:
                emitpcode(PC_ILDWD, reg, loc->reg, loc->offset);
                break;
            case LOC_INDEXED * 4 + 0:
                emitpcode(PC_ILDBX, reg, loc->reg, loc->index);
                break;
            case LOC_INDEXED * 4 + 1:
                emitpcode(PC_ILDHX, reg, loc->reg, loc->index);
                break;
            case LOC_INDEXED * 4 + 2:
            case LOC_INDEXED * 4 + 3:
                emitpcode(PC_ILDWX, reg, loc->reg, loc->index);
                break;
            default:
                CError_Internal("CodeGenUtils.c", 806);
        }
    }
    if (!is_unsigned(type)) {
        pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x2000000);
    }
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
    return reg;
}

// 0x538AA0: a load of 1, 2 or 4 bytes as a word access, flagged with its width (0x200000 a byte,
// 0x400000 a halfword; 0x2000000 signed) for the expansion pass to narrow
SInt32 gen_load_word_access(CGLocation* loc, Type* type, UInt32 flags) {
    SInt32 reg = ALLOC_REG();

    switch (loc->kind * 4 + type->size - 1) {
        case LOC_OBJECT * 4 + 0:
            emit_load_word(reg, loc, type, flags);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x200000);
            break;
        case LOC_OBJECT * 4 + 1:
            emit_load_word(reg, loc, type, flags);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x400000);
            break;
        case LOC_OBJECT * 4 + 2:
        case LOC_OBJECT * 4 + 3:
            emit_load_word(reg, loc, type, flags);
            break;
        case LOC_REGISTER * 4 + 0:
            emit_load_word(reg, loc, type, flags);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x200000);
            break;
        case LOC_REGISTER * 4 + 1:
            emit_load_word(reg, loc, type, flags);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x400000);
            break;
        case LOC_REGISTER * 4 + 2:
        case LOC_REGISTER * 4 + 3:
            emit_load_word(reg, loc, type, flags);
            break;
        case LOC_INDEXED * 4 + 0:
            emit_load_word_indexed(reg, loc, type, flags);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x200000);
            break;
        case LOC_INDEXED * 4 + 1:
            emit_load_word_indexed(reg, loc, type, flags);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x400000);
            break;
        case LOC_INDEXED * 4 + 2:
        case LOC_INDEXED * 4 + 3:
            emit_load_word_indexed(reg, loc, type, flags);
            break;
        default:
            CError_Internal("CodeGenUtils.c", 871);
    }
    if (!is_unsigned(type)) {
        pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x2000000);
    }
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
    return reg;
}

// 0x538C20: store a value of up to 4 bytes
void gen_store(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags) {
    switch (loc->kind * 4 + type->size - 1) {
        case LOC_OBJECT * 4 + 0:
            emitpcode(PC_ISTB, reg, loc->obj, loc->offset);
            break;
        case LOC_OBJECT * 4 + 1:
            emitpcode(PC_ISTH, reg, loc->obj, loc->offset);
            break;
        case LOC_OBJECT * 4 + 2:
        case LOC_OBJECT * 4 + 3:
            emitpcode(PC_ISTW, reg, loc->obj, loc->offset);
            break;
        case LOC_REGISTER * 4 + 0:
            emitpcode(PC_ISTBD, reg, loc->reg, loc->offset);
            break;
        case LOC_REGISTER * 4 + 1:
            emitpcode(PC_ISTHD, reg, loc->reg, loc->offset);
            break;
        case LOC_REGISTER * 4 + 2:
        case LOC_REGISTER * 4 + 3:
            emitpcode(PC_ISTWD, reg, loc->reg, loc->offset);
            break;
        case LOC_INDEXED * 4 + 0:
            emitpcode(PC_ISTBX, reg, loc->reg, loc->index);
            break;
        case LOC_INDEXED * 4 + 1:
            emitpcode(PC_ISTHX, reg, loc->reg, loc->index);
            break;
        case LOC_INDEXED * 4 + 2:
        case LOC_INDEXED * 4 + 3:
            emitpcode(PC_ISTWX, reg, loc->reg, loc->index);
            break;
        default:
            CError_Internal("CodeGenUtils.c", 927);
    }
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
}

// 0x537E00: a binary operation on 64-bit values (opi, opi_left with a constant operand, as
// gen_binary_op)
void gen_binary_op64(ENode* expr, short op, short opi, short opi_left) {
    ENode* left = expr->data.diadic.left;
    ENode* right = expr->data.diadic.right;
    SInt32 lo = ALLOC_REG();
    SInt32 hi = ALLOC_REG();

    if (right->type == EINTCONST && opi != PC_NOP) {
        GEN_EXPR(left);
        if (copts.littleendian) {
            emitpcode(opi, hi, lo, left->regHi, left->reg, &right->data.intval);
        } else {
            emitpcode(opi, lo, hi, left->reg, left->regHi, &right->data.intval);
        }
    } else if (left->type == EINTCONST && opi_left != PC_NOP) {
        GEN_EXPR(right);
        if (copts.littleendian) {
            emitpcode(opi_left, hi, lo, right->regHi, right->reg, &left->data.intval);
        } else {
            emitpcode(opi_left, lo, hi, right->reg, right->regHi, &left->data.intval);
        }
    } else {
        GEN_EXPR(left);
        GEN_EXPR(right);
        if (copts.littleendian) {
            emitpcode(op, hi, lo, left->regHi, left->reg, right->regHi, right->reg);
        } else {
            emitpcode(op, lo, hi, left->reg, left->regHi, right->reg, right->regHi);
        }
    }
    expr->reg = lo;
    expr->regHi = hi;
}

// 0x538D30: a store of 1, 2 or 4 bytes as a word access, flagged with its width
void gen_store_word_access(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags) {
    switch (loc->kind * 4 + type->size - 1) {
        case LOC_OBJECT * 4 + 0:
            emitpcode(PC_ISTW, reg, loc->obj, loc->offset);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x200000);
            break;
        case LOC_OBJECT * 4 + 1:
            emitpcode(PC_ISTW, reg, loc->obj, loc->offset);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x400000);
            break;
        case LOC_OBJECT * 4 + 2:
        case LOC_OBJECT * 4 + 3:
            emitpcode(PC_ISTW, reg, loc->obj, loc->offset);
            break;
        case LOC_REGISTER * 4 + 0:
            emitpcode(PC_ISTWD, reg, loc->reg, loc->offset);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x200000);
            break;
        case LOC_REGISTER * 4 + 1:
            emitpcode(PC_ISTWD, reg, loc->reg, loc->offset);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x400000);
            break;
        case LOC_REGISTER * 4 + 2:
        case LOC_REGISTER * 4 + 3:
            emitpcode(PC_ISTWD, reg, loc->reg, loc->offset);
            break;
        case LOC_INDEXED * 4 + 0:
            emitpcode(PC_ISTWX, reg, loc->reg, loc->index);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x200000);
            break;
        case LOC_INDEXED * 4 + 1:
            emitpcode(PC_ISTWX, reg, loc->reg, loc->index);
            pclastblock->lastPCode->flags |= PCODE_FLAGS2(0x400000);
            break;
        case LOC_INDEXED * 4 + 2:
        case LOC_INDEXED * 4 + 3:
            emitpcode(PC_ISTWX, reg, loc->reg, loc->index);
            break;
        default:
            CError_Internal("CodeGenUtils.c", 982);
    }
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
}

// 0x538EA0: load a 64-bit value into a new register pair (one LDRD when the processor has it)
void gen_load64(SInt32* lo, SInt32* hi, CGLocation* loc, Type* type, UInt32 flags) {
    SInt32 first = ALLOC_REG();
    SInt32 second = ALLOC_REG();

    loc_flatten(loc);
    switch (loc->kind) {
        case LOC_OBJECT:
            if (b137_data_0063D5A2) {
                emitpcode(PC_LLDD, first, second, loc->obj, loc->offset);
                pclastblock->lastPCode->args[0].data.reg.effect |= 0x20;
                set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
            } else {
                emitpcode(PC_ILDW, first, loc->obj, loc->offset);
                emitpcode(PC_ILDW, second, loc->obj, loc->offset + 4);
                set_memory_info(pclastblock->lastPCode->prevPCode, loc->obj, type, flags);
                set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
            }
            break;
        case LOC_REGISTER:
            if (b137_data_0063D5A2) {
                emitpcode(PC_LLDDD, first, second, loc->reg, loc->offset);
                pclastblock->lastPCode->args[0].data.reg.effect |= 0x20;
                set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
            } else {
                emitpcode(PC_ILDWD, first, loc->reg, loc->offset);
                emitpcode(PC_ILDWD, second, loc->reg, loc->offset + 4);
                set_memory_info(pclastblock->lastPCode->prevPCode, loc->obj, type, flags);
                set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
            }
            break;
        default:
            CError_Internal("CodeGenUtils.c", 1035);
    }
    *lo = first;
    *hi = second;
}

// 0x539060: store a 64-bit value (its first register at the lower address)
void gen_store64(SInt32 first, SInt32 second, CGLocation* loc, Type* type, UInt32 flags) {
    loc_flatten(loc);
    switch (loc->kind) {
        case LOC_OBJECT:
            emitpcode(PC_ISTW, first, loc->obj, loc->offset);
            emitpcode(PC_ISTW, second, loc->obj, loc->offset + 4);
            break;
        case LOC_REGISTER:
            emitpcode(PC_ISTWD, first, loc->reg, loc->offset);
            emitpcode(PC_ISTWD, second, loc->reg, loc->offset + 4);
            break;
        default:
            CError_Internal("CodeGenUtils.c", 1072);
    }
    set_memory_info(pclastblock->lastPCode->prevPCode, loc->obj, type, flags);
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
}

// 0x539130: a store of 2 to 4 bytes to an object at a lower alignment, as bytes or halfwords of
// the value shifted down (3 bytes are stored as 4); the register is shifted in place
void gen_store_unaligned(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags, SInt16 align) {
    SInt32 size = type->size;

    if (size == 2 && align == 1) {
        emitpcode(PC_ISTB, reg, loc->obj, loc->offset);
        emitpcode(PC_ISHRI, reg, reg, 8);
        emitpcode(PC_ISTB, reg, loc->obj, loc->offset + 1);
    } else if (size == 3 || size == 4) {
        if (align == 1) {
            emitpcode(PC_ISTB, reg, loc->obj, loc->offset);
            emitpcode(PC_ISHRI, reg, reg, 8);
            emitpcode(PC_ISTB, reg, loc->obj, loc->offset + 1);
            emitpcode(PC_ISHRI, reg, reg, 8);
            emitpcode(PC_ISTB, reg, loc->obj, loc->offset + 2);
            emitpcode(PC_ISHRI, reg, reg, 8);
            emitpcode(PC_ISTB, reg, loc->obj, loc->offset + 3);
        } else if (align == 2) {
            emitpcode(PC_ISTH, reg, loc->obj, loc->offset);
            emitpcode(PC_ISHRI, reg, reg, 16);
            emitpcode(PC_ISTH, reg, loc->obj, loc->offset + 2);
        }
    } else {
        CError_Internal("CodeGenUtils.c", 1113);
    }
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
}

// 0x5392A0: a word load from an object or a register plus an offset (it takes a register number
// it does not use)
static void emit_load_word(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags) {
    SInt32 base;
    short op;

    used_virtual_registers[0]++;
    switch (loc->kind) {
        case LOC_OBJECT:
            base = (SInt32)loc->obj;
            op = PC_ILDW;
            break;
        case LOC_REGISTER:
            base = loc->reg;
            op = PC_ILDWD;
            break;
        default:
            CError_Internal("CodeGenUtils.c", 1151);
    }
    emitpcode(op, reg, base, loc->offset);
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
}

// 0x539320: a word load from a register plus an index register
static void emit_load_word_indexed(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags) {
    used_virtual_registers[0]++;
    emitpcode(PC_ILDWX, reg, loc->reg, loc->index);
    set_memory_info(pclastblock->lastPCode, loc->obj, type, flags);
}
