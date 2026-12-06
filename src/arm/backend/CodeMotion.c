// mwccarm b137 CodeMotion.c (0x507BF0..0x509E80): loop invariant code motion and simple loop
// unswitching, the PowerPC back end's (src/compiler/optimizer/CodeMotion.c) over b137's PCode and
// loops, reworked:
//   - isloopinvariant classifies an instruction: not invariant (0), an invariant computation (1),
//     the target's own case (2, none on ARM), a load whose location only stores in the loop write
//     (3: the load is promoted to a register here, the stores copying into it), or such a store
//     (4: sunk to the loop's exit);
//   - a loop is worked on only when it has a preheader and is innermost, light (weight 8 or less)
//     or short (32 instructions that cannot be recomputed, or fewer: target_shouldmoveinvariants);
//   - unswitching moves a compare out of the loop with the conditional branch on it; it runs
//     unless optimizing for size.
// The target hooks (0x5862C0..0x586410) are b137's ARM ones.
#include "arm/CopyPropagation.h"
#include "arm/LoopDetection.h"
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "arm/UseDefChains.h"
#include "compiler/Alias.h"
#include "compiler/BitVectors.h"
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"
#include "compiler/Registers.h"
extern Boolean uniquely_aliases(PCode* a, PCode* b); // Alias.c

extern Boolean b137_data_0063D776; // copts.optimizesize
extern SInt32 frame_pointer; // StackFrame.c
extern SInt32 used_virtual_registers[RegClassMax];
extern PCode* makecopyinstruction(PCodeArg* src, PCodeArg* dst); // PCodeInfo.c
extern PCode* makecopyforload(PCode* load, int kind, PCodeArg* src, PCodeArg* dst); // PCodeInfo.c
extern int is_location_independent(PCode* pcode); // PCodeInfo.c
extern PCodeArg* pcode_branchtarget(PCode* pcode); // PCodeInfo.c
extern PCode* pcode_makebranch(PCodeLabel* label); // PCodeInfo.c
extern Boolean b137_func_00559090(Alias* alias); // Alias.c: may a pointer reach it?
extern Boolean is_virtual_alias(Alias* alias); // Alias.c
extern Boolean uniquely_aliases_alias(PCode* a, Alias* b); // Alias.c
extern int has_untracked_register(PCode* pcode); // UseDefChains.c
extern int load_kind(PCode* load); // PCodeInfo.c

int movedloopinvariantcode; // 0x63AA98
int unswitchedinvariantcode; // 0x63A1CC

#define ISCONDBRANCH(pc) (((pc)->op == PC_B && (pc)->cond != COND_AL) || (pc)->op == PC_T_B)
#define ISUNCONDBRANCH(pc) (((pc)->op == PC_B && (pc)->cond == COND_AL) || (pc)->op == PC_T_B_2)
#define INLOOP(loop, block) bitvectorgetbit((block)->blockIndex, (loop)->blocks.vec)

#pragma pack(push, 2)
// a location promoted to a register in the loop being worked on
typedef struct PromotedLoad {
    UInt8 rclass; // +0x00
    SInt32 reg; // +0x02
    SInt32 reg2; // +0x06: a pair's second half
    Alias* alias; // +0x0A
    PCode* pcode; // +0x0E: the load moved to the preheader
    struct PromotedLoad* next; // +0x12
} PromotedLoad; // 0x16
#pragma pack(pop)

static PromotedLoad* promotedloads; // 0x617488

static void moveinvariantcomputation(PCode* pcode, Loop* loop);

// ---------------------------------------------------------------------------------------------
// the target hooks (b137's ARM ones, 0x5862C0..0x586410)

// 0x5862C0: a physical register operand never makes an instruction invariant
UInt8 target_isphysregloopinvariant(
    PCode* pcode, PCodeArg* op, Loop* loop, UInt32* vec, Boolean flag
) {
    return 0;
}

// 0x5862D0
UInt8 target_isregloopinvariant(PCode* pcode, PCodeArg* op, Loop* loop, UInt32* vec, Boolean flag) {
    return 1;
}

// 0x5862E0
int target_maymove(PCode* pcode, SInt32 count, Boolean flag2, Boolean flag20, Boolean notdomlatch) {
    return 1;
}

// 0x5862F0: the PowerPC srawi/addze pair has no ARM counterpart
int srawi_addze_maymove(PCode* pcode, Loop* loop) {
    return 0;
}

// 0x586300: a compare moves to the end of the preheader
void target_movecompare(Loop* loop, PCode* pcode, PCode* branch) {
    deletepcode(pcode);
    insertpcodebefore(loop->preheader->lastPCode, pcode);
    loop->pcodecount--;
    movedloopinvariantcode = 1;
}

// 0x586330: the invariant compare (unconditional) a conditional branch tests
PCode* target_findunswitchcandidate(Loop* loop, PCode* branch, UInt32* vec);

// 0x586390: the loop is worth working on
int target_shouldmoveinvariants(Loop* loop) {
    LoopBlockList* list;
    PCode* pcode;
    int count;

    count = 0;
    if (!loop->children) {
        return 1;
    }
    if (loop->weight > 8) {
        return 1;
    }
    for (list = loop->blocks.list; list; list = list->next) {
        for (pcode = list->block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (!(pcode->flags & fIsMove) && !is_location_independent(pcode)) {
                count++;
            }
        }
    }
    if (count > 32) {
        return 0;
    }
    return 1;
}

// ---------------------------------------------------------------------------------------------

// 0x507BF0: a load of a location already promoted in this loop becomes a copy (extended as kind
// says) of its register; else it moves to the preheader into a new register
static void promoteload(Loop* loop, int kind, PCode* pcode, PCodeArg* dst, PCodeArg* tmp) {
    PromotedLoad* promoted;
    PCode* copy;

    for (promoted = promotedloads; promoted; promoted = promoted->next) {
        if (promoted->rclass == dst->arg && promoted->alias == pcode->alias) {
            tmp->data.reg.reg = promoted->reg;
            copy = makecopyforload(pcode, kind, tmp, dst);
            insertpcodeafter(pcode, copy);
            if (Defs[pcode->defID].pcode == pcode) {
                Defs[pcode->defID].pcode = copy;
                copy->defID = pcode->defID;
            }
            deletepcode(pcode);
            return;
        }
    }

    promoted = oalloc(sizeof(PromotedLoad));
    promoted->alias = pcode->alias;
    promoted->reg = used_virtual_registers[dst->arg]++;
    if (dst->data.reg.effect & 0x20) {
        promoted->reg2 = used_virtual_registers[dst->arg]++;
    }
    promoted->rclass = dst->arg;
    promoted->pcode = pcode;
    promoted->next = promotedloads;
    promotedloads = promoted;

    tmp->data.reg.reg = promoted->reg;
    copy = makecopyforload(pcode, kind, tmp, dst);
    insertpcodeafter(pcode, copy);
    dst->data.reg.reg = promoted->reg;
    if (dst->data.reg.effect & 0x20) {
        dst[1].data.reg.reg = promoted->reg2;
    }
    moveinvariantcomputation(pcode, loop);
    if (Defs[pcode->defID].pcode == pcode) {
        Defs[pcode->defID].pcode = copy;
        copy->defID = pcode->defID;
    }
}

// the store definition reaches the use from inside the loop
static inline Boolean defisinloop(Loop* loop, int id) {
    return Defs[id].pcode->block && INLOOP(loop, Defs[id].pcode->block);
}

// 0x507D70
static UInt8 isloopinvariant(PCode* pcode, Loop* loop, UInt32* vec, Boolean flag, Boolean promote) {
    UInt8 result;
    int promotable;
    int definesbase;
    ObjectUseDef* oud;
    Alias* alias;
    RegUseOrDef* list;
    PCodeArg* op;
    PCodeArg tmp;
    PCode* def;
    PCode* next;
    PCode* copy;
    UInt8 r;
    int i;

    result = 1;
    promotable = 0;
    definesbase = 0;
    if (pcode->flags & 0x60006) {
        if (!(alias = pcode->alias)) {
            return 0;
        }
        if (pcode->flags & 0x180) {
            return 0;
        }
        if (b137_func_00559090(alias)) {
            return 0;
        }
        if (is_virtual_alias(pcode->alias)) {
            return 0;
        }
        oud = findobjectusedef(pcode->alias->object);
        if (pcode->flags & 0x20002) {
            for (list = oud->defs; list; list = list->next) {
                if (may_alias_object(pcode, Defs[list->id].u.object) &&
                    bitvectorgetbit(list->id, vec) &&
                    defisinloop(loop, list->id)) {
                    if (!must_alias_object(pcode, Defs[list->id].u.object)) {
                        return 0;
                    }
                    def = Defs[list->id].pcode;
                    if (!(def->flags & 0x40004)) {
                        return 0;
                    }
                    if (def->args[0].arg != pcode->args[0].arg) {
                        return 0;
                    }
                    promotable = 1;
                }
            }
            if (promotable) {
                for (list = oud->uses; list; list = list->next) {
                    if (Uses[list->id].pcode == pcode &&
                        !bitvectorgetbit(
                            list->id, usedefinfo[loop->preheader->blockIndex].useout
                        )) {
                        return 0;
                    }
                }
            }
        } else if (pcode->flags & 0x40004) {
            for (list = oud->uses; list; list = list->next) {
                if (may_alias_object(pcode, Uses[list->id].u.object) &&
                    Uses[list->id].pcode->block &&
                    INLOOP(loop, Uses[list->id].pcode->block)) {
                    return 0;
                }
            }
        }
    }

    for (i = pcode->argCount, op = pcode->args; i--; op++) {
        if (op->kind != 0) {
            continue;
        }
        if (!(op->data.reg.effect & 3)) {
            continue;
        }
        if (op->data.reg.reg == frame_pointer) {
            continue;
        }
        if (op->data.reg.reg >= last_usedef_register[op->arg]) {
            return 0;
        }
        if (op->data.reg.reg < n_real_registers[op->arg]) {
            r = target_isphysregloopinvariant(pcode, op, loop, vec, flag);
            if (!r) {
                return 0;
            }
            if (r != 1) {
                result = r;
            }
            continue;
        }
        if (!(op->data.reg.effect & 1)) {
            continue;
        }
        r = target_isregloopinvariant(pcode, op, loop, vec, flag);
        if (!r) {
            return 0;
        }
        if (r != 1) {
            result = r;
        }
        if (op->data.reg.reg == frame_pointer) {
            continue;
        }
        for (list = reg_Defs[op->arg][op->data.reg.reg]; list; list = list->next) {
            if (bitvectorgetbit(list->id, vec) && defisinloop(loop, list->id)) {
                if (!loop->exittarget || !(pcode->flags & 0x40004)) {
                    return 0;
                }
                if (op == &pcode->args[0]) {
                    definesbase = 1;
                } else if (!pcode->alias || !uniquely_aliases_alias(pcode, pcode->alias)) {
                    return 0;
                }
            }
        }
    }

    if (pcode->flags & 0x40004) {
        if (!promote || !loop->exittarget || !blockdominates(pcode->block, loop->exittarget)) {
            return 0;
        }
        if (definesbase) {
            for (list = oud->defs; list; list = list->next) {
                if (may_alias_object(pcode, Defs[list->id].u.object) &&
                    defisinloop(loop, list->id)) {
                    def = Defs[list->id].pcode;
                    if (!(def->flags & 0x40004) || !uniquely_aliases(pcode, def)) {
                        return 0;
                    }
                }
            }
            return 4;
        }
        if (!bitvectorgetbit(pcode->block->blockIndex, loop->domlatches.vec)) {
            return 0;
        }
        return result;
    }

    if (!promotable) {
        return result;
    }
    if (!promote) {
        return 0;
    }
    if (!(promotable = load_kind(pcode))) {
        return 0;
    }
    for (list = oud->defs; list; list = list->next) {
        if (may_alias_object(pcode, Defs[list->id].u.object) &&
            bitvectorgetbit(list->id, vec) &&
            defisinloop(loop, list->id)) {
            def = Defs[list->id].pcode;
            if (!(def->flags & 0x40004) || !uniquely_aliases(pcode, def)) {
                return 0;
            }
        }
    }
    tmp = pcode->args[0];
    promoteload(loop, promotable, pcode, &pcode->args[0], &tmp);
    for (list = oud->defs; list; list = list->next) {
        if (may_alias_object(pcode, Defs[list->id].u.object) &&
            bitvectorgetbit(list->id, vec) &&
            defisinloop(loop, list->id)) {
            def = Defs[list->id].pcode;
            if (!(def->flags & 0x40004) || !uniquely_aliases(pcode, def)) {
                CError_Internal("CodeMotion.c", 500);
            } else {
                next = def->nextPCode;
                if (!(next &&
                      (next->flags & fIsMove) &&
                      next->args[0].kind == 0 &&
                      next->args[0].kind == tmp.kind &&
                      next->args[0].data.reg.reg == tmp.data.reg.reg &&
                      next->args[1].data.reg.reg == def->args[0].data.reg.reg)) {
                    copy = makecopyinstruction(&def->args[0], &tmp);
                    insertpcodeafter(def, copy);
                }
            }
        }
    }
    return 3;
}

// 0x508570
static int isuniquedefinition(PCode* pcode, Loop* loop) {
    RegUseOrDef* list;
    UseOrDef* def;
    int defID;

    defID = pcode->defID;
    def = &Defs[defID];
    if (defID >= number_of_Defs || def->pcode != pcode) {
        return 0;
    }
    if (defID + 1 < number_of_Defs && def[1].pcode == pcode) {
        return 0;
    }
    if (def->kind == 0) {
        for (list = reg_Defs[def->arg][def->u.reg]; list; list = list->next) {
            if (defisinloop(loop, list->id) && list->id != defID) {
                return 0;
            }
        }
    } else if (def->kind == 4) {
        for (list = findobjectusedef(def->u.object)->defs; list; list = list->next) {
            if (may_alias_object(pcode, Defs[list->id].u.object) &&
                defisinloop(loop, list->id) &&
                list->id != defID) {
                return 0;
            }
        }
    } else {
        CError_Internal("CodeMotion.c", 555);
    }
    return 1;
}

// 0x5086F0
static int uniquelyreachesuse(int defID, int useID) {
    UseOrDef* def;
    UseOrDef* use;
    RegUseOrDef* list;
    PCode* pcode;

    def = &Defs[defID];
    use = &Uses[useID];
    list = NULL;
    if (def->kind == 0) {
        for (list = reg_Defs[def->arg][def->u.reg]; list; list = list->next) {
            if (list->id != defID &&
                bitvectorgetbit(list->id, usedefinfo[use->pcode->block->blockIndex].defin)) {
                break;
            }
        }
    } else if (def->kind == 4) {
        for (list = findobjectusedef(def->u.object)->defs; list; list = list->next) {
            if (may_alias_object(def->pcode, Defs[list->id].u.object) &&
                list->id != defID &&
                bitvectorgetbit(list->id, usedefinfo[use->pcode->block->blockIndex].defin)) {
                break;
            }
        }
    }
    if (!list) {
        return 1;
    }
    if (def->pcode->block == use->pcode->block) {
        for (pcode = use->pcode->prevPCode; pcode; pcode = pcode->prevPCode) {
            if (pcode == def->pcode) {
                return 1;
            }
        }
    }
    return 0;
}

// 0x508830
static int uniquelyreachesalluses(int defID, Loop* loop) {
    UseOrDef* def;
    RegUseOrDef* list;

    def = &Defs[defID];
    if (def->kind == 0) {
        for (list = reg_Uses[def->arg][def->u.reg]; list; list = list->next) {
            if (bitvectorgetbit(list->id, usedefinfo[loop->preheader->blockIndex].useout)) {
                return 0;
            }
            if (Uses[list->id].pcode->block &&
                INLOOP(loop, Uses[list->id].pcode->block) &&
                !uniquelyreachesuse(defID, list->id)) {
                return 0;
            }
        }
    } else if (def->kind == 4) {
        for (list = findobjectusedef(def->u.object)->uses; list; list = list->next) {
            if (may_alias_object(def->pcode, Uses[list->id].u.object)) {
                if (bitvectorgetbit(list->id, usedefinfo[loop->preheader->blockIndex].useout)) {
                    return 0;
                }
                if (Uses[list->id].pcode->block &&
                    INLOOP(loop, Uses[list->id].pcode->block) &&
                    !uniquelyreachesuse(defID, list->id)) {
                    return 0;
                }
            }
        }
    } else {
        CError_Internal("CodeMotion.c", 646);
    }
    return 1;
}

// 0x5089E0: the value is used after the loop
static int isliveonexit(UseOrDef* def, Loop* loop) {
    UInt32* useout;
    RegUseOrDef* list;

    useout = usedefinfo[loop->preheader->blockIndex].useout;
    if (def->kind == 0) {
        for (list = reg_Uses[def->arg][def->u.reg]; list; list = list->next) {
            if (bitvectorgetbit(list->id, useout) &&
                (!Uses[list->id].pcode->block || !INLOOP(loop, Uses[list->id].pcode->block))) {
                return 1;
            }
        }
    } else if (def->kind == 4) {
        for (list = findobjectusedef(def->u.object)->uses; list; list = list->next) {
            if (bitvectorgetbit(list->id, useout) &&
                (!Uses[list->id].pcode->block || !INLOOP(loop, Uses[list->id].pcode->block))) {
                return 1;
            }
        }
    }
    return 0;
}

// 0x508B10
static int dominatesallexits(PCode* pcode, Loop* loop) {
    return bitvectorgetbit(pcode->block->blockIndex, loop->domexits.vec);
}

// 0x508B30
static int maymove(PCode* pcode, Loop* loop) {
    if (pcode->flags & 0x100D89) {
        return 0;
    }
    if (!isuniquedefinition(pcode, loop)) {
        return 0;
    }
    if (!uniquelyreachesalluses(pcode->defID, loop)) {
        return 0;
    }
    if (!dominatesallexits(pcode, loop)) {
        if (isliveonexit(&Defs[pcode->defID], loop) || (pcode->flags & 0x10000)) {
            return 0;
        }
    }
    return target_maymove(
        pcode,
        loop->pcodecount,
        (loop->flags & 2) != 0,
        (loop->flags & 0x20) != 0,
        !bitvectorgetbit(pcode->block->blockIndex, loop->domlatches.vec)
    );
}

// 0x508C10: an invariant store sinks to the loop's exit; the stores to its location in the loop
// copy into a new register, which it stores
static void sinkstore(PCode* pcode, Loop* loop) {
    PCodeArg tmp;
    ObjectUseDef* oud;
    RegUseOrDef** ptr;
    RegUseOrDef* list;
    PCode* def;
    PCode* copy;
    PCodeBlock* exit;

    tmp = pcode->args[0];
    tmp.data.reg.reg = used_virtual_registers[pcode->args[0].arg]++;
    if (pcode->args[0].data.reg.effect & 0x20) {
        used_virtual_registers[pcode->args[0].arg]++;
    }
    oud = findobjectusedef(pcode->alias->object);
    ptr = &oud->defs;
    for (list = oud->defs; list; list = list->next) {
        if (may_alias_object(pcode, Defs[list->id].u.object) && defisinloop(loop, list->id)) {
            def = Defs[list->id].pcode;
            if (!(def->flags & 0x40004) || !uniquely_aliases(pcode, def)) {
                CError_Internal("CodeMotion.c", 867);
                continue;
            }
            copy = makecopyinstruction(&def->args[0], &tmp);
            insertpcodeafter(def, copy);
            if (Uses[def->useID].pcode == def) {
                Uses[def->useID].pcode = def->nextPCode;
                def->nextPCode->useID = def->useID;
            }
            deletepcode(def);
            if (def == pcode) {
                ptr = (RegUseOrDef**)list;
            } else {
                *ptr = list->next;
            }
            loop->pcodecount--;
        } else {
            ptr = (RegUseOrDef**)list;
        }
    }
    if (pcode->block) {
        CError_Internal("CodeMotion.c", 876);
    }
    pcode->args[0].data.reg.reg = tmp.data.reg.reg;
    exit = loop->exittarget;
    if (exit->firstPCode) {
        insertpcodebefore(exit->firstPCode, pcode);
    } else {
        appendpcode(exit, pcode);
    }
    movedloopinvariantcode = 1;
}

// 0x508E30
static void moveinvariantcomputation(PCode* pcode, Loop* loop) {
    UseOrDef* def;
    int defID;
    ObjectUseDef* oud;
    LoopBlockList* blocks;
    RegUseOrDef* list;

    defID = pcode->defID;
    def = &Defs[defID];
    deletepcode(pcode);
    insertpcodebefore(loop->preheader->lastPCode, pcode);
    loop->pcodecount--;
    movedloopinvariantcode = 1;
    if (def->pcode != pcode) {
        CError_Internal("CodeMotion.c", 927);
    }
    if (def->kind == 0) {
        if (pcode->args[0].kind == 0 &&
            pcode->args[0].data.reg.reg >= last_usedef_register[pcode->args[0].arg]) {
            return;
        }
        for (blocks = loop->blocks.list; blocks; blocks = blocks->next) {
            for (list = reg_Defs[def->arg][def->u.reg]; list; list = list->next) {
                bitvectorclearbit(list->id, usedefinfo[blocks->block->blockIndex].defin);
            }
            bitvectorsetbit(defID, usedefinfo[blocks->block->blockIndex].defin);
        }
    } else if (def->kind == 4) {
        oud = findobjectusedef(def->u.object);
        for (blocks = loop->blocks.list; blocks; blocks = blocks->next) {
            for (list = oud->defs; list; list = list->next) {
                if (must_alias_object(pcode, Defs[list->id].u.object)) {
                    bitvectorclearbit(list->id, usedefinfo[blocks->block->blockIndex].defin);
                }
            }
            bitvectorsetbit(defID, usedefinfo[blocks->block->blockIndex].defin);
        }
    } else {
        CError_Internal("CodeMotion.c", 956);
    }
}

// 0x509050
static void removeblockfromloop(Loop* loop, PCodeBlock* block) {
    removeblock(&loop->blocks, block);
    removeblock(&loop->exits, block);
    removeblock(&loop->domexits, block);
    removeblock(&loop->domlatches, block);
    loop->pcodecount -= block->pcodeCount;
}

// 0x5090A0
static void changesuccessor(PCodeBlock* block, PCodeBlock* from, PCodeBlock* to) {
    unlinkblocks(block, from);
    linkblocks(block, to);
}

// 0x5090C0
static void movesuccessor(PCodeBlock* to, PCodeBlock* from, PCodeBlock* block) {
    unlinkblocks(from, block);
    linkblocks(to, block);
}

// 0x5090E0
static void movecmptopreheader(
    Loop* loop, PCodeBlock* block, PCode* compare, PCode* branch, PCodeArg* op
) {
    PCodeBlock* preheader;
    PCode* jump;

    preheader = loop->preheader;
    if (compare) {
        target_movecompare(loop, compare, branch);
    }
    loop->preheader = NULL;
    insertpreheader(loop);
    jump = preheader->lastPCode;
    if (!ISUNCONDBRANCH(jump)) {
        CError_Internal("CodeMotion.c", 1067);
    }
    deletepcode(jump);
    deletepcode(branch);
    appendpcode(preheader, branch);
    movesuccessor(preheader, block, op->data.label.label->block);
}

// the header's dominator sets take the block too
static inline void likeheader(Loop* loop, PCodeBlock* header, PCodeBlock* block) {
    if (bitvectorgetbit(header->blockIndex, loop->domexits.vec)) {
        addblock(&loop->domexits, block);
    }
    if (bitvectorgetbit(header->blockIndex, loop->domlatches.vec)) {
        addblock(&loop->domlatches, block);
    }
}

// 0x509170
static PCodeBlock* appendheadercopy(
    Loop* loop, PCodeBlock* pred, PCodeBlock* header, PCodeBlock* target
) {
    PCodeBlock* jumpblock;
    PCodeBlock* headercopy;
    PCode* scan;

    jumpblock = insertblockbefore(pred->nextBlock);
    jumpblock->loopWeight = loop->header->loopWeight;
    headercopy = insertblockbefore(jumpblock);
    headercopy->loopWeight = loop->header->loopWeight;
    unlinkblocks(pred, pred->successors->block);
    linkblocks(pred, headercopy);
    linkblocks(headercopy, jumpblock);
    appendpcode(jumpblock, pcode_makebranch(header->nextBlock->labels));
    linkblocks(jumpblock, header->nextBlock);
    for (scan = header->firstPCode; scan; scan = scan->nextPCode) {
        appendpcode(headercopy, copypcode(scan));
    }
    linkblocks(headercopy, target);
    addblocktoloop(loop, headercopy);
    likeheader(loop, header, headercopy);
    for (loop = loop->parent; loop; loop = loop->parent) {
        addblocktoloop(loop, headercopy);
        likeheader(loop, header, headercopy);
        addblocktoloop(loop, jumpblock);
        likeheader(loop, header, jumpblock);
    }
    return headercopy;
}

// 0x509370
static LoopBlockList* findswitchpath(Loop* loop, PCodeBlock* block) {
    LoopBlockList* head;
    LoopBlockList* tail;
    LoopBlockList* node;
    PCodeBlock* scan;

    head = NULL;
    tail = NULL;
    for (scan = block; scan && scan != loop->header; scan = scan->successors->block) {
        if (!INLOOP(loop, scan)) {
            return NULL;
        }
        if (scan->successors && scan->successors->nextLink) {
            return NULL;
        }
        node = oalloc(sizeof(LoopBlockList));
        node->block = scan;
        node->next = NULL;
        if (head) {
            tail->next = node;
            tail = node;
        } else {
            head = node;
            tail = node;
        }
    }
    return head;
}

// the last label operand of an instruction
static inline PCodeArg* lastlabel(PCode* pcode) {
    PCodeArg* target;
    int i;

    target = NULL;
    for (i = 0; i < pcode->argCount; i++) {
        if (pcode->args[i].kind == 6) {
            target = &pcode->args[i];
        }
    }
    return target;
}

// 0x509400
static void simpleunswitchloop(Loop* loop) {
    PCode* last;
    PCodeArg* target;
    PCodeBlock* block;
    UInt32* myvec;
    PCode* branch;
    PCode* candidate;
    PCodeArg* branchtarget;
    PCodeBlock* preheader;
    LoopBlockList* fallthroughpath;
    LoopBlockList* branchpath;
    LoopBlockList* common;
    LoopBlockList* previous;
    LoopBlockList* path;
    LoopBlockList* other;
    PCodeBlock* newblock;
    PCode* scan;
    PCode* first;
    Loop* newloop;

    if (!(last = loop->header->lastPCode) || !ISCONDBRANCH(last)) {
        return;
    }
    if (!(target = pcode_branchtarget(last)) || target->kind != 6) {
        return;
    }
    if (!INLOOP(loop, target->data.label.label->block)) {
        return;
    }
    if (loop->flags & 0x40) {
        return;
    }
    if (loop->flags & 0x20) {
        return;
    }
    if (INLOOP(loop, loop->header->nextBlock)) {
        return;
    }
    for (block = pcbasicblocks; block && !INLOOP(loop, block); block = block->nextBlock) {}
    if (!block) {
        return;
    }
    myvec = oalloc(4 * ((number_of_Defs + 31) >> 5));
    if (!(branch = block->lastPCode) || !(branch->flags & fIsBranch) || !ISCONDBRANCH(branch)) {
        return;
    }
    bitvectorcopy(myvec, usedefinfo[block->blockIndex].defin, number_of_Defs);
    if (!(candidate = target_findunswitchcandidate(loop, branch, myvec))) {
        return;
    }
    if (!(branchtarget = pcode_branchtarget(branch))) {
        return;
    }
    preheader = loop->preheader;
    if (!(fallthroughpath = findswitchpath(loop, block->nextBlock))) {
        return;
    }
    if (!(branchpath = findswitchpath(loop, branchtarget->data.label.label->block))) {
        return;
    }

    common = NULL;
    previous = NULL;
    for (path = fallthroughpath; path; path = path->next) {
        for (other = branchpath; other; other = other->next) {
            if (path->block == other->block) {
                common = path;
                break;
            }
        }
        if (common) {
            break;
        }
        previous = path;
    }

    movecmptopreheader(loop, block, candidate, branch, branchtarget);
    if (!previous->block) {
        CError_Internal("CodeMotion.c", 1416);
    }
    if (previous->block->lastPCode && ISUNCONDBRANCH(previous->block->lastPCode)) {
        deletepcode(previous->block->lastPCode);
    }
    for (path = common; path; path = path->next) {
        for (scan = path->block->firstPCode; scan; scan = scan->nextPCode) {
            if (!ISUNCONDBRANCH(scan)) {
                appendpcode(previous->block, copypcode(scan));
            }
        }
    }
    newblock = appendheadercopy(loop, previous->block, loop->header, block);

    if (block->pcodeCount) {
        if ((first = branchpath->block->firstPCode)) {
            for (scan = block->firstPCode; scan; scan = scan->nextPCode) {
                if (!ISUNCONDBRANCH(scan)) {
                    insertpcodebefore(first, copypcode(scan));
                }
            }
        } else {
            for (scan = block->firstPCode; scan; scan = scan->nextPCode) {
                if (!ISUNCONDBRANCH(scan)) {
                    appendpcode(branchpath->block, copypcode(scan));
                }
            }
        }
    }

    if (!(target = lastlabel(loop->header->lastPCode))) {
        CError_Internal("CodeMotion.c", 1471);
    }
    changesuccessor(loop->header, target->data.label.label->block, branchpath->block);
    target->data.label.label = branchpath->block->labels;

    if (!(target = lastlabel(preheader->lastPCode))) {
        CError_Internal("CodeMotion.c", 1488);
    }
    changesuccessor(preheader, target->data.label.label->block, loop->header);
    target->data.label.label = loop->header->labels;

    if (!(target = lastlabel(loop->preheader->lastPCode))) {
        CError_Internal("CodeMotion.c", 1505);
    }
    changesuccessor(loop->preheader, target->data.label.label->block, newblock);
    target->data.label.label = newblock->labels;

    newloop = lalloc(sizeof(Loop));
    memclrw(newloop, sizeof(Loop));
    newloop->parent = loop->parent;
    newloop->children = NULL;
    newloop->next = loop->next;
    loop->next = newloop;
    newloop->header = loop->header;
    newloop->preheader = NULL;
    newloop->blocks.list = NULL;
    *(SInt32*)&newloop->unk5C[4] = 0;
    newloop->unk18 = 0;
    *(SInt32*)&newloop->unk5C[0] = 0;
    newloop->weight = loop->weight;
    initblockset(&newloop->blocks);
    initblockset(&newloop->exits);
    initblockset(&newloop->domexits);
    initblockset(&newloop->domlatches);

    removeblockfromloop(loop, newloop->header);
    addblocktoloop(newloop, newloop->header);
    addblock(&newloop->exits, newloop->header);
    addblock(&newloop->domlatches, newloop->header);
    addblock(&newloop->domexits, newloop->header);
    for (path = branchpath; path; path = path->next) {
        removeblockfromloop(loop, path->block);
        addblocktoloop(newloop, path->block);
        addblock(&newloop->domlatches, path->block);
    }
    newloop->preheader = NULL;
    insertpreheader(newloop);
    analyzeloop(newloop);
    newloop->exittarget = newloop->header->nextBlock;

    loop->header = newblock;
    for (path = loop->blocks.list; path; path = path->next) {
        addblock(&loop->domlatches, path->block);
    }
    addblock(&loop->exits, newblock);
    analyzeloop(loop);
    unswitchedinvariantcode = 1;
}

// 0x509B20
static void simpleunswitchloops(Loop* loop) {
    for (; loop; loop = loop->next) {
        if (loop->children) {
            simpleunswitchloops(loop->children);
        } else if (!(loop->flags & 4)) {
            simpleunswitchloop(loop);
        }
    }
}

// 0x509B60: the definitions an instruction makes replace those of the same location in vec
static void updatedefinitions(PCode* pcode, UInt32* vec) {
    UseOrDef* def;
    RegUseOrDef* list;
    int defID;

    for (def = &Defs[defID = pcode->defID]; defID < number_of_Defs && def->pcode == pcode;
         def++, defID++) {
        if (def->kind == 0) {
            for (list = reg_Defs[def->arg][def->u.reg]; list; list = list->next) {
                bitvectorclearbit(list->id, vec);
            }
        } else if (def->kind == 4) {
            if (def->arg == 0) {
                for (list = findobjectusedef(def->u.object)->defs; list; list = list->next) {
                    if (must_alias_object(pcode, Defs[list->id].u.object)) {
                        bitvectorclearbit(list->id, vec);
                    }
                }
            }
        } else {
            CError_Internal("CodeMotion.c", 1617);
        }
        bitvectorsetbit(defID, vec);
    }
}

// 0x509C70
static void moveinvariantsfromloop(Loop* loop) {
    UInt32* myvec;
    LoopBlockList* blocks;
    PCodeBlock* block;
    PCode* pcode;
    PCode* next;
    int changed;

    promotedloads = NULL;
    if (!loop->preheader) {
        return;
    }
    if (!target_shouldmoveinvariants(loop)) {
        return;
    }
    myvec = oalloc(4 * ((number_of_Defs + 31) >> 5));
    do {
        changed = 0;
        for (blocks = loop->blocks.list; blocks; blocks = blocks->next) {
            block = blocks->block;
            bitvectorcopy(myvec, usedefinfo[block->blockIndex].defin, number_of_Defs);
            for (pcode = block->firstPCode; pcode; pcode = next) {
                next = pcode->nextPCode;
                if ((pcode->flags & fIsBranch) ||
                    !pcode->argCount ||
                    has_untracked_register(pcode)) {
                    continue;
                }
                if (!(pcode->flags & 0x188)) {
                    switch (isloopinvariant(pcode, loop, myvec, 0, 1)) {
                        case 0:
                            break;
                        case 1:
                            if (maymove(pcode, loop)) {
                                moveinvariantcomputation(pcode, loop);
                                changed = 1;
                            }
                            break;
                        case 2:
                            if (srawi_addze_maymove(pcode, loop)) {
                                moveinvariantcomputation(pcode, loop);
                                changed = 1;
                            }
                            break;
                        case 3:
                            changed = 1;
                            break;
                        case 4:
                            sinkstore(pcode, loop);
                            changed = 1;
                            break;
                        default:
                            CError_Internal("CodeMotion.c", 1703);
                            break;
                    }
                }
                updatedefinitions(pcode, myvec);
            }
        }
    } while (changed);
}

// 0x509E00
static void moveinvariantsfromloops(Loop* loop) {
    for (; loop; loop = loop->next) {
        if (loop->children) {
            moveinvariantsfromloops(loop->children);
        }
        moveinvariantsfromloop(loop);
    }
}

// 0x509E30
void moveloopinvariantcode(Object* proc) {
    unswitchedinvariantcode = 0;
    movedloopinvariantcode = 0;
    if (loopsinflowgraph) {
        computedominators();
        moveinvariantsfromloops(loopsinflowgraph);
        if (!b137_data_0063D776) {
            simpleunswitchloops(loopsinflowgraph);
        }
    }
    freeoheap();
}

// 0x586330
PCode* target_findunswitchcandidate(Loop* loop, PCode* branch, UInt32* vec) {
    PCode* pcode;

    for (pcode = branch->prevPCode; pcode; pcode = pcode->prevPCode) {
        if ((pcode->flags & 0x200) && (pcode->flags & 0x800)) {
            if (pcode->flags & 0xA9) {
                return NULL;
            }
            if (isloopinvariant(pcode, loop, vec, 1, 0) != 1 || pcode->cond != COND_AL) {
                return NULL;
            }
            return pcode;
        }
    }
    return NULL;
}
