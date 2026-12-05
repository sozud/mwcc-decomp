#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "psp/BE.h"
#include "compiler/CError.h"
#include "compiler/objects.h"
#include "compiler/CParser.h"
#include "psp/RegClasses.h"
#include "psp/RegisterInfo.h"

#line 1 "RegisterInfo.c"
// mwccpsp 3.0.1 RegisterInfo.c (named by its assertions).

#undef CError_B119_SHIFT
#define CError_B119_SHIFT -8 // b119 asserts
// only locals have register info in 3.0.1
VarInfo* Registers_GetVarInfo(Object* obj) {
    switch (obj->datatype) {
#if MWCCPS2
        case DDATA: // b210: data objects carry register info too
#if MWCC_CORE == MWCC_CORE_B233
            if (!OBJ_DATA_INFO(obj)) {
#else
            if (!obj->u.data.info) {
#endif
                CError_FATAL(821);
            }
#if MWCC_CORE == MWCC_CORE_B233
            return OBJ_DATA_INFO(obj);
#else
            return obj->u.data.info;
#endif
#endif
        case DLOCAL:
            if (!obj->u.var.info) {
                CError_FATAL(834);
            }
            return obj->u.var.info;
        default:
            CError_FATAL(839);
            return NULL;
    }
}
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0

#if MWCCPS2
#include "compiler/CParser.h"
#include "compiler/CMachine.h"
#include "compiler/types.h"

extern RegClass301 data_00625ECC; // register class being colored (Coloring.c)

// 0x4727F0: is obj a data object that must live in a quadword (128-bit)
// register? (b210's data objects carry a VarInfo at +0x3C)
// (mwccpsp's stub at 0x4B8980 always says no)
Boolean func_004B8980(Object* obj) {
    VarInfo* vi;

#if MWCC_CORE == MWCC_CORE_B233
    if (COPTS_X.mips_option43 &&
        obj != NULL &&
        (vi = OBJ_DATA_INFO(obj)) != NULL &&
        obj->datatype == DDATA) {
        if (vi->reg != 0 ||
            VI_B210_CLASS(vi) == 5 ||
            (VI_B210_2F(vi) != 0 && VI_B210_CLASS(vi) == 0)) {
#elif MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    if (COPTS_X.mips_option43 &&
        obj != NULL &&
        (vi = obj->u.data.info) != NULL &&
        obj->datatype == DDATA) {
        if (vi->reg != 0 ||
            VI_B210_CLASS(vi) == 5 ||
            (VI_B210_2F(vi) != 0 && VI_B210_CLASS(vi) == 0)) {
#else
    if (copts.mips_option43 &&
        obj != NULL &&
        (vi = obj->u.data.info) != NULL &&
        obj->datatype == DDATA) {
        if (vi->reg != 0 || vi->unk24[2] == 5 || (vi->unk24[3] != 0 && vi->unk24[2] == 0)) {
#endif
            return TRUE;
        }
    }
    return FALSE;
}

// 0x472850 (mwccpsp's 0x4B89A0, Coloring.c): may a and b be coalesced in
// the current class? GPRs and, with VU0 registers enabled, class 5
Boolean func_004B89A0(SInt32 a, SInt32 b) {
    if (data_00625ECC == 0) {
        return (a == 0) || (b == 0);
    }
#if MWCC_CORE == MWCC_CORE_B233
    if (COPTS_T.enable_vu0_registers && data_00625ECC == 5) {
#else
    if (copts.enable_vu0_registers && data_00625ECC == 5) {
#endif
        return (a == 0) || (b == 0);
    }
    return 0;
}

// 0x4728A0 (mwccpsp's 0x4B89D0, Coloring.c): the type a spill slot of the
// current class holds; GPRs and class 5 spill all 128 bits
Type* func_004B89D0(void* node) {
    if (data_00625ECC == 0) {
        return TYPE(&stint128);
    }
#if MWCC_CORE == MWCC_CORE_B233
    if (COPTS_T.enable_vu0_registers) {
#else
    if (copts.enable_vu0_registers) {
#endif
        if (data_00625ECC == 5) {
            return TYPE(&stint128);
        }
    }
#if MWCC_CORE == MWCC_CORE_B233
    if (!COPTS_T.enable_vu0_registers && data_00625ECC == 5) {
#else
    if (!copts.enable_vu0_registers && data_00625ECC == 5) {
#endif
        return TYPE(&stint128);
    }
    if (copts.floatsp32) {
        return TYPE(&stfloat);
    }
    return TYPE(&stlongdouble);
}
#else
Boolean func_004B8980(void) {
    return 0;
}
#endif

SInt32 func_004B8990(void) {
    return data_006241E0[5]; // 0x6241F4: class 5's register count
}

// The MIPS register classes: 0 integer, 1 floating point, 2 special
// (HI/LO, ...), 3/4 coprocessor 2 integer, 5 coprocessor 2 float, 6
// coprocessor 2 special. Marks the reserved registers (2), lists the
// callee-saved ones (data_0060EF70) and then the caller-saved allocatable
// ones (data_0060E038), which a call clobbers.
#if MWCCPS2
// b210 (0x472B50, in RegisterInfo.c): 32 registers in every class but 3
// (16), VU0 floating-point registers (class 5) usable when copts+0x47 is set
// (registers 9..31, at most copts+0x48 of them), 30% of each class kept back
// for the allocator, and data objects declared in a register
// (ps2_objgen_636288, CodeGen_UpdateObject) reserved here.
typedef struct PS2RegVarNode {
    struct PS2RegVarNode* next;
    Object* object;
    SInt32 unk8;
    void* info; // VarInfo: requested class at +0x2E, register at +0x32
} PS2RegVarNode;
#if MWCC_CORE == MWCC_CORE_B233 // 2.3.3's VarInfo: class +0x26, register +0x28
#define REGVAR_CLASS(vi) (((VarInfo*)(vi))->rclass)
#define REGVAR_REG(vi) (((VarInfo*)(vi))->reg)
#else
#define REGVAR_CLASS(vi) (*(char*)PS2_VARINFO_AT(vi, 0x2E))
#define REGVAR_REG(vi) (*(SInt16*)PS2_VARINFO_AT(vi, 0x32))
#endif
extern PS2RegVarNode* ps2_objgen_636288;
extern SInt32 ps2_regquota_636150[7]; // registers kept back per class
extern void func_004C5940(SInt32 err, ...); // MIPSError.c: an error
extern void func_004C5890(SInt32 err, ...); // MIPSError.c: a warning

inline char classletter(char rclass) {
    switch (rclass) {
        case 5:
        case 6:
            return 'v';
        case 0:
            return 'r';
        case 1:
            return 'f';
        default:
            CError_Internal("RegisterInfo.c", CError_B145_LINE(45));
            return '?';
    }
}

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
BE_NOINLINE void func_004B8C50(void) {
#else
__declspec(noinline) void func_004B8C50(void) {
#endif
    int i;
    int j;
    RegClass301 rclass;
    SInt32 limit;
    Boolean vu;
    SInt32 nfree;
    PS2RegVarNode* node;
    void* vi;
    char cls;
    SInt32 reg;
    SInt32 found;
    SInt32 hit;
    char name[2];

    data_006242D8[0] = "GPR";
    data_00625214[0] = "r%ld";
    data_006242D8[1] = "FPR";
    data_00625214[1] = "f%ld";
    data_006242D8[2] = "SPECIAL";
    data_00625214[2] = "#%ld";
    data_006242D8[3] = "COPROC2_i";
    data_00625214[3] = "vi%ld";
    data_006242D8[4] = "COPROC2_ii";
    data_00625214[4] = "vi%ld";
    data_006242D8[5] = "COPROC2_f";
    data_00625214[5] = "vf%ld";
    data_006242D8[6] = "COPROC2_special";
    data_00625214[6] = "COPROC2_%ld";

    data_00624744[0] = 32;
    data_00624744[1] = 32;
    data_00624744[2] = 32;
    data_00624744[3] = 16;
    data_00624744[4] = 32;
    data_00624744[5] = 32;
    data_00624744[6] = 32;

    limit = -1;
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    if (COPTS_X.mips_option43) {
        limit = COPTS_X.function_align16;
#else
    if (copts.mips_option43) {
        limit = copts.function_align16;
#endif
        if (limit < 0 || limit > 25) {
            limit = 25;
        }
    }

    data_0060FEE8[0][0] = 2; // $zero
    data_0060FEE8[0][1] = 2; // $at
    data_0060FEE8[0][26] = 2; // $k0
    data_0060FEE8[0][27] = 2; // $k1
    data_0060FEE8[0][28] = 2; // $gp
    data_0060FEE8[0][29] = 2; // $sp
#if MWCC_CORE != MWCC_CORE_B233 // 2.3.3 (0x4ABBC9) leaves $ra to the allocator
    data_0060FEE8[0][31] = 2; // $ra
#endif
    if (data_00625EAE) {
        data_0060FEE8[0][30] = 2; // $fp
        data_00625E3E = 30;
    } else {
        data_00625E3E = 29;
    }
    if (copts.mips_option08) {
        data_0060FEE8[0][23] = 2; // $s7 base register
    }

    data_0060FEE8[3][0] = 2;
    data_0060FEE8[4][0] = 2;
    data_0060FEE8[5][0] = 2;
    for (i = 1; i < data_00624744[3]; i++) {
        data_0060FEE8[3][i] = 0;
    }
    data_00624670[3] = 0;
    data_00624C1C[3] = 0;
    for (i = 1; i < data_00624744[4]; i++) {
        data_0060FEE8[4][i] = 0;
    }
    data_00624670[4] = 0;
    data_00624C1C[4] = 0;
    for (i = 1; i < data_00624744[5]; i++) {
        data_0060FEE8[5][i] = 0;
    }
    data_00624670[5] = 0;
    data_00624C1C[5] = 0;
    for (i = 0; i < data_00624744[6]; i++) {
        data_0060FEE8[6][i] = 2;
    }
    data_00624670[6] = 0;
    data_00624C1C[6] = 0;
    for (i = 0; i < data_00624744[1]; i++) {
        data_0060FEE8[1][i] = 0;
        if (!copts.floatsp32 && (i & 1)) {
            data_0060FEE8[1][i] = 2; // odd halves of double pairs
        }
    }
    for (i = 0; i < data_00624744[2]; i++) {
        data_0060FEE8[2][i] = 2;
    }

    data_00624670[0] = 0;
    data_0060EF70[0][data_00624670[0]++] = 16;
    data_0060EF70[0][data_00624670[0]++] = 17;
    data_0060EF70[0][data_00624670[0]++] = 18;
    data_0060EF70[0][data_00624670[0]++] = 19;
    data_0060EF70[0][data_00624670[0]++] = 20;
    data_0060EF70[0][data_00624670[0]++] = 21;
    data_0060EF70[0][data_00624670[0]++] = 22;
    if (!copts.mips_option08) {
        data_0060EF70[0][data_00624670[0]++] = 23;
    }
    if (!data_00625EAE) {
        data_0060EF70[0][data_00624670[0]++] = 30;
    }
    data_00624C1C[0] = data_00624670[0];
    data_00624670[1] = 0;
    for (i = 20; i <= 31; i++) {
        if (!data_0060FEE8[1][i]) {
            data_0060EF70[1][data_00624670[1]++] = i;
        }
    }
    data_00624C1C[1] = data_00624670[1];

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    vu = COPTS_X.mips_option43;
#else
    vu = copts.mips_option43;
#endif
    if (vu) {
        // VU0 floating-point registers 9..31 are callee-saved candidates
        data_00624670[5] = 0;
        ps2_regquota_636150[5] = 17;
        for (i = 9; i < 32; i++) {
            if (!data_0060FEE8[5][i]) {
                data_0060EF70[5][data_00624670[5]++] = i;
            }
        }
        data_00624C1C[5] = data_00624670[5];
        data_0060FEE8[6][1] = 0;
        data_0060FEE8[6][2] = 0;
        data_0060FEE8[6][4] = 0;
        data_0060FEE8[6][3] = 0;
        data_00624670[6] = 0;
        ps2_regquota_636150[6] = data_00624744[6] * 30 / 100;
        for (i = 0; i < ps2_regquota_636150[6]; i++) {
            if (!data_0060FEE8[6][i]) {
                data_0060EF70[6][data_00624670[6]++] = i;
            }
        }
        data_00624C1C[6] = data_00624670[6];
        ps2_regquota_636150[0] = data_00624670[0] ? data_00624670[0] * 30 / 100 : 0;
        ps2_regquota_636150[1] = data_00624670[1] ? data_00624670[1] * 30 / 100 : 0;
        ps2_regquota_636150[3] = data_00624670[3];
        ps2_regquota_636150[4] = data_00624670[4];
    }

    for (rclass = 0; rclass < 7; rclass++) {
        data_006241E0[rclass] = 0;
        for (i = 0; i < data_00624744[rclass]; i++) {
            if (data_0060FEE8[rclass][i]) {
                continue;
            }
            for (j = 0; j < data_00624670[rclass]; j++) {
                if (i == data_0060EF70[rclass][j]) {
                    goto next;
                }
            }
            data_0060E038[rclass][data_006241E0[rclass]++] = i;
next:;
        }
    }

    if (vu) {
        nfree = 0;
        for (node = ps2_objgen_636288; node; node = node->next) {
            vi = node->info;
            cls = REGVAR_CLASS(vi);
            if (cls == 5 && !REGVAR_REG(vi)) {
                continue;
            }
            if (!cls && !REGVAR_REG(vi)) {
                continue;
            }
            reg = REGVAR_REG(vi);
            if (data_0060FEE8[cls][reg]) {
                name[0] = classletter(cls);
                name[1] = 0;
                func_004C5940(0x18, name, REGVAR_REG(node->info));
                continue;
            }
            found = 0;
            if (cls == 5) {
                if (REGVAR_REG(vi) > limit) {
                    func_004C5940(0x1B);
                } else {
                    data_0060FEE8[cls][reg] = 2;
                    found = 1;
                    hit = 0;
                    vi = node->info;
                    for (j = 0; j < data_00624670[REGVAR_CLASS(vi)]; j++) {
                        if (REGVAR_REG(vi) == data_0060EF70[REGVAR_CLASS(vi)][j]) {
                            data_00625478[REGVAR_CLASS(vi)]++;
                            data_00624C1C[REGVAR_CLASS(node->info)]--;
                            hit = 1;
                            if (data_00624C1C[REGVAR_CLASS(node->info)] < 0) {
                                data_00624C1C[REGVAR_CLASS(node->info)] = 0;
                            }
                            break;
                        }
                    }
                    if (!hit) {
                        nfree++;
                    }
                }
            } else {
                for (j = 0; j < data_00624670[cls]; j++) {
                    if (REGVAR_REG(vi) == data_0060EF70[cls][j]) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
                        if (data_00625478[REGVAR_CLASS(vi)] <
                            ps2_regquota_636150[REGVAR_CLASS(vi)]) {
#else
                        if (data_00625478[REGVAR_CLASS(vi)] <
                            ps2_regquota_636150[REGVAR_CLASS(vi)]) {
#endif
                            data_0060FEE8[cls][reg] = 2;
                            data_00625478[REGVAR_CLASS(node->info)]++;
                            data_00624C1C[REGVAR_CLASS(node->info)]--;
                            found = 1;
                            if (data_00624C1C[REGVAR_CLASS(node->info)] < 0) {
                                data_00624C1C[REGVAR_CLASS(node->info)] = 0;
                            }
                        } else {
                            name[0] = classletter(cls);
                            name[1] = 0;
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
                            func_004C5940(
                                0x1D, name, ps2_regquota_636150[REGVAR_CLASS(node->info)]
                            );
#else
                            func_004C5940(
                                0x1D, name, ps2_regquota_636150[REGVAR_CLASS(node->info)]
                            );
#endif
                        }
                        break;
                    }
                }
            }
            if (!found) {
                func_004C5940(0x19);
            }
        }
        if (nfree > 6) {
            func_004C5890(0x1A);
        }
    }
}
#else
void func_004B8C50(void) {
    int i;
    int j;
    RegClass301 rclass;

    data_006242D8[0] = "GPR";
    data_00625214[0] = "r%ld";
    data_006242D8[1] = "FPR";
    data_00625214[1] = "f%ld";
    data_006242D8[2] = "SPECIAL";
    data_00625214[2] = "#%ld";
    data_006242D8[3] = "COPROC2_i";
    data_00625214[3] = "vi%ld";
    data_006242D8[4] = "COPROC2_ii";
    data_00625214[4] = "vi%ld";
    data_006242D8[5] = "COPROC2_f";
    data_00625214[5] = "vf%ld";
    data_006242D8[6] = "COPROC2_special";
    data_00625214[6] = "COPROC2_%ld";

    data_00624744[0] = 32;
    data_00624744[1] = 32;
    data_00624744[2] = 32;
    data_00624744[5] = 0x80;
    data_00624744[6] = 0x90;

    data_0060FEE8[0][0] = 2; // $zero
    data_0060FEE8[0][1] = 2; // $at
    data_0060FEE8[0][26] = 2; // $k0
    data_0060FEE8[0][27] = 2; // $k1
    data_0060FEE8[0][28] = 2; // $gp
    data_0060FEE8[0][29] = 2; // $sp
    data_0060FEE8[0][31] = 2; // $ra
    if (data_00625EAE) {
        data_0060FEE8[0][30] = 2; // $fp
        data_00625E3E = 30;
    } else {
        data_00625E3E = 29;
    }
    if (copts.mips_option08) {
        data_0060FEE8[0][23] = 2; // $s7 base register
    }

    data_0060FEE8[3][0] = 2;
    data_0060FEE8[4][0] = 2;
    for (i = 1; i < data_00624744[3]; i++) {
        data_0060FEE8[3][i] = 0;
    }
    data_00624670[3] = 0;
    data_00624C1C[3] = 0;
    for (i = 1; i < data_00624744[4]; i++) {
        data_0060FEE8[4][i] = 0;
    }
    data_00624670[4] = 0;
    data_00624C1C[4] = 0;
    for (i = 1; i < data_00624744[5]; i++) {
        data_0060FEE8[5][i] = 0;
    }
    data_0060FEE8[5][0] = 0;
    data_00624670[5] = 0;
    data_00624C1C[5] = 0;
    for (i = 0; i < data_00624744[6]; i++) {
#if MWCCPSP_NATIVE
        // 3.0.1 bug: class 6 has 0x90 registers, a row 0x80 bytes, so this
        // runs 16 bytes past the table (over member_fileoffset, which is
        // set before use). Natively the bytes land in the table's padding.
        (&data_0060FEE8[6][0])[i] = 2;
#else
        data_0060FEE8[6][i] = 2;
#endif
    }
    data_00624670[6] = 0;
    data_00624C1C[6] = 0;
    for (i = 0; i < data_00624744[1]; i++) {
        data_0060FEE8[1][i] = 0;
        if (!copts.floatsp32 && (i & 1)) {
            data_0060FEE8[1][i] = 2; // odd halves of double pairs
        }
    }
    for (i = 0; i < data_00624744[2]; i++) {
        data_0060FEE8[2][i] = 2;
    }

    // callee-saved: $s0-$s6, $s7 unless it is a base register, $fp unless
    // it is the frame pointer
    data_00624670[0] = 0;
    data_0060EF70[0][data_00624670[0]++] = 16;
    data_0060EF70[0][data_00624670[0]++] = 17;
    data_0060EF70[0][data_00624670[0]++] = 18;
    data_0060EF70[0][data_00624670[0]++] = 19;
    data_0060EF70[0][data_00624670[0]++] = 20;
    data_0060EF70[0][data_00624670[0]++] = 21;
    data_0060EF70[0][data_00624670[0]++] = 22;
    if (!copts.mips_option08) {
        data_0060EF70[0][data_00624670[0]++] = 23;
    }
    if (!data_00625EAE) {
        data_0060EF70[0][data_00624670[0]++] = 30;
    }
    data_00624C1C[0] = data_00624670[0];
    // callee-saved: $f20-$f31 that are usable
    data_00624670[1] = 0;
    for (i = 20; i <= 31; i++) {
        if (!data_0060FEE8[1][i]) {
            data_0060EF70[1][data_00624670[1]++] = i;
        }
    }
    data_00624C1C[1] = data_00624670[1];

    for (rclass = 0; rclass < 7; rclass++) {
        data_006241E0[rclass] = 0;
        for (i = 0; i < data_00624744[rclass]; i++) {
            if (data_0060FEE8[rclass][i]) {
                continue;
            }
            for (j = 0; j < data_00624670[rclass]; j++) {
                if (i == data_0060EF70[rclass][j]) {
                    goto next;
                }
            }
            data_0060E038[rclass][data_006241E0[rclass]++] = i;
next:;
        }
    }
}
#endif

#if MWCCPS2 && !MWCC_CORE
// b210 0x473710 / b198 0x4736C0: a register class's letter in register names
char GetRegisterClassName(char rclass) {
    switch (rclass) {
        case 5:
        case 6:
            return 'v';
        case 0:
            return 'r';
        case 1:
            return 'f';
        default:
            CError_Internal("RegisterInfo.c", 45);
            return '?';
    }
}
#endif
