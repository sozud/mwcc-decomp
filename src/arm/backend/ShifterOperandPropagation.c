// mwccarm b137 ShifterOperandPropagation.c (0x5111F0..0x512020): a MOV of an immediate or of a
// shifted register (Thumb: a small constant) is folded into the instructions that use its result
// as their second operand (the shifter operand, or a load's or store's register offset), through
// the propagation framework (CopyPropagation.c). The MOV goes when every use took it.
//
// PCode.unk2B is the shape of the second operand: 1 an immediate, 2 a register, 3..10 a register
// shifted (LSL, LSR, ASR, ROR) by an immediate (odd) or a register (even), 11 RRX; a load or store
// with a register offset is 0xD, and 0xF..0x16 the same offset shifted (LSL, LSR, ASR, ROR).
#include "arm/CopyPropagation.h"
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "compiler/CError.h"
#include "compiler/Registers.h"

extern Boolean b137_data_0063D594; // Thumb
extern UInt8 b137_data_0063D775; // the optimization level
extern void b137_func_005015A0(PCode* from, PCode* to); // PCodeInfo.c: a replacement's memory flags

int shifter_propagations; // 0x63A74C

// 0x5111F0
static int is_shifter_candidate(PCode* pcode) {
    SInt32 value;

    if (pcode->flags & 0x180) {
        return 0;
    }
    if (pcode->args[0].data.reg.reg < n_real_registers[pcode->args[0].arg]) {
        return 0;
    }
    if (pcode->op == PC_MOV && pcode->unk2B == 2) {
        return 1;
    }
    if (pcode->op == PC_T_MOV_2) {
        return 1;
    }
    if (pcode->op == PC_T_LDCONST) {
        value = pcode->args[1].data.imm.value;
        if (value > 0 && value < 0x100) {
            return 1;
        }
    }
    if (pcode->op == PC_MOV && pcode->unk2B != 2) {
        return 1;
    }
    return 0;
}

// an instruction from `from` up to `to` (or the end of its block) writes reg1 (when check1) or
// reg2 (when check2)
static int writesshiftregisters(
    PCode* from, PCode* to, Boolean check1, int reg1, Boolean check2, int reg2
) {
    PCode* pcode;
    PCodeArg* op;
    int i;

    for (pcode = from; pcode && pcode != to; pcode = pcode->nextPCode) {
        for (i = pcode->argCount, op = pcode->args; i--; op++) {
            if (op->kind == 0 && op->arg == 0 && (op->data.reg.effect & 2)) {
                if ((check1 && op->data.reg.reg == reg1) || (check2 && op->data.reg.reg == reg2)) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

// 0x511280
static int shifterpropagatestouse(int candidateID, int useID) {
    PCode* candidate;
    PCode* use;
    PCodeBlock* useblock;
    PCodeBlock* candblock;
    PCode* pcode;
    Boolean checkrm;
    Boolean checkrs;
    int candreg;
    int rm;
    int rs;

    candidate = Candidates[candidateID].pcode;
    use = Uses[useID].pcode;
    checkrm = 0;
    candreg = candidate->args[0].data.reg.reg;
    checkrs = 0;
    if (!(useblock = use->block)) {
        recursive_propagation = 1;
        return 0;
    }
    if (!(candblock = candidate->block)) {
        recursive_propagation = 1;
        return 0;
    }
    if (use->flags & 0x180) {
        return 0;
    }

    switch (use->op) {
        case PC__MOV:
        case PC_CPY:
        case PC_T_MOV:
            if (candreg != use->args[1].data.reg.reg) {
                return 0;
            }
            if (candidate->unk2B != 1) {
                return 0;
            }
            break;
        case PC_CMN:
        case PC_CMP:
        case PC_MOV:
        case PC_MOVS:
        case PC_MVN:
        case PC_MVNS:
        case PC_TEQ:
        case PC_TST:
            if (candreg != use->args[1].data.reg.reg) {
                return 0;
            }
        case PC_ADC:
        case PC_ADCS:
        case PC_ADD:
        case PC_ADDS:
        case PC_AND:
        case PC_ANDS:
        case PC_BIC:
        case PC_BICS:
        case PC_EOR:
        case PC_EORS:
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
            if (candreg != use->args[1].data.reg.reg && candreg != use->args[2].data.reg.reg) {
                return 0;
            }
            if (use->unk2B != 2) {
                return 0;
            }
            switch (candidate->unk2B) {
                case 4:
                case 6:
                case 8:
                case 10:
                    checkrs = 1;
                    rs = candidate->args[2].data.reg.reg;
                case 3:
                case 5:
                case 7:
                case 9:
                case 11:
                    checkrm = 1;
                    rm = candidate->args[1].data.reg.reg;
                    break;
            }
            break;
        case PC_T_ADD_3:
        case PC_T_SUB_3:
            if (candreg != use->args[2].data.reg.reg) {
                return 0;
            }
            if (candidate->args[1].data.imm.value > 7 || candidate->args[1].data.imm.value < 0) {
                if (use->args[0].data.reg.reg != use->args[1].data.reg.reg) {
                    return 0;
                }
            }
            break;
        case PC_T_CMP_2:
            if (candreg != use->args[2].data.reg.reg) {
                return 0;
            }
            break;
        case PC_LDR:
        case PC_STR:
            if (use->unk2B != 0xD) {
                return 0;
            }
            if (candreg != use->args[1].data.reg.reg && candreg != use->args[2].data.reg.reg) {
                return 0;
            }
            if (candidate->unk2B == 1) {
                return 0;
            }
            if (candidate->args[2].kind != 2) {
                return 0;
            }
            switch (candidate->unk2B) {
                case 4:
                case 6:
                case 8:
                case 10:
                    checkrs = 1;
                    rs = candidate->args[2].data.reg.reg;
                case 3:
                case 5:
                case 7:
                case 9:
                case 11:
                    checkrm = 1;
                    rm = candidate->args[1].data.reg.reg;
                    break;
            }
            break;
        default:
            return 0;
    }

    if (candidate->flags & 0x200) {
        for (pcode = candidate->nextPCode; pcode && pcode != use; pcode = pcode->nextPCode) {
            if (pcode->flags & 0x400) {
                return 0;
            }
            if (pcode->flags & 0x200) {
                break;
            }
        }
    }

    if (candblock == useblock && precedes(candidate, use)) {
        if (checkrm || checkrs) {
            if (writesshiftregisters(candidate->nextPCode, use, checkrm, rm, checkrs, rs)) {
                return 0;
            }
        }
        return 1;
    }

    useblock = use->block;
    if (!((propinfo[useblock->blockIndex].in[candidateID >> 5] >> (candidateID & 31)) & 1)) {
        return 0;
    }
    if (checkrm || checkrs) {
        if (writesshiftregisters(useblock->firstPCode, use, checkrm, rm, checkrs, rs)) {
            return 0;
        }
    }
    return 1;
}

// 0x5117B0: a register copy
static Boolean is_register_move(PCode* pcode) {
    switch (pcode->op) {
        case PC__MOV:
        case PC_CPY:
        case PC_T_MOV:
            return 1;
    }
    return 0;
}

// the instruction new replaces use: it takes use's flags and condition
static void replaceuse(PCode* use, PCode* newpc) {
    newpc->flags = use->flags;
    newpc->cond = use->cond;
    deletepcode(use);
}

#define ARGTAG(pc, i) (*(SInt32*)&(pc)->args[i].data.placeholder[4])

// 0x5117E0
static void shifterpropagated(int candidateID) {
    Candidate* cand;
    PCode* candidate;
    RegUseOrDef* list;
    PCode* use;
    PCode* newpc;
    Boolean kept;
    int candreg;
    int other;
    int base;
    int i;
    SInt32 op;
    SInt32 shift;
    UInt8 shape;
    UInt8 mode;
    PCodeBlock* block;

    candidate = Candidates[candidateID].pcode;
    cand = &Candidates[candidateID];
    kept = 0;
    if (!candidate->block) {
        return;
    }
    candreg = candidate->args[0].data.reg.reg;

    for (list = cand->list; list; list = list->next) {
        use = Uses[list->id].pcode;
        if (!use->block) {
            kept = 1;
            continue;
        }
        if (is_register_move(use) && use->args[0].data.reg.reg != candidate->args[1].data.reg.reg) {
            for (i = 0; i < number_of_candidates; i++) {
                if (Candidates[i].pcode == use) {
                    for (block = pcbasicblocks; block; block = block->nextBlock) {
                        propinfo[block->blockIndex].in[i >> 5] &= ~(1 << (i & 31));
                    }
                    break;
                }
            }
        }

        switch (use->op) {
            case PC__MOV:
            case PC_CPY:
            case PC_T_MOV:
                if (b137_data_0063D594) {
                    use->op = PC_T_MOV_2;
                } else {
                    use->op = PC_MOV;
                    use->unk2B = 1;
                }
                use->args[1].kind = 2;
                use->args[1].data.imm.value = candidate->args[1].data.imm.value;
                use->flags &= ~(UInt64)fIsMove;
                break;
            case PC_ADC:
            case PC_ADCS:
            case PC_ADD:
            case PC_ADDS:
            case PC_AND:
            case PC_ANDS:
            case PC_BIC:
            case PC_BICS:
            case PC_EOR:
            case PC_EORS:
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
                if (candreg == use->args[2].data.reg.reg) {
                    op = use->op;
                    i = 1;
                } else {
                    // the candidate is the first operand: the operation is reversed
                    switch (use->op) {
                        case PC_RSB:
                            op = PC_SUB;
                            break;
                        case PC_RSBS:
                            op = PC_SUBS;
                            break;
                        case PC_RSC:
                            op = PC_SBC;
                            break;
                        case PC_RSCS:
                            op = PC_SBCS;
                            break;
                        case PC_SBC:
                            op = PC_RSC;
                            break;
                        case PC_SBCS:
                            op = PC_RSCS;
                            break;
                        case PC_SUB:
                            op = PC_RSB;
                            break;
                        case PC_SUBS:
                            op = PC_RSBS;
                            break;
                        default:
                            op = use->op;
                            break;
                    }
                    i = 2;
                }
                shape = candidate->unk2B;
                switch (shape) {
                    case 1:
                        newpc = emitpcodebefore(
                            use,
                            (SInt16)op,
                            use->args[0].data.reg.reg,
                            use->args[i].data.reg.reg,
                            shape,
                            candidate->args[1].data.imm.value
                        );
                        ARGTAG(newpc, 1) = ARGTAG(use, i);
                        replaceuse(use, newpc);
                        break;
                    case 3:
                    case 5:
                    case 7:
                    case 9:
                        newpc = emitpcodebefore(
                            use,
                            (SInt16)op,
                            use->args[0].data.reg.reg,
                            use->args[i].data.reg.reg,
                            shape,
                            candidate->args[1].data.reg.reg,
                            candidate->args[2].data.imm.value
                        );
                        ARGTAG(newpc, 1) = ARGTAG(use, i);
                        ARGTAG(newpc, 2) = ARGTAG(candidate, 1);
                        replaceuse(use, newpc);
                        break;
                    case 4:
                    case 6:
                    case 8:
                    case 10:
                        newpc = emitpcodebefore(
                            use,
                            (SInt16)op,
                            use->args[0].data.reg.reg,
                            use->args[i].data.reg.reg,
                            shape,
                            candidate->args[1].data.reg.reg,
                            candidate->args[2].data.reg.reg
                        );
                        ARGTAG(newpc, 1) = ARGTAG(use, i);
                        ARGTAG(newpc, 2) = ARGTAG(candidate, 1);
                        ARGTAG(newpc, 3) = ARGTAG(candidate, 2);
                        replaceuse(use, newpc);
                        break;
                    case 11:
                        newpc = emitpcodebefore(
                            use,
                            (SInt16)op,
                            use->args[0].data.reg.reg,
                            use->args[i].data.reg.reg,
                            shape,
                            candidate->args[1].data.reg.reg
                        );
                        ARGTAG(newpc, 1) = ARGTAG(use, i);
                        ARGTAG(newpc, 2) = ARGTAG(candidate, 1);
                        replaceuse(use, newpc);
                        break;
                    default:
                        CError_Internal("ShifterOperandPropagation.c", 428);
                        break;
                }
                break;
            case PC_MOV:
                if (use->unk2B != 2) {
                    kept = 1;
                    break;
                }
            case PC_CMN:
            case PC_CMP:
            case PC_MOVS:
            case PC_MVN:
            case PC_MVNS:
            case PC_TEQ:
            case PC_TST:
                shape = candidate->unk2B;
                switch (shape) {
                    case 1:
                        newpc = emitpcodebefore(
                            use,
                            use->op,
                            use->args[0].data.reg.reg,
                            shape,
                            candidate->args[1].data.imm.value
                        );
                        ARGTAG(newpc, 0) = ARGTAG(use, 0);
                        replaceuse(use, newpc);
                        break;
                    case 3:
                    case 5:
                    case 7:
                    case 9:
                        newpc = emitpcodebefore(
                            use,
                            use->op,
                            use->args[0].data.reg.reg,
                            shape,
                            candidate->args[1].data.reg.reg,
                            candidate->args[2].data.imm.value
                        );
                        ARGTAG(newpc, 0) = ARGTAG(use, 0);
                        ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                        replaceuse(use, newpc);
                        break;
                    case 4:
                    case 6:
                    case 8:
                    case 10:
                        newpc = emitpcodebefore(
                            use,
                            use->op,
                            use->args[0].data.reg.reg,
                            shape,
                            candidate->args[1].data.reg.reg,
                            candidate->args[2].data.reg.reg
                        );
                        ARGTAG(newpc, 0) = ARGTAG(use, 0);
                        ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                        ARGTAG(newpc, 2) = ARGTAG(candidate, 2);
                        replaceuse(use, newpc);
                        break;
                    case 11:
                        newpc = emitpcodebefore(
                            use,
                            use->op,
                            use->args[0].data.reg.reg,
                            shape,
                            candidate->args[1].data.reg.reg
                        );
                        ARGTAG(newpc, 0) = ARGTAG(use, 0);
                        ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                        replaceuse(use, newpc);
                        break;
                    default:
                        CError_Internal("ShifterOperandPropagation.c", 488);
                        break;
                }
                break;
            case PC_T_ADD_3:
            case PC_T_SUB_3:
                shift = candidate->args[1].data.imm.value;
                if (shift <= 7 && shift >= 0) {
                    use->op = use->op == PC_T_ADD_3 ? PC_T_ADD : PC_T_SUB;
                    use->args[2].kind = 2;
                    use->args[2].data.imm.value = shift;
                } else {
                    newpc = emitpcodebefore(
                        use,
                        use->op == PC_T_ADD_3 ? PC_T_ADD_2 : PC_T_SUB_2,
                        use->args[0].data.reg.reg,
                        shift
                    );
                    ARGTAG(newpc, 0) = ARGTAG(use, 0);
                    newpc->flags = use->flags;
                    deletepcode(use);
                }
                break;
            case PC_T_CMP_2:
                use->op = PC_T_CMP;
                use->args[1].kind = 2;
                use->args[1].data.imm.value = candidate->args[1].data.imm.value;
                break;
            case PC_LDR:
            case PC_STR:
                base = candidate->args[1].data.reg.reg;
                shift = candidate->args[2].data.imm.value;
                if (use->args[1].data.reg.reg == candidate->args[0].data.reg.reg) {
                    other = use->args[2].data.reg.reg;
                } else if (use->args[2].data.reg.reg == candidate->args[0].data.reg.reg) {
                    other = use->args[1].data.reg.reg;
                } else {
                    CError_Internal("ShifterOperandPropagation.c", 532);
                }
                switch (candidate->unk2B) {
                    case 3:
                        mode = use->unk2B == 0xD ? 0xF : 0x10;
                        newpc = emitpcodebefore(
                            use, use->op, use->args[0].data.reg.reg, mode, other, base, shift
                        );
                        break;
                    case 5:
                        mode = use->unk2B == 0xD ? 0x11 : 0x12;
                        newpc = emitpcodebefore(
                            use, use->op, use->args[0].data.reg.reg, mode, other, base, shift
                        );
                        break;
                    case 7:
                        mode = use->unk2B == 0xD ? 0x13 : 0x14;
                        newpc = emitpcodebefore(
                            use, use->op, use->args[0].data.reg.reg, mode, other, base, shift
                        );
                        break;
                    case 9:
                        mode = use->unk2B == 0xD ? 0x15 : 0x16;
                        newpc = emitpcodebefore(
                            use, use->op, use->args[0].data.reg.reg, mode, other, base, shift
                        );
                        break;
                    default:
                        CError_Internal("ShifterOperandPropagation.c", 555);
                        break;
                }
                ARGTAG(newpc, 1) = ARGTAG(use, 1);
                ARGTAG(newpc, 2) = ARGTAG(candidate, 1);
                b137_func_005015A0(use, newpc);
                deletepcode(use);
                break;
            default:
                kept = 1;
                break;
        }
    }

    if (!kept) {
        deletepcode(candidate);
    }
    propagated_instructions = 1;
}

static Propagation shifter_prop = {
    is_shifter_candidate,
    shifterpropagatestouse,
    shifterpropagated,
    "arm_MOV",
    "arm_MOVS",
    "mov%s",
    0x100,
    {0},
    0
};

// 0x511FE0
void propagateshifteroperands(Object* proc) {
    propagateinstructions(proc, &shifter_prop, b137_data_0063D775 >= 4 ? 4 : 1, 1);
    shifter_propagations = propagated_instructions;
}
