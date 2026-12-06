// mwccarm b137's CodeGenCalls.c (0x53B5E0..0x53BF30): function calls. The arguments go into
// r0-r3 and then the outgoing argument area at the stack pointer (gen_args assigns each its
// place); the call itself is CodeGenStmts.c's branch_subroutine; the result comes back in r0
// (and r1).
#include "arm/CodeGenExprs.h"
#include "arm/PCode.h"
#include "arm/Runtime.h"
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/enode.h"
#include "compiler/objects.h"
#include "compiler/types.h"

// where an argument goes (0x10 bytes)
typedef struct CGArg {
    struct CGArg* next; // +0x00
    ENode* expr; // +0x04
    SInt32 offset; // +0x08: in the outgoing argument area
    SInt16 reg; // +0x0C: the first argument register
    UInt8 flags; // +0x0E: CGARG_REGISTERS, CGARG_STACK or both (split)
    UInt8 unkF;
} CGArg;

#define CGARG_REGISTERS 1
#define CGARG_STACK 2

static void gen_split_arg(CGArg* arg);
static SInt32 gen_virtual_address(TypeClass* tclass, SInt32 offset, SInt32 thisreg);
#define CGARG_SPLIT 3

extern SInt32 out_param_size; // the size of the outgoing argument area
extern Boolean b137_func_004728E0(UInt8 section);

// 0x53B5E0
static CGArg* new_arg(ENode* expr) {
    CGArg* arg = lalloc(sizeof(CGArg));
    arg->next = NULL;
    arg->expr = expr;
    arg->offset = -1;
    arg->reg = -1;
    arg->flags = 0;
    arg->unkF = 0;
    return arg;
}

// 0x53B610: the places of the arguments (all but skip), and the argument registers they use
static CGArg* gen_args(ENode* skip, ENodeList* args, UInt32* regmask) {
    CGArg* first;
    CGArg* arg;
    Type* type;
    SInt32 stack;
    SInt32 nregs;
    SInt32 words;
    SInt32 n;
    char rclass;

    first = NULL;
    for (rclass = 0; rclass < 1; rclass++) {
        regmask[rclass] = 0;
    }
    stack = 0;
    nregs = 0;
    for (; args; args = args->next) {
        if (args->node == skip) {
            continue;
        }
        type = args->node->rtype;
        if (type->size == 0) {
            type->size = 4;
        }
        if (first) {
            arg = arg->next = new_arg(args->node);
        } else {
            first = arg = new_arg(args->node);
        }
        if (nregs > 3) {
            arg->flags |= CGARG_STACK;
            arg->offset = stack;
            stack = (stack + type->size + 3) & ~3;
            continue;
        }
        words = (type->size >> 2) + ((type->size & 3) != 0);
        if (nregs + words - 1 <= 3) {
            arg->flags |= CGARG_REGISTERS;
            arg->reg = nregs;
            n = words;
        } else {
            // the first words in the last registers, the rest on the stack
            arg->offset = stack;
            stack = ((stack + type->size + 3) & ~3) - (4 - nregs) * 4;
            arg->flags |= CGARG_SPLIT;
            arg->reg = nregs;
            n = 4 - nregs;
        }
        regmask[0] |= ((1 << n) - 1) << nregs;
        nregs += words;
    }
    if (stack > out_param_size) {
        out_param_size = stack;
    }
    return first;
}

// 0x53B770: the mask of n argument registers from the argument's first
static UInt32 arg_regmask(SInt32 n, CGArg* arg) {
    UInt32 mask = 0;
    if (n <= 0) {
        CError_Internal("CodeGenCalls.c", 152);
    }
    switch (n) {
        case 1:
            mask = 1 << arg->reg;
            break;
        case 2:
            mask = (1 << (arg->reg + 1)) | (1 << arg->reg);
            break;
        case 3:
            mask = (1 << (arg->reg + 1)) | (1 << arg->reg) | (1 << (arg->reg + 2));
            break;
        case 4:
            mask = (1 << (arg->reg + 1)) | (1 << arg->reg) | (1 << (arg->reg + 2)) |
                (1 << (arg->reg + 3));
            break;
        default:
            CError_Internal("CodeGenCalls.c", 162);
    }
    return mask;
}

// a value that one or two registers hold
#define IS_REGISTER_VALUE(type) \
    ((type)->type == TYPEINT || \
     (type)->type == TYPEENUM || \
     (type)->type == TYPEPOINTER || \
     ((type)->type == TYPEMEMBERPOINTER && (type)->size == 4) || \
     (type)->type == TYPEFLOAT)

// 0x53B850: an argument in registers (an aggregate loaded with ldm)
static void gen_register_arg(CGArg* arg) {
    ENode* expr = arg->expr;
    Type* type = expr->rtype;
    CGLocation src;
    CGLocation tmp;
    SInt32 words;
    UInt32 mask;
    SInt32 reg;

    if (IS_REGISTER_VALUE(type)) {
        GEN_EXPR(expr);
        emitpcode(PC_ICOPY, arg->reg, expr->reg);
        if (type->size > 4) {
            emitpcode(PC_ICOPY, arg->reg + 1, expr->regHi);
        }
        return;
    }
    if (expr->type != EINDIRECT) {
        CError_Internal("CodeGenCalls.c", 192);
    }
    gen_address(expr->data.monadic, &src);
    words = ((type->size + 3) & ~3) >> 2;
    mask = arg_regmask(words, arg);
    if (CMach_GetTypeAlign(type, 0) >= 4) {
        emitpcode(PC_ILDM, loc_to_register(&src), mask);
        set_memory_info(pclastblock->lastPCode, src.obj, NULL, gen_access_flags(expr));
        return;
    }
    // an aggregate that may be unaligned: copied below the stack pointer first
    reg = ALLOC_REG();
    emitpcode(PC_ISUBI, reg, 13, words * 4);
    tmp.kind = LOC_REGISTER;
    tmp.obj = NULL;
    tmp.offset = 0;
    tmp.reg = reg;
    tmp.index = 0;
    gen_block_move(&src, gen_access_flags(expr), &tmp, 0, type->size, CMach_GetTypeAlign(type, 0));
    emitpcode(PC_ILDM, reg, mask);
}

// 0x53B9F0: an argument in the outgoing argument area
static SInt32 gen_stack_arg(CGArg* arg) {
    ENode* expr = arg->expr;
    Type* type = expr->rtype;
    CGLocation src;
    CGLocation dst;

    if (IS_REGISTER_VALUE(type)) {
        GEN_EXPR(expr);
        emitpcode(PC_ISTWD, expr->reg, 13, arg->offset);
        if (type->size > 4) {
            emitpcode(PC_ISTWD, expr->regHi, 13, arg->offset + 4);
        }
        return 13;
    }
    if (expr->type != EINDIRECT) {
        CError_Internal("CodeGenCalls.c", 245);
    }
    dst.kind = LOC_REGISTER;
    dst.obj = NULL;
    dst.reg = 13;
    dst.offset = arg->offset;
    dst.index = 0;
    gen_address(expr->data.monadic, &src);
    gen_block_move(&src, gen_access_flags(expr), &dst, 0, type->size, CMach_GetTypeAlign(type, 0));
    return 0;
}

// 0x53BB10: an argument split between the last registers and the stack: a 64-bit scalar from its
// register pair, a struct moved below sp and loaded back into the registers with ldm
static void gen_split_arg(CGArg* arg) {
    ENode* expr = arg->expr;
    Type* type = expr->rtype;
    CGLocation dst;
    CGLocation src;
    SInt32 n;
    SInt32 reg;

    if (type->type == TYPEINT ||
        type->type == TYPEENUM ||
        type->type == TYPEPOINTER ||
        (type->type == TYPEMEMBERPOINTER && type->size == 4) ||
        type->type == TYPEFLOAT) {
        if (type->size != 8) {
            CError_Internal("CodeGenCalls.c", 267);
        }
        GEN_EXPR(expr);
        emitpcode(PC_ICOPY, arg->reg, expr->reg);
        emitpcode(PC_ISTWD, expr->regHi, 13, arg->offset);
        return;
    }
    if (expr->type != EINDIRECT) {
        CError_Internal("CodeGenCalls.c", 275);
    }
    n = 4 - arg->reg;
    reg = ALLOC_REG();
    emitpcode(PC_ISUBI, reg, 13, n * 4);
    dst.kind = LOC_REGISTER;
    dst.obj = NULL;
    dst.offset = 0;
    dst.reg = reg;
    dst.index = 0;
    gen_address(expr->data.monadic, &src);
    loc_flatten(&src);
    gen_block_move(&src, gen_access_flags(expr), &dst, 0, type->size, CMach_GetTypeAlign(type, 0));
    emitpcode(PC_ILDM, reg, arg_regmask(n, arg));
}

// 0x53BC80: a virtual function's address, from the vtable of the object in thisreg (r1 when r0
// holds the address of a returned struct); a class with a virtual base points at its vtable
// pointer through one more word
static SInt32 gen_virtual_address(TypeClass* tclass, SInt32 offset, SInt32 thisreg) {
    SInt32 reg = ALLOC_REG();

    if (tclass->flags & 1) {
        emitpcode(PC_ILDWD, reg, thisreg, 0);
        emitpcode(PC_ILDWD, reg, reg, 0);
    } else {
        emitpcode(PC_ILDWD, reg, thisreg, 0);
    }
    emitpcode(PC_ILDWD, reg, reg, offset);
    return reg;
}

// 0x53BCE0: a call: the stack arguments, the split ones, the register ones, the call, the result
void gen_funccall(ENode* expr) {
    ENode* funcref = expr->data.funccall.funcref;
    TypeFunc* functype = expr->data.funccall.functype;
    CGArg* args;
    CGArg* arg;
    UInt32 regmask[1];
    TypeClass* tclass;
    SInt32 index;
    Boolean flag;
    Object* obj;

    args = gen_args(NULL, expr->data.funccall.args, regmask);
    for (arg = args; arg; arg = arg->next) {
        if ((arg->flags & 3) == CGARG_STACK) {
            gen_stack_arg(arg);
        }
    }
    for (arg = args; arg; arg = arg->next) {
        if ((arg->flags & 3) == CGARG_SPLIT) {
            gen_split_arg(arg);
        }
    }
    for (arg = args; arg; arg = arg->next) {
        if ((arg->flags & 3) == CGARG_REGISTERS) {
            gen_register_arg(arg);
        }
    }

    if (funcref->type == EOBJREF) {
        obj = funcref->data.objref;
        if (CParser_IsVirtualFunction(obj, &tclass, &index)) {
            branch_subroutine(
                NULL,
                gen_virtual_address(tclass, index, CMach_GetFunctionResultClass(functype) == 1),
                regmask,
                0
            );
        } else {
            branch_subroutine(obj, 0, regmask, 0);
        }
    } else {
        flag = 0;
        GEN_EXPR(funcref);
        if (funcref->type == EINDIRECT &&
            funcref->data.monadic->type == EOBJREF &&
            funcref->data.monadic->data.objref->datatype == DFUNC &&
            b137_func_004728E0(funcref->data.monadic->data.objref->section)) {
            flag = 1;
        }
        branch_subroutine(NULL, funcref->reg, regmask, flag);
    }

    // the result: r0 (and r1); the two runtime routines that return in r1
    if (functype->functype->type != TYPEVOID && !CMach_GetFunctionResultClass(functype)) {
        if (funcref->type == EOBJREF &&
            (funcref->data.objref == CodeGen_GetRuntimeObject(RT_S32_MOD) ||
             funcref->data.objref == CodeGen_GetRuntimeObject(RT_U32_MOD))) {
            expr->reg = ALLOC_REG();
            emitpcode(PC_ICOPY, expr->reg, 1);
            return;
        }
        expr->reg = ALLOC_REG();
        emitpcode(PC_ICOPY, expr->reg, 0);
        if (functype->functype->size > 4) {
            expr->regHi = ALLOC_REG();
            emitpcode(PC_ICOPY, expr->regHi, 1);
        }
    }
}
