#ifndef ARM_SCHEDULER_H
#define ARM_SCHEDULER_H

#include "arm/PCode.h"

#ifdef __cplusplus
extern "C" {
#endif

// mwccarm b137's instruction scheduler (Scheduler.c) and its machine models (SchedulerARM7.c,
// SchedulerARM9.c, SchedulerArm11.c). The model is 3.0.1's (src/psp/backend/Scheduler.c) with
// one more hook: the latency of each dependence edge.
typedef struct MachineInfo {
    int issue_width; // +0x00
    int renames_registers; // +0x04
    int (*latency)(PCode* instr); // +0x08
    void (*initialize)(void); // +0x0C
    int (*can_issue)(PCode* instr); // +0x10
    void (*issue)(PCode* instr); // +0x14
    void (*advance_clock)(void); // +0x18
    void (*dependence)(PCode* a, PCode* b); // +0x1C: told of each new edge (may be NULL)
    // +0x20: the latency of the edge from a to b (may be NULL: a's latency), given a's latency and
    // whether the edge waits for a's result (hasLatency) or not (noLatency)
    int (*edge_latency)(PCode* a, PCode* b, UInt16 latency, Boolean hasLatency, Boolean noLatency);
} MachineInfo; // 0x24

extern MachineInfo machineARM7; // 0x5E7678 (SchedulerARM7.c)
extern MachineInfo machineARM9; // 0x5E7644 (SchedulerARM9.c)
extern MachineInfo machineArm11; // 0x5E760C (SchedulerArm11.c)

// the model of each processor (copts +0x0E), NULL where nothing is scheduled
extern MachineInfo* b137_data_005DF88E[];

extern void scheduleinstructions(void); // 0x4FFA30
extern void setmachineinfo(MachineInfo* mi); // 0x4FFA20

#ifdef __cplusplus
}
#endif

#endif
