// mwccarm b137's DivideOpt.c (0x58F4F0..0x590700): division and remainder by a constant.
//
// The expansion of iDIVI, iDIVUI, iREMI and iREMUI (PCodeExpandARM.c, PCodeExpandThumb.c) handles a
// power of two itself and calls the entries here for any other constant. They emit before the
// instruction (which the caller then deletes) and return whether they did:
//   - 0 is left alone (false), 1 and -1 are a copy, a negation or a zero;
//   - a power of two (only reached for 1 and -1 from the expansions) is a shift sequence;
//   - otherwise, unless optimizing for size, the dividend is multiplied by a magic number (the
//     algorithms of Hacker's Delight, 10-1 and 10-2: DIVbyCnst.c) and the high word shifted; a
//     remainder is the dividend less the quotient times the constant.
// copts.thumb selects the Thumb variants. Those of a constant that is not a power of two are an
// internal error in b137 (lines 168, 284 and 362), as are a few operand lists below.
#include "arm/PCode.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"

extern SInt32 used_virtual_registers[RegClassMax];
#define ALLOC_REG() (used_virtual_registers[0]++)

typedef struct SMagic {
    SInt32 magic;
    SInt32 shift;
} SMagic;

typedef struct UMagic {
    UInt32 magic;
    SInt32 add; // the magic number needs 33 bits: add the dividend back
    SInt32 shift;
} UMagic;

extern SMagic b137_func_00599780(SInt32 d); // DIVbyCnst.c: signed magic number
extern UMagic b137_func_00599860(UInt32 d); // DIVbyCnst.c: unsigned magic number
extern int ispowerof2(SInt32 value);

#define EMIT(args) insertpcodebefore(pc, makepcode args)

// 0x58F4F0: dst = src / value, signed, ARM: smull, the high word corrected and shifted, plus 1 if
// negative
static int arm_sdiv_magic(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    SMagic mag;
    SInt32 mreg;
    SInt32 reg;

    mag = b137_func_00599780(value);
    if (src == dst) {
        reg = ALLOC_REG();
        EMIT((PC_MOV, reg, 2, src));
        src = reg;
    }
    EMIT((PC_LDCONST, mreg = ALLOC_REG(), mag.magic));
    EMIT((PC_SMULL, ALLOC_REG(), dst, mreg, src));
    if (value > 0 && mag.magic < 0) {
        EMIT((PC_ADD, dst, src, 2, dst));
    } else if (value < 0 && mag.magic > 0) {
        EMIT((PC_SUB, dst, src, 2, dst));
    }
    if (mag.shift) {
        EMIT((PC_MOV, dst, 7, dst, mag.shift));
    }
    if (value > 0) {
        EMIT((PC_MOV, reg = ALLOC_REG(), 5, src, 31));
        EMIT((PC_ADD, dst, reg, 2, dst));
    } else {
        EMIT((PC_MOV, reg = ALLOC_REG(), 5, dst, 31));
        EMIT((PC_ADD, dst, dst, 2, reg));
    }
    return 1;
}

// 0x58F6D0: the same in Thumb (mul takes two operands: b137 passes four)
static int thumb_sdiv_magic(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    SMagic mag;
    SInt32 mreg;
    SInt32 reg;

    mag = b137_func_00599780(value);
    if (src == dst) {
        reg = ALLOC_REG();
        EMIT((PC_T_MOV, reg, src));
        src = reg;
    }
    EMIT((PC_T_LDCONST, mreg = ALLOC_REG(), mag.magic));
    EMIT((PC_T_MUL, ALLOC_REG(), dst, mreg, src));
    if (value > 0 && mag.magic < 0) {
        EMIT((PC_T_ADD_3, dst, src, dst));
    } else if (value < 0 && mag.magic > 0) {
        EMIT((PC_T_SUB_3, dst, src, dst));
    }
    if (mag.shift) {
        EMIT((PC_T_ASR, dst, dst, mag.shift));
    }
    if (value > 0) {
        EMIT((PC_T_LSR, reg = ALLOC_REG(), src, 31));
        EMIT((PC_T_ADD_3, dst, reg, dst));
    } else {
        EMIT((PC_T_LSR, reg = ALLOC_REG(), dst, 31));
        EMIT((PC_T_ADD_3, dst, dst, reg));
    }
    return 1;
}

// 0x58F8B0: dst = src / value, unsigned, ARM: umull and a shift of the high word; a 33-bit magic
// number adds half the difference back
static int arm_udiv_magic(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    UMagic magu = b137_func_00599860((UInt32)value);
    SInt32 mreg;
    SInt32 reg;

    if (src == dst) {
        reg = ALLOC_REG();
        EMIT((PC_MOV, reg, 2, src));
        src = reg;
    }
    EMIT((PC_LDCONST, mreg = ALLOC_REG(), magu.magic));
    EMIT((PC_UMULL, ALLOC_REG(), dst, src, mreg));
    if (!magu.add) {
        if (magu.shift) {
            EMIT((PC_MOV, dst, 5, dst, magu.shift));
        }
    } else {
        EMIT((PC_SUB, reg = ALLOC_REG(), src, 2, dst));
        EMIT((PC_ADD, dst, dst, 5, reg, 1));
        if (magu.shift - 1) {
            EMIT((PC_MOV, dst, 5, dst, magu.shift - 1));
        }
    }
    return 1;
}

// 0x58FA00: the same in Thumb (an internal error first; lsl where arm_udiv_magic shifts right)
static int thumb_udiv_magic(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    UMagic magu = b137_func_00599860((UInt32)value);
    SInt32 mreg;
    SInt32 reg;

    CError_Internal("DivideOpt.c", 168);
    if (src == dst) {
        reg = ALLOC_REG();
        EMIT((PC_T_MOV, reg, src));
        src = reg;
    }
    EMIT((PC_T_LDCONST, mreg = ALLOC_REG(), magu.magic));
    EMIT((PC_T_MUL, ALLOC_REG(), dst, src, mreg));
    if (!magu.add) {
        if (magu.shift) {
            EMIT((PC_T_LSR, dst, dst, magu.shift));
        }
    } else {
        EMIT((PC_T_SUB_3, reg = ALLOC_REG(), src, dst));
        EMIT((PC_T_LSL, reg, reg, 1));
        EMIT((PC_T_ADD_3, dst, dst, reg));
        if (magu.shift - 1) {
            EMIT((PC_T_LSL, dst, dst, magu.shift - 1));
        }
    }
    return 1;
}

// 0x58FD80: dst = src / value, signed, Thumb
static Boolean thumb_sdiv(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    int n;

    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC_T_MOV, dst, src));
        return 1;
    }
    if (value == -1) {
        EMIT((PC_T_NEG, dst, src));
        return 1;
    }
    if (!copts.optimizesize && ((n = ispowerof2(value)) || (n = ispowerof2(-value)))) {
        if (src == dst) {
            EMIT((PC_T_MOV, src = ALLOC_REG(), dst));
        } else {
            EMIT((PC_T_MOV, dst, src));
        }
        if (n > 1) {
            EMIT((PC_T_ASR, dst, dst, n - 1));
        }
        EMIT((PC_T_LSR, dst, dst, 32 - n));
        EMIT((PC_T_ADD_3, dst, src, dst));
        EMIT((PC_T_ASR, dst, dst, n));
        if (value < 0) {
            EMIT((PC_T_NEG, dst, dst));
        }
        return 1;
    }
    CError_Internal("DivideOpt.c", 284);
    if (!copts.optimizesize && thumb_sdiv_magic(pc, value, src, dst)) {
        return 1;
    }
    return 0;
}

// 0x58FB80: dst = src / value, signed (b137 gives mov two operands of three for 1 and +-2^n)
Boolean b137_func_0058FB80(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    int n;

    if (copts.thumb) {
        return thumb_sdiv(pc, value, src, dst);
    }
    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC_MOV, dst, src));
        return 1;
    }
    if (value == -1) {
        EMIT((PC_RSB, dst, src, 1, 0));
        return 1;
    }
    if (!copts.optimizesize && ((n = ispowerof2(value)) || (n = ispowerof2(-value)))) {
        if (src == dst) {
            EMIT((PC_MOV, src = ALLOC_REG(), dst));
        } else {
            EMIT((PC_MOV, dst, src));
        }
        if (n > 1) {
            EMIT((PC_MOV, dst, 7, dst, n - 1));
        }
        EMIT((PC_MOV, dst, 5, dst, 32 - n));
        EMIT((PC_ADD, dst, src, 2, dst));
        EMIT((PC_MOV, dst, 7, dst, n));
        if (value < 0) {
            EMIT((PC_RSB, dst, dst, 1, 0));
        }
        return 1;
    }
    if (!copts.optimizesize && arm_sdiv_magic(pc, value, src, dst)) {
        return 1;
    }
    return 0;
}

// 0x590060: dst = src / value, unsigned, Thumb
static Boolean thumb_udiv(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    int n;

    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC_T_MOV, dst, src));
        return 1;
    }
    if ((n = ispowerof2(value))) {
        if (src != dst) {
            EMIT((PC_T_MOV, dst, src));
        }
        EMIT((PC_T_LSR, dst, dst, n));
        return 1;
    }
    CError_Internal("DivideOpt.c", 362);
    if (!copts.optimizesize && thumb_udiv_magic(pc, value, src, dst)) {
        return 1;
    }
    return 0;
}

// 0x58FF70: dst = src / value, unsigned
Boolean b137_func_0058FF70(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    int n;

    if (copts.thumb) {
        return thumb_udiv(pc, value, src, dst);
    }
    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC__MOV, dst, src));
        return 1;
    }
    if ((n = ispowerof2(value))) {
        if (src != dst) {
            EMIT((PC__MOV, dst, src));
        }
        EMIT((PC_MOV, dst, 5, dst, n));
        return 1;
    }
    if (!copts.optimizesize && arm_udiv_magic(pc, value, src, dst)) {
        return 1;
    }
    return 0;
}

// 0x5902D0: dst = src % value, signed, Thumb
static Boolean thumb_srem(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    SInt32 reg;

    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC_T_LDCONST, dst, 0));
        return 1;
    }
    if (value == -1) {
        EMIT((PC_T_LDCONST, dst, 0));
        return 1;
    }
    if (!copts.optimizesize) {
        if (src == dst) {
            reg = ALLOC_REG();
            EMIT((PC_T_MOV, reg, src));
            src = reg;
        }
        if (thumb_sdiv_magic(pc, value, src, dst)) {
            EMIT((PC_T_LDCONST, reg = ALLOC_REG(), value));
            EMIT((PC_T_MUL, reg, dst));
            EMIT((PC_T_SUB_3, dst, src, reg));
            return 1;
        }
    }
    return 0;
}

// 0x590140: dst = src % value, signed
Boolean b137_func_00590140(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    SInt32 reg;
    SInt32 lo;
#if MWCCPSP_NATIVE
    SInt32 hi;
#endif

    if (copts.thumb) {
        return thumb_srem(pc, value, src, dst);
    }
    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC_LDCONST, dst, 0));
        return 1;
    }
    if (value == -1) {
        EMIT((PC_LDCONST, dst, 0));
        return 1;
    }
    if (!copts.optimizesize) {
        if (src == dst) {
            reg = ALLOC_REG();
            EMIT((PC_MOV, reg, 2, src));
            src = reg;
        }
        if (arm_sdiv_magic(pc, value, src, dst)) {
            EMIT((PC_LDCONST, reg = ALLOC_REG(), value));
#if MWCCPSP_NATIVE // b137's compiler evaluates the arguments right to left: the high word first
            hi = ALLOC_REG();
            lo = ALLOC_REG();
            EMIT((PC_SMULL, lo, hi, reg, dst));
#else
            EMIT((PC_SMULL, lo = ALLOC_REG(), ALLOC_REG(), reg, dst));
#endif
            EMIT((PC_SUB, dst, src, 2, lo));
            return 1;
        }
    }
    return 0;
}

// 0x5905B0: dst = src % value, unsigned, Thumb
static Boolean thumb_urem(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    SInt32 reg;

    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC_T_LDCONST, dst, 0));
        return 1;
    }
    if (ispowerof2(value)) {
        EMIT((PC_IANDI, dst, src, value));
        return 1;
    }
    if (!copts.optimizesize) {
        if (src == dst) {
            reg = ALLOC_REG();
            EMIT((PC_T_MOV, reg, src));
            src = reg;
        }
        if (thumb_udiv_magic(pc, value, src, dst)) {
            EMIT((PC_T_LDCONST, reg = ALLOC_REG(), value));
            EMIT((PC_T_MUL, reg, dst));
            EMIT((PC_T_SUB_3, dst, src, reg));
            return 1;
        }
    }
    return 0;
}

// 0x590420: dst = src % value, unsigned (b137 ands a power of two with itself, not value - 1)
Boolean b137_func_00590420(PCode* pc, SInt32 value, SInt32 src, SInt32 dst) {
    SInt32 reg;
    SInt32 lo;
#if MWCCPSP_NATIVE
    SInt32 hi;
#endif

    if (copts.thumb) {
        return thumb_urem(pc, value, src, dst);
    }
    if (value == 0) {
        return 0;
    }
    if (value == 1) {
        EMIT((PC_LDCONST, dst, 0));
        return 1;
    }
    if (ispowerof2(value)) {
        EMIT((PC_IANDI, dst, src, value));
        return 1;
    }
    if (!copts.optimizesize) {
        if (src == dst) {
            reg = ALLOC_REG();
            EMIT((PC_MOV, reg, 2, src));
            src = reg;
        }
        if (arm_udiv_magic(pc, value, src, dst)) {
            EMIT((PC_LDCONST, reg = ALLOC_REG(), value));
#if MWCCPSP_NATIVE // b137's compiler evaluates the arguments right to left: the high word first
            hi = ALLOC_REG();
            lo = ALLOC_REG();
            EMIT((PC_UMULL, lo, hi, reg, dst));
#else
            EMIT((PC_UMULL, lo = ALLOC_REG(), ALLOC_REG(), reg, dst));
#endif
            EMIT((PC_SUB, dst, src, 2, lo));
            return 1;
        }
    }
    return 0;
}
