#ifndef ARM_LIVENESS_H
#define ARM_LIVENESS_H

#include "arm/PCode.h"

#pragma pack(push, 2)

typedef struct BlockLiveness {
    UInt32* use; // read before written in the block
    UInt32* def; // written in the block
    UInt32* livein;
    UInt32* liveout; // +0x0C
} BlockLiveness; // 0x10

typedef struct ClassLiveness {
    SInt32 n; // registers in the class
    BlockLiveness* blocks; // by PCodeBlock.blockIndex
    UInt32* current; // scratch: the live set while walking a block
} ClassLiveness; // 0x0C

typedef struct ExitLive {
    char rclass;
    char pad;
    SInt16 reg;
} ExitLive;

typedef struct ExitLiveList {
    SInt32 count;
    ExitLive entries[1];
} ExitLiveList;

#pragma pack(pop)

extern ClassLiveness liveness[RegClassMax];

extern ExitLiveList* exitlive;

extern void allocate_liveness(char rclass);
extern void compute_use_def(char rclass);
extern void solve_liveness(char rclass);
extern void compute_flag_flow(void);
extern void compute_liveness(void);
extern void init_live_registers(PCodeBlock* block);
extern void update_live_registers(PCode* pcode);
extern int dead_pcode(PCode* pcode); // 0x4F8160
extern void deadcodeelimination(Object* func); // 0x509E80 (DeadCodeElimination.c)

#endif
