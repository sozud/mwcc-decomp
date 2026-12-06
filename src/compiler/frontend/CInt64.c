#include "compiler/mwcc_core.h"
#if OLD_IS(OLD_233)
#undef MWCCPSP
#undef MWCCPS2
#define MWCCPSP 0
#define MWCCPS2 0
// 2.3.3 has 64-bit integers (CInt64_Or 0x4B6B60 takes two 8-byte values,
// returns edx:eax): its CInt64 is the GameCube tree's two-word one, so this
// unit is this file's generic paths, plus the helpers below that 2.3.3 calls
// as real functions.
#elif MWCC_OLD
#undef MWCCPSP
#undef MWCCPS2
#define MWCCPSP 1
#define MWCCPS2 1
// b69 (2.4.5, PS2) has 128-bit integers like b210 (__int128, ENode's
// 16-byte value at +0x18): its CInt64 is the 3.0.1 tree's four-word one, so
// this unit is that tree's CInt64.c (tools/mwccpsp, its PS2 paths).
#endif
#include "compiler/CInt64.h"
#include <string.h>
#ifndef __MWERKS__
#include "x87.h"
#endif

#if MWCC_ARM
// b137: initialized globals (cint64_negone and cint64_one in .data, cint64_zero in .bss)
CInt64 cint64_negone = {0xFFFFFFFF, 0xFFFFFFFF};
CInt64 cint64_zero;
CInt64 cint64_one = {0, 1};
CInt64 cint64_max = {0x7FFFFFFF, 0xFFFFFFFF};
CInt64 cint64_min = {0x80000000, 0};
#elif MWCCPSP
// 3.0.1: plain globals that CInt64_Init sets up (0x4584E0)
CInt64 cint64_negone;
CInt64 cint64_zero;
CInt64 cint64_one;
CInt64 cint64_max;
CInt64 cint64_min;
#else
const CInt64 cint64_negone = {0xFFFFFFFF, 0xFFFFFFFF};
const CInt64 cint64_zero = {0, 0};
const CInt64 cint64_one = {0, 1};
const CInt64 cint64_max = {0x7FFFFFFF, 0xFFFFFFFF};
const CInt64 cint64_min = {0x80000000, 0};
#endif

#if MWCC_ARM
// b137: the rest is the GameCube tree's CInt64.c (an empty CInt64_Init, every operation a
// function of its own), not 3.0.1 PSP's
#undef MWCCPSP
#define MWCCPSP 0
#endif

#if OLD_IS(OLD_233)
// 2.3.3: real functions (one copy each, called; the GC header's inline bodies)
void CInt64_SetLong(CInt64* pN, SInt32 n) {
    pN->lo = n;
    pN->hi = (n < 0) ? 0xFFFFFFFF : 0;
}
void CInt64_SetULong(CInt64* pN, UInt32 n) {
    pN->lo = n;
    pN->hi = 0;
}
Boolean CInt64_IsZero(CInt64* n) {
    return n->hi == 0 && n->lo == 0;
}
Boolean CInt64_IsOne(CInt64* n) {
    return n->hi == 0 && n->lo == 1;
}
#endif

#define SHIFT_LEFT_ONE(a, b) \
    do { \
        a <<= 1; \
        if (b & 0x80000000) { \
            a |= 1; \
        } \
        b <<= 1; \
    } while (0)

#if MWCCPS2
void CInt64_Init(void) {
#if MWCC_OLD
    int i;

#endif
    cint64_one.lo = 1;
#if MWCC_OLD
    for (i = 0; i < 4; i++) {
        ((UInt32*)&cint64_negone)[i] = 0xFFFFFFFF;
        ((UInt32*)&cint64_max)[i] = 0xFFFFFFFF;
    }
#else
    cint64_negone.hi = 0xFFFFFFFF;
    cint64_max.hi = 0xFFFFFFFF;
    cint64_negone.mid[0] = 0xFFFFFFFF;
    cint64_max.mid[0] = 0xFFFFFFFF;
    cint64_negone.mid[1] = 0xFFFFFFFF;
    cint64_max.mid[1] = 0xFFFFFFFF;
    cint64_negone.lo = 0xFFFFFFFF;
    cint64_max.lo = 0xFFFFFFFF;
#endif
    cint64_max.hi = 0x7FFFFFFF;
    cint64_min.hi = 0x80000000;
}
#elif MWCCPSP
void CInt64_Init(void) {
    cint64_one.lo = 1;
    cint64_negone.hi = 0xFFFFFFFF;
    cint64_max.hi = 0xFFFFFFFF;
    cint64_negone.lo = 0xFFFFFFFF;
    cint64_max.lo = 0xFFFFFFFF;
    cint64_max.hi = 0x7FFFFFFF;
    cint64_min.hi = 0x80000000;
}
#else
void CInt64_Init(void) {}
#endif
#if MWCCPSP

#endif
#if MWCCPSP
// 3.0.1's word-by-word operations; one unit with the rest, as in the exe, so
// they inline into the functions below
#include "../../psp/CInt64.inc"
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Not(CInt64 input) {
    CInt64 output;

    CInt64_SetLong(&output, CInt64_IsZero(&input));

    return output;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Inv(CInt64 input) {
    CInt64 output;
    output.hi = ~input.hi;
    output.lo = ~input.lo;
    return output;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Add(CInt64 lhs, CInt64 rhs) {
    if (lhs.lo & 0x80000000) {
        if (rhs.lo & 0x80000000) {
            lhs.lo += rhs.lo;
            lhs.hi += 1;
        } else {
            lhs.lo += rhs.lo;
            if (!(lhs.lo & 0x80000000)) {
                lhs.hi += 1;
            }
        }
    } else {
        if (rhs.lo & 0x80000000) {
            lhs.lo += rhs.lo;
            if (!(lhs.lo & 0x80000000)) {
                lhs.hi += 1;
            }
        } else {
            lhs.lo += rhs.lo;
        }
    }
    lhs.hi += rhs.hi;
    return lhs;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Neg(CInt64 input) {
    CInt64 result;
    result = CInt64_Add(CInt64_Inv(input), cint64_one);
    return result;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Sub(CInt64 lhs, CInt64 rhs) {
    lhs = CInt64_Add(lhs, CInt64_Neg(rhs));
    return lhs;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_MulU(CInt64 lhs, CInt64 rhs) {
    CInt64 result;
    CInt64 work1;
    UInt32 bbbb;
    UInt32 cccc;
    UInt32 dddd;
    SInt32 aaaa;
    UInt32 eeee;

    aaaa = rhs.lo;
#if MWCC_ARM
    CInt64_SetLong(&result, 0);
#else
    result.lo = 0;
    result.hi = 0;
#endif
    bbbb = lhs.lo;
    cccc = rhs.hi;

    for (dddd = aaaa; bbbb != 0; dddd <<= 1, bbbb >>= 1) {
        if (bbbb & 1) {
            work1.hi = cccc;
            work1.lo = dddd;
            result = CInt64_Add(result, work1);
        }
        cccc <<= 1;
        if (dddd & 0x80000000) {
            cccc |= 1;
        }
    }

    eeee = lhs.hi;
    while (eeee != 0 && aaaa != 0) {
        if (eeee & 1) {
            result.hi += aaaa;
        }
        aaaa <<= 1;
        eeee >>= 1;
    }

    return result;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Mul(CInt64 lhs, CInt64 rhs) {
    if (CInt64_IsNegative(&rhs)) {
        if (CInt64_IsNegative(&lhs)) {
            return CInt64_MulU(CInt64_Neg(lhs), CInt64_Neg(rhs));
        }
        return CInt64_Neg(CInt64_MulU(lhs, CInt64_Neg(rhs)));
    }
    if (CInt64_IsNegative(&lhs)) {
        return CInt64_Neg(CInt64_MulU(CInt64_Neg(lhs), rhs));
    }
    return CInt64_MulU(lhs, rhs);
}
#endif

#if MWCCPS2
static inline int ucompare_values(const CInt64* lhs, const CInt64* rhs) {
    int i;

    for (i = 0; i < CINT64_WORDS; i++) {
        if (W(*lhs, i) != W(*rhs, i)) {
            return (W(*lhs, i) < W(*rhs, i)) ? -1 : 1;
        }
    }
    return 0;
}

// b210: 128-bit shift-and-subtract (subtracting adds the negated divisor),
// with a shortcut when both operands fit in 32 bits
void CInt64_DivMod(const CInt64* lhs, const CInt64* rhs, CInt64* pDiv, CInt64* pMod) {
    CInt64 work;
    CInt64 left;
    CInt64 out;
    CInt64 negrhs;
    int counter;
#if !MWCC_OLD
    int i;
    int j;
#endif
    int k;
#if MWCC_OLD
    int j;
    int i;
#else
    int carry;
#endif

    if (iszero((CInt64*)rhs)) {
        return;
    }

#if MWCC_OLD
    for (counter = 0; counter < CINT64_WORDS - 1; counter++) {
        if (W(*lhs, counter) || W(*rhs, counter)) {
#else
    for (i = 0; i < CINT64_WORDS - 1; i++) {
        if (W(*lhs, i) || W(*rhs, i)) {
#endif
            break;
        }
    }
#if MWCC_OLD
    if (counter >= CINT64_WORDS - 1) {
#else
    if (i >= CINT64_WORDS - 1) {
#endif
        if (pDiv) {
            CInt64_SetULong(pDiv, W(*lhs, CINT64_WORDS - 1) / W(*rhs, CINT64_WORDS - 1));
        }
        if (pMod) {
            CInt64_SetULong(pMod, W(*lhs, CINT64_WORDS - 1) % W(*rhs, CINT64_WORDS - 1));
        }
        return;
    }

    work = cint64_zero;
    left = *lhs;
    out = cint64_zero;
#if MWCC_OLD
    negrhs = CInt64_Neg(*rhs);
    for (counter = 0; counter < CINT64_WORDS * 32; counter++) {
#else
    negrhs = CInt64_NegInline(*rhs);
    counter = 0;
    do {
#endif
        for (k = 0; k < CINT64_WORDS - 1; k++) {
            W(work, k) <<= 1;
            if (W(work, k + 1) & 0x80000000) {
                W(work, k) |= 1;
            }
        }
        W(work, CINT64_WORDS - 1) <<= 1;
        if (W(left, 0) & 0x80000000) {
            W(work, CINT64_WORDS - 1) |= 1;
        }
        for (j = 0; j < CINT64_WORDS - 1; j++) {
            W(left, j) <<= 1;
            if (W(left, j + 1) & 0x80000000) {
                W(left, j) |= 1;
            }
        }
        W(left, CINT64_WORDS - 1) <<= 1;
        for (i = 0; i < CINT64_WORDS - 1; i++) {
            W(out, i) <<= 1;
            if (W(out, i + 1) & 0x80000000) {
                W(out, i) |= 1;
            }
        }
        W(out, CINT64_WORDS - 1) <<= 1;
#if MWCC_OLD
        if (ucompare(&work, (CInt64*)rhs) >= 0) {
#else
        if (ucompare_values(&work, rhs) >= 0) {
#endif
            W(out, CINT64_WORDS - 1) |= 1;
#if MWCC_OLD
            CInt64_AddWords(&work, &negrhs, 0);
#else
            carry = 0;
            ADD_WORDS(work, negrhs, carry);
#endif
        }
#if MWCC_OLD
    }
#else
    } while (++counter < CINT64_WORDS * 32);
#endif

    if (pDiv) {
        *pDiv = out;
    }
    if (pMod) {
        *pMod = work;
    }
}
#else
void CInt64_DivMod(const CInt64* lhs, const CInt64* rhs, CInt64* pDiv, CInt64* pMod) {
    Boolean bad;
    UInt32 workA;
    UInt32 workB;
    UInt32 leftA;
    UInt32 leftB;
    UInt32 rightA;
    UInt32 rightB;
    UInt32 outA;
    UInt32 outB;
    CInt64 work;
    int counter;

#if MWCC_ARM
    if (CInt64_IsZero((CInt64*)rhs)) {
        return;
    }
#else
    bad = (rhs->hi == 0) && (rhs->lo == 0);
    if (bad) {
        return;
    }
#endif

    workA = 0;
    workB = 0;
    leftA = lhs->hi;
    leftB = lhs->lo;
    rightA = rhs->hi;
    rightB = rhs->lo;
    outA = 0;
    outB = 0;
    counter = 0;

    do {
        workA <<= 1;
        if (workB & 0x80000000) {
            workA |= 1;
        }
        workB <<= 1;
        if (leftA & 0x80000000) {
            workB |= 1;
        }
        leftA <<= 1;
        if (leftB & 0x80000000) {
            leftA |= 1;
        }
        leftB <<= 1;

        outA <<= 1;
        if (outB & 0x80000000) {
            outA |= 1;
        }
        outB <<= 1;

        if (workA <= rightA) {
            if (workA != rightA) {
                continue;
            }
            if (workB < rightB) {
                continue;
            }
        }

        outB |= 1;

        work.hi = workA;
        work.lo = workB;
        work = CInt64_Sub(work, *rhs);
        workA = work.hi;
        workB = work.lo;
    } while (++counter < 64);

    if (pDiv) {
        pDiv->hi = outA;
        pDiv->lo = outB;
    }
    if (pMod) {
        pMod->hi = workA;
        pMod->lo = workB;
    }
}
#endif

#if MWCCPSP
// b210 inlines the negations in Div and Mod
#if MWCCPS2
#define DIVMOD_NEG CInt64_NegInline
#else
#define DIVMOD_NEG CInt64_Neg
#endif

#endif
CInt64 CInt64_Div(CInt64 lhs, CInt64 rhs) {
    CInt64 result;
    if (CInt64_IsNegative(&rhs)) {
#if MWCCPSP
        rhs = DIVMOD_NEG(rhs);
#else
        rhs = CInt64_Neg(rhs);
#endif
        if (CInt64_IsNegative(&lhs)) {
#if MWCCPSP
            lhs = DIVMOD_NEG(lhs);
#else
            lhs = CInt64_Neg(lhs);
#endif
            CInt64_DivMod(&lhs, &rhs, &result, 0);
            return result;
        } else {
            CInt64_DivMod(&lhs, &rhs, &result, 0);
#if MWCCPSP
            return DIVMOD_NEG(result);
#else
            return CInt64_Neg(result);
#endif
        }
    } else {
        if (CInt64_IsNegative(&lhs)) {
#if MWCCPSP
            lhs = DIVMOD_NEG(lhs);
#else
            lhs = CInt64_Neg(lhs);
#endif
            CInt64_DivMod(&lhs, &rhs, &result, 0);
#if MWCCPSP
            return DIVMOD_NEG(result);
#else
            return CInt64_Neg(result);
#endif
        } else {
            CInt64_DivMod(&lhs, &rhs, &result, 0);
            return result;
        }
    }
}

CInt64 CInt64_DivU(CInt64 lhs, CInt64 rhs) {
    CInt64 result;
    CInt64_DivMod(&lhs, &rhs, &result, 0);
    return result;
}

CInt64 CInt64_Mod(CInt64 lhs, CInt64 rhs) {
    CInt64 result;
    if (CInt64_IsNegative(&lhs)) {
#if MWCCPSP
        lhs = DIVMOD_NEG(lhs);
#else
        lhs = CInt64_Neg(lhs);
#endif
        if (CInt64_IsNegative(&rhs)) {
#if MWCCPSP
            rhs = DIVMOD_NEG(rhs);
#else
            rhs = CInt64_Neg(rhs);
#endif
        }
        CInt64_DivMod(&lhs, &rhs, 0, &result);
#if MWCCPSP
        return DIVMOD_NEG(result);
#else
        return CInt64_Neg(result);
#endif
    } else {
        if (CInt64_IsNegative(&rhs)) {
#if MWCCPSP
            rhs = DIVMOD_NEG(rhs);
#else
            rhs = CInt64_Neg(rhs);
#endif
        }
        CInt64_DivMod(&lhs, &rhs, 0, &result);
        return result;
    }
}

CInt64 CInt64_ModU(CInt64 lhs, CInt64 rhs) {
    CInt64 result;
    CInt64_DivMod(&lhs, &rhs, 0, &result);
    return result;
}

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Shl(CInt64 lhs, CInt64 rhs) {
    UInt32 hi;
    UInt32 lo;
    int counter;

    if (rhs.hi == 0 && rhs.lo < 64) {
        hi = lhs.hi;
        lo = lhs.lo;
        for (counter = rhs.lo; counter != 0; --counter) {
            hi <<= 1;
            if (lo & 0x80000000) {
                hi |= 1;
            }
            lo <<= 1;
        }
        lhs.hi = hi;
        lhs.lo = lo;
    } else {
        lhs.hi = 0;
        lhs.lo = 0;
    }
    return lhs;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Shr(CInt64 lhs, CInt64 rhs) {
    SInt32 hi;
    UInt32 lo;
    int counter;

    if (rhs.hi == 0 && rhs.lo < 64) {
        hi = lhs.hi;
        lo = lhs.lo;
        for (counter = rhs.lo; counter != 0; --counter) {
            lo >>= 1;
            if (hi & 1) {
                lo |= 0x80000000;
            }
            hi >>= 1;
        }
        lhs.hi = hi;
        lhs.lo = lo;
    } else {
        if (CInt64_IsNegative(&lhs)) {
            lhs.hi = 0xFFFFFFFF;
            lhs.lo = 0xFFFFFFFF;
        } else {
            lhs.hi = 0;
            lhs.lo = 0;
        }
    }
    return lhs;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_ShrU(CInt64 lhs, CInt64 rhs) {
    UInt32 hi;
    UInt32 lo;
    int counter;

    if (rhs.hi == 0 && rhs.lo < 64) {
        hi = lhs.hi;
        lo = lhs.lo;
        for (counter = rhs.lo; counter != 0; --counter) {
            lo >>= 1;
            if (hi & 1) {
                lo |= 0x80000000;
            }
            hi >>= 1;
        }
        lhs.hi = hi;
        lhs.lo = lo;
    } else {
        lhs.hi = 0;
        lhs.lo = 0;
    }
    return lhs;
}
#endif

int CInt64_UnsignedCompare(const CInt64* lhs, const CInt64* rhs) {
    if (lhs->hi == rhs->hi) {
        if (lhs->lo < rhs->lo) {
            return -1;
        } else if (lhs->lo > rhs->lo) {
            return 1;
        } else {
            return 0;
        }
    } else if ((UInt32)lhs->hi < (UInt32)rhs->hi) {
        return -1;
    } else {
        return 1;
    }
}

int CInt64_SignedCompare(const CInt64* lhs, const CInt64* rhs) {
    CInt64 lhs_;
    CInt64 rhs_;

    lhs_ = CInt64_Xor(*lhs, cint64_min);
    rhs_ = CInt64_Xor(*rhs, cint64_min);
    return CInt64_UnsignedCompare(&lhs_, &rhs_);
}

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_Less(CInt64 lhs, CInt64 rhs) {
    return CInt64_SignedCompare(&lhs, &rhs) < 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_LessU(CInt64 lhs, CInt64 rhs) {
    return CInt64_UnsignedCompare(&lhs, &rhs) < 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_Greater(CInt64 lhs, CInt64 rhs) {
    return CInt64_SignedCompare(&lhs, &rhs) > 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_GreaterU(CInt64 lhs, CInt64 rhs) {
    return CInt64_UnsignedCompare(&lhs, &rhs) > 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_LessEqual(CInt64 lhs, CInt64 rhs) {
    return CInt64_SignedCompare(&lhs, &rhs) <= 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_LessEqualU(CInt64 lhs, CInt64 rhs) {
    return CInt64_UnsignedCompare(&lhs, &rhs) <= 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_GreaterEqual(CInt64 lhs, CInt64 rhs) {
    return CInt64_SignedCompare(&lhs, &rhs) >= 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_GreaterEqualU(CInt64 lhs, CInt64 rhs) {
    return CInt64_UnsignedCompare(&lhs, &rhs) >= 0;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_Equal(CInt64 lhs, CInt64 rhs) {
    return lhs.hi == rhs.hi && lhs.lo == rhs.lo;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_NotEqual(CInt64 lhs, CInt64 rhs) {
    return lhs.hi != rhs.hi || lhs.lo != rhs.lo;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_IsInRange(CInt64 value, short len) {
    CInt64 bound;

    if (CInt64_IsNegative(&value)) {
        switch (len) {
            case 1:
#if MWCC_ARM
                CInt64_SetLong(&bound, -0x80);
#else
                bound.lo = 0xFFFFFF80;
                bound.hi = 0xFFFFFFFF;
#endif
                break;
            case 2:
#if MWCC_ARM
                CInt64_SetLong(&bound, -0x8000);
#else
                bound.lo = 0xFFFF8000;
                bound.hi = 0xFFFFFFFF;
#endif
                break;
            case 4:
#if MWCC_ARM
                CInt64_SetLong(&bound, (SInt32)0x80000000);
#else
                bound.lo = 0x80000000;
                bound.hi = 0xFFFFFFFF;
#endif
                break;
            case 8:
                return TRUE;
            default:
                return FALSE;
        }
        return CInt64_GreaterEqual(value, bound);
    } else {
        switch (len) {
            case 1:
#if MWCC_ARM
                CInt64_SetLong(&bound, 0x7F);
#else
                bound.lo = 0x7F;
                bound.hi = 0;
#endif
                break;
            case 2:
#if MWCC_ARM
                CInt64_SetLong(&bound, 0x7FFF);
#else
                bound.lo = 0x7FFF;
                bound.hi = 0;
#endif
                break;
            case 4:
#if MWCC_ARM
                CInt64_SetLong(&bound, 0x7FFFFFFF);
#else
                bound.lo = 0x7FFFFFFF;
                bound.hi = 0;
#endif
                break;
            case 8:
                return TRUE;
            default:
                return FALSE;
        }
        return CInt64_LessEqual(value, bound);
    }
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
Boolean CInt64_IsInURange(CInt64 value, short len) {
#if MWCC_ARM
    switch (len) {
        case 1:
            return CInt64_GetHi(&value) == 0 && (CInt64_GetULong(&value) & 0xFFFFFF00) == 0;
        case 2:
            return CInt64_GetHi(&value) == 0 && (CInt64_GetULong(&value) & 0xFFFF0000) == 0;
        case 4:
            return CInt64_GetHi(&value) == 0;
        case 8:
            return TRUE;
        default:
            return FALSE;
    }
#else
    SInt32 hi = value.hi;
    switch (len) {
        case 1:
            return hi == 0 && (value.lo & 0xFFFFFF00) == 0;
        case 2:
            return hi == 0 && (value.lo & 0xFFFF0000) == 0;
        case 4:
            return hi == 0;
        case 8:
            return TRUE;
        default:
            return FALSE;
    }
#endif
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_And(CInt64 lhs, CInt64 rhs) {
    lhs.hi &= rhs.hi;
    lhs.lo &= rhs.lo;
    return lhs;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Xor(CInt64 lhs, CInt64 rhs) {
    lhs.hi ^= rhs.hi;
    lhs.lo ^= rhs.lo;
    return lhs;
}
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
CInt64 CInt64_Or(CInt64 lhs, CInt64 rhs) {
    lhs.hi |= rhs.hi;
    lhs.lo |= rhs.lo;
    return lhs;
}
#endif

#if MWCCPS2
// mwccps2 b210: 128-bit values; a conversion fills every word above the
// converted width (one sign value, stored from word 0 down)
#if MWCC_OLD
void CInt64_ConvertInt64(CInt64* i) {
    UInt32 v = (i->mid[1] & 0x80000000) ? 0xFFFFFFFF : 0;
    int k;
#else
#define CINT64_EXT3(i, v) \
    do { \
        UInt32 ext_ = (v); \
        (i)->hi = ext_; \
        (i)->mid[0] = ext_; \
        (i)->mid[1] = ext_; \
    } while (0)
#define CINT64_EXT2(i, v) \
    do { \
        UInt32 ext_ = (v); \
        (i)->hi = ext_; \
        (i)->mid[0] = ext_; \
    } while (0)
#endif

#if MWCC_OLD
    for (k = 0; k < 2; k++) {
        W(*i, k) = v;
#else
void CInt64_ConvertInt32(CInt64* i) {
    CINT64_EXT3(i, (i->lo & 0x80000000) ? 0xFFFFFFFF : 0);
#endif
    }
#if !MWCC_OLD

    void CInt64_ConvertUInt32(CInt64 * i) {
        i->hi = 0;
        i->mid[0] = 0;
        i->mid[1] = 0;
#endif
    }

    void CInt64_ConvertUInt64(CInt64 * i) {
#if MWCC_OLD
        UInt32* w = (UInt32*)i;
        int k;

        for (k = 0; k < 2; k++) {
            w[k] = 0;
#else
    i->hi = 0;
    i->mid[0] = 0;
#endif
        }
#if MWCC_OLD
    }
#endif

#if MWCC_OLD
    void CInt64_ConvertInt32(CInt64 * i) {
        UInt32 v = (i->lo & 0x80000000) ? 0xFFFFFFFF : 0;
        int k;

        for (k = 0; k < 3; k++) {
            W(*i, k) = v;
#else
void CInt64_ConvertInt64(CInt64* i) {
    CINT64_EXT2(i, (i->mid[1] & 0x80000000) ? 0xFFFFFFFF : 0);
#endif
        }
#if MWCC_OLD
    }
#endif

#if MWCC_OLD
    void CInt64_ConvertUInt32(CInt64 * i) {
        UInt32* w = (UInt32*)i;
        int k;

        for (k = 0; k < 3; k++) {
            w[k] = 0;
        }
    }

#endif
    void CInt64_ConvertInt16(CInt64 * i) {
        i->lo = (SInt16)i->lo;
#if MWCC_OLD
        CInt64_ConvertInt32(i);
#else
    CINT64_EXT3(i, (i->lo & 0x80000000) ? 0xFFFFFFFF : 0);
#endif
    }

    void CInt64_ConvertUInt16(CInt64 * i) {
        i->lo = (UInt16)i->lo;
#if MWCC_OLD
        CInt64_ConvertUInt32(i);
#else
    i->hi = 0;
    i->mid[0] = 0;
    i->mid[1] = 0;
#endif
    }

    void CInt64_ConvertInt8(CInt64 * i) {
        i->lo = (SInt8)i->lo;
#if MWCC_OLD
        CInt64_ConvertInt32(i);
#else
    CINT64_EXT3(i, (i->lo & 0x80000000) ? 0xFFFFFFFF : 0);
#endif
    }

    void CInt64_ConvertUInt8(CInt64 * i) {
        i->lo = (UInt8)i->lo;
#if MWCC_OLD
        CInt64_ConvertUInt32(i);
#else
    i->hi = 0;
    i->mid[0] = 0;
    i->mid[1] = 0;
#endif
    }

#else
void CInt64_ConvertInt32(CInt64* i) {
    i->hi = (i->lo & 0x80000000) ? 0xFFFFFFFF : 0;
}

void CInt64_ConvertUInt32(CInt64* i) {
    i->hi = 0;
}

#if MWCCPSP || MWCC_ARM
// 3.0.1: CInt64 values are 64 bits already
void CInt64_ConvertUInt64(CInt64* i) {}

void CInt64_ConvertInt64(CInt64* i) {}
#endif
#if MWCCPSP

#endif
void CInt64_ConvertInt16(CInt64* i) {
    i->lo = (SInt16)i->lo;
    i->hi = (i->lo & 0x80000000) ? 0xFFFFFFFF : 0;
}

void CInt64_ConvertUInt16(CInt64* i) {
    i->lo = (UInt16)i->lo;
    i->hi = 0;
}

void CInt64_ConvertInt8(CInt64* i) {
    i->lo = (SInt8)i->lo;
    i->hi = (i->lo & 0x80000000) ? 0xFFFFFFFF : 0;
}

void CInt64_ConvertUInt8(CInt64* i) {
    i->lo = (UInt8)i->lo;
    i->hi = 0;
}
#if MWCCPSP

#endif
#endif

#if MWCCPS2
    static Boolean powers_built;
    static double next_power;
    static double powers_of_two[129];

    static inline double power_of_two(int n) {
        int i;

        if (!powers_built) {
            i = 0;
            next_power = 1.0;
            do {
                powers_of_two[i++] = next_power;
                next_power += next_power;
            } while (i < 129);
            powers_built = TRUE;
        }
        return powers_of_two[n];
    }

    extern const double data_005E4D50; // 0.0 (ours would land in writable .data)

    // b210 fills the 128-bit result a bit at a time from the top
    void CInt64_ConvertUFromLongDouble(CInt64 * pResult, double value) {
        double threshold;
        UInt32 mask;
        int bits;
        int word;

        if (value <= data_005E4D50) {
            *pResult = cint64_zero;
            return;
        }

        if (value >= power_of_two(128)) {
            *pResult = cint64_negone;
            return;
        }

        *pResult = cint64_zero;
#if MWCC_OLD
        for (bits = 127, mask = 0x80000000, word = 0; bits >= 0; bits--) {
#else
    word = 0;
    for (bits = 127, mask = 0x80000000; bits >= 0; bits--) {
#endif
            if (!mask) {
                mask = 0x80000000;
                word++;
            }
            if ((threshold = power_of_two(bits)) <= value) {
                ((UInt32*)pResult)[word] |= mask;
                value -= threshold;
            }
            mask >>= 1;
        }
    }

#else
static Boolean powers_built;
static float next_power;
static float powers_of_two[65];

static inline float power_of_two(short n) {
    int i;

    if (!powers_built) {
        i = 0;
        next_power = 1.0f;
        do {
            powers_of_two[i++] = next_power;
            next_power += next_power;
        } while (i < 65);
        powers_built = TRUE;
    }
    return powers_of_two[n];
}

void CInt64_ConvertUFromLongDouble(CInt64* pResult, double value) {
    UInt32 hi, lo;
    float threshold;
    int bits;

    if (value <= 0.0) {
        pResult->hi = 0;
        pResult->lo = 0;
        return;
    }

    if (value >= power_of_two(64)) {
        pResult->hi = 0xFFFFFFFF;
        pResult->lo = 0xFFFFFFFF;
        return;
    }

    hi = lo = 0;
    for (bits = 63; bits >= 0; bits--) {
        hi <<= 1;
        if (lo & 0x80000000) {
            hi |= 1;
        }
        lo <<= 1;

        if ((threshold = power_of_two((short)bits)) <= value) {
            lo |= 1;
            value -= threshold;
        }
    }

    pResult->hi = hi;
    pResult->lo = lo;
}
#endif

    void CInt64_ConvertFromLongDouble(CInt64 * pResult, double value) {
#if MWCCPS2
        if (value < data_005E4D50) {
#else
    if (value < 0.0) {
#endif
            CInt64_ConvertUFromLongDouble(pResult, -value);
#if MWCCPSP
            *pResult = CInt64_NegInline(*pResult);
#else
        *pResult = CInt64_Neg(*pResult);
#endif
        } else {
            CInt64_ConvertUFromLongDouble(pResult, value);
        }
    }

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
    double CInt64_ConvertUToLongDouble(const CInt64* value) {
#ifdef __MWERKS__
        Boolean bad;
        UInt32 work;
        int counter;
        double result;
#if !MWCC_ARM
        float one = 1.0f;
#endif

#if MWCC_ARM
        bad = CInt64_IsZero((CInt64*)value);
#else
        bad = (value->hi == 0) && (value->lo == 0);
#endif
        if (bad) {
            return 0.0;
        } else {
            result = 0.0;

            work = value->hi;
            if (work != 0) {
                for (counter = 0; counter < 32; counter++) {
                    result += result;
                    if (work & 0x80000000) {
                        result += 1.0;
                    }
                    work <<= 1;
                }
            }

            counter = 0;
            work = value->lo;
            for (; counter < 32; counter++) {
                result += result;
                if (work & 0x80000000) {
#if MWCC_ARM
                    result += 1.0;
#else
                    result += one;
#endif
                }
                work <<= 1;
            }

            return result;
        }
#else
    return X87_UInt64ToDouble(((unsigned long long)value->hi << 32) | value->lo);
#endif
    }
#endif

#if !MWCCPSP // 3.0.1: src/psp/CInt64.c
    double CInt64_ConvertToLongDouble(const CInt64* value) {
        CInt64 magnitude;
        if (CInt64_IsNegative(value)) {
            magnitude = CInt64_Neg(*value);
            return -CInt64_ConvertUToLongDouble(&magnitude);
        } else {
            return CInt64_ConvertUToLongDouble(value);
        }
    }
#endif

#if MWCCPSP
    // 3.0.1: the shifts work in place on *pResult and CInt64_Add is inlined
    char* CInt64_ScanOctString(CInt64 * pResult, char* str, Boolean* pFail) {
        char ch;
        CInt64 addend;

        *pFail = FALSE;
        ZERO_RESULT(pResult);

        while ((ch = *str) >= '0' && ch <= '7') {
            if (pResult->hi & 0xE0000000) {
                *pFail = TRUE;
            }
            SHL_IN_PLACE(pResult, 3);
            CInt64_SetLong(&addend, ch - '0');
            *pResult = CInt64_AddInline(*pResult, addend);
            ++str;
        }

        return str;
    }

    char* CInt64_ScanDecString(CInt64 * pResult, char* str, Boolean* pFail) {
        char ch;
#if MWCCPS2
        CInt64 addend;
#else
    CInt64 twice;
    CInt64 addend;
    UInt32 hi;
    UInt32 lo;
#endif

        *pFail = FALSE;
        ZERO_RESULT(pResult);

        while ((ch = *str) >= '0' && ch <= '9') {
            if (pResult->hi & 0xE0000000) {
                *pFail = TRUE;
            }

#if MWCCPS2
            // b210 keeps the doubled value in addend
            addend = *pResult;
            SHL_IN_PLACE(&addend, 1);
            *pResult = addend;
#else
        hi = pResult->hi << 1;
        if (pResult->lo & 0x80000000) {
            hi |= 1;
        }
        lo = pResult->lo << 1;
        twice.hi = hi;
        twice.lo = lo;
        pResult->hi = hi;
        pResult->lo = lo;
#endif
            SHL_IN_PLACE(pResult, 2);

#if MWCCPS2
            if (CInt64_IsNegative(pResult)) {
                *pResult = CInt64_AddInline(*pResult, addend);
                if (!CInt64_IsNegative(pResult)) {
                    *pFail = TRUE;
                }
            } else {
                *pResult = CInt64_AddInline(*pResult, addend);
            }
#else
        if (CInt64_IsNegative(pResult)) {
            *pResult = CInt64_AddInline(*pResult, twice);
            if (!CInt64_IsNegative(pResult)) {
                *pFail = TRUE;
            }
        } else {
            *pResult = CInt64_AddInline(*pResult, twice);
        }
#endif

            CInt64_SetLong(&addend, ch - '0');
            if (CInt64_IsNegative(pResult)) {
                *pResult = CInt64_AddInline(*pResult, addend);
                if (!CInt64_IsNegative(pResult)) {
                    *pFail = TRUE;
                }
            } else {
                *pResult = CInt64_AddInline(*pResult, addend);
            }

            ++str;
        }

        return str;
    }

    char* CInt64_ScanHexString(CInt64 * pResult, char* str, Boolean* pFail) {
        char digit;
        CInt64 addend;

        *pFail = FALSE;
        ZERO_RESULT(pResult);

        for (;;) {
            digit = str[0];
            if (digit >= '0' && digit <= '9') {
                digit -= '0';
            } else if (digit >= 'A' && digit <= 'F') {
                digit -= 'A' - 10;
            } else if (digit >= 'a' && digit <= 'f') {
                digit -= 'a' - 10;
            } else {
                break;
            }

            ++str;
            if (pResult->hi & 0xF0000000) {
                *pFail = TRUE;
            }
            SHL_IN_PLACE(pResult, 4);
            CInt64_SetLong(&addend, digit);
            *pResult = CInt64_AddInline(*pResult, addend);
        }

        return str;
    }
#else
char* CInt64_ScanOctString(CInt64* pResult, char* str, Boolean* pFail) {
    char ch;
    CInt64 addend;
    UInt32 hi;
    UInt32 lo;

    *pFail = FALSE;
#if MWCC_ARM
    CInt64_SetLong(pResult, 0);
#else
    pResult->lo = 0;
    pResult->hi = 0;
#endif

    while ((ch = *str) >= '0' && ch <= '7') {
        hi = pResult->hi;
        lo = pResult->lo;
        if (hi & 0xE0000000) {
            *pFail = TRUE;
        }

        SHIFT_LEFT_ONE(hi, lo);
        SHIFT_LEFT_ONE(hi, lo);
        SHIFT_LEFT_ONE(hi, lo);

        pResult->hi = hi;
        pResult->lo = lo;

        CInt64_SetLong(&addend, ch - '0');
        *pResult = CInt64_Add(*pResult, addend);
        ++str;
    }

    return str;
}

char* CInt64_ScanDecString(CInt64* pResult, char* str, Boolean* pFail) {
    char ch;
    CInt64 addend;
    UInt32 hi;
    UInt32 lo;

    *pFail = FALSE;
#if MWCC_ARM
    CInt64_SetLong(pResult, 0);
#else
    pResult->lo = 0;
    pResult->hi = 0;
#endif

    while ((ch = *str) >= '0' && ch <= '9') {
        hi = pResult->hi;
        lo = pResult->lo;
        if (hi & 0xE0000000) {
            *pFail = TRUE;
        }

        SHIFT_LEFT_ONE(hi, lo);
        addend.hi = hi;
        addend.lo = lo;
        SHIFT_LEFT_ONE(hi, lo);
        SHIFT_LEFT_ONE(hi, lo);
        pResult->hi = hi;
        pResult->lo = lo;

        if (CInt64_IsNegative(pResult)) {
            *pResult = CInt64_Add(*pResult, addend);
            if (!CInt64_IsNegative(pResult)) {
                *pFail = TRUE;
            }
        } else {
            *pResult = CInt64_Add(*pResult, addend);
        }

        CInt64_SetLong(&addend, ch - '0');
        if (CInt64_IsNegative(pResult)) {
            *pResult = CInt64_Add(*pResult, addend);
            if (!CInt64_IsNegative(pResult)) {
                *pFail = TRUE;
            }
        } else {
            *pResult = CInt64_Add(*pResult, addend);
        }

        ++str;
    }

    return str;
}

char* CInt64_ScanHexString(CInt64* pResult, char* str, Boolean* pFail) {
    char digit;
    CInt64 addend;
    UInt32 hi;
    UInt32 lo;

    *pFail = FALSE;
#if MWCC_ARM
    CInt64_SetLong(pResult, 0);
#else
    pResult->lo = 0;
    pResult->hi = 0;
#endif

    for (;;) {
        digit = str[0];
        if (digit >= '0' && digit <= '9') {
            digit -= '0';
        } else if (digit >= 'A' && digit <= 'F') {
            digit -= 'A' - 10;
        } else if (digit >= 'a' && digit <= 'f') {
            digit -= 'a' - 10;
        } else {
            break;
        }

        ++str;
        hi = pResult->hi;
        lo = pResult->lo;

        if (hi & 0xF0000000) {
            *pFail = TRUE;
        }

        SHIFT_LEFT_ONE(hi, lo);
        SHIFT_LEFT_ONE(hi, lo);
        SHIFT_LEFT_ONE(hi, lo);
        SHIFT_LEFT_ONE(hi, lo);

        pResult->hi = hi;
        pResult->lo = lo;

        CInt64_SetLong(&addend, digit);
        *pResult = CInt64_Add(*pResult, addend);
    }

    return str;
}

#endif
#if MWCCPSP

#endif
    char* CInt64_ScanBinString(CInt64 * pResult, char* str, Boolean* pFail) {
        char digit;
        UInt32 hi;
        UInt32 lo;

        *pFail = FALSE;
#if MWCC_ARM
        CInt64_SetLong(pResult, 0);
#else
    pResult->lo = 0;
    pResult->hi = 0;
#endif

        for (;;) {
            if (*str == '0') {
                digit = 0;
            } else if (*str == '1') {
                digit = 1;
            } else {
                break;
            }

            ++str;
            hi = pResult->hi;
            lo = pResult->lo;

            if (hi & 0x80000000) {
                *pFail = TRUE;
            }

            SHIFT_LEFT_ONE(hi, lo);

            pResult->hi = hi;
            pResult->lo = lo;

            if (digit == 1) {
                *pResult = CInt64_Add(*pResult, cint64_one);
            }
        }

        return str;
    }

    char* CInt64_ScanAsmNumber(CInt64 * pResult, char* str, Boolean* pFail) {
        Boolean isMaybeBin;
        Boolean isOct;
        Boolean isMaybeDec;
        Boolean isBin;
        char* p;

        isMaybeBin = TRUE;
        isOct = *str == '0';
        isMaybeDec = TRUE;
        isBin = FALSE;
        p = str;

        for (;;) {
            if (*p == 0) {
                break;
            }

            if (strchr("01", p[0])) {
                if (isBin) {
                    isMaybeBin = FALSE;
                }
            } else if (strchr("bB", p[0])) {
                isBin = TRUE;
                isMaybeDec = FALSE;
                isOct = FALSE;
            } else if (strchr("234567", p[0])) {
                isMaybeBin = FALSE;
            } else if (strchr("89", p[0])) {
                isOct = FALSE;
                isMaybeBin = FALSE;
            } else if (strchr("acdefACEDF", p[0])) {
                isMaybeDec = FALSE;
                isMaybeBin = FALSE;
            } else {
                break;
            }

            ++p;
        }

        if (isMaybeBin && isBin) {
            return CInt64_ScanBinString(pResult, str, pFail) + 1;
        } else if (p[0] == 'h' || p[0] == 'H') {
            return CInt64_ScanHexString(pResult, str, pFail) + 1;
        } else if (isOct) {
            return CInt64_ScanOctString(pResult, str, pFail);
        } else if (isMaybeDec) {
            return CInt64_ScanDecString(pResult, str, pFail);
        } else {
            *pFail = TRUE;
            return p;
        }
    }

    int CInt64_PrintDec(char* output, CInt64 value) {
        int length;
        CInt64 rem;
        CInt64 divisor;
        char buf[32];
        char* bufp;

        length = 0;
        if (CInt64_IsNegative(&value)) {
#if MWCCPSP
            value = CInt64_NegInline(value);
#else
        value = CInt64_Neg(value);
#endif
            *output = '-';
            output++;
            length++;
        }

#if MWCCPS2
        if (!iszero(&value)) {
#if MWCC_OLD
            CInt64_SetLong(&divisor, 10); // b69 calls SetLong (0x4BC6E0)
#else
        CInt64_SetULong(&divisor, 10);
#endif

            bufp = buf;
            for (;;) {
                rem = CInt64_ModU(value, divisor);
#if MWCC_OLD
                *(bufp++) = CInt64_GetULong(&rem) + '0';
#else
            *(bufp++) = rem.lo + '0';
#endif
                value = CInt64_DivU(value, divisor);
                if (iszero(&value)) {
                    break;
                }
            }
#else
    if (!CInt64_IsZero(&value)) {
#if MWCC_ARM
        CInt64_SetLong(&divisor, 10);
#else
        divisor.lo = 10;
        divisor.hi = 0;
#endif

        bufp = buf;
        for (;;) {
            rem = CInt64_ModU(value, divisor);
#if MWCC_ARM
            *(bufp++) = CInt64_GetULong(&rem) + '0';
#else
            *(bufp++) = rem.lo + '0';
#endif
            value = CInt64_DivU(value, divisor);
            if (CInt64_IsZero(&value)) {
                break;
            }
        }
#endif

            while (--bufp >= buf) {
                *(output++) = *bufp;
                length++;
            }
        } else {
            *(output++) = '0';
            length++;
        }

        *output = 0;
        return length;
    }

    int CInt64_PrintHex(char* output, CInt64 value) {
        int length;
        CInt64 rem;
        CInt64 shift;
        CInt64 mask;
        char buf[32];
        char* bufp;

        length = 0;
        if (!CInt64_IsZero(&value)) {
            shift.lo = 4;
            shift.hi = 0;
            mask.lo = 0xF;
            mask.hi = 0;

            bufp = buf;
            for (;;) {
                rem = CInt64_And(value, mask);
                if ((SInt32)rem.lo >= 10) {
                    *(bufp++) = rem.lo + 'A';
                } else {
                    *(bufp++) = rem.lo + '0';
                }
                value = CInt64_ShrU(value, shift);
                if (CInt64_IsZero(&value)) {
                    break;
                }
            }

            while (--bufp >= buf) {
                *(output++) = *bufp;
                length++;
            }
        } else {
            *(output++) = '0';
            length++;
        }

        *output = 0;
        return length;
    }

    int CInt64_PrintBin(char* output, CInt64 value) {
        int length;
        CInt64 rem;
        char buf[64];
        char* bufp;

        length = 0;
        if (!CInt64_IsZero(&value)) {
            bufp = buf;
            for (;;) {
                rem = CInt64_And(value, cint64_one);
                if (CInt64_Equal(rem, cint64_one)) {
                    *(bufp++) = '1';
                } else {
                    *(bufp++) = '0';
                }
                value = CInt64_ShrU(value, cint64_one);
                if (CInt64_IsZero(&value)) {
                    break;
                }
            }

            while (--bufp >= buf) {
                *(output++) = *bufp;
                length++;
            }
        } else {
            *(output++) = '0';
            length++;
        }

        *output = 0;
        return length;
    }
