// mwccarm b137 AliasPropagation.c (0x598900..0x5992C0): the alias of each memory access and call,
// 3.0.1's (src/psp/backend/AliasPropagation.c) over b137's PCode, reworked:
//   - the propagation runs only when optimizing (coloring and an optimization level above 0); the
//     memory member vectors are gathered by the caller (Alias.c, 0x559C30);
//   - a call to an arithmetic runtime routine reaches only b137_data_0063A7A8, not worst_case_func;
//   - an access that already has an alias puts the locals it may reach in the worst case, once
//     (b137_data_0064642C is set after the propagation).
// Not written yet: the propagation's own steps (0x598900..0x598F00, 0x591E80).
#include "arm/CopyPropagation.h"
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "arm/Runtime.h"
#include "arm/UseDefChains.h"
#include "compiler/Alias.h"
#include "compiler/BitVectors.h"
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CompilerTools.h"

extern int coloring;
extern UInt8 b137_data_0063D775; // the optimization level
extern Object* b137_data_0063A8A0; // the function being compiled
extern Alias* b137_data_0063A7A8; // what an arithmetic runtime call may reach
extern Boolean b137_data_0064642C; // the locals reached through pointers are in the worst case
extern void add_aliased_locals_to_worst_case(Alias* alias); // Alias.c
extern Alias* b137_func_00559820(Alias* a, Alias* b); // Alias.c: an alias for both
extern void add_alias_member(Alias* parent, Alias* child); // Alias.c
extern Alias* Alias_MakeDisplAlias301(Alias* alias, SInt32 offset, SInt32 size); // Alias.c
extern SInt32 n_real_registers[RegClassMax];
extern int nbytes_loaded_or_stored_by(PCode* pcode); // PCodeInfo.c
extern int writesbackbase(PCode* pcode); // CopyPropagation.c

// an address computation: the alias propagation's candidates (0x592070's opcodes)
static Boolean isaddressop(int op) {
    switch (op) {
        case 0x8:
        case 0x9:
        case 0xE:
        case 0x17:
        case 0x31:
        case 0x6D:
        case 0x6E:
        case 0x7B:
        case 0x80:
        case 0xB0:
        case 0xB2:
        case 0xBB:
        case 0x10E:
        case 0x1CA:
        case 0x1CB:
        case 0x1CC:
        case 0x1CE:
        case 0x1CF:
        case 0x1DF:
        case 0x1E0:
        case 0x1E1:
        case 0x1E6:
        case 0x1FC:
        case 0x201:
        case 0x202:
        case 0x222:
            return 1;
    }
    return 0;
}

// 0x592070: an address computation, or a load or store writing its base back
static int is_address_candidate(PCode* pcode) {
    if (isaddressop(pcode->op)) {
        return 1;
    }
    return writesbackbase(pcode) ? 1 : 0;
}

// 0x592110: the alias an address computation makes (an object's address: made when first asked)
static Alias* candidatealias(PCode* pcode) {
    if (isaddressop(pcode->op)) {
        if ((pcode->op == 0x17 || pcode->op == 0x80 || pcode->op == 0x1E6) && !pcode->alias) {
            pcode->alias =
                make_alias(pcode->args[1].data.mem.obj, pcode->args[1].data.mem.offset, 1);
        }
        return pcode->alias;
    }
    if (writesbackbase(pcode)) {
        return pcode->alias;
    }
    return NULL;
}

// 0x5921D0: the register a candidate defines (a writeback's base, unless it loads several)
static int candidatereg(PCode* pcode) {
    if (writesbackbase(pcode) && pcode->args[1].kind != 2) {
        return pcode->args[1].data.reg.reg;
    }
    return pcode->args[0].data.reg.reg;
}

// 0x5926B0
static int candidateisexcluded(PCode* pcode) {
    return 0;
}

// 0x592200: an address's alias reaches a use of its register reg: a memory access through it
// (displaced by its offset), or an address computed from it (propagated again)
static void propagate_alias_to_use(PCode* use, int reg, Alias* alias) {
    SInt32 size;
    SInt32 offset;
    Alias* a;
    int op;
    int i;

    size = 1;
    offset = 0;
    if (use->flags & 6) {
        size = nbytes_loaded_or_stored_by(use);
    }
    op = use->op;
    switch (op) {
        case 0x17:
        case 0x80:
        case 0x1E6:
            if (use->args[1].data.mem.obj == alias->object) {
                return;
            }
            goto combine;
        case 0xE:
        case 0x7B:
        case 0x7C:
        case 0x10E:
        case 0x1DF:
        case 0x1E0:
        case 0x1E1:
        case 0x201:
        case 0x222:
            goto combine;
    }
    if (use->flags & 6) {
        if (use->flags & 0x200000) {
            if (reg != use->args[0].data.reg.reg) {
                return;
            }
        } else if (reg != use->args[1].data.reg.reg &&
                   (use->args[2].kind != 0 || use->args[2].data.reg.reg != reg)) {
            return;
        }
        switch (use->unk2B) {
            case 0x0C:
            case 0x19:
            case 0x26:
            case 0x33:
                if (use->args[2].kind == 4 || use->args[2].kind == 2) {
                    offset = use->args[2].data.imm.value;
                } else {
                    CError_Internal("AliasPropagationARM.c", 0x13D);
                }
                break;
            default:
                if (op == 0x22 ||
                    op == 0x3F ||
                    op == 0x19 ||
                    op == 0x37 ||
                    op == 0x3A ||
                    op == 0x1D) {
                    add_alias_member(worst_case_ptr, alias);
                    use->alias = worst_case_ptr;
                } else {
                    offset = 0;
                    size = 0;
                }
                break;
        }
        goto combine;
    }
    if (use->argCount >= 3 && use->args[2].kind == 2) {
        if (use->args[1].kind != 0 || use->args[1].arg != 0 || use->args[1].data.reg.reg != reg) {
            return;
        }
        if (op == 0x9 || op == 0x6D || op == 0x1CA) {
            offset = use->args[2].data.imm.value;
            recursive_propagation = 1;
            goto combine;
        }
        add_alias_member(worst_case_ptr, alias);
        return;
    }
    if (use->argCount >= 5 && use->args[4].kind == 3) {
        if (use->args[1].kind != 0 || use->args[1].arg != 0 || use->args[1].data.reg.reg != reg) {
            return;
        }
        if (op == 0x47) {
            offset = CInt64_GetULong((CInt64*)&use->args[4].data);
            recursive_propagation = 1;
            goto combine;
        }
        add_alias_member(worst_case_ptr, alias);
        return;
    }
    if (op == 0x1CB && use->args[0].data.reg.reg == reg) {
        offset = use->args[1].data.imm.value;
        recursive_propagation = 1;
        goto combine;
    }
    for (i = 0; i < use->argCount; i++) {
        if (use->args[i].kind == 0 && use->args[i].arg == 0 && use->args[i].data.reg.reg == reg) {
            if (use->args[i].data.reg.effect & 0xA) {
                add_alias_member(worst_case_ptr, alias);
                use->alias = worst_case_ptr;
                return;
            }
            offset = 0;
            size = 0;
            recursive_propagation = 1;
            break;
        }
    }
    if (i == use->argCount) {
        return;
    }

combine:
    if (alias->type <= 1) {
        alias = Alias_MakeDisplAlias301(alias, offset, size);
    }
    a = use->alias;
    if (!a) {
        switch (use->op) {
            case 0xE:
            case 0x7B:
            case 0x7C:
            case 0x10E:
            case 0x1DF:
            case 0x1E0:
            case 0x1E1:
            case 0x201:
            case 0x222:
                recursive_propagation = 1;
                break;
        }
        use->alias = alias;
    } else if (a == worst_case_ptr) {
        add_alias_member(worst_case_ptr, alias);
    } else if (a == alias) {
        return;
    } else if (a->type > 1 || alias->type > 1) {
        use->alias = b137_func_00559820(alias, a);
    } else if (alias->object == a->object) {
        if (alias->offset != a->offset || alias->size != a->size) {
            use->alias = make_alias(alias->object, 0, 0);
        }
    } else {
        use->alias = b137_func_00559820(alias, a);
    }
    propagated_instructions = 1;
}

// 0x598C00: an alias used where it escapes (stored, or into a real register) reaches the locals
static void checkaliasescape(PCode* use, int reg, Alias* alias) {
    if (alias == worst_case_ptr) {
        return;
    }
    if ((use->flags & 4) &&
        use->args[0].kind == 0 &&
        use->args[0].arg == 0 &&
        use->args[0].data.reg.reg == reg) {
        add_aliased_locals_to_worst_case(alias);
    } else if (!(use->flags & 6) && use->args[0].data.reg.reg < n_real_registers[0]) {
        add_aliased_locals_to_worst_case(alias);
    }
}

// 0x598C70: addresspropagatestouse
static int addresspropagatestouse(int candidateID, int useID) {
    PCode* cand = Candidates[candidateID].pcode;
    PCode* use = Uses[useID].pcode;
    Alias* alias;
    int reg;
    int defID;
    UInt32 mask;
    int r;

    if (candidateisexcluded(cand)) {
        return 0;
    }
    reg = candidatereg(cand);
    defID = cand->defID;
    if (cand->flags & 2) {
        if (writesbackbase(cand)) {
            defID++;
        }
        if (cand->args[1].kind == 2) {
            mask = cand->args[1].data.imm.value;
            for (r = 0; r < 16; r++) {
                if (mask & (1 << r)) {
                    defID++;
                }
            }
        }
    }
    if (!canidate_reaches_use(cand, defID, reg, use, usedefinfo[use->block->blockIndex].defin, 0)) {
        return 1;
    }
    if ((alias = candidatealias(cand))) {
        checkaliasescape(use, reg, alias);
        propagate_alias_to_use(use, reg, alias);
    }
    return 1;
}

// 0x598D50
static void addresspropagated(int candidateID) {
    propagated_instructions = 1;
}

// 0x5F2B50: the alias propagation
static Propagation alias_prop = {
    is_address_candidate,
    addresspropagatestouse,
    addresspropagated,
    "ALIAS",
    "ALIASES",
    "A%ld",
    0,
    {0},
    1
};

// 0x598D60: the alias of operand index's register where pcode reads it (its reaching definitions')
static Alias* operandalias(PCode* pcode, int index, UInt32* myvec) {
    PCodeArg* op = &pcode->args[index];
    RegUseOrDef* list;
    PCode* def;
    Alias* result;
    Alias* a;
    int n;

    n = 0;
    result = NULL;
    for (list = reg_Defs[op->arg][op->data.reg.reg]; list; list = list->next) {
        def = Defs[list->id].pcode;
        if (!canidate_reaches_use(def, list->id, op->data.reg.reg, pcode, myvec, op->arg)) {
            continue;
        }
        a = candidatealias(def);
        n++;
        if (a) {
            if (n == 1) {
                result = a;
            } else if (result) {
                result = b137_func_00559820(result, a);
            } else {
                result = b137_func_00559820(worst_case_ptr, a);
            }
        } else if (result && result != worst_case_ptr) {
            result = b137_func_00559820(worst_case_ptr, result);
        }
    }
    return result;
}

// the union of the aliases of pcode's register operands read (but the first)
static Alias* readoperandsalias(PCode* pcode, UInt32* myvec) {
    Alias* merged = NULL;
    Alias* a;
    int i;

    for (i = 0; i < pcode->argCount; i++) {
        if (i == 0 ||
            pcode->args[i].kind != 0 ||
            pcode->args[i].arg != 0 ||
            !(pcode->args[i].data.reg.effect & 1)) {
            continue;
        }
        if ((a = operandalias(pcode, i, myvec))) {
            merged = merged ? b137_func_00559820(merged, a) : a;
        }
    }
    return merged;
}

// 0x598E50: an instruction other than a memory access that has an alias
static void gather_operation_alias(PCode* pcode, UInt32* myvec) {
    if (!pcode->alias) {
        return;
    }
    if (readoperandsalias(pcode, myvec) == worst_case_ptr) {
        pcode->alias = worst_case_ptr;
        add_alias_member(worst_case_ptr, pcode->alias);
    }
}

// 0x598F00: gather_instruction_alias: a memory access's alias, and whether it goes through a
// pointer (flag 0x20)
static void gather_instruction_alias(PCode* pcode, UInt32* myvec) {
    Alias* a;

    if (!pcode->alias) {
        pcode->alias = worst_case_ptr;
    } else if (pcode->alias != worst_case_ptr) {
        if (pcode->argCount < 3 || pcode->args[2].kind != 4) {
            if (readoperandsalias(pcode, myvec) == worst_case_ptr) {
                pcode->flags |= 0x20;
                pcode->alias = worst_case_ptr;
                add_alias_member(worst_case_ptr, pcode->alias);
            }
        }
        if (writesbackbase(pcode) && (a = pcode->alias) && a->type == 1) {
            pcode->alias = make_alias(a->object, 0, 0);
        }
    }
    a = pcode->alias;
    if (a->type <= 1) {
        if (a->size != nbytes_loaded_or_stored_by(pcode)) {
            pcode->flags |= 0x20;
        } else {
            pcode->flags &= ~0x20;
        }
    } else {
        pcode->flags |= 0x20;
    }
}

// 0x5926C0: a call to an arithmetic runtime routine
Boolean is_arithmetic_runtime_call(PCode* pcode) {
    if ((pcode->op == PC_CALL || pcode->op == PC_CALL_2 || pcode->op == PC_T_CALL) &&
        pcode->argCount > 0 &&
        pcode->args[0].kind == 4 &&
        pcode->args[0].data.mem.obj &&
        CodeGen_IsArithmeticRuntimeObject(pcode->args[0].data.mem.obj)) {
        return 1;
    }
    return 0;
}

// 0x599050
void gather_alias_info(void) {
    PCodeBlock* block;
    PCode* pcode;
    UseOrDef* def;
    RegUseOrDef* list;
    UInt32* myvec;
    int defID;

    if (coloring && b137_data_0063D775 > 0) {
        propagateinstructions(b137_data_0063A8A0, &alias_prop, 4, 1);
        myvec = oalloc(4 * ((number_of_Defs + 31) >> 5));
        for (block = pcbasicblocks; block; block = block->nextBlock) {
            bitvectorcopy(myvec, usedefinfo[block->blockIndex].defin, number_of_Defs);
            for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
                if (pcode->flags & 6) {
                    gather_instruction_alias(pcode, myvec);
                } else if (pcode->flags & 8) {
                    if (!pcode->alias) {
                        if (is_arithmetic_runtime_call(pcode)) {
                            pcode->alias = b137_data_0063A7A8;
                        } else {
                            pcode->alias = worst_case_func;
                        }
                    }
                }
#if ARM_SINCE(131) // b126 (0x5986C0) gathers no operation's alias
                else if (pcode->alias) {
                    gather_operation_alias(pcode, myvec);
                }
#endif
                for (def = &Defs[defID = pcode->defID];
                     defID < number_of_Defs && def->pcode == pcode;
                     def++, defID++) {
                    if (def->kind == 0 && def->arg == 0) {
                        for (list = reg_Defs[def->arg][def->u.reg]; list; list = list->next) {
                            myvec[list->id >> 5] &= ~(1 << (list->id & 31));
                        }
                    }
                    myvec[defID >> 5] |= 1 << (defID & 31);
                }
            }
        }
        freeoheap();
        b137_data_0064642C = 1;
    } else {
        for (block = pcbasicblocks; block; block = block->nextBlock) {
            for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
                if (pcode->alias) {
                    if (!b137_data_0064642C) {
                        add_aliased_locals_to_worst_case(pcode->alias);
                    }
                } else if (pcode->flags & 0x60006) {
                    pcode->alias = worst_case_ptr;
                } else if (pcode->flags & 8) {
                    if (is_arithmetic_runtime_call(pcode)) {
                        pcode->alias = b137_data_0063A7A8;
                    } else {
                        pcode->alias = worst_case_func;
                    }
                }
            }
        }
    }
}
