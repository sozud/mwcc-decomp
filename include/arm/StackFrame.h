#ifndef ARM_STACKFRAME_H
#define ARM_STACKFRAME_H

#include "arm/InterferenceGraph.h"
#include "arm/PCode.h"
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// mwccarm b137's stack frame (StackFrame.c). From the top (the caller's sp) down:
//   the home area of r0-r3 (16 bytes with varargs or when the arguments are homed, else none);
//   the saved registers (stmdb/push), plus r3 when the frame needs 4 bytes of padding;
//   the local variables (locals_size), then the spill slots (spill_size, VarInfo flag 0x80);
//   the outgoing arguments (out_param_size), at sp.
// An incoming argument's offset is frame_size - 16 + its offset; a local's is locals_base (+
// spill_size unless it is a spill slot) + its offset. With a frame pointer in Thumb, the outgoing
// arguments are below it and locals_base is 0.

#pragma pack(push, 2)

// a source position (CodeGenFunction's prologue and epilogue records, a FileOffsetInfo: 12 bytes
// in b137, the file a pointer)
typedef struct StackFramePos {
    void* file;
    SInt32 w[2];
} StackFramePos;

// the statement the prologue and epilogue code is made in: only its source position is read
typedef struct StackFrameStmt {
    UInt8 unk0[0x16];
    StackFramePos pos; // +0x16
} StackFrameStmt;

#pragma pack(pop)

// a function's interrupt kind (0x24: no return offset, 0x0B: 4, 0x10: 8; 0x02 FIQ, 0x40 ...)
#define FUNC_INTERRUPT(f) ((f)->u.func.unk44[4])

extern SInt32 out_param_size; // 0x63A148: the outgoing argument area
extern SInt32 b137_data_0063A17C; // the spill slots' size
extern SInt32 locals_size; // 0x63A1E8: the local variables' size
extern SInt32 home_size; // 0x63A1D8: the home area of r0-r3 (16 or 0)
extern SInt32 saved_size; // 0x63BA9C: the saved registers' size
extern SInt32 b137_data_0063A278; // where the locals start (from sp)
extern SInt32 b137_data_0063CF8C; // the frame size
extern UInt32 saved_mask; // 0x63D0AC: the registers the prologue saves
extern UInt32 used_mask; // 0x63A85C: the real registers the code writes
extern SInt32 saved_count; // 0x616470: the registers saved
extern Boolean home_arguments; // 0x646718: home r0-r3 in the prologue
extern Boolean tail_call; // 0x64641F: the function ends in a call that can become a branch
extern Boolean no_frame_code; // 0x6464B1: the tail call made it frameless (no prologue/epilogue)
extern Boolean frame_aligned; // 0x6464AE: the frame needs no padding to 8 bytes
extern Boolean uses_frame_pointer; // 0x6464A7
extern SInt32 frame_pointer; // 0x63A704: the frame base register (sp, or the frame pointer)
extern Object* base_of_locals; // 0x63CCE8: <base-of-local-variables>
extern Object* base_of_args; // 0x63A7D8: <base-of-incoming-args>

extern Boolean can_tail_call(void);
extern void b137_func_004FC0E0(void); // turns the tail call into a branch
extern void compute_saved_registers(void);
extern void b137_func_004FC760(void); // the frame objects and sizes of a new function
extern void find_high_register_spills(void);
extern void assign_spill_location(Object* obj);
extern void b137_func_004FCFF0(Boolean nooptimize); // the stack-relative loads and stores
extern SInt32 arg_offset_adjust(Object* obj);
extern void b137_func_004FD4F0(void); // the frame sizes
extern void push_frame_statement(StackFrameStmt* stmt);
extern void pop_frame_statement(void);
extern void b137_func_004FDB50(PCodeBlock* block, StackFramePos* pos); // the prologue
extern void b137_func_004FE270(PCodeBlock* block, StackFramePos* pos); // the epilogue
extern void StackFrame_WriteFrameInfo(GList* list);

#ifdef __cplusplus
}
#endif

#endif
