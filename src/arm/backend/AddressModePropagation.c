// mwccarm b137 AddressModePropagation.c (0x512020..0x513650): an address computation (an add of a
// register, of an immediate or of a shifted register, the address of a local, a shifted MOV) is
// folded into the loads and stores (and adds and moves) that use it, through the propagation
// framework (CopyPropagation.c). The candidate always goes once its uses are rewritten.
#include "arm/CopyPropagation.h"
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "compiler/Alias.h"
#include "compiler/CError.h"
#include "compiler/Registers.h"
#include "compiler/objects.h"

extern Boolean b137_data_0063D594; // Thumb
extern UInt8 b137_data_0063D775; // the optimization level
extern Boolean uses_frame_pointer; // the function has a frame pointer
extern SInt32 frame_pointer; // StackFrame.c
extern SInt32 b137_data_0063A17C; // StackFrame.c: the spill slots' size
extern SInt32 b137_data_0063A278; // StackFrame.c: where the locals start (from sp)
extern SInt32 b137_data_0063CF8C; // StackFrame.c: the frame size
extern int b137_func_004F9680(Object* obj); // the local is an incoming argument
extern int nbytes_loaded_or_stored_by(PCode* pcode); // PCodeInfo.c
extern int writesbackbase(PCode* pcode); // CopyPropagation.c
extern int is_rotated_imm8(UInt32 value); // PCodeInfo.c

int address_propagations; // 0x63BB00

#define ARGTAG(pc, i) (*(SInt32*)&(pc)->args[i].data.placeholder[4])

// a local's offset from the stack pointer
static inline SInt32 local_offset(Object* obj) {
    if (b137_func_004F9680(obj)) {
        return b137_data_0063CF8C - 0x10 + obj->u.var.offset;
    }
    if (obj->u.var.info->flags & 0x80) {
        return b137_data_0063A278 + obj->u.var.offset;
    }
    return b137_data_0063A278 + b137_data_0063A17C + obj->u.var.offset;
}

// 0x512020: an add of a register shifted by an immediate
static Boolean is_add_shifted(PCode* pcode) {
    if (pcode->op == PC_ADD) {
        switch (pcode->unk2B) {
            case 3:
            case 5:
            case 7:
            case 9:
                return 1;
        }
        return 0;
    }
    return 0;
}

// 0x512050: a move of a register shifted by an immediate
static Boolean is_mov_shifted(PCode* pcode) {
    if (pcode->op == PC_MOV) {
        switch (pcode->unk2B) {
            case 3:
            case 5:
            case 7:
            case 9:
                return 1;
        }
        return 0;
    }
    return 0;
}

// 0x512080
static int is_addr_candidate(PCode* pcode) {
    int result;
    int shifted;
    int virtualreg;
    int isaddress;
    int isregadd;
    int isadd;
    int isimmadd;
    int islocal;

    result = 1;
    shifted = 1;
    virtualreg = 0;
    isaddress = 0;
    if (!(pcode->flags & 0x180)) {
        isregadd = 0;
        islocal = 1;
        isimmadd = 1;
        isadd = 1;
        if (pcode->op == PC_ADD && pcode->unk2B == 2) {
            isregadd = 1;
        }
        if (!isregadd && pcode->op != PC_T_ADD_3) {
            isadd = 0;
        }
        if (!isadd && !(pcode->op == PC_ADD && pcode->unk2B == 1) && pcode->op != PC_T_ADD) {
            isimmadd = 0;
        }
        if (!isimmadd &&
            !((pcode->op == PC_LDA || pcode->op == PC_T_LDA) &&
              pcode->args[1].kind == 4 &&
              pcode->args[1].data.mem.obj->datatype == DLOCAL)) {
            islocal = 0;
        }
        if (islocal) {
            isaddress = 1;
        }
    }
    if (isaddress && pcode->args[0].data.reg.reg >= n_real_registers[pcode->args[0].arg]) {
        virtualreg = 1;
    }
    if (!virtualreg && !is_add_shifted(pcode)) {
        shifted = 0;
    }
    if (!shifted && !is_mov_shifted(pcode)) {
        result = 0;
    }
    return result;
}

// 0x5121A0: the load or store addressing mode of a shift
static UInt8 shiftmode(UInt8 shape) {
    switch (shape) {
        case 3:
            return 0xF;
        case 5:
            return 0x11;
        case 7:
            return 0x13;
        case 9:
            return 0x15;
    }
    CError_Internal("AddressModePropagation.c", 180);
    return shape;
}

// 0x5121E0
static SInt32 addimmediate(PCode* pcode) {
    return pcode->args[2].data.imm.value;
}

// 0x5121F0: a load or store can take the offset
static Boolean offset_in_range(SInt16 op, SInt32 offset) {
    switch (op) {
        case PC_LDR:
        case PC_LDRB:
        case PC_STR:
        case PC_STRB:
            if (offset > -4095 && offset < 0x1000) {
                return 1;
            }
            break;
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_STRH:
        case PC_LDRD:
        case PC_STRD:
            if (offset > 0 && offset < 0xFF) {
                return 1;
            }
            break;
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_STR:
        case PC_T_STR_2:
            if (!(offset & 3) && offset >= 0 && offset < 0x3FF) {
                return 1;
            }
            break;
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_STRB:
        case PC_T_STRB_2:
            if (offset >= 0 && offset < 0x1F) {
                return 1;
            }
            break;
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_STRH:
        case PC_T_STRH_2:
            if (!(offset & 1) && offset >= 0 && offset < 0x3F) {
                return 1;
            }
            break;
    }
    return 0;
}

// 0x5122D0: the Thumb load or store of a local (sp-relative when there is no frame pointer)
static SInt16 thumb_local_op(SInt16 op, Boolean* immonly) {
    switch (op) {
        case PC_T_LDR_4:
        case PC_T_LDR_5:
            if (!uses_frame_pointer) {
                *immonly = 1;
                return PC_T_LDR_9;
            }
            *immonly = 0;
            return PC_T_LDR_4;
        case PC_T_STR:
        case PC_T_STR_2:
            if (!uses_frame_pointer) {
                *immonly = 1;
                return PC_T_STR_4;
            }
            *immonly = 0;
            return PC_T_STR;
        case PC_T_LDRB:
        case PC_T_LDRB_2:
            *immonly = 0;
            return PC_T_LDRB;
        case PC_T_LDRH:
        case PC_T_LDRH_2:
            *immonly = 0;
            return PC_T_LDRH;
        case PC_T_STRB:
        case PC_T_STRB_2:
            return PC_T_STRB;
        case PC_T_STRH:
        case PC_T_STRH_2:
            *immonly = 0;
            return PC_T_STRH;
    }
    CError_Internal("AddressModePropagation.c", 278);
    return 0;
}

// 0x512370: the Thumb load or store with an immediate offset
static SInt16 thumb_imm_op(SInt16 op) {
    switch (op) {
        case PC_T_LDR_4:
        case PC_T_LDR_5:
            return PC_T_LDR_4;
        case PC_T_STR:
        case PC_T_STR_2:
            return PC_T_STR;
        case PC_T_LDRB:
        case PC_T_LDRB_2:
            return PC_T_LDRB;
        case PC_T_LDRH:
        case PC_T_LDRH_2:
            return PC_T_LDRH;
        case PC_T_STRB:
        case PC_T_STRB_2:
            return PC_T_STRB;
        case PC_T_STRH:
        case PC_T_STRH_2:
            return PC_T_STRH;
    }
    CError_Internal("AddressModePropagation.c", 311);
    return 0;
}

// 0x5123D0: the Thumb load or store with a register offset
static SInt16 thumb_reg_op(SInt16 op) {
    switch (op) {
        case PC_T_LDR_4:
        case PC_T_LDR_5:
            return PC_T_LDR_6;
        case PC_T_STR:
        case PC_T_STR_2:
            return PC_T_STR_3;
        case PC_T_LDRB:
        case PC_T_LDRB_2:
            return PC_T_LDRB_3;
        case PC_T_LDRH:
        case PC_T_LDRH_2:
            return PC_T_LDRH_3;
        case PC_T_STRB:
        case PC_T_STRB_2:
            return PC_T_STRB_3;
        case PC_T_STRH:
        case PC_T_STRH_2:
            return PC_T_STRH_3;
    }
    CError_Internal("AddressModePropagation.c", 337);
    return 0;
}

// 0x512430: a load or store whose address can take the candidate: an immediate offset (zero
// when shifted), or a register offset when shifted
static Boolean is_address_use(PCode* pcode, Boolean shifted) {
    UInt8 shape;

    switch (pcode->op) {
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_STRH:
        case PC_LDRD:
        case PC_STRD:
            if (shifted) {
                return 0;
            }
        case PC_LDR:
        case PC_LDRB:
        case PC_STR:
        case PC_STRB:
            shape = pcode->unk2B;
            if (shape == 0xC && pcode->args[2].kind == 2) {
                if (shifted && pcode->args[2].data.imm.value != 0) {
                    return 0;
                }
                return 1;
            }
            if (shifted && shape == 0xD) {
                return 1;
            }
            return 0;
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_STR:
        case PC_T_STR_2:
        case PC_T_STRB:
        case PC_T_STRB_2:
        case PC_T_STRH:
        case PC_T_STRH_2:
            return 1;
    }
    return 0;
}

// 0x5124F0: a data-processing instruction with a register second operand
static Boolean is_alu_register(PCode* pcode) {
    switch (pcode->op) {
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
            if (pcode->args[2].kind == 0) {
                return 1;
            }
            return 0;
    }
    return 0;
}

// 0x512540: a comparison or move with a register operand
static Boolean is_unary_register(PCode* pcode) {
    switch (pcode->op) {
        case PC_CMN:
        case PC_CMP:
        case PC_MOV:
        case PC_MOVS:
        case PC_MVN:
        case PC_MVNS:
        case PC_TEQ:
        case PC_TST:
            if (pcode->args[1].kind == 0) {
                return 1;
            }
            return 0;
    }
    return 0;
}

// 0x512580: a load's or store's immediate offset
static SInt32 memoffset(PCode* pcode) {
    switch (pcode->op) {
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_STR:
        case PC_STRB:
        case PC_STRH:
        case PC_LDRD:
        case PC_STRD:
            if (pcode->unk2B == 0xC && pcode->args[2].kind == 2) {
                return pcode->args[2].data.imm.value;
            }
            break;
        case PC_T_LDR_4:
        case PC_T_LDRB:
        case PC_T_LDRH:
        case PC_T_STR:
        case PC_T_STRB:
        case PC_T_STRH:
            return pcode->args[2].data.imm.value;
        case PC_T_LDR_5:
        case PC_T_LDRB_2:
        case PC_T_LDRH_2:
        case PC_T_STR_2:
        case PC_T_STRB_2:
        case PC_T_STRH_2:
            return 0;
    }
    CError_Internal("AddressModePropagation.c", 467);
    return 0;
}

// 0x512630: an add can take the immediate
static Boolean add_imm_in_range(SInt16 op, SInt32 value) {
    switch (op) {
        case PC_ADD:
            if (is_rotated_imm8(value)) {
                return 1;
            }
            break;
        case PC_T_ADD:
            if (value >= 0 && value <= 7) {
                return 1;
            }
            break;
        case PC_T_ADD_2:
            if (value >= 0 && value <= 0xFF) {
                return 1;
            }
            break;
    }
    return 0;
}

static inline Boolean is_addr_move(PCode* pcode) {
    switch (pcode->op) {
        case PC__MOV:
        case PC_T_MOV:
        case PC_T_COPYQ_L:
        case PC_T_COPYQ_B:
            return 1;
        case PC_MOV:
            return pcode->unk2B == 2;
    }
    return 0;
}

// an instruction from `from` up to `to` writes reg1 or reg2
static int writesaddressregisters(PCode* from, PCode* to, int reg1, int reg2) {
    PCode* pcode;
    PCodeArg* op;
    int i;

    for (pcode = from; pcode && pcode != to; pcode = pcode->nextPCode) {
        for (i = pcode->argCount, op = pcode->args; i--; op++) {
            if (op->kind == 0 &&
                op->arg == 0 &&
                (op->data.reg.effect & 2) &&
                (op->data.reg.reg == reg1 || op->data.reg.reg == reg2)) {
                return 1;
            }
        }
    }
    return 0;
}

// 0x512690
static int addrpropagatestouse(int candidateID, int useID) {
    PCode* candidate;
    PCode* use;
    PCode* pcode;
    Alias* alias;
    Object* obj;
    SInt32 offset;
    int candreg;
    int opidx;
    int basereg;
    int indexreg;

    candidate = Candidates[candidateID].pcode;
    use = Uses[useID].pcode;
    candreg = candidate->args[0].data.reg.reg;
    opidx = 1;
    indexreg = basereg = candidate->args[1].data.reg.reg;
    if (!use->block) {
        recursive_propagation = 1;
        return 0;
    }
    if (!candidate->block) {
        recursive_propagation = 1;
        return 0;
    }
    if (use->flags & (fIsRead | fIsWrite)) {
        if (writesbackbase(use)) {
            return 0;
        }
    } else if (!(use->op == PC_ADD && use->unk2B == 1) &&
               use->op != PC_T_ADD &&
               !is_addr_move(use)) {
        return 0;
    }

    if ((candidate->op == PC_ADD && candidate->unk2B == 2) || candidate->op == PC_T_ADD_3) {
        indexreg = candidate->args[2].data.reg.reg;
        if ((use->op == PC_ADD && use->unk2B == 1) || use->op == PC_T_ADD) {
            if (addimmediate(use)) {
                return 0;
            }
        } else if (is_address_use(use, 0)) {
            if (memoffset(use)) {
                return 0;
            }
        } else if (!is_addr_move(use)) {
            return 0;
        }
    } else if ((candidate->op == PC_ADD && candidate->unk2B == 1) || candidate->op == PC_T_ADD) {
        if ((use->op == PC_ADD && use->unk2B == 1) || use->op == PC_T_ADD) {
            if (!add_imm_in_range(
                    use->op, candidate->args[2].data.imm.value + use->args[2].data.imm.value
                )) {
                return 0;
            }
        } else if (is_address_use(use, 0)) {
            if (!offset_in_range(
                    use->op, candidate->args[2].data.imm.value + use->args[2].data.imm.value
                )) {
                return 0;
            }
        } else if (!is_addr_move(use)) {
            return 0;
        }
    } else if ((candidate->op == PC_LDA || candidate->op == PC_T_LDA) &&
               candidate->args[1].kind == 4 &&
               candidate->args[1].data.mem.obj->datatype == DLOCAL) {
        alias = candidate->alias;
        if (!alias || alias->type != 0) {
            return 0;
        }
        obj = alias->object;
        offset = alias->offset;
        if (!is_address_use(use, 0)) {
            return 0;
        }
        offset += use->args[2].data.imm.value;
        if (obj->datatype != DLOCAL) {
            return 0;
        }
        if (b137_data_0063D594) {
            if (uses_frame_pointer || nbytes_loaded_or_stored_by(use) != 4) {
                return 0;
            }
        }
        if (!offset_in_range(use->op, offset + local_offset(obj))) {
            return 0;
        }
    } else if (is_add_shifted(candidate)) {
        indexreg = candidate->args[2].data.reg.reg;
        if (!is_address_use(use, 1)) {
            return 0;
        }
        if (use->unk2B != 0xC) {
            return 0;
        }
    } else if (is_mov_shifted(candidate)) {
        if (is_address_use(use, 1)) {
            if (use->unk2B != 0xD) {
                return 0;
            }
            opidx = 2;
        } else if (is_alu_register(use)) {
            opidx = 2;
        } else if (!is_unary_register(use)) {
            return 0;
        }
    } else {
        CError_Internal("AddressModePropagation.c", 602);
        return 0;
    }

    if ((use->flags & fIsWrite) &&
        use->args[0].kind == 0 &&
        use->args[0].arg == 0 &&
        use->args[0].data.reg.reg == candreg) {
        return 0;
    }
    if (candreg != use->args[opidx].data.reg.reg) {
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

    if (candidate->block == use->block && precedes(candidate, use)) {
        if (writesaddressregisters(candidate->nextPCode, use, basereg, indexreg)) {
            return 0;
        }
        return 1;
    }
    if (!((propinfo[use->block->blockIndex].in[candidateID >> 5] >> (candidateID & 31)) & 1)) {
        return 0;
    }
    if (writesaddressregisters(use->block->firstPCode, use, basereg, indexreg)) {
        return 0;
    }
    return 1;
}

// the instruction new replaces use: it takes use's flags, alias and condition
static void replaceuse(PCode* use, PCode* newpc) {
    newpc->flags = use->flags;
    newpc->alias = use->alias;
    newpc->cond = use->cond;
    deletepcode(use);
}

// 0x512D50
static void addrpropagated(int candidateID) {
    Candidate* cand;
    PCode* candidate;
    RegUseOrDef* list;
    PCode* use;
    PCode* newpc;
    int i;
    SInt16 op;
    SInt32 offset;
    Boolean immonly;
    PCodeBlock* block;

    candidate = Candidates[candidateID].pcode;
    cand = &Candidates[candidateID];
    if (!candidate->block) {
        return;
    }
    if ((candidate->op == PC_LDA || candidate->op == PC_T_LDA) &&
        candidate->args[1].kind == 4 &&
        candidate->args[1].data.mem.obj->datatype == DLOCAL) {
        candidate->alias =
            make_alias(candidate->args[1].data.mem.obj, candidate->args[1].data.mem.offset, 1);
    }

    for (list = cand->list; list; list = list->next) {
        use = Uses[list->id].pcode;
        if (is_addr_candidate(use) &&
            use->args[0].data.reg.reg != candidate->args[1].data.reg.reg) {
            for (i = 0; i < number_of_candidates; i++) {
                if (Candidates[i].pcode == use) {
                    for (block = pcbasicblocks; block; block = block->nextBlock) {
                        propinfo[block->blockIndex].in[i >> 5] &= ~(1 << (i & 31));
                    }
                    break;
                }
            }
        }

        if ((candidate->op == PC_ADD && candidate->unk2B == 2) || candidate->op == PC_T_ADD_3) {
            if (is_address_use(use, 0)) {
                if (b137_data_0063D594) {
                    newpc = emitpcodebefore(
                        use,
                        thumb_reg_op(use->op),
                        use->args[0].data.reg.reg,
                        candidate->args[1].data.reg.reg,
                        candidate->args[2].data.reg.reg
                    );
                } else {
                    newpc = emitpcodebefore(
                        use,
                        use->op,
                        use->args[0].data.reg.reg,
                        0xD,
                        candidate->args[1].data.reg.reg,
                        candidate->args[2].data.reg.reg
                    );
                }
                ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                ARGTAG(newpc, 2) = ARGTAG(candidate, 2);
                replaceuse(use, newpc);
            } else if ((use->op == PC_ADD && use->unk2B == 1) ||
                       use->op == PC_T_ADD ||
                       is_addr_move(use)) {
                if (b137_data_0063D594) {
                    newpc = emitpcodebefore(
                        use,
                        PC_T_ADD_3,
                        use->args[0].data.reg.reg,
                        candidate->args[1].data.reg.reg,
                        candidate->args[2].data.reg.reg
                    );
                } else {
                    newpc = emitpcodebefore(
                        use,
                        PC_ADD,
                        use->args[0].data.reg.reg,
                        candidate->args[1].data.reg.reg,
                        2,
                        candidate->args[2].data.reg.reg
                    );
                }
                ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                ARGTAG(newpc, 2) = ARGTAG(candidate, 2);
                newpc->alias = candidate->alias;
                newpc->cond = use->cond;
                deletepcode(use);
            } else {
                CError_Internal("AddressModePropagation.c", 765);
            }
        } else if ((candidate->op == PC_ADD && candidate->unk2B == 1) ||
                   candidate->op == PC_T_ADD) {
            if (is_addr_move(use)) {
                if (b137_data_0063D594) {
                    newpc = emitpcodebefore(
                        use,
                        PC_T_ADD,
                        use->args[0].data.reg.reg,
                        candidate->args[1].data.reg.reg,
                        candidate->args[2].data.imm.value
                    );
                } else {
                    newpc = emitpcodebefore(
                        use,
                        PC_ADD,
                        use->args[0].data.reg.reg,
                        candidate->args[1].data.reg.reg,
                        1,
                        candidate->args[2].data.imm.value
                    );
                }
                ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                newpc->flags = candidate->flags;
                newpc->alias = candidate->alias;
                newpc->cond = use->cond;
                deletepcode(use);
            } else if ((use->op == PC_ADD && use->unk2B == 1) || use->op == PC_T_ADD) {
                offset = use->args[2].data.imm.value + candidate->args[2].data.imm.value;
                if (b137_data_0063D594) {
                    newpc = emitpcodebefore(
                        use,
                        PC_T_ADD,
                        use->args[0].data.reg.reg,
                        candidate->args[1].data.reg.reg,
                        offset
                    );
                } else {
                    newpc = emitpcodebefore(
                        use,
                        PC_ADD,
                        use->args[0].data.reg.reg,
                        candidate->args[1].data.reg.reg,
                        1,
                        offset
                    );
                }
                ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                newpc->alias = candidate->alias;
                newpc->cond = use->cond;
                deletepcode(use);
            } else if (is_address_use(use, 0)) {
                use->args[1] = candidate->args[1];
                if (candidate->args[2].kind != 2) {
                    CError_Internal("AddressModePropagation.c", 831);
                } else {
                    if (b137_data_0063D594) {
                        op = thumb_imm_op(use->op);
                        switch (use->op) {
                            case PC_T_LDR_5:
                            case PC_T_LDRB_2:
                            case PC_T_LDRH_2:
                            case PC_T_STR_2:
                            case PC_T_STRB_2:
                            case PC_T_STRH_2:
                                offset = candidate->args[2].data.imm.value;
                                break;
                            default:
                                offset =
                                    use->args[2].data.imm.value + candidate->args[2].data.imm.value;
                                break;
                        }
                        if (op == PC_T_LDR_4 || op == PC_T_STR) {
                            newpc = emitpcodebefore(
                                use,
                                op,
                                use->args[0].data.reg.reg,
                                use->args[1].data.reg.reg,
                                0,
                                offset
                            );
                        } else {
                            newpc = emitpcodebefore(
                                use,
                                op,
                                use->args[0].data.reg.reg,
                                use->args[1].data.reg.reg,
                                offset
                            );
                        }
                    } else {
                        newpc = emitpcodebefore(
                            use,
                            use->op,
                            use->args[0].data.reg.reg,
                            0xC,
                            use->args[1].data.reg.reg,
                            0,
                            use->args[2].data.imm.value + candidate->args[2].data.imm.value
                        );
                    }
                    ARGTAG(newpc, 1) = ARGTAG(use, 1);
                    newpc->flags = use->flags;
                    newpc->flags |= 0x20;
                    newpc->alias = use->alias;
                    newpc->cond = use->cond;
                    deletepcode(use);
                }
            } else {
                CError_Internal("AddressModePropagation.c", 835);
            }
        } else if ((candidate->op == PC_LDA || candidate->op == PC_T_LDA) &&
                   candidate->args[1].kind == 4 &&
                   candidate->args[1].data.mem.obj->datatype == DLOCAL) {
            if (b137_data_0063D594) {
                op = thumb_local_op(use->op, &immonly);
                switch (use->op) {
                    case PC_T_LDR_5:
                    case PC_T_LDRB_2:
                    case PC_T_LDRH_2:
                    case PC_T_STR_2:
                    case PC_T_STRB_2:
                    case PC_T_STRH_2:
                        offset = candidate->args[2].data.imm.value;
                        break;
                    default:
                        offset = use->args[2].data.imm.value + candidate->args[2].data.imm.value;
                        break;
                }
                if (immonly) {
                    newpc = emitpcodebefore(
                        use, op, use->args[0].data.reg.reg, candidate->args[1].data.mem.obj, offset
                    );
                    newpc->alias = make_alias(
                        newpc->args[1].data.mem.obj,
                        newpc->args[1].data.mem.offset,
                        nbytes_loaded_or_stored_by(newpc)
                    );
                } else {
                    newpc = emitpcodebefore(
                        use,
                        op,
                        use->args[0].data.reg.reg,
                        use->args[1].data.reg.reg,
                        candidate->args[1].data.mem.obj,
                        offset
                    );
                    newpc->alias = make_alias(
                        newpc->args[2].data.mem.obj,
                        newpc->args[2].data.mem.offset,
                        nbytes_loaded_or_stored_by(newpc)
                    );
                }
            } else {
                newpc = emitpcodebefore(
                    use,
                    use->op,
                    use->args[0].data.reg.reg,
                    0xC,
                    frame_pointer,
                    candidate->args[1].data.mem.obj,
                    use->args[2].data.imm.value + candidate->args[1].data.mem.offset
                );
                newpc->alias = make_alias(
                    newpc->args[2].data.mem.obj,
                    newpc->args[2].data.mem.offset,
                    nbytes_loaded_or_stored_by(newpc)
                );
            }
            newpc->flags = use->flags;
            newpc->flags &= ~(UInt64)0x20;
            newpc->cond = use->cond;
            deletepcode(use);
        } else if (is_add_shifted(candidate)) {
            newpc = emitpcodebefore(
                use,
                use->op,
                use->args[0].data.reg.reg,
                shiftmode(candidate->unk2B),
                candidate->args[1].data.reg.reg,
                candidate->args[2].data.reg.reg,
                candidate->args[3].data.imm.value
            );
            ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
            ARGTAG(newpc, 2) = ARGTAG(candidate, 2);
            replaceuse(use, newpc);
        } else if (is_mov_shifted(candidate)) {
            if (is_address_use(use, 1)) {
                newpc = emitpcodebefore(
                    use,
                    use->op,
                    use->args[0].data.reg.reg,
                    shiftmode(candidate->unk2B),
                    use->args[1].data.reg.reg,
                    candidate->args[1].data.reg.reg,
                    candidate->args[2].data.imm.value
                );
                ARGTAG(newpc, 1) = ARGTAG(use, 1);
                ARGTAG(newpc, 2) = ARGTAG(candidate, 1);
                replaceuse(use, newpc);
            } else if (is_alu_register(use)) {
                newpc = emitpcodebefore(
                    use,
                    use->op,
                    use->args[0].data.reg.reg,
                    use->args[1].data.reg.reg,
                    candidate->unk2B,
                    candidate->args[1].data.reg.reg,
                    candidate->args[2].data.imm.value
                );
                ARGTAG(newpc, 1) = ARGTAG(use, 1);
                ARGTAG(newpc, 2) = ARGTAG(candidate, 1);
                replaceuse(use, newpc);
            } else if (is_unary_register(use)) {
                newpc = emitpcodebefore(
                    use,
                    use->op,
                    use->args[0].data.reg.reg,
                    candidate->unk2B,
                    candidate->args[1].data.reg.reg,
                    candidate->args[2].data.imm.value
                );
                ARGTAG(newpc, 0) = ARGTAG(use, 0);
                ARGTAG(newpc, 1) = ARGTAG(candidate, 1);
                replaceuse(use, newpc);
            } else {
                CError_Internal("AddressModePropagation.c", 924);
            }
        } else {
            CError_Internal("AddressModePropagation.c", 927);
        }
    }

    deletepcode(candidate);
    propagated_instructions = 1;
}

static Propagation addr_prop = {
    is_addr_candidate,
    addrpropagatestouse,
    addrpropagated,
    "arm_ADD/LDA/MOV",
    "arm_ADDRS",
    "add/lda/mov%s",
    0x100,
    {0},
    0
};

// 0x513610
void propagateaddressmodes(Object* proc) {
    propagateinstructions(proc, &addr_prop, b137_data_0063D775 >= 4 ? 4 : 1, 1);
    address_propagations = propagated_instructions;
}
