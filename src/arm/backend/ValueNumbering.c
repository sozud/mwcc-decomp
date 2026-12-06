// mwccarm b137 ValueNumbering.c (0x503EC0..0x505340): the local common subexpressions, 2.4.7's
// value numbering (src/compiler/optimizer/ValueNumbering.c) over b137's PCode, reworked:
//   - one register class; the value of an instruction is in args[0];
//   - a block marked 0x180, or one without instructions, only numbers values: it neither propagates
//     copies nor removes anything (each step takes that as `propagate`);
//   - a load may reuse what a store left in its register (can_reuse_stored_value) with a zero or
//     sign extension (makecopyforload) when the store was narrower;
//   - a constant that is not cheap may be made from an available one (derive_constant);
//   - a register pair (operand flag 0x20) has its second half renamed with the first;
//   - the operate-from-memory (0x20000) and operate-to-memory (0x40000) instructions are handled.
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "compiler/Alias.h"
#include "compiler/CInt64.h"
#include "compiler/CompilerTools.h"
#include "compiler/Registers.h"

#define OPCODE_MAX_ARM 0x24A

#pragma pack(push, 2)

typedef struct ValueLabel {
    struct ValueLabel* next;
    PCodeArg op; // +4
} ValueLabel; // 0x12

typedef struct AvailableValue {
    struct AvailableValue* next;
    ValueLabel* labelled; // +4
    PCode* pcode; // +8
    int killedregister; // +0xC
    int aliasnumber; // +0x10
    int opnumbers[1]; // +0x14
} AvailableValue;

typedef struct RegValue {
    int number;
    int copyreg;
    AvailableValue* available;
} RegValue; // 0xC

typedef struct StackedValue {
    struct StackedValue* next;
    PCodeArg op; // +4
    RegValue value; // +0x12
    Alias* alias; // +0x1E
    PCode* valuepcode; // +0x22
} StackedValue; // 0x26

typedef struct State {
    StackedValue* stackedvalues;
    int valueceiling;
} State;

#pragma pack(pop)

extern SInt32 used_virtual_registers[RegClassMax];
extern PCodeBlock* pcbasicblocks;
extern void b137_func_00559C30(void); // Alias.c: the alias information of the memory accesses
extern void initialize_alias_values(void); // Alias.c
extern void update_alias_value(Alias* alias, PCode* pcode); // Alias.c
extern void update_all_alias_values(void); // Alias.c
extern PCode* makecopyinstruction(PCodeArg* src, PCodeArg* dst); // PCodeInfo.c
extern int can_reuse_stored_value(PCode* store, PCode* load); // PCodeInfo.c
extern PCode* makecopyforload(PCode* load, int kind, PCodeArg* src, PCodeArg* dst); // PCodeInfo.c
extern int is_cse_worthwhile(PCode* pcode, int moreaggressive); // PCodeInfo.c
extern Boolean is_constant_load(PCode* pcode); // PCodeInfo.c
extern PCode* derive_constant(PCode* pcode, PCode* from); // PCodeInfo.c
extern Boolean can_reuse_value(PCode* from, PCode* pcode); // PCodeInfo.c

int removedcommonsubexpressions; // 0x63A1C8
int nextvaluenumber; // 0x63A170
static int moreaggressiveoptimization; // 0x616B28
static int valueceiling; // 0x616B2C
static StackedValue* stackedvalues; // 0x616B30
static RegValue* regvalue[RegClassMax]; // 0x616B34
static AvailableValue* opvalue[OPCODE_MAX_ARM]; // 0x616B38

// 0x503EC0
static void allocatecsedatastructures(void) {
    char rclass;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        regvalue[rclass] = oalloc(sizeof(RegValue) * used_virtual_registers[rclass]);
    }
}

// 0x503F10
static void initializecsedatastructures(void) {
    RegValue* rv;
    char rclass;
    int i;

    nextvaluenumber = 0;

    for (i = 0; i < OPCODE_MAX_ARM; i++) {
        opvalue[i] = NULL;
    }

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        rv = regvalue[rclass];
        for (i = 0; i < used_virtual_registers[rclass]; i++, rv++) {
            rv->number = nextvaluenumber++;
            rv->copyreg = 0;
            rv->available = NULL;
        }
    }

    initialize_alias_values();
    stackedvalues = NULL;
    valueceiling = 0x7FFFFFFF;
}

// 0x504010
static void labelvalue(AvailableValue* av, PCodeArg* op) {
    ValueLabel* label = oalloc(sizeof(ValueLabel));
    label->op = *op;
    label->next = av->labelled;
    av->labelled = label;
}

// 0x504050
static void unlabelvalue(AvailableValue* av, PCodeArg* op) {
    ValueLabel* labelled;
    ValueLabel** ptr;

    ptr = &av->labelled;
    while ((labelled = *ptr)) {
        if (labelled->op.data.reg.reg == op->data.reg.reg) {
            *ptr = labelled->next;
        } else {
            ptr = &labelled->next;
        }
    }
}

// 0x504090
static void stackregistervalue(PCodeArg* op, RegValue* value) {
    StackedValue* stacked = oalloc(sizeof(StackedValue));
    stacked->next = stackedvalues;
    stackedvalues = stacked;

    stacked->op = *op;
    stacked->value = *value;
}

// 0x5040E0
static void stackmemoryvalue(Alias* alias) {
    StackedValue* stacked = oalloc(sizeof(StackedValue));
    stacked->next = stackedvalues;
    stackedvalues = stacked;

    stacked->op.kind = 4;
    stacked->alias = alias;
    stacked->value.number = alias->valuenumber;
    stacked->valuepcode = alias->valuepcode;
}

// 0x504110
static void unstackvalue(StackedValue* stacked) {
    PCodeArg* op = &stacked->op;
    RegValue* value;

    if (op->kind == 4) {
        stacked->alias->valuenumber = stacked->value.number;
        stacked->alias->valuepcode = stacked->valuepcode;
    } else {
        value = &regvalue[op->arg][op->data.reg.reg];
        if (value->available) {
            unlabelvalue(value->available, op);
        }
        value->number = stacked->value.number;
        value->copyreg = stacked->value.copyreg;
        value->available = stacked->value.available;
        if (value->available) {
            labelvalue(value->available, op);
        }
    }
}

// 0x504190
static int samevalue(PCodeArg* op1, PCodeArg* op2) {
    return regvalue[op1->arg][op1->data.reg.reg].number ==
        regvalue[op2->arg][op2->data.reg.reg].number;
}

// 0x5041E0
static int killregister(PCodeArg* op) {
    RegValue* value;

    value = &regvalue[op->arg][op->data.reg.reg];
    if (value->number < valueceiling && nextvaluenumber >= valueceiling) {
        stackregistervalue(op, value);
    }

    if (value->available) {
        unlabelvalue(value->available, op);
    }
    value->available = NULL;
    value->copyreg = 0;
    return value->number = nextvaluenumber++;
}

// 0x504260
void killmemory(Alias* alias, PCode* newValue) {
    if (alias->valuenumber < valueceiling && nextvaluenumber >= valueceiling) {
        stackmemoryvalue(alias);
    }

    if (newValue) {
        alias->valuenumber = regvalue[newValue->args[0].arg][newValue->args[0].data.reg.reg].number;
        alias->valuepcode = newValue;
    } else {
        alias->valuenumber = nextvaluenumber++;
        alias->valuepcode = NULL;
    }
}

// 0x5042D0
static void killallCSEs(void) {
    AvailableValue* av;
    ValueLabel* labelled;
    int i;

    for (i = 0; i < OPCODE_MAX_ARM; i++) {
        for (av = opvalue[i]; av; av = av->next) {
            for (labelled = av->labelled; labelled; labelled = labelled->next) {
                killregister(&labelled->op);
            }
        }
    }
}

// 0x504310
static void killregisters(PCode* pcode) {
    PCodeArg* op;
    int i;

    for (i = 0, op = pcode->args; i < pcode->argCount; i++, op++) {
        if (op->kind == 0 && (op->data.reg.effect & 2)) {
            killregister(op);
        }
    }
}

// 0x504350
static void copyregister(PCodeArg* src, PCodeArg* dest) {
    RegValue* srcvalue;
    RegValue* destvalue;

    srcvalue = &regvalue[src->arg][src->data.reg.reg];
    destvalue = &regvalue[dest->arg][dest->data.reg.reg];

    if (destvalue->number < valueceiling && nextvaluenumber >= valueceiling) {
        stackregistervalue(dest, destvalue);
    }

    if (destvalue->available) {
        unlabelvalue(destvalue->available, dest);
    }
    destvalue->available = srcvalue->available;
    if (destvalue->available) {
        labelvalue(destvalue->available, dest);
    }

    destvalue->number = srcvalue->number;

    if (srcvalue->copyreg && srcvalue->number == regvalue[src->arg][srcvalue->copyreg].number) {
        destvalue->copyreg = srcvalue->copyreg;
    } else {
        destvalue->copyreg = src->data.reg.reg;
    }
}

// 0x504410
static int matchvalues(AvailableValue* av, PCode* match) {
    PCodeArg* avOp;
    PCodeArg* matchOp;
    int i;

    avOp = &av->pcode->args[0];
    matchOp = &match->args[0];
    if (!can_reuse_value(av->pcode, match)) {
        return 0;
    }
    for (i = 0; i < match->argCount; i++, avOp++, matchOp++) {
        if (i != 0) {
            switch (avOp->kind) {
                case 0:
                    if (av->opnumbers[i] != regvalue[matchOp->arg][matchOp->data.reg.reg].number) {
                        return 0;
                    }
                    break;
                case 4:
                    if (matchOp->kind != 4) {
                        return 0;
                    }
                    if (matchOp->data.mem.obj != avOp->data.mem.obj) {
                        return 0;
                    }
                    if (matchOp->data.mem.offset != avOp->data.mem.offset) {
                        return 0;
                    }
                    break;
                case 5:
                    if (matchOp->kind != 5) {
                        return 0;
                    }
                    if (*(SInt32*)&matchOp->data.placeholder[8] !=
                        *(SInt32*)&avOp->data.placeholder[8]) {
                        return 0;
                    }
                    if (!CInt64_Equal(*(CInt64*)&matchOp->data, *(CInt64*)&avOp->data)) {
                        return 0;
                    }
                    break;
                case 2:
                    if (matchOp->kind != 2) {
                        return 0;
                    }
                    if (matchOp->data.imm.value != avOp->data.imm.value) {
                        return 0;
                    }
                    break;
                case 3:
                    if (matchOp->kind != 3) {
                        return 0;
                    }
                    if (!CInt64_Equal(*(CInt64*)&matchOp->data, *(CInt64*)&avOp->data)) {
                        return 0;
                    }
                    break;
                case 6:
                    if (matchOp->kind != 6) {
                        return 0;
                    }
                    if (matchOp->data.label.label != avOp->data.label.label) {
                        return 0;
                    }
                    break;
                case 1:
                    if (matchOp->data.reg.reg != avOp->data.reg.reg) {
                        return 0;
                    }
                    break;
            }
        }
    }

    if ((match->flags & 0x20002) && match->alias->valuenumber != av->aliasnumber) {
        return 0;
    }

    return 1;
}

// 0x5045F0
static void chooselocation(AvailableValue* av, PCodeArg* op) {
    PCodeArg* baseop;
    ValueLabel* labelled;
    ValueLabel* first;

    first = av->labelled;
    baseop = &av->pcode->args[0];
    for (labelled = first; labelled; labelled = labelled->next) {
        if (labelled->op.data.reg.reg == baseop->data.reg.reg) {
            *op = labelled->op;
            return;
        }
    }

    *op = first->op;
}

// 0x504660
static int findavailablevalue(PCode* pcode, PCodeArg* op) {
    AvailableValue* av;
    PCode* avpc;
    PCodeArg swap;
    PCodeArg unswap;

    for (av = opvalue[pcode->op]; av; av = av->next) {
        if (av->labelled) {
            avpc = av->pcode;
            if (avpc->cond == pcode->cond &&
                avpc->unk2B == pcode->unk2B &&
                avpc->flags == pcode->flags &&
                avpc->argCount == pcode->argCount) {
                if (matchvalues(av, pcode)) {
                    chooselocation(av, op);
                    return 1;
                }
                if (pcode->flags & fCommutative) {
                    swap = pcode->args[1];
                    pcode->args[1] = pcode->args[2];
                    pcode->args[2] = swap;
                    if (matchvalues(av, pcode)) {
                        chooselocation(av, op);
                        return 1;
                    }
                    unswap = pcode->args[1];
                    pcode->args[1] = pcode->args[2];
                    pcode->args[2] = unswap;
                }
            }
        }
    }

    return 0;
}

// 0x5047E0
static void addavailablevalue(PCode* pcode) {
    AvailableValue* av;
    PCodeArg* op;
    int i;

    av = oalloc(sizeof(AvailableValue) - sizeof(int) + sizeof(int) * pcode->argCount);
    av->labelled = NULL;
    av->pcode = pcode;
    for (i = 0, op = &pcode->args[0]; i < pcode->argCount; i++, op++) {
        if (op->kind == 0) {
            av->opnumbers[i] = regvalue[op->arg][op->data.reg.reg].number;
        }
    }

    if (pcode->flags & 0x20002) {
        av->aliasnumber = pcode->alias->valuenumber;
    }

    op = &pcode->args[0];
    av->killedregister = killregister(op);
    labelvalue(av, op);
    regvalue[op->arg][op->data.reg.reg].available = av;
    av->next = opvalue[pcode->op];
    opvalue[pcode->op] = av;
}

// 0x5048A0: a constant made from an available one (derive_constant) in place of its own load
static Boolean deriveconstant(PCode* pcode) {
    AvailableValue* av;
    PCode* avpc;
    PCode* newpc;

    for (av = opvalue[pcode->op]; av; av = av->next) {
        if (av->labelled) {
            avpc = av->pcode;
            if (regvalue[avpc->args[0].arg][avpc->args[0].data.reg.reg].available == av &&
                avpc->cond == pcode->cond &&
                avpc->unk2B == pcode->unk2B &&
                avpc->flags == pcode->flags &&
                avpc->argCount == pcode->argCount) {
                newpc = derive_constant(pcode, avpc);
                if (newpc) {
                    insertpcodebefore(pcode, newpc);
                    deletepcode(pcode);
                    addavailablevalue(newpc);
                    return 1;
                }
            }
        }
    }

    return 0;
}

// 0x504960
static int isCSEop(PCode* pcode) {
    PCodeArg* baseOp;
    PCodeArg* op;
    int i;
    int count;

    baseOp = &pcode->args[0];
    if (pcode->flags & 0x180) {
        return 0;
    }
    if (!is_cse_worthwhile(pcode, moreaggressiveoptimization)) {
        return 0;
    }
    count = pcode->argCount;
    for (i = 0, op = &pcode->args[0]; i < count; i++, op++) {
        if (op != baseOp &&
            op->kind == baseOp->kind &&
            op->arg == baseOp->arg &&
            op->data.reg.reg == baseOp->data.reg.reg) {
            return 0;
        }
    }

    return 1;
}

// 0x504A00
static int isCSEload(PCode* pcode) {
    PCodeArg* op;
    int i;
    int count;

    if (pcode->flags & 0x180) {
        return 0;
    }
    count = 0;
    for (i = 0, op = &pcode->args[0]; i < pcode->argCount; i++, op++) {
        if (op->kind == 0 && (op->data.reg.effect & 2)) {
            count++;
        }
    }

    return count == 1;
}

// 0x504A60
static void registercopy(PCode* pcode, Boolean propagate) {
    PCodeArg* dest;
    PCodeArg* src;

    dest = &pcode->args[0];
    src = &pcode->args[1];
    if (propagate && samevalue(src, dest)) {
        deletepcode(pcode);
        removedcommonsubexpressions = 1;
    } else {
        copyregister(src, dest);
    }
}

// 0x504AB0
static PCode* recentlystored(Alias* alias, PCodeArg* op) {
    PCode* pc;

    if (!(pc = alias->valuepcode)) {
        return NULL;
    }
#if ARM_SINCE(126)
    if ((pc->flags & 0x200000) || !(pc->flags & 0x40004)) {
#else
    if (pc->flags & 0x200000) { // b114 (0x509190) does not ask for a store
#endif
        return NULL;
    }
    if (alias->valuenumber != regvalue[pc->args[0].arg][pc->args[0].data.reg.reg].number) {
        return NULL;
    }
    *op = pc->args[0];
    return pc;
}

// 0x504B30
static void simpleload(PCode* pcode, Boolean propagate) {
    PCodeArg* origOp;
    PCodeArg op;
    PCode* rs;
    int kind;
    PCode* copy;

    origOp = &pcode->args[0];
    if ((pcode->flags & 0x200080) || !isCSEload(pcode)) {
        killregisters(pcode);
    } else if (propagate && findavailablevalue(pcode, &op)) {
        if (!samevalue(origOp, &op)) {
            insertpcodebefore(pcode, makecopyinstruction(&op, origOp));
            copyregister(&op, origOp);
        }
        deletepcode(pcode);
        removedcommonsubexpressions = 1;
    } else {
        rs = recentlystored(pcode->alias, &op);
        if (rs) {
            kind = can_reuse_stored_value(rs, pcode);
        }
        if (propagate && rs && kind) {
            if (kind != 1 || !samevalue(origOp, &op)) {
                copy = makecopyforload(pcode, kind, &op, origOp);
                insertpcodebefore(pcode, copy);
                if (copy->flags & fIsMove) {
                    copyregister(&op, origOp);
                } else {
                    addavailablevalue(copy);
                }
            }
            deletepcode(pcode);
            removedcommonsubexpressions = 1;
        } else {
            addavailablevalue(pcode);
        }
    }
}

// 0x504C60
static void simplestore(PCode* pcode) {
    update_alias_value(pcode->alias, pcode);
    killregisters(pcode);
}

// 0x504C80
static void pointerload(PCode* pcode, Boolean propagate) {
    PCodeArg* op;
    PCodeArg buf;

    op = &pcode->args[0];
    if ((pcode->flags & 0x200080) || !isCSEload(pcode)) {
        killregisters(pcode);
    } else if (propagate && findavailablevalue(pcode, &buf)) {
        if (!samevalue(op, &buf)) {
            insertpcodebefore(pcode, makecopyinstruction(&buf, op));
            copyregister(&buf, op);
        }
        deletepcode(pcode);
        removedcommonsubexpressions = 1;
    } else {
        addavailablevalue(pcode);
    }
}

// 0x504D20
static void pointerstore(PCode* pcode) {
    update_alias_value(pcode->alias, pcode);
    killregisters(pcode);
}

// 0x504D40
static void arithmeticop(PCode* pcode, Boolean propagate) {
    PCodeArg* op;
    PCodeArg buf;

    op = &pcode->args[0];
    if (propagate && findavailablevalue(pcode, &buf)) {
        if (!samevalue(op, &buf)) {
            insertpcodebefore(pcode, makecopyinstruction(&buf, op));
            copyregister(&buf, op);
        }
        deletepcode(pcode);
        removedcommonsubexpressions = 1;
    } else if (is_constant_load(pcode) && deriveconstant(pcode)) {
        removedcommonsubexpressions = 1;
    } else {
        addavailablevalue(pcode);
    }
}

// 0x504DD0
static void functioncall(PCode* pcode) {
    killregisters(pcode);
    if (coloring) {
        update_all_alias_values();
        killallCSEs();
    } else {
        update_alias_value(pcode->alias, NULL);
    }
}

// 0x504E00
static void operatefrommemory(PCode* pcode, Boolean propagate) {
    PCodeArg* op;
    PCodeArg buf;

    op = &pcode->args[0];
    if (!(pcode->flags & 0x4000) || !isCSEop(pcode) || (pcode->flags & 0x80)) {
        killregisters(pcode);
    } else if (propagate && findavailablevalue(pcode, &buf)) {
        if (!samevalue(op, &buf)) {
            insertpcodebefore(pcode, makecopyinstruction(&buf, op));
            copyregister(&buf, op);
        }
        deletepcode(pcode);
        removedcommonsubexpressions = 1;
    } else {
        addavailablevalue(pcode);
    }
}

// 0x504EB0
static void operatetomemory(PCode* pcode) {
    update_alias_value(pcode->alias, pcode);
    killregisters(pcode);
}

// 0x504ED0
static void propagatecopiesto(PCode* pcode) {
    PCodeArg* op;
    int i;
    RegValue* value;
    SInt16 reg;
    int copyreg;

    for (i = 0, op = &pcode->args[0]; i < pcode->argCount; i++, op++) {
        if (op->kind == 0 && (op->data.reg.effect & 0xB) == 1) {
            reg = op->data.reg.reg;
            if (reg >= n_real_registers[op->arg]) {
                value = &regvalue[op->arg][reg];
                copyreg = value->copyreg;
                if (copyreg &&
                    copyreg >= n_real_registers[op->arg] &&
                    value->number == regvalue[op->arg][copyreg].number) {
                    op->data.reg.reg = copyreg;
#if ARM_SINCE(126) // b114 (0x5095A0) does not renumber a register pair's second half
                    if (op->data.reg.effect & 0x20) {
                        pcode->args[i + 1].data.reg.reg = op->data.reg.reg + 1;
                    }
#endif
                }
            }
        }
    }
}

// 0x504F80
static void removecsesfrombasicblock(PCodeBlock* block) {
    PCode* pcode;
    PCode* next;
    Boolean propagate;
    UInt32 flags;

    propagate = !(block->flags & 0x180) && block->pcodeCount != 0;
    for (pcode = block->firstPCode; pcode; pcode = next) {
        next = pcode->nextPCode;
        if (propagate) {
            propagatecopiesto(pcode);
        }
        flags = pcode->flags;
        if (flags & fIsMove) {
            registercopy(pcode, propagate);
        } else if (flags & fIsCall) {
            functioncall(pcode);
        } else if (flags & fIsRead) {
            if (flags & 0x20) {
                pointerload(pcode, propagate);
            } else {
                simpleload(pcode, propagate);
            }
        } else if (flags & fIsWrite) {
            if (flags & 0x20) {
                pointerstore(pcode);
            } else {
                simplestore(pcode);
            }
        } else if (flags & 0x20000) {
            operatefrommemory(pcode, propagate);
        } else if (flags & 0x40000) {
            operatetomemory(pcode);
        } else if ((flags & 0x4000) && isCSEop(pcode)) {
            arithmeticop(pcode, propagate);
        } else {
            killregisters(pcode);
        }
    }

    block->flags |= 4;
}

// 0x5050D0
static void getvaluestate(State* state) {
    state->stackedvalues = stackedvalues;
    state->valueceiling = valueceiling;
}

// 0x5050F0
static void setvaluestate(State* state) {
    stackedvalues = state->stackedvalues;
    valueceiling = state->valueceiling;
}

// 0x505110
static void forkvaluestate(int number) {
    stackedvalues = NULL;
    valueceiling = number;
}

// 0x505130
static void regressvaluestate(void) {
    AvailableValue* av;
    AvailableValue** ptr;
    int i;
    StackedValue* stacked;

    for (i = 0; i < OPCODE_MAX_ARM; i++) {
        ptr = &opvalue[i];
        while ((av = *ptr)) {
            if (av->killedregister >= valueceiling) {
                *ptr = av->next;
            } else {
                ptr = &av->next;
            }
        }
    }

    for (stacked = stackedvalues; stacked; stacked = stacked->next) {
        unstackvalue(stacked);
    }
}

// 0x5051A0
static void removecsesfromextendedbasicblock(PCodeBlock* block) {
    PCLink* succ;
    int counter;
    State state;

    removecsesfrombasicblock(block);
    while (block->successors &&
           !block->successors->nextLink &&
           block->successors->block->predecessors &&
           !block->successors->block->predecessors->nextPred) {
        removecsesfrombasicblock(block = block->successors->block);
    }

    counter = 0;
    for (succ = block->successors; succ; succ = succ->nextLink) {
        if (!(succ->block->flags & 4) &&
            succ->block->predecessors &&
            !succ->block->predecessors->nextPred) {
            counter++;
        }
    }

    if (!counter) {
        return;
    }

    getvaluestate(&state);
    forkvaluestate(nextvaluenumber);
    for (succ = block->successors; succ; succ = succ->nextLink) {
        if (!(succ->block->flags & 4) &&
            succ->block->predecessors &&
            !succ->block->predecessors->nextPred) {
            removecsesfromextendedbasicblock(succ->block);
            regressvaluestate();
        }
    }
    setvaluestate(&state);
}

// 0x505280
void removecommonsubexpressions(int moreAggressive) {
    PCodeBlock* block;

    moreaggressiveoptimization = moreAggressive;
    removedcommonsubexpressions = 0;
    b137_func_00559C30();
    allocatecsedatastructures();

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        block->flags &= ~4;
    }

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (!(block->flags & 4)) {
            initializecsedatastructures();
            removecsesfromextendedbasicblock(block);
        }
    }

    freeoheap();
}
