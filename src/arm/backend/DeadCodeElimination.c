// mwccarm b137's DeadCodeElimination.c (0x509E80): instructions whose results are dead go, until
// none does.
#include "compiler/CompilerTools.h"
#include "arm/Liveness.h"
#include "arm/PCode.h"

// 0x509E80
void deadcodeelimination(Object* func) {
    int changed;
    PCodeBlock* block;
    PCode* pcode;

    do {
        changed = 0;
        compute_liveness();
        for (block = pcbasicblocks; block; block = block->nextBlock) {
            if (!(block->flags & 0x180) && block->pcodeCount) {
                init_live_registers(block);
                for (pcode = block->lastPCode; pcode; pcode = pcode->prevPCode) {
                    if (dead_pcode(pcode)) {
                        changed = 1;
                        deletepcode(pcode);
                    } else {
                        update_live_registers(pcode);
                    }
                }
            }
        }
        freeoheap();
    } while (changed);
}
