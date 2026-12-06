// mwccarm b137's StackFrame.c (0x4FBD50..0x4FE340): the frame of a function.
//
//   - the frame objects (<base-of-local-variables>, <base-of-incoming-args>) and the sizes of a new
//     function; the frame sizes once the registers are colored (b137_func_004FD4F0);
//   - the saved registers (compute_saved_registers) and the tail call (a function that ends in its
//     only call, with no frame, branches to it);
//   - spill slots and, in Thumb, spills into r12 and lr when the function leaves them free;
//   - the loads and stores of locals whose offset does not fit the instruction, before coloring
//     (b137_func_004FCFF0), and the addresses of locals (lda) once the frame is known;
//   - the prologue and epilogue, ARM (stmdb/ldmia) and Thumb (push/pop), with the profiler calls.
// See include/arm/StackFrame.h for the frame's layout.
#include "arm/UseDefChains.h"
#include "arm/StackFrame.h"
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CInit.h"
#include "compiler/CMangler.h"
#include "compiler/CParser.h"
#include "compiler/CodeGen.h"
#include "compiler/CompilerTools.h"
#include "compiler/Registers.h"
#include "compiler/objects.h"
#include "compiler/types.h"
#include <string.h>
#include "compiler/CMachine.h"

// b137 has one register class, the GPRs
#define RC_GPR 0

extern SInt32 used_virtual_registers[RegClassMax];
extern Object* b137_data_0063A7B0; // the function being generated
extern StackFrameStmt* b137_data_0063A89C; // the statement being generated
extern Boolean b137_data_006464A5; // the function has no frame code of its own
extern SInt32 b137_data_0063A7C4; // the register a large store's address goes in
extern IGNode* high_spill_r12; // 0x61646C: Thumb: the spilled node that may live in r12
extern IGNode* high_spill_lr; // 0x616468: ... and the one that may live in lr

extern int is_rotated_imm8(UInt32 value);
extern UInt32 low_rotated_imm8(UInt32 value);
extern int b137_func_004F9680(Object* obj); // the local is an incoming argument
extern void b137_func_004F9090(StackFramePos* pos); // the source position of new instructions
extern Object* b137_func_00488280(int which); // a runtime routine (Runtime.c)
extern void b137_func_005158C0(PCode* pcode); // ConstantPools.c: an address load
extern void b137_func_005015A0(PCode* from, PCode* to); // PCodeInfo.c: the memory flags of a copy
extern void moveloopinvariantcode(Object* proc); // CodeMotion.c
extern void removecommonsubexpressions(int postcoloring); // ValueNumbering.c
extern void func_0049F100(SInt32 value); // Exceptions.c: a number of the frame record

// 0x8000_0000 of the processor flags (copts+0x10): ldm can load pc and change state (v5T)
#define PROCESSOR_FLAGS (*(UInt32*)((char*)&copts + 0x10))

// a register the register allocator may not use
#define IS_RESERVED(i) ((i) < n_real_registers[RC_GPR] && reg_state[RC_GPR][(i)] == 2)

SInt32 out_param_size;
SInt32 b137_data_0063A17C;
SInt32 locals_size;
SInt32 home_size;
SInt32 saved_size;
SInt32 b137_data_0063A278;
SInt32 b137_data_0063CF8C;
UInt32 saved_mask;
UInt32 used_mask;
SInt32 saved_count;
Boolean home_arguments;
Boolean tail_call;
Boolean no_frame_code;
Boolean frame_aligned;
Object* base_of_locals;
Object* base_of_args;
IGNode* high_spill_r12;
IGNode* high_spill_lr;
static StackFrameStmt* saved_statement; // 0x63A220

// a local's offset from sp
inline SInt32 local_offset(Object* obj) {
    if (b137_func_004F9680(obj)) {
        return b137_data_0063CF8C - 0x10 + obj->u.var.offset;
    }
    return ((obj->u.var.info->flags & 0x80) ? b137_data_0063A278
                                            : b137_data_0063A278 + b137_data_0063A17C) +
        obj->u.var.offset;
}

// 0x4FBD50: whether the function can end in a branch to its only call: no frame, no registers to
// save, and the call is the last instruction (ARM, or Thumb with interworking)
Boolean can_tail_call(void) {
    UInt32 mask;
    SInt32 count;
    Boolean thumb;
    PCodeBlock* block;
    PCode* pcode;
    PCode* call;
    PCodeArg* arg;
    SInt32 i;
    SInt32 r;

    mask = 0;
    count = 0;
    if (copts.profile) {
        return 0;
    }
    thumb = copts.thumb;
    if (thumb && (!copts.interworking || !copts.dead_stripping)) {
        return 0;
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->flags & fIsCall) {
                for (i = 0, arg = pcode->args; i < pcode->argCount; i++, arg++) {
                    if (arg->kind == 0 && (arg->data.reg.effect & 1)) {
                        mask |= 1 << arg->data.reg.reg;
                    }
                }
            } else {
                for (i = 0, arg = pcode->args; i < pcode->argCount; i++, arg++) {
                    if (arg->kind == 0 && (arg->data.reg.effect & 2)) {
                        mask |= 1 << arg->data.reg.reg;
                    }
                }
            }
        }
    }
    if (FUNC_INTERRUPT(b137_data_0063A7B0)) {
        mask &= ~0xA000;
    } else {
        for (i = 0; i < n_scratch_registers[RC_GPR]; i++) {
            r = scratch_registers[RC_GPR][i];
            if (r != 14 && (thumb || !copts.interworking || r != 12)) {
                mask &= ~(1 << r);
            }
        }
        for (i = 0; i < n_real_registers[RC_GPR]; i++) {
            if (IS_RESERVED(i)) {
                mask &= ~(1 << i);
            }
        }
    }
    for (i = 0; i < n_real_registers[RC_GPR]; i++) {
        if ((1 << i) & mask) {
            count++;
        }
    }
    if (count || home_size || locals_size || uses_frame_pointer || out_param_size) {
        return 0;
    }
    if (!pclastblock) {
        return 0;
    }
    block = pclastblock;
    if (block->pcodeCount == 0) {
        if (!block->predecessors || block->predecessors->nextPred) {
            return 0;
        }
        if (!(block = block->predecessors->from)) {
            return 0;
        }
    }
    if (!(call = block->lastPCode)) {
        return 0;
    }
    if (call->op != (thumb ? PC_T_CALL : PC_CALL_2)) {
        return 0;
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->pcodeCount) {
            for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
                if ((pcode->flags & fIsCall) && pcode != call) {
                    return 0;
                }
            }
        }
    }
    if (thumb) {
        for (i = 0, arg = call->args; i < call->argCount; i++, arg++) {
            if (arg->kind == 0 && arg->data.reg.reg == 3 && (arg->data.reg.effect & 1)) {
                return 0;
            }
        }
    } else if (copts.interworking && (mask & 0x1000)) {
        return 0;
    }
    return 1;
}

// 0x4FC0E0: the tail call into a branch (b, or with interworking lda r12/r3 and bx)
void b137_func_004FC0E0(void) {
    PCodeBlock* block;
    PCode* call;

    if (!tail_call) {
        return;
    }
    block = pclastblock;
    if (block->pcodeCount == 0) {
        if (!block->predecessors || block->predecessors->nextPred) {
            return;
        }
        if (!(block = block->predecessors->from)) {
            return;
        }
    }
    if (!(call = block->lastPCode)) {
        return;
    }
    if (!copts.thumb) {
        if (!copts.interworking) {
            call->op = PC_B;
        } else if (call->args[0].kind == 4) {
            b137_func_005158C0(emitpcodebefore(
                call, PC_LDA, 12, call->args[0].data.mem.obj, call->args[0].data.mem.offset
            ));
            emitpcodebefore(call, PC_BX, 12);
            deletepcode(call);
        } else {
            return;
        }
    } else {
        if (!copts.interworking) {
            return;
        }
        if (call->args[0].kind != 4) {
            return;
        }
        b137_func_005158C0(emitpcodebefore(
            call, PC_T_LDA, 3, call->args[0].data.mem.obj, call->args[0].data.mem.offset
        ));
        emitpcodebefore(call, PC_T_BX, 3);
        deletepcode(call);
    }
    no_frame_code = 1;
}

// 0x4FC1E0: the registers the code writes (used_mask) and those the prologue saves (saved_mask,
// saved_count): not the scratch or reserved ones, but lr when the function calls or is large
void compute_saved_registers(void) {
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* arg;
    SInt32 size;
    SInt32 i;
    UInt8 kind;

    saved_mask = 0;
    used_mask = 0;
    size = 0;
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (i = 0, arg = pcode->args; i < pcode->argCount; i++, arg++) {
                if (arg->kind == 0 &&
                    (arg->data.reg.effect & 2) &&
                    arg->data.reg.reg < n_real_registers[arg->arg]) {
                    used_mask |= 1 << arg->data.reg.reg;
                }
            }
            size += opcodeinfo[pcode->op].size;
        }
    }
    saved_mask = used_mask;
    if (!FUNC_INTERRUPT(b137_data_0063A7B0)) {
        for (i = 0; i < n_real_registers[RC_GPR]; i++) {
            if (IS_RESERVED(i)) {
                saved_mask &= ~(1 << i);
            }
        }
    } else {
        saved_mask &= ~0xA000;
    }
    if (copts.thumb && (used_mask & 0x4000)) {
        saved_mask |= 0x4000;
    }
    if (!FUNC_INTERRUPT(b137_data_0063A7B0)) {
        for (i = 0; i < n_scratch_registers[RC_GPR]; i++) {
            saved_mask &= ~(1 << scratch_registers[RC_GPR][i]);
        }
    }
    if (copts.thumb && !coloring && !copts.interworking && !(saved_mask & 0x4000) && saved_mask) {
        saved_mask |= 0x4000;
    }
    kind = FUNC_INTERRUPT(b137_data_0063A7B0);
    if ((kind & 2) && !(kind & 0x40)) {
        saved_mask &= ~0x1F00; // FIQ: r8-r12 are banked
    }
    if (FUNC_INTERRUPT(b137_data_0063A7B0) && !b137_data_006464A5) {
        for (i = 0; i < n_scratch_registers[RC_GPR]; i++) {
            saved_mask |= 1 << scratch_registers[RC_GPR][i];
        }
    }
    if (uses_frame_pointer) {
        saved_mask |= 1 << frame_pointer;
    }
#if ARM_SINCE(131) // b126 keeps lr in the saved set of a tail call (its frame size counts it)
    if (tail_call) {
        saved_mask &= ~0x4000;
    }
#endif
    if (tail_call) {
        if (copts.thumb && (size >= 0x400 || uses_frame_pointer)) {
            saved_mask |= 0x4000;
            used_mask |= 0x4000;
        }
    } else {
        if (!b137_data_006464A5) {
            saved_mask |= 0x4000;
        }
        if (FUNC_INTERRUPT(b137_data_0063A7B0) ||
            (saved_mask && copts.optimizesize && !home_size) ||
            (copts.thumb && (size >= 0x400 || uses_frame_pointer))) {
            saved_mask |= 0x4000;
            used_mask |= 0x4000;
        }
    }
    saved_count = 0;
    for (i = 0; i < n_real_registers[RC_GPR]; i++) {
        if (saved_mask & (1 << i)) {
            saved_count++;
        }
    }
}

// 0x4FC700: a frame object, an incoming argument with VarInfo flag 1
static Object* make_frame_object(char* name, UInt8 flags) {
    Object* obj;

    obj = galloc(sizeof(Object));
    memclrw(obj, sizeof(Object));
    obj->otype = OT_OBJECT;
    obj->name = name ? GetHashNameNode(name) : CParser_GetUniqueName();
    obj->type = &stvoid;
    obj->datatype = DLOCAL;
    obj->u.var.info = CodeGen_GetNewVarInfo();
    obj->u.var.info->flags |= flags;
    obj->u.var.offset = 0;
    return obj;
}

// 0x4FC760: a new function's frame
void b137_func_004FC760(void) {
    out_param_size = 0;
    b137_data_0063A17C = 0;
    locals_size = 0;
    home_arguments = 0;
    tail_call = 0;
    no_frame_code = 0;
    frame_aligned = 1;
    base_of_locals = make_frame_object("<base-of-local-variables>", 0);
    base_of_args = make_frame_object("<base-of-incoming-args>", 1);
}

// 0x4FC7D0: whether a node interferes with lr
static Boolean interferes_with_lr(IGNode* node) {
    IGEdge* e;

    for (e = node->edges; e; e = (node->index < e->hi) ? e->next_lo : e->next_hi) {
        if (((node->index < e->hi) ? e->hi : e->lo) == 14) {
            return 1;
        }
    }
    return 0;
}

// 0x4FC820: Thumb: the two spilled variables (the last ones with a cost) that may live in r12 and
// lr instead of memory, when the function does not write those
void find_high_register_spills(void) {
    UInt32 n;
    UInt32 i;
    IGNode* node;
    SInt32 best;
    SInt32 second;

    n = used_virtual_registers[coloring_class];
    high_spill_r12 = NULL;
    high_spill_lr = NULL;
    if (!copts.thumb || coloring_class != RC_GPR) {
        return;
    }
    compute_saved_registers();
    if ((used_mask & 0x4000) && (used_mask & 0x1000)) {
        return;
    }
    best = 0;
    second = 0;
    for (i = n_real_registers[coloring_class]; i < n; i++) {
        node = &interferencegraph[i];
        if ((node->flags & 1) &&
            !node->def &&
            !(node->flags & 0x20) &&
            !(node->flags & 0x10) &&
            (b137_data_006464A5 || !interferes_with_lr(node))) {
            if (node->cost > best) {
                if (high_spill_r12) {
                    high_spill_lr = high_spill_r12;
                }
                high_spill_r12 = node;
            } else if (node->cost > second) {
                high_spill_lr = node;
            }
        }
    }
}

// 0x4FC920: Thumb: spill a variable into r12 or lr (VarInfo flag 0x40, the register as its offset)
static Boolean spill_to_high_register(Object* obj) {
    if (obj->type->size > 4) {
        return 0;
    }
    if (!high_spill_r12) {
        return 0;
    }
    if (!(used_mask & 0x1000) && obj == high_spill_r12->object) {
        obj->u.var.info->flags &= ~VarInfoFlag_InReg;
        obj->u.var.info->reg = obj->u.var.info->regHi = -1;
        obj->u.var.info->flags |= 0x40;
        obj->u.var.offset = 12;
        used_mask |= 0x1000;
        return 1;
    }
    if (!(used_mask & 0x4000) &&
        (((used_mask & 0x1000) && obj == high_spill_r12->object) ||
         (high_spill_lr && obj == high_spill_lr->object))) {
        obj->u.var.info->flags &= ~VarInfoFlag_InReg;
        obj->u.var.info->reg = obj->u.var.info->regHi = -1;
        obj->u.var.info->flags |= 0x40;
        obj->u.var.offset = 14;
        used_mask |= 0x4000;
        return 1;
    }
    return 0;
}

// 0x4FCA10: a spill slot for a variable (VarInfo flag 0x80)
void assign_spill_location(Object* obj) {
    SInt32 size;

    size = (obj->type->size > 4) ? 8 : 4;
    if (!copts.thumb || !spill_to_high_register(obj)) {
        obj->u.var.info->flags &= ~VarInfoFlag_InReg;
        obj->u.var.info->reg = obj->u.var.info->regHi = -1;
        obj->u.var.info->flags |= 0x80;
        obj->u.var.offset = b137_data_0063A17C;
        b137_data_0063A17C += size;
    }
}

// 0x4FCA80
static int has_varargs(void) {
    FuncArg* arg;

    for (arg = TYPE_FUNC(b137_data_0063A7B0->type)->args; arg; arg = arg->next) {
        if (arg == &elipsis) {
            return 1;
        }
    }
    return 0;
}

// 0x4FCAB0: the frame sizes before coloring, with the most registers saved
static void estimate_frame_sizes(void) {
    SInt32 home;
    SInt32 size;

    locals_size = (locals_size + 3) & ~3;
    home_size = home = (home_arguments || has_varargs()) ? 16 : 0;
    saved_size = 4 * (copts.thumb ? 5 : 9);
    b137_data_0063A278 = (uses_frame_pointer && copts.thumb) ? 0 : out_param_size;
    size = home + saved_size + locals_size + b137_data_0063A17C;
    b137_data_0063CF8C = size + b137_data_0063A278;
    if ((out_param_size + size) & 4) {
        b137_data_0063CF8C += 4;
    }
}

// 0x4FCB70: a load or store of a local through sp whose offset may not fit the instruction:
// gives the local, the offset and the largest offset that fits
static int is_large_stack_access(PCode* pcode, Object** obj, SInt32* offset, SInt32* limit) {
    SInt32 max;

    max = copts.thumb ? 0x3FF : 0xFFF;
    switch (pcode->op) {
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_STRH:
            max = 0xFF;
        case PC_LDR:
        case PC_LDRB:
        case PC_STR:
        case PC_STRB:
            if (pcode->unk2B == 0xC &&
                pcode->args[1].data.reg.reg == frame_pointer &&
                pcode->args[2].kind == 4 &&
                local_offset(pcode->args[2].data.mem.obj) + pcode->args[2].data.mem.offset > max) {
                *obj = pcode->args[2].data.mem.obj;
                *offset = pcode->args[2].data.mem.offset;
                *limit = max;
                return 1;
            }
            break;
        case PC_T_LDR_4:
        case PC_T_STR:
            if (pcode->args[1].data.reg.reg == frame_pointer &&
                pcode->args[2].kind == 4 &&
                local_offset(pcode->args[2].data.mem.obj) + pcode->args[2].data.mem.offset > 0x7F) {
                *obj = pcode->args[2].data.mem.obj;
                *offset = pcode->args[2].data.mem.offset;
                *limit = 0x7F;
                return 1;
            }
            break;
        case PC_T_LDR_9:
        case PC_T_STR_4:
            if (pcode->args[2].kind == 4 &&
                local_offset(pcode->args[2].data.mem.obj) + pcode->args[2].data.mem.offset >
                    0x3FF) {
                *obj = pcode->args[2].data.mem.obj;
                *offset = pcode->args[2].data.mem.offset;
                *limit = 0x7F;
                return 1;
            }
            break;
    }
    return 0;
}

// 0x4FCDB0: the address of the local's part beyond limit into a register (a new virtual one, or
// for a spill slot the loaded register or b137_data_0063A7C4), then the access through it
static void expand_large_stack_access(PCode* pcode, Object* obj, SInt32 offset, SInt32 limit) {
    SInt32 reg;
    Object* base;
    SInt32 high;
    SInt32 rel;
    PCode* lda;
    SInt16 op;

    if (obj->u.var.info->flags & 0x80) {
        if (pcode->flags & fIsWrite) {
            reg = b137_data_0063A7C4;
        } else {
            reg = pcode->args[0].data.reg.reg;
        }
        base = obj;
        high = 0;
    } else {
        reg = used_virtual_registers[RC_GPR]++;
        base = b137_func_004F9680(obj) ? base_of_args : base_of_locals;
        rel = local_offset(obj) - local_offset(base) + offset;
        high = rel & ~limit;
        offset = rel & limit;
    }
    lda = emitpcodebefore(pcode, copts.thumb ? PC_T_LDA : PC_LDA, (SInt16)reg, base, high);
    b137_func_005158C0(lda);
    lda->alias = pcode->alias;
    op = pcode->op;
    if (op == PC_T_LDR_9) {
        emitpcodebefore(pcode, PC_T_LDR_4, pcode->args[0].data.reg.reg, reg, 0, offset);
    } else if (op == PC_T_STR_4) {
        emitpcodebefore(pcode, PC_T_STR, pcode->args[0].data.reg.reg, reg, 0, offset);
    } else if (op == PC_T_LDR_4 || op == PC_T_STR) {
        emitpcodebefore(pcode, pcode->op, pcode->args[0].data.reg.reg, reg, 0, offset);
    } else {
        emitpcodebefore(pcode, pcode->op, pcode->args[0].data.reg.reg, 0xC, reg, 0, offset);
    }
    b137_func_005015A0(pcode, pcode->prevPCode);
    pcode->prevPCode->flags |= 0x20;
    deletepcode(pcode);
}

// 0x4FCFF0: the loads and stores of locals that the frame (estimated) puts out of reach; with
// optimization, then loop invariants and local CSE again over the new address loads
void b137_func_004FCFF0(Boolean nooptimize) {
    PCodeBlock* block;
    PCode* pcode;
    Boolean changed;
    Object* obj;
    SInt32 offset;
    SInt32 limit;

    changed = 0;
    estimate_frame_sizes();
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if ((pcode->flags & (fIsRead | fIsWrite)) &&
                is_large_stack_access(pcode, &obj, &offset, &limit)) {
                expand_large_stack_access(pcode, obj, offset, limit);
                changed = 1;
            }
        }
    }
    if (changed && (SInt8)copts.optimization_level > 0 && !nooptimize) {
        if (computeusedefchains(1)) {
            moveloopinvariantcode(b137_data_0063A7B0);
        }
        removecommonsubexpressions(0);
    }
}

// 0x4FD0A0: big-endian: the offset of a char or short argument in its word
SInt32 arg_offset_adjust(Object* obj) {
    Type* type;

    if (!copts.littleendian && b137_func_004F9680(obj)) {
        type = obj->type;
        if (type->type == TYPEINT ||
            type->type == TYPEENUM ||
            type->type == TYPEPOINTER ||
            (type->type == TYPEMEMBERPOINTER && type->size == 4)) {
            switch (type->size) {
                case 1:
                    return 3;
                case 2:
                    return 2;
                default:
                    return 0;
            }
        }
    }
    return 0;
}

// 0x4FD110: the address loads of locals (lda, from expand_large_stack_access and the code
// generator) into adds from sp or the frame pointer, now that the frame is known
static void expand_local_addresses(void) {
    PCodeBlock* block;
    PCode* pcode;
    PCode* next;
    PCode* last;
    Object* obj;
    SInt32 offset;
    SInt32 reg;
    Boolean aligned;
    SInt32 part;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->op == PC_LDA) {
                obj = pcode->args[1].data.mem.obj;
                if (obj->datatype != DLOCAL) {
                    continue;
                }
                offset = local_offset(obj) + pcode->args[1].data.mem.offset;
                offset += arg_offset_adjust(obj);
                reg = pcode->args[0].data.reg.reg;
                if (is_rotated_imm8(offset)) {
                    last = emitpcodebefore(pcode, PC_ADD, reg, frame_pointer, 1, offset);
                } else if (is_rotated_imm8(part = offset & 0xFFFFFF00)) {
                    emitpcodebefore(pcode, PC_ADD, reg, frame_pointer, 1, part);
                    last = emitpcodebefore(pcode, PC_ADD, reg, reg, 1, offset & 0xFF);
                } else if (is_rotated_imm8(part = offset & 0xFFFF0000)) {
                    emitpcodebefore(pcode, PC_ADD, reg, frame_pointer, 1, part);
                    emitpcodebefore(pcode, PC_ADD, reg, reg, 1, offset & 0xFF00);
                    last = emitpcodebefore(pcode, PC_ADD, reg, reg, 1, offset & 0xFF);
                } else {
                    emitpcodebefore(pcode, PC_LDCONST, reg, offset);
                    last = emitpcodebefore(pcode, PC_ADD, reg, frame_pointer, 2, reg);
                }
                last->alias = pcode->alias;
                deletepcode(pcode);
            } else if (pcode->op == PC_T_LDA) {
                obj = pcode->args[1].data.mem.obj;
                aligned = 0;
                if (obj->datatype != DLOCAL) {
                    continue;
                }
                offset = local_offset(obj) + pcode->args[1].data.mem.offset;
                offset += arg_offset_adjust(obj);
                reg = pcode->args[0].data.reg.reg;
                for (next = pcode->nextPCode; next; next = next->nextPCode) {
                    if (next->flags & 0x400) {
                        aligned = 1;
                        break;
                    }
                    if (next->flags & 0x200) {
                        break;
                    }
                }
                if (frame_pointer == 13) {
                    if (offset >= 0 && offset < 0x400 && (!aligned || !(offset & 3))) {
                        last = emitpcodebefore(pcode, PC_T_ADD_5, reg, 0, offset & ~3);
                        if (offset & 3) {
                            last = emitpcodebefore(pcode, PC_T_ADD_2, reg, offset & 3);
                        }
                    } else {
                        emitpcodebefore(pcode, PC_T_LDCONST, reg, offset);
                        last = emitpcodebefore(pcode, PC_T_ADD_7, reg, 13);
                    }
                } else if (offset < 8 && !aligned) {
                    last = emitpcodebefore(pcode, PC_T_ADD, reg, frame_pointer, offset);
                } else if (offset < 0x100 && !aligned) {
                    emitpcodebefore(pcode, PC_T_MOV, reg, frame_pointer);
                    last = emitpcodebefore(pcode, PC_T_ADD_2, reg, offset);
                } else {
                    emitpcodebefore(pcode, PC_T_LDCONST, reg, offset);
                    if (aligned) {
                        emitpcodebefore(pcode, PC_T_MOV_3, 12, frame_pointer);
                        last = emitpcodebefore(pcode, PC_T_ADD_7, reg, 12);
                    } else {
                        last = emitpcodebefore(pcode, PC_T_ADD_3, reg, reg, frame_pointer);
                    }
                }
                last->alias = pcode->alias;
                deletepcode(pcode);
            }
        }
    }
}

// 0x4FD4F0: the frame sizes, once the registers are colored, and the locals' addresses
void b137_func_004FD4F0(void) {
    locals_size = (locals_size + 3) & ~3;
    home_size = (home_arguments || has_varargs()) ? 16 : 0;
    if ((SInt8)copts.optimization_level > 0) {
        tail_call = can_tail_call();
    }
    compute_saved_registers();
    saved_size = saved_count * 4;
    b137_data_0063A278 = (uses_frame_pointer && copts.thumb) ? 0 : out_param_size;
    b137_data_0063CF8C =
        home_size + saved_size + locals_size + b137_data_0063A17C + b137_data_0063A278;
    if ((out_param_size + (home_size + saved_size + locals_size + b137_data_0063A17C)) & 4) {
        b137_data_0063CF8C += 4;
        frame_aligned = 0;
    }
    expand_local_addresses();
}

// 0x4FD5C0: how much an interrupt handler's return backs up lr
static SInt32 interrupt_return_offset(Object* func) {
    UInt8 kind = FUNC_INTERRUPT(func);

    if (kind & 0x24) {
        return 0;
    }
    if (kind & 0x0B) {
        return 4;
    }
    if (kind & 0x10) {
        return 8;
    }
    CError_Internal("StackFrame.c", 1748);
    return 0;
}

// 0x4FD610: the prologue's and epilogue's instructions take the source position of stmt
void push_frame_statement(StackFrameStmt* stmt) {
    saved_statement = b137_data_0063A89C;
    b137_data_0063A89C = stmt;
}

// 0x4FD630
void pop_frame_statement(void) {
    b137_data_0063A89C = saved_statement;
}

// the name of the function, as a string for the profiler
#define PROFILE_NAME(name, obj, offset) \
    do { \
        if (copts.poolstrings) { \
            PooledString* ps = CInit_DeclarePooledString((name), (strlen)(name) + 1, 0); \
            (obj) = ps->obj; \
            (offset) = ps->offset; \
        } else { \
            (obj) = CInit_DeclareString((name), (strlen)(name) + 1, 0, 0); \
            (offset) = 0; \
        } \
    } while (0)

// 0x4FD640: ARM: the profiler's entry call, with the function's name in r0
static void arm_profile_prologue(void) {
    char* name;
    Object* obj;
    SInt32 offset;

    name = CMangler_GetLinkName(b137_data_0063A7B0)->name;
    emitpcode(PC_STMDB_2, 13, 0x4001);
    PROFILE_NAME(name, obj, offset);
    emitpcode(PC_LDA, 0, obj, offset);
    emitpcode(PC_BL, 0, 0, b137_func_00488280(0x63));
    emitpcode(PC_LDMIA_2, 13, 0x4001);
}

// 0x4FD6F0: ARM prologue: home r0-r3, save the registers, make the frame, set the frame pointer
static void arm_prologue(StackFramePos* pos) {
    StackFrameStmt stmt;
    UInt32 size;
    UInt32 mask;
    SInt32 r;
    UInt32 lo;

    stmt.pos = *pos;
    size = locals_size + b137_data_0063A17C + out_param_size;
    mask = saved_mask;
    push_frame_statement(&stmt);
    b137_func_004F9090(&stmt.pos);
    if (copts.profile) {
        arm_profile_prologue();
    }
    if (FUNC_INTERRUPT(b137_data_0063A7B0) && (r = interrupt_return_offset(b137_data_0063A7B0))) {
        emitpcode(PC_SUB, 14, 14, 1, r);
    }
    if (home_size) {
        emitpcode(PC_STMDB_2, 13, 0xF);
    }
    if (!frame_aligned) {
        mask |= 8;
    } else if (size == 4) {
        mask |= 8;
        size = 0;
    }
    if (mask) {
        emitpcode(PC_STMDB_2, 13, mask);
    }
    if (size) {
        if (is_rotated_imm8(size)) {
            emitpcode(PC_SUB, 13, 13, 1, size);
        } else if ((lo = low_rotated_imm8(size))) {
            emitpcode(PC_SUB, 13, 13, 1, size & ~lo);
            emitpcode(PC_SUB, 13, 13, 1, lo);
        } else {
            emitpcode(PC_LDCONST, 12, size);
            emitpcode(PC_SUB, 13, 13, 2, 12);
        }
    }
    if (uses_frame_pointer) {
        emitpcode(PC__MOV, frame_pointer, 13);
    }
    pop_frame_statement();
    b137_func_004F9090(b137_data_0063A89C ? &b137_data_0063A89C->pos : NULL);
}

// 0x4FD8E0: Thumb: the profiler's entry call
static void thumb_profile_prologue(void) {
    char* name;
    Object* obj;
    SInt32 offset;

    name = CMangler_GetLinkName(b137_data_0063A7B0)->name;
    emitpcode(PC_T_PUSH, 0x4001);
    PROFILE_NAME(name, obj, offset);
    emitpcode(PC_T_LDA, 0, obj, offset);
    emitpcode(PC_T_BL, 0, 0, b137_func_00488280(0x63));
    emitpcode(PC_T_LDR_9, 0, 0, 4);
    emitpcode(PC_T_MOV_3, 14, 0);
    emitpcode(PC_T_LDR_9, 0, 0, 0);
    emitpcode(PC_T_ADD_6, 8);
}

// 0x4FD9C0: Thumb prologue (with a frame pointer, the outgoing arguments are made below it)
static void thumb_prologue(StackFramePos* pos) {
    StackFrameStmt stmt;
    UInt32 size;
    UInt32 mask;
    SInt32 n;

    stmt.pos = *pos;
    size = locals_size + b137_data_0063A17C + out_param_size;
    mask = saved_mask;
    push_frame_statement(&stmt);
    b137_func_004F9090(&stmt.pos);
    if (copts.profile) {
        thumb_profile_prologue();
    }
    if (uses_frame_pointer) {
        size -= out_param_size;
    }
    if (home_size) {
        emitpcode(PC_T_PUSH, 0xF);
    }
    if (!frame_aligned) {
        mask |= 8;
    } else if (size == 4) {
        mask |= 8;
        size = 0;
    }
    if (mask) {
        emitpcode(PC_T_PUSH, mask);
    }
    if (size) {
        while (size > 0x1FC) {
            emitpcode(PC_T_SUB_4, 0x1FC);
            size -= 0x1FC;
        }
        emitpcode(PC_T_SUB_4, size);
    }
    if (uses_frame_pointer) {
        emitpcode(PC_T_MOV_3, frame_pointer, 13);
        if ((n = out_param_size)) {
            while (n > 0x1FC) {
                emitpcode(PC_T_SUB_4, 0x1FC);
                n -= 0x1FC;
            }
            emitpcode(PC_T_SUB_4, n);
        }
    }
    pop_frame_statement();
    b137_func_004F9090(b137_data_0063A89C ? &b137_data_0063A89C->pos : NULL);
}

// 0x4FDB50: the prologue, into the prologue block
void b137_func_004FDB50(PCodeBlock* block, StackFramePos* pos) {
    PCodeBlock* last;

    if (!no_frame_code) {
        last = pclastblock;
        pclastblock = block;
        if (copts.thumb) {
            thumb_prologue(pos);
        } else {
            arm_prologue(pos);
        }
        pclastblock = last;
    }
}

// 0x4FDB90: ARM: the profiler's exit call, with lr kept around it
static void arm_profile_epilogue(void) {
    int keep;
    SInt32 n;
    SInt32 i;

    keep = 1;
    if (saved_mask & 0x4000) {
        n = 0;
        for (i = 0; i < 14; i++) {
            if (saved_mask & (1 << i)) {
                n += 4;
            }
        }
        if (n == 0) {
            keep = 0;
        } else {
            emitpcode(PC_LDR, 14, 0xC, 13, 0, n);
        }
    }
    if (keep) {
        emitpcode(PC_SUB, 13, 13, 1, 4);
        emitpcode(PC_STMDB_2, 13, 0x4000);
    }
    emitpcode(PC_BL, 0, 0, b137_func_00488280(0x64));
    if (keep) {
        if (saved_mask & 0x4000) {
            emitpcode(PC_ADD, 13, 13, 1, 8);
        } else {
            emitpcode(PC_LDMIA_2, 13, 0x4000);
            emitpcode(PC_ADD, 13, 13, 1, 4);
        }
    }
}

// 0x4FDC80: ARM epilogue: free the frame, restore the registers (into pc when lr was saved and
// ldm may return), and return
static void arm_epilogue(StackFramePos* pos) {
    StackFrameStmt stmt;
    SInt32 size;
    Boolean returned;
    UInt32 mask;
    UInt32 lo;

    stmt.pos = *pos;
    size = locals_size + b137_data_0063A17C + out_param_size;
    returned = 0;
    mask = saved_mask;
    push_frame_statement(&stmt);
    b137_func_004F9090(&stmt.pos);
    if (frame_aligned && size == 4) {
        mask |= 8;
        size = 0;
    }
    if (size) {
        if (is_rotated_imm8(size)) {
            emitpcode(PC_ADD, 13, frame_pointer, 1, size);
        } else if ((lo = low_rotated_imm8(size))) {
            emitpcode(PC_ADD, 13, 13, 1, size & ~lo);
            emitpcode(PC_ADD, 13, 13, 1, lo);
        } else {
            emitpcode(PC_LDCONST, 12, size);
            emitpcode(PC_ADD, 13, frame_pointer, 2, 12);
        }
    } else if (uses_frame_pointer) {
        emitpcode(PC__MOV, 13, frame_pointer);
    }
    if (copts.profile) {
        arm_profile_epilogue();
    }
    if (!frame_aligned) {
        mask |= 8;
    }
    if (mask) {
        if (!FUNC_INTERRUPT(b137_data_0063A7B0)) {
            if ((mask & 0x4000) &&
                !home_size &&
                ((PROCESSOR_FLAGS & 0x40000000) || !copts.interworking)) {
                mask = (mask & ~0x4000) | 0x8000;
                returned = 1;
            }
            emitpcode(PC_LDMIA_2, 13, mask);
            setpcodeflags(0x100);
        } else if ((mask & 0x4000) && !home_size) {
            emitpcode(PC_LDMIA, 13, (mask & ~0x4000) | 0x8000);
            setpcodeflags(0x100);
            returned = 1;
        }
    }
    if (home_size) {
        emitpcode(PC_ADD, 13, 13, 1, 16);
    }
    if (!returned) {
        if (copts.interworking) {
            emitpcode(PC_BX, 14);
        } else {
            emitpcode(PC__MOV, 15, 14);
        }
        setpcodeflags(0x100);
    }
    pop_frame_statement();
    b137_func_004F9090(b137_data_0063A89C ? &b137_data_0063A89C->pos : NULL);
}

// 0x4FDF00: Thumb: the profiler's exit call
static void thumb_profile_epilogue(void) {
    int kept;
    SInt32 n;
    SInt32 i;

    kept = 0;
    if (saved_mask & 0x4000) {
        n = 0;
        for (i = 0; i < 14; i++) {
            if (saved_mask & (1 << i)) {
                n += 4;
            }
        }
        if (n == 0) {
            kept = 1;
        } else {
            emitpcode(PC_T_PUSH, 1);
            emitpcode(PC_T_LDR_9, 0, 0, n + 4);
            emitpcode(PC_T_PUSH, 1);
        }
    } else {
        emitpcode(PC_T_PUSH, 1);
        emitpcode(PC_T_PUSH, 0x4000);
    }
    emitpcode(PC_T_BL, 0, 0, b137_func_00488280(0x64));
    if (saved_mask & 0x4000) {
        if (!kept) {
            emitpcode(PC_T_LDR_9, 0, 0, 4);
            emitpcode(PC_T_ADD_6, 8);
        }
    } else {
        emitpcode(PC_T_POP, 1);
        emitpcode(PC_T_MOV_3, 14, 0);
        emitpcode(PC_T_POP, 1);
    }
}

// 0x4FE030: Thumb epilogue (a saved lr is popped into r3, or into pc when pop may return)
static void thumb_epilogue(StackFramePos* pos) {
    StackFrameStmt stmt;
    UInt32 size;
    Boolean returned;
    UInt32 mask;
    SInt32 n;
    UInt8 reg;

    stmt.pos = *pos;
    size = locals_size + b137_data_0063A17C + out_param_size;
    returned = 0;
    mask = saved_mask;
    push_frame_statement(&stmt);
    b137_func_004F9090(&stmt.pos);
    if (uses_frame_pointer) {
        n = out_param_size;
        size -= out_param_size;
        if (n) {
            while (n > 0x1FC) {
                emitpcode(PC_T_ADD_6, 0x1FC);
                n -= 0x1FC;
            }
            emitpcode(PC_T_ADD_6, n);
        }
        emitpcode(PC_T_MOV_3, 13, frame_pointer);
    }
    if (frame_aligned && size == 4) {
        mask |= 8;
        size = 0;
    }
    if (size) {
        while (size > 0x1FC) {
            emitpcode(PC_T_ADD_6, 0x1FC);
            size -= 0x1FC;
        }
        emitpcode(PC_T_ADD_6, size);
    }
    if (copts.profile) {
        thumb_profile_epilogue();
    }
    if (!frame_aligned) {
        mask |= 8;
    }
    if (mask) {
        if ((mask & 0x4000) &&
            !home_size &&
            ((PROCESSOR_FLAGS & 0x40000000) || !copts.interworking)) {
            mask = (mask & ~0x4000) | 0x8000;
            returned = 1;
        }
        if (mask & ~0x4000) {
            emitpcode(PC_T_POP, mask & ~0x4000);
        }
        if (mask & 0x4000) {
            emitpcode(PC_T_POP, 8);
        }
    }
    if (home_size) {
        emitpcode(PC_T_ADD_6, 16);
    }
    if (!returned) {
        if (copts.interworking) {
            reg = (mask & 0x4000) ? 3 : 14;
            emitpcode(PC_T_BX, reg);
        } else {
            emitpcode(PC_T_MOV_3, 15, (mask & 0x4000) ? 3 : 14);
        }
        setpcodeflags(0x100);
    }
    pop_frame_statement();
    b137_func_004F9090(b137_data_0063A89C ? &b137_data_0063A89C->pos : NULL);
}

// 0x4FE270: the epilogue, into the epilogue block
void b137_func_004FE270(PCodeBlock* block, StackFramePos* pos) {
    PCodeBlock* last;

    if (!no_frame_code) {
        last = pclastblock;
        pclastblock = block;
        if (copts.thumb) {
            thumb_epilogue(pos);
        } else {
            arm_epilogue(pos);
        }
        pclastblock = last;
    }
}

// 0x4FE2B0: the frame's description for the exception tables (Exceptions.c)
void StackFrame_WriteFrameInfo(GList* list) {
    char flags;

    flags = 0;
    if (copts.thumb) {
        flags |= 0x80;
    }
    if (uses_frame_pointer) {
        flags |= 0x40;
    }
    if (home_size) {
        flags |= 0x20;
    }
    AppendGListByte(list, flags);
    AppendGListByte(list, (saved_mask & 0xFF0) >> 4);
    func_0049F100(b137_data_0063CF8C);
    if (uses_frame_pointer) {
        func_0049F100((out_param_size + 7) & ~7);
    }
}

// b137 0x4FB5A0..0x4FBD50: where a function's arguments and locals live (3.0.1's
// assign_arguments_to_memory and assign_local_memory). The run has no assert and comes just
// before can_tail_call, so it is placed here, tentatively, as the start of StackFrame.c.

typedef void (*ArgumentAssigner)(Object* obj, SInt32 reg, SInt32 offset);

extern void assign_register_to_variable(
    Object* obj, RegClass rclass
); // 0x4FE420: a nonvolatile one
extern struct Alias* b137_func_00559130(Object* obj); // Alias.c: the alias of an object

// a variable that can live in one register (or a pair)
#define IS_REGISTER_TYPE(type) \
    ((type)->type == TYPEINT || \
     (type)->type == TYPEENUM || \
     (type)->type == TYPEPOINTER || \
     ((type)->type == TYPEMEMBERPOINTER && (type)->size == 4) || \
     (type)->type == TYPEFLOAT)

// a variable a register may hold: used, not marked noregister, not volatile
#define IS_REGISTER_CANDIDATE(obj, vi) ((vi)->used && !(vi)->noregister && !is_volatile_object(obj))

// 0x4F3FA0 (placed with the inline assembler's argument code): the variable's register, or -1
SInt32 b137_func_004F3FA0(Object* obj) {
    VarInfo* vi = obj->datatype == DLOCAL ? obj->u.var.info : NULL;

    if (vi && (vi->flags & VarInfoFlag_InReg)) {
        return vi->reg;
    }
    return -1;
}

void b137_func_004FB5F0(Object* obj);

// a register variable of an asm function: a word in one register
#define IS_ASM_REGISTER_TYPE(type) \
    ((type)->type == TYPEINT || \
     (type)->type == TYPEENUM || \
     (type)->type == TYPEPOINTER || \
     ((type)->type == TYPEMEMBERPOINTER && (type)->size == 4) || \
     ((type)->type == TYPEFLOAT && (type)->size == 4))

// 0x4F3DC0: an asm function's argument (through b137_func_004FB630). It lives in the incoming
// arguments; a register argument stays in the register it comes in when the function has no frame
// code, and otherwise gets a nonvolatile register. Error 0xA4 for a register argument that cannot
// be one (or when none is left).
void b137_func_004F3DC0(Object* obj, SInt32 reg, SInt32 offset) {
    VarInfo* vi = obj->u.var.info;
    Type* type = obj->type;

    vi->used = 1;
    obj->u.var.offset = offset;
    obj->u.var.info->flags |= VarInfoFlag_ParamArea;
    if (b137_data_006464A5) {
        if (obj->sclass == TK_REGISTER) {
            if (reg == -1) {
                CError_Error(0xA4, obj->name->name);
            }
            vi->flags |= VarInfoFlag_InReg;
            vi->reg = reg;
        }
        return;
    }
    if (obj->sclass == TK_REGISTER) {
        if (IS_ASM_REGISTER_TYPE(type)) {
            if (!assignable_registers[0]) {
                CError_Error(0xA4, obj->name->name);
            }
            assign_register_to_variable(obj, 0);
        } else {
            CError_Error(0xA4, obj->name->name);
        }
    }
}

// 0x4F3EA0: an asm function's locals: a register variable gets a nonvolatile register (error 0xA4
// without a frame, or for one that cannot be), then each local whose register b137_func_004F3FA0
// reports as 0 gets the locals' area (b137 tests for 0, not -1)
void b137_func_004F3EA0(void) {
    ObjectList* list;
    Object* obj;
    Type* type;

    for (list = locals; list; list = list->next) {
        obj = list->object;
        type = obj->type;
        obj->u.var.info->used = 1;
        if (obj->sclass != TK_REGISTER) {
            continue;
        }
        if (b137_data_006464A5) {
            CError_Error(0xA4, obj->name->name);
        } else if (IS_ASM_REGISTER_TYPE(type)) {
            if (!assignable_registers[0]) {
                CError_Error(0xA4, obj->name->name);
            }
            assign_register_to_variable(obj, 0);
        } else {
            CError_Error(0xA4, obj->name->name);
        }
    }
    for (list = locals; list; list = list->next) {
        if (!b137_func_004F3FA0(list->object)) {
            b137_func_004FB5F0(list->object);
        }
    }
}

// 0x4FB5A0: the variable gets a virtual register (a pair for 64 bits)
void b137_func_004FB5A0(Object* obj, RegClass rclass) {
    VarInfo* vi = obj->u.var.info;
    Type* type = obj->type;
    UInt8 flags;

    vi->rclass = rclass;
    vi->reg = used_virtual_registers[rclass]++;
    flags = VarInfoFlag_InReg;
    if (type->size > 4) {
        vi->regHi = used_virtual_registers[rclass]++;
        flags |= VarInfoFlag_RegPair;
    }
    vi->flags |= flags;
}

// 0x4FB5F0: the variable gets the next suitably aligned bytes of the locals' area
void b137_func_004FB5F0(Object* obj) {
    SInt32 align = CMach_GetTypeAlign(obj->type, 0);

    locals_size += align - 1;
    locals_size &= ~(align - 1);
    obj->u.var.offset = locals_size;
    locals_size += obj->type->size;
}

// 0x4FB630: calls `assign` for each argument with its register (r0-r3; -1 on the stack) and its
// offset in the incoming arguments
void b137_func_004FB630(ArgumentAssigner assign) {
    ObjectList* list;
    Object* obj;
    Type* type;
    SInt32 offset;
    SInt32 reg;

    offset = 0;
    reg = 0;
    for (list = arguments; list; list = list->next) {
        obj = list->object;
        type = obj->type;
        assign(obj, reg <= 3 ? reg : -1, offset);
        offset += (type->size + 3) & ~3;
        reg += (type->size >> 2) + ((type->size & 3) ? 1 : 0);
    }
}

// 0x4FB6A0: an argument lives in the incoming arguments
void b137_func_004FB6A0(Object* obj, SInt32 reg, SInt32 offset) {
    obj->u.var.offset = offset;
    obj->u.var.info->flags |= VarInfoFlag_ParamArea;
}

// 0x4FB6C0 (optimizing): an argument goes in a register, unless it comes on the stack and is
// rarely used
void b137_func_004FB6C0(Object* obj, SInt32 reg, SInt32 offset) {
    VarInfo* vi = obj->u.var.info;
    Type* type = obj->type;

    if (IS_REGISTER_CANDIDATE(obj, vi) && IS_REGISTER_TYPE(type)) {
        if (reg == -1 && vi->usage < 4 && !(vi->flags & 0x40)) {
            return;
        }
        b137_func_004FB5A0(obj, 0);
        if (reg != -1) {
            vi->flags &= ~VarInfoFlag_ParamArea;
        }
    }
}

// 0x4FB760 (not optimizing): only a register variable (VarInfo flag 0x40) goes in a register
void b137_func_004FB760(Object* obj, SInt32 reg, SInt32 offset) {
    VarInfo* vi = obj->u.var.info;
    Type* type = obj->type;

    if (IS_REGISTER_CANDIDATE(obj, vi) && IS_REGISTER_TYPE(type) && (vi->flags & 0x40)) {
        b137_func_004FB5A0(obj, 0);
        if (reg != -1) {
            vi->flags &= ~VarInfoFlag_ParamArea;
        }
    }
}

// 0x4FB7E0 (optimizing): every candidate argument and local in a register
void b137_func_004FB7E0(void) {
    ObjectList* list;
    Object* obj;
    VarInfo* vi;
    Type* type;

    b137_func_004FB630(b137_func_004FB6C0);
    for (list = locals; list; list = list->next) {
        obj = list->object;
        vi = obj->u.var.info;
        type = obj->type;
        if (IS_REGISTER_CANDIDATE(obj, vi) && IS_REGISTER_TYPE(type)) {
            b137_func_004FB5A0(obj, 0);
        }
    }
}

// 0x4FB850 (not optimizing): the compiler's temporaries and the register variables in registers,
// then the most used word-sized variables in the nonvolatile registers left
void b137_func_004FB850(void) {
    ObjectList* list;
    Object* obj;
    Object* best;
    VarInfo* vi;
    Type* type;
    SInt32 bestusage;

    for (list = locals; list; list = list->next) {
        obj = list->object;
        vi = obj->u.var.info;
        type = obj->type;
        if (IS_REGISTER_CANDIDATE(obj, vi) &&
            IS_REGISTER_TYPE(type) &&
            (obj->name->name[0] == '@' || (vi->flags & 0x40))) {
            b137_func_004FB5A0(obj, 0);
        }
    }
    b137_func_004FB630(b137_func_004FB760);
    while (assignable_registers[0]) {
        best = NULL;
        bestusage = -1;
        for (list = arguments; list; list = list->next) {
            obj = list->object;
            vi = obj->u.var.info;
            type = obj->type;
            if (vi->reg == -1 &&
                IS_REGISTER_CANDIDATE(obj, vi) &&
                vi->usage >= bestusage &&
                vi->usage >= 2 &&
                IS_REGISTER_TYPE(type) &&
                type->size <= 4) {
                best = obj;
                bestusage = vi->usage;
            }
        }
        for (list = locals; list; list = list->next) {
            obj = list->object;
            vi = obj->u.var.info;
            type = obj->type;
            if (vi->reg == -1 &&
                IS_REGISTER_CANDIDATE(obj, vi) &&
                vi->usage >= bestusage &&
                vi->usage >= 2 &&
                IS_REGISTER_TYPE(type) &&
                type->size <= 4) {
                best = obj;
                bestusage = vi->usage;
            }
        }
        if (!best) {
            break;
        }
        assign_register_to_variable(best, 0);
    }
}

// 0x4FBA10: the used locals without a register in memory, smallest first
void b137_func_004FBA10(void) {
    ObjectList* list;
    Object* obj;

    for (list = locals; list; list = list->next) {
        obj = list->object;
        if (b137_func_004F3FA0(obj) == -1 && obj->u.var.info->used && obj->type->size == 1) {
            b137_func_004FB5F0(obj);
        }
    }
    for (list = locals; list; list = list->next) {
        obj = list->object;
        if (b137_func_004F3FA0(obj) == -1 && obj->u.var.info->used && obj->type->size == 2) {
            b137_func_004FB5F0(obj);
        }
    }
    for (list = locals; list; list = list->next) {
        obj = list->object;
        if (b137_func_004F3FA0(obj) == -1 &&
            obj->u.var.info->used &&
            obj->type->size > 2 &&
            obj->type->size <= 8) {
            b137_func_004FB5F0(obj);
        }
    }
    for (list = locals; list; list = list->next) {
        obj = list->object;
        if (b137_func_004F3FA0(obj) == -1 &&
            obj->u.var.info->used &&
            obj->type->size > 8 &&
            obj->type->size <= 0x40) {
            b137_func_004FB5F0(obj);
        }
    }
    for (list = locals; list; list = list->next) {
        obj = list->object;
        if (b137_func_004F3FA0(obj) == -1 && obj->u.var.info->used && obj->type->size > 0x40) {
            b137_func_004FB5F0(obj);
        }
    }
}

// 0x4FBB50: a local at the given offset in the incoming arguments (an argument's stack half)
Object* b137_func_004FBB50(Type* type, SInt32 offset) {
    Object* obj = galloc(sizeof(Object));

    memclrw(obj, sizeof(Object));
    obj->otype = OT_OBJECT;
    obj->name = CParser_GetUniqueName();
    obj->type = type;
    obj->datatype = DLOCAL;
    obj->u.var.info = CodeGen_GetNewVarInfo();
    obj->u.var.info->flags |= VarInfoFlag_ParamArea;
    obj->u.var.offset = offset;
    return obj;
}

// 0x4FBBA0: moves an argument into its variable's register: from its argument register (`copy`),
// or loaded from the incoming arguments (`load`)
void b137_func_004FBBA0(Object* obj, SInt32 reg, SInt32 offset, short load, short copy) {
    VarInfo* vi = obj->u.var.info;
    Type* type = obj->type;

    if (!vi->used) {
        return;
    }
    if (reg != -1) {
        if (vi->reg == -1) {
            home_arguments = 1;
        } else if (vi->reg != reg) {
            emitpcode(copy, vi->reg, reg);
            setpcodeflags(0x400000);
            if (type->size > 4) {
                if (reg >= 3) {
                    emitpcode(load, vi->regHi, b137_func_004FBB50(type, offset), 4);
                } else {
                    emitpcode(copy, vi->regHi, reg + 1);
                    setpcodeflags(0x400000);
                }
            }
            if (type->type == TYPEPOINTER) {
                pclastblock->lastPCode->alias = b137_func_00559130(obj);
            }
        }
    } else if (vi->reg != -1) {
        emitpcode(load, vi->reg, obj, 0);
        setpcodeflags(0x8000);
        if (type->size > 4) {
            emitpcode(load, vi->regHi, obj, 4);
            setpcodeflags(0x8000);
        }
    }
}

// 0x4FBCF0
void b137_func_004FBCF0(Object* obj, SInt32 reg, SInt32 offset) {
    b137_func_004FBBA0(obj, reg, offset, PC_ILDW, PC_ICOPY);
}

// 0x4FBD10 (CodeGen_Generator): the arguments in the incoming arguments, the variables in
// registers or memory, then the arguments moved into their registers
void b137_func_004FBD10(void) {
    b137_func_004FB630(b137_func_004FB6A0);
    if (optimizing) {
        b137_func_004FB7E0();
    } else {
        b137_func_004FB850();
    }
    b137_func_004FBA10();
    b137_func_004FB630(b137_func_004FBCF0);
}
