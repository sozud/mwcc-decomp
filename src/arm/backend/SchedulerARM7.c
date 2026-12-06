// mwccarm b137 SchedulerARM7.c (0x4F6160..0x4F6430): the ARM7 scheduling model (MachineInfo, Scheduler.c): an
// instruction's execution time in cycles by opcode (ARM and Thumb), its result latency, and a
// single-issue pipeline that stays busy for the execution time of what it issued.
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "arm/Scheduler.h"
#include "compiler/CError.h"

extern Boolean b137_data_0063D594; // Thumb

static struct {
    SInt32 lastclock; // +0x0: when the last instruction finished
    PCode* lastinstr; // +0x4
    SInt32 remaining; // +0x8: the cycles the busy instruction still takes
    PCode* busy; // +0xC
    SInt32 clock; // +0x10
} state; // 0x6144C8

// ARM (0x4F6160)
static int ARM7_executiontime(PCode* instr) {
    int r;

    switch (instr->op) {
        case PC_ADC:
        case PC_ADCS:
        case PC_ADD:
        case PC_ADDS:
        case PC_AND:
        case PC_ANDS:
        case PC_BIC:
        case PC_BICS:
        case PC__MOV:
        case PC__MOVS:
        case PC_EOR:
        case PC_EORS:
        case PC_MOV:
        case PC_MOVS:
        case PC_MVN:
        case PC_MVNS:
        case PC_ORR:
        case PC_ORRS:
        case PC_RSB:
        case PC_RSBS:
        case PC_RSC:
        case PC_RSCS:
        case PC_SBC:
        case PC_SBCS:
        case PC_SUB:
        case PC_SUBS:
            r = 1;
            if (instr->args[0].data.reg.reg == 15) {
                r += 2;
            }
            switch (instr->unk2B) {
                case 4:
                case 6:
                case 8:
                case 10:
                    r++;
                    break;
            }
            return r;
        case PC_B:
        case PC_BL:
        case PC_BX:
        case PC_CALL_2:
        case PC_CALL_3:
        case PC_SWI:
        case PC_BLX_2:
            return 3;
        case PC_CMN:
        case PC_CMP:
        case PC_TEQ:
        case PC_TST:
            switch (instr->unk2B) {
                case 4:
                case 6:
                case 8:
                case 10:
                    return 2;
            }
            return 1;
        case PC_DCD:
            return 1;
        case PC_LDA:
        case PC_LDCONST:
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRBT:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_LDRT:
            return *(SInt32*)&instr->args[0].data == 15 ? 5 : 3;
        case PC_LDMDA:
        case PC_LDMDA_2:
        case PC_LDMDA_3:
        case PC_LDMDA_4:
        case PC_LDMDB:
        case PC_LDMDB_2:
        case PC_LDMDB_3:
        case PC_LDMDB_4:
        case PC_LDMIA:
        case PC_LDMIA_2:
        case PC_LDMIA_3:
        case PC_LDMIA_4:
        case PC_LDMIB:
        case PC_LDMIB_2:
        case PC_LDMIB_3:
        case PC_LDMIB_4:
        case PC_LDMFA:
        case PC_LDMFA_2:
        case PC_LDMFA_3:
        case PC_LDMFA_4:
        case PC_LDMEA:
        case PC_LDMEA_2:
        case PC_LDMEA_3:
        case PC_LDMEA_4:
        case PC_LDMFD:
        case PC_LDMFD_2:
        case PC_LDMFD_3:
        case PC_LDMFD_4:
        case PC_LDMED:
        case PC_LDMED_2:
        case PC_LDMED_3:
        case PC_LDMED_4:
            if (instr->args[1].kind != 2) {
                CError_Internal("SchedulerARM7.c", 205);
            }
            r = instr->argCount;
            if (instr->args[1].data.imm.value & 0x8000) {
                return r + 4;
            }
            return r;
        case PC_MLA:
        case PC_MLAS:
            return 7;
        case PC_MRS:
        case PC_MRS_2:
        case PC_MSR:
        case PC_MSR_2:
        case PC_MSR_3:
        case PC_MSR_4:
            return 3;
        case PC_MUL:
        case PC_MULS:
            return 6;
        case PC_NOP_2:
            return 1;
        case PC_SMLAL:
        case PC_SMLALS:
        case PC_SMULL:
        case PC_SMULLS:
        case PC_UMLAL:
        case PC_UMLALS:
        case PC_UMULL:
        case PC_UMULLS:
            return 7;
        case PC_STMDA:
        case PC_STMDA_2:
        case PC_STMDA_3:
        case PC_STMDA_4:
        case PC_STMDB:
        case PC_STMDB_2:
        case PC_STMDB_3:
        case PC_STMDB_4:
        case PC_STMIA:
        case PC_STMIA_2:
        case PC_STMIA_3:
        case PC_STMIA_4:
        case PC_STMIB:
        case PC_STMIB_2:
        case PC_STMIB_3:
        case PC_STMIB_4:
        case PC_STMED:
        case PC_STMED_2:
        case PC_STMED_3:
        case PC_STMED_4:
        case PC_STMFD:
        case PC_STMFD_2:
        case PC_STMFD_3:
        case PC_STMFD_4:
        case PC_STMEA:
        case PC_STMEA_2:
        case PC_STMEA_3:
        case PC_STMEA_4:
        case PC_STMFA:
        case PC_STMFA_2:
        case PC_STMFA_3:
        case PC_STMFA_4:
            return instr->argCount;
        case PC_STR:
        case PC_STRB:
        case PC_STRBT:
        case PC_STRH:
        case PC_STRT:
            return 2;
        case PC_SWP:
        case PC_SWPB:
            return 4;
    }
    return 1;
}

// Thumb (0x4F6250)
static int ARM7_thumbexecutiontime(PCode* instr) {
    int r;

    switch (instr->op) {
        case PC_T_ADC:
        case PC_T_ADD:
        case PC_T_ADD_2:
        case PC_T_ADD_3:
        case PC_T_ADD_4:
        case PC_T_ADD_5:
        case PC_T_ADD_6:
        case PC_T_ADD_7:
        case PC_T_AND:
        case PC_T_ASR:
        case PC_T_BIC:
        case PC_T_CMN:
        case PC_T_CMP:
        case PC_T_CMP_2:
        case PC_T_CMP_3:
        case PC_T_MOV:
        case PC_T_EOR:
        case PC_T_LSL:
        case PC_T_LSR:
        case PC_T_MOV_2:
        case PC_T_MOV_3:
        case PC_T_MUL:
        case PC_T_MVN:
        case PC_T_NEG:
        case PC_T_NOP:
        case PC_T_ORR:
        case PC_T_ROR:
        case PC_T_SBC:
        case PC_T_SUB:
        case PC_T_SUB_2:
        case PC_T_SUB_3:
        case PC_T_SUB_4:
        case PC_T_TST:
        case PC_T_CPY:
            return 1;
        case PC_T_ASR_2:
        case PC_T_COPYQ_L:
        case PC_T_COPYQ_B:
        case PC_T_LSL_2:
        case PC_T_LSR_2:
            return 2;
        case PC_T_B:
        case PC_T_B_2:
            return 3;
        case PC_T_BL:
        case PC_T_BX:
        case PC_T_CALL:
        case PC_T_CALL_2:
            return 4;
        case PC_T_DCD:
        case PC_T_DSD:
        case PC_T_DSD4:
            return 1;
        case PC_T_LDA:
        case PC_T_LDCONST:
        case PC_T_LDR:
        case PC_T_LDR_2:
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_LDR_6:
        case PC_T_LDR_7:
        case PC_T_LDR_8:
        case PC_T_LDR_9:
        case PC_T_LDR_10:
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
        case PC_T_LDRSB:
        case PC_T_LDRSH:
        case PC_T_STR:
        case PC_T_STR_2:
        case PC_T_STR_3:
        case PC_T_STR_4:
        case PC_T_STR_5:
        case PC_T_STRB:
        case PC_T_STRB_2:
        case PC_T_STRB_3:
        case PC_T_STRH:
        case PC_T_STRH_2:
        case PC_T_STRH_3:
            return 1;
        case PC_T_LDMIA:
        case PC_T_STMIA:
            r = instr->argCount;
            if (instr->args[1].data.imm.value & 0x8000) {
                return r + 4;
            }
            return r;
        case PC_T_POP:
        case PC_T_PUSH:
            r = instr->argCount + 1;
            if (instr->args[1].data.imm.value & 0x8000) {
                return r + 4;
            }
            return r;
        case PC_T_SWI:
            return 3;
    }
    return 1;
}

// 0x4F62D0: loads take a cycle more
static int ARM7_armlatency(PCode* instr) {
    int extra = 0;

    switch (instr->op) {
        case PC_LDA:
        case PC_LDCONST:
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRBT:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_LDRT:
        case PC_SWP:
        case PC_SWPB:
            extra = 1;
            break;
    }
    return ARM7_executiontime(instr) + extra;
}

// 0x4F6310
static int ARM7_thumblatency(PCode* instr) {
    int extra = 0;

    switch (instr->op) {
        case PC_T_LDA:
        case PC_T_LDCONST:
        case PC_T_LDMIA:
        case PC_T_LDR:
        case PC_T_LDR_2:
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_LDR_6:
        case PC_T_LDR_7:
        case PC_T_LDR_8:
        case PC_T_LDR_9:
        case PC_T_LDR_10:
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
        case PC_T_LDRSB:
        case PC_T_LDRSH:
            extra = 1;
            break;
    }
    return ARM7_executiontime(instr) + extra;
}

// 0x4F6340
static int ARM7_latency(PCode* instr) {
    if (b137_data_0063D594) {
        return ARM7_thumblatency(instr);
    }
    return ARM7_armlatency(instr);
}

// 0x4F6360
static void ARM7_initialize(void) {
    state.clock = 0;
    state.busy = NULL;
    state.remaining = 0;
    state.lastinstr = NULL;
    state.lastclock = 0;
}

// 0x4F63A0
static int ARM7_can_issue(PCode* instr) {
    if (state.busy) {
        return 0;
    }
    return 1;
}

// 0x4F63C0
static void ARM7_issue(PCode* instr) {
    state.busy = instr;
    state.remaining =
        b137_data_0063D594 ? ARM7_thumbexecutiontime(instr) : ARM7_executiontime(instr);
}

// 0x4F63F0
static void ARM7_advance_clock(void) {
    state.clock++;
    if (--state.remaining == 0) {
        state.lastinstr = state.busy;
        state.lastclock = state.clock;
        state.busy = NULL;
    }
}

MachineInfo machineARM7 = {
    1, 0, ARM7_latency, ARM7_initialize, ARM7_can_issue, ARM7_issue, ARM7_advance_clock, NULL, NULL
};
