// mwccarm b137's PCodeExpandARM.c (0x50E690..0x5111F0): the generic PCode into ARM instructions.
//
// The code generator (CodeGenStmts.c, CodeGenExprs.c, CodeGenCalls.c) emits generic PCode, opcodes
// 0..0x6A with flag 0x1000 (iADD, iLDW, iBCOND, lADD, CALL, ...). After coalescing and the load and
// store expansion, CodeGen_Generator runs PCodeExpandARM (0x5111A0; Thumb: PCodeExpandThumb), which
// walks each block backwards and replaces every generic instruction by ARM ones (expand_pcode):
//   - operations take an immediate when it is an 8-bit value rotated by an even amount
//     (is_rotated_imm8), its negation or complement (sub for add, bic for and, mvn for mov), else a
//     generic iLDC of the constant into a new register and the register form. The expansion of
//     what it emits before the instruction comes next, as the walk goes backwards;
//   - loads and stores of an object address the frame (frame_pointer) or the static base
//     (objgen_sbreg); a displacement out of reach of the instruction (12 bits, 8 for halfwords and
//     signed bytes) is added to the base first, or loaded (ldconst) into an index register;
//   - comparisons and conditional branches become cmp and b<cond>, and the 64-bit operations
//     (register pairs: the high word first) the carry chains and shift sequences;
//   - multiplication and division by a constant use shifts where they can (else DivideOpt.c);
//   - with ARMv6 (processor flag 0x8000000) the sign and zero extensions use sxtb/uxtb/sxth/uxth.
#include "arm/ObjGen.h"
#include "arm/PCode.h"
#include "arm/StackFrame.h"
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/objects.h"

extern SInt32 used_virtual_registers[RegClassMax];
#define ALLOC_REG() (used_virtual_registers[0]++)

// copts +0x10, the processor features: 0x8000000 ARMv6, 0x20000000 ARMv5TE, 0x40000000 ARMv5T
#define PROCESSOR_FLAGS (*(UInt32*)((char*)&copts + 0x10))

// PCode.flags: the code generator's flags2 bits of an operation
#define PC_SIGNED PCODE_FLAGS2(0x02000000) // a signed load or operation
#define PC_VEC16 PCODE_FLAGS2(0x00400000) // two halfwords at once (sadd16, ...)
#define PC_VEC8 PCODE_FLAGS2(0x00200000) // four bytes at once (sadd8, ...)

// the operands of the generic instruction
#define REG(n) (pc->args[n].data.reg.reg)
#define IMM(n) (pc->args[n].data.imm.value)

// an instruction that sets the condition codes, and one executed under a condition
#define SETS_CC(p) ((p)->flags |= 0x800, (p)->flags &= ~0x4000)
#define SET_COND(p, c) ((p)->cond = (c), (p)->flags |= 0x400, (p)->flags &= ~0x4010)

extern int is_rotated_imm8(UInt32 value);
extern UInt32 low_rotated_imm8(UInt32 value);
extern int ispowerof2(SInt32 value);
extern SInt32 arg_offset_adjust(Object* obj);
extern const UInt8 swapped_cond[16];
extern void b137_func_005015A0(PCode* from, PCode* to); // PCodeInfo.c: the memory flags of a copy
extern void b137_func_005158C0(PCode* pcode); // ConstantPools.c: an address load
extern void b137_func_00591280(PCode* pcode); // NintendoByteAccess.c: a byte load or store
// DivideOpt.c: division and remainder by a constant that is not a power of two
extern Boolean b137_func_0058FB80(PCode* pc, SInt32 value, SInt32 src, SInt32 dst); // signed /
extern Boolean b137_func_0058FF70(PCode* pc, SInt32 value, SInt32 src, SInt32 dst); // unsigned /
extern Boolean b137_func_00590140(PCode* pc, SInt32 value, SInt32 src, SInt32 dst); // signed %
extern Boolean b137_func_00590420(PCode* pc, SInt32 value, SInt32 src, SInt32 dst); // unsigned %

// 0x50E690: ALLOCA rd, rn: sp -= rn rounded up to 8; rd is above the outgoing arguments
static void expand_alloca(PCode* pc) {
    SInt32 rd;
    SInt32 reg;
    PCode* p;

    rd = REG(0);
    emitpcodebefore(pc, PC_INEG, reg = ALLOC_REG(), REG(1));
    emitpcodebefore(pc, PC_IANDI, reg, reg, -8);
    p = emitpcodebefore(pc, PC_ADD, 13, 13, 2, reg);
    p->flags |= 0x100;
    if (is_rotated_imm8(out_param_size)) {
        emitpcodebefore(pc, PC_ADD, rd, 13, 1, out_param_size);
    } else {
        reg = ALLOC_REG();
        emitpcodebefore(pc, PC_ILDC, reg, out_param_size);
        emitpcodebefore(pc, PC_ADD, rd, 13, 2, reg);
    }
}

// 0x50E750: ALLOCAI rd, size
static void expand_allocai(PCode* pc) {
    SInt32 rd;
    SInt32 size;
    SInt32 reg;
    PCode* p;

    size = (IMM(1) + 7) & ~7;
    rd = REG(0);
    if (is_rotated_imm8(size)) {
        p = emitpcodebefore(pc, PC_SUB, 13, 13, 1, size);
    } else {
        reg = ALLOC_REG();
        emitpcodebefore(pc, PC_ILDC, reg, size);
        p = emitpcodebefore(pc, PC_SUB, 13, 13, 2, reg);
    }
    p->flags |= 0x100;
    if (is_rotated_imm8(out_param_size)) {
        emitpcodebefore(pc, PC_ADD, rd, 13, 1, out_param_size);
    } else {
        reg = ALLOC_REG();
        emitpcodebefore(pc, PC_ILDC, reg, out_param_size);
        emitpcodebefore(pc, PC_ADD, rd, 13, 2, reg);
    }
}

// 0x50E810: VLAALLOC rd, rn: an alloca with 8 more bytes, the size in the word at rd + 4 (for
// VLAFREE), and rd past them
static void expand_vlaalloc(PCode* pc) {
    SInt32 rd;
    SInt32 reg;
    SInt32 reg2;
    PCode* p;

    rd = REG(0);
    emitpcodebefore(pc, PC_INEG, reg = ALLOC_REG(), REG(1));
    emitpcodebefore(pc, PC_IANDI, reg, reg, -8);
    emitpcodebefore(pc, PC_ISUBI, reg, reg, 8);
    p = emitpcodebefore(pc, PC_ADD, 13, 13, 2, reg);
    p->flags |= 0x100;
    if (is_rotated_imm8(out_param_size)) {
        emitpcodebefore(pc, PC_ADD, rd, 13, 1, out_param_size);
    } else {
        reg2 = ALLOC_REG();
        emitpcodebefore(pc, PC_ILDC, reg2, out_param_size);
        emitpcodebefore(pc, PC_ADD, rd, 13, 2, reg2);
    }
    emitpcodebefore(pc, PC_ISTWD, reg, rd, 4);
    emitpcodebefore(pc, PC_IADDI, rd, rd, 8);
}

// 0x50E900: VLAFREE rd: sp -= the (negative) size VLAALLOC kept below rd
static void expand_vlafree(PCode* pc) {
    SInt32 reg;
    PCode* p;

    SInt32 rd = REG(0);

    emitpcodebefore(pc, PC_ILDWD, reg = ALLOC_REG(), rd, -4);
    p = emitpcodebefore(pc, PC_SUB, 13, 13, 2, reg);
    p->flags |= 0x100;
}

// 0x50E950: iLDA rd, obj+offset: lda (ConstantPools.c and StackFrame.c resolve it)
static void expand_lda(PCode* pc) {
    PCode* p;

    p = emitpcodebefore(pc, PC_LDA, REG(0), pc->args[1].data.mem.obj, pc->args[1].data.mem.offset);
    b137_func_005158C0(p);
    p->alias = pc->alias;
}

// 0x50E990: a load or store of an object: a local from the frame, else from the static base. A
// register pair (lLDD) takes two operands
static void expand_mem(PCode* pc, short op) {
    UInt16 effect;
    int n;
    Object* obj;
    SInt32 offset;
    SInt32 rd;

    effect = pc->args[0].data.reg.effect;
    n = 1;
    rd = REG(0);
    if (effect & 0x20) {
        n = 2;
    }
    obj = pc->args[n].data.mem.obj;
    offset = pc->args[n].data.mem.offset;
    if (obj->datatype == DLOCAL) {
        if (!(pc->flags & PCODE_FLAGS2(fWord | fDouble))) {
            offset += arg_offset_adjust(obj);
        }
        if (pc->args[0].data.reg.effect & 0x20) {
            emitpcodebefore(pc, op, rd, REG(1), 0xC, frame_pointer, obj, offset);
        } else {
            emitpcodebefore(pc, op, rd, 0xC, frame_pointer, obj, offset);
        }
    } else {
        if (ObjGen_GetObjectReloc(obj) != 4) {
            CError_Internal("PCodeExpandARM.c", 237);
        }
        if (!(pc->flags & PCODE_FLAGS2(fWord | fDouble))) {
            CError_Internal("PCodeExpandARM.c", 238);
        }
        if (pc->args[0].data.reg.effect & 0x20) {
            emitpcodebefore(pc, op, rd, REG(1), 0xC, objgen_sbreg, obj, offset);
        } else {
            emitpcodebefore(pc, op, rd, 0xC, objgen_sbreg, obj, offset);
        }
    }
    b137_func_005015A0(pc, pc->prevPCode);
}

// 0x50EAE0: a load or store at a register plus a displacement; mask is what the instruction
// reaches (0xFFF, or 0xFF for halfwords, signed bytes and doublewords). A displacement beyond it
// adds (subtracts) its high bits to the base first, in one or two immediates, else goes into a
// register (ldconst) as the index
static void expand_memd(PCode* pc, short op, SInt32 mask) {
    SInt32 rd;
    SInt32 himask;
    SInt32 lomask;
    SInt32 midmask;
    SInt32 base;
    SInt32 offset;
    SInt32 neg;
    SInt32 part;
    SInt32 part2;
    SInt32 reg;

    rd = REG(0);
    himask = (mask == 0xFFF) ? 0xFFFFF000 : 0xFFFFFF00;
    lomask = (mask == 0xFFF) ? 0xFFF : 0xFF;
    midmask = (mask == 0xFFF) ? 0xFF000 : 0xFFF00;
    if (pc->args[0].data.reg.effect & 0x20) {
        base = REG(2);
        offset = IMM(3);
    } else {
        base = REG(1);
        offset = IMM(2);
    }
    if (mask != 0xFFF && mask != 0xFF) {
        CError_Internal("PCodeExpandARM.c", 276);
    }

    if (offset > mask) {
        if ((part = offset & himask) && is_rotated_imm8(part)) {
            emitpcodebefore(pc, PC_ADD, reg = ALLOC_REG(), base, 1, part);
            base = reg;
            offset &= lomask;
        } else if ((part = offset & 0xFFF00000) &&
                   is_rotated_imm8(part) &&
                   is_rotated_imm8(part2 = offset & midmask)) {
            emitpcodebefore(pc, PC_ADD, reg = ALLOC_REG(), base, 1, part);
            base = reg;
            emitpcodebefore(pc, PC_ADD, reg = ALLOC_REG(), base, 1, part2);
            base = reg;
            offset &= lomask;
        } else {
            emitpcodebefore(pc, PC_LDCONST, reg = ALLOC_REG(), offset);
            if (pc->args[0].data.reg.effect & 0x20) {
                emitpcodebefore(pc, op, rd, REG(1), 0xD, base, reg);
            } else {
                emitpcodebefore(pc, op, rd, 0xD, base, reg);
            }
            b137_func_005015A0(pc, pc->prevPCode);
            return;
        }
    } else if ((neg = -offset) > mask) {
        if ((part = neg & himask) && is_rotated_imm8(part)) {
            emitpcodebefore(pc, PC_SUB, reg = ALLOC_REG(), base, 1, part);
            base = reg;
            offset = -(neg & lomask);
        } else if ((part = neg & 0xFFF00000) &&
                   is_rotated_imm8(part) &&
                   is_rotated_imm8(part2 = neg & midmask)) {
            emitpcodebefore(pc, PC_SUB, reg = ALLOC_REG(), base, 1, part);
            base = reg;
            emitpcodebefore(pc, PC_SUB, reg = ALLOC_REG(), base, 1, part2);
            base = reg;
            offset = -(neg & lomask);
        } else {
            emitpcodebefore(pc, PC_LDCONST, reg = ALLOC_REG(), neg);
            if (pc->args[0].data.reg.effect & 0x20) {
                emitpcodebefore(pc, op, rd, REG(1), 0xE, base, reg);
            } else {
                emitpcodebefore(pc, op, rd, 0xE, base, reg);
            }
            b137_func_005015A0(pc, pc->prevPCode);
            return;
        }
    }

    if (pc->args[0].data.reg.effect & 0x20) {
        emitpcodebefore(pc, op, rd, REG(1), 0xC, base, 0, offset);
    } else {
        emitpcodebefore(pc, op, rd, 0xC, base, 0, offset);
    }
    b137_func_005015A0(pc, pc->prevPCode);
}

// 0x50EEC0: iLDC rd, value: with optimization ldconst (the constant pools decide); without, mov,
// mvn or mov and rsb when one of them takes it
static void expand_ldc(PCode* pc) {
    SInt32 reg;

    if ((SInt8)copts.optimization_level > 0) {
        emitpcodebefore(pc, PC_LDCONST, REG(0), IMM(1));
    } else if (is_rotated_imm8(IMM(1))) {
        emitpcodebefore(pc, PC_MOV, REG(0), 1, IMM(1));
    } else if (is_rotated_imm8(~IMM(1))) {
        emitpcodebefore(pc, PC_MVN, REG(0), 1, ~IMM(1));
    } else if (is_rotated_imm8(-IMM(1))) {
        reg = ALLOC_REG();
        emitpcodebefore(pc, PC_MOV, reg, 1, -IMM(1));
        emitpcodebefore(pc, PC_RSB, REG(0), reg, 1, 0);
    } else {
        emitpcodebefore(pc, PC_LDCONST, REG(0), IMM(1));
    }
}

// 0x50EFC0: CALL and CALLX become call (assemblefunction's expand_calls makes them bl, or mov lr,
// pc and bx), or blx with ARMv5T; they keep their operands
static void expand_call(PCode* pc) {
    pc->op = (pc->op == PC_CALL) ? PC_CALL_2 : (PROCESSOR_FLAGS & 0x40000000) ? PC_BLX : PC_CALL_3;
    pc->flags |= opcodeinfo[pc->op].flags;
    pc->flags |= PCODE_FLAGS2(opcodeinfo[pc->op].flags2);
    pc->flags &= ~0x1000;
}

// 0x50F020: iMULI by an immediate that is (2^n + 1) << shift: rd = ((rn << n) + rn) << shift
// (PCodeExpandThumb.c uses it too)
Boolean mul_by_shifted_imm(PCode* pc) {
    UInt32 value;
    int rot;
    int shift;
    int n;
    SInt32 reg;
    SInt32 sum;

    if (!is_rotated_imm8(IMM(2))) {
        return 0;
    }
    value = IMM(2);
    for (rot = 0; rot < 32; rot += 2) {
        if (!(value & 0xFFFFFF00)) {
            shift = rot ? 32 - rot : 0;
            break;
        }
        value = (value << 2) | (value >> 30);
    }
    if (!(n = ispowerof2(value - 1))) {
        return 0;
    }
    emitpcodebefore(pc, PC_ISHLI, reg = ALLOC_REG(), REG(1), n);
    sum = shift ? ALLOC_REG() : REG(0);
    emitpcodebefore(pc, PC_IADD, sum, REG(1), reg);
    if (shift) {
        emitpcodebefore(pc, PC_ISHLI, REG(0), sum, shift);
    }
    return 1;
}

// 0x50F100: iMULI (op iMUL) and iMUL16 by an immediate (op iMUL16): shifts for 2^n, -2^n,
// 2^n + 1 and 2^n - 1, else the register form
static void expand_imuli(PCode* pc, short op) {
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
    } else if ((n = ispowerof2(value - 1))) {
        emitpcodebefore(pc, PC_ADD, rd, rn, 3, rn, n);
    } else if ((n = ispowerof2(value + 1))) {
        emitpcodebefore(pc, PC_RSB, rd, rn, 3, rn, n);
    } else if (op == PC_IMUL16 || !mul_by_shifted_imm(pc)) {
        emitpcodebefore(pc, PC_ILDC, reg = ALLOC_REG(), value);
        emitpcodebefore(pc, op, rd, rn, reg);
    }
}

// 0x50F210: iDIVI: by +-2^n, rd = (rn + (rn >> (n - 1) >>> (32 - n))) >> n (negated for -2^n)
static void expand_idivi(PCode* pc) {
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
        emitpcodebefore(pc, PC_MOV, sign = ALLOC_REG(), 7, rn, n - 1);
    }
    emitpcodebefore(pc, PC_ADD, reg = ALLOC_REG(), rn, 5, sign, 32 - n);
    if (value >= 0) {
        emitpcodebefore(pc, PC_MOV, rd, 7, reg, n);
    } else {
        emitpcodebefore(pc, PC_MOV, sign = ALLOC_REG(), 7, reg, n);
        emitpcodebefore(pc, PC_RSB, rd, sign, 1, 0);
    }
}

// 0x50F320: iDIVUI: by 2^n, a shift
static void expand_idivui(PCode* pc) {
    SInt32 rd;
    SInt32 rn;
    SInt32 value;
    int n;

    value = IMM(2);
    rd = REG(0);
    rn = REG(1);
    if ((n = ispowerof2(value))) {
        emitpcodebefore(pc, PC_MOV, rd, 5, rn, n);
    } else {
        b137_func_0058FF70(pc, value, rn, rd);
    }
}

// 0x50F370: iREMI by +-2^n
static void expand_iremi(PCode* pc) {
    SInt32 rd;
    SInt32 rn;
    SInt32 value;
    int n;
    SInt32 sign;
    SInt32 reg;

    rd = REG(0);
    rn = REG(1);
    value = IMM(2);
    if (!(n = ispowerof2(value)) && !(n = ispowerof2(-value))) {
        b137_func_00590140(pc, value, rn, rd);
        return;
    }
    emitpcodebefore(pc, PC_MOV, sign = ALLOC_REG(), 5, rn, 31);
    n = 32 - n;
    emitpcodebefore(pc, PC_RSB, reg = ALLOC_REG(), sign, 3, rn, n);
    emitpcodebefore(pc, PC_ADD, rd, sign, 9, reg, n);
}

// 0x50F430: iREMUI by 2^n: and, or two shifts
static void expand_iremui(PCode* pc) {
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
    } else if (is_rotated_imm8(value - 1)) {
        emitpcodebefore(pc, PC_AND, rd, rn, 1, value - 1);
    } else {
        n = 32 - n;
        emitpcodebefore(pc, PC_MOV, reg = ALLOC_REG(), 3, rn, n);
        emitpcodebefore(pc, PC_MOV, rd, 5, reg, n);
    }
}

// 0x50F4E0: a 64-bit operation with an immediate: the constant into a register pair (iLDC), then
// the register form op
static void expand_long_imm(PCode* pc, short op) {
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

// 0x50F580: lMUL: umull of the low words plus the cross products into the high word
static void expand_lmul(PCode* pc) {
    SInt32 rd_hi;
    SInt32 rd_lo;
    SInt32 rn_hi;
    SInt32 rn_lo;
    SInt32 rm_hi;
    SInt32 rm_lo;
    SInt32 hi;
    SInt32 lo;

    rd_hi = REG(0);
    rd_lo = REG(1);
    rn_hi = REG(2);
    rm_hi = REG(4);
    rn_lo = REG(3);
    rm_lo = REG(5);
    hi = ALLOC_REG();
    lo = ALLOC_REG();
    emitpcodebefore(pc, PC_UMULL, lo, hi, rn_lo, rm_lo);
    emitpcodebefore(pc, PC_MLA, hi, rn_lo, rm_hi, hi);
    emitpcodebefore(pc, PC_MLA, hi, rn_hi, rm_lo, hi);
    emitpcodebefore(pc, PC__MOV, rd_hi, hi);
    emitpcodebefore(pc, PC__MOV, rd_lo, lo);
}

// 0x50F640: lSHL by a register
static void expand_lshl(PCode* pc) {
    SInt32 rn_lo;
    SInt32 rd_hi;
    SInt32 rn_hi;
    SInt32 count;
    SInt32 reg;

    rn_lo = REG(3);
    rd_hi = REG(0);
    rn_hi = REG(2);
    count = REG(4);
    emitpcodebefore(pc, PC_MOV, REG(1), 4, rn_lo, count);
    emitpcodebefore(pc, PC_MOV, rd_hi, 4, rn_hi, count);
    emitpcodebefore(pc, PC_RSB, reg = ALLOC_REG(), count, 1, 32);
    emitpcodebefore(pc, PC_ORR, rd_hi, rd_hi, 6, rn_lo, reg);
    emitpcodebefore(pc, PC_SUB, reg = ALLOC_REG(), count, 1, 32);
    emitpcodebefore(pc, PC_ORR, rd_hi, rd_hi, 4, rn_lo, reg);
}

// 0x50F700: lSHR by a register
static void expand_lshr(PCode* pc) {
    SInt32 rn_hi;
    SInt32 rd_lo;
    SInt32 rn_lo;
    SInt32 count;
    SInt32 reg;

    rn_hi = REG(2);
    rd_lo = REG(1);
    count = REG(4);
    rn_lo = REG(3);
    emitpcodebefore(pc, PC_MOV, REG(0), 6, rn_hi, count);
    emitpcodebefore(pc, PC_MOV, rd_lo, 6, rn_lo, count);
    emitpcodebefore(pc, PC_RSB, reg = ALLOC_REG(), count, 1, 32);
    emitpcodebefore(pc, PC_ORR, rd_lo, rd_lo, 4, rn_hi, reg);
    emitpcodebefore(pc, PC_SUB, reg = ALLOC_REG(), count, 1, 32);
    emitpcodebefore(pc, PC_ORR, rd_lo, rd_lo, 6, rn_hi, reg);
}

// 0x50F7C0: lSHRA by a register: the last orr only for counts above 32 (subs, orrgt)
static void expand_lshra(PCode* pc) {
    SInt32 rn_hi;
    SInt32 rd_lo;
    SInt32 rn_lo;
    SInt32 count;
    SInt32 reg;

    rn_hi = REG(2);
    rd_lo = REG(1);
    count = REG(4);
    rn_lo = REG(3);
    emitpcodebefore(pc, PC_MOV, REG(0), 8, rn_hi, count);
    emitpcodebefore(pc, PC_MOV, rd_lo, 6, rn_lo, count);
    emitpcodebefore(pc, PC_RSB, reg = ALLOC_REG(), count, 1, 32);
    emitpcodebefore(pc, PC_ORR, rd_lo, rd_lo, 4, rn_hi, reg);
    emitpcodebefore(pc, PC_SUBS, reg = ALLOC_REG(), count, 1, 32);
    SETS_CC(pc->prevPCode);
    emitpcodebefore(pc, PC_ORR, rd_lo, rd_lo, 8, rn_hi, reg);
    SET_COND(pc->prevPCode, COND_GT);
}

// 0x50F8C0: lSHLI
static void expand_lshli(PCode* pc) {
    SInt32 rd_lo;
    SInt32 rd_hi;
    SInt32 rn_hi;
    SInt32 rn_lo;
    SInt32 count;

    rd_lo = REG(1);
    rd_hi = REG(0);
    count = IMM(4);
    rn_hi = REG(2);
    rn_lo = REG(3);
    if (count == 0) {
        emitpcodebefore(pc, PC__MOV, rd_hi, rn_hi);
        emitpcodebefore(pc, PC__MOV, rd_lo, rn_lo);
    } else if (count >= 1 && count <= 31) {
        emitpcodebefore(pc, PC_MOV, rd_hi, 3, rn_hi, count);
        emitpcodebefore(pc, PC_ORR, rd_hi, rd_hi, 5, rn_lo, 32 - count);
        emitpcodebefore(pc, PC_MOV, rd_lo, 3, rn_lo, count);
    } else if (count >= 32 && count <= 63) {
        if (count == 32) {
            emitpcodebefore(pc, PC__MOV, rd_hi, rn_lo);
        } else {
            emitpcodebefore(pc, PC_MOV, rd_hi, 3, rn_lo, count - 32);
        }
        emitpcodebefore(pc, PC_MOV, rd_lo, 1, 0);
    } else {
        emitpcodebefore(pc, PC_MOV, rd_hi, 1, 0);
        emitpcodebefore(pc, PC_MOV, rd_lo, 1, 0);
    }
}

// 0x50F9E0: lSHRI
static void expand_lshri(PCode* pc) {
    SInt32 rn_lo;
    SInt32 rd_hi;
    SInt32 rd_lo;
    SInt32 rn_hi;
    SInt32 count;

    rn_lo = REG(3);
    rd_hi = REG(0);
    rd_lo = REG(1);
    rn_hi = REG(2);
    count = IMM(4);
    if (count == 0) {
        emitpcodebefore(pc, PC__MOV, rd_hi, rn_hi);
        emitpcodebefore(pc, PC__MOV, rd_lo, rn_lo);
    } else if (count >= 1 && count <= 31) {
        emitpcodebefore(pc, PC_MOV, rd_hi, 5, rn_hi, count);
        emitpcodebefore(pc, PC_MOV, rd_lo, 5, rn_lo, count);
        emitpcodebefore(pc, PC_ORR, rd_lo, rd_lo, 3, rn_hi, 32 - count);
    } else if (count >= 32 && count <= 63) {
        emitpcodebefore(pc, PC_MOV, rd_hi, 1, 0);
        if (count == 32) {
            emitpcodebefore(pc, PC__MOV, rd_lo, rn_hi);
        } else {
            emitpcodebefore(pc, PC_MOV, rd_lo, 5, rn_hi, count - 32);
        }
    } else {
        emitpcodebefore(pc, PC_MOV, rd_hi, 1, 0);
        emitpcodebefore(pc, PC_MOV, rd_lo, 1, 0);
    }
}

// 0x50FB00: lSHRAI
static void expand_lshrai(PCode* pc) {
    SInt32 rn_lo;
    SInt32 rd_hi;
    SInt32 rd_lo;
    SInt32 rn_hi;
    SInt32 count;

    rn_lo = REG(3);
    rd_hi = REG(0);
    rd_lo = REG(1);
    rn_hi = REG(2);
    count = IMM(4);
    if (count == 0) {
        emitpcodebefore(pc, PC__MOV, rd_hi, rn_hi);
        emitpcodebefore(pc, PC__MOV, rd_lo, rn_lo);
    } else if (count >= 1 && count <= 31) {
        emitpcodebefore(pc, PC_MOV, rd_hi, 7, rn_hi, count);
        emitpcodebefore(pc, PC_MOV, rd_lo, 5, rn_lo, count);
        emitpcodebefore(pc, PC_ORR, rd_lo, rd_lo, 3, rn_hi, 32 - count);
    } else if (count >= 32 && count <= 63) {
        emitpcodebefore(pc, PC_MOV, rd_hi, 7, rn_hi, 31);
        if (count == 32) {
            emitpcodebefore(pc, PC__MOV, rd_lo, rn_hi);
        } else {
            emitpcodebefore(pc, PC_MOV, rd_lo, 7, rn_hi, count - 32);
        }
    } else {
        emitpcodebefore(pc, PC_MOV, rd_hi, 7, rn_hi, 31);
        emitpcodebefore(pc, PC_MOV, rd_lo, 7, rn_hi, 31);
    }
}

// 0x50FC20: lBCOND: equality and the unsigned conditions compare the high words, then the low
// ones when they are equal (cmpeq); the signed ones subtract the pairs (subs, sbcs), with the
// operands swapped for gt and le
static void expand_lbcond(PCode* pc) {
    SInt32 rn_hi;
    SInt32 rn_lo;
    UInt8 cond;
    PCodeLabel* label;
    SInt32 rm_hi;
    SInt32 rm_lo;
    SInt32 tmp;
    SInt32 reg;
    PCode* p;

    rn_hi = REG(0);
    rn_lo = REG(1);
    cond = IMM(2);
    label = pc->args[5].data.label.label;
    rm_hi = REG(3);
    rm_lo = REG(4);
    switch (cond) {
        case COND_EQ:
        case COND_NE:
        case COND_HS:
        case COND_LO:
        case COND_HI:
        case COND_LS:
            p = emitpcodebefore(pc, PC_CMP, rn_hi, 2, rm_hi);
            p->flags |= 0x800;
            p = emitpcodebefore(pc, PC_CMP, rn_lo, 2, rm_lo);
            p->flags |= 0xC00;
            SET_COND(p, COND_EQ);
            break;
        case COND_GT:
        case COND_LE:
            tmp = rn_hi;
            rn_hi = rm_hi;
            rm_hi = tmp;
            tmp = rn_lo;
            rn_lo = rm_lo;
            rm_lo = tmp;
            cond = swapped_cond[cond];
        case COND_GE:
        case COND_LT:
            reg = ALLOC_REG();
            p = emitpcodebefore(pc, PC_SUBS, reg, rn_lo, 2, rm_lo);
            SETS_CC(p);
            p = emitpcodebefore(pc, PC_SBCS, reg, rn_hi, 2, rm_hi);
            SETS_CC(p);
            break;
        default:
            return;
    }
    p = emitpcodebefore(pc, PC_B, label);
    SET_COND(p, cond);
}

// 0x50FD40: lBCONDI: the constant into a register pair, then lBCOND
static void expand_lbcondi(PCode* pc) {
    SInt32 rn_hi;
    SInt32 cond;
    SInt32 rn_lo;
    CInt64 value;
    PCodeLabel* label;
    SInt32 hi;
    SInt32 lo;

    rn_hi = REG(0);
    cond = IMM(2);
    rn_lo = REG(1);
    value = *(CInt64*)&pc->args[3].data;
    label = pc->args[4].data.label.label;
    emitpcodebefore(pc, PC_ILDC, hi = ALLOC_REG(), CInt64_GetHi(&value));
    emitpcodebefore(pc, PC_ILDC, lo = ALLOC_REG(), CInt64_GetULong(&value));
    emitpcodebefore(pc, PC_LBCOND, rn_hi, rn_lo, cond, hi, lo, label);
}

// 0x50FDE0: one generic instruction into ARM ones, before it; then it is deleted (but CALL and
// CALLX, which become call or blx in place)
static void expand_pcode(PCode* pc) {
    PCode* p;
    SInt32 reg;
    SInt32 part;
    UInt32 mask;
    int count;
    int last;
    int i;
    short op;

    switch (pc->op) {
        case PC_ALLOCA:
            expand_alloca(pc);
            break;
        case PC_ALLOCAI:
            expand_allocai(pc);
            break;
        case PC_VLAALLOC:
            expand_vlaalloc(pc);
            break;
        case PC_VLAFREE:
            expand_vlafree(pc);
            break;
        case PC_BRA:
            emitpcodebefore(pc, PC_B, pc->args[0].data.label.label);
            break;
        case PC_CALL:
        case PC_CALLX:
            expand_call(pc);
            return;
        case PC_CASE:
            emitpcodebefore(pc, PC_B, pc->args[0].data.label.label);
            break;
        case PC_IADD:
            if (pc->flags & PC_VEC16) {
                if (pc->flags & PC_SIGNED) {
                    emitpcodebefore(pc, PC_SADD16, REG(0), REG(1), REG(2));
                } else {
                    emitpcodebefore(pc, PC_UADD16, REG(0), REG(1), REG(2));
                }
            } else if (pc->flags & PC_VEC8) {
                if (pc->flags & PC_SIGNED) {
                    emitpcodebefore(pc, PC_SADD8, REG(0), REG(1), REG(2));
                } else {
                    emitpcodebefore(pc, PC_UADD8, REG(0), REG(1), REG(2));
                }
            } else {
                emitpcodebefore(pc, PC_ADD, REG(0), REG(1), 2, REG(2));
            }
            break;
        case PC_IADDI:
            if (is_rotated_imm8(IMM(2))) {
                emitpcodebefore(pc, PC_ADD, REG(0), REG(1), 1, IMM(2));
            } else if (is_rotated_imm8(-IMM(2))) {
                emitpcodebefore(pc, PC_SUB, REG(0), REG(1), 1, -IMM(2));
            } else if ((part = low_rotated_imm8(IMM(2)))) {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ADD, reg, REG(1), 1, IMM(2) & ~part);
                emitpcodebefore(pc, PC_ADD, REG(0), reg, 1, part);
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ILDC, reg, IMM(2));
                emitpcodebefore(pc, PC_IADD, REG(0), REG(1), reg);
            }
            break;
        case PC_IAND:
            emitpcodebefore(pc, PC_AND, REG(0), REG(1), 2, REG(2));
            break;
        case PC_IANDI:
            if (is_rotated_imm8(IMM(2))) {
                emitpcodebefore(pc, PC_AND, REG(0), REG(1), 1, IMM(2));
            } else if (is_rotated_imm8(~IMM(2))) {
                emitpcodebefore(pc, PC_BIC, REG(0), REG(1), 1, ~IMM(2));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ILDC, reg, IMM(2));
                emitpcodebefore(pc, PC_IAND, REG(0), REG(1), reg);
            }
            break;
        case PC_IBCOND:
            p = emitpcodebefore(pc, PC_CMP, REG(0), 2, REG(2));
            p->flags |= 0x800;
            p = emitpcodebefore(pc, PC_B, pc->args[3].data.label.label);
            SET_COND(p, (UInt8)IMM(1));
            break;
        case PC_IBCONDI:
            if (is_rotated_imm8(IMM(2))) {
                p = emitpcodebefore(pc, PC_CMP, REG(0), 1, IMM(2));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ILDC, reg, IMM(2));
                p = emitpcodebefore(pc, PC_CMP, REG(0), 2, reg);
            }
            p->flags |= 0x800;
            p = emitpcodebefore(pc, PC_B, pc->args[3].data.label.label);
            SET_COND(p, (UInt8)IMM(1));
            break;
        case PC_ICOPY:
            emitpcodebefore(pc, PC__MOV, REG(0), REG(1));
            break;
        case PC_IDIVI:
            expand_idivi(pc);
            break;
        case PC_IDIVUI:
            expand_idivui(pc);
            break;
        case PC_IEXTB:
            if (PROCESSOR_FLAGS & 0x8000000) {
                emitpcodebefore(pc, PC_SXTB, REG(0), 2, REG(1));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_MOV, reg, 3, REG(1), 24);
                emitpcodebefore(pc, PC_MOV, REG(0), 7, reg, 24);
            }
            break;
        case PC_IEXTBU:
            if (PROCESSOR_FLAGS & 0x8000000) {
                emitpcodebefore(pc, PC_UXTB, REG(0), 2, REG(1));
            } else {
                emitpcodebefore(pc, PC_AND, REG(0), REG(1), 1, 0xFF);
            }
            break;
        case PC_IEXTH:
            if (PROCESSOR_FLAGS & 0x8000000) {
                emitpcodebefore(pc, PC_SXTH, REG(0), 2, REG(1));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_MOV, reg, 3, REG(1), 16);
                emitpcodebefore(pc, PC_MOV, REG(0), 7, reg, 16);
            }
            break;
        case PC_IEXTHU:
            if (PROCESSOR_FLAGS & 0x8000000) {
                emitpcodebefore(pc, PC_UXTH, REG(0), 2, REG(1));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_MOV, reg, 3, REG(1), 16);
                emitpcodebefore(pc, PC_MOV, REG(0), 5, reg, 16);
            }
            break;
        case PC_ILDA:
            expand_lda(pc);
            break;
        case PC_ILDB:
            op = (pc->flags & PC_SIGNED) ? PC_LDRSB : PC_LDRB;
            expand_mem(pc, op);
            b137_func_00591280(pc->prevPCode);
            break;
        case PC_ILDBD:
            if (pc->flags & PC_SIGNED) {
                expand_memd(pc, PC_LDRSB, 0xFF);
            } else {
                expand_memd(pc, PC_LDRB, 0xFFF);
            }
            b137_func_00591280(pc->prevPCode);
            break;
        case PC_ILDBX:
            op = (pc->flags & PC_SIGNED) ? PC_LDRSB : PC_LDRB;
            p = emitpcodebefore(pc, op, REG(0), 0xD, REG(1), REG(2));
            b137_func_005015A0(pc, p);
            b137_func_00591280(p);
            break;
        case PC_LLDD:
            expand_mem(pc, PC_LDRD);
            break;
        case PC_LLDDD:
            expand_memd(pc, PC_LDRD, 0xFF);
            break;
        case PC_LLDDX:
            p = emitpcodebefore(pc, PC_LDRD, REG(0), REG(1), 0xD, REG(2), REG(3));
            b137_func_005015A0(pc, p);
            break;
        case PC_ILDC:
            expand_ldc(pc);
            break;
        case PC_ILDH:
            op = (pc->flags & PC_SIGNED) ? PC_LDRSH : PC_LDRH;
            expand_mem(pc, op);
            break;
        case PC_ILDHD:
            op = (pc->flags & PC_SIGNED) ? PC_LDRSH : PC_LDRH;
            expand_memd(pc, op, 0xFF);
            break;
        case PC_ILDHX:
            op = (pc->flags & PC_SIGNED) ? PC_LDRSH : PC_LDRH;
            p = emitpcodebefore(pc, op, REG(0), 0xD, REG(1), REG(2));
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
                p = emitpcodebefore(pc, PC_LDR, last, 0xC, REG(0), 0, 0);
            } else {
                p = emitpcodebefore(pc, PC_LDMIA_4, REG(0), mask);
            }
            b137_func_005015A0(pc, p);
            break;
        case PC_ILDMU:
            p = emitpcodebefore(pc, PC_LDMIA_2, REG(0), IMM(1));
            b137_func_005015A0(pc, p);
            break;
        case PC_ILDW:
            expand_mem(pc, PC_LDR);
            break;
        case PC_ILDWD:
            expand_memd(pc, PC_LDR, 0xFFF);
            break;
        case PC_ILDWS:
            p = emitpcodebefore(pc, PC_LDR, REG(0), 0xF, REG(1), REG(2), 2);
            b137_func_005015A0(pc, p);
            break;
        case PC_ILDWX:
            p = emitpcodebefore(pc, PC_LDR, REG(0), 0xD, REG(1), REG(2));
            b137_func_005015A0(pc, p);
            break;
        case PC_IMUL:
            // before ARMv6, mul's destination may not be its first operand
            if (PROCESSOR_FLAGS & 0x8000000) {
                emitpcodebefore(pc, PC_MUL, REG(0), REG(1), REG(2));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_MUL, reg, REG(1), REG(2));
                emitpcodebefore(pc, PC__MOV, REG(0), reg);
            }
            break;
        case PC_IMUL16_2:
            expand_imuli(pc, PC_IMUL16);
            break;
        case PC_IMULI:
            expand_imuli(pc, PC_IMUL);
            break;
        case PC_INEG:
            emitpcodebefore(pc, PC_RSB, REG(0), REG(1), 1, 0);
            break;
        case PC_INOT:
            emitpcodebefore(pc, PC_MVN, REG(0), 2, REG(1));
            break;
        case PC_IOR:
            emitpcodebefore(pc, PC_ORR, REG(0), REG(1), 2, REG(2));
            break;
        case PC_IORI:
            if (is_rotated_imm8(IMM(2))) {
                emitpcodebefore(pc, PC_ORR, REG(0), REG(1), 1, IMM(2));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ILDC, reg, IMM(2));
                emitpcodebefore(pc, PC_IOR, REG(0), REG(1), reg);
            }
            break;
        case PC_IREMI:
            expand_iremi(pc);
            break;
        case PC_IREMUI:
            expand_iremui(pc);
            break;
        case PC_IRSUBI:
            if (is_rotated_imm8(IMM(2))) {
                emitpcodebefore(pc, PC_RSB, REG(0), REG(1), 1, IMM(2));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ILDC, reg, IMM(2));
                emitpcodebefore(pc, PC_ISUB, REG(0), reg, REG(1));
            }
            break;
        case PC_ISHL:
            emitpcodebefore(pc, PC_MOV, REG(0), 4, REG(1), REG(2));
            break;
        case PC_ISHLI:
            emitpcodebefore(pc, PC_MOV, REG(0), 3, REG(1), IMM(2));
            break;
        case PC_ISHR:
            emitpcodebefore(pc, PC_MOV, REG(0), 6, REG(1), REG(2));
            break;
        case PC_ISHRI:
            emitpcodebefore(pc, PC_MOV, REG(0), 5, REG(1), IMM(2));
            break;
        case PC_ISHRA:
            emitpcodebefore(pc, PC_MOV, REG(0), 8, REG(1), REG(2));
            break;
        case PC_ISHRAI:
            emitpcodebefore(pc, PC_MOV, REG(0), 7, REG(1), IMM(2));
            break;
        case PC_ISTB:
            expand_mem(pc, PC_STRB);
            b137_func_00591280(pc->prevPCode);
            break;
        case PC_ISTBD:
            expand_memd(pc, PC_STRB, 0xFFF);
            b137_func_00591280(pc->prevPCode);
            break;
        case PC_ISTBX:
            p = emitpcodebefore(pc, PC_STRB, REG(0), 0xD, REG(1), REG(2));
            b137_func_005015A0(pc, p);
            b137_func_00591280(p);
            break;
        case PC_ISTH:
            expand_mem(pc, PC_STRH);
            break;
        case PC_ISTHD:
            expand_memd(pc, PC_STRH, 0xFF);
            break;
        case PC_ISTHX:
            p = emitpcodebefore(pc, PC_STRH, REG(0), 0xD, REG(1), REG(2));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISTM:
            p = emitpcodebefore(pc, PC_STMIA_4, REG(0), IMM(1));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISTMU:
            p = emitpcodebefore(pc, PC_STMIA_2, REG(0), IMM(1));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISTW:
            expand_mem(pc, PC_STR);
            break;
        case PC_ISTWD:
            expand_memd(pc, PC_STR, 0xFFF);
            break;
        case PC_ISTWS:
            p = emitpcodebefore(pc, PC_STR, REG(0), 0xF, REG(1), REG(2), 2);
            b137_func_005015A0(pc, p);
            break;
        case PC_ISTWX:
            p = emitpcodebefore(pc, PC_STR, REG(0), 0xD, REG(1), REG(2));
            b137_func_005015A0(pc, p);
            break;
        case PC_ISUB:
            if (pc->flags & PC_VEC16) {
                if (pc->flags & PC_SIGNED) {
                    emitpcodebefore(pc, PC_SSUB16, REG(0), REG(1), REG(2));
                } else {
                    emitpcodebefore(pc, PC_USUB16, REG(0), REG(1), REG(2));
                }
            } else if (pc->flags & PC_VEC8) {
                if (pc->flags & PC_SIGNED) {
                    emitpcodebefore(pc, PC_SSUB8, REG(0), REG(1), REG(2));
                } else {
                    emitpcodebefore(pc, PC_USUB8, REG(0), REG(1), REG(2));
                }
            } else {
                emitpcodebefore(pc, PC_SUB, REG(0), REG(1), 2, REG(2));
            }
            break;
        case PC_ISUBI:
            if (is_rotated_imm8(IMM(2))) {
                emitpcodebefore(pc, PC_SUB, REG(0), REG(1), 1, IMM(2));
            } else if (is_rotated_imm8(-IMM(2))) {
                emitpcodebefore(pc, PC_ADD, REG(0), REG(1), 1, -IMM(2));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ILDC, reg, IMM(2));
                emitpcodebefore(pc, PC_ISUB, REG(0), REG(1), reg);
            }
            break;
        case PC_IXOR:
            emitpcodebefore(pc, PC_EOR, REG(0), REG(1), 2, REG(2));
            break;
        case PC_IXORI:
            if (is_rotated_imm8(IMM(2))) {
                emitpcodebefore(pc, PC_EOR, REG(0), REG(1), 1, IMM(2));
            } else {
                reg = ALLOC_REG();
                emitpcodebefore(pc, PC_ILDC, reg, IMM(2));
                emitpcodebefore(pc, PC_IXOR, REG(0), REG(1), reg);
            }
            break;
        case PC_LADD:
            p = emitpcodebefore(pc, PC_ADDS, REG(1), REG(3), 2, REG(5));
            SETS_CC(p);
            emitpcodebefore(pc, PC_ADC, REG(0), REG(2), 2, REG(4));
            break;
        case PC_LADDI:
            expand_long_imm(pc, PC_LADD);
            break;
        case PC_LAND:
            emitpcodebefore(pc, PC_AND, REG(0), REG(2), 2, REG(4));
            emitpcodebefore(pc, PC_AND, REG(1), REG(3), 2, REG(5));
            break;
        case PC_LANDI:
            expand_long_imm(pc, PC_LAND);
            break;
        case PC_LBCOND:
            expand_lbcond(pc);
            break;
        case PC_LBCONDI:
            expand_lbcondi(pc);
            break;
        case PC_LEXTW:
            emitpcodebefore(pc, PC__MOV, REG(1), REG(2));
            emitpcodebefore(pc, PC_MOV, REG(0), 7, REG(2), 31);
            break;
        case PC_LEXTWU:
            emitpcodebefore(pc, PC__MOV, REG(1), REG(2));
            emitpcodebefore(pc, PC_MOV, REG(0), 1, 0);
            break;
        case PC_LMUL:
            expand_lmul(pc);
            break;
        case PC_LMULI:
            expand_long_imm(pc, PC_LMUL);
            break;
        case PC_LNEG:
            p = emitpcodebefore(pc, PC_RSBS, REG(1), REG(3), 1, 0);
            SETS_CC(p);
            emitpcodebefore(pc, PC_RSC, REG(0), REG(2), 1, 0);
            break;
        case PC_LNOT:
            emitpcodebefore(pc, PC_MVN, REG(0), 2, REG(2));
            emitpcodebefore(pc, PC_MVN, REG(1), 2, REG(3));
            break;
        case PC_LOR:
            emitpcodebefore(pc, PC_ORR, REG(0), REG(2), 2, REG(4));
            emitpcodebefore(pc, PC_ORR, REG(1), REG(3), 2, REG(5));
            break;
        case PC_LORI:
            expand_long_imm(pc, PC_LOR);
            break;
        case PC_LSHL:
            expand_lshl(pc);
            break;
        case PC_LSHLI:
            expand_lshli(pc);
            break;
        case PC_LSHR:
            expand_lshr(pc);
            break;
        case PC_LSHRI:
            expand_lshri(pc);
            break;
        case PC_LSHRA:
            expand_lshra(pc);
            break;
        case PC_LSHRAI:
            expand_lshrai(pc);
            break;
        case PC_LSUB:
            p = emitpcodebefore(pc, PC_SUBS, REG(1), REG(3), 2, REG(5));
            SETS_CC(p);
            emitpcodebefore(pc, PC_SBC, REG(0), REG(2), 2, REG(4));
            break;
        case PC_LSUBI:
            expand_long_imm(pc, PC_LSUB);
            break;
        case PC_LXOR:
            emitpcodebefore(pc, PC_EOR, REG(0), REG(2), 2, REG(4));
            emitpcodebefore(pc, PC_EOR, REG(1), REG(3), 2, REG(5));
            break;
        case PC_LXORI:
            expand_long_imm(pc, PC_LXOR);
            break;
        case PC_NOP:
            emitpcodebefore(pc, PC_NOP_2);
            break;
        case PC_SWITCH:
            // add pc, pc, rn lsl #2 into the table of branches after the nop
            emitpcodebefore(pc, PC_ADD, 15, 15, 3, REG(0), 2);
            emitpcodebefore(pc, PC_NOP_2);
            break;
        case PC_LMUL32:
            if (pc->flags & PC_SIGNED) {
                emitpcodebefore(pc, PC_SMULL, REG(1), REG(0), REG(2), REG(3));
            } else {
                emitpcodebefore(pc, PC_UMULL, REG(1), REG(0), REG(2), REG(3));
            }
            break;
        case PC_LMLA:
            if (pc->flags & PC_SIGNED) {
                emitpcodebefore(pc, PC_SMLAL, REG(1), REG(0), REG(2), REG(3));
            } else {
                emitpcodebefore(pc, PC_UMLAL, REG(1), REG(0), REG(2), REG(3));
            }
            break;
        case PC_IMUL16:
            if (!(PROCESSOR_FLAGS & 0x20000000)) {
                CError_Internal("PCodeExpandARM.c", 1392);
            }
            emitpcodebefore(pc, PC_SMULBB, REG(0), REG(1), REG(2));
            break;
        case PC_IPACKINTVEC:
            if (pc->flags & PC_VEC16) {
                emitpcodebefore(pc, PC_ORR, REG(0), REG(1), 3, REG(1), 16);
            } else if (pc->flags & PC_VEC8) {
                emitpcodebefore(pc, PC_ORR, REG(0), REG(1), 3, REG(1), 8);
                emitpcodebefore(pc, PC_ORR, REG(0), REG(0), 3, REG(0), 16);
            } else {
                CError_Internal("PCodeExpandARM.c", 1409);
            }
            break;
        default:
            if (pc->flags & 0x1000) {
                CError_Internal("PCodeExpandARM.c", 1412);
            }
            return;
    }
    deletepcode(pc);
}

// 0x5111A0: every generic instruction (flag 0x1000) into ARM ones, each block from its end, so
// that the walk also expands what an expansion emits before the instruction
void PCodeExpandARM(void) {
    PCodeBlock* block;
    PCode* pc;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->pcodeCount) {
            for (pc = block->lastPCode; pc; pc = pc->prevPCode) {
                if (pc->flags & 0x1000) {
                    expand_pcode(pc);
                }
            }
        }
    }
}
