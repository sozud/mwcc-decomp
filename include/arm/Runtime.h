#ifndef ARM_RUNTIME_H
#define ARM_RUNTIME_H

// mwccarm b137's runtime routines (Runtime.c): the helper functions the code generator calls for
// what ARM cannot do inline, by their index in the table at 0x5E03B8
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// clang-format off
enum {
    RT_ALLOCA, // 0x00 __alloca
    RT_MEMCPY, // 0x01 __memcpy
    RT_CLEAR, // 0x02 __builtin__clear
    RT_VLA_ALLOC, // 0x03 __builtin__vla_alloc
    RT_VLA_FREE, // 0x04 __builtin__vla_free
    RT_FADD, // 0x05 _fadd
    RT_FSUB, // 0x06 _fsub
    RT_FRSB, // 0x07 _frsb
    RT_FMUL, // 0x08 _fmul
    RT_FDIV, // 0x09 _fdiv
    RT_FRDIV, // 0x0A _frdiv
    RT_FREM, // 0x0B _frem
    RT_FRND, // 0x0C _frnd
    RT_FSQRT, // 0x0D _fsqrt
    RT_DADD, // 0x0E _dadd
    RT_DSUB, // 0x0F _dsub
    RT_DRSB, // 0x10 _drsb
    RT_DMUL, // 0x11 _dmul
    RT_DDIV, // 0x12 _ddiv
    RT_DRDIV, // 0x13 _drdiv
    RT_DREM, // 0x14 _drem
    RT_DRND, // 0x15 _drnd
    RT_DSQRT, // 0x16 _dsqrt
    RT_F2D, // 0x17 _f2d
    RT_D2F, // 0x18 _d2f
    RT_FFLT, // 0x19 _fflt
    RT_FFLTU, // 0x1A _ffltu
    RT_DFLT, // 0x1B _dflt
    RT_DFLTU, // 0x1C _dfltu
    RT_FFIX, // 0x1D _ffix
    RT_FFIX_R, // 0x1E _ffix_r
    RT_FFIXU, // 0x1F _ffixu
    RT_FFIXU_R, // 0x20 _ffixu_r
    RT_DFIX, // 0x21 _dfix
    RT_DFIX_R, // 0x22 _dfix_r
    RT_DFIXU, // 0x23 _dfixu
    RT_DFIXU_R, // 0x24 _dfixu_r
    RT_LL_STO_F, // 0x25 _ll_sto_f
    RT_LL_UTO_F, // 0x26 _ll_uto_f
    RT_LL_STO_D, // 0x27 _ll_sto_d
    RT_LL_UTO_D, // 0x28 _ll_uto_d
    RT_LL_SFROM_F, // 0x29 _ll_sfrom_f
    RT_LL_SFROM_F_R, // 0x2A _ll_sfrom_f_r
    RT_LL_UFROM_F, // 0x2B _ll_ufrom_f
    RT_LL_UFROM_F_R, // 0x2C _ll_ufrom_f_r
    RT_LL_SFROM_D, // 0x2D _ll_sfrom_d
    RT_LL_SFROM_D_R, // 0x2E _ll_sfrom_d_r
    RT_LL_UFROM_D, // 0x2F _ll_ufrom_d
    RT_LL_UFROM_D_R, // 0x30 _ll_ufrom_d_r
    RT_FCMPEQ, // 0x31 _fcmpeq
    RT_FCMPGE, // 0x32 _fcmpge
    RT_FCMPLE, // 0x33 _fcmple
    RT_FEQ, // 0x34 _feq
    RT_FNEQ, // 0x35 _fneq
    RT_FGEQ, // 0x36 _fgeq
    RT_FGR, // 0x37 _fgr
    RT_FLEQ, // 0x38 _fleq
    RT_FLS, // 0x39 _fls
    RT_DCMPEQ, // 0x3A _dcmpeq
    RT_DCMPGE, // 0x3B _dcmpge
    RT_DCMPLE, // 0x3C _dcmple
    RT_DEQ, // 0x3D _deq
    RT_DNEQ, // 0x3E _dneq
    RT_DGEQ, // 0x3F _dgeq
    RT_DGR, // 0x40 _dgr
    RT_DLEQ, // 0x41 _dleq
    RT_DLS, // 0x42 _dls
    RT_LL_CMPEQ, // 0x43 _ll_cmpeq
    RT_LL_CMPNE, // 0x44 _ll_cmpne
    RT_LL_SCMPGE, // 0x45 _ll_scmpge
    RT_LL_SCMPGT, // 0x46 _ll_scmpgt
    RT_LL_SCMPLE, // 0x47 _ll_scmple
    RT_LL_SCMPLT, // 0x48 _ll_scmplt
    RT_LL_UCMPGE, // 0x49 _ll_ucmpge
    RT_LL_UCMPGT, // 0x4A _ll_ucmpgt
    RT_LL_UCMPLE, // 0x4B _ll_ucmple
    RT_LL_UCMPLT, // 0x4C _ll_ucmplt
    RT_LL_MUL, // 0x4D _ll_mul
    RT_ULL_MUL, // 0x4E _ull_mul
    RT_LL_SDIV, // 0x4F _ll_sdiv
    RT_LL_UDIV, // 0x50 _ll_udiv
    RT_LL_MOD, // 0x51 _ll_mod
    RT_ULL_MOD, // 0x52 _ull_mod
    RT_LL_SSHR, // 0x53 _ll_sshr
    RT_LL_USHR, // 0x54 _ll_ushr
    RT_LL_SHL, // 0x55 _ll_shl
    RT_ULL_SHL, // 0x56 _ll_shl
    RT_S32_DIV, // 0x57 _s32_div_f
    RT_U32_DIV, // 0x58 _u32_div_f
    RT_S32_MOD, // 0x59 _s32_div_f
    RT_U32_MOD, // 0x5A _u32_div_f
    RT_CALL_VIA_R0, // 0x5B __call_via_r0
    RT_CALL_VIA_R1, // 0x5C __call_via_r1
    RT_CALL_VIA_R2, // 0x5D __call_via_r2
    RT_CALL_VIA_R3, // 0x5E __call_via_r3
    RT_CALL_VIA_R4, // 0x5F __call_via_r4
    RT_CALL_VIA_R5, // 0x60 __call_via_r5
    RT_CALL_VIA_R6, // 0x61 __call_via_r6
    RT_CALL_VIA_R7, // 0x62 __call_via_r7
    RT_PROFILE_ENTRY, // 0x63 __PROFILE_ENTRY
    RT_PROFILE_EXIT, // 0x64 __PROFILE_EXIT
    RT_ARMLET_STARTUP, // 0x65 __ARMlet_Startup__
    RT_COUNT
};
// clang-format on

extern void CodeGen_SetupRuntimeObjects(void); // 0x488150
extern Boolean CodeGen_ReInitRuntimeObjects(Boolean is_precompiler); // 0x4881C0
extern Boolean CodeGen_IsPublicRuntimeObject(Object* obj); // 0x488220
extern Boolean CodeGen_IsArithmeticRuntimeObject(Object* obj); // 0x488240
extern Object* CodeGen_GetRuntimeObject(int which); // 0x488280
extern int CodeGen_IsRuntimeCall(ENode* expr); // 0x4882A0
extern void CodeGen_GenRuntimeCall(ENode* expr); // 0x4885A0

#ifdef __cplusplus
}
#endif

#endif
