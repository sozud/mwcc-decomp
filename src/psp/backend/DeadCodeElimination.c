#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CompilerTools.h"
#include "psp/BE.h"
#include "psp/DeadCodeElimination.h"
#include "psp/Liveness.h"

// Remove instructions whose results are never used, until nothing changes.
void func_004B35D0(Object* func) {
#if MWCC_PS2_SHARED && !MWCC_OLD
    // mwccps2 (b198 0x4BE010, b210): the block and instruction declared first (the
    // PS2 b198 decompilation's eliminatedeadcode); it changes the register allocation
    MPCodeBlock* block;
    MPCode* pc;
    SInt32 changed;
#else
    SInt32 changed;
    MPCodeBlock* block;
    MPCode* pc;
#endif

    do {
        changed = 0;
        func_004C34A0();
        for (block = data_00624FD0; block; block = block->next) {
            if (!(block->flags2E & 0x180) && block->pcodecount) {
                func_004C3460(block);
                for (pc = block->last; pc; pc = pc->prev) {
                    if (func_004C3310(pc)) {
                        changed = 1;
                        deletepcode(pc);
                    } else {
                        func_004C33C0(pc);
                    }
                }
            }
        }
        freeoheap();
    } while (changed);
}
