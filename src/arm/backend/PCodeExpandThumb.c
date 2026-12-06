// mwccarm b137's PCodeExpandThumb.c (0x50BF90..0x50E690): the generic PCode into Thumb instructions.
//
// The Thumb counterpart of PCodeExpandARM.c. CodeGen_Generator runs PCodeExpandThumb (0x50E620)
// twice: in place of the ARM expansion, and again after register coloring. It walks each block
// backwards with the live registers (Liveness.c) and replaces every generic instruction by Thumb
// ones (expand_pcode_thumb). Thumb differs from ARM in what it can encode:
//   - most data processing has two operands (and, orr, eor, mul, the shifts by a register): while
//     the registers are colored (coloring) those wait for the second run, else they become a copy
//     and the two-operand form (expand_two_address);
//   - immediates are 8 bits (mov, add, sub, cmp), 3 bits with three registers, 5 bits for shifts;
//     the others are an iLDC, which the walk expands next, or an ldconst (the constant pools);
//   - loads and stores reach 5 bits (scaled) from a low register, 8 bits (words) from sp;
//   - the high registers (r8-r15) only take mov, add and cmp;
//   - the 64-bit operations use the carry (adc, sbc) and the generic 32-bit ones they expand to.
#include "arm/Liveness.h"
#include "arm/PCode.h"
#include "arm/StackFrame.h"
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"

extern SInt32 used_virtual_registers[RegClassMax];
#define ALLOC_REG() (used_virtual_registers[0]++)

extern int coloring;

// copts +0x10, the processor features: 0x8000000 ARMv6, 0x40000000 ARMv5T
#define PROCESSOR_FLAGS (*(UInt32*)((char*)&copts + 0x10))
// copts +0x31: switch tables of 32-bit offsets (dsd4)
#define COPTS_LONG_SWITCH (*((UInt8*)&copts + 0x31))

#define PC_SIGNED PCODE_FLAGS2(0x02000000) // a signed load
#define PC_LOWCOPY PCODE_FLAGS2(0x01000000)

#define REG(n) (pc->args[n].data.reg.reg)
#define IMM(n) (pc->args[n].data.imm.value)
#define IS_HIGH(r) ((r) >= 8 && (r) <= 15)

#define SETS_CC(p) ((p)->flags |= 0x800, (p)->flags &= ~0x4000)
#define SET_COND(p, c) ((p)->cond = (c), (p)->flags |= 0x400, (p)->flags &= ~0x4010)

extern int is_rotated_imm8(UInt32 value);
extern int ispowerof2(SInt32 value);
extern Boolean mul_by_shifted_imm(PCode* pc);
extern const UInt8 swapped_cond[16];
extern void b137_func_005015A0(PCode* from, PCode* to); // PCodeInfo.c: the memory flags of a copy
extern PCode* b137_func_00501620(int dst, int src, Boolean anyreg); // PCodeInfo.c: a copy
extern void b137_func_005158C0(PCode* pcode); // ConstantPools.c: an address load
extern void b137_func_00591280(PCode* pcode); // NintendoByteAccess.c: a byte load or store
extern Boolean b137_func_0058FB80(PCode* pc, SInt32 value, SInt32 src, SInt32 dst);
extern Boolean b137_func_0058FF70(PCode* pc, SInt32 value, SInt32 src, SInt32 dst);
extern Boolean b137_func_00590140(PCode* pc, SInt32 value, SInt32 src, SInt32 dst);
extern Boolean b137_func_00590420(PCode* pc, SInt32 value, SInt32 src, SInt32 dst);

// 0x50BF90: ALLOCA rd, rn
static void expand_t_alloca(PCode* pc) {
    SInt32 rd;
    SInt32 reg;
    PCode* p;

    rd = REG(0);
    emitpcodebefore(pc, PC_T_NEG, reg = ALLOC_REG(), REG(1));
    emitpcodebefore(pc, PC_T_ASR, reg, reg, 3);
    emitpcodebefore(pc, PC_T_LSL, reg, reg, 3);
    p = emitpcodebefore(pc, PC_T_ADD_7, 13, reg);
    p->flags |= 0x100;
    if (out_param_size < 0x400) {
        emitpcodebefore(pc, PC_T_ADD_5, rd, 0, out_param_size);
    } else {
        emitpcodebefore(pc, PC_T_LDCONST, rd, out_param_size);
        emitpcodebefore(pc, PC_T_ADD_7, rd, 13);
    }
}

// 0x50C050: ALLOCAI rd, size
static void expand_t_allocai(PCode* pc) {
    SInt32 size;
    SInt32 reg;
    SInt32 rd;
    PCode* p;

    size = (IMM(1) + 7) & ~7;
    rd = REG(0);
    if (size < 0x200) {
        p = emitpcodebefore(pc, PC_T_SUB_4, size);
    } else {
        emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), -size);
        p = emitpcodebefore(pc, PC_T_ADD_7, 13, reg);
    }
    p->flags |= 0x100;
    if (out_param_size < 0x400) {
        emitpcodebefore(pc, PC_T_ADD_5, rd, 0, out_param_size);
    } else {
        emitpcodebefore(pc, PC_T_LDCONST, rd, out_param_size);
        emitpcodebefore(pc, PC_T_ADD_7, rd, 13);
    }
}

// 0x50C110: VLAALLOC rd, rn (see PCodeExpandARM.c)
static void expand_t_vlaalloc(PCode* pc) {
    SInt32 rd;
    SInt32 reg;
    PCode* p;

    rd = REG(0);
    emitpcodebefore(pc, PC_T_NEG, reg = ALLOC_REG(), REG(1));
    emitpcodebefore(pc, PC_T_ASR, reg, reg, 3);
    emitpcodebefore(pc, PC_T_LSL, reg, reg, 3);
    emitpcodebefore(pc, PC_T_SUB_2, reg, 8);
    p = emitpcodebefore(pc, PC_T_ADD_7, 13, reg);
    p->flags |= 0x100;
    if (out_param_size < 0x400) {
        emitpcodebefore(pc, PC_T_ADD_5, rd, 0, out_param_size);
    } else {
        emitpcodebefore(pc, PC_T_LDCONST, rd, out_param_size);
        emitpcodebefore(pc, PC_T_ADD_7, rd, 13);
    }
    emitpcodebefore(pc, PC_T_STR, reg, rd, 0, 4);
    emitpcodebefore(pc, PC_T_ADD_2, rd, 8);
}

// 0x50C200: VLAFREE rd
static void expand_t_vlafree(PCode* pc) {
    SInt32 addr;
    SInt32 size;
    PCode* p;

    addr = ALLOC_REG();
    size = ALLOC_REG();
    ALLOC_REG();
    emitpcodebefore(pc, PC_T_SUB, addr, REG(0), 4);
    emitpcodebefore(pc, PC_T_LDR_5, size, addr);
    emitpcodebefore(pc, PC_T_NEG, size, size);
    p = emitpcodebefore(pc, PC_T_ADD_7, 13, size);
    p->flags |= 0x100;
}

// 0x50C280: iLDA rd, obj+offset
static void expand_t_lda(PCode* pc) {
    PCode* p;

    p = emitpcodebefore(
        pc, PC_T_LDA, REG(0), pc->args[1].data.mem.obj, pc->args[1].data.mem.offset
    );
    b137_func_005158C0(p);
    p->alias = pc->alias;
}

// 0x50C2C0: iLDW or iSTW of a local (reg: a low register)
static void expand_t_mem(PCode* pc, SInt32 reg) {
    Object* obj;
    SInt32 offset;

    obj = pc->args[1].data.mem.obj;
    offset = pc->args[1].data.mem.offset;
    if (obj->datatype != DLOCAL) {
        CError_Internal("PCodeExpandThumb.c", 219);
    }
    if (uses_frame_pointer) {
        emitpcodebefore(
            pc, (pc->op == PC_ILDW) ? PC_T_LDR_4 : PC_T_STR, reg, frame_pointer, obj, offset
        );
    } else {
        emitpcodebefore(pc, (pc->op == PC_ILDW) ? PC_T_LDR_9 : PC_T_STR_4, reg, obj, offset);
    }
    b137_func_005015A0(pc, pc->prevPCode);
}

// 0x50C360: iLDC rd, value: mov, mov and mvn or neg, mov and lsl, else ldconst (always with
// optimization); the new instructions keep the flag 0x100 of the iLDC
static void expand_t_ldc(PCode* pc) {
    SInt32 value;
    UInt32 v;
    UInt32 rot;
    SInt32 reg;
    PCode* p;

    value = IMM(1);
    if ((SInt8)copts.optimization_level <= 0) {
        if (value >= 0 && value <= 0xFF) {
            p = emitpcodebefore(pc, PC_T_MOV_2, REG(0), value);
            if (pc->flags & 0x100) {
                p->flags |= 0x100;
            }
            return;
        }
        if (~value >= 0 && ~value <= 0xFF) {
            p = emitpcodebefore(pc, PC_T_MOV_2, reg = ALLOC_REG(), ~value);
            if (pc->flags & 0x100) {
                p->flags |= 0x100;
            }
            p = emitpcodebefore(pc, PC_T_MVN, REG(0), reg);
            if (pc->flags & 0x100) {
                p->flags |= 0x100;
            }
            return;
        }
        if (-value >= 0 && -value <= 0xFF) {
            p = emitpcodebefore(pc, PC_T_MOV_2, reg = ALLOC_REG(), -value);
            if (pc->flags & 0x100) {
                p->flags |= 0x100;
            }
            p = emitpcodebefore(pc, PC_T_NEG, REG(0), reg);
            if (pc->flags & 0x100) {
                p->flags |= 0x100;
            }
            return;
        }
        v = value;
        if (is_rotated_imm8(v) && (!(value & 0xFF000000) || !(value & 0xFF))) {
            for (rot = 0; rot < 32; rot += 2) {
                if (!(v & 0xFFFFFF00)) {
                    p = emitpcodebefore(pc, PC_T_MOV_2, reg = ALLOC_REG(), v);
                    if (pc->flags & 0x100) {
                        p->flags |= 0x100;
                    }
                    p = emitpcodebefore(pc, PC_T_LSL, REG(0), reg, 32 - rot);
                    if (pc->flags & 0x100) {
                        p->flags |= 0x100;
                    }
                    return;
                }
                v = (v << 2) | (v >> 30);
            }
        }
    }
    p = emitpcodebefore(pc, PC_T_LDCONST, REG(0), IMM(1));
    if (pc->flags & 0x100) {
        p->flags |= 0x100;
    }
}

// 0x50C580: a load or store at a register plus a displacement (op: the immediate form, mask:
// what it reaches); from sp only words, as an 8-bit offset or through ldconst and add
static void expand_t_memd(PCode* pc, short op, SInt32 mask) {
    SInt32 base;
    SInt32 rd;
    SInt32 offset;
    SInt32 reg;

    base = REG(1);
    rd = REG(0);
    offset = IMM(2);
    if (base == 13) {
        if (pc->op != PC_ILDWD && pc->op != PC_ISTWD) {
            CError_Internal("PCodeExpandThumb.c", 314);
        }
        if (offset >= 0 && offset < 0x3FF) {
            emitpcodebefore(pc, (pc->op == PC_ILDWD) ? PC_T_LDR_9 : PC_T_STR_4, rd, 0, offset);
            b137_func_005015A0(pc, pc->prevPCode);
        } else {
            emitpcodebefore(pc, PC_T_LDCONST, reg = ALLOC_REG(), offset);
            emitpcodebefore(pc, PC_T_ADD_7, reg, 13);
            emitpcodebefore(pc, (pc->op == PC_ILDWD) ? PC_T_LDR_5 : PC_T_STR_2, rd, reg);
        }
        return;
    }
    if (offset < 0 || offset > mask) {
        emitpcodebefore(pc, PC_IADDI, reg = ALLOC_REG(), base, offset);
        offset = 0;
        base = reg;
    }
    if (op == PC_T_LDR_4 || op == PC_T_STR) {
        emitpcodebefore(pc, op, rd, base, 0, offset);
    } else {
        emitpcodebefore(pc, op, rd, base, offset);
    }
    b137_func_005015A0(pc, pc->prevPCode);
}

// 0x50C6F0: rd = rn op rm in the two-operand form: op rd, rm when rd is one of them (op is
// commutative), else a copy of rn into rd first; returns the last instruction
static PCode* expand_two_address(PCode* pc, short op) {
    SInt32 rd;
    SInt32 rm;
    SInt32 rn;

    rd = REG(0);
    rm = REG(2);
    rn = REG(1);
    if (rm == rd) {
        emitpcodebefore(pc, op, rd, rn);
    } else if (rn == rd) {
        emitpcodebefore(pc, op, rd, rm);
    } else {
        insertpcodebefore(pc, b137_func_00501620(rd, rn, (Boolean)(pc->flags & PC_LOWCOPY)));
        emitpcodebefore(pc, op, rd, rm);
    }
    return pc->prevPCode;
}

// 0x50C780: rd = rn + value (value >= 0; rd a low register)
static void expand_t_addi(PCode* pc, SInt32 value) {
    SInt32 rd;
    SInt32 rn;
    SInt32 reg;

    rd = REG(0);
    rn = REG(1);
    if (value < 0) {
        CError_Internal("PCodeExpandThumb.c", 406);
    }
    if (IS_HIGH(rd)) {
        CError_Internal("PCodeExpandThumb.c", 407);
    }
    if (rn == 13) {
        if (value <= 0xFF) {
            emitpcodebefore(pc, PC_T_ADD_5, rd, 0, value);
        } else {
            emitpcodebefore(pc, PC_ILDC, rd, value);
            emitpcodebefore(pc, PC_T_ADD_7, rd, 13);
        }
    } else if (value <= 7) {
        emitpcodebefore(pc, PC_T_ADD, rd, rn, value);
    } else if (value <= 0xFF) {
        if (rd != rn) {
            emitpcodebefore(pc, PC_T_MOV, rd, rn);
        }
        emitpcodebefore(pc, PC_T_ADD_2, rd, value);
    } else {
        emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), value);
        emitpcodebefore(pc, PC_IADD, rd, rn, reg);
    }
}

// 0x50C890: rd = rn - value (value >= 0, or 0x80000000): sp from sp by sub sp; to sp through a
// low register
static void expand_t_subi(PCode* pc, SInt32 value) {
    SInt32 rd;
    SInt32 rn;
    Boolean tosp;
    SInt32 reg;

    rd = REG(0);
    rn = REG(1);
    tosp = 0;
    if (value < 0 && value != 0x80000000) {
        CError_Internal("PCodeExpandThumb.c", 456);
    }
    if (rd == 13 && rn == 13 && value <= 0x1FC) {
        emitpcodebefore(pc, PC_T_SUB_4, value);
        return;
    }
    if (rd == 13) {
        rd = ALLOC_REG();
        tosp = 1;
    }
    if (rn == 13) {
        emitpcodebefore(pc, PC_T_MOV_3, rd, 13);
        rn = rd;
    }
    if (value <= 7 && value != 0x80000000) {
        emitpcodebefore(pc, PC_T_SUB, rd, rn, value);
    } else if (value <= 0xFF && value != 0x80000000) {
        if (rd != rn) {
            emitpcodebefore(pc, PC_T_MOV, rd, rn);
        }
        emitpcodebefore(pc, PC_T_SUB_2, rd, value);
    } else {
        emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), value);
        emitpcodebefore(pc, PC_ISUB, rd, rn, reg);
    }
    if (tosp) {
        emitpcodebefore(pc, PC_T_MOV_3, 13, rd);
    }
}

// 0x50CA10: iMUL (before ARMv6, mul's destination may not be its operand once colored)
static void expand_t_mul(PCode* pc) {
    PCode* p;

    p = expand_two_address(pc, PC_T_MUL);
    if (coloring &&
        !(PROCESSOR_FLAGS & 0x8000000) &&
        p->args[0].data.reg.reg == p->args[1].data.reg.reg) {
        CError_Internal("PCodeExpandThumb.c", 512);
    }
}

// 0x50CA60: iMULI: shifts for 2^n and -2^n, mul_by_shifted_imm (PCodeExpandARM.c), else iMUL
static void expand_t_imuli(PCode* pc) {
    SInt32 rd;
    SInt32 rn;
    SInt32 value;
    int n;
    SInt32 reg;

    value = IMM(2);
    rd = REG(0);
    rn = REG(1);
    if ((n = ispowerof2(value))) {
        emitpcodebefore(pc, PC_ISHLI, rd, rn, n);
    } else if ((n = ispowerof2(-value))) {
        emitpcodebefore(pc, PC_ISHLI, reg = ALLOC_REG(), rn, n);
        emitpcodebefore(pc, PC_INEG, rd, reg);
    } else if (!mul_by_shifted_imm(pc)) {
        emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), value);
        emitpcodebefore(pc, PC_IMUL, rd, rn, reg);
    }
}

// 0x50CB00: lBCOND: eq and ne test the xor of the pairs; the others subtract them (sub, sbc on a
// copy of the high word), with the operands swapped for hi, ls, gt and le
static void expand_t_lbcond(PCode* pc) {
    SInt32 rn_hi;
    UInt8 cond;
    SInt32 rm_hi;
    SInt32 rn_lo;
    PCodeLabel* label;
    SInt32 rm_lo;
    SInt32 tmp;
    SInt32 reg;
    SInt32 hi;
    SInt32 lo;
    SInt32 both;
    PCode* p;

    rn_hi = REG(0);
    cond = IMM(2);
    rm_hi = REG(3);
    rn_lo = REG(1);
    label = pc->args[5].data.label.label;
    rm_lo = REG(4);
    switch (cond) {
        case COND_HI:
        case COND_LS:
        case COND_GT:
        case COND_LE:
            tmp = rn_hi;
            rn_hi = rm_hi;
            rm_hi = tmp;
            tmp = rn_lo;
            rn_lo = rm_lo;
            rm_lo = tmp;
            cond = swapped_cond[cond];
        case COND_HS:
        case COND_LO:
        case COND_GE:
        case COND_LT:
            p = emitpcodebefore(pc, PC_T_SUB_3, ALLOC_REG(), rn_lo, rm_lo);
            p->flags |= 0x900;
            reg = ALLOC_REG();
            p = b137_func_00501620(reg, rn_hi, 1);
            insertpcodebefore(pc, p);
            p->flags |= 0x100;
            p = emitpcodebefore(pc, PC_T_SBC, reg, rm_hi);
            p->flags |= 0xD00;
            break;
        case COND_EQ:
        case COND_NE:
            hi = ALLOC_REG();
            lo = ALLOC_REG();
            both = ALLOC_REG();
            p = emitpcodebefore(pc, PC_IXOR, hi, rn_hi, rm_hi);
            p->flags |= 0x900;
            p->flags |= PC_LOWCOPY;
            p = emitpcodebefore(pc, PC_IXOR, lo, rn_lo, rm_lo);
            p->flags |= 0x900;
            p->flags |= PC_LOWCOPY;
            p = emitpcodebefore(pc, PC_IOR, both, hi, lo);
            p->flags |= 0x900;
            p->flags |= PC_LOWCOPY;
            break;
        default:
            return;
    }
    p = emitpcodebefore(pc, PC_T_B, label);
    p->flags |= 0x100;
    SET_COND(p, cond);
}

// 0x50CCA0: lBCONDI: the constant into a register pair, then lBCOND
static void expand_t_lbcondi(PCode* pc) {
    SInt32 rn_hi;
    SInt32 cond;
    SInt32 rn_lo;
    CInt64 value;
    PCodeLabel* label;
    SInt32 hi;
    SInt32 lo;
    PCode* p;

    rn_hi = REG(0);
    cond = IMM(2);
    rn_lo = REG(1);
    value = *(CInt64*)&pc->args[3].data;
    label = pc->args[4].data.label.label;
    p = emitpcodebefore(pc, PC_ILDC, hi = ALLOC_REG(), CInt64_GetHi(&value));
    p->flags |= 0x100;
    p = emitpcodebefore(pc, PC_ILDC, lo = ALLOC_REG(), CInt64_GetULong(&value));
    p->flags |= 0x100;
    emitpcodebefore(pc, PC_LBCOND, rn_hi, rn_lo, cond, hi, lo, label);
}

// 0x50CD50: lSHLI
static void expand_t_lshli(PCode* pc) {
    SInt32 rd_lo;
    SInt32 rd_hi;
    SInt32 rn_hi;
    SInt32 count;
    SInt32 rn_lo;
    SInt32 reg;

    rd_lo = REG(1);
    rd_hi = REG(0);
    rn_hi = REG(2);
    count = IMM(4);
    rn_lo = REG(3);
    if (count == 0) {
        emitpcodebefore(pc, PC_T_MOV, rd_hi, rn_hi);
        emitpcodebefore(pc, PC_T_MOV, rd_lo, rn_lo);
    } else if (count >= 1 && count <= 31) {
        emitpcodebefore(pc, PC_T_LSR, reg = ALLOC_REG(), rn_lo, 32 - count);
        emitpcodebefore(pc, PC_T_LSL, rd_hi, rn_hi, count);
        emitpcodebefore(pc, PC_T_ORR, rd_hi, reg);
        emitpcodebefore(pc, PC_T_LSL, rd_lo, rn_lo, count);
    } else if (count >= 32 && count <= 63) {
        if (count == 32) {
            emitpcodebefore(pc, PC_T_MOV, rd_hi, rn_lo);
        } else {
            emitpcodebefore(pc, PC_T_LSL, rd_hi, rn_lo, count - 32);
        }
        emitpcodebefore(pc, PC_T_MOV_2, rd_lo, 0);
    } else {
        emitpcodebefore(pc, PC_T_MOV_2, rd_hi, 0);
        emitpcodebefore(pc, PC_T_MOV_2, rd_lo, 0);
    }
}

// 0x50CEA0: lSHRI
static void expand_t_lshri(PCode* pc) {
    SInt32 rd_hi;
    SInt32 rn_lo;
    SInt32 rd_lo;
    SInt32 rn_hi;
    SInt32 count;
    SInt32 reg;

    rd_hi = REG(0);
    rn_lo = REG(3);
    rd_lo = REG(1);
    rn_hi = REG(2);
    count = IMM(4);
    if (count == 0) {
        emitpcodebefore(pc, PC_T_MOV, rd_hi, rn_hi);
        emitpcodebefore(pc, PC_T_MOV, rd_lo, rn_lo);
    } else if (count >= 1 && count <= 31) {
        emitpcodebefore(pc, PC_T_LSL, reg = ALLOC_REG(), rn_hi, 32 - count);
        emitpcodebefore(pc, PC_T_LSR, rd_lo, rn_lo, count);
        emitpcodebefore(pc, PC_T_ORR, rd_lo, reg);
        emitpcodebefore(pc, PC_T_LSR, rd_hi, rn_hi, count);
    } else if (count >= 32 && count <= 63) {
        emitpcodebefore(pc, PC_T_MOV_2, rd_hi, 0);
        if (count == 32) {
            emitpcodebefore(pc, PC_T_MOV, rd_lo, rn_hi);
        } else {
            emitpcodebefore(pc, PC_T_LSR, rd_lo, rn_hi, count - 32);
        }
    } else {
        emitpcodebefore(pc, PC_T_MOV_2, rd_hi, 0);
        emitpcodebefore(pc, PC_T_MOV_2, rd_lo, 0);
    }
}

// 0x50CFE0: lSHRAI
static void expand_t_lshrai(PCode* pc) {
    SInt32 rd_hi;
    SInt32 rn_lo;
    SInt32 rd_lo;
    SInt32 rn_hi;
    SInt32 count;
    SInt32 reg;

    rd_hi = REG(0);
    rn_lo = REG(3);
    rd_lo = REG(1);
    rn_hi = REG(2);
    count = IMM(4);
    if (count == 0) {
        emitpcodebefore(pc, PC_T_MOV, rd_hi, rn_hi);
        emitpcodebefore(pc, PC_T_MOV, rd_lo, rn_lo);
    } else if (count >= 1 && count <= 31) {
        emitpcodebefore(pc, PC_T_LSL, reg = ALLOC_REG(), rn_hi, 32 - count);
        emitpcodebefore(pc, PC_T_LSR, rd_lo, rn_lo, count);
        emitpcodebefore(pc, PC_T_ORR, rd_lo, reg);
        emitpcodebefore(pc, PC_T_ASR, rd_hi, rn_hi, count);
    } else if (count >= 32 && count <= 63) {
        emitpcodebefore(pc, PC_T_ASR, rd_hi, rn_hi, 31);
        if (count == 32) {
            emitpcodebefore(pc, PC_T_MOV, rd_lo, rn_hi);
        } else {
            emitpcodebefore(pc, PC_T_ASR, rd_lo, rn_hi, count - 32);
        }
    } else {
        emitpcodebefore(pc, PC_T_ASR, rd_hi, rn_hi, 31);
        emitpcodebefore(pc, PC_T_ASR, rd_lo, rn_hi, 31);
    }
}

// 0x50D130: a 64-bit operation with an immediate (as PCodeExpandARM.c's)
static void expand_t_long_imm(PCode* pc, short op) {
    SInt32 rd_hi;
    SInt32 rd_lo;
    SInt32 rn_hi;
    SInt32 rn_lo;
    CInt64 value;
    SInt32 hi;
    SInt32 lo;

    rd_hi = REG(0);
    rd_lo = REG(1);
    rn_hi = REG(2);
    value = *(CInt64*)&pc->args[4].data;
    rn_lo = REG(3);
    emitpcodebefore(pc, PC_ILDC, hi = ALLOC_REG(), CInt64_GetHi(&value));
    emitpcodebefore(pc, PC_ILDC, lo = ALLOC_REG(), CInt64_GetULong(&value));
    emitpcodebefore(pc, op, rd_hi, rd_lo, rn_hi, rn_lo, hi, lo);
}

// 0x50D1D0: a sign or zero extension (op iEXTB, iEXTBU, iEXTH, iEXTHU): sxtb, uxtb, sxth, uxth
// with ARMv6, else a shift left and back
static void expand_t_ext(PCode* pc, short op, SInt32 src, SInt32 dst) {
    SInt32 shift;
    short shiftop;
    SInt32 reg;

    if (PROCESSOR_FLAGS & 0x8000000) {
        switch (op) {
            case PC_IEXTB:
                emitpcodebefore(pc, PC_T_SXTB, dst, src);
                break;
            case PC_IEXTH:
                emitpcodebefore(pc, PC_T_SXTH, dst, src);
                break;
            case PC_IEXTBU:
                emitpcodebefore(pc, PC_T_UXTB, dst, src);
                break;
            case PC_IEXTHU:
                emitpcodebefore(pc, PC_T_UXTH, dst, src);
                break;
            default:
                CError_Internal("PCodeExpandThumb.c", 861);
        }
    } else {
        switch (op) {
            case PC_IEXTB:
                shift = 24;
                shiftop = PC_T_ASR;
                break;
            case PC_IEXTH:
                shift = 16;
                shiftop = PC_T_ASR;
                break;
            case PC_IEXTBU:
                shift = 24;
                shiftop = PC_T_LSR;
                break;
            case PC_IEXTHU:
                shift = 16;
                shiftop = PC_T_LSR;
                break;
            default:
                CError_Internal("PCodeExpandThumb.c", 873);
        }
        emitpcodebefore(pc, PC_T_LSL, reg = ALLOC_REG(), src, shift);
        emitpcodebefore(pc, shiftop, dst, reg, shift);
    }
}

// 0x50D310: CALL and CALLX become call, or blx with ARMv5T
static void expand_t_call(PCode* pc) {
    pc->op = (pc->op == PC_CALL)         ? PC_T_CALL
        : (PROCESSOR_FLAGS & 0x40000000) ? PC_T_BLX
                                         : PC_T_CALL_2;
    pc->flags |= opcodeinfo[pc->op].flags;
    pc->flags |= PCODE_FLAGS2(opcodeinfo[pc->op].flags2);
    pc->flags &= ~0x1000;
}

// 0x50D370: iDIVI by +-2^n (see PCodeExpandARM.c)
static void expand_t_idivi(PCode* pc) {
    SInt32 rd;
    SInt32 value;
    SInt32 rn;
    int n;
    SInt32 sign;
    SInt32 reg;

    rd = REG(0);
    value = IMM(2);
    rn = REG(1);
    if (!(n = ispowerof2(value)) && !(n = ispowerof2(-value))) {
        b137_func_0058FB80(pc, value, rn, rd);
        return;
    }
    sign = rn;
    if (n > 1) {
        emitpcodebefore(pc, PC_T_ASR, sign = ALLOC_REG(), rn, n - 1);
    }
    emitpcodebefore(pc, PC_T_LSR, reg = ALLOC_REG(), sign, 32 - n);
    emitpcodebefore(pc, PC_T_ADD_3, reg, rn, reg);
    if (value >= 0) {
        emitpcodebefore(pc, PC_T_ASR, rd, reg, n);
    } else {
        emitpcodebefore(pc, PC_T_ASR, sign = ALLOC_REG(), reg, n);
        emitpcodebefore(pc, PC_T_NEG, rd, sign);
    }
}

// 0x50D490: iDIVUI by 2^n
static void expand_t_idivui(PCode* pc) {
    SInt32 rd;
    SInt32 rn;
    SInt32 value;
    int n;

    value = IMM(2);
    rd = REG(0);
    rn = REG(1);
    if ((n = ispowerof2(value))) {
        emitpcodebefore(pc, PC_T_LSR, rd, rn, n);
    } else {
        b137_func_0058FF70(pc, value, rn, rd);
    }
}

// 0x50D4E0: iREMI by +-2^n
static void expand_t_iremi(PCode* pc) {
    SInt32 rd;
    SInt32 value;
    SInt32 rn;
    int n;
    SInt32 sign;
    SInt32 reg;
    SInt32 count;

    rd = REG(0);
    value = IMM(2);
    rn = REG(1);
    if (!(n = ispowerof2(value)) && !(n = ispowerof2(-value))) {
        b137_func_00590140(pc, value, rn, rd);
        return;
    }
    emitpcodebefore(pc, PC_T_LSR, sign = ALLOC_REG(), rn, 31);
    n = 32 - n;
    emitpcodebefore(pc, PC_T_LSL, reg = ALLOC_REG(), rn, n);
    emitpcodebefore(pc, PC_T_SUB_3, reg, reg, sign);
    emitpcodebefore(pc, PC_T_LDCONST, count = ALLOC_REG(), n);
    emitpcodebefore(pc, PC_T_ROR, reg, count);
    emitpcodebefore(pc, PC_T_ADD_3, rd, sign, reg);
}

// 0x50D5E0: iREMUI by 2^n: two shifts
static void expand_t_iremui(PCode* pc) {
    SInt32 rd;
    SInt32 rn;
    SInt32 value;
    int n;
    SInt32 reg;

    value = IMM(2);
    rd = REG(0);
    rn = REG(1);
    if (!(n = ispowerof2(value))) {
        b137_func_00590420(pc, value, rn, rd);
    } else {
        n = 32 - n;
        emitpcodebefore(pc, PC_T_LSL, reg = ALLOC_REG(), rn, n);
        emitpcodebefore(pc, PC_T_LSR, rd, reg, n);
    }
}

// 0x50D650: one generic instruction into Thumb ones, before it; then it is deleted, but CALL and
// CALLX (changed in place) and the two-operand operations kept for after coloring
static void expand_pcode_thumb(PCode* pc) {
    Boolean keep;
    PCode* p;
    SInt32 reg;
    SInt32 reg2;
    SInt32 reg3;
    SInt32 value;
    UInt32 mask;
    int count;
    int last;
    int i;
    short op;

    keep = 0;
    switch (pc->op) {
        case PC_ALLOCA:
            expand_t_alloca(pc);
            break;
        case PC_ALLOCAI:
            expand_t_allocai(pc);
            break;
        case PC_VLAALLOC:
            expand_t_vlaalloc(pc);
            break;
        case PC_VLAFREE:
            expand_t_vlafree(pc);
            break;
        case PC_BRA:
            emitpcodebefore(pc, PC_T_B_2, pc->args[0].data.label.label);
            break;
        case PC_CALL:
        case PC_CALLX:
            expand_t_call(pc);
            return;
        case PC_CASE:
            if (COPTS_LONG_SWITCH) {
                emitpcodebefore(pc, PC_T_DSD4, pc->args[0].data.label.label, IMM(1));
            } else {
                emitpcodebefore(pc, PC_T_DSD, pc->args[0].data.label.label, IMM(1));
            }
            break;
        case PC_IADD:
            emitpcodebefore(pc, PC_T_ADD_3, REG(0), REG(1), REG(2));
            break;
        case PC_IADDI:
            if (IMM(2) >= 0) {
                expand_t_addi(pc, IMM(2));
            } else {
                expand_t_subi(pc, -IMM(2));
            }
            break;
        case PC_IAND:
            if (coloring) {
                keep = 1;
            } else {
                expand_two_address(pc, PC_T_AND);
            }
            break;
        case PC_IANDI:
            value = IMM(2);
            if (~value >= 0 && ~value <= 0xFF) {
                emitpcodebefore(pc, PC_T_MOV_2, reg = ALLOC_REG(), ~value);
                emitpcodebefore(pc, PC_T_MOV, REG(0), REG(1));
                emitpcodebefore(pc, PC_T_BIC, REG(0), reg);
            } else {
                emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), value);
                emitpcodebefore(pc, PC_IAND, REG(0), REG(1), reg);
            }
            break;
        case PC_IBCOND:
            p = emitpcodebefore(pc, PC_T_CMP_2, REG(0), REG(2));
            p->flags |= 0x900;
            p = emitpcodebefore(pc, PC_T_B, pc->args[3].data.label.label);
            SET_COND(p, (UInt8)IMM(1));
            break;
        case PC_IBCONDI:
            if (IMM(2) >= 0 && IMM(2) <= 0xFF) {
                p = emitpcodebefore(pc, PC_T_CMP, REG(0), IMM(2));
            } else {
                emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), IMM(2));
                p = emitpcodebefore(pc, PC_T_CMP_2, REG(0), reg);
            }
            p->flags |= 0x800;
            p = emitpcodebefore(pc, PC_T_B, pc->args[3].data.label.label);
            SET_COND(p, (UInt8)IMM(1));
            break;
        case PC_ICOPY:
            if (IS_HIGH(REG(0)) || IS_HIGH(REG(1))) {
                emitpcodebefore(pc, PC_T_MOV_3, REG(0), REG(1));
            } else {
                emitpcodebefore(pc, PC_T_MOV, REG(0), REG(1));
            }
            break;
        case PC_IDIVI:
            expand_t_idivi(pc);
            break;
        case PC_IDIVUI:
            expand_t_idivui(pc);
            break;
        case PC_IEXTB:
        case PC_IEXTBU:
        case PC_IEXTH:
        case PC_IEXTHU:
            expand_t_ext(pc, pc->op, REG(1), REG(0));
            break;
        case PC_ILDA:
            expand_t_lda(pc);
            break;
        case PC_ILDBD:
            if (pc->flags & PC_SIGNED) {
                emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), IMM(2));
                p = emitpcodebefore(pc, PC_ILDBX, REG(0), REG(1), reg);
                b137_func_005015A0(pc, p);
                b137_func_00591280(p);
            } else {
                expand_t_memd(pc, PC_T_LDRB, 0x1F);
                b137_func_00591280(pc->prevPCode);
            }
            break;
        case PC_ILDBX:
            op = (pc->flags & PC_SIGNED) ? PC_T_LDRSB : PC_T_LDRB_3;
            p = emitpcodebefore(pc, op, REG(0), REG(1), REG(2));
            b137_func_005015A0(pc, p);
            b137_func_00591280(p);
            break;
        case PC_ILDC:
            expand_t_ldc(pc);
            break;
        case PC_ILDHD:
            if (pc->flags & PC_SIGNED) {
                emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), IMM(2));
                p = emitpcodebefore(pc, PC_ILDHX, REG(0), REG(1), reg);
                b137_func_005015A0(pc, p);
            } else {
                expand_t_memd(pc, PC_T_LDRH, 0x3F);
            }
            break;
        case PC_ILDHX:
            op = (pc->flags & PC_SIGNED) ? PC_T_LDRSH : PC_T_LDRH_3;
            p = emitpcodebefore(pc, op, REG(0), REG(1), REG(2));
            b137_func_005015A0(pc, p);
            break;
        case PC_ILDM:
            count = 0;
            last = -1;
            mask = IMM(1);
            for (i = 0; i < 16; i++) {
                if ((1 << i) & mask) {
                    count++;
                    last = i;
                }
            }
            if (count == 1) {
                p = emitpcodebefore(pc, PC_T_LDR_5, last, REG(0));
            } else {
                emitpcodebefore(pc, PC_T_MOV, reg = ALLOC_REG(), REG(0));
                p = emitpcodebefore(pc, PC_T_LDMIA, reg, IMM(1));
            }
            b137_func_005015A0(pc, p);
            break;
        case PC_ILDMU:
            p = emitpcodebefore(pc, PC_T_LDMIA, REG(0), IMM(1));
            b137_func_005015A0(pc, p);
            break;
        case PC_ILDW:
            if (IS_HIGH(REG(0))) {
                reg = ALLOC_REG();
                expand_t_mem(pc, reg);
                emitpcodebefore(pc, PC_T_MOV_3, REG(0), reg);
            } else {
                expand_t_mem(pc, REG(0));
            }
            break;
        case PC_ILDWD:
            expand_t_memd(pc, PC_T_LDR_4, 0x7F);
            break;
        case PC_ILDWX:
            p = emitpcodebefore(pc, PC_T_LDR_6, REG(0), REG(1), REG(2));
            b137_func_005015A0(pc, p);
            break;
        case PC_IMUL:
            if (coloring) {
                keep = 1;
            } else {
                expand_t_mul(pc);
            }
            break;
        case PC_IMULI:
            expand_t_imuli(pc);
            break;
        case PC_INEG:
            emitpcodebefore(pc, PC_T_NEG, REG(0), REG(1));
            break;
        case PC_INOT:
            emitpcodebefore(pc, PC_T_MVN, REG(0), REG(1));
            break;
        case PC_IOR:
            if (coloring) {
                keep = 1;
            } else {
                expand_two_address(pc, PC_T_ORR);
            }
            break;
        case PC_IORI:
            emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), IMM(2));
            emitpcodebefore(pc, PC_IOR, REG(0), REG(1), reg);
            break;
        case PC_IREMI:
            expand_t_iremi(pc);
            break;
        case PC_IREMUI:
            expand_t_iremui(pc);
            break;
        case PC_IRSUBI:
            emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), IMM(2));
            emitpcodebefore(pc, PC_ISUB, REG(0), reg, REG(1));
            break;
        case PC_ISHL:
            if (coloring) {
                keep = 1;
            } else {
                if (REG(0) != REG(1)) {
                    emitpcodebefore(pc, PC_T_MOV, REG(0), REG(1));
                }
                emitpcodebefore(pc, PC_T_LSL_2, REG(0), REG(2));
            }
            break;
        case PC_ISHLI:
            emitpcodebefore(pc, PC_T_LSL, REG(0), REG(1), IMM(2));
            break;
        case PC_ISHR:
            if (coloring) {
                keep = 1;
            } else {
                if (REG(0) != REG(1)) {
                    emitpcodebefore(pc, PC_T_MOV, REG(0), REG(1));
                }
                emitpcodebefore(pc, PC_T_LSR_2, REG(0), REG(2));
            }
            break;
        case PC_ISHRI:
            emitpcodebefore(pc, PC_T_LSR, REG(0), REG(1), IMM(2));
            break;
        case PC_ISHRA:
            if (coloring) {
                keep = 1;
            } else {
                if (REG(0) != REG(1)) {
                    emitpcodebefore(pc, PC_T_MOV, REG(0), REG(1));
                }
                emitpcodebefore(pc, PC_T_ASR_2, REG(0), REG(2));
            }
            break;
        case PC_ISHRAI:
            emitpcodebefore(pc, PC_T_ASR, REG(0), REG(1), IMM(2));
            break;
        case PC_ISTBD:
            expand_t_memd(pc, PC_T_STRB, 0x1F);
            b137_func_00591280(pc->prevPCode);
            break;
        case PC_ISTBX:
            p = emitpcodebefore(pc, PC_T_STRB_3, REG(0), REG(1), REG(2));
            b137_func_005015A0(pc, p);
            b137_func_00591280(p);
            break;
        case PC_ISTHD:
            expand_t_memd(pc, PC_T_STRH, 0x3F);
            break;
        case PC_ISTHX:
            p = emitpcodebefore(pc, PC_T_STRH_3, REG(0), REG(1), REG(2));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISTM:
            emitpcodebefore(pc, PC_T_MOV, reg = ALLOC_REG(), REG(0));
            p = emitpcodebefore(pc, PC_T_STMIA, reg, IMM(1));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISTMU:
            p = emitpcodebefore(pc, PC_T_STMIA, REG(0), IMM(1));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISTW:
            if (IS_HIGH(REG(0))) {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_T_MOV_3, reg, REG(0));
                expand_t_mem(pc, reg);
            } else {
                expand_t_mem(pc, REG(0));
            }
            break;
        case PC_ISTWD:
            expand_t_memd(pc, PC_T_STR, 0x7F);
            break;
        case PC_ISTWX:
            p = emitpcodebefore(pc, PC_T_STR_3, REG(0), REG(1), REG(2));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISUB:
            emitpcodebefore(pc, PC_T_SUB_3, REG(0), REG(1), REG(2));
            break;
        case PC_ISUBI:
            if (IMM(2) >= 0) {
                expand_t_subi(pc, IMM(2));
            } else {
                expand_t_addi(pc, -IMM(2));
            }
            break;
        case PC_IXOR:
            if (coloring) {
                keep = 1;
            } else {
                expand_two_address(pc, PC_T_EOR);
            }
            break;
        case PC_IXORI:
            emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), IMM(2));
            emitpcodebefore(pc, PC_IXOR, REG(0), REG(1), reg);
            break;
        case PC_LADD:
            p = emitpcodebefore(pc, PC_T_ADD_3, REG(1), REG(3), REG(5));
            SETS_CC(p);
            reg = ALLOC_REG();
            insertpcodebefore(pc, b137_func_00501620(reg, REG(2), 1));
            emitpcodebefore(pc, PC_T_ADC, reg, REG(4));
            emitpcodebefore(pc, PC_ICOPY, REG(0), reg);
            break;
        case PC_LADDI:
            expand_t_long_imm(pc, PC_LADD);
            break;
        case PC_LAND:
            emitpcodebefore(pc, PC_IAND, REG(0), REG(2), REG(4));
            emitpcodebefore(pc, PC_IAND, REG(1), REG(3), REG(5));
            break;
        case PC_LANDI:
            expand_t_long_imm(pc, PC_LAND);
            break;
        case PC_LBCOND:
            expand_t_lbcond(pc);
            break;
        case PC_LBCONDI:
            expand_t_lbcondi(pc);
            break;
        case PC_LEXTW:
            emitpcodebefore(pc, PC_ICOPY, REG(1), REG(2));
            emitpcodebefore(pc, PC_ISHRAI, REG(0), REG(2), 31);
            break;
        case PC_LEXTWU:
            emitpcodebefore(pc, PC_ICOPY, REG(1), REG(2));
            emitpcodebefore(pc, PC_ILDC, REG(0), 0);
            break;
        case PC_LMULI:
            expand_t_long_imm(pc, PC_LMUL);
            break;
        case PC_LNEG:
            emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), 0);
            emitpcodebefore(pc, PC_ILDC, reg2 = ALLOC_REG(), 0);
            emitpcodebefore(pc, PC_LSUB, REG(0), REG(1), reg, reg2, REG(2), REG(3));
            break;
        case PC_LNOT:
            emitpcodebefore(pc, PC_INOT, REG(0), REG(2));
            emitpcodebefore(pc, PC_INOT, REG(1), REG(3));
            break;
        case PC_LOR:
            emitpcodebefore(pc, PC_IOR, REG(0), REG(2), REG(4));
            emitpcodebefore(pc, PC_IOR, REG(1), REG(3), REG(5));
            break;
        case PC_LORI:
            expand_t_long_imm(pc, PC_LOR);
            break;
        case PC_LSHLI:
            expand_t_lshli(pc);
            break;
        case PC_LSHRI:
            expand_t_lshri(pc);
            break;
        case PC_LSHRAI:
            expand_t_lshrai(pc);
            break;
        case PC_LSUB:
            p = emitpcodebefore(pc, PC_T_SUB_3, REG(1), REG(3), REG(5));
            SETS_CC(p);
            reg = ALLOC_REG();
            insertpcodebefore(pc, b137_func_00501620(reg, REG(2), 1));
            emitpcodebefore(pc, PC_T_SBC, reg, REG(4));
            emitpcodebefore(pc, PC_ICOPY, REG(0), reg);
            break;
        case PC_LSUBI:
            expand_t_long_imm(pc, PC_LSUB);
            break;
        case PC_LXOR:
            emitpcodebefore(pc, PC_IXOR, REG(0), REG(2), REG(4));
            emitpcodebefore(pc, PC_IXOR, REG(1), REG(3), REG(5));
            break;
        case PC_LXORI:
            expand_t_long_imm(pc, PC_LXOR);
            break;
        case PC_NOP:
            emitpcodebefore(pc, PC_T_NOP);
            break;
        case PC_SWITCH:
            // add pc to the table entry for the index: halfword offsets (dsd), or words (dsd4)
            if (!COPTS_LONG_SWITCH) {
                emitpcodebefore(pc, PC_T_ADD_3, reg = ALLOC_REG(), REG(0), REG(0));
                emitpcodebefore(pc, PC_T_ADD_7, reg, 15);
                emitpcodebefore(
                    pc, PC_T_LDRH, reg2 = ALLOC_REG(), reg, (PROCESSOR_FLAGS & 0x8000000) ? 4 : 6
                );
                reg3 = ALLOC_REG();
                expand_t_ext(pc, PC_IEXTH, reg2, reg3);
                emitpcodebefore(pc, PC_T_ADD_7, 15, reg3);
            } else {
                emitpcodebefore(pc, PC_T_LSL, reg = ALLOC_REG(), REG(0), 2);
                emitpcodebefore(pc, PC_T_ADD_7, reg, 15);
                if (copts.littleendian) {
                    p = emitpcodebefore(pc, PC_T_LDRH, reg2 = ALLOC_REG(), reg, 8);
                    p->args[0].data.reg.effect |= 0x10;
                    value = 10;
                } else {
                    p = emitpcodebefore(pc, PC_T_LDRH, reg2 = ALLOC_REG(), reg, 10);
                    p->args[0].data.reg.effect |= 0x10;
                    value = 8;
                }
                p = emitpcodebefore(pc, PC_T_LDRH, reg3 = ALLOC_REG(), reg, value);
                p->args[0].data.reg.effect |= 0x10;
                p = emitpcodebefore(pc, PC_T_LSL, reg = ALLOC_REG(), reg3, 16);
                p->args[0].data.reg.effect |= 0x10;
                p = emitpcodebefore(pc, PC_T_ADD_3, reg3 = ALLOC_REG(), reg2, reg);
                p->args[0].data.reg.effect |= 0x10;
                emitpcodebefore(pc, PC_T_ADD_7, 15, reg3);
            }
            break;
        default:
            if (pc->flags & 0x1000) {
                CError_Internal("PCodeExpandThumb.c", 1408);
            }
            return;
    }
    if (!keep) {
        deletepcode(pc);
    }
}

// 0x50E620: every generic instruction (flag 0x1000) into Thumb ones, each block from its end with
// its live registers
void PCodeExpandThumb(void) {
    PCodeBlock* block;
    PCode* pc;

    compute_liveness();
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->pcodeCount) {
            init_live_registers(block);
            for (pc = block->lastPCode; pc; pc = pc->prevPCode) {
                if (pc->flags & 0x1000) {
                    expand_pcode_thumb(pc);
                }
                if (pc->block) {
                    update_live_registers(pc);
                }
            }
        }
    }
    freeoheap();
}
