#include "arm/PCode.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/common.h"
#include "compiler/objects.h"

// mwccarm b137 RegClasses.c (0x4FE690..0x4FE8B0): 3.0.1's per-class bookkeeping
// (src/psp/backend/RegClasses.c, func_00461D60..func_00461F50) with one register class and
// b137's PCode. The functions keep their PSP 3.0.1 names.

extern SInt32 n_scratch_registers[RegClassMax];

// The registers a function writes, per class, kept by name for its callers.
typedef struct FuncRegUse {
    struct FuncRegUse* next;
    Object* func;
    UInt32 written[RegClassMax];
} FuncRegUse; // 0x0C

FuncRegUse* funcreguse[0x80]; // 0x616478

void func_00461E40(UInt32* written);

// 0x4FE690: the scratch registers of every class
SInt32 func_00461F50(void) {
    RegClass rclass;
    SInt32 total;

    total = 0;
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        total += n_scratch_registers[rclass];
    }
    return total;
}

// 0x4FE6C0 (ObjGen_Setup): forget every function's register use
void func_00461EE0(void) {
    int i;

    for (i = 0; i < 0x80; i++) {
        funcreguse[i] = NULL;
    }
}

// 0x4FE730: the registers the function's code writes, per class
void func_00461E40(UInt32* written) {
    RegClass rclass;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    int n;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        written[rclass] = 0;
    }
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (n = pcode->argCount, op = pcode->args; n--; op++) {
                if (op->kind == 0 && (op->data.reg.effect & 2)) {
                    written[op->arg] |= 1 << op->data.reg.reg;
                }
            }
        }
    }
}

// 0x4FE7D0 (CodeGen_Generator): records the registers the function writes
void func_00461DF0(Object* func) {
    FuncRegUse* r = galloc(sizeof(FuncRegUse));

    r->func = func;
    func_00461E40(r->written);
    r->next = funcreguse[func->name->hashval & 0x7F];
    funcreguse[func->name->hashval & 0x7F] = r;
}

// 0x4FE820 (branch_subroutine): the registers a function with internal linkage was recorded to
// write, per class; -1 if not known
void func_00461D60(Object* func, UInt32* regs) {
    RegClass rclass;
    FuncRegUse* e;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        regs[rclass] = -1;
    }
    if (!CParser_HasInternalLinkage(func)) {
        return;
    }
    for (e = funcreguse[func->name->hashval & 0x7F]; e; e = e->next) {
        if (e->func == func) {
            break;
        }
    }
    if (!e) {
        return;
    }
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        regs[rclass] = e->written[rclass];
    }
}
