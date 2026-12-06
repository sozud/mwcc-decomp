#ifndef ARM_CODEGENEXPRS_H
#define ARM_CODEGENEXPRS_H

// mwccarm b137's expression code generator (CodeGenExprs.c, CodeGenUtils.c)
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// one handler per ENode kind (0x63CD50, filled by CodeGen_InitExprHandlers): it generates the
// node's code and leaves its value's virtual register in ENode.reg (and regHi for 64 bits)
typedef void (*CodeGenExprHandler)(ENode* expr);
extern CodeGenExprHandler gen_expr_handlers[0x75];

// a new virtual register (b137 has one register class, the GPRs)
extern SInt32 used_virtual_registers[RegClassMax];
#define ALLOC_REG() (used_virtual_registers[0]++)

#define GEN_EXPR(expr) (gen_expr_handlers[(expr)->type](expr))

// where a value is in memory (0x12 bytes, packed): an address mode for a load or store
typedef enum CGLocationKind {
    LOC_OBJECT, // obj + offset (a global or a frame object)
    LOC_REGISTER, // reg + offset
    LOC_INDEXED // reg + index
} CGLocationKind;

#pragma pack(push, 2)
typedef struct CGLocation {
    UInt8 kind; // +0x00: CGLocationKind
    Object* obj; // +0x02: the object (LOC_OBJECT), else the object it points into (for aliasing)
    SInt32 offset; // +0x06
    SInt32 reg; // +0x0A
    SInt32 index; // +0x0E
} CGLocation;
#pragma pack(pop)

// access flags (gen_access_flags): 0x80 volatile, 0x40 const
#define ACCESS_VOLATILE 0x80
#define ACCESS_CONST 0x40

extern void CodeGen_InitExprHandlers(void);
extern void gen_address(ENode* expr, CGLocation* loc);
extern void loc_add_offset(CGLocation* loc, SInt32 offset);
extern void loc_add(CGLocation* out, CGLocation* a, CGLocation* b);
extern UInt32 gen_access_flags(ENode* expr);
extern void loc_flatten(CGLocation* loc);
extern SInt32 gen_load(CGLocation* loc, Type* type, UInt32 flags);
extern void set_memory_info(struct PCode* pcode, Object* obj, Type* type, UInt32 flags);
extern void gen_funccall(ENode* expr);
extern void branch_subroutine(Object* func, SInt32 reg, UInt32* regmask, Boolean flag);
extern void gen_store(SInt32 reg, CGLocation* loc, Type* type, UInt32 flags);
extern void gen_unary_op(ENode* expr, short op);
extern void gen_unary_op64(ENode* expr, short op);
extern void gen_binary_op64(ENode* expr, short op, short opi, short opi_left);
extern void gen_store64(SInt32 first, SInt32 second, CGLocation* loc, Type* type, UInt32 flags);
extern void gen_extend64(SInt32* first, SInt32* second, SInt32 reg, Type* type);
extern SInt32 loc_to_register(CGLocation* loc);
extern void gen_binary_op(ENode* expr, short op, short opi, short opi_left);
extern SInt32 gen_load_constant(SInt32 value); // 0x537720
extern Boolean gen_load_unaligned(
    SInt16 align, CGLocation* loc, Type* type, SInt32* reg
); // 0x538430
extern SInt32 gen_load_word_access(CGLocation* loc, Type* type, UInt32 flags); // 0x538AA0
extern void gen_store_word_access(
    SInt32 reg, CGLocation* loc, Type* type, UInt32 flags
); // 0x538D30
extern void gen_store_unaligned(
    SInt32 reg, CGLocation* loc, Type* type, UInt32 flags, SInt16 align
); // 0x539130
extern void gen_load64(
    SInt32* lo, SInt32* hi, CGLocation* loc, Type* type, UInt32 flags
); // 0x538EA0
// CodeGenStmts.c: compare a register with an immediate and branch (0x4FFAA0)
extern void branch_cond_imm(SInt32 reg, UInt8 cond, SInt32 value, struct PCodeLabel* label);
// CodeGenStructs.c: block moves and clears (each returns a copy of the destination's address)
extern void gen_ldm_stm(short op, SInt32 base, UInt32 mask, UInt32 flags, Object* obj);
extern SInt32 gen_block_move(
    CGLocation* src, UInt32 srcflags, CGLocation* dst, UInt32 dstflags, UInt32 n, SInt32 align
);
extern void gen_struct_store(CGLocation* dst, ENode* value, Type* type, UInt32 flags);
extern SInt32 gen_block_clear(CGLocation* loc, UInt32 flags, UInt32 n, SInt32 align);
extern SInt32 gen_extend(SInt32 reg, Type* type);

#ifdef __cplusplus
}
#endif

#endif
