// mwccarm b137 SchedulerArm11.c (0x4F5270..0x4F5DA0): the Arm11 scheduling model (MachineInfo,
// Scheduler.c; -proc v6): an instruction's execution time in cycles by opcode (ARM and Thumb), its
// result latency, a single-issue pipeline that stays busy for the execution time of what it issued,
// and the latency of each dependence edge by which operand of the user reads the result.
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
} state; // 0x614498

static int Arm11_addressing(PCode* instr);

// ARM (0x4F5270)
static int Arm11_executiontime(PCode* instr) {
    int r;
    int n;

    r = 1;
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
        case PC_CLZ:
        case PC_CPY:
            if (instr->args[0].data.reg.reg == 15) {
                r += 6;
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
        case PC_BLX_2:
            return 1;
        case PC_BX:
        case PC_CALL_2:
        case PC_BLX:
            return 4;
        case PC_CALL_3:
            return 4;
        case PC_CDP:
        case PC_CDP2:
            return 1;
        case PC_CMN:
        case PC_CMP:
        case PC_TEQ:
        case PC_TST:
            switch (instr->unk2B) {
                case 4:
                case 6:
                case 8:
                case 10:
                    r++;
                    break;
            }
            return r;
        case PC_DCD:
        case PC_SWI:
        case PC_BKPT:
            return 8;
        case PC_LDA:
        case PC_LDCONST:
            return 1;
        case PC_LDC:
        case PC_LDCL:
        case PC_LDC2:
        case PC_LDC2L:
            return 1;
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
            if (instr->args[1].kind != 2) {
                CError_Internal("SchedulerArm11.c", 305);
            }
            if (instr->args[1].data.imm.value & 0x8000) {
                if (instr->args[0].data.reg.reg != 13) {
                    r += 8;
                } else if (instr->cond != 14) {
                    r += 9;
                } else {
                    r += 4;
                }
            }
            n = instr->argCount - 2;
            return r + (n >> 1) + (n & 1);
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRBT:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_LDRT:
        case PC_STR:
        case PC_STRB:
        case PC_STRBT:
        case PC_STRH:
        case PC_STRT:
            if (instr->args[0].data.reg.reg == 15) {
                if (instr->args[1].data.reg.reg == 13) {
                    return instr->cond != 14 ? 8 : 4;
                }
                r = 8;
            }
            switch (Arm11_addressing(instr)) {
                case 2:
                    return r + 1;
            }
            return r;
        case PC_MCR:
        case PC_MCR2:
        case PC_MCRR2:
            return 1;
        case PC_MLA:
        case PC_MUL:
            return 2;
        case PC_MLAS:
        case PC_MULS:
            return 5;
        case PC_MRC:
        case PC_MRC2:
        case PC_MRRC2:
            return 2;
        case PC_MRS:
        case PC_MRS_2:
        case PC_MSR_2:
            return 1;
        case PC_MSR:
            return 4;
        case PC_MSR_3:
        case PC_MSR_4:
            return 5;
        case PC_NOP_2:
            return r;
        case PC_SMLAL:
        case PC_SMULL:
        case PC_UMLAL:
        case PC_UMULL:
            return 3;
        case PC_SMLALS:
        case PC_SMULLS:
        case PC_UMLALS:
        case PC_UMULLS:
            return 6;
        case PC_STC:
        case PC_STCL:
        case PC_STC2:
        case PC_STC2L:
            return 1;
        case PC_SWP:
        case PC_SWPB:
            return 4;
        case PC_CPS:
        case PC_CPSID_2:
        case PC_CPSIE_2:
        case PC_SETENDBE:
        case PC_SETENDLE:
            return 1;
        case PC_CPSID:
        case PC_CPSIE:
            return 2;
        case PC_LDREX:
        case PC_STREX:
            return 2;
        case PC_PKHBT:
        case PC_PKHTB:
        case PC_QADD16:
        case PC_QADD8:
        case PC_QADDSUBX:
        case PC_QSUB16:
        case PC_QSUB8:
        case PC_QSUBADDX:
        case PC_REV:
        case PC_REV16:
        case PC_REVSH:
        case PC_SADD16:
        case PC_SADD8:
        case PC_SADDSUBX:
        case PC_SEL:
        case PC_SHADD16:
        case PC_SHADD8:
        case PC_SHADDSUBX:
        case PC_SHSUB16:
        case PC_SHSUB8:
        case PC_SHSUBADDX:
        case PC_SSAT:
        case PC_SSAT16:
        case PC_SSUB16:
        case PC_SSUB8:
        case PC_SSUBADDX:
        case PC_SXTAB:
        case PC_SXTAB16:
        case PC_SXTAH:
        case PC_SXTB:
        case PC_SXTB16:
        case PC_SXTH:
        case PC_UADD16:
        case PC_UADD8:
        case PC_UADDSUBX:
        case PC_UHADD16:
        case PC_UHADD8:
        case PC_UHADDSUBX:
        case PC_UHSUB16:
        case PC_UHSUB8:
        case PC_UHSUBADDX:
        case PC_UQADD16:
        case PC_UQADD8:
        case PC_UQADDSUBX:
        case PC_UQSUB16:
        case PC_UQSUB8:
        case PC_UQSUBADDX:
        case PC_USAD8:
        case PC_USADA8:
        case PC_USAT:
        case PC_USAT16:
        case PC_USUB16:
        case PC_USUB8:
        case PC_USUBADDX:
        case PC_UXTAB:
        case PC_UXTAB16:
        case PC_UXTAH:
        case PC_UXTB:
        case PC_UXTB16:
        case PC_UXTH:
            return 1;
        case PC_RFEIA:
        case PC_RFEIA_2:
        case PC_RFEIB:
        case PC_RFEIB_2:
        case PC_RFEDA:
        case PC_RFEDA_2:
        case PC_RFEDB:
        case PC_RFEDB_2:
            return 11;
        case PC_SMLAD:
        case PC_SMLADX:
        case PC_SMLSD:
        case PC_SMLSDX:
        case PC_SMUAD:
        case PC_SMUADX:
        case PC_SMUSD:
        case PC_SMUSDX:
            return 1;
        case PC_SMLALD:
        case PC_SMLALDX:
        case PC_SMLSLD:
        case PC_SMLSLDX:
        case PC_SMMLA:
        case PC_SMMLAR:
        case PC_SMMLS:
        case PC_SMMLSR:
        case PC_SMMUL:
        case PC_SMMULR:
            return 2;
        case PC_SRSIA:
        case PC_SRSIA_2:
        case PC_SRSIB:
        case PC_SRSIB_2:
        case PC_SRSDA:
        case PC_SRSDA_2:
        case PC_SRSDB:
        case PC_SRSDB_2:
            return 2;
        case PC_UMAAL:
            return 3;
        case PC_LDRD:
        case PC_STRD:
            if (Arm11_addressing(instr) == 2) {
                r++;
            }
            if (instr->args[1].data.reg.reg == 15) {
                return r + 4;
            }
            return r;
        case PC_MCRR:
        case PC_MRRC:
            return 2;
        case PC_PLD:
            return 1;
        case PC_QADD:
        case PC_QDADD:
        case PC_QDSUB:
        case PC_QSUB:
            return 1;
        case PC_SMLABB:
        case PC_SMLABT:
        case PC_SMLATB:
        case PC_SMLATT:
        case PC_SMLAWB:
        case PC_SMLAWT:
        case PC_SMULBB:
        case PC_SMULBT:
        case PC_SMULTB:
        case PC_SMULTT:
        case PC_SMULWB:
        case PC_SMULWT:
            return 1;
        case PC_SMLALBB:
        case PC_SMLALBT:
        case PC_SMLALTB:
        case PC_SMLALTT:
            return 2;
    }
    return 1;
}

// Thumb (0x4F54D0)
static int Arm11_thumbexecutiontime(PCode* instr) {
    int n;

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
        case PC_T_BL:
        case PC_T_BLX_2:
            return 1;
        case PC_T_BX:
        case PC_T_CALL:
        case PC_T_CALL_2:
        case PC_T_BLX:
            return 4;
        case PC_T_DCD:
        case PC_T_DSD:
            return 8;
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
            n = instr->argCount - 2;
            return (n >> 1) + (n & 1);
        case PC_T_POP:
        case PC_T_PUSH:
            n = instr->argCount - 1;
            return (n >> 1) + (n & 1);
        case PC_T_SWI:
        case PC_T_BKPT:
            return 8;
        case PC_T_CPSIE:
        case PC_T_CPSID:
        case PC_T_SETENDBE:
        case PC_T_SETENDLE:
            return 1;
        case PC_T_SXTB:
        case PC_T_SXTH:
        case PC_T_UXTB:
        case PC_T_UXTH:
            return 1;
    }
    return 1;
}

// 0x4F5550: the execution time and the cycles until the result can be used
static int Arm11_armlatency(PCode* instr) {
    int r;

    r = Arm11_executiontime(instr);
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
        case PC_CLZ:
        case PC_CPY:
            if (instr->args[0].data.reg.reg == 15) {
                break;
            }
            switch (instr->unk2B) {
                case 4:
                case 6:
                case 8:
                case 10:
                    r++;
                    break;
            }
            r++;
            break;
        case PC_CMN:
        case PC_CMP:
        case PC_TEQ:
        case PC_TST:
            switch (instr->unk2B) {
                case 4:
                case 6:
                case 8:
                case 10:
                    r++;
                    break;
            }
            r++;
            break;
        case PC_LDA:
        case PC_LDCONST:
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRBT:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_LDRT:
            if (instr->args[0].data.reg.reg == 15) {
                break;
            }
            switch (Arm11_addressing(instr)) {
                case 0:
                case 1:
                    r += 3;
                    break;
                case 2:
                    r += 4;
                    break;
            }
            break;
        case PC_MLA:
        case PC_MLAS:
        case PC_MUL:
        case PC_MULS:
        case PC_SMLAL:
        case PC_SMULL:
        case PC_UMLAL:
        case PC_UMULL:
            r += 4;
            break;
        case PC_MRC:
        case PC_MRC2:
        case PC_MRRC2:
            r += 3;
            break;
        case PC_SMLALS:
        case PC_SMULLS:
        case PC_UMLALS:
        case PC_UMULLS:
            r += 5;
            break;
        case PC_SWP:
        case PC_SWPB:
            r += 3;
            break;
        case PC_LDREX:
        case PC_STREX:
            r += 3;
            break;
        case PC_PKHBT:
        case PC_PKHTB:
        case PC_REV:
        case PC_REV16:
        case PC_REVSH:
        case PC_SADD16:
        case PC_SADD8:
        case PC_SADDSUBX:
        case PC_SEL:
        case PC_SSUB16:
        case PC_SSUB8:
        case PC_SSUBADDX:
        case PC_SXTAB:
        case PC_SXTAB16:
        case PC_SXTAH:
        case PC_SXTB:
        case PC_SXTB16:
        case PC_SXTH:
        case PC_UADD16:
        case PC_UADD8:
        case PC_UADDSUBX:
        case PC_USUB16:
        case PC_USUB8:
        case PC_USUBADDX:
        case PC_UXTAB:
        case PC_UXTAB16:
        case PC_UXTAH:
        case PC_UXTB:
        case PC_UXTB16:
        case PC_UXTH:
            r += 1;
            break;
        case PC_QADD16:
        case PC_QADD8:
        case PC_QADDSUBX:
        case PC_QSUB16:
        case PC_QSUB8:
        case PC_QSUBADDX:
        case PC_SHADD16:
        case PC_SHADD8:
        case PC_SHADDSUBX:
        case PC_SHSUB16:
        case PC_SHSUB8:
        case PC_SHSUBADDX:
        case PC_SSAT:
        case PC_SSAT16:
        case PC_UHADD16:
        case PC_UHADD8:
        case PC_UHADDSUBX:
        case PC_UHSUB16:
        case PC_UHSUB8:
        case PC_UHSUBADDX:
        case PC_UQADD16:
        case PC_UQADD8:
        case PC_UQADDSUBX:
        case PC_UQSUB16:
        case PC_UQSUB8:
        case PC_UQSUBADDX:
        case PC_USAT:
        case PC_USAT16:
            r += 2;
            break;
        case PC_SMLAD:
        case PC_SMLADX:
        case PC_SMLSD:
        case PC_SMLSDX:
        case PC_SMUAD:
        case PC_SMUADX:
        case PC_SMUSD:
        case PC_SMUSDX:
            r += 3;
            break;
        case PC_SMLALD:
        case PC_SMLSLD:
            r += 3;
            break;
        case PC_SMLALDX:
        case PC_SMLSLDX:
            r += 4;
            break;
        case PC_SMMLA:
        case PC_SMMLAR:
        case PC_SMMLS:
        case PC_SMMLSR:
        case PC_SMMUL:
        case PC_SMMULR:
            r += 4;
            break;
        case PC_UMAAL:
            r += 5;
            break;
        case PC_USAD8:
        case PC_USADA8:
            r += 3;
            break;
        case PC_LDRD:
        case PC_STRD:
            r += 3;
            if (Arm11_addressing(instr) == 2) {
                r++;
            }
            break;
        case PC_MRRC:
            r += 3;
            break;
        case PC_QADD:
        case PC_QDADD:
        case PC_QDSUB:
        case PC_QSUB:
            r += 2;
            break;
        case PC_SMLABB:
        case PC_SMLABT:
        case PC_SMLATB:
        case PC_SMLATT:
        case PC_SMLAWB:
        case PC_SMLAWT:
        case PC_SMULBB:
        case PC_SMULBT:
        case PC_SMULTB:
        case PC_SMULTT:
        case PC_SMULWB:
        case PC_SMULWT:
            r += 3;
            break;
        case PC_SMLALBB:
        case PC_SMLALBT:
        case PC_SMLALTB:
        case PC_SMLALTT:
            r += 4;
            break;
    }
    return r;
}

// 0x4F5630
static int Arm11_thumblatency(PCode* instr) {
    int r;

    r = Arm11_thumbexecutiontime(instr);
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
        case PC_T_ASR_2:
        case PC_T_BIC:
        case PC_T_CMN:
        case PC_T_CMP:
        case PC_T_CMP_2:
        case PC_T_CMP_3:
        case PC_T_MOV:
        case PC_T_COPYQ_L:
        case PC_T_COPYQ_B:
        case PC_T_EOR:
        case PC_T_LSL:
        case PC_T_LSL_2:
        case PC_T_LSR:
        case PC_T_LSR_2:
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
            return r + 1;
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
            return r + 3;
        case PC_T_SXTB:
        case PC_T_SXTH:
        case PC_T_UXTB:
        case PC_T_UXTH:
            return r + 1;
    }
    return r;
}

// 0x4F5660
static int Arm11_latency(PCode* instr) {
    if (b137_data_0063D594) {
        return Arm11_thumblatency(instr);
    }
    return Arm11_armlatency(instr);
}

// 0x4F5680: the latency of the edge from the result in def to the instruction use, by which of
// use's operands reads it: one more for an operand needed early (a shift amount, an address or
// a multiplier), one less for an accumulator
static int Arm11_operandlatency(PCodeArg* def, PCode* use, int latency) {
    SInt16 reg;

    if (def->kind != 0) {
        return latency;
    }
    reg = def->data.reg.reg;
    switch (use->op) {
        case PC_ADC:
        case PC_ADCS:
        case PC_ADD:
        case PC_ADDS:
        case PC_AND:
        case PC_ANDS:
        case PC_BIC:
        case PC_BICS:
        case PC_CMN:
        case PC_CMP:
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
        case PC_TEQ:
        case PC_TST:
        case PC_CLZ:
        case PC_CPY:
            switch (use->unk2B) {
                case 3:
                case 5:
                case 7:
                case 9:
                    if (reg == use->args[2].data.reg.reg) {
                        latency++;
                    }
                    break;
                case 4:
                case 6:
                case 8:
                case 10:
                    if (reg == use->args[3].data.reg.reg) {
                        latency++;
                    } else if (reg == use->args[1].data.reg.reg) {
                        latency--;
                    }
                    break;
            }
            break;
        case PC_LDA:
        case PC_LDCONST:
            break;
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
            if (reg == use->args[0].data.reg.reg) {
                latency++;
            }
            break;
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRBT:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_LDRT:
            if (use->args[0].data.reg.reg == 15) {
                break;
            }
            switch (Arm11_addressing(use)) {
                case 1:
                    if (reg == use->args[1].data.reg.reg) {
                        latency++;
                    } else if (use->args[2].kind == 0 && reg == use->args[2].data.reg.reg) {
                        latency++;
                    }
                    break;
                case 2:
                    if (reg == use->args[2].data.reg.reg) {
                        latency++;
                    }
                    break;
            }
            break;
        case PC_MLA:
        case PC_MLAS:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            } else if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency--;
            }
            break;
        case PC_MUL:
        case PC_MULS:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            } else if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_NOP_2:
            break;
        case PC_SMLAL:
        case PC_UMLAL:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency++;
            } else if (reg == use->args[0].data.reg.reg) {
                latency--;
            }
            break;
        case PC_SMLALS:
        case PC_UMLALS:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency++;
            } else if (reg == use->args[1].data.reg.reg) {
                latency--;
            }
            break;
        case PC_SMULL:
        case PC_SMULLS:
        case PC_UMULL:
        case PC_UMULLS:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency++;
            }
            break;
        case PC_SWP:
        case PC_SWPB:
        case PC_STREX:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_LDREX:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            }
            break;
        case PC_PKHBT:
        case PC_PKHTB:
        case PC_SADDSUBX:
        case PC_SSUBADDX:
        case PC_SXTAB:
        case PC_SXTAB16:
        case PC_SXTAH:
        case PC_UADDSUBX:
        case PC_USUBADDX:
        case PC_UXTAB:
        case PC_UXTAB16:
        case PC_UXTAH:
        case PC_UXTB:
        case PC_UXTB16:
        case PC_UXTH:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_QADD16:
        case PC_QADD8:
        case PC_QSUB16:
        case PC_QSUB8:
        case PC_SHADD16:
        case PC_SHADD8:
        case PC_SHSUB16:
        case PC_SHSUB8:
        case PC_SSAT16:
        case PC_UHADD16:
        case PC_UHADD8:
        case PC_UHSUB16:
        case PC_UHSUB8:
        case PC_UQADD16:
        case PC_UQADD8:
        case PC_UQSUB16:
        case PC_UQSUB8:
        case PC_USAT16:
            break;
        case PC_QADDSUBX:
        case PC_QSUBADDX:
        case PC_SHADDSUBX:
        case PC_SHSUBADDX:
        case PC_SSAT:
        case PC_UHADDSUBX:
        case PC_UHSUBADDX:
        case PC_UQADDSUBX:
        case PC_UQSUBADDX:
        case PC_USAT:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_REV:
        case PC_REV16:
        case PC_REVSH:
        case PC_SXTB:
        case PC_SXTB16:
        case PC_SXTH:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            }
            break;
        case PC_RFEIA:
        case PC_RFEIA_2:
        case PC_RFEIB:
        case PC_RFEIB_2:
        case PC_RFEDA:
        case PC_RFEDA_2:
        case PC_RFEDB:
        case PC_RFEDB_2:
            if (reg == use->args[0].data.reg.reg) {
                latency++;
            }
            break;
        case PC_SADD16:
        case PC_SADD8:
        case PC_SEL:
        case PC_SSUB16:
        case PC_SSUB8:
        case PC_UADD16:
        case PC_UADD8:
        case PC_USUB16:
        case PC_USUB8:
            break;
        case PC_SMLAD:
        case PC_SMLADX:
        case PC_SMLSD:
        case PC_SMLSDX:
        case PC_SMMUL:
        case PC_SMMULR:
        case PC_SMUAD:
        case PC_SMUADX:
        case PC_SMUSD:
        case PC_SMUSDX:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            } else if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_SMLALD:
        case PC_SMLALDX:
        case PC_SMLSLD:
        case PC_SMLSLDX:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency++;
            } else if (reg == use->args[1].data.reg.reg) {
                latency--;
            }
            break;
        case PC_SMMLA:
        case PC_SMMLAR:
        case PC_SMMLS:
        case PC_SMMLSR:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            } else if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency--;
            }
            break;
        case PC_UMAAL:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency++;
            } else if (reg == use->args[0].data.reg.reg) {
                latency--;
            }
            break;
        case PC_USAD8:
        case PC_USADA8:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            } else if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_LDRD:
        case PC_STRD:
            switch (Arm11_addressing(use)) {
                case 1:
                    if (reg == use->args[2].data.reg.reg) {
                        latency++;
                    } else if (use->args[3].kind == 0 && reg == use->args[3].data.reg.reg) {
                        latency++;
                    }
                    break;
                case 2:
                    if (reg == use->args[3].data.reg.reg) {
                        latency++;
                    }
                    break;
            }
            break;
        case PC_QADD:
        case PC_QSUB:
            break;
        case PC_QDADD:
        case PC_QDSUB:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_SMLABB:
        case PC_SMLABT:
        case PC_SMLATB:
        case PC_SMLATT:
        case PC_SMLAWB:
        case PC_SMLAWT:
        case PC_SMULBB:
        case PC_SMULBT:
        case PC_SMULTB:
        case PC_SMULTT:
        case PC_SMULWB:
        case PC_SMULWT:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            } else if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_SMLALBB:
        case PC_SMLALBT:
        case PC_SMLALTB:
        case PC_SMLALTT:
            if (reg == use->args[2].data.reg.reg) {
                latency++;
            } else if (reg == use->args[3].data.reg.reg) {
                latency++;
            } else if (reg == use->args[1].data.reg.reg) {
                latency--;
            }
            break;
    }
    return latency;
}

// 0x4F5AF0: the second result of a long multiply or a doubleword load or store
static PCodeArg* Arm11_secondresult(PCode* instr) {
    switch (instr->op) {
        case PC_SMLAL:
        case PC_SMLALS:
        case PC_SMULL:
        case PC_SMULLS:
        case PC_UMLAL:
        case PC_UMLALS:
        case PC_UMULL:
        case PC_UMULLS:
        case PC_SMLALD:
        case PC_SMLALDX:
        case PC_SMLSLD:
        case PC_SMLSLDX:
        case PC_UMAAL:
        case PC_LDRD:
        case PC_STRD:
            return &instr->args[1];
    }
    return NULL;
}

// 0x4F5B40
static int Arm11_armedgelatency(PCode* a, PCode* b, int latency) {
    PCodeArg* arg;

    if (a->args[0].kind != 0) {
        return latency;
    }
    latency = Arm11_operandlatency(&a->args[0], b, latency);
    if ((arg = Arm11_secondresult(a))) {
        latency = Arm11_operandlatency(arg, b, latency);
    }
    return latency;
}

// 0x4F5B90: Thumb goes by the defining instruction (a shift, load or store, extend)
static int Arm11_thumbedgelatency(PCode* a, PCode* use, int latency) {
    SInt16 reg;

    if (a->args[0].kind != 0) {
        return latency;
    }
    reg = a->args[0].data.reg.reg;
    switch (a->op) {
        case PC_T_ASR:
        case PC_T_LSL:
        case PC_T_LSR:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            }
            break;
        case PC_T_ASR_2:
        case PC_T_LSL_2:
        case PC_T_LSR_2:
            if (reg == use->args[0].data.reg.reg) {
                latency++;
            } else if (reg == use->args[1].data.reg.reg) {
                latency++;
            }
            break;
        case PC_T_LDMIA:
        case PC_T_STMIA:
            if (reg == use->args[0].data.reg.reg) {
                latency++;
            }
            break;
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_STR:
        case PC_T_STR_2:
        case PC_T_STRB_2:
        case PC_T_STRH:
        case PC_T_STRH_2:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            }
            break;
        case PC_T_LDR_6:
        case PC_T_LDRB_3:
        case PC_T_LDRH_3:
        case PC_T_LDRSB:
        case PC_T_LDRSH:
        case PC_T_STR_3:
        case PC_T_STRB_3:
        case PC_T_STRH_3:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            } else if (reg == use->args[2].data.reg.reg) {
                latency++;
            }
            break;
        case PC_T_SXTB:
        case PC_T_SXTH:
        case PC_T_UXTB:
        case PC_T_UXTH:
            if (reg == use->args[1].data.reg.reg) {
                latency++;
            }
            break;
    }
    return latency;
}

// 0x4F5C50
static int Arm11_edge_latency(
    PCode* a, PCode* b, UInt16 latency, Boolean hasLatency, Boolean noLatency
) {
    if (!hasLatency) {
        return latency;
    }
    if (b137_data_0063D594) {
        return Arm11_thumbedgelatency(a, b, latency);
    }
    return Arm11_armedgelatency(a, b, latency);
}

// 0x4F5C90
static void Arm11_initialize(void) {
    state.clock = 0;
    state.busy = NULL;
    state.remaining = 0;
    state.lastinstr = NULL;
    state.lastclock = 0;
}

// 0x4F5CD0
static int Arm11_can_issue(PCode* instr) {
    if (state.busy) {
        return 0;
    }
    return 1;
}

// 0x4F5CF0
static void Arm11_issue(PCode* instr) {
    state.busy = instr;
    state.remaining =
        b137_data_0063D594 ? Arm11_thumbexecutiontime(instr) : Arm11_executiontime(instr);
}

// 0x4F5D20
static void Arm11_advance_clock(void) {
    state.clock++;
    if (--state.remaining == 0) {
        state.lastinstr = state.busy;
        state.lastclock = state.clock;
        state.busy = NULL;
    }
}

// 0x4F5D60: the kind of a load or store's addressing mode (instr->unk2B): 1 or 2 (by the offset's
// form), 0 for none
static int Arm11_addressing(PCode* instr) {
    switch (instr->unk2B) {
        case 12:
        case 13:
        case 25:
        case 26:
        case 38:
        case 39:
        case 51:
            return 1;
        case 14:
        case 16:
        case 17:
        case 18:
        case 19:
        case 20:
        case 21:
        case 22:
        case 23:
        case 24:
        case 27:
        case 29:
        case 30:
        case 31:
        case 32:
        case 33:
        case 34:
        case 35:
        case 36:
        case 37:
        case 40:
        case 42:
        case 43:
        case 44:
        case 45:
        case 46:
        case 47:
        case 48:
        case 49:
        case 50:
            return 2;
        case 15:
        case 28:
        case 41:
            return instr->args[3].data.imm.value == 2 ? 1 : 2;
    }
    return 0;
}

MachineInfo machineArm11 = {
    1,
    0,
    Arm11_latency,
    Arm11_initialize,
    Arm11_can_issue,
    Arm11_issue,
    Arm11_advance_clock,
    NULL,
    Arm11_edge_latency
};
