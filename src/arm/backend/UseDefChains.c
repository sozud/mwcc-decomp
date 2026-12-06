// mwccarm b137 UseDefChains.c (0x506510..0x507BF0): the use-def chains of the virtual registers and
// of memory, 3.0.1's (src/psp/backend/UseDefChains301.c) over b137's PCode, reworked:
//   - one register class;
//   - the counting, the lists and the bit vectors each add what they will allocate to a running
//     total (b137_data_0063CF94) and give up past the limit in megabytes (b137_data_0063D584); then
//     computeusedefchains reports it (an error without the memory chains, else a warning) and fails;
//   - an access through a pointer is one b137_func_00559090 says a pointer may reach, and it is
//     checked against an object through the object's own alias (made when first asked).
#include "arm/UseDefChains.h"
#include "arm/PCode.h"
#include "compiler/Alias.h"
#include "compiler/BitVectors.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"
extern Boolean may_alias_alias_of(PCode* pcode, struct Alias* alias); // Alias.c

extern SInt32 n_real_registers[RegClassMax];
extern SInt32 used_virtual_registers[RegClassMax];
extern int nbytes_loaded_or_stored_by(PCode* pcode); // PCodeInfo.c
extern Boolean b137_func_00559090(Alias* alias); // Alias.c: may a pointer reach it?
extern void b137_func_00559C30(void); // Alias.c: the alias information of the memory accesses
extern void b137_func_00553400(int code, ...); // cobraError.c: an error (MIPSError_Error)
extern void b137_func_005533B0(int code, ...); // cobraError.c: a warning (MIPSError_Warning)

int number_of_Defs; // 0x63BBA8
UseOrDef* Defs; // 0x63A6C8
RegUseOrDef** reg_Defs[RegClassMax]; // 0x63A724
int number_of_Uses; // 0x63D0A8
UseOrDef* Uses; // 0x63A2C0
RegUseOrDef** reg_Uses[RegClassMax]; // 0x63A350
UseDefInfo* usedefinfo; // 0x63CF98
ObjectUseDef* objectusedefs; // 0x63A874: a binary tree on the object
ObjectUseDef* objectusedeflist; // 0x63A31C
SInt32 last_usedef_register[RegClassMax]; // 0x63A2B8
UInt32 b137_data_0063CF94; // the bytes the chains will take
SInt32 b137_data_0063D584; // the most megabytes they may take (none if not positive)

#define USEDEF_OVERBUDGET() \
    (b137_data_0063D584 > 0 && (b137_data_0063CF94 >> 20) > (UInt32)b137_data_0063D584)

// 0x506510
ObjectUseDef* findobjectusedef(Object* object) {
    ObjectUseDef* oud;

    oud = objectusedefs;
    while (oud) {
        if (object < oud->object) {
            oud = oud->leftchild;
        } else if (object > oud->object) {
            oud = oud->rightchild;
        } else {
            return oud;
        }
    }

    return NULL;
}

// 0x506550
static void addobjectusedef(Object* object) {
    ObjectUseDef* list;
    ObjectUseDef** ptr;

    ptr = &objectusedefs;
    while ((list = *ptr)) {
        if (object < list->object) {
            ptr = &list->leftchild;
        } else if (object > list->object) {
            ptr = &list->rightchild;
        } else {
            return;
        }
    }

    b137_data_0063CF94 += sizeof(ObjectUseDef);
    list = oalloc(sizeof(ObjectUseDef));
    memclrw(list, sizeof(ObjectUseDef));
    list->object = object;
    list->next = objectusedeflist;
    objectusedeflist = list;
    *ptr = list;
}

// 0x5065C0
static void addaliasusedef(Alias* alias) {
    AliasMember* member;

    if (alias && alias != worst_case_ptr && alias != worst_case_func) {
        if (alias->type == AliasType_Set) {
            for (member = alias->parents; member; member = member->nextParent) {
                addaliasusedef(member->child);
            }
        } else {
            addobjectusedef(alias->object);
        }
    }
}

// 0x506610: the objects the memory accesses use or define; marks the accesses through pointers
static void precomputememoryusedefs(void) {
    PCodeBlock* block;
    PCode* pcode;

    objectusedefs = objectusedeflist = NULL;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->flags & 0x60006) {
                if (pcode->alias) {
                    if (b137_func_00559090(pcode->alias) ||
                        pcode->alias->size != nbytes_loaded_or_stored_by(pcode)) {
                        pcode->flags |= 0x20;
                    }
                    addaliasusedef(pcode->alias);
                } else {
                    pcode->flags |= 0x20;
                }
            }
        }
    }

    addobjectusedef(&worst_case_obj);
}

// 0x506930: may the access reach the object (through the whole object's alias)?
static Boolean may_alias_objectusedef(PCode* pcode, ObjectUseDef* oud) {
    if (!oud->alias) {
        oud->alias = make_alias(oud->object, 0, 0);
    }
    return may_alias_alias_of(pcode, oud->alias);
}

// 0x5066A0
static int precomputeusedefcounts(int includeMemory) {
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    int i;
    ObjectUseDef* oud;

    b137_data_0063CF94 = 0;
    number_of_Uses = number_of_Defs = 0;
    b137_data_0063CF94 += pcblockcount * sizeof(UseDefInfo);
    if (USEDEF_OVERBUDGET()) {
        return 0;
    }
    usedefinfo = oalloc(pcblockcount * sizeof(UseDefInfo));
    memclrw(usedefinfo, pcblockcount * sizeof(UseDefInfo));

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        usedefinfo[block->blockIndex].usestart = number_of_Uses;
        usedefinfo[block->blockIndex].defstart = number_of_Defs;
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->argCount) {
                pcode->useID = number_of_Uses;
                pcode->defID = number_of_Defs;
                op = pcode->args;
                for (i = pcode->argCount; i--; op++) {
                    if (op->kind == 0 && op->data.reg.reg >= n_real_registers[op->arg]) {
                        if (op->data.reg.effect & 1) {
                            number_of_Uses++;
                        }
                        if (op->data.reg.effect & 2) {
                            number_of_Defs++;
                        }
                    }
                }

                if (includeMemory) {
                    if (pcode->flags & 0x20002) {
                        if (b137_func_00559090(pcode->alias)) {
                            for (oud = objectusedeflist; oud; oud = oud->next) {
                                if (may_alias_objectusedef(pcode, oud)) {
                                    number_of_Uses++;
                                }
                            }
                        } else {
                            number_of_Uses++;
                        }
                    } else if (pcode->flags & 0x40004) {
                        if (b137_func_00559090(pcode->alias)) {
                            for (oud = objectusedeflist; oud; oud = oud->next) {
                                if (may_alias_objectusedef(pcode, oud)) {
                                    number_of_Defs++;
                                }
                            }
                        } else {
                            number_of_Defs++;
                        }
                    } else if (pcode->flags & 8) {
                        for (oud = objectusedeflist; oud; oud = oud->next) {
                            if (may_alias_objectusedef(pcode, oud)) {
                                number_of_Uses++;
                                number_of_Defs++;
                            }
                        }
                    }
                }
            }
        }
        usedefinfo[block->blockIndex].usecount =
            number_of_Uses - usedefinfo[block->blockIndex].usestart;
        usedefinfo[block->blockIndex].defcount =
            number_of_Defs - usedefinfo[block->blockIndex].defstart;
    }

    return 1;
}

static inline void addreglist(RegUseOrDef** head, int id) {
    RegUseOrDef* list;

    list = oalloc(sizeof(RegUseOrDef));
    list->id = id;
    list->next = *head;
    *head = list;
}

static inline void setmemory(UseOrDef* ud, PCode* pcode, char arg, Object* object) {
    ud->pcode = pcode;
    ud->kind = 4;
    ud->arg = arg;
    ud->u.object = object;
}

// 0x506970
static int computeusedeflists(int includeMemory) {
    ObjectUseDef* oud;
    ObjectUseDef* objUseDef;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    UseOrDef* use;
    UseOrDef* def;
    Object* object;
    int useID;
    int defID;
    char rclass;
    int i;

    b137_data_0063CF94 += number_of_Uses * sizeof(UseOrDef);
    b137_data_0063CF94 += number_of_Defs * sizeof(UseOrDef);
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        b137_data_0063CF94 += used_virtual_registers[rclass] * sizeof(RegUseOrDef*);
        b137_data_0063CF94 += used_virtual_registers[rclass] * sizeof(RegUseOrDef*);
    }
    b137_data_0063CF94 += number_of_Uses * sizeof(RegUseOrDef);
    b137_data_0063CF94 += number_of_Defs * sizeof(RegUseOrDef);
    if (USEDEF_OVERBUDGET()) {
        return 0;
    }

    Uses = oalloc(sizeof(UseOrDef) * number_of_Uses);
    Defs = oalloc(sizeof(UseOrDef) * number_of_Defs);
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        reg_Uses[rclass] = oalloc(sizeof(RegUseOrDef*) * used_virtual_registers[rclass]);
        reg_Defs[rclass] = oalloc(sizeof(RegUseOrDef*) * used_virtual_registers[rclass]);
        for (i = 0; i < used_virtual_registers[rclass]; i++) {
            reg_Uses[rclass][i] = NULL;
            reg_Defs[rclass][i] = NULL;
        }
    }

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (!pcode->argCount) {
                continue;
            }
            use = &Uses[useID = pcode->useID];
            def = &Defs[defID = pcode->defID];
            op = pcode->args;
            i = pcode->argCount;
            while (i--) {
                if (op->kind == 0 && op->data.reg.reg >= n_real_registers[op->arg]) {
                    if (op->data.reg.effect & 1) {
                        use->pcode = pcode;
                        use->kind = op->kind;
                        use->arg = op->arg;
                        use->u.reg = op->data.reg.reg;
                        addreglist(&reg_Uses[op->arg][op->data.reg.reg], useID);
                        use++;
                        useID++;
                    }
                    if (op->data.reg.effect & 2) {
                        def->pcode = pcode;
                        def->kind = op->kind;
                        def->arg = op->arg;
                        def->u.reg = op->data.reg.reg;
                        addreglist(&reg_Defs[op->arg][op->data.reg.reg], defID);
                        def++;
                        defID++;
                    }
                }
                op++;
            }

            if (!includeMemory) {
                continue;
            }
            if (pcode->flags & 0x20002) {
                if (b137_func_00559090(pcode->alias)) {
                    for (oud = objectusedeflist; oud; oud = oud->next) {
                        if (may_alias_objectusedef(pcode, oud)) {
                            setmemory(use, pcode, 1, oud->object);
                            addreglist(&oud->uses, useID);
                            oud->indirectuses++;
                            use++;
                            useID++;
                        }
                    }
                } else {
                    object = pcode->alias->object;
                    objUseDef = findobjectusedef(object);
                    setmemory(use, pcode, 0, object);
                    if (must_alias_object(pcode, object)) {
                        use->arg = 0;
                        objUseDef->directuses++;
                    } else {
                        use->arg = 1;
                        objUseDef->indirectuses++;
                    }
                    addreglist(&objUseDef->uses, useID);
                }
            } else if (pcode->flags & 0x40004) {
                if (b137_func_00559090(pcode->alias)) {
                    for (oud = objectusedeflist; oud; oud = oud->next) {
                        if (may_alias_objectusedef(pcode, oud)) {
                            setmemory(def, pcode, 1, oud->object);
                            addreglist(&oud->defs, defID);
                            oud->indirectdefs++;
                            def++;
                            defID++;
                        }
                    }
                } else {
                    object = pcode->alias->object;
                    setmemory(def, pcode, 0, object);
                    objUseDef = findobjectusedef(object);
                    if (must_alias_object(pcode, object)) {
                        def->arg = 0;
                        objUseDef->directdefs++;
                    } else {
                        def->arg = 1;
                        objUseDef->indirectdefs++;
                    }
                    addreglist(&objUseDef->defs, defID);
                }
            } else if (pcode->flags & 8) {
                for (oud = objectusedeflist; oud; oud = oud->next) {
                    if (may_alias_objectusedef(pcode, oud)) {
                        setmemory(use, pcode, 1, oud->object);
                        addreglist(&oud->uses, useID);
                        oud->indirectuses++;
                        use++;
                        useID++;
                        setmemory(def, pcode, 1, oud->object);
                        addreglist(&oud->defs, defID);
                        oud->indirectdefs++;
                        def++;
                        defID++;
                    }
                }
            }
        }
    }

    return 1;
}

// the words of a range vector over [start, start + count)
#define RANGE_WORDS(start, count) ((count) ? (((start) + (count) + 31) >> 5) - ((start) >> 5) : 0)

// 0x506F50
static int allocateusedefinfo(void) {
    UseDefInfo* info;
    int i;
    int defbytes;
    int usebytes;

    if (number_of_Defs > number_of_Uses) {
        b137_data_0063CF94 += (((number_of_Defs + 31) >> 5) * 4 + 0x27) & ~0x1F;
    } else {
        b137_data_0063CF94 += (((number_of_Uses + 31) >> 5) * 4 + 0x27) & ~0x1F;
    }
    info = usedefinfo;
    for (i = 0; i < pcblockcount; i++, info++) {
        defbytes = ((number_of_Defs + 31) >> 5) * 4;
        usebytes = ((number_of_Uses + 31) >> 5) * 4;
        b137_data_0063CF94 += RANGE_WORDS(info->defstart, info->defcount) * 4 + 8;
        b137_data_0063CF94 += defbytes / 3;
        b137_data_0063CF94 += defbytes;
        b137_data_0063CF94 += defbytes;
        b137_data_0063CF94 += RANGE_WORDS(info->usestart, info->usecount) * 4 + 8;
        b137_data_0063CF94 += usebytes / 3;
        b137_data_0063CF94 += usebytes;
        b137_data_0063CF94 += usebytes;
    }
    if (USEDEF_OVERBUDGET()) {
        return 0;
    }

    init_compressed_bitvectors(number_of_Defs > number_of_Uses ? number_of_Defs : number_of_Uses);
    for (i = 0, info = usedefinfo; i < pcblockcount; i++, info++) {
        info->defgen = bitvectorcreate_range(info->defstart, info->defcount);
        info->defkill = bitvector_empty_compressed();
        info->defin = oalloc(4 * ((number_of_Defs + 31) >> 5));
        info->defout = oalloc(4 * ((number_of_Defs + 31) >> 5));
        info->usegen = bitvectorcreate_range(info->usestart, info->usecount);
        info->usekill = bitvector_empty_compressed();
        info->usein = oalloc(4 * ((number_of_Uses + 31) >> 5));
        info->useout = oalloc(4 * ((number_of_Uses + 31) >> 5));
    }

    return 1;
}

// 0x5071B0
static void computelocalusedefinfo(void) {
    PCodeBlock* block;
    PCode* pcode;
    BitVectorRange* usegen;
    BitVectorRange* defgen;
    UInt32* defkill;
    UInt32* usekill;
    UseOrDef* use;
    UseOrDef* def;
    ObjectUseDef* oud;
    RegUseOrDef* list;
    UseDefInfo* info;
    int useID;
    int defID;

    defkill = oalloc(4 * ((number_of_Defs + 31) >> 5));
    usekill = oalloc(4 * ((number_of_Uses + 31) >> 5));

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        info = &usedefinfo[block->blockIndex];
        defgen = info->defgen;
        usegen = info->usegen;
        bitvectorinitialize_range(defgen, info->defstart, info->defcount, 0);
        bitvectorinitialize(defkill, number_of_Defs, 0);
        bitvectorinitialize_range(usegen, info->usestart, info->usecount, 0);
        bitvectorinitialize(usekill, number_of_Uses, 0);
        bitvectorinitialize(info->defin, number_of_Defs, 0);
        bitvectorinitialize(info->defout, number_of_Defs, 0);
        bitvectorinitialize(info->usein, number_of_Uses, 0);
        bitvectorinitialize(info->useout, number_of_Uses, 0);

        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (!pcode->argCount) {
                continue;
            }
            for (use = &Uses[useID = pcode->useID]; useID < number_of_Uses && use->pcode == pcode;
                 use++, useID++) {
                bitvectorsetbit_range(useID, usegen);
                if (use->kind == 0) {
                    for (list = reg_Defs[use->arg][use->u.reg]; list; list = list->next) {
                        if (bitvectorgetbit_range(list->id, defgen)) {
                            bitvectorclearbit_range(useID, usegen);
                        }
                    }
                } else {
                    for (list = findobjectusedef(use->u.object)->defs; list; list = list->next) {
                        if (must_alias_object(pcode, Defs[list->id].u.object)) {
                            if (Defs[list->id].arg == 0 &&
                                bitvectorgetbit_range(list->id, defgen)) {
                                bitvectorclearbit_range(useID, usegen);
                            }
                        }
                    }
                }
            }

            for (def = &Defs[defID = pcode->defID]; defID < number_of_Defs && def->pcode == pcode;
                 def++, defID++) {
                if (def->kind == 0) {
                    for (list = reg_Uses[def->arg][def->u.reg]; list; list = list->next) {
                        if (Uses[list->id].pcode->block != block) {
                            bitvectorsetbit(list->id, usekill);
                        }
                    }
                    for (list = reg_Defs[def->arg][def->u.reg]; list; list = list->next) {
                        if (Defs[list->id].pcode->block != block) {
                            bitvectorsetbit(list->id, defkill);
                        } else {
                            bitvectorclearbit_range(list->id, defgen);
                        }
                    }
                } else if (def->arg == 0) {
                    oud = findobjectusedef(def->u.object);
                    for (list = oud->uses; list; list = list->next) {
                        if (may_alias_object(pcode, Uses[list->id].u.object)) {
                            if (Uses[list->id].pcode->block != block) {
                                bitvectorsetbit(list->id, usekill);
                            }
                        }
                    }
                    for (list = oud->defs; list; list = list->next) {
                        if (must_alias_object(pcode, Defs[list->id].u.object)) {
                            if (Defs[list->id].pcode->block != block) {
                                bitvectorsetbit(list->id, defkill);
                            } else {
                                bitvectorclearbit_range(list->id, defgen);
                            }
                        }
                    }
                }
                bitvectorsetbit_range(defID, defgen);
            }
        }

        info->defkill = bitvector_compress(defkill, number_of_Defs);
        info->usekill = bitvector_compress(usekill, number_of_Uses);
    }
}

// 0x5076B0: out = (in - kill) + gen; whether out changed
static int updateusedefset(
    UInt32* out, UInt32* in, CompressedBitVector* kill, BitVectorRange* gen, int bit_count
) {
    int words;
    int runs;
    int genStart;
    int genLength;
    int changed;
    CompressedBitRun* run;
    int runStart;
    int runLength;
    int i;
    UInt32 bits;
    UInt32 old;

    words = (bit_count + 31) >> 5;
    runs = kill->nruns;
    genStart = gen->firstword;
    genLength = gen->nwords;
    changed = FALSE;
    run = NULL;
    if (runs) {
        run = kill->runs;
        runStart = run->firstword;
        runLength = run->nwords;
    }
    for (i = 0; i < words; i++) {
        old = out[i];
        bits = in[i];
        if (run) {
            if (i >= runStart + runLength) {
                if (--runs != 0) {
                    run = (CompressedBitRun*)&run->words[runLength];
                    runStart = run->firstword;
                    runLength = run->nwords;
                } else {
                    run = NULL;
                }
            }
            if (run && i >= runStart) {
                bits &= ~run->words[i - runStart];
            }
        }
        if (i >= genStart && i < genStart + genLength) {
            bits |= gen->words[i - genStart];
        }
        if (bits != old) {
            changed = TRUE;
            out[i] = bits;
        }
    }
    return changed;
}

// 0x5077E0: the definitions reaching each block
static void computeglobalusedefinfo(void) {
    PCLink* preds;
    UseDefInfo* udi;
    PCodeBlock* block;
    UInt32* defin;
    int i;
    int changed;

    changed = TRUE;
    while (changed) {
        changed = FALSE;
        for (i = 0; i < pcblockcount; i++) {
            if ((block = depthfirstordering[i])) {
                udi = &usedefinfo[block->blockIndex];
                preds = block->predecessors;
                if (preds && preds->from) {
                    defin = udi->defin;
                    bitvectorcopy(
                        defin, usedefinfo[preds->from->blockIndex].defout, number_of_Defs
                    );
                    for (preds = preds->nextPred; preds; preds = preds->nextPred) {
                        bitvectorunion(
                            defin, usedefinfo[preds->from->blockIndex].defout, number_of_Defs
                        );
                    }
                }
                changed |= updateusedefset(
                    udi->defout, udi->defin, udi->defkill, udi->defgen, number_of_Defs
                );
            }
        }
    }
}

// 0x5078C0: the uses reached from each block
static void computeglobaldefuseinfo(void) {
    PCLink* succs;
    UseDefInfo* udi;
    PCodeBlock* block;
    UInt32* useout;
    SInt32 i;
    int changed;

    changed = TRUE;
    while (changed) {
        changed = FALSE;
        i = pcblockcount;
        while (i) {
            if ((block = depthfirstordering[--i])) {
                udi = &usedefinfo[block->blockIndex];
                succs = block->successors;
                if (succs && succs->block) {
                    useout = udi->useout;
                    bitvectorcopy(
                        useout, usedefinfo[succs->block->blockIndex].usein, number_of_Uses
                    );
                    for (succs = succs->nextLink; succs && succs->block; succs = succs->nextLink) {
                        bitvectorunion(
                            useout, usedefinfo[succs->block->blockIndex].usein, number_of_Uses
                        );
                    }
                }
                changed |= updateusedefset(
                    udi->usein, udi->useout, udi->usekill, udi->usegen, number_of_Uses
                );
            }
        }
    }
}

// 0x5079A0
static void setlastusedefregisters(void) {
    char rclass;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        last_usedef_register[rclass] = used_virtual_registers[rclass];
    }
}

// 0x5079D0 (CodeMotion.c): a memory access, call or move uses a register the chains do not track
int has_untracked_register(PCode* pcode) {
    PCodeArg* op;
    int i;

    if (pcode->flags & 0x60016) {
        for (i = 0, op = pcode->args; i < pcode->argCount; i++, op++) {
            if (op->kind == 0 && op->data.reg.reg >= last_usedef_register[op->arg]) {
                return 1;
            }
        }
    }
    return 0;
}

// 0x507A20: the chains, with memory's when includeMemory; 0 if they would take too much memory
int computeusedefchains(int includeMemory) {
    if (includeMemory) {
        b137_func_00559C30();
        precomputememoryusedefs();
    }
    if (!precomputeusedefcounts(includeMemory) ||
        !computeusedeflists(includeMemory) ||
        !allocateusedefinfo()) {
        if (!includeMemory) {
            b137_func_00553400(
                15, b137_data_0063CF94 >> 20, b137_data_0063D584, b137_data_0063CF94 >> 20
            );
        } else {
            b137_func_005533B0(
                14, b137_data_0063CF94 >> 20, b137_data_0063D584, b137_data_0063CF94 >> 20
            );
        }
        return 0;
    }
    computelocalusedefinfo();
    computedepthfirstordering();
    computeglobalusedefinfo();
    computeglobaldefuseinfo();
    setlastusedefregisters();
    return 1;
}

// 0x507AB0
int precedes(PCode* a, PCode* b) {
    for (a = a->nextPCode; a; a = a->nextPCode) {
        if (a == b) {
            return TRUE;
        }
    }

    return FALSE;
}

// 0x507AE0: does the candidate's definition of reg reach use (no other definition between)?
int canidate_reaches_use(
    PCode* candidate, int defID, int reg, PCode* use, UInt32* defvec, char rclass
) {
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    int i;

    block = use->block;
    if (candidate->block == block && precedes(candidate, use)) {
        for (pcode = candidate->nextPCode; pcode && pcode != use; pcode = pcode->nextPCode) {
            op = pcode->args;
            i = pcode->argCount;
            while (i--) {
                if (op->kind == 0 &&
                    op->arg == rclass &&
                    (op->data.reg.effect & 2) &&
                    op->data.reg.reg == reg) {
                    return FALSE;
                }
                op++;
            }
        }
    } else {
        if (!bitvectorgetbit(defID, defvec)) {
            return FALSE;
        }
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode == use) {
                break;
            }
            op = pcode->args;
            i = pcode->argCount;
            while (i--) {
                if (op->kind == 0 &&
                    op->arg == rclass &&
                    (op->data.reg.effect & 2) &&
                    op->data.reg.reg == reg) {
                    return FALSE;
                }
                op++;
            }
        }
    }

    return TRUE;
}
