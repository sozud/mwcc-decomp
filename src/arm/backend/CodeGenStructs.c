// mwccarm b137's CodeGenStructs.c (0x539360..0x53B5E0): block moves and clears. A move or clear of
// 1, 2 or 4 aligned bytes is one load and store; longer ones go by the alignment: bytes (two at a
// time in ARM mode), halfwords, or words (ldm/stm of up to four registers, two in Thumb), unrolled
// when short and as a counted loop when long (shorter limits when optimizing for size). Each
// returns a copy of the destination's address register.
#include "compiler/CError.h"
#include "compiler/CMachine.h"
#include "compiler/CParser.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include "arm/CodeGenExprs.h"
#include "arm/Opcodes.h"
#include "arm/PCode.h"

extern void gen_store_unaligned(
    SInt32 reg, CGLocation* loc, Type* type, UInt32 flags, SInt16 align
); // unaligned

// 0x539360: a load or store of an object's memory
static void emit_object_access(short op, SInt32 reg, Object* obj, SInt32 offset, UInt32 flags) {
    emitpcode(op, reg, obj, offset);
    set_memory_info(pclastblock->lastPCode, obj, NULL, flags);
}

// 0x5393A0: a load or store at a register plus an offset (obj: what the register points into)
static void emit_register_access(
    short op, SInt32 reg, SInt32 base, SInt32 offset, UInt32 flags, Object* obj
) {
    emitpcode(op, reg, base, offset);
    set_memory_info(pclastblock->lastPCode, obj, NULL, flags);
}

// 0x5393E0: a load or store of several registers (the mask) at a base register
void gen_ldm_stm(short op, SInt32 base, UInt32 mask, UInt32 flags, Object* obj) {
    emitpcode(op, base, mask);
    set_memory_info(pclastblock->lastPCode, obj, NULL, flags);
}

// 0x539420: Thumb cannot address bytes and halfwords off sp: the address goes to a register
static void avoid_sp_base(CGLocation* loc) {
    SInt32 reg;

    if (copts.thumb && loc->kind == LOC_REGISTER && loc->reg == 13) {
        reg = ALLOC_REG();
        emitpcode(PC_IADDI, reg, 13, loc->offset);
        loc->reg = reg;
        loc->offset = 0;
    }
}

// 0x539470: a move of n bytes
static SInt32 copy_bytes(
    CGLocation* src, UInt32 srcflags, CGLocation* dst, UInt32 dstflags, UInt32 n
) {
    Boolean loop = copts.optimizesize ? n > 3 : n > 6;
    Boolean paired = 0;
    SInt32 result;
    SInt32 reg;
    SInt32 reg2;
    SInt32 s;
    SInt32 d;
    SInt32 count;
    UInt32 i;
    UInt32 limit;
    PCodeLabel* label;

    if (n >= 2 && !copts.optimizesize && !copts.thumb) {
        paired = 1;
    }
    if (!loop) {
        loc_flatten(src);
        loc_flatten(dst);
        reg = dst->kind == LOC_OBJECT ? loc_to_register(dst) : dst->reg;
        result = ALLOC_REG();
        emitpcode(PC_ICOPY, result, reg);
        if (paired) {
            limit = n & ~1;
            for (i = 0; i < limit; i += 2) {
                reg = ALLOC_REG();
                reg2 = ALLOC_REG();
                if (src->kind == LOC_OBJECT) {
                    emit_object_access(PC_ILDB, reg, src->obj, src->offset + i, srcflags);
                    emit_object_access(PC_ILDB, reg2, src->obj, src->offset + i + 1, srcflags);
                } else {
                    emit_register_access(
                        PC_ILDBD, reg, src->reg, src->offset + i, srcflags, src->obj
                    );
                    emit_register_access(
                        PC_ILDBD, reg2, src->reg, src->offset + i + 1, srcflags, src->obj
                    );
                }
                if (dst->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTB, reg, dst->obj, dst->offset + i, dstflags);
                    emit_object_access(PC_ISTB, reg2, dst->obj, dst->offset + i + 1, dstflags);
                } else {
                    emit_register_access(
                        PC_ISTBD, reg, dst->reg, dst->offset + i, dstflags, dst->obj
                    );
                    emit_register_access(
                        PC_ISTBD, reg2, dst->reg, dst->offset + i + 1, dstflags, dst->obj
                    );
                }
            }
            if (n & 1) {
                reg = ALLOC_REG();
                if (src->kind == LOC_OBJECT) {
                    emit_object_access(PC_ILDB, reg, src->obj, src->offset + i, srcflags);
                } else {
                    emit_register_access(
                        PC_ILDBD, reg, src->reg, src->offset + i, srcflags, src->obj
                    );
                }
                if (dst->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTB, reg, dst->obj, dst->offset + i, dstflags);
                } else {
                    emit_register_access(
                        PC_ISTBD, reg, dst->reg, dst->offset + i, dstflags, dst->obj
                    );
                }
            }
        } else {
            for (i = 0; i < n; i++) {
                reg = ALLOC_REG();
                if (src->kind == LOC_OBJECT) {
                    emit_object_access(PC_ILDB, reg, src->obj, src->offset + i, srcflags);
                } else {
                    emit_register_access(
                        PC_ILDBD, reg, src->reg, src->offset + i, srcflags, src->obj
                    );
                }
                if (dst->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTB, reg, dst->obj, dst->offset + i, dstflags);
                } else {
                    emit_register_access(
                        PC_ISTBD, reg, dst->reg, dst->offset + i, dstflags, dst->obj
                    );
                }
            }
        }
        return result;
    }

    label = makepclabel();
    s = loc_to_register(src);
    d = loc_to_register(dst);
    result = ALLOC_REG();
    emitpcode(PC_ICOPY, result, d);
    count = gen_load_constant(paired ? n >> 1 : n);
    pclabelhere(label);
    if (paired) {
        reg = ALLOC_REG();
        reg2 = ALLOC_REG();
        emit_register_access(PC_ILDBD, reg, s, 0, srcflags, src->obj);
        emitpcode(PC_IADDI, s, s, 1);
        emit_register_access(PC_ILDBD, reg2, s, 0, srcflags, src->obj);
        emitpcode(PC_IADDI, s, s, 1);
        emit_register_access(PC_ISTBD, reg, d, 0, dstflags, dst->obj);
        emitpcode(PC_IADDI, d, d, 1);
        emit_register_access(PC_ISTBD, reg2, d, 0, dstflags, dst->obj);
    } else {
        reg = ALLOC_REG();
        emit_register_access(PC_ILDBD, reg, s, 0, srcflags, src->obj);
        emitpcode(PC_IADDI, s, s, 1);
        emit_register_access(PC_ISTBD, reg, d, 0, dstflags, dst->obj);
    }
    emitpcode(PC_IADDI, d, d, 1);
    emitpcode(PC_ISUBI, count, count, 1);
    branch_cond_imm(count, 1, 0, label);
    if (paired && (n & 1)) {
        reg = ALLOC_REG();
        emit_register_access(PC_ILDBD, reg, s, 0, srcflags, src->obj);
        emit_register_access(PC_ISTBD, reg, d, 0, dstflags, dst->obj);
    }
    return result;
}

// 0x5399B0: a move of n bytes, halfword-aligned
static SInt32 copy_halves(
    CGLocation* src, UInt32 srcflags, CGLocation* dst, UInt32 dstflags, UInt32 n
) {
    UInt32 halves = n >> 1;
    Boolean loop = copts.optimizesize ? halves > 3 : halves > 6;
    Boolean paired = 0;
    SInt32 result;
    SInt32 reg;
    SInt32 reg2;
    SInt32 s;
    SInt32 d;
    SInt32 count;
    UInt32 i;
    UInt32 limit;
    PCodeLabel* label;

    if (halves >= 2 && !copts.optimizesize && !copts.thumb) {
        paired = 1;
    }
    if (!loop) {
        loc_flatten(src);
        loc_flatten(dst);
        reg = dst->kind == LOC_OBJECT ? loc_to_register(dst) : dst->reg;
        result = ALLOC_REG();
        emitpcode(PC_ICOPY, result, reg);
        if (paired) {
            limit = (halves >> 1) << 2;
            for (i = 0; i < limit; i += 4) {
                reg = ALLOC_REG();
                reg2 = ALLOC_REG();
                if (src->kind == LOC_OBJECT) {
                    emit_object_access(PC_ILDH, reg, src->obj, src->offset + i, srcflags);
                    emit_object_access(PC_ILDH, reg2, src->obj, src->offset + i + 2, srcflags);
                } else {
                    emit_register_access(
                        PC_ILDHD, reg, src->reg, src->offset + i, srcflags, src->obj
                    );
                    emit_register_access(
                        PC_ILDHD, reg2, src->reg, src->offset + i + 2, srcflags, src->obj
                    );
                }
                if (dst->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTH, reg, dst->obj, dst->offset + i, dstflags);
                    emit_object_access(PC_ISTH, reg2, dst->obj, dst->offset + i + 2, dstflags);
                } else {
                    emit_register_access(
                        PC_ISTHD, reg, dst->reg, dst->offset + i, dstflags, dst->obj
                    );
                    emit_register_access(
                        PC_ISTHD, reg2, dst->reg, dst->offset + i + 2, dstflags, dst->obj
                    );
                }
            }
            if (halves & 1) {
                reg = ALLOC_REG();
                if (src->kind == LOC_OBJECT) {
                    emit_object_access(PC_ILDH, reg, src->obj, src->offset + i, srcflags);
                } else {
                    emit_register_access(
                        PC_ILDHD, reg, src->reg, src->offset + i, srcflags, src->obj
                    );
                }
                if (dst->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTH, reg, dst->obj, dst->offset + i, dstflags);
                } else {
                    emit_register_access(
                        PC_ISTHD, reg, dst->reg, dst->offset + i, dstflags, dst->obj
                    );
                }
            }
        } else {
            limit = halves << 1;
            for (i = 0; i < limit; i += 2) {
                reg = ALLOC_REG();
                if (src->kind == LOC_OBJECT) {
                    emit_object_access(PC_ILDH, reg, src->obj, src->offset + i, srcflags);
                } else {
                    emit_register_access(
                        PC_ILDHD, reg, src->reg, src->offset + i, srcflags, src->obj
                    );
                }
                if (dst->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTH, reg, dst->obj, dst->offset + i, dstflags);
                } else {
                    emit_register_access(
                        PC_ISTHD, reg, dst->reg, dst->offset + i, dstflags, dst->obj
                    );
                }
            }
        }
        if (n & 1) {
            reg = ALLOC_REG();
            if (src->kind == LOC_OBJECT) {
                emit_object_access(PC_ILDB, reg, src->obj, src->offset + n - 1, srcflags);
            } else {
                emit_register_access(
                    PC_ILDBD, reg, src->reg, src->offset + n - 1, srcflags, src->obj
                );
            }
            if (dst->kind == LOC_OBJECT) {
                emit_object_access(PC_ISTB, reg, dst->obj, dst->offset + n - 1, dstflags);
            } else {
                emit_register_access(
                    PC_ISTBD, reg, dst->reg, dst->offset + n - 1, dstflags, dst->obj
                );
            }
        }
        return result;
    }

    label = makepclabel();
    s = loc_to_register(src);
    d = loc_to_register(dst);
    result = ALLOC_REG();
    emitpcode(PC_ICOPY, result, d);
    count = gen_load_constant(paired ? halves >> 1 : halves);
    pclabelhere(label);
    if (paired) {
        reg = ALLOC_REG();
        reg2 = ALLOC_REG();
        emit_register_access(PC_ILDHD, reg, s, 0, srcflags, src->obj);
        emitpcode(PC_IADDI, s, s, 2);
        emit_register_access(PC_ILDHD, reg2, s, 0, srcflags, src->obj);
        emitpcode(PC_IADDI, s, s, 2);
        emit_register_access(PC_ISTHD, reg, d, 0, dstflags, dst->obj);
        emitpcode(PC_IADDI, d, d, 2);
        emit_register_access(PC_ISTHD, reg2, d, 0, dstflags, dst->obj);
    } else {
        reg = ALLOC_REG();
        emit_register_access(PC_ILDHD, reg, s, 0, srcflags, src->obj);
        emitpcode(PC_IADDI, s, s, 2);
        emit_register_access(PC_ISTHD, reg, d, 0, dstflags, dst->obj);
    }
    emitpcode(PC_IADDI, d, d, 2);
    emitpcode(PC_ISUBI, count, count, 1);
    branch_cond_imm(count, 1, 0, label);
    if (paired && (halves & 1)) {
        reg = ALLOC_REG();
        emit_register_access(PC_ILDHD, reg, s, 0, srcflags, src->obj);
        emit_register_access(PC_ISTHD, reg, d, 0, dstflags, dst->obj);
    }
    if (n & 1) {
        reg = ALLOC_REG();
        emit_register_access(PC_ILDBD, reg, s, n & 2, srcflags, src->obj);
        emit_register_access(PC_ISTBD, reg, d, n & 2, dstflags, dst->obj);
    }
    return result;
}

// 0x53A000: a move of n bytes, word-aligned (at least two words): ldm/stm of four registers
// (two in Thumb), as a loop beyond 16 words (8 when optimizing for size; half that in Thumb)
static SInt32 copy_words(
    CGLocation* src, UInt32 srcflags, CGLocation* dst, UInt32 dstflags, UInt32 n
) {
    UInt32 words = n >> 2;
    int regsize;
    UInt32 maxwords;
    UInt32 regs;
    UInt32 mask;
    UInt32 rest;
    SInt32 offset;
    SInt32 result;
    SInt32 reg;
    SInt32 reg2;
    SInt32 s;
    SInt32 d;
    SInt32 count;
    PCodeLabel* label;

    if (copts.thumb) {
        regsize = 2;
    } else {
        regsize = 1;
    }
    maxwords = (copts.optimizesize ? 8 : 16) / regsize;
    if (words <= 1) {
        CError_Internal("CodeGenStructs.c", 358);
    }
    if (words == 2) {
        reg = ALLOC_REG();
        reg2 = ALLOC_REG();
        loc_flatten(src);
        loc_flatten(dst);
        s = dst->kind == LOC_OBJECT ? loc_to_register(dst) : dst->reg;
        result = ALLOC_REG();
        emitpcode(PC_ICOPY, result, s);
        if (src->kind == LOC_OBJECT) {
            emit_object_access(PC_ILDW, reg, src->obj, src->offset, srcflags);
            emit_object_access(PC_ILDW, reg2, src->obj, src->offset + 4, srcflags);
        } else {
            emit_register_access(PC_ILDWD, reg, src->reg, src->offset, srcflags, src->obj);
            emit_register_access(PC_ILDWD, reg2, src->reg, src->offset + 4, srcflags, src->obj);
        }
        if (dst->kind == LOC_OBJECT) {
            emit_object_access(PC_ISTW, reg, dst->obj, dst->offset, dstflags);
            emit_object_access(PC_ISTW, reg2, dst->obj, dst->offset + 4, dstflags);
        } else {
            emit_register_access(PC_ISTWD, reg, dst->reg, dst->offset, dstflags, dst->obj);
            emit_register_access(PC_ISTWD, reg2, dst->reg, dst->offset + 4, dstflags, dst->obj);
        }
        if (n & 2) {
            reg = ALLOC_REG();
            if (src->kind == LOC_OBJECT) {
                emit_object_access(PC_ILDH, reg, src->obj, src->offset + 8, srcflags);
            } else {
                emit_register_access(PC_ILDHD, reg, src->reg, src->offset + 8, srcflags, src->obj);
            }
            if (dst->kind == LOC_OBJECT) {
                emit_object_access(PC_ISTH, reg, dst->obj, dst->offset + 8, dstflags);
            } else {
                emit_register_access(PC_ISTHD, reg, dst->reg, dst->offset + 8, dstflags, dst->obj);
            }
        }
        if (n & 1) {
            reg = ALLOC_REG();
            if (src->kind == LOC_OBJECT) {
                emit_object_access(PC_ILDB, reg, src->obj, src->offset + n - 1, srcflags);
            } else {
                emit_register_access(
                    PC_ILDBD, reg, src->reg, src->offset + n - 1, srcflags, src->obj
                );
            }
            if (dst->kind == LOC_OBJECT) {
                emit_object_access(PC_ISTB, reg, dst->obj, dst->offset + n - 1, dstflags);
            } else {
                emit_register_access(
                    PC_ISTBD, reg, dst->reg, dst->offset + n - 1, dstflags, dst->obj
                );
            }
        }
        return result;
    }

    if (words <= maxwords) {
        // unrolled: ldmia!/stmia! of the registers, then the rest
        s = loc_to_register(src);
        d = loc_to_register(dst);
        regs = 4 / regsize;
        mask = (1 << regs) - 1;
        result = ALLOC_REG();
        emitpcode(PC_ICOPY, result, d);
        while (words > regs) {
            gen_ldm_stm(PC_ILDMU, s, mask, srcflags, src->obj);
            gen_ldm_stm(PC_ISTMU, d, mask, dstflags, dst->obj);
            words -= regs;
        }
        switch (words) {
            case 1:
                reg = ALLOC_REG();
                emit_register_access(PC_ILDWD, reg, s, 0, srcflags, src->obj);
                emit_register_access(PC_ISTWD, reg, d, 0, dstflags, dst->obj);
                break;
            case 2:
                gen_ldm_stm(PC_ILDM, s, 3, srcflags, src->obj);
                gen_ldm_stm(PC_ISTM, d, 3, dstflags, dst->obj);
                break;
            case 3:
                gen_ldm_stm(PC_ILDM, s, 7, srcflags, src->obj);
                gen_ldm_stm(PC_ISTM, d, 7, dstflags, dst->obj);
                break;
            case 4:
                gen_ldm_stm(PC_ILDM, s, 0xF, srcflags, src->obj);
                gen_ldm_stm(PC_ISTM, d, 0xF, dstflags, dst->obj);
                break;
        }
        offset = words * 4;
    } else {
        // a loop of ldmia!/stmia!
        label = makepclabel();
        s = loc_to_register(src);
        d = loc_to_register(dst);
        count = gen_load_constant(words >> (copts.thumb ? 1 : 2));
        regs = 4 / regsize;
        mask = (1 << regs) - 1;
        result = ALLOC_REG();
        emitpcode(PC_ICOPY, result, d);
        pclabelhere(label);
        gen_ldm_stm(PC_ILDMU, s, mask, srcflags, src->obj);
        gen_ldm_stm(PC_ISTMU, d, mask, dstflags, dst->obj);
        emitpcode(PC_ISUBI, count, count, 1);
        branch_cond_imm(count, 1, 0, label);
        rest = (regs - 1) & words;
        switch (rest) {
            case 1:
                reg = ALLOC_REG();
                emit_register_access(PC_ILDWD, reg, s, 0, srcflags, src->obj);
                emit_register_access(PC_ISTWD, reg, d, 0, dstflags, dst->obj);
                break;
            case 2:
                gen_ldm_stm(PC_ILDM, s, 3, srcflags, src->obj);
                gen_ldm_stm(PC_ISTM, d, 3, dstflags, dst->obj);
                break;
            case 3:
                gen_ldm_stm(PC_ILDM, s, 7, srcflags, src->obj);
                gen_ldm_stm(PC_ISTM, d, 7, dstflags, dst->obj);
                break;
        }
        offset = rest * 4;
    }
    if (n & 2) {
        reg = ALLOC_REG();
        emit_register_access(PC_ILDHD, reg, s, offset, srcflags, src->obj);
        emit_register_access(PC_ISTHD, reg, d, offset, dstflags, dst->obj);
        offset += 2;
    }
    if (n & 1) {
        reg = ALLOC_REG();
        emit_register_access(PC_ILDBD, reg, s, offset, srcflags, src->obj);
        emit_register_access(PC_ISTBD, reg, d, offset, dstflags, dst->obj);
    }
    return result;
}

// 0x53A770: move n bytes from src to dst, both aligned to align; returns a copy of dst's address
SInt32 gen_block_move(
    CGLocation* src, UInt32 srcflags, CGLocation* dst, UInt32 dstflags, UInt32 n, SInt32 align
) {
    SInt32 result;
    SInt32 reg;

    avoid_sp_base(src);
    avoid_sp_base(dst);
    if (n == 1) {
        result = loc_to_register(dst);
        reg = gen_load(src, (Type*)&stunsignedchar, srcflags);
        gen_store(reg, dst, (Type*)&stunsignedchar, dstflags);
        return result;
    }
    if (n == 2 && align == 2) {
        result = loc_to_register(dst);
        reg = gen_load(src, (Type*)&stunsignedshort, srcflags);
        gen_store(reg, dst, (Type*)&stunsignedshort, dstflags);
        return result;
    }
    if (n == 4 && align == 4) {
        result = loc_to_register(dst);
        reg = gen_load(src, (Type*)&stunsignedlong, srcflags);
        gen_store(reg, dst, (Type*)&stunsignedlong, dstflags);
        return result;
    }
    if (align == 4 && n > 7) {
        return copy_words(src, srcflags, dst, dstflags, n);
    }
    if (align == 2 && n > 3) {
        return copy_halves(src, srcflags, dst, dstflags, n);
    }
    return copy_bytes(src, srcflags, dst, dstflags, n);
}

// 0x53A8C0: a struct value stored at a location: a call's (at most 4 bytes) from its register,
// anything else moved from where it is
void gen_struct_store(CGLocation* dst, ENode* value, Type* type, UInt32 flags) {
    CGLocation src;
    int align = CMach_GetTypeAlign(type, 0);

    if (value->type == EFUNCCALL) {
        if (type->size > 4) {
            CError_Internal("CodeGenStructs.c", 611);
        }
        GEN_EXPR(value);
        if (dst->kind == LOC_OBJECT && align < type->size) {
            gen_store_unaligned(value->reg, dst, type, flags, align);
        } else {
            gen_store(value->reg, dst, type, flags);
        }
    } else {
        gen_address(value->data.monadic, &src);
        gen_block_move(&src, gen_access_flags(value), dst, flags, type->size, align);
    }
}

// 0x53A980: clear n bytes (four a turn in a loop in ARM mode)
static SInt32 clear_bytes(CGLocation* loc, UInt32 flags, UInt32 n) {
    Boolean loop = copts.optimizesize ? n > 4 : n >= 16;
    Boolean unroll = !copts.optimizesize && !copts.thumb;
    SInt32 result;
    SInt32 zero;
    SInt32 count;
    SInt32 p;
    SInt32 reg;
    UInt32 i;
    PCodeLabel* label;

    if (!loop) {
        loc_flatten(loc);
        reg = loc->kind == LOC_OBJECT ? loc_to_register(loc) : loc->reg;
        result = ALLOC_REG();
        emitpcode(PC_ICOPY, result, reg);
        zero = gen_load_constant(0);
        for (i = 0; i < n; i++) {
            if (loc->kind == LOC_OBJECT) {
                emit_object_access(PC_ISTB, zero, loc->obj, loc->offset + i, flags);
            } else {
                emit_register_access(PC_ISTBD, zero, loc->reg, loc->offset + i, flags, loc->obj);
            }
        }
        return result;
    }

    label = makepclabel();
    p = loc_to_register(loc);
    result = ALLOC_REG();
    emitpcode(PC_ICOPY, result, p);
    count = gen_load_constant(unroll ? n >> 2 : n);
    zero = gen_load_constant(0);
    pclabelhere(label);
    if (unroll) {
        emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
        emitpcode(PC_IADDI, p, p, 1);
        emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
        emitpcode(PC_IADDI, p, p, 1);
        emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
        emitpcode(PC_IADDI, p, p, 1);
    }
    emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
    emitpcode(PC_IADDI, p, p, 1);
    emitpcode(PC_ISUBI, count, count, 1);
    branch_cond_imm(count, 1, 0, label);
    if (unroll) {
        switch (n & 3) {
            case 3:
                emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
                emitpcode(PC_IADDI, p, p, 1);
            case 2:
                emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
                emitpcode(PC_IADDI, p, p, 1);
            case 1:
                emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
        }
    }
    return result;
}

// 0x53AC00: clear n bytes, halfword-aligned
static SInt32 clear_halves(CGLocation* loc, UInt32 flags, UInt32 n) {
    UInt32 halves = n >> 1;
    Boolean loop = copts.optimizesize ? halves > 4 : halves >= 16;
    Boolean unroll = !copts.optimizesize && !copts.thumb;
    SInt32 result;
    SInt32 zero;
    SInt32 count;
    SInt32 p;
    SInt32 reg;
    UInt32 i;
    UInt32 limit;
    PCodeLabel* label;

    if (!loop) {
        loc_flatten(loc);
        reg = loc->kind == LOC_OBJECT ? loc_to_register(loc) : loc->reg;
        result = ALLOC_REG();
        emitpcode(PC_ICOPY, result, reg);
        zero = gen_load_constant(0);
        limit = halves << 1;
        for (i = 0; i < limit; i += 2) {
            if (loc->kind == LOC_OBJECT) {
                emit_object_access(PC_ISTH, zero, loc->obj, loc->offset + i, flags);
            } else {
                emit_register_access(PC_ISTHD, zero, loc->reg, loc->offset + i, flags, loc->obj);
            }
        }
        if (n & 1) {
            if (loc->kind == LOC_OBJECT) {
                emit_object_access(PC_ISTB, zero, loc->obj, loc->offset + n - 1, flags);
            } else {
                emit_register_access(
                    PC_ISTBD, zero, loc->reg, loc->offset + n - 1, flags, loc->obj
                );
            }
        }
        return result;
    }

    label = makepclabel();
    p = loc_to_register(loc);
    result = ALLOC_REG();
    emitpcode(PC_ICOPY, result, p);
    count = gen_load_constant(unroll ? halves >> 2 : halves);
    zero = gen_load_constant(0);
    pclabelhere(label);
    if (unroll) {
        emit_register_access(PC_ISTHD, zero, p, 0, flags, loc->obj);
        emitpcode(PC_IADDI, p, p, 2);
        emit_register_access(PC_ISTHD, zero, p, 0, flags, loc->obj);
        emitpcode(PC_IADDI, p, p, 2);
        emit_register_access(PC_ISTHD, zero, p, 0, flags, loc->obj);
        emitpcode(PC_IADDI, p, p, 2);
    }
    emit_register_access(PC_ISTHD, zero, p, 0, flags, loc->obj);
    emitpcode(PC_IADDI, p, p, 2);
    emitpcode(PC_ISUBI, count, count, 1);
    branch_cond_imm(count, 1, 0, label);
    if (unroll) {
        switch (halves & 3) {
            case 3:
                emit_register_access(PC_ISTHD, zero, p, 0, flags, loc->obj);
                emitpcode(PC_IADDI, p, p, 2);
            case 2:
                emit_register_access(PC_ISTHD, zero, p, 0, flags, loc->obj);
                emitpcode(PC_IADDI, p, p, 2);
            case 1:
                emit_register_access(PC_ISTHD, zero, p, 0, flags, loc->obj);
                emitpcode(PC_IADDI, p, p, 2);
        }
    }
    if (n & 1) {
        emit_register_access(PC_ISTBD, zero, p, 0, flags, loc->obj);
    }
    return result;
}

// 0x53AF00: clear n bytes, word-aligned: stm of 2 or 4 zeroed registers (r0..) when long enough
static SInt32 clear_words(CGLocation* loc, UInt32 flags, UInt32 n) {
    UInt32 words = n >> 2;
    Boolean loop;
    Boolean unroll;
    int regs;
    UInt32 mask;
    UInt32 iters;
    SInt32 offset;
    SInt32 result;
    SInt32 zero;
    SInt32 count;
    SInt32 p;
    UInt32 i;
    PCodeLabel* label;

    if (copts.optimizesize) {
        loop = words > 4;
    } else if (copts.thumb) {
        loop = words > 18;
    } else {
        loop = words > 28;
    }
    unroll = !copts.optimizesize;
    if (words <= 7 || copts.optimizesize) {
        regs = 1;
    } else if (words <= (copts.thumb ? 36 : 18)) {
        regs = 2;
    } else {
        regs = 4;
    }
    if (words <= 1 && (regs != 1 || loop)) {
        CError_Internal("CodeGenStructs.c", 862);
    }
    if (loop && !(words / regs / (unroll ? 2 : 1))) {
        CError_Internal("CodeGenStructs.c", 863);
    }
    mask = (1 << regs) - 1;
    if (loop || regs != 1) {
        p = loc_to_register(loc);
    } else {
        loc_flatten(loc);
        p = loc->kind == LOC_OBJECT ? loc_to_register(loc) : loc->reg;
    }
    result = ALLOC_REG();
    emitpcode(PC_ICOPY, result, p);
    zero = gen_load_constant(0);
    if (regs > 1) {
        for (i = 0; (int)i < regs; i++) {
            emitpcode(PC_ICOPY, i, zero);
        }
    }

    if (!loop) {
        if (regs == 1) {
            for (i = 0, offset = 0; i < words; i++, offset += 4) {
                if (loc->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTW, zero, loc->obj, loc->offset + offset, flags);
                } else {
                    emit_register_access(
                        PC_ISTWD, zero, loc->reg, loc->offset + offset, flags, loc->obj
                    );
                }
            }
            if (n & 2) {
                if (loc->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTH, zero, loc->obj, loc->offset + i * 4, flags);
                } else {
                    emit_register_access(
                        PC_ISTHD, zero, loc->reg, loc->offset + i * 4, flags, loc->obj
                    );
                }
            }
            if (n & 1) {
                // b137 leaves out the location's offset here
                if (loc->kind == LOC_OBJECT) {
                    emit_object_access(PC_ISTB, zero, loc->obj, n - 1, flags);
                } else {
                    emit_register_access(PC_ISTBD, zero, loc->reg, n - 1, flags, loc->obj);
                }
            }
            return result;
        }

        while (words > regs) {
            gen_ldm_stm(PC_ISTMU, p, mask, flags, loc->obj);
            words -= regs;
        }
        switch (words) {
            case 1:
                emit_register_access(PC_ISTWD, 0, p, 0, flags, loc->obj);
                break;
            case 2:
                gen_ldm_stm(PC_ISTM, p, 3, flags, loc->obj);
                break;
            case 3:
                gen_ldm_stm(PC_ISTM, p, 7, flags, loc->obj);
                break;
            case 4:
                gen_ldm_stm(PC_ISTM, p, 0xF, flags, loc->obj);
                break;
        }
        offset = words * 4;
        if (n & 2) {
            emit_register_access(PC_ISTHD, 0, p, offset, flags, loc->obj);
            offset += 2;
        }
        if (n & 1) {
            emit_register_access(PC_ISTBD, 0, p, offset, flags, loc->obj);
        }
        return result;
    }

    label = makepclabel();
    iters = words / regs;
    count = gen_load_constant(unroll ? iters >> 1 : iters);
    pclabelhere(label);
    if (regs == 1) {
        emit_register_access(PC_ISTWD, zero, p, 0, flags, loc->obj);
        emitpcode(PC_IADDI, p, p, 4);
        if (unroll) {
            emit_register_access(PC_ISTWD, zero, p, 0, flags, loc->obj);
            emitpcode(PC_IADDI, p, p, 4);
        }
    } else {
        gen_ldm_stm(PC_ISTMU, p, mask, flags, loc->obj);
        if (unroll) {
            gen_ldm_stm(PC_ISTMU, p, mask, flags, loc->obj);
        }
    }
    emitpcode(PC_ISUBI, count, count, 1);
    branch_cond_imm(count, 1, 0, label);
    offset = 0;
    if (unroll && (iters & 1)) {
        if (regs == 1) {
            emit_register_access(PC_ISTWD, zero, p, 0, flags, loc->obj);
            offset = 4;
        } else {
            gen_ldm_stm(PC_ISTMU, p, mask, flags, loc->obj);
        }
    }
    switch ((regs - 1) & words) {
        case 1:
            emit_register_access(PC_ISTWD, 0, p, offset, flags, loc->obj);
            offset = 4;
            break;
        case 2:
            gen_ldm_stm(PC_ISTM, p, 3, flags, loc->obj);
            offset = 8;
            break;
        case 3:
            gen_ldm_stm(PC_ISTM, p, 7, flags, loc->obj);
            offset = 12;
            break;
    }
    if (n & 2) {
        emit_register_access(PC_ISTHD, zero, p, offset, flags, loc->obj);
        offset += 2;
    }
    if (n & 1) {
        emit_register_access(PC_ISTBD, zero, p, offset, flags, loc->obj);
    }
    return result;
}

// 0x53B4E0: clear n bytes at a location aligned to align; returns a copy of its address
SInt32 gen_block_clear(CGLocation* loc, UInt32 flags, UInt32 n, SInt32 align) {
    SInt32 result;
    SInt32 reg;

    avoid_sp_base(loc);
    if (n == 1) {
        result = loc_to_register(loc);
        reg = gen_load_constant(0);
        gen_store(reg, loc, (Type*)&stunsignedchar, flags);
        return result;
    }
    if (n == 2 && align == 2) {
        result = loc_to_register(loc);
        reg = gen_load_constant(0);
        gen_store(reg, loc, (Type*)&stunsignedshort, flags);
        return result;
    }
    if (n == 4 && align == 4) {
        result = loc_to_register(loc);
        reg = gen_load_constant(0);
        gen_store(reg, loc, (Type*)&stunsignedlong, flags);
        return result;
    }
    if (align == 4) {
        return clear_words(loc, flags, n);
    }
    if (align == 2) {
        return clear_halves(loc, flags, n);
    }
    return clear_bytes(loc, flags, n);
}
