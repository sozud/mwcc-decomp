#include "compiler/BitVector.h"
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"
#if MWCCPSP
#include "compiler/IroMalloc.h"
#endif
#include <string.h>
#if MWCCPSP
#line 6 "IrObitvect.c" // 3.0.1 asserts name this file
//! @matching_workaround CW 8.3 keeps __FILE__ across #line
#if PS2_BEFORE(103)
#undef CError_FILE
#define CError_FILE "IrObitvect.c"
#endif
#endif

#if MWCCPSP
void Bv_AllocVector(BitVector** bv, UInt32 size) {
    size = (size / 32) + 1;
    *bv = IRO_malloc(sizeof(BitVector) + sizeof(UInt32) * size);
    (*bv)->size = size;
    Bv_Clear(*bv);
}
#else
void Bv_AllocVector(BitVector** bv, UInt32 size) {
    size = (size / 32) + 1;
    *bv = oalloc(sizeof(BitVector) + sizeof(UInt32) * size);
    (*bv)->size = size;
    Bv_Clear(*bv);
}
#endif

void Bv_AllocVectorLocal(BitVector** bv, UInt32 size) {
#if MWCC_PS2_SHARED && !MWCC_OLD
    // mwccps2 (b198 0x5B37B0, b210): the word count kept in the parameter (the PS2
    // b198 decompilation's)
    size = (size / 32) + 1;
    *bv = lalloc(sizeof(BitVector) + sizeof(UInt32) * size);
    (*bv)->size = size;
    Bv_Clear(*bv);
#else
    UInt32 long_size = (size / 32) + 1;
    *bv = lalloc(sizeof(BitVector) + sizeof(UInt32) * long_size);
    (*bv)->size = long_size;
    Bv_Clear(*bv);
#endif
}

#if MWCCPSP
void Bv_ClearBit(UInt32 bit, BitVector* bv) {
    if ((bit / 32) < bv->size) {
        bv->data[bit / 32] &= ~(1 << (bit & 31));
    } else {
        CError_FATAL(56);
    }
}
#else
void Bv_ClearBit(UInt32 bit, BitVector* bv) {
    if ((bit / 32) < bv->size) {
        bv->data[bit / 32] &= ~(1 << (bit & 31));
    } else {
        CError_FATAL(73);
    }
}
#endif

#if MWCCPSP
// 3.0.1: the shorter vector decides how far the operations go
void Bv_And(const BitVector* a, BitVector* b) {
    UInt32 i, len;

    len = a->size;
    if (b->size < len) {
        len = b->size;
    }
    for (i = 0; i < len; i++) {
        b->data[i] &= a->data[i];
    }
}
#else
void Bv_And(const BitVector* a, BitVector* b) {
    UInt32 i;
    for (i = 0; i < b->size; i++) {
        b->data[i] &= a->data[i];
    }
}
#endif

void Bv_Or(const BitVector* a, BitVector* b) {
    UInt32 i, len;

    len = a->size;
    if (b->size < len) {
        len = b->size;
    }

    for (i = 0; i < len; i++) {
        b->data[i] |= a->data[i];
    }
}

#if PSP_BEFORE(PSP_SHARED_FIRST) || MWCC_OLD // b210 inlines it (BitVector.h)
Boolean Bv_BitsInCommon(const BitVector* a, const BitVector* b) {
    UInt32 len;
    UInt32 i;

    len = a->size;
    if (b->size < len) {
        len = b->size;
    }

    for (i = 0; i < len; i++) {
        if (a->data[i] & b->data[i]) {
            return TRUE;
        }
    }

    return FALSE;
}
#endif

#if MWCCPSP
// 3.0.1: the longer vector's extra words must be zero
#if MWCC_PS2_SHARED && !MWCC_OLD
// mwccps2 (b198 0x005B35A0, b210): separate counters and a copy of the common length (the PS2
// b198 decompilation's)
Boolean Bv_Compare(const BitVector* a, const BitVector* b) {
    UInt32 i;
    UInt32 sizeA;
    UInt32 sizeB;
    UInt32 len;
    UInt32 len2;

    sizeB = b->size;
    sizeA = a->size;
    if (sizeA < sizeB) {
        len = sizeA;
    } else {
        len = sizeB;
    }

    len2 = len;
    for (i = 0; i < len2; i++) {
        if (a->data[i] != b->data[i]) {
            return FALSE;
        }
    }

    if (sizeA < sizeB) {
        for (i = sizeA; i < sizeB; i++) {
            if (b->data[i]) {
                return FALSE;
            }
        }
    } else if (sizeB < sizeA) {
        for (i = sizeB; i < sizeA; i++) {
            if (a->data[i]) {
                return FALSE;
            }
        }
    }

    return TRUE;
}
#else
Boolean Bv_Compare(const BitVector* a, const BitVector* b) {
    UInt32 i, len, alen, blen;

    blen = b->size;
    alen = a->size;
    len = blen;
    if (alen < blen) {
        len = alen;
    }
    for (i = 0; i < len; i++) {
        if (a->data[i] != b->data[i]) {
            return FALSE;
        }
    }
    if (alen < blen) {
        for (; alen < blen; alen++) {
            if (b->data[alen]) {
                return FALSE;
            }
        }
    } else if (blen < alen) {
        for (; blen < alen; blen++) {
            if (a->data[blen]) {
                return FALSE;
            }
        }
    }
    return TRUE;
}
#endif
#else
Boolean Bv_Compare(const BitVector* a, const BitVector* b) {
    UInt32 i;
    for (i = 0; i < a->size; i++) {
        if (a->data[i] != b->data[i]) {
            return FALSE;
        }
    }

    return TRUE;
}
#endif

#if MWCCPSP
void Bv_Minus(const BitVector* a, BitVector* b) {
    UInt32 len, i;

    len = a->size;
    if (b->size < len) {
        len = b->size;
    }
    for (i = 0; i < len; i++) {
        b->data[i] &= ~a->data[i];
    }
}
#else
void Bv_Minus(const BitVector* a, BitVector* b) {
    UInt32 i;
    for (i = 0; i < b->size; i++) {
        b->data[i] &= ~a->data[i];
    }
}
#endif

#if MWCCPSP
// 3.0.1: a shorter source leaves the rest of dst cleared
void Bv_Copy(const BitVector* src, BitVector* dst) {
    if (dst->size <= src->size) {
        memcpy(dst->data, src->data, sizeof(UInt32) * dst->size);
    } else {
        memcpy(dst->data, src->data, sizeof(UInt32) * src->size);
        memset(dst->data + src->size, 0, sizeof(UInt32) * (dst->size - src->size));
    }
}
#else
void Bv_Copy(const BitVector* src, BitVector* dst) {
    memcpy(dst->data, src->data, sizeof(UInt32) * dst->size);
}
#endif

void Bv_Clear(BitVector* bv) {
    memset(bv->data, 0, sizeof(UInt32) * bv->size);
}

void Bv_Set(BitVector* bv) {
    memset(bv->data, 0xFF, sizeof(UInt32) * bv->size);
}

Boolean Bv_IsSubset(const BitVector* a, const BitVector* b) {
    int i;

    for (i = 0; (UInt32)i < a->size; i++) {
        if (b->size < (UInt32)i) {
            if (a->data[i]) {
                return FALSE;
            }
        } else {
            if (a->data[i] & ~(b->data[i])) {
                return FALSE;
            }
        }
    }

    return TRUE;
}

Boolean Bv_IsEmpty(const BitVector* bv) {
    UInt32 i;

    for (i = 0; i < bv->size; i++) {
        if (bv->data[i]) {
            return FALSE;
        }
    }

    return TRUE;
}
#if MWCC_OLD_LATE
int Bv_IsBitSet301(UInt32 bit, BitVector* bv) {
    int result = 0;

    if ((bit >> 5) < bv->size && (bv->data[bit >> 5] & (1 << (bit & 31)))) {
        result = 1;
    }
    return result;
}
#endif

#if MWCCPSP
#if MWCC_PS2_SHARED
// b210 (IrObitvect.c): bits counted a byte at a time through a table built on
// first use, whole words through func_0059B360
static SInt8 ps2_bitcounts[256]; // 0x620531
static Boolean ps2_bitcounts_ready; // 0x620530

// the table is built by its first user
static void ps2_InitBitCounts(void) {
    int i;
    int mask;
    int count;

    for (i = 0; i < 256; i++) {
        for (mask = 1, count = 0; mask < 256; mask += mask) {
            count += (i & mask) != 0;
        }
        ps2_bitcounts[i] = count;
    }
    ps2_bitcounts_ready = TRUE;
}

#define PS2_INIT_BITCOUNTS() \
    do { \
        if (!ps2_bitcounts_ready) { \
            ps2_InitBitCounts(); \
        } \
    } while (0)

// b219 0x59B360 / b210 0x5B3690: the set bits of words [from, to)
UInt32 func_0059B360(BitVector* bv, UInt32 from, UInt32 to) {
    UInt32 count = 0;
    UInt32 i;
    UInt32 w;
    UInt8* b;

    if (from > to || to > bv->size) {
        CError_Internal("IrObitvect.c", CError_B145_LINE(0x101));
    }
    for (i = from; i < to; i++) {
        w = bv->data[i];
        if (w == 0) {
            continue;
        }
        if (w == 0xFFFFFFFF) {
            count += 32;
        } else {
            b = (UInt8*)&bv->data[i];
            count += ps2_bitcounts[b[0]] + ps2_bitcounts[b[1]] + ps2_bitcounts[b[2]] +
                ps2_bitcounts[b[3]];
        }
    }
    return count;
}

// IrObitvect.c's own bit test: a function, so its result is a Boolean first
static Boolean ps2_Bv_IsBitSet(UInt32 bit, BitVector* bv) {
    return ((UInt32)(bit >> 5) < bv->size) && (bv->data[bit >> 5] & (1 << (bit & 31)));
}

// 0x59B190: the set bits of bv in [first, last)
UInt32 func_0059B190(BitVector* bv, UInt32 first, UInt32 last) {
    UInt32 i;
    UInt32 count;
    UInt32 t;
    UInt32 n;
    UInt32 j;

    count = 0;
    PS2_INIT_BITCOUNTS();
    if (first > last || last > bv->size * 32) {
        CError_Internal("IrObitvect.c", CError_B145_LINE(0x15B));
    }
    for (i = first; i < last && (i & 7) != 0; i++) {
        if (ps2_Bv_IsBitSet(i, bv)) {
            count++;
        }
    }
    if (i + 8 < last) {
        t = 0;
        n = last >> 3;
        i >>= 3;
        if (i > n || n > bv->size * 4) {
            CError_Internal("IrObitvect.c", CError_B145_LINE(0x138));
        }
        j = i;
        while (j < n) {
            if ((j & 3) == 0 && (j >> 2) != (n >> 2)) {
                t += func_0059B360(bv, j >> 2, n >> 2);
                j = n & ~3;
            } else {
                t += ps2_bitcounts[((UInt8*)bv->data)[j]];
                j++;
            }
        }
        count += t;
        i = last & ~7;
    }
    for (; i < last; i++) {
        if (ps2_Bv_IsBitSet(i, bv)) {
            count++;
        }
    }
    return count;
}
#else
// 0x59B190: the set bits of bv in [from, to)
UInt32 func_0059B190(BitVector* bv, UInt32 from, UInt32 to) {
    UInt32 count = 0;

    if (from > to || to > bv->size * 32) {
        CError_FATAL(347);
    }
    for (; from < to; from++) {
        if (Bv_IsBitSet(from, bv)) {
            count++;
        }
    }
    return count;
}
#endif

// 0x59B130: the set bits of bv
#if MWCC_PS2_SHARED
__declspec(noinline) // b210 calls it
#endif
UInt32 func_0059B130(BitVector* bv) {
#if MWCC_PS2_SHARED // b210 builds the table here too
    PS2_INIT_BITCOUNTS();
#endif
    return func_0059B190(bv, 0, bv->size * 32);
}
#endif

#if !MWCC_OLD // writes through IRO_Dump after func_00557340's check
#include "compiler/IroDump.h"
void IRO_DumpBits(char* name, BitVector* bv) {
    UInt32 i;
    UInt32 rangeStart;
    Boolean inRange = FALSE;
    Boolean isFirst = TRUE;

    if (!func_00557340()) {
        return;
    }
    IRO_Dump(name);
    if (!bv) {
        IRO_Dump("NULL");
    } else {
        for (i = 0; i < bv->size * 32; i++) {
            if (Bv_IsBitSet((SInt32)i, bv)) {
                if (!inRange) {
                    if (!isFirst) {
                        IRO_Dump(",");
                    }
                    isFirst = FALSE;
                    IRO_Dump("%d", i);
                    inRange = TRUE;
                    rangeStart = i;
                }
            } else {
                if (inRange) {
                    inRange = FALSE;
                    if (i != (rangeStart + 1)) {
                        IRO_Dump("-%d", i - 1);
                    }
                }
            }
        }
        if (inRange && i != (rangeStart + 1)) {
            IRO_Dump("-%d", i - 1);
        }
    }
    IRO_Dump("\n");
}
#endif
