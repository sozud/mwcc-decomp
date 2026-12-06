// mwccarm b137's Runtime.c (0x4880E0..0x488670): the runtime routines. A table names each helper
// the code generator calls (float and double arithmetic, comparisons and conversions, long long
// arithmetic, comparisons and shifts, 32-bit division, the call-via-register thunks, profiling) by
// its index (include/arm/Runtime.h); the first five (__alloca, __memcpy, __builtin__clear,
// __builtin__vla_alloc/_free) are public: their objects are in the global scope, carry
// TypeFunc flag 0x200 and their index, and the code generator expands their calls inline.
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CParser.h"
#include "compiler/CScope.h"
#include "compiler/CompilerTools.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include "arm/CodeGenExprs.h"
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "arm/Runtime.h"

// b137 calls CInt64's header functions out of line here
#pragma dont_inline on

extern Boolean b137_data_006464A5; // no call but of runtime routines (a leaf function)
extern TypePointer char_ptr; // CParser.c (0x5C43D2)
extern Object* CParser_FindPublicRuntimeObject(HashNameNode* name); // CParser.c (0x443B30)

#pragma pack(push, 2)
typedef struct RuntimeFunc {
    UInt8 ispublic; // its calls are expanded inline (CodeGen_GenRuntimeCall)
    char* name;
    Type* rettype;
    int argcount;
    Type* args[3];
    Object* object;
} RuntimeFunc;
#pragma pack(pop)

// 0x5E03B8
// clang-format off
static RuntimeFunc runtime_funcs[RT_COUNT] = {
    {1, "__alloca", TYPE(&void_ptr), 1, {TYPE(&stunsignedint)}}, // RT_ALLOCA
    {1, "__memcpy", TYPE(&void_ptr), 3, {TYPE(&void_ptr), TYPE(&void_ptr), TYPE(&stunsignedlong)}}, // RT_MEMCPY
    {1, "__builtin__clear", TYPE(&void_ptr), 2, {TYPE(&void_ptr), TYPE(&stunsignedlong)}}, // RT_CLEAR
    {1, "__builtin__vla_alloc", TYPE(&void_ptr), 1, {TYPE(&stunsignedint)}}, // RT_VLA_ALLOC
    {1, "__builtin__vla_free", &stvoid, 1, {TYPE(&void_ptr)}}, // RT_VLA_FREE
    {0, "_fadd", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FADD
    {0, "_fsub", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FSUB
    {0, "_frsb", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FRSB
    {0, "_fmul", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FMUL
    {0, "_fdiv", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FDIV
    {0, "_frdiv", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FRDIV
    {0, "_frem", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FREM
    {0, "_frnd", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FRND
    {0, "_fsqrt", TYPE(&stfloat), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FSQRT
    {0, "_dadd", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DADD
    {0, "_dsub", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DSUB
    {0, "_drsb", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DRSB
    {0, "_dmul", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DMUL
    {0, "_ddiv", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DDIV
    {0, "_drdiv", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DRDIV
    {0, "_drem", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DREM
    {0, "_drnd", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DRND
    {0, "_dsqrt", TYPE(&stdouble), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DSQRT
    {0, "_f2d", TYPE(&stdouble), 1, {TYPE(&stfloat)}}, // RT_F2D
    {0, "_d2f", TYPE(&stfloat), 1, {TYPE(&stdouble)}}, // RT_D2F
    {0, "_fflt", TYPE(&stfloat), 1, {TYPE(&stsignedint)}}, // RT_FFLT
    {0, "_ffltu", TYPE(&stfloat), 1, {TYPE(&stunsignedint)}}, // RT_FFLTU
    {0, "_dflt", TYPE(&stdouble), 1, {TYPE(&stsignedint)}}, // RT_DFLT
    {0, "_dfltu", TYPE(&stdouble), 1, {TYPE(&stunsignedint)}}, // RT_DFLTU
    {0, "_ffix", TYPE(&stsignedint), 1, {TYPE(&stfloat)}}, // RT_FFIX
    {0, "_ffix_r", TYPE(&stsignedint), 1, {TYPE(&stfloat)}}, // RT_FFIX_R
    {0, "_ffixu", TYPE(&stunsignedint), 1, {TYPE(&stfloat)}}, // RT_FFIXU
    {0, "_ffixu_r", TYPE(&stunsignedint), 1, {TYPE(&stfloat)}}, // RT_FFIXU_R
    {0, "_dfix", TYPE(&stsignedint), 1, {TYPE(&stdouble)}}, // RT_DFIX
    {0, "_dfix_r", TYPE(&stsignedint), 1, {TYPE(&stdouble)}}, // RT_DFIX_R
    {0, "_dfixu", TYPE(&stunsignedint), 1, {TYPE(&stdouble)}}, // RT_DFIXU
    {0, "_dfixu_r", TYPE(&stunsignedint), 1, {TYPE(&stdouble)}}, // RT_DFIXU_R
    {0, "_ll_sto_f", TYPE(&stfloat), 1, {TYPE(&stsignedlonglong)}}, // RT_LL_STO_F
    {0, "_ll_uto_f", TYPE(&stfloat), 1, {TYPE(&stunsignedlonglong)}}, // RT_LL_UTO_F
    {0, "_ll_sto_d", TYPE(&stdouble), 1, {TYPE(&stsignedlonglong)}}, // RT_LL_STO_D
    {0, "_ll_uto_d", TYPE(&stdouble), 1, {TYPE(&stunsignedlonglong)}}, // RT_LL_UTO_D
    {0, "_ll_sfrom_f", TYPE(&stsignedlonglong), 1, {TYPE(&stfloat)}}, // RT_LL_SFROM_F
    {0, "_ll_sfrom_f_r", TYPE(&stsignedlonglong), 1, {TYPE(&stfloat)}}, // RT_LL_SFROM_F_R
    {0, "_ll_ufrom_f", TYPE(&stunsignedlonglong), 1, {TYPE(&stfloat)}}, // RT_LL_UFROM_F
    {0, "_ll_ufrom_f_r", TYPE(&stunsignedlonglong), 1, {TYPE(&stfloat)}}, // RT_LL_UFROM_F_R
    {0, "_ll_sfrom_d", TYPE(&stsignedlonglong), 1, {TYPE(&stdouble)}}, // RT_LL_SFROM_D
    {0, "_ll_sfrom_d_r", TYPE(&stsignedlonglong), 1, {TYPE(&stdouble)}}, // RT_LL_SFROM_D_R
    {0, "_ll_ufrom_d", TYPE(&stunsignedlonglong), 1, {TYPE(&stdouble)}}, // RT_LL_UFROM_D
    {0, "_ll_ufrom_d_r", TYPE(&stunsignedlonglong), 1, {TYPE(&stdouble)}}, // RT_LL_UFROM_D_R
    {0, "_fcmpeq", &stvoid, 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FCMPEQ
    {0, "_fcmpge", &stvoid, 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FCMPGE
    {0, "_fcmple", &stvoid, 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FCMPLE
    {0, "_feq", TYPE(&stsignedint), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FEQ
    {0, "_fneq", TYPE(&stsignedint), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FNEQ
    {0, "_fgeq", TYPE(&stsignedint), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FGEQ
    {0, "_fgr", TYPE(&stsignedint), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FGR
    {0, "_fleq", TYPE(&stsignedint), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FLEQ
    {0, "_fls", TYPE(&stsignedint), 2, {TYPE(&stfloat), TYPE(&stfloat)}}, // RT_FLS
    {0, "_dcmpeq", &stvoid, 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DCMPEQ
    {0, "_dcmpge", &stvoid, 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DCMPGE
    {0, "_dcmple", &stvoid, 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DCMPLE
    {0, "_deq", TYPE(&stsignedint), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DEQ
    {0, "_dneq", TYPE(&stsignedint), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DNEQ
    {0, "_dgeq", TYPE(&stsignedint), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DGEQ
    {0, "_dgr", TYPE(&stsignedint), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DGR
    {0, "_dleq", TYPE(&stsignedint), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DLEQ
    {0, "_dls", TYPE(&stsignedint), 2, {TYPE(&stdouble), TYPE(&stdouble)}}, // RT_DLS
    {0, "_ll_cmpeq", TYPE(&stsignedint), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_LL_CMPEQ
    {0, "_ll_cmpne", TYPE(&stsignedint), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_LL_CMPNE
    {0, "_ll_scmpge", TYPE(&stsignedint), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedlonglong)}}, // RT_LL_SCMPGE
    {0, "_ll_scmpgt", TYPE(&stsignedint), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedlonglong)}}, // RT_LL_SCMPGT
    {0, "_ll_scmple", TYPE(&stsignedint), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedlonglong)}}, // RT_LL_SCMPLE
    {0, "_ll_scmplt", TYPE(&stsignedint), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedlonglong)}}, // RT_LL_SCMPLT
    {0, "_ll_ucmpge", TYPE(&stsignedint), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_LL_UCMPGE
    {0, "_ll_ucmpgt", TYPE(&stsignedint), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_LL_UCMPGT
    {0, "_ll_ucmple", TYPE(&stsignedint), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_LL_UCMPLE
    {0, "_ll_ucmplt", TYPE(&stsignedint), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_LL_UCMPLT
    {0, "_ll_mul", TYPE(&stsignedlonglong), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedlonglong)}}, // RT_LL_MUL
    {0, "_ull_mul", TYPE(&stunsignedlonglong), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_ULL_MUL
    {0, "_ll_sdiv", TYPE(&stsignedlonglong), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedlonglong)}}, // RT_LL_SDIV
    {0, "_ll_udiv", TYPE(&stunsignedlonglong), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_LL_UDIV
    {0, "_ll_mod", TYPE(&stsignedlonglong), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedlonglong)}}, // RT_LL_MOD
    {0, "_ull_mod", TYPE(&stunsignedlonglong), 2, {TYPE(&stunsignedlonglong), TYPE(&stunsignedlonglong)}}, // RT_ULL_MOD
    {0, "_ll_sshr", TYPE(&stsignedlonglong), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedint)}}, // RT_LL_SSHR
    {0, "_ll_ushr", TYPE(&stunsignedlonglong), 2, {TYPE(&stunsignedlonglong), TYPE(&stsignedint)}}, // RT_LL_USHR
    {0, "_ll_shl", TYPE(&stsignedlonglong), 2, {TYPE(&stsignedlonglong), TYPE(&stsignedint)}}, // RT_LL_SHL
    {0, "_ll_shl", TYPE(&stunsignedlonglong), 2, {TYPE(&stunsignedlonglong), TYPE(&stsignedint)}}, // RT_ULL_SHL
    {0, "_s32_div_f", TYPE(&stsignedint), 2, {TYPE(&stsignedint), TYPE(&stsignedint)}}, // RT_S32_DIV
    {0, "_u32_div_f", TYPE(&stunsignedint), 2, {TYPE(&stunsignedint), TYPE(&stunsignedint)}}, // RT_U32_DIV
    {0, "_s32_div_f", TYPE(&stsignedint), 2, {TYPE(&stsignedint), TYPE(&stsignedint)}}, // RT_S32_MOD
    {0, "_u32_div_f", TYPE(&stunsignedint), 2, {TYPE(&stunsignedint), TYPE(&stunsignedint)}}, // RT_U32_MOD
    {0, "__call_via_r0", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R0
    {0, "__call_via_r1", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R1
    {0, "__call_via_r2", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R2
    {0, "__call_via_r3", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R3
    {0, "__call_via_r4", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R4
    {0, "__call_via_r5", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R5
    {0, "__call_via_r6", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R6
    {0, "__call_via_r7", &stvoid, 0, {NULL}}, // RT_CALL_VIA_R7
    {0, "__PROFILE_ENTRY", &stvoid, 1, {TYPE(&char_ptr)}}, // RT_PROFILE_ENTRY
    {0, "__PROFILE_EXIT", &stvoid, 0, {NULL}}, // RT_PROFILE_EXIT
    {0, "__ARMlet_Startup__", &stvoid, 0, {NULL}}, // RT_ARMLET_STARTUP
};
// clang-format on

// 0x4880E0: the routine's function object
static void make_runtime_func(RuntimeFunc* rt) {
    if (rt->argcount > 3) {
        CError_Internal("Runtime.c", 159);
    }
    rt->object = CParser_NewRTFunc(
        rt->rettype, NULL, 0, rt->argcount, rt->args[0], rt->args[1], rt->args[2], rt->object
    );
    rt->object->name = GetHashNameNode(rt->name);
}

// 0x488130: a public routine goes in the global scope with its index
static void make_public(RuntimeFunc* rt, int which) {
    Object* obj = rt->object;
    TYPE_FUNC(obj->type)->flags |= 0x200;
    obj->u.func.u.intrinsicid = which;
    CScope_AddGlobalObject(obj);
}

// 0x488150
void CodeGen_SetupRuntimeObjects(void) {
    RuntimeFunc* rt;
    int i;
    Object* obj;

    for (i = 0, rt = runtime_funcs; i < RT_COUNT; i++, rt++) {
        make_runtime_func(rt);
        if (rt->ispublic) {
            make_public(rt, i);
        }
    }
    if (!(obj = runtime_funcs[RT_MEMCPY].object)) {
        CError_Internal("Runtime.c", 212);
    }
    // __memcpy's source is const
    TYPE_FUNC(obj->type)->args->next->qual |= Q_CONST;
}

// 0x4881C0: after a precompiled header, the public routines are found again (or made) and the
// others get their names back
Boolean CodeGen_ReInitRuntimeObjects(Boolean is_precompiler) {
    RuntimeFunc* rt;
    int i;

    if (is_precompiler) {
        for (i = 0, rt = runtime_funcs; i < RT_COUNT; i++, rt++) {
            if (rt->ispublic) {
                if (!(rt->object = CParser_FindPublicRuntimeObject(GetHashNameNode(rt->name)))) {
                    make_runtime_func(rt);
                    make_public(rt, i);
                }
            } else {
                rt->object->name = GetHashNameNode(rt->name);
            }
        }
    }
    return 1;
}

// 0x488220
Boolean CodeGen_IsPublicRuntimeObject(Object* obj) {
    return obj->datatype == DFUNC && (TYPE_FUNC(obj->type)->flags & 0x200);
}

// 0x488240: a float, double, long long or division routine
Boolean CodeGen_IsArithmeticRuntimeObject(Object* obj) {
    int i;

    if (!obj) {
        return 0;
    }
    for (i = RT_FADD; i <= RT_U32_MOD; i++) {
        if (obj == runtime_funcs[i].object) {
            return 1;
        }
    }
    return 0;
}

// 0x488280
Object* CodeGen_GetRuntimeObject(int which) {
    return runtime_funcs[which].object;
}

// 0x4882A0: a call of a public routine
int CodeGen_IsRuntimeCall(ENode* expr) {
    ENode* funcref = expr->data.funccall.funcref;
    return funcref->type == EOBJREF && CodeGen_IsPublicRuntimeObject(funcref->data.objref);
}

// 0x4882D0: __alloca(n)
static SInt32 gen_alloca(ENode* size) {
    SInt32 reg = ALLOC_REG();

    if (size->type == EINTCONST) {
        emitpcode(PC_ALLOCAI, reg, CInt64_GetULong(&size->data.intval));
    } else {
        GEN_EXPR(size);
        emitpcode(PC_ALLOCA, reg, size->reg);
    }
    return reg;
}

// 0x488330: __builtin__vla_alloc(n)
static SInt32 gen_vla_alloc(ENode* size) {
    SInt32 reg = ALLOC_REG();

    GEN_EXPR(size);
    emitpcode(PC_VLAALLOC, reg, size->reg);
    return reg;
}

// 0x488370: __builtin__vla_free(p)
static SInt32 gen_vla_free(ENode* ptr) {
    GEN_EXPR(ptr);
    emitpcode(PC_VLAFREE, ptr->reg);
    return 0;
}

// 0x4883A0: __memcpy(dst, src, n) with a constant n: a block move, word by word when both are
// word-aligned objects
static SInt32 gen_memcpy(ENode* dst, ENode* src, ENode* size) {
    CGLocation dstloc;
    CGLocation srcloc;
    SInt32 n;
    SInt32 align;

    GEN_EXPR(dst);
    GEN_EXPR(src);
    if (size->type != EINTCONST) {
        CError_Internal("Runtime.c", 388);
    }
    n = CInt64_GetULong(&size->data.intval);
    if (!n) {
        return dst->reg;
    }
    dstloc.kind = LOC_REGISTER;
    dstloc.reg = dst->reg;
    dstloc.offset = 0;
    dstloc.obj = NULL;
    srcloc.kind = LOC_REGISTER;
    srcloc.reg = src->reg;
    srcloc.offset = 0;
    srcloc.obj = NULL;
    if (src->type == EOBJREF && dst->type == EOBJREF) {
        align = CMach_GetTypeAlign(dst->data.objref->type, 0);
        align |= CMach_GetTypeAlign(src->data.objref->type, 0) | src->data.addr.offset;
        align |= dst->data.addr.offset;
        if (!(align & 3)) {
            align = 4;
        } else if (!(align & 1)) {
            align = 2;
        } else {
            align = 1;
        }
    } else {
        align = 1;
    }
    return gen_block_move(&srcloc, gen_access_flags(src), &dstloc, gen_access_flags(dst), n, align);
}

// 0x4884D0: __builtin__clear(p, n) with a constant n
static SInt32 gen_clear(ENode* ptr, ENode* size) {
    CGLocation loc;
    SInt32 n;
    SInt32 align;

    GEN_EXPR(ptr);
    if (size->type != EINTCONST) {
        CError_Internal("Runtime.c", 442);
    }
    n = CInt64_GetULong(&size->data.intval);
    if (!n) {
        return ptr->reg;
    }
    loc.kind = LOC_REGISTER;
    loc.reg = ptr->reg;
    loc.offset = 0;
    loc.obj = NULL;
    if (ptr->type == EOBJREF) {
        align = CMach_GetTypeAlign(ptr->data.objref->type, 0) | ptr->data.addr.offset;
        if (!(align & 3)) {
            align = 4;
        } else if (!(align & 1)) {
            align = 2;
        } else {
            align = 1;
        }
    } else {
        align = 1;
    }
    return gen_block_clear(&loc, gen_access_flags(ptr), n, align);
}

// 0x4885A0: a call of a public routine, expanded inline (__memcpy with a variable size calls
// memcpy)
void CodeGen_GenRuntimeCall(ENode* expr) {
    ENode* funcref = expr->data.funccall.funcref;
    ENodeList* args = expr->data.funccall.args;
    HashNameNode* name;
    Object* obj;

    switch (funcref->data.objref->u.func.u.intrinsicid) {
        case RT_ALLOCA:
            expr->reg = gen_alloca(args->node);
            break;
        case RT_VLA_ALLOC:
            expr->reg = gen_vla_alloc(args->node);
            break;
        case RT_VLA_FREE:
            expr->reg = gen_vla_free(args->node);
            break;
        case RT_MEMCPY:
            if (args->next->next->node->type == EINTCONST) {
                expr->reg = gen_memcpy(args->node, args->next->node, args->next->next->node);
                break;
            }
            name = GetHashNameNode("memcpy");
            if (!(obj = CParser_FindPublicRuntimeObject(name))) {
                obj = CParser_NewCompilerDefFunctionObject();
                obj->name = name;
            }
            funcref->data.objref = obj;
            b137_data_006464A5 = 0;
            gen_funccall(expr);
            break;
        case RT_CLEAR:
            expr->reg = gen_clear(args->node, args->next->node);
            break;
        default:
            CError_Internal("Runtime.c", 521);
    }
}
