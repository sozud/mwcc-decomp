// mwccarm b137's PeepholePatterns.c (0x586410..0x58F4F0): the peephole patterns that Peephole.c runs.
//
// install_peephole_patterns (called at the start of every peephole pass) installs each pattern on
// the opcodes it applies to, by the instruction set (Thumb: b137_data_0063D594) and the processor
// (ARMv5TE, ARMv6), then sinks the increments after copies (sink_increments). A pattern looks at
// one instruction and the instructions that define its operands (DEFPCODE), with the live-after
// registers of the backwards walk (liveness[0].current), and returns 1 when it changed the code:
//   - on generic PCode (before the expansion): masks into extensions, extensions of loads into
//     signed or unsigned loads, address arithmetic into the indexed, displacement and scaled forms;
//   - on ARM: immediate and shifted movs into the shifter operand, shifts into scaled indexes, adds
//     into addresses and pre/post-indexed forms, the codes of a cmp #0 from the instruction that
//     defines its register, and/eor into tst/teq, multiplies and adds into mla/smlabb/umaal,
//     extensions into the extend-and-add forms, adjacent loads and stores into ldrd/strd and
//     ldm/stm, a load of what was just stored into a copy, dead stores, constants into mov/mvn;
//   - ARMv6: halfword pairs into pkhbt, sadd16 and ssub16, smlad; ARMv5TE: smulbb and smlabb;
//   - on Thumb: the same address and constant folds and tst, with the Thumb ranges.
// The original's quirks are kept (each is commented where it is).
#include "arm/Liveness.h"
#include "arm/Peephole.h"
#include "compiler/Alias.h"
#include "compiler/BitVectors.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"

// copts +0x10, the processor features: 0x8000000 ARMv6, 0x20000000 ARMv5TE, 0x40000000 ARMv5T
extern UInt32 b137_data_0063D58A;
#define PROCESSOR_FLAGS b137_data_0063D58A
extern Boolean b137_data_0063D594; // Thumb
extern SInt32 used_virtual_registers[RegClassMax];
extern int coloring; // 0x63A364: nonzero once registers are colored

extern int is_rotated_imm8(UInt32 value);
extern UInt32 low_rotated_imm8(UInt32 value);
extern int ispowerof2(SInt32 value);
extern int precedes(PCode* a, PCode* b);
extern void b137_func_005015A0(
    PCode* from, PCode* to
); // PCodeInfo.c: the memory flags and alias of a copy
extern PCode* b137_func_00501620(int dst, int src, Boolean anyreg); // PCodeInfo.c: a register copy
extern Alias* b137_func_00559820(Alias* a, Alias* b); // Alias.c: an alias for either of two
extern Boolean b137_func_00559DC0(
    PCode* a, PCode* b
); // Alias.c: may the two accesses alias (may_alias)?
extern const UInt8 swapped_cond[16]; // CodeGenStmts.c: the condition with its operands swapped

// flags2 0x02000000 on a load or extension: signed
#define PC_SIGNED PCODE_FLAGS2(0x02000000)
// flags2 0x02000000: the long multiply is signed (set from lEXTW, cleared from lEXTWU)
#define fSignedMul 0x02000000
#define IS_MOV_SHIFT_IMM(p) \
    ((p)->op == PC_MOV && \
     ((p)->unk2B == 3 || (p)->unk2B == 5 || (p)->unk2B == 7 || (p)->unk2B == 9))
// the memory flags an instruction passes to its replacement (volatile, const, ...)
#define MEMFLAGS(p) ((SInt32)((p)->flags & 0x188E0))

// the condition to branch on after `cmp rn, #0` once rn's definer sets the codes itself (0xF:
// none), by the branch's condition: EQ->EQ NE->NE HS->AL LO->none MI->MI PL->PL HI->NE LS->EQ
// GE->PL LT->MI, the others none
static const UInt8 cmp0_cond[16] = {0, 1, 14, 15, 4, 5, 15, 15, 1, 0, 5, 4, 15, 15, 15, 15};

// set by find_pair_by_add, read and cleared by can_merge_pair: the pair found through an add of
// the base can be merged without further checks
static UInt8 pair_through_add;

static int flags_set_between(PCode* a, PCode* b);
static int flags_used_between(PCode* a, PCode* b);
static void swap_operands(PCode* pc, int i, int j);
static int andi_to_ext(PCode* pc);
static int extb_of_ldb(PCode* pc);
static int exth_of_ldh(PCode* pc);
static int extbu_of_rsub255(PCode* pc);
static int indexed_of_add(PCode* pc);
static int offset_of_addi(PCode* pc);
static int scaled_of_shli(PCode* pc);
static int post_increment(PCode* pc);
static int pre_increment(PCode* pc);
static int exth_of_shri(PCode* pc);
static int store_of_ext(PCode* pc);
static int low_mask_width(UInt32 value);
static int shli_of_andi(PCode* pc);
static int ori_of_andi(PCode* pc);
static Boolean is_increment_of(PCode* pc, int reg);
static void sink_increment(PCode* pc);
static void sink_increments(void);
static int b_after_cmp0(PCode* pc);
static int t_b_after_cmp0(PCode* pc);
#if ARM_BEFORE(126)
static int b_after_cmp_and(PCode* pc);
static int t_b_after_cmp_and(PCode* pc);
#endif
static int t_and_of_mvn(PCode* pc);
static int fold_mov_operand(PCode* pc);
static int fold_mov_into_operand2(PCode* pc);
static int fold_shift_into_index(PCode* pc);
static int fold_add_into_address(PCode* pc);
static int fold_add_into_address_h(PCode* pc);
static int thumb_fold_add_into_address(PCode* pc);
static int thumb_fold_addi_into_offset(PCode* pc);
static int and_to_tst(PCode* pc);
static int thumb_and_to_tst(PCode* pc);
static int lmul_of_extensions(PCode* pc);
static PCode* shifted_halfword(PCode* pc, int i, int* issigned, Boolean* ishalf);
static int fold_mul_into_add(
    PCode* pc, SInt16 mulop, SInt16 macop, int checkdst, int fromshift, int issigned
);
static int fold_lmul32_into_ladd(PCode* pc);
static int thumb_str_add4_to_stmia(PCode* pc);
static int add_mul_to_mla(PCode* pc);
static int add_smulbb_to_smlabb(PCode* pc);
static int add_mul_to_smlabb(PCode* pc);
static int merge_shift_amounts(PCode* def, PCode* pc, int idx);
static int t_shift_of_shift(PCode* pc);
static int shifted_operand_of_mov_shift(PCode* pc, int idx);
static int mov_shift_of_mov_shift(PCode* pc);
static int op_shift_of_mov_shift(PCode* pc);
static int t_lsl_of_shr_of_lsl(PCode* pc);
static int lsl_operand_of_shr_of_lsl(PCode* pc, int idx);
static int t_shr_of_lsl_of_shr(PCode* pc);
static int shr_operand_of_lsl_of_shr(PCode* pc, int idx);
static int shift_pair_operand(PCode* pc, int idx);
static int mov_shift_pair(PCode* pc);
static int op_shift_pair(PCode* pc);
static PCode* mov_extend_pair(PCode* p, Boolean* is16);
static PCode* t_extend_pair(PCode* p);
static int mask_extension(PCodeArg* op, int* is8, int* is16, int* zext, int* sext);
static int value_extension(PCode* pc, int* is8, int* is16, int* zext, int* sext);
static int extend_add_opcode(PCode* p, SInt16 op, SInt16* newop, int* rotate);
static int add_extend_to_xtab(PCode* pc);
static int add_reg_to_xtab(PCode* pc);
static int smul_skip_extend(PCode* pc, int idx);
static int smul_skip_extends(PCode* pc);
static int mul_to_smulbb(PCode* pc);
static PCode* is_add(PCode* p);
static Boolean is_mov_zero(PCode* p);
static int umlal_to_umaal(PCode* pc);
static int access_size(PCode* pc);
static int access_offset(PCode* pc);
static PCode* find_pair_by_add(PCode* a, PCode* b, Boolean ordered);
static PCode* find_pair(PCode* a, PCode* b, Boolean ordered);
static int pkhbt_of_halfword_loads(PCode* pc);
static int pkhbt_of_pair_ops(PCode* pc, SInt16 op1, SInt16 op2, Boolean commutative);
static int pkhbt_of_adds(PCode* pc);
static int pkhbt_of_sxtahs(PCode* pc);
static int pkhbt_of_subs(PCode* pc);
static void merge_alias(PCode* to, PCode* from);
static int strh_pair_to_str(PCode* pc);
static int mergeable_ops(SInt16 a, SInt16 b);
static int store_between(PCode* a, PCode* b, int unused);
static int can_move_across(PCode* a, PCode* b, PCode* c);
static int can_merge_pair(PCode* a, PCode* b);
static int fits_multiple(PCode* m, PCode* s);
static PCode* find_multiple_pair(PCode* a, PCode* b);
static int merge_load_store_multiple(PCode* pc);
static int fuse_smlabb_smulbb_to_smlad(PCode* pc);
static int same_mem_operand(PCodeArg* a, PCodeArg* b);
static int thumb_same_address(PCode* a, PCode* b);
static int arm_same_address(PCode* a, PCode* b);
static int same_address(PCode* a, PCode* b);
static int load_store_pair_same_address(PCode* a, PCode* b, Boolean swapped);
static int same_load(PCode* a, PCode* b);
static int load_already_extended(PCode* pc, PCode* def);
static int shift_pair_to_mov(PCode* pc);
static int thumb_shift_pair_to_mov(PCode* pc);
static int redundant_extend(PCode* pc);
static int dead_store(PCode* pc);
static int forward_store_to_load(PCode* pc);
static int encode_arm_imm(UInt32 value);
static int combine_orr_imm(PCode* pc);
static int thumb_copyq_to_mov(PCode* pc);
static int split_ldconst_operand(PCode* pc);
static int ldconst_to_mov(PCode* pc);
static int thumb_ldconst_to_mov(PCode* pc);
static int thumb_mov_through_mov(PCode* pc);
#if ARM_SINCE(137) // b131 and b136 have no mla_by_zero
static int mla_by_zero(PCode* pc);
#endif

// 0x586410 flags_set_between: does an instruction after b and before a set the codes (0x200) or is it generic (0x1000)?
static int flags_set_between(PCode* a, PCode* b) {
    PCode* p;

    for (p = a->prevPCode; p != b; p = p->prevPCode) {
        if (p->flags & 0x200) {
            return 1;
        }
        if (p->flags & 0x1000) {
            return 1;
        }
    }
    return 0;
}

// 0x586450 flags_used_between: does an instruction after b and before a run under a condition (0x400) or is it generic?
static int flags_used_between(PCode* a, PCode* b) {
    PCode* p;

    for (p = a->prevPCode; p != b; p = p->prevPCode) {
        if (p->flags & 0x400) {
            return 1;
        }
        if (p->flags & 0x1000) {
            return 1;
        }
    }
    return 0;
}

// 0x586490 swap_operands: swaps the registers and defining instructions (DEFPCODE, kept in imm.obj) of operands i and j
static void swap_operands(PCode* pc, int i, int j) {
    SInt16 reg;
    Object* def;

    reg = pc->args[i].data.reg.reg;
    def = pc->args[i].data.imm.obj;
    pc->args[i].data.reg.reg = pc->args[j].data.reg.reg;
    pc->args[i].data.imm.obj = pc->args[j].data.imm.obj;
    pc->args[j].data.reg.reg = reg;
    pc->args[j].data.imm.obj = def;
}

// 0x5864E0 andi_to_ext: iANDI rd, rn, 0xFFFF / 0xFF -> iEXTHU / iEXTBU rd, rn
static int andi_to_ext(PCode* pc) {
    PCode* p;

    if (pc->args[2].data.imm.value == 0xFFFF) {
        p = emitpcodebefore(pc, PC_IEXTHU, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
        deletepcode(pc);
        return 1;
    } else if (pc->args[2].data.imm.value == 0xFF) {
        p = emitpcodebefore(pc, PC_IEXTBU, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x586560 extb_of_ldb: iEXTB(U) of a byte load whose result dies here -> the load made signed (unsigned), then a copy
static int extb_of_ldb(PCode* pc) {
    PCode* def;
    PCode* p;

    def = DEFPCODE(&pc->args[1]);
    if (!def) {
        return 0;
    }
    if (def->op == PC_NOP) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    if ((UInt16)(def->op - PC_ILDB) > 2) {
        return 0;
    }
    if (pc->op == PC_IEXTB) {
        def->flags |= PC_SIGNED;
    } else {
        def->flags &= ~PC_SIGNED;
    }
    p = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
    DEFPCODE(&p->args[1]) = def;
    deletepcode(pc);
    return 1;
}

// 0x586620 exth_of_ldh: iEXTH(U) of a halfword load whose result dies here -> the load made signed (unsigned), then a copy
static int exth_of_ldh(PCode* pc) {
    PCode* def;
    PCode* p;

    def = DEFPCODE(&pc->args[1]);
    if (!def) {
        return 0;
    }
    if (def->op == PC_NOP) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    if ((UInt16)(def->op - PC_ILDH) > 2) {
        return 0;
    }
    if (pc->op == PC_IEXTH) {
        def->flags |= PC_SIGNED;
    } else {
        def->flags &= ~PC_SIGNED;
    }
    p = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
    DEFPCODE(&p->args[1]) = def;
    deletepcode(pc);
    return 1;
}

// 0x5866E0 extbu_of_rsub255: iEXTBU of `iRSUBI x, 255` (already 0..255) -> a copy
static int extbu_of_rsub255(PCode* pc) {
    PCode* def;
    PCode* p;

    def = DEFPCODE(&pc->args[1]);
    if (def->op == PC_IRSUBI && def->args[2].data.imm.value == 0xFF) {
        p = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        DEFPCODE(&p->args[1]) = def;
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x586730 indexed_of_add: an iLDxD/iSTxD [rn, 0] with rn = iADD ra, rb -> the iLDxX/iSTxX [ra, rb] form
static int indexed_of_add(PCode* pc) {
    PCode* def;
    PCode* p;
    SInt16 op;

    if (pc->args[2].data.imm.value == 0 &&
        (def = DEFPCODE(&pc->args[1]))->op == PC_IADD &&
        def->args[0].data.reg.reg != def->args[1].data.reg.reg &&
        !defined_between(pc, def, &def->args[1]) &&
        !defined_between(pc, def, &def->args[2])) {
        switch (pc->op) {
            case PC_ILDBD:
                op = PC_ILDBX;
                break;
            case PC_ILDHD:
                op = PC_ILDHX;
                break;
            case PC_ILDWD:
                op = PC_ILDWX;
                break;
            case PC_ISTBD:
                op = PC_ISTBX;
                break;
            case PC_ISTHD:
                op = PC_ISTHX;
                break;
            case PC_ISTWD:
                op = PC_ISTWX;
                break;
            default:
                CError_Internal("PeepholePatterns.c", 324);
                break;
        }
        p = emitpcodebefore(
            pc, op, pc->args[0].data.reg.reg, def->args[1].data.reg.reg, def->args[2].data.reg.reg
        );
        if ((pc->flags & fIsRead) && (pc->flags & PC_SIGNED)) {
            p->flags |= PC_SIGNED;
        }
        DEFPCODE(&p->args[1]) = DEFPCODE(&def->args[1]);
        DEFPCODE(&p->args[2]) = DEFPCODE(&def->args[2]);
        b137_func_005015A0(pc, p);
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x586850 offset_of_addi: an iLDxD/iSTxD [rn, 0] with rn = iADDI ra, k -> [ra, k] (Thumb: sp base only for words, odd k only for bytes)
static int offset_of_addi(PCode* pc) {
    PCode* def;
    PCode* p;

    if (pc->args[2].data.imm.value == 0 &&
        (def = DEFPCODE(&pc->args[1]))->op == PC_IADDI &&
        def->args[0].data.reg.reg != def->args[1].data.reg.reg &&
        !defined_between(pc, def, &def->args[1])) {
        if (b137_data_0063D594) {
            if (def->args[1].data.reg.reg == 13 &&
                (Opcode)pc->op != PC_ILDWD &&
                (Opcode)pc->op != PC_ISTWD) {
                return 0;
            }
            if (def->args[2].data.imm.value % 2 != 0 &&
                (Opcode)pc->op != PC_ILDBD &&
                (Opcode)pc->op != PC_ISTBD) {
                return 0;
            }
        }
        p = emitpcodebefore(
            pc,
            pc->op,
            pc->args[0].data.reg.reg,
            def->args[1].data.reg.reg,
            def->args[2].data.imm.value
        );
        p->flags = pc->flags;
        DEFPCODE(&p->args[1]) = DEFPCODE(&def->args[1]);
        b137_func_005015A0(pc, p);
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x586930 scaled_of_shli: iLDWX/iSTWX [ra, rb] with ra or rb = iSHLI rx, 2 -> iLDWS/iSTWS [other, rx*4]
static int scaled_of_shli(PCode* pc) {
    PCode* def;
    PCode* p;
    SInt16 op;

    if ((def = DEFPCODE(&pc->args[1]))->op == PC_ISHLI &&
        def->args[0].data.reg.reg != def->args[1].data.reg.reg &&
        def->args[2].data.imm.value == 2 &&
        !defined_between(pc, def, &def->args[1])) {
        op = (pc->op == PC_ILDWX) ? PC_ILDWS : PC_ISTWS;
        p = emitpcodebefore(
            pc, op, pc->args[0].data.reg.reg, pc->args[2].data.reg.reg, def->args[1].data.reg.reg
        );
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[2]);
        DEFPCODE(&p->args[2]) = DEFPCODE(&def->args[1]);
        b137_func_005015A0(pc, p);
        deletepcode(pc);
        return 1;
    } else if ((def = DEFPCODE(&pc->args[2]))->op == PC_ISHLI &&
               def->args[0].data.reg.reg != def->args[1].data.reg.reg &&
               def->args[2].data.imm.value == 2 &&
               !defined_between(pc, def, &def->args[1])) {
        op = (pc->op == PC_ILDWX) ? PC_ILDWS : PC_ISTWS;
        p = emitpcodebefore(
            pc, op, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg, def->args[1].data.reg.reg
        );
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
        DEFPCODE(&p->args[2]) = DEFPCODE(&def->args[1]);
        b137_func_005015A0(pc, p);
        deletepcode(pc);
        return 1;
    } else {
        return 0;
    }
}

// 0x586A70 post_increment: ldr/str rd, [rn] and a later add/sub rn, rn, op2 -> post-indexed ldr/str rd, [rn], +/-op2
static int post_increment(PCode* pc) {
    int rd;
    int base;
    int isLoadHalf;
    int isHalf;
    int isMode3;
    int isMode3d;
    int noShift;
    int rm;
    PCode* p;
    UInt32 imm;

    if (pc->unk2B != 0x0C) {
        return 0;
    }
    if (pc->args[2].kind != 2 || pc->args[2].data.imm.value != 0) {
        return 0;
    }
    rd = pc->args[0].data.reg.reg;
    base = pc->args[1].data.reg.reg;
    if (rd == base) {
        return 0;
    }
    isLoadHalf = 1;
    isHalf = 1;
    isMode3 = 1;
    isMode3d = 1;
    noShift = 1;
    if ((UInt16)pc->op != PC_LDRH && (UInt16)pc->op != PC_LDRSH) {
        isLoadHalf = 0;
    }
    if (!isLoadHalf && (UInt16)pc->op != PC_STRH) {
        isHalf = 0;
    }
    if (!isHalf && (UInt16)pc->op != PC_LDRSB) {
        isMode3 = 0;
    }
    if (!isMode3 && (UInt16)pc->op != PC_LDRD) {
        isMode3d = 0;
    }
    if (!isMode3d && (UInt16)pc->op != PC_STRD) {
        noShift = 0;
    }

    for (p = pc->nextPCode; p; p = p->nextPCode) {
        if (((UInt16)p->op == PC_ADD || (UInt16)p->op == PC_SUB) &&
            p->args[0].data.reg.reg == pc->args[1].data.reg.reg) {
            break;
        }
    }
    if (!p) {
        return 0;
    }
    if (p->args[0].data.reg.reg != base || p->args[1].data.reg.reg != base) {
        return 0;
    }
    if (defined_between(p, pc, &p->args[0]) || used_between(p, pc, &p->args[0])) {
        return 0;
    }
    switch (p->unk2B) {
        case 3:
        case 5:
        case 7:
        case 9:
        case 11:
            if (noShift) {
                return 0;
            }
            break;
        case 4:
        case 6:
        case 8:
        case 10:
            return 0;
    }
    switch (p->unk2B) {
        case 2:
        case 3:
        case 5:
        case 7:
        case 9:
        case 11:
            if (DEFPCODE(&p->args[2]) == pc ||
                defined_between(p, pc, &p->args[2]) ||
                used_between(p, pc, &p->args[2])) {
                return 0;
            }
            rm = p->args[2].data.reg.reg;
            if (rd == rm) {
                return 0;
            }
            break;
        case 1:
            imm = p->args[2].data.imm.value;
            if (imm > 0xFF) {
                return 0;
            }
            break;
        default:
            return 0;
    }
    switch (p->unk2B) {
        case 3:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (p->op == PC_SUB) ? (UInt8)0x2A : (UInt8)0x29,
                base,
                rm,
                p->args[3].data.imm.value
            );
            break;
        case 5:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (p->op == PC_SUB) ? (UInt8)0x2C : (UInt8)0x2B,
                base,
                rm,
                p->args[3].data.imm.value
            );
            break;
        case 7:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (p->op == PC_SUB) ? (UInt8)0x2E : (UInt8)0x2D,
                base,
                rm,
                p->args[3].data.imm.value
            );
            break;
        case 9:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (p->op == PC_SUB) ? (UInt8)0x30 : (UInt8)0x2F,
                base,
                rm,
                p->args[3].data.imm.value
            );
            break;
        case 11:
            emitpcodebefore(
                pc, pc->op, rd, (p->op == PC_SUB) ? (UInt8)0x32 : (UInt8)0x31, base, rm
            );
            break;
        case 2:
            emitpcodebefore(
                pc, pc->op, rd, (p->op == PC_SUB) ? (UInt8)0x28 : (UInt8)0x27, base, rm
            );
            break;
        case 1:
            if (p->op == PC_SUB) {
                imm = -imm;
            }
            emitpcodebefore(pc, pc->op, rd, 0x26, base, 0, imm);
            break;
    }
    switch (p->unk2B) {
        case 2:
        case 3:
        case 5:
        case 7:
        case 9:
        case 11:
            b137_func_005015A0(pc, pc->prevPCode);
            DEFPCODE(&pc->prevPCode->args[1]) = DEFPCODE(&pc->args[1]);
            DEFPCODE(&pc->prevPCode->args[2]) = DEFPCODE(&p->args[2]);
            break;
        case 1:
            b137_func_005015A0(pc, pc->prevPCode);
            DEFPCODE(&pc->prevPCode->args[1]) = DEFPCODE(&pc->args[1]);
            break;
    }
    deletepcode(p);
    deletepcode(pc);
    return 1;
}

// 0x586E50 pre_increment: ldr/str rd, [rn] with rn = add/sub rn, rn, op2 just before -> pre-indexed ldr/str rd, [rn, +/-op2]!
static int pre_increment(PCode* pc) {
    int rd;
    int isLoadHalf;
    int isHalf;
    int isMode3;
    int isMode3d;
    int noShift;
    int rm;
    PCode* def;
    int base;
    UInt32 imm;

    if (pc->unk2B != 0x0C) {
        return 0;
    }
    if (pc->args[2].kind != 2 || pc->args[2].data.imm.value != 0) {
        return 0;
    }
    rd = pc->args[0].data.reg.reg;
    base = pc->args[1].data.reg.reg;
    if (rd == base) {
        return 0;
    }
    isLoadHalf = 1;
    isHalf = 1;
    isMode3 = 1;
    isMode3d = 1;
    noShift = 1;
    if ((UInt16)pc->op != PC_LDRH && (UInt16)pc->op != PC_LDRSH) {
        isLoadHalf = 0;
    }
    if (!isLoadHalf && (UInt16)pc->op != PC_STRH) {
        isHalf = 0;
    }
    if (!isHalf && (UInt16)pc->op != PC_LDRSB) {
        isMode3 = 0;
    }
    if (!isMode3 && (UInt16)pc->op != PC_LDRD) {
        isMode3d = 0;
    }
    if (!isMode3d && (UInt16)pc->op != PC_STRD) {
        noShift = 0;
    }

    def = DEFPCODE(&pc->args[1]);
    if ((UInt16)def->op != PC_ADD && (UInt16)def->op != PC_SUB) {
        return 0;
    }
    if (def->args[1].data.reg.reg != base) {
        return 0;
    }
    switch (def->unk2B) {
        case 3:
        case 5:
        case 7:
        case 9:
        case 11:
            if (noShift) {
                return 0;
            }
            break;
        case 4:
        case 6:
        case 8:
        case 10:
            return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    switch (def->unk2B) {
        case 2:
        case 3:
        case 5:
        case 7:
        case 9:
        case 11:
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            rm = def->args[2].data.reg.reg;
            break;
        case 1:
            imm = def->args[2].data.imm.value;
            if (imm > 0xFF) {
                return 0;
            }
            break;
        default:
            return 0;
    }
    switch (def->unk2B) {
        case 3:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (def->op == PC_SUB) ? (UInt8)0x1D : (UInt8)0x1C,
                base,
                rm,
                def->args[3].data.imm.value
            );
            break;
        case 5:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (def->op == PC_SUB) ? (UInt8)0x1F : (UInt8)0x1E,
                base,
                rm,
                def->args[3].data.imm.value
            );
            break;
        case 7:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (def->op == PC_SUB) ? (UInt8)0x21 : (UInt8)0x20,
                base,
                rm,
                def->args[3].data.imm.value
            );
            break;
        case 9:
            emitpcodebefore(
                pc,
                pc->op,
                rd,
                (def->op == PC_SUB) ? (UInt8)0x23 : (UInt8)0x22,
                base,
                rm,
                def->args[3].data.imm.value
            );
            break;
        case 11:
            emitpcodebefore(
                pc, pc->op, rd, (def->op == PC_SUB) ? (UInt8)0x25 : (UInt8)0x24, base, rm
            );
            break;
        case 2:
            emitpcodebefore(
                pc, pc->op, rd, (def->op == PC_SUB) ? (UInt8)0x1B : (UInt8)0x1A, base, rm
            );
            break;
        case 1:
            if (def->op == PC_SUB) {
                imm = -imm;
            }
            emitpcodebefore(pc, pc->op, rd, 0x19, base, 0, imm);
            break;
    }
    switch (def->unk2B) {
        case 2:
        case 3:
        case 5:
        case 7:
        case 9:
        case 11:
            b137_func_005015A0(pc, pc->prevPCode);
            DEFPCODE(&pc->prevPCode->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&pc->prevPCode->args[2]) = DEFPCODE(&def->args[2]);
            break;
        case 1:
            b137_func_005015A0(pc, pc->prevPCode);
            DEFPCODE(&pc->prevPCode->args[1]) = DEFPCODE(&def->args[1]);
            break;
    }
    deletepcode(def);
    deletepcode(pc);
    return 1;
}

// 0x5871E0 exth_of_shri: iEXTB/iEXTH of `iSHRI x, k` with k > 8 / k > 16 (bits already clear) -> a copy
static int exth_of_shri(PCode* pc) {
    PCode* def;
    PCode* p;
    SInt32 shift;

    def = DEFPCODE(&pc->args[1]);
    if (!def ||
        (UInt16)def->op == PC_NOP ||
        (UInt16)def->op != PC_ISHRI ||
        def->args[2].kind != 2) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    shift = def->args[2].data.imm.value;
    if (((UInt16)pc->op == PC_IEXTB && shift <= 8) || ((UInt16)pc->op == PC_IEXTH && shift <= 16)) {
        return 0;
    }
    p = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
    DEFPCODE(&p->args[1]) = def;
    deletepcode(pc);
    return 1;
}

// 0x587270 store_of_ext: a byte/halfword store of an extension that dies here -> stores the extension's source
static int store_of_ext(PCode* pc) {
    PCode* def;

    def = DEFPCODE(&pc->args[0]);
    if (!def || (UInt16)def->op == PC_NOP) {
        return 0;
    }
    if ((UInt16)def->op != PC_IEXTB &&
        (UInt16)def->op != PC_IEXTBU &&
        (UInt16)def->op != PC_IEXTH &&
        (UInt16)def->op != PC_IEXTHU) {
        return 0;
    }
    if ((UInt16)(pc->op - PC_ISTH) <= 2 &&
        (UInt16)def->op != PC_IEXTH &&
        (UInt16)def->op != PC_IEXTHU) {
        return 0;
    }
    if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    DEFPCODE(&pc->args[0]) = DEFPCODE(&def->args[1]);
    pc->args[0].data.reg.reg = def->args[1].data.reg.reg;
    pc->args[0].data.reg.effect = def->args[1].data.reg.effect;
    deletepcode(def);
    return 1;
}

// 0x587350 low_mask_width: n when value is 2^n - 1 (n >= 1), else 0
static int low_mask_width(UInt32 value) {
    int n;
    int i;

    if (!(value & 1)) {
        return 0;
    }
    n = 1;
    for (i = 1; i < 32; i++) {
        if ((1 << i) & value) {
            if (n != i) {
                return 0;
            }
            n++;
        }
    }
    return n;
}

#if ARM_BEFORE(126)
static int ibcondi_of_postdec(PCode* pc);
#endif

// 0x587390 shli_of_andi: iSHLI of `iANDI x, 2^n - 1` -> iSHLI x, 32 - n then iSHRI (or a copy) to the wanted position
static int shli_of_andi(PCode* pc) {
    PCode* def;
    int n;
    int k;
    int d;
    PCode* p;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != PC_IANDI) {
        return 0;
    }
    n = low_mask_width(def->args[2].data.imm.value);
    if (n == 0 || n == 32) {
        return 0;
    }
    if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current) ||
        defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    k = 32 - n;
    p = emitpcodebefore(pc, PC_ISHLI, def->args[0].data.reg.reg, def->args[1].data.reg.reg, k);
    DEFPCODE(&p->args[1]) = DEFPCODE(&def->args[1]);
    d = k - pc->args[2].data.imm.value;
    if (d > 0) {
        p = emitpcodebefore(pc, PC_ISHRI, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg, d);
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
    } else if (d < 0) {
        p->args[2].data.imm.value -= d;
        p = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
    } else {
        p = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
    }
    deletepcode(pc);
    return 1;
}

#if ARM_BEFORE(126)
// b114 0x587FF0 (gone by b126): iBCONDI tmp ==/!= 0 where tmp copies n and `iSUBI n, n, 1` comes
// between -> iBCONDI n </>= 0 on the decremented n (`while (n--)` as `while (--n >= 0)`)
static int ibcondi_of_postdec(PCode* pc) {
    PCode* copy;
    PCode* p;
    int reg;
    UInt8 cond;

    if (pc->args[2].data.imm.value != 0) {
        return 0;
    }
    copy = DEFPCODE(&pc->args[0]);
    if (copy->op != PC_ICOPY) {
        return 0;
    }
    reg = copy->args[1].data.reg.reg;
    for (p = copy->nextPCode; p != pc; p = p->nextPCode) {
        if (p->op == PC_ISUBI &&
            p->args[0].data.reg.reg == reg &&
            p->args[1].data.reg.reg == reg &&
            p->args[2].data.imm.value == 1) {
            if (defined_between(p, copy, &copy->args[1])) {
                return 0;
            }
            if (defined_between(pc, p, &copy->args[1])) {
                return 0;
            }
            if (pc->args[1].data.imm.value == COND_EQ) {
                cond = COND_LT;
            } else if (pc->args[1].data.imm.value == COND_NE) {
                cond = COND_GE;
            } else {
                return 0;
            }
            DEFPCODE(&emitpcodebefore(pc, PC_IBCONDI, reg, cond, 0, pc->args[3].data.label.label)
                          ->args[0]) = p;
            deletepcode(pc);
            return 1;
        }
    }
    return 0;
}
#endif

// 0x5874A0 ori_of_andi: iORI x, 0 -> a copy; iORI of `iANDI y, ~2^k` with 2^k (result dying here) -> iORI of y
static int ori_of_andi(PCode* pc) {
    PCode* def;
    PCode* p;

    if (pc->args[2].data.imm.value == 0) {
        p = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
        deletepcode(pc);
        return 1;
    }
    if (!ispowerof2(pc->args[2].data.imm.value)) {
        return 0;
    }
    def = DEFPCODE(&pc->args[1]);
    if (!def || def->op != PC_IANDI || def->args[2].data.imm.value != ~pc->args[2].data.imm.value) {
        return 0;
    }
    if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    DEFPCODE(&pc->args[1]) = DEFPCODE(&def->args[1]);
    pc->args[1].data.reg.reg = def->args[1].data.reg.reg;
    pc->args[1].data.reg.effect = def->args[1].data.reg.effect;
    deletepcode(def);
    return 1;
}

// 0x587570 is_increment_of: is pc an add/sub of an immediate to reg in place (iADDI, iSUBI, add, sub, Thumb add/sub)?
static Boolean is_increment_of(PCode* pc, int reg) {
    switch (pc->op) {
        case PC_IADDI:
        case PC_ISUBI:
            return pc->args[0].data.reg.reg == reg && pc->args[1].data.reg.reg == reg;
        case PC_ADD:
        case PC_SUB:
            return pc->unk2B == 1 &&
                pc->args[0].data.reg.reg == reg &&
                pc->args[1].data.reg.reg == reg;
        case PC_T_ADD:
        case PC_T_SUB:
            return pc->args[0].data.reg.reg == reg && pc->args[1].data.reg.reg == reg;
        case PC_T_ADD_2:
        case PC_T_SUB_2:
            return pc->args[0].data.reg.reg == reg;
    }
    return 0;
}

// 0x587610 sink_increment: pc = mov rd, rs followed by an increment of rs: moves the increment after the next read of rd
static void sink_increment(PCode* pc) {
    PCode* found;
    int rA;
    PCode* p;
    PCodeArg* op;
    PCode* inc;
    int i;
    int rB;
    int count;

    inc = pc->nextPCode;
    rA = pc->args[0].data.reg.reg;
    rB = pc->args[1].data.reg.reg;
    count = 0;
    found = NULL;
    for (p = inc->nextPCode; p; p = p->nextPCode, count++) {
        if (count > 16) {
            break;
        }
        if (p->flags & 1) {
            break;
        }
        if (inc->flags & 0x200) {
            if (p->flags & 0x400) {
                break;
            }
            if ((p->flags & 0x200) && (p->flags & 0x800)) {
                break;
            }
        }
        for (i = 0, op = p->args; i < p->argCount; i++, op++) {
            if (op->kind == 0 && op->arg == 0) {
                if (op->data.reg.reg == rB && (op->data.reg.effect & 3)) {
                    return;
                }
                if (op->data.reg.reg == rA) {
                    if (!(op->data.reg.effect & 1)) {
                        return;
                    }
                    found = p;
                }
            }
        }
        if (found) {
            break;
        }
    }
    if (found) {
        deletepcode(inc);
        insertpcodeafter(found, inc);
    }
}

// 0x587720 sink_increments: runs sink_increment on every move followed by an increment of its source (called once at install)
static void sink_increments(void) {
    PCodeBlock* block;
    PCode* pc;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (!(block->flags & 0x113)) {
            for (pc = block->firstPCode; pc; pc = pc->nextPCode) {
                if ((pc->flags & 0x10) &&
                    pc->nextPCode &&
                    is_increment_of(pc->nextPCode, pc->args[1].data.reg.reg)) {
                    sink_increment(pc);
                }
            }
        }
    }
}

// 0x587780 b_after_cmp0: b<cond> after `cmp rn, #0` -> rn's definer made its S form, the cmp deleted, cond adjusted
static int b_after_cmp0(PCode* pc) {
    PCode* cmp;
    PCode* def;
    UInt8 cond;

    cmp = prev_flag_setter(pc);
    if (!cmp) {
        return 0;
    }
    if (cmp->cond != COND_AL) {
        return 0;
    }
    if (cmp->op != PC_CMP) {
        return 0;
    }
    if (cmp->unk2B != 1) {
        return 0;
    }
    if (cmp->args[1].data.imm.value != 0) {
        return 0;
    }
    cond = cmp0_cond[pc->cond];
    def = DEFPCODE(&cmp->args[0]);
    if (cond == 0xF) {
        return 0;
    }
    if (!(def->flags & PCODE_FLAGS2(fCanSetCC))) {
        return 0;
    }
    if (def->op == PC__MOV && coloring) {
        return 0;
    }
    if (flags_set_between(cmp, def)) {
        return 0;
    }
    if (flags_used_between(cmp, def)) {
        return 0;
    }
    if (flags_used_between(pc, cmp)) {
        return 0;
    }
    if (pc->block->flags & 0x40) {
        return 0;
    }
    def->op += 1;
    def->flags &= ~PCODE_FLAGS2(fCanSetCC);
    def->flags |= 0xA00;
    deletepcode(cmp);
    pc->cond = cond;
    return 1;
}

#if ARM_BEFORE(126)
// b114 0x5884D0 (gone by b126): b<cond> after `cmp x, rd` with rd = `and rd, x, op2` (or x the and's
// register op2) -> `bics rd, rn, op2` in the cmp's place, cond adjusted as for a cmp with 0
static int b_after_cmp_and(PCode* pc) {
    PCode* cmp;
    PCode* def;
    PCode* np;
    UInt8 cond;

    cond = cmp0_cond[pc->cond];
    if (cond == 0xF) {
        return 0;
    }
    cmp = prev_flag_setter(pc);
    if (!cmp) {
        return 0;
    }
    if (cmp->cond != COND_AL) {
        return 0;
    }
    if (cmp->op != PC_CMP) {
        return 0;
    }
    if (cmp->unk2B != 2) {
        return 0;
    }
    def = DEFPCODE(&cmp->args[1]);
    if (def->op != PC_AND) {
        return 0;
    }
    if (!(cmp->unk2B == 2 && cmp->args[0].data.reg.reg == def->args[1].data.reg.reg) &&
        !(def->unk2B == 2 && cmp->args[0].data.reg.reg == def->args[2].data.reg.reg)) {
        return 0;
    }
    if (flags_set_between(cmp, def)) {
        return 0;
    }
    if (flags_used_between(pc, cmp)) {
        return 0;
    }
    if (pc->block->flags & 0x40) {
        return 0;
    }
    if (defined_between(cmp, def, &def->args[1])) {
        return 0;
    }
    switch (def->unk2B) {
        case 1:
            np = emitpcodebefore(
                cmp,
                PC_BICS,
                def->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->unk2B,
                def->args[2].data.imm.value
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&def->args[0]);
            DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
            np->flags = def->flags;
            break;
        case 2:
        case 11:
            np = emitpcodebefore(
                cmp,
                PC_BICS,
                def->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->unk2B,
                def->args[2].data.reg.reg
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&def->args[0]);
            DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&np->args[2]) = DEFPCODE(&def->args[2]);
            np->flags = def->flags;
            break;
        case 3:
        case 5:
        case 7:
        case 9:
            if (defined_between(cmp, def, &def->args[2])) {
                return 0;
            }
            np = emitpcodebefore(
                cmp,
                PC_BICS,
                def->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->unk2B,
                def->args[2].data.reg.reg,
                def->args[3].data.imm.value
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&def->args[0]);
            DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&np->args[2]) = DEFPCODE(&def->args[2]);
            np->flags = def->flags;
            break;
        case 4:
        case 6:
        case 8:
        case 10:
            if (defined_between(cmp, def, &def->args[2])) {
                return 0;
            }
            if (defined_between(cmp, def, &def->args[3])) {
                return 0;
            }
            np = emitpcodebefore(
                cmp,
                PC_BICS,
                def->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->unk2B,
                def->args[2].data.reg.reg,
                def->args[3].data.reg.reg
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&def->args[0]);
            DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&np->args[2]) = DEFPCODE(&def->args[2]);
            DEFPCODE(&np->args[3]) = DEFPCODE(&def->args[3]);
            np->flags = def->flags;
            break;
        default:
            CError_Internal("PeepholePatterns.c", 1325);
            return 0;
    }
    np->flags |= 0xA00;
    deletepcode(cmp);
    pc->cond = cond;
    return 1;
}

// b114 0x588810: the copy that made a Thumb instruction's first register, if it was made by one
static PCode* t_copy_of_first(PCode* pc) {
    PCode* def = DEFPCODE(&pc->args[0]);

    switch ((UInt16)def->op) {
        case PC_T_CPY:
        case PC_T_MOV:
        case PC_T_MOV_3:
        case PC_T_COPYQ_L:
        case PC_T_COPYQ_B:
            return def;
    }
    return NULL;
}

// b114 0x588850 (gone by b126): Thumb b<cond> after `cmp x, rd` with rd = `and rd, rm` (rd a copy of
// x, or x itself, or x = rm) -> `bic rd, rm` (after the copy) in the cmp's place, cond adjusted
static int t_b_after_cmp_and(PCode* pc) {
    PCode* cmp;
    PCode* def;
    PCode* copy;
    PCode* np;
    UInt8 cond;

    copy = NULL;
    cond = cmp0_cond[pc->cond];
    if (cond == 0xF) {
        return 0;
    }
    cmp = prev_flag_setter(pc);
    if (!cmp) {
        return 0;
    }
    if (cmp->op != PC_T_CMP_2) {
        return 0;
    }
    def = DEFPCODE(&cmp->args[1]);
    if (def->op != PC_T_AND) {
        return 0;
    }
    if (cmp->args[0].data.reg.reg != def->args[0].data.reg.reg) {
        copy = t_copy_of_first(def);
        if (!copy || copy->args[1].data.reg.reg != cmp->args[0].data.reg.reg) {
            if (cmp->args[0].data.reg.reg != def->args[1].data.reg.reg) {
                return 0;
            }
        }
    }
    if (flags_set_between(cmp, def)) {
        return 0;
    }
    if (flags_used_between(pc, cmp)) {
        return 0;
    }
    if (pc->block->flags & 0x40) {
        return 0;
    }
    if (defined_between(cmp, def, &def->args[0])) {
        return 0;
    }
    if (copy) {
        if (defined_between(cmp, copy, &copy->args[1])) {
            return 0;
        }
        np = emitpcodebefore(cmp, PC_T_MOV, copy->args[0].data.reg.reg, copy->args[1].data.reg.reg);
        DEFPCODE(&np->args[0]) = DEFPCODE(&copy->args[0]);
        DEFPCODE(&np->args[1]) = DEFPCODE(&copy->args[1]);
        np = emitpcodebefore(cmp, PC_T_BIC, copy->args[0].data.reg.reg, def->args[1].data.reg.reg);
    } else {
        np = emitpcodebefore(cmp, PC_T_BIC, def->args[0].data.reg.reg, def->args[1].data.reg.reg);
    }
    DEFPCODE(&np->args[0]) = DEFPCODE(&def->args[0]);
    DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
    np->flags = def->flags;
    np->flags |= 0xA00;
    deletepcode(cmp);
    pc->cond = cond;
    return 1;
}
#endif

// 0x5878A0 t_b_after_cmp0: Thumb b<cond> after `cmp rn, #0` -> rn's definer marked as setting the codes, the cmp deleted
static int t_b_after_cmp0(PCode* pc) {
    PCode* cmp;
    PCode* def;
    PCode* p;
    UInt8 cond;

    cmp = prev_flag_setter(pc);
    if (!cmp) {
        return 0;
    }
    if (cmp->op != PC_T_CMP) {
        return 0;
    }
    if (cmp->args[1].data.imm.value != 0) {
        return 0;
    }
    cond = cmp0_cond[pc->cond];
    def = DEFPCODE(&cmp->args[0]);
    if (cond == 0xF) {
        return 0;
    }
    if (!(def->flags & 0x200) ||
        (def->flags & 8) ||
        (UInt16)def->op == PC_T_LDA ||
        (UInt16)def->op == PC_T_LDR) {
        return 0;
    }
    if (coloring) {
        if ((UInt16)def->op == PC_T_MOV) {
            return 0;
        }
        for (p = cmp->prevPCode; p != def; p = p->prevPCode) {
            if (p->flags & 6) {
                return 0;
            }
        }
    }
    if (flags_set_between(cmp, def)) {
        return 0;
    }
    if (flags_used_between(cmp, def)) {
        return 0;
    }
    if (flags_used_between(pc, cmp)) {
        return 0;
    }
    if (pc->block->flags & 0x40) {
        return 0;
    }
    def->flags |= 0x800;
    deletepcode(cmp);
    pc->cond = cond;
    return 1;
}

// 0x5879E0 t_and_of_mvn: Thumb and rd, rm with rm = mvn rx -> bic rd, rx
static int t_and_of_mvn(PCode* pc) {
    PCode* def;
    PCode* p;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != PC_T_MVN) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    p = emitpcodebefore(pc, PC_T_BIC, pc->args[0].data.reg.reg, def->args[1].data.reg.reg);
    DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
    deletepcode(pc);
    return 1;
}

// 0x587A50 fold_mov_operand: cmp/cmn/mov/mvn/teq/tst/cpy of a reg defined by a shifted mov -> the shifter operand folded in
static int fold_mov_operand(PCode* pc) {
    PCode* def;
    PCode* np;
    PCode* p;

    if (pc->unk2B != 2) {
        return 0;
    }
    def = DEFPCODE(&pc->args[1]);
    if (def->op != PC_MOV || def->unk2B == 2) {
        if (pc->op == PC_CMP && pc->cond == COND_AL) {
            def = DEFPCODE(&pc->args[0]);
            if (def->op != PC_MOV || def->unk2B == 2) {
                return 0;
            }
            for (p = pc->nextPCode; p; p = p->nextPCode) {
                if (p->block != pc->block || (p->flags & 8)) {
                    p = NULL;
                    break;
                }
                if (p->flags & 0x400) {
                    if (p->op != PC_B) {
                        return 0;
                    }
                    break;
                }
                if (p->flags & 0x200) {
                    return 0;
                }
            }
            if (!p || !swapped_cond[p->cond]) {
                return 0;
            }
            swap_operands(pc, 0, 1);
            p->cond = swapped_cond[p->cond];
        } else {
            return 0;
        }
    }
    if (def->flags & 0x800) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    if (pc->op == PC_CPY) {
        pc->op = PC_MOV;
    }
    switch (def->unk2B) {
        case 1:
            np = emitpcodebefore(
                pc, pc->op, pc->args[0].data.reg.reg, def->unk2B, def->args[1].data.imm.value
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&pc->args[0]);
            np->flags = pc->flags;
            break;
        case 3:
        case 5:
        case 7:
        case 9:
            if (defined_between(pc, def, &def->args[1])) {
                return 0;
            }
            if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current) &&
                def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
                return 0;
            }
            np = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                def->unk2B,
                def->args[1].data.reg.reg,
                def->args[2].data.imm.value
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&pc->args[0]);
            DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
            np->flags = pc->flags;
            break;
        case 4:
        case 6:
        case 8:
        case 10:
            if (defined_between(pc, def, &def->args[1])) {
                return 0;
            }
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current) &&
                (def->args[0].data.reg.reg == def->args[1].data.reg.reg ||
                 def->args[0].data.reg.reg == def->args[2].data.reg.reg)) {
                return 0;
            }
            np = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                def->unk2B,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&pc->args[0]);
            DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&np->args[2]) = DEFPCODE(&def->args[2]);
            np->flags = pc->flags;
            break;
        case 11:
            if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current) &&
                def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
                return 0;
            }
            if (defined_between(pc, def, &def->args[1])) {
                return 0;
            }
            np = emitpcodebefore(
                pc, pc->op, pc->args[0].data.reg.reg, def->unk2B, def->args[1].data.reg.reg
            );
            DEFPCODE(&np->args[0]) = DEFPCODE(&pc->args[0]);
            DEFPCODE(&np->args[1]) = DEFPCODE(&def->args[1]);
            np->flags = pc->flags;
            break;
        default:
            CError_Internal("PeepholePatterns.c", 1683);
            break;
    }
    if (pc->cond != COND_AL) {
        np->cond = pc->cond;
        np->flags |= 0x400;
        np->flags &= ~0x4010;
    }
    deletepcode(pc);
    return 1;
}

// 0x587E40 fold_mov_into_operand2: a data-processing instruction whose register operand 2 is a
// mov (immediate, or a shifted register) takes the mov's shifter operand (the commutative ones
// and rsb/sub, rsc/sbc swap their operands to get it there)
static int fold_mov_into_operand2(PCode* pc) {
    PCode* def;
    PCode* newpc;
    SInt16 reg;

    if (pc->unk2B != 2) {
        return 0;
    }
    def = DEFPCODE(&pc->args[2]);
    if (!def) {
        return 0;
    }
    if (def->op != PC_MOV || def->unk2B == 2) {
        if ((Opcode)pc->op != PC_ADC &&
            (Opcode)pc->op != PC_ADD &&
            (Opcode)pc->op != PC_AND &&
            (Opcode)pc->op != PC_EOR &&
            (Opcode)pc->op != PC_ORR &&
            (Opcode)pc->op != PC_MUL &&
            (Opcode)pc->op != PC_SUB &&
            (Opcode)pc->op != PC_RSB &&
            (Opcode)pc->op != PC_SBC &&
            (Opcode)pc->op != PC_RSC) {
            return 0;
        }
        def = DEFPCODE(&pc->args[1]);
        if (def->op != PC_MOV || def->unk2B == 2) {
            return 0;
        }
        swap_operands(pc, 1, 2);
        if ((Opcode)pc->op == PC_SUB) {
            pc->op = PC_RSB;
        } else if ((Opcode)pc->op == PC_RSB) {
            pc->op = PC_SUB;
        } else if ((Opcode)pc->op == PC_SBC) {
            pc->op = PC_RSC;
        } else if ((Opcode)pc->op == PC_RSC) {
            pc->op = PC_SBC;
        }
    }
    if (def->flags & 0x800) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    switch (def->unk2B) {
        case 1:
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                pc->args[1].data.reg.reg,
                def->unk2B,
                def->args[1].data.imm.value
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[1]);
            newpc->flags = pc->flags;
            break;
        case 3:
        case 5:
        case 7:
        case 9:
            if (defined_between(pc, def, &def->args[1])) {
                return 0;
            }
            reg = def->args[0].data.reg.reg;
            if (bitvectorgetbit(reg, liveness[0].current) && reg == def->args[1].data.reg.reg) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                pc->args[1].data.reg.reg,
                def->unk2B,
                def->args[1].data.reg.reg,
                def->args[2].data.imm.value
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[1]);
            newpc->flags = pc->flags;
            break;
        case 4:
        case 6:
        case 8:
        case 10:
            if (defined_between(pc, def, &def->args[1])) {
                return 0;
            }
            reg = def->args[0].data.reg.reg;
            if (bitvectorgetbit(reg, liveness[0].current) &&
                (reg == def->args[1].data.reg.reg || reg == def->args[2].data.reg.reg)) {
                return 0;
            }
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                pc->args[1].data.reg.reg,
                def->unk2B,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&newpc->args[3]) = DEFPCODE(&def->args[2]);
            newpc->flags = pc->flags;
            break;
        case 11:
            if (defined_between(pc, def, &def->args[1])) {
                return 0;
            }
            reg = def->args[0].data.reg.reg;
            if (bitvectorgetbit(reg, liveness[0].current) && reg == def->args[1].data.reg.reg) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                pc->args[1].data.reg.reg,
                def->unk2B,
                def->args[1].data.reg.reg
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[1]);
            newpc->flags = pc->flags;
            break;
        default:
            CError_Internal("PeepholePatterns.c", 1795);
    }
    deletepcode(pc);
    return 1;
}

// 0x5881E0 fold_shift_into_index: ldr/ldrb/str/strb [rn, +/-rm] whose rm is a mov by an
// immediate shift takes the shift into the address mode ([rn, +/-rx, shift #n]; for + either
// register may be the shifted one)
static int fold_shift_into_index(PCode* pc) {
    PCode* def;
    PCode* newpc;
    UInt8 mode;

    if (pc->unk2B != 0xD && pc->unk2B != 0xE) {
        return 0;
    }
    def = DEFPCODE(&pc->args[2]);
    if (!IS_MOV_SHIFT_IMM(def)) {
        if (pc->unk2B == 0xD) {
            def = DEFPCODE(&pc->args[1]);
            if (!IS_MOV_SHIFT_IMM(def)) {
                return 0;
            }
            swap_operands(pc, 1, 2);
        } else {
            return 0;
        }
    }
    if (!IS_MOV_SHIFT_IMM(def)) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    switch (def->unk2B) {
        case 3:
            mode = (pc->unk2B == 0xD) ? (UInt8)0xF : (UInt8)0x10;
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                mode,
                pc->args[1].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.imm.value
            );
            break;
        case 5:
            mode = (pc->unk2B == 0xD) ? (UInt8)0x11 : (UInt8)0x12;
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                mode,
                pc->args[1].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.imm.value
            );
            break;
        case 7:
            mode = (pc->unk2B == 0xD) ? (UInt8)0x13 : (UInt8)0x14;
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                mode,
                pc->args[1].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.imm.value
            );
            break;
        case 9:
            mode = (pc->unk2B == 0xD) ? (UInt8)0x15 : (UInt8)0x16;
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                mode,
                pc->args[1].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.imm.value
            );
            break;
        default:
            CError_Internal("PeepholePatterns.c", 1875);
    }
    DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[1]);
    DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[1]);
    b137_func_005015A0(pc, newpc);
    deletepcode(pc);
    return 1;
}

// 0x588410 fold_add_into_address: ldr/ldrb/str/strb [rn, #0] whose rn is an add or sub (of an
// immediate, a register or a shifted register) addresses through the add's operands instead; when
// the add's first operand is changed in between by an add to itself, that add moves after pc
static int fold_add_into_address(PCode* pc) {
    PCode* def;
    PCode* p;
    PCode* newpc;
    SInt32 imm;
    int reg;
    Boolean isadd;

    if (pc->unk2B != 0xC || pc->args[2].kind != 2 || pc->args[2].data.imm.value != 0) {
        return 0;
    }
    def = DEFPCODE(&pc->args[1]);
    if ((Opcode)def->op != PC_ADD && (Opcode)def->op != PC_SUB) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (pc->args[0].data.reg.reg != pc->args[1].data.reg.reg &&
        bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        for (p = pc->prevPCode; p != def; p = p->prevPCode) {
            if (p->op == PC_ADD &&
                p->args[1].data.reg.reg == def->args[1].data.reg.reg &&
                p->args[0].data.reg.reg == p->args[1].data.reg.reg &&
                p->unk2B == 1) {
                if (defined_between(pc, p, &p->args[0])) {
                    return 0;
                }
                if (used_between(pc, p, &p->args[0])) {
                    return 0;
                }
                if (defined_between(p, def, &def->args[1])) {
                    return 0;
                }
                deletepcode(p);
                insertpcodeafter(pc, p);
                break;
            }
        }
        if (p == def) {
            return 0;
        }
    }
    isadd = (def->op == PC_ADD) ? 1 : 0;
    reg = def->args[1].data.reg.reg;
    if (def->unk2B == 1) {
        imm = def->args[2].data.imm.value;
    }
    switch (def->unk2B) {
        case 1:
            if (def->args[2].data.imm.value < -4095 || def->args[2].data.imm.value > 4095) {
                return 0;
            }
            if (!isadd) {
                imm = -imm;
            }
            newpc = emitpcodebefore(pc, pc->op, pc->args[0].data.reg.reg, 0xC, reg, 0, imm);
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            break;
        case 2:
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                isadd ? (UInt8)0xD : (UInt8)0xE,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[2]);
            break;
        case 3:
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                isadd ? (UInt8)0xF : (UInt8)0x10,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg,
                def->args[3].data.imm.value
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[2]);
            break;
        case 5:
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                isadd ? (UInt8)0x11 : (UInt8)0x12,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg,
                def->args[3].data.imm.value
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[2]);
            break;
        case 7:
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                isadd ? (UInt8)0x13 : (UInt8)0x14,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg,
                def->args[3].data.imm.value
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[2]);
            break;
        case 9:
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                isadd ? (UInt8)0x15 : (UInt8)0x16,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg,
                def->args[3].data.imm.value
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[2]);
            break;
        default:
            return 0;
    }
    b137_func_005015A0(pc, newpc);
    deletepcode(pc);
    return 1;
}

// 0x588830 fold_add_into_address_h: the same for ldrh/ldrsb/ldrsh/strh [rn, #0] (an immediate
// within +/-255 or a register only)
static int fold_add_into_address_h(PCode* pc) {
    PCode* def;
    PCode* newpc;
    SInt32 imm;
    UInt8 mode;

    if (pc->unk2B != 0xC || pc->args[2].kind != 2 || pc->args[2].data.imm.value != 0) {
        return 0;
    }
    def = DEFPCODE(&pc->args[1]);
    if ((Opcode)def->op != PC_ADD && (Opcode)def->op != PC_SUB) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (pc->args[0].data.reg.reg != pc->args[1].data.reg.reg &&
        bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    switch (def->unk2B) {
        case 1:
            imm = def->args[2].data.imm.value;
            if (imm < -255 || imm > 255) {
                return 0;
            }
            if (def->op != PC_ADD) {
                imm = -imm;
            }
            newpc = emitpcodebefore(
                pc, pc->op, pc->args[0].data.reg.reg, 0xC, def->args[1].data.reg.reg, 0, imm
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            break;
        case 2:
            if (defined_between(pc, def, &def->args[2])) {
                return 0;
            }
            mode = (def->op == PC_ADD) ? (UInt8)0xD : (UInt8)0xE;
            newpc = emitpcodebefore(
                pc,
                pc->op,
                pc->args[0].data.reg.reg,
                mode,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[2]);
            break;
        default:
            return 0;
    }
    b137_func_005015A0(pc, newpc);
    deletepcode(pc);
    return 1;
}

// 0x5889D0 thumb_fold_add_into_address: a Thumb load or store [rm, #0] whose rm is a dead
// add rd, rm, rn becomes the [rm, rn] form
static int thumb_fold_add_into_address(PCode* pc) {
    PCode* def;
    PCode* newpc;

    if (pc->args[2].data.imm.value != 0) {
        return 0;
    }
    def = DEFPCODE(&pc->args[1]);
    if (def->op != PC_T_ADD_3) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[2])) {
        return 0;
    }
    switch (pc->op) {
        case PC_T_LDR_4:
            newpc = emitpcodebefore(
                pc,
                PC_T_LDR_6,
                pc->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            break;
        case PC_T_STR:
            newpc = emitpcodebefore(
                pc,
                PC_T_STR_3,
                pc->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            break;
        case PC_T_LDRB:
            newpc = emitpcodebefore(
                pc,
                PC_T_LDRB_3,
                pc->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            break;
        case PC_T_STRB:
            newpc = emitpcodebefore(
                pc,
                PC_T_STRB_3,
                pc->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            break;
        case PC_T_LDRH:
            newpc = emitpcodebefore(
                pc,
                PC_T_LDRH_3,
                pc->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            break;
        case PC_T_STRH:
            newpc = emitpcodebefore(
                pc,
                PC_T_STRH_3,
                pc->args[0].data.reg.reg,
                def->args[1].data.reg.reg,
                def->args[2].data.reg.reg
            );
            break;
        default:
            CError_Internal("PeepholePatterns.c", 2157);
    }
    DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[1]);
    DEFPCODE(&newpc->args[2]) = DEFPCODE(&def->args[2]);
    b137_func_005015A0(pc, newpc);
    deletepcode(pc);
    return 1;
}

// 0x588BB0 thumb_fold_addi_into_offset: a Thumb load or store [rm, #0] whose rm is a dead
// add rm, #n takes n as its offset when it fits (words: n/4 < 32, halves: n/2 < 32, bytes: n < 32)
static int thumb_fold_addi_into_offset(PCode* pc) {
    PCode* def;
    PCode* newpc;
    SInt32 imm;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != PC_T_ADD_2) {
        return 0;
    }
    if (def->args[1].data.imm.value == 0) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[0])) {
        return 0;
    }
    switch (pc->op) {
        case PC_T_LDR_4:
            if (pc->args[2].kind != 2 || pc->args[2].data.imm.value != 0) {
                return 0;
            }
            imm = def->args[1].data.imm.value;
            if ((imm >> 2) & ~0x1F) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc, PC_T_LDR_4, pc->args[0].data.reg.reg, def->args[0].data.reg.reg, 0, imm
            );
            break;
        case PC_T_STR:
            if (pc->args[2].kind != 2 || pc->args[2].data.imm.value != 0) {
                return 0;
            }
            imm = def->args[1].data.imm.value;
            if ((imm >> 2) & ~0x1F) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc, PC_T_STR, pc->args[0].data.reg.reg, def->args[0].data.reg.reg, 0, imm
            );
            break;
        case PC_T_LDRB:
            if (pc->args[2].data.imm.value != 0) {
                return 0;
            }
            imm = def->args[1].data.imm.value;
            if (imm & ~0x1F) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc, PC_T_LDRB, pc->args[0].data.reg.reg, def->args[0].data.reg.reg, imm
            );
            break;
        case PC_T_STRB:
            if (pc->args[2].data.imm.value != 0) {
                return 0;
            }
            imm = def->args[1].data.imm.value;
            if (imm & ~0x1F) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc, PC_T_STRB, pc->args[0].data.reg.reg, def->args[0].data.reg.reg, imm
            );
            break;
        case PC_T_LDRH:
            if (pc->args[2].data.imm.value != 0) {
                return 0;
            }
            imm = def->args[1].data.imm.value;
            if ((imm >> 1) & ~0x1F) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc, PC_T_LDRH, pc->args[0].data.reg.reg, def->args[0].data.reg.reg, imm
            );
            break;
        case PC_T_STRH:
            if (pc->args[2].data.imm.value != 0) {
                return 0;
            }
            imm = def->args[1].data.imm.value;
            if ((imm >> 1) & ~0x1F) {
                return 0;
            }
            newpc = emitpcodebefore(
                pc, PC_T_STRH, pc->args[0].data.reg.reg, def->args[0].data.reg.reg, imm
            );
            break;
        default:
            CError_Internal("PeepholePatterns.c", 2241);
    }
    DEFPCODE(&newpc->args[1]) = DEFPCODE(&def->args[0]);
    b137_func_005015A0(pc, newpc);
    deletepcode(pc);
    deletepcode(def);
    return 1;
}

// 0x588E60 and_to_tst: an and/eor (or ands/eors) that sets the condition codes and whose result
// is dead becomes a tst/teq of the same operands
static int and_to_tst(PCode* pc) {
    int iseor;
    SInt16 op;
    PCode* newpc;

    iseor = ((Opcode)pc->op == PC_EOR || (Opcode)pc->op == PC_EORS);
    op = iseor ? PC_TEQ : PC_TST;
    if (!(pc->flags & 0x800)) {
        return 0;
    }
    if (bitvectorgetbit(pc->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    switch (pc->unk2B) {
        case 1:
            newpc =
                emitpcodebefore(pc, op, pc->args[1].data.reg.reg, 1, pc->args[2].data.imm.value);
            DEFPCODE(&newpc->args[0]) = DEFPCODE(&pc->args[1]);
            newpc->flags |= (SInt32)(pc->flags & 0x188E0);
            newpc->flags |= 0x800;
            break;
        case 2:
        case 11:
            newpc = emitpcodebefore(
                pc, op, pc->args[1].data.reg.reg, pc->unk2B, pc->args[2].data.reg.reg
            );
            DEFPCODE(&newpc->args[0]) = DEFPCODE(&pc->args[1]);
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[2]);
            newpc->flags |= 0x800;
            break;
        case 3:
        case 5:
        case 7:
        case 9:
            newpc = emitpcodebefore(
                pc,
                op,
                pc->args[1].data.reg.reg,
                pc->unk2B,
                pc->args[2].data.reg.reg,
                pc->args[3].data.imm.value
            );
            DEFPCODE(&newpc->args[0]) = DEFPCODE(&pc->args[1]);
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[2]);
            newpc->flags |= 0x800;
            break;
        case 4:
        case 6:
        case 8:
        case 10:
            newpc = emitpcodebefore(
                pc,
                op,
                pc->args[1].data.reg.reg,
                pc->unk2B,
                pc->args[2].data.reg.reg,
                pc->args[3].data.reg.reg
            );
            DEFPCODE(&newpc->args[0]) = DEFPCODE(&pc->args[1]);
            DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[2]);
            DEFPCODE(&newpc->args[2]) = DEFPCODE(&pc->args[3]);
            newpc->flags |= 0x800;
            break;
        default:
            CError_Internal("PeepholePatterns.c", 2297);
    }
    deletepcode(pc);
    return 1;
}

// 0x589000 thumb_and_to_tst: a Thumb and that sets the condition codes and whose result is dead
// becomes a tst
static int thumb_and_to_tst(PCode* pc) {
    PCode* newpc;

    if (!(pc->flags & 0x800)) {
        return 0;
    }
    if (bitvectorgetbit(pc->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    newpc = emitpcodebefore(pc, PC_T_TST, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
    DEFPCODE(&newpc->args[0]) = DEFPCODE(&pc->args[0]);
    DEFPCODE(&newpc->args[1]) = DEFPCODE(&pc->args[1]);
    newpc->flags |= 0x800;
    deletepcode(pc);
    return 1;
}

// 0x589070 lmul_of_extensions: a 64-bit multiply of two 32-bit values both sign (or both zero)
// extended by lEXTW (lEXTWU) becomes an lMUL32, signed or not
static int lmul_of_extensions(PCode* pc) {
    PCode* def1;
    PCode* newpc;
    PCode* def2;
    PCodeArg* a;
    PCodeArg* b;
    PCodeArg* tmp;

    def1 = DEFPCODE(&pc->args[2]);
    if (def1 != DEFPCODE(&pc->args[3])) {
        return 0;
    }
    if ((Opcode)def1->op != PC_LEXTW && (Opcode)def1->op != PC_LEXTWU) {
        return 0;
    }
    def2 = DEFPCODE(&pc->args[4]);
    if (def2 != DEFPCODE(&pc->args[5])) {
        return 0;
    }
    if ((Opcode)def2->op != (Opcode)def1->op) {
        return 0;
    }
    a = &def1->args[2];
    b = &def2->args[2];
    if (defined_between(pc, def1, a) || defined_between(pc, def2, b)) {
        return 0;
    }
    if (a->data.reg.reg == pc->args[0].data.reg.reg ||
        a->data.reg.reg == pc->args[1].data.reg.reg) {
        if (a->data.reg.reg == b->data.reg.reg) {
            return 0;
        }
        tmp = a;
        a = b;
        b = tmp;
    }
    newpc = emitpcodebefore(
        pc,
        PC_LMUL32,
        pc->args[0].data.reg.reg,
        pc->args[1].data.reg.reg,
        a->data.reg.reg,
        b->data.reg.reg
    );
    newpc->flags |= (SInt32)(pc->flags & 0x188E0);
    DEFPCODE(&newpc->args[2]) = DEFPCODE(a);
    DEFPCODE(&newpc->args[3]) = DEFPCODE(b);
    deletepcode(pc);
    if (def1->op == PC_LEXTW) {
        newpc->flags |= PCODE_FLAGS2(fSignedMul);
    } else {
        newpc->flags &= ~PCODE_FLAGS2(fSignedMul);
    }
    return 1;
}

// 0x5891B0 shifted_halfword: is operand i+1's shift (lsr/asr #16 or #24) undoing a mov lsl by the
// same amount that defines operand i? Returns that mov (else NULL), *issigned: asr, *ishalf: by 16
static PCode* shifted_halfword(PCode* pc, int i, int* issigned, Boolean* ishalf) {
    SInt32 shift;
    PCode* def;

    if (pc->unk2B != 7 && pc->unk2B != 5) {
        return NULL;
    }
    shift = pc->args[i + 1].data.imm.value;
    if (shift != 24 && shift != 16) {
        return NULL;
    }
    if (shift == 16) {
        *ishalf = 1;
    } else {
        *ishalf = 0;
    }
    def = DEFPCODE(&pc->args[i]);
    if (def->op == PC_MOV && def->unk2B == 3 && def->args[2].data.imm.value == shift) {
        if (pc->unk2B == 7) {
            *issigned = 1;
        } else {
            *issigned = 0;
        }
        return def;
    }
    return NULL;
}

// 0x589250 fold_mul_into_add: an add whose operand 1 or 2 is a dead multiply (mulop, e.g. mul or
// smulbb) becomes the multiply-accumulate (macop, e.g. mla or smlabb); with fromshift, operand 2
// may instead be a halfword sign-extended by a mov lsl/asr pair (signed must be the extension's);
// with checkdst, the multiply's first source must not be the destination (swapped if it can be)
static int fold_mul_into_add(
    PCode* pc, SInt16 mulop, SInt16 macop, int checkdst, int fromshift, int issigned
) {
    PCode* defs[2];
    int sign;
    Boolean half;
    PCode* d;
    int i;
    PCodeArg* a;
    PCodeArg* other;
    PCodeArg* ops1;
    PCode* p;
    PCodeArg* dst;
    PCodeArg* b;
    PCodeArg* tmp;
    PCode* newpc;

    if (pc->cond != COND_AL) {
        return 0;
    }
    if (fromshift && (d = shifted_halfword(pc, 2, &sign, &half)) && sign == issigned) {
        defs[1] = DEFPCODE(&d->args[1]);
        ops1 = &d->args[1];
        if (defined_between(pc, d, ops1)) {
            return 0;
        }
    } else {
        if (pc->unk2B != 2) {
            return 0;
        }
        defs[1] = DEFPCODE(&pc->args[2]);
        ops1 = &pc->args[2];
    }
    defs[0] = DEFPCODE(&pc->args[1]);
    for (i = 0; i < 2; i++) {
        p = defs[i];
        if (!p || p->op != mulop || p->cond != COND_AL) {
            continue;
        }
        if (DEFPCODE(&pc->args[1]) == p) {
            other = ops1;
        } else {
            other = &pc->args[1];
        }
        a = &p->args[1];
        b = &p->args[2];
        dst = &p->args[0];
        if (defined_between(pc, p, a)) {
            continue;
        }
        if (defined_between(pc, p, b)) {
            continue;
        }
        if (defined_between(pc, p, dst)) {
            continue;
        }
        if (used_between(pc, p, dst)) {
            continue;
        }
        if (bitvectorgetbit(dst->data.reg.reg, liveness[dst->arg].current)) {
            continue;
        }
        if (checkdst && a->data.reg.reg == pc->args[0].data.reg.reg) {
            if (a->data.reg.reg == b->data.reg.reg) {
                continue;
            }
            tmp = a;
            a = b;
            b = tmp;
        }
        newpc = emitpcodebefore(
            pc,
            macop,
            pc->args[0].data.reg.reg,
            a->data.reg.reg,
            b->data.reg.reg,
            other->data.reg.reg
        );
        newpc->flags |= (SInt32)(pc->flags & 0x188E0);
        DEFPCODE(&newpc->args[1]) = DEFPCODE(a);
        DEFPCODE(&newpc->args[2]) = DEFPCODE(b);
        DEFPCODE(&newpc->args[3]) = DEFPCODE(other);
        deletepcode(pc);
        if (dst->data.reg.reg == a->data.reg.reg || dst->data.reg.reg == b->data.reg.reg) {
            deletepcode(p);
        }
        return 1;
    }
    return 0;
}

// 0x589510 fold_lmul32_into_ladd: a 64-bit add with a dead lMUL32 as one operand becomes copies
// of the other operand into the destination and an lMLA (signed as the lMUL32)
static int fold_lmul32_into_ladd(PCode* pc) {
    PCode* defs[2];
    PCodeArg* otherlo;
    int i;
    PCodeArg* otherhi;
    PCodeArg* a;
    PCodeArg* b;
    PCode* p;
    PCodeArg* dlo;
    PCodeArg* dhi;
    PCodeArg* tmp;
    PCode* newpc;

    defs[0] = (DEFPCODE(&pc->args[2]) == DEFPCODE(&pc->args[3])) ? DEFPCODE(&pc->args[2]) : NULL;
    defs[1] = (DEFPCODE(&pc->args[4]) == DEFPCODE(&pc->args[5])) ? DEFPCODE(&pc->args[4]) : NULL;
    for (i = 0; i < 2; i++) {
        p = defs[i];
        if (!p || p->op != PC_LMUL32) {
            continue;
        }
        if (DEFPCODE(&pc->args[2]) == p) {
            otherlo = &pc->args[4];
            otherhi = &pc->args[5];
        } else {
            otherlo = &pc->args[2];
            otherhi = &pc->args[3];
        }
        a = &p->args[2];
        b = &p->args[3];
        dlo = &p->args[0];
        dhi = &p->args[1];
        if (defined_between(pc, p, a)) {
            continue;
        }
        if (defined_between(pc, p, b)) {
            continue;
        }
        if (defined_between(pc, p, dlo)) {
            continue;
        }
        if (used_between(pc, p, dlo)) {
            continue;
        }
        if (defined_between(pc, p, dhi)) {
            continue;
        }
        if (used_between(pc, p, dhi)) {
            continue;
        }
        if (bitvectorgetbit(dlo->data.reg.reg, liveness[dlo->arg].current)) {
            continue;
        }
        if (bitvectorgetbit(dhi->data.reg.reg, liveness[dhi->arg].current)) {
            continue;
        }
        if (a->data.reg.reg == pc->args[0].data.reg.reg ||
            a->data.reg.reg == pc->args[1].data.reg.reg) {
            if (a->data.reg.reg == b->data.reg.reg) {
                continue;
            }
            tmp = a;
            a = b;
            b = tmp;
        }
        newpc = emitpcodebefore(pc, PC_ICOPY, pc->args[0].data.reg.reg, otherlo->data.reg.reg);
        newpc->flags |= (SInt32)(pc->flags & 0x188E0);
        DEFPCODE(&newpc->args[1]) = DEFPCODE(otherlo);
        newpc = emitpcodebefore(pc, PC_ICOPY, pc->args[1].data.reg.reg, otherhi->data.reg.reg);
        newpc->flags |= (SInt32)(pc->flags & 0x188E0);
        DEFPCODE(&newpc->args[1]) = DEFPCODE(otherhi);
        newpc = emitpcodebefore(
            pc,
            PC_LMLA,
            pc->args[0].data.reg.reg,
            pc->args[1].data.reg.reg,
            a->data.reg.reg,
            b->data.reg.reg
        );
        newpc->flags |= (SInt32)(pc->flags & 0x188E0);
        DEFPCODE(&newpc->args[2]) = DEFPCODE(a);
        DEFPCODE(&newpc->args[3]) = DEFPCODE(b);
        if (p->flags & PCODE_FLAGS2(fSignedMul)) {
            newpc->flags |= PCODE_FLAGS2(fSignedMul);
        } else {
            newpc->flags &= ~PCODE_FLAGS2(fSignedMul);
        }
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x5897C0 thumb_str_add4_to_stmia: before register coloring, str rx, [rn, #0] then (later)
// add rn, rn, #4 with nothing using or setting rn in between becomes stmia rn!, {rx}
static int thumb_str_add4_to_stmia(PCode* pc) {
    PCode* p;
    PCode* newpc;
    PCodeArg* base;

    if (coloring) {
        return 0;
    }
    if ((Opcode)pc->op == PC_T_ADD && pc->args[0].data.reg.reg != pc->args[1].data.reg.reg) {
        return 0;
    }
    if ((Opcode)pc->op == PC_T_ADD) {
        if (pc->args[2].data.imm.value != 4) {
            return 0;
        }
    } else if (pc->args[1].data.imm.value != 4) {
        return 0;
    }
    for (p = pc->prevPCode; p; p = p->prevPCode) {
        if (p->op == PC_T_STR) {
            break;
        }
    }
    if (!p) {
        return 0;
    }
    if (p->args[1].data.reg.reg != pc->args[0].data.reg.reg) {
        return 0;
    }
    if (p->args[2].data.imm.value != 0) {
        return 0;
    }
    base = &pc->args[0];
    if (used_between(pc, p, base) || defined_between(pc, p, base)) {
        return 0;
    }
    newpc = emitpcodebefore(p, PC_T_STMIA, p->args[1].data.reg.reg, 1 << p->args[0].data.reg.reg);
    newpc->flags |= (SInt32)(p->flags & 0x188E0);
    DEFPCODE(&newpc->args[1]) = DEFPCODE(&p->args[1]);
    deletepcode(p);
    deletepcode(pc);
    return 1;
}

// 0x5898F0 add_mul_to_mla: add of a mul -> mla (the 4th argument only before ARMv6)
static int add_mul_to_mla(PCode* pc) {
    return fold_mul_into_add(pc, PC_MUL, PC_MLA, !(PROCESSOR_FLAGS & 0x8000000), 0, 0);
}

// 0x589920 add_smulbb_to_smlabb: add of a smulbb -> smlabb
static int add_smulbb_to_smlabb(PCode* pc) {
    return fold_mul_into_add(pc, PC_SMULBB, PC_SMLABB, 0, 1, 1);
}

// 0x589940 add_mul_to_smlabb: add of a mul -> smlabb
static int add_mul_to_smlabb(PCode* pc) {
    return fold_mul_into_add(pc, PC_MUL, PC_SMLABB, 0, 1, 1);
}

// 0x589960 merge_shift_amounts: def shifts by an immediate, pc shifts def's result (operand
// idx+1, amount at idx+2) the same way: pc shifts def's source by the sum and def goes
static int merge_shift_amounts(PCode* def, PCode* pc, int idx) {
    SInt32 amount;

    amount = def->args[2].data.imm.value + pc->args[idx + 2].data.imm.value;
    if (amount >= 32) {
        return 0;
    }
    if (def->flags & 0x800) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (used_between(pc, def, &pc->args[idx + 1])) {
        return 0;
    }
    if (pc->args[0].data.reg.reg != pc->args[idx + 1].data.reg.reg &&
        bitvectorgetbit(pc->args[idx + 1].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    pc->args[idx + 2].data.imm.value = amount;
    pc->args[idx + 1].data.reg.reg = def->args[1].data.reg.reg;
    DEFPCODE(&pc->args[idx + 1]) = DEFPCODE(&def->args[1]);
    deletepcode(def);
    return 1;
}

// 0x589A60 t_shift_of_shift: Thumb shift of the same shift by an immediate -> one shift
static int t_shift_of_shift(PCode* pc) {
    PCode* def;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != pc->op) {
        return 0;
    }
    return merge_shift_amounts(def, pc, 0);
}

// 0x589A90 shifted_operand_of_mov_shift: operand idx+1 of pc, shifted by an immediate (lsl, lsr,
// asr), comes from a mov shifted the same way: one shift by the sum
static int shifted_operand_of_mov_shift(PCode* pc, int idx) {
    PCode* def;

    switch (pc->unk2B) {
        case 3:
        case 5:
        case 7:
            def = DEFPCODE(&pc->args[idx + 1]);
            if (def->op != PC_MOV) {
                return 0;
            }
            if (def->unk2B != pc->unk2B) {
                return 0;
            }
            if (pc->cond != 14 || def->cond != 14) {
                return 0;
            }
            if (pc->argCount > idx + 1 &&
                pc->args[idx + 1].kind == 0 &&
                pc->args[idx + 1].data.reg.reg == pc->args[idx].data.reg.reg) {
                return 0;
            }
            return merge_shift_amounts(def, pc, idx);
    }
    return 0;
}

// 0x589B40 mov_shift_of_mov_shift: the one-source data processing (cmp, mov, ...): operand 1
static int mov_shift_of_mov_shift(PCode* pc) {
    return shifted_operand_of_mov_shift(pc, 0);
}

// 0x589B50 op_shift_of_mov_shift: the two-source data processing (add, sub, ...): operand 2
static int op_shift_of_mov_shift(PCode* pc) {
    return shifted_operand_of_mov_shift(pc, 1);
}

// 0x589B60 t_lsl_of_shr_of_lsl: Thumb lsl #a of (asr/lsr #b of lsl #b), a < b: the lsl goes,
// pc becomes the asr/lsr by b - a of the first lsl's result
static int t_lsl_of_shr_of_lsl(PCode* pc) {
    PCode* def;
    PCode* def2;
    SInt32 a;
    SInt32 b;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != (SInt16)PC_T_ASR && def->op != (SInt16)PC_T_LSR) {
        return 0;
    }
    def2 = DEFPCODE(&def->args[1]);
    if (def2->op != PC_T_LSL) {
        return 0;
    }
    a = pc->args[2].data.imm.value;
    b = def->args[2].data.imm.value;
    if (a >= b || a + b >= 32) {
        return 0;
    }
    if (def2->args[2].data.imm.value != b) {
        return 0;
    }
    if (def->flags & 0x800) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (pc->args[0].data.reg.reg != def->args[0].data.reg.reg &&
        bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    pc->op = def->op;
    pc->args[1].data.reg.reg = def->args[1].data.reg.reg;
    DEFPCODE(&pc->args[1]) = DEFPCODE(&def->args[1]);
    pc->args[2].data.imm.value = b - a;
    deletepcode(def);
    return 1;
}

// 0x589C70 lsl_operand_of_shr_of_lsl: operand idx+1 of pc, lsl #a, is a mov lsr/asr #b of a
// mov lsl #b, a < b: pc takes the lsl's result shifted lsr/asr by b - a
static int lsl_operand_of_shr_of_lsl(PCode* pc, int idx) {
    PCode* def;
    PCode* def2;
    SInt32 a;
    SInt32 b;

    def = DEFPCODE(&pc->args[idx + 1]);
    if (def->op != PC_MOV) {
        return 0;
    }
    if (def->unk2B != 5 && def->unk2B != 7) {
        return 0;
    }
    def2 = DEFPCODE(&def->args[1]);
    if (def2->op != PC_MOV) {
        return 0;
    }
    if (def2->unk2B != 3) {
        return 0;
    }
    a = pc->args[idx + 2].data.imm.value;
    b = def->args[2].data.imm.value;
    if (a >= b || a + b >= 32) {
        return 0;
    }
    if (def2->args[2].data.imm.value != b) {
        return 0;
    }
    if (def->flags & 0x800) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (idx != 0 && def->args[0].data.reg.reg == pc->args[idx].data.reg.reg) {
        return 0;
    }
    if (pc->args[0].data.reg.reg != def->args[0].data.reg.reg &&
        bitvectorgetbit(def->args[0].data.reg.reg, liveness[0].current)) {
        return 0;
    }
    pc->unk2B = def->unk2B;
    pc->args[idx + 1].data.reg.reg = def->args[1].data.reg.reg;
    DEFPCODE(&pc->args[idx + 1]) = DEFPCODE(&def->args[1]);
    pc->args[idx + 2].data.imm.value = b - a;
    deletepcode(def);
    return 1;
}

// 0x589E40 t_shr_of_lsl_of_shr: Thumb asr/lsr #a of (lsl #a of asr/lsr #b), b < a: the first
// shift goes, the lsl shifts its source by a - b
static int t_shr_of_lsl_of_shr(PCode* pc) {
    PCode* def;
    PCode* def2;
    SInt32 a;
    SInt32 b;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != PC_T_LSL) {
        return 0;
    }
    a = pc->args[2].data.imm.value;
    if (def->args[2].data.imm.value != a) {
        return 0;
    }
    def2 = DEFPCODE(&def->args[1]);
    if (def2->op != (SInt16)PC_T_ASR && def2->op != (SInt16)PC_T_LSR) {
        return 0;
    }
    b = def2->args[2].data.imm.value;
    if (b >= a || b + a >= 32) {
        return 0;
    }
    if (def2->flags & 0x800) {
        return 0;
    }
    if (defined_between(def, def2, &def2->args[1])) {
        return 0;
    }
    if (used_between(def, def2, &def2->args[0])) {
        return 0;
    }
    if (def2->args[0].data.reg.reg != def->args[0].data.reg.reg) {
        if (used_between(pc, def, &def2->args[0])) {
            return 0;
        }
        if (def2->args[0].data.reg.reg != pc->args[0].data.reg.reg &&
            bitvectorgetbit(def2->args[0].data.reg.reg, liveness[0].current)) {
            return 0;
        }
    }
    def->args[1].data.reg.reg = def2->args[1].data.reg.reg;
    DEFPCODE(&def->args[1]) = DEFPCODE(&def2->args[1]);
    def->args[2].data.imm.value = a - b;
    deletepcode(def2);
    return 1;
}

// 0x589FA0 shr_operand_of_lsl_of_shr: operand idx+1 of pc, lsr/asr #a, is a mov lsl #a of a
// mov lsr/asr #b, b < a: the first mov goes, the lsl one shifts its source by a - b
static int shr_operand_of_lsl_of_shr(PCode* pc, int idx) {
    PCode* def;
    PCode* def2;
    SInt32 a;
    SInt32 b;

    def = DEFPCODE(&pc->args[idx + 1]);
    if (def->op != PC_MOV || def->unk2B != 3) {
        return 0;
    }
    a = pc->args[idx + 2].data.imm.value;
    if (def->args[2].data.imm.value != a) {
        return 0;
    }
    def2 = DEFPCODE(&def->args[1]);
    if (def2->op != PC_MOV) {
        return 0;
    }
    if (def2->unk2B != 7 && def2->unk2B != 5) {
        return 0;
    }
    b = def2->args[2].data.imm.value;
    if (b >= a || b + a >= 32) {
        return 0;
    }
    if (def2->flags & 0x800) {
        return 0;
    }
    if (defined_between(def, def2, &def2->args[1])) {
        return 0;
    }
    if (used_between(def, def2, &def2->args[0])) {
        return 0;
    }
    if (def2->args[0].data.reg.reg != def->args[0].data.reg.reg) {
        if (used_between(pc, def, &def2->args[0])) {
            return 0;
        }
        if (idx != 0 && def2->args[0].data.reg.reg == pc->args[idx].data.reg.reg) {
            return 0;
        }
        if (def2->args[0].data.reg.reg != pc->args[0].data.reg.reg &&
            bitvectorgetbit(def2->args[0].data.reg.reg, liveness[0].current)) {
            return 0;
        }
    }
    def->args[1].data.reg.reg = def2->args[1].data.reg.reg;
    DEFPCODE(&def->args[1]) = DEFPCODE(&def2->args[1]);
    def->args[2].data.imm.value = a - b;
    deletepcode(def2);
    return 1;
}

// 0x58A170 shift_pair_operand: by pc's shift: lsl -> 0x589C70, lsr/asr -> 0x589FA0
// (0x58A1A0, listed as a function, is this switch's `return 0` tail: the jump table's
// lsl-by-register / lsr-by-register entries and the default jump there)
static int shift_pair_operand(PCode* pc, int idx) {
    switch (pc->unk2B) {
        case 3:
            return lsl_operand_of_shr_of_lsl(pc, idx);
        case 5:
        case 7:
            return shr_operand_of_lsl_of_shr(pc, idx);
    }
    return 0;
}

// 0x58A1B0 mov_shift_pair: the one-source data processing: operand 1
static int mov_shift_pair(PCode* pc) {
    return shift_pair_operand(pc, 0);
}

// 0x58A1C0 op_shift_pair: the two-source data processing: operand 2
static int op_shift_pair(PCode* pc) {
    return shift_pair_operand(pc, 1);
}

// 0x58A1D0 mov_extend_pair: is p a mov lsr/asr #16/24 of a mov lsl #same? (*is16: by 16)
static PCode* mov_extend_pair(PCode* p, Boolean* is16) {
    int is_asr;

    if (p->op != PC_MOV) {
        return 0;
    }
    return shifted_halfword(p, 1, &is_asr, is16);
}

// 0x58A200 t_extend_pair: is p a Thumb asr/lsr #16/24 of an lsl #same? returns the lsl
static PCode* t_extend_pair(PCode* p) {
    SInt32 amount;
    PCode* def;

    if (p->op != (SInt16)PC_T_ASR && p->op != (SInt16)PC_T_LSR) {
        return NULL;
    }
    amount = p->args[2].data.imm.value;
    if (amount != 24 && amount != 16) {
        return NULL;
    }
    def = DEFPCODE(&p->args[1]);
    if (def->op == PC_T_LSL && def->args[2].data.imm.value == amount) {
        return def;
    }
    return NULL;
}

// 0x58A250 mask_extension: an and mask of 0xFF or at most 0x7F leaves a zero-extended byte
static int mask_extension(PCodeArg* op, int* is8, int* is16, int* zext, int* sext) {
    SInt32 value;

    value = op->data.imm.value;
    if (value != 0xFF && value > 0x7F) {
        return 0;
    }
    *is8 = 1;
    *is16 = 0;
    *zext = 1;
    *sext = 0;
    return 1;
}

#if ARM_BEFORE(131) && ARM_SINCE(126)
// b126's value_extension (0x589E89) reads a mov constant's value from args[2], past the
// instruction's two operands: the first word of the next allocation. The native's arena is laid
// out much like the original's, and its own word there matches the corpora best (zero: the
// constant counts as a byte, whatever it is)
#ifndef __MWERKS__
__attribute__((no_sanitize("address")))
#endif
static SInt32 mov_third_slot(PCode* pc) {
    return pc->args[2].data.imm.value;
}
#endif

// 0x58A2A0 value_extension: what pc's result is known to be: a byte (*is8) or halfword (*is16),
// zero-extended (*zext) or sign-extended (*sext); 0 if nothing is known. Recursive on the
// defining instructions.
static int value_extension(PCode* pc, int* is8, int* is16, int* zext, int* sext) {
    int sext2;
    Boolean is16b;
    int is8_2;
    int zext2;
    int is16_2;

    *is8 = 0;
    *is16 = 0;
    *zext = 0;
    *sext = 0;
    if (!pc) {
        return 0;
    }
    switch (pc->op) {
        case PC_LDRSB:
        case PC_SXTB:
        case PC_T_LDRSB:
        case PC_T_SXTB:
            *is8 = 1;
            *is16 = 0;
            *zext = 0;
            *sext = 1;
            return 1;
        case PC_LDRB:
        case PC_UXTB:
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
        case PC_T_UXTB:
            *is8 = 1;
            *is16 = 0;
            *zext = 1;
            *sext = 0;
            return 1;
        case PC_LDRSH:
        case PC_SXTH:
        case PC_T_LDRSH:
        case PC_T_SXTH:
            *is8 = 0;
            *is16 = 1;
            *zext = 0;
            *sext = 1;
            return 1;
        case PC_LDRH:
        case PC_UXTH:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
        case PC_T_UXTH:
            *is8 = 0;
            *is16 = 1;
            *zext = 1;
            *sext = 0;
            return 1;
        case PC_AND:
            if (pc->unk2B == 1) {
                if (mask_extension(&pc->args[2], is8, is16, zext, sext)) {
                    return 1;
                }
                return 0;
            }
        case PC_ORR:
            switch (pc->unk2B) {
                case 1:
                    if (!mask_extension(&pc->args[2], &is8_2, &is16_2, &zext2, &sext2)) {
                        return 0;
                    }
                    if (value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                        if (pc->op == PC_ORR) {
                            *sext = *sext || sext2;
                        } else {
                            *zext = *zext || zext2;
                        }
                    }
                    return 1;
                case 2:
                    if (!value_extension(DEFPCODE(&pc->args[2]), &is8_2, &is16_2, &zext2, &sext2)) {
                        return 0;
                    }
                    if (!value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                        return 0;
                    }
                    if (pc->op == PC_ORR) {
                        *sext = *sext || sext2;
                    } else {
                        *zext = *zext || zext2;
                    }
                    return 1;
                case 5:
                case 6: // a register shifted right logically (0x58A568)
                    if (!value_extension(DEFPCODE(&pc->args[2]), &is8_2, &is16_2, &zext2, &sext2)) {
                        return 0;
                    }
                    if (!value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                        return 0;
                    }
                    if (*zext && zext2) {
                        return 1;
                    }
                    return 0;
                case 7:
                case 8: // a register shifted right arithmetically (0x58A598)
                    if (!value_extension(DEFPCODE(&pc->args[2]), &is8_2, &is16_2, &zext2, &sext2)) {
                        return 0;
                    }
                    if (!value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                        return 0;
                    }
                    if (*sext && sext2) {
                        return 1;
                    }
                    return 0;
                case 3:
                case 4: // a register shifted left
                default:
                    return 0;
            }
        case PC_MOV:
            switch (pc->unk2B) {
                case 1:
#if ARM_SINCE(131)
                    if (pc->args[1].data.imm.value >= 0 && pc->args[1].data.imm.value <= 0xFF) {
#elif ARM_SINCE(126)
                    if (mov_third_slot(pc) >= 0 && mov_third_slot(pc) <= 0xFF) {
#else
                    // b114 (0x58B729) tests the same slot: zero as far as the corpora tell
                    if (1) {
#endif
                        *is8 = 1;
                        *is16 = 1;
                        *zext = 1;
                        *sext = 1;
                        return 1;
                    }
                    break; // and on into the asr case (as the original does)
                case 2:
                    if (value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                        return 1;
                    }
                    // fall through (the original asks again)
                case 5:
                case 6:
                    // a logical shift right keeps a zero-extended value one
                    if (value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                        return *zext;
                    }
                    return 0;
                case 7:
                case 8:
                    // an arithmetic shift right keeps a sign-extended value one
                    if (value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                        return *sext;
                    }
                    if (mov_extend_pair(pc, &is16b)) {
                        if (pc->args[3].data.imm.value == 24) {
                            *is8 = 1;
                        } else {
                            *is16 = 1;
                        }
                        *sext = 1;
                        return 1;
                    }
                    return 0;
                case 3:
                case 4: // a shift left (0x58A5D2: b137's jump table sends 3 and 4 here)
                default:
                    return 0;
            }
        case PC_T_ASR:
            if (value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                return *sext;
            }
            return 0;
        case PC_T_ASR_2:
            if (value_extension(DEFPCODE(&pc->args[0]), is8, is16, zext, sext)) {
                return *sext;
            }
            return 0;
        case PC_T_LSR:
            if (value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                return *zext;
            }
            return 0;
        case PC_T_LSR_2:
            if (value_extension(DEFPCODE(&pc->args[0]), is8, is16, zext, sext)) {
                return *zext;
            }
            return 0;
        case PC_T_AND:
        case PC_T_ORR:
            if (!value_extension(DEFPCODE(&pc->args[1]), &is8_2, &is16_2, &zext2, &sext2)) {
                return 0;
            }
            if (!value_extension(DEFPCODE(&pc->args[0]), is8, is16, zext, sext)) {
                return 0;
            }
            if (pc->op == PC_T_ORR) {
                *sext = *sext || sext2;
            } else {
                *zext = *zext || zext2;
            }
            return 1;
        case PC__MOV:
        case PC_CPY:
        case PC_T_MOV:
        case PC_T_COPYQ_L:
        case PC_T_COPYQ_B:
        case PC_T_CPY:
            if (value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext)) {
                return 1;
            }
            return 0;
        case PC_RSB:
            if (pc->unk2B == 1 &&
                pc->args[2].data.imm.value == 0xFF &&
                value_extension(DEFPCODE(&pc->args[1]), is8, is16, zext, sext) &&
                *is8 &&
                *zext) {
                return 1;
            }
            return 0;
    }
    return 0;
}

// 0x58AA50 extend_add_opcode: the extend-and-add opcode (sxtab, sxtah, uxtab, uxtah) for an
// extension p of kind op, and the rotation (*rotate) of its source; 0 if none
static int extend_add_opcode(PCode* p, SInt16 op, SInt16* newop, int* rotate) {
    int is8;
    int is16;
    int sext;
    int zext;

    *rotate = 0;
    switch (op) {
        case PC__MOV:
            if (!value_extension(DEFPCODE(&p->args[1]), &is8, &is16, &zext, &sext)) {
                return 0;
            }
            if (sext && is8) {
                return extend_add_opcode(p, PC_SXTB, newop, rotate);
            }
            if (zext && is8) {
                return extend_add_opcode(p, PC_UXTB, newop, rotate);
            }
            if (sext) {
                return extend_add_opcode(p, PC_SXTH, newop, rotate);
            }
            if (zext) {
                return extend_add_opcode(p, PC_UXTH, newop, rotate);
            }
            return 0;
        case PC_SXTB:
            *newop = PC_SXTAB;
            return 1;
        case PC_SXTH:
            *newop = PC_SXTAH;
            return 1;
        case PC_AND:
            if (p->op != PC_AND || p->unk2B != 1 || p->args[2].data.imm.value != 0xFF) {
                return 0;
            }
        case PC_UXTB:
            *newop = PC_UXTAB;
            return 1;
        case PC_UXTH:
            *newop = PC_UXTAH;
            return 1;
        case PC_MOV:
            switch (p->unk2B) {
                case 5:
                    switch (p->args[2].data.imm.value) {
                        case 16:
                            *newop = PC_UXTAH;
                            *rotate = 16;
                            return 1;
                        case 24:
                            *newop = PC_UXTAB;
                            *rotate = 24;
                            return 1;
                    }
                    return 0;
                case 7:
                    switch (p->args[2].data.imm.value) {
                        case 16:
                            *newop = PC_SXTAH;
                            *rotate = 16;
                            return 1;
                        case 24:
                            *newop = PC_SXTAB;
                            *rotate = 24;
                            return 1;
                    }
                    return 0;
            }
            return 0;
    }
    return 0;
}

// 0x58ACB0 add_extend_to_xtab: add of an extended value (operand 2, else operand 1 after a swap)
// -> sxtab/sxtah/uxtab/uxtah of the extension's source
static int add_extend_to_xtab(PCode* pc) {
    int rotate;
    int is8;
    int zext;
    int sext;
    int is16;
    SInt16 newop;
    PCode* def;
    PCode* new;

    def = DEFPCODE(&pc->args[2]);
    if (!value_extension(def, &is8, &is16, &zext, &sext) ||
        !extend_add_opcode(def, def->op, &newop, &rotate)) {
        def = DEFPCODE(&pc->args[1]);
        if (!value_extension(def, &is8, &is16, &zext, &sext)) {
            return 0;
        }
        if (!extend_add_opcode(def, def->op, &newop, &rotate)) {
            return 0;
        }
        swap_operands(pc, 1, 2);
    }
    if (def->flags & 0x800) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (def->op == PC_AND || (def->op == PC__MOV && !rotate)) {
        new = emitpcodebefore(
            pc,
            newop,
            pc->args[0].data.reg.reg,
            pc->args[1].data.reg.reg,
            2,
            def->args[1].data.reg.reg
        );
    } else if (!rotate) {
        new = emitpcodebefore(
            pc,
            newop,
            pc->args[0].data.reg.reg,
            pc->args[1].data.reg.reg,
            def->unk2B,
            def->args[1].data.reg.reg,
            def->args[2].data.imm.value
        );
    } else {
        new = emitpcodebefore(
            pc,
            newop,
            pc->args[0].data.reg.reg,
            pc->args[1].data.reg.reg,
            9,
            def->args[1].data.reg.reg,
            rotate
        );
    }
    DEFPCODE(&new->args[1]) = DEFPCODE(&pc->args[1]);
    DEFPCODE(&new->args[2]) = DEFPCODE(&def->args[1]);
    new->flags = pc->flags;
    deletepcode(pc);
    return 1;
}

// 0x58AE50 add_reg_to_xtab: (ARMv6) add with a register operand: 0x58ACB0
static int add_reg_to_xtab(PCode* pc) {
    if (pc->unk2B != 2) {
        return 0;
    }
    return add_extend_to_xtab(pc);
}

// 0x58AE70 smul_skip_extend: operand idx of a smulbb/smlabb comes from a halfword extension
// (sxth, uxth, a copy of a halfword, a mov lsl/asr-lsr #16 pair): use the extension's source
static int smul_skip_extend(PCode* pc, int idx) {
    Boolean ok;
    int is16;
    int sext;
    int zext;
    int is8;
    PCode* def;

    def = DEFPCODE(&pc->args[idx]);
    switch (def->op) {
        case PC__MOV:
            if (!value_extension(DEFPCODE(&def->args[1]), &is8, &is16, &zext, &sext)) {
                return 0;
            }
            ok = is8 == 0;
            break;
        case PC_MOV:
            def = mov_extend_pair(def, &ok);
            if (!def) {
                return 0;
            }
            break;
        case PC_SXTH:
        case PC_UXTH:
            // the original leaves ok unset here (it tests whatever the stack holds): a halfword
            ok = 1;
            break;
        default:
            return 0;
    }
    if (!ok) {
        return 0;
    }
    if (def->flags & 0x800) {
        return 0;
    }
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    DEFPCODE(&pc->args[idx]) = DEFPCODE(&def->args[1]);
    pc->args[idx] = def->args[1];
    return 1;
}

// 0x58AFC0 smul_skip_extends: (ARMv5TE) smulbb/smlabb: both source operands through 0x58AE70
static int smul_skip_extends(PCode* pc) {
    smul_skip_extend(pc, 1);
    return smul_skip_extend(pc, 2);
}

// 0x58AFE0 mul_to_smulbb: (ARMv5TE) mul of two values known byte or sign-extended -> smulbb
// (of the extensions' sources where they are sxth, copies, or mov lsl/asr #16 pairs)
static int mul_to_smulbb(PCode* pc) {
    PCode* def1;
    int is16;
    int zext;
    Boolean is16b;
    int sext;
    int is8;
    PCode* def2;
    PCode* src1;
    PCode* src2;
    PCodeArg* op1;
    PCodeArg* op2;
    PCode* new;

    def1 = DEFPCODE(&pc->args[1]);
    if (!value_extension(def1, &is8, &is16, &zext, &sext) || (!sext && !is8)) {
        return 0;
    }
    def2 = DEFPCODE(&pc->args[2]);
    if (!value_extension(def2, &is8, &is16, &zext, &sext) || (!sext && !is8)) {
        return 0;
    }
    src1 = mov_extend_pair(def1, &is16b);
    if (!is16b) {
        src1 = NULL;
    }
    src2 = mov_extend_pair(def2, &is16b);
    if (!is16b) {
        src2 = NULL;
    }
    if (def1->op == PC_SXTH || def1->op == PC__MOV) {
        op1 = &def1->args[1];
    } else if (src1) {
        op1 = &src1->args[1];
    } else {
        op1 = &pc->args[1];
    }
    if (def2->op == PC_SXTH || def2->op == PC__MOV) {
        op2 = &def2->args[1];
    } else if (src2) {
        op2 = &src2->args[1];
    } else {
        op2 = &pc->args[2];
    }
    if (defined_between(pc, def1, op1)) {
        return 0;
    }
    if (defined_between(pc, def2, op2)) {
        return 0;
    }
    new = emitpcodebefore(
        pc, PC_SMULBB, pc->args[0].data.reg.reg, op1->data.reg.reg, op2->data.reg.reg
    );
    new->flags |= (SInt32)(pc->flags & 0x188E0);
    DEFPCODE(&new->args[1]) = DEFPCODE(op1);
    DEFPCODE(&new->args[2]) = DEFPCODE(op2);
    deletepcode(pc);
    new->flags |= PCODE_FLAGS2(0x2000000);
    return 1;
}

// 0x58B190 is_add: p if it is an add, else NULL
static PCode* is_add(PCode* p) {
    if (p->op == PC_ADD) {
        return p;
    }
    return NULL;
}

// 0x58B1B0 is_mov_zero: is p a mov #0?
static Boolean is_mov_zero(PCode* p) {
    if (p->op == PC_MOV && p->unk2B == 1 && p->args[1].data.imm.value == 0) {
        return 1;
    }
    return 0;
}

// 0x58B1E0 umlal_to_umaal: (ARMv6) umlal lo, hi, m, s with lo = a + b and hi = 0 just before
// -> lo = a, hi = b, umaal lo, hi, m, s
static int umlal_to_umaal(PCode* pc) {
    PCode* add;
    SInt16 lo;
    SInt16 reg;
    PCode* hidef;
    PCodeArg* opB;
    PCodeArg* opA;
    PCodeArg* addDst;
    PCodeArg* hiDst;
    SInt16 hi;
    PCode* mov1;
    PCode* mov2;
    PCode* new;

    hidef = DEFPCODE(&pc->args[1]);
    add = is_add(DEFPCODE(&pc->args[0]));
    if (!add) {
        return 0;
    }
    if (!is_mov_zero(hidef)) {
        return 0;
    }
    addDst = &add->args[0];
    hiDst = &hidef->args[0];
    if (defined_between(pc, add, addDst) || used_between(pc, add, addDst)) {
        return 0;
    }
    if (defined_between(pc, hidef, hiDst) || used_between(pc, hidef, hiDst)) {
        return 0;
    }
    if (pc->args[2].data.reg.reg == addDst->data.reg.reg ||
        pc->args[3].data.reg.reg == addDst->data.reg.reg) {
        return 0;
    }
    opA = &add->args[1];
    opB = &add->args[2];
    if (defined_between(pc, add, opA) || defined_between(pc, add, opB)) {
        return 0;
    }
    hi = pc->args[1].data.reg.reg;
    if (opA->data.reg.reg == hi) {
        opA = &add->args[2];
        opB = &add->args[1];
    }
    lo = pc->args[0].data.reg.reg;
    reg = opA->data.reg.reg;
    if (reg != lo && reg != hi && bitvectorgetbit(reg, liveness[opA->arg].current)) {
        return 0;
    }
    if (reg != hi &&
        opB->data.reg.reg != hi &&
        bitvectorgetbit(opB->data.reg.reg, liveness[opB->arg].current)) {
        return 0;
    }
    mov1 = emitpcodebefore(pc, PC__MOV, lo, reg);
    mov1->flags |= (SInt32)(pc->flags & 0x188E0);
    DEFPCODE(&mov1->args[1]) = DEFPCODE(opA);
    mov2 = emitpcodebefore(pc, PC__MOV, pc->args[1].data.reg.reg, opB->data.reg.reg);
    mov2->flags |= (SInt32)(pc->flags & 0x188E0);
    DEFPCODE(&mov2->args[1]) = DEFPCODE(opB);
    new = emitpcodebefore(
        pc,
        PC_UMAAL,
        pc->args[0].data.reg.reg,
        pc->args[1].data.reg.reg,
        pc->args[2].data.reg.reg,
        pc->args[3].data.reg.reg
    );
    new->flags |= (SInt32)(pc->flags & 0x188E0);
    DEFPCODE(&new->args[1]) = DEFPCODE(&mov2->args[0]);
    DEFPCODE(&new->args[0]) = DEFPCODE(&mov1->args[0]);
    new->args[0].data.reg.effect |= 1;
    new->args[1].data.reg.effect |= 1;
    deletepcode(add);
    deletepcode(hidef);
    deletepcode(pc);
    return 1;
}

// 0x58B4A0 access_size: the bytes a load or store moves (4, 2, 1, 8 for ldrd/strd), else 0
static int access_size(PCode* pc) {
    switch (pc->op) {
        case PC_LDRB:
        case PC_LDRSB:
        case PC_STRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
        case PC_T_LDRSB:
        case PC_T_STRB_2:
        case PC_T_STRB_3:
            return 1;
        case PC_LDRH:
        case PC_LDRSH:
        case PC_STRH:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
        case PC_T_LDRSH:
        case PC_T_STRH:
        case PC_T_STRH_2:
        case PC_T_STRH_3:
            return 2;
        case PC_LDR:
        case PC_STR:
        case PC_T_LDMIA:
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_LDR_6:
        case PC_T_LDR_7:
        case PC_T_LDR_8:
        case PC_T_LDR_9:
        case PC_T_LDR_10:
        case PC_T_LDRB:
        case PC_T_STR:
        case PC_T_STR_2:
        case PC_T_STR_3:
        case PC_T_STR_4:
        case PC_T_STR_5:
        case PC_T_STRB:
            return 4;
        case PC_LDRD:
        case PC_STRD:
            return 8;
    }
    return 0;
}

// 0x58B550 access_offset: the immediate offset of a load or store (0, or 4 for ldmib/stmib), -1
// when it is not a known immediate
static int access_offset(PCode* pc) {
    int offset;

    switch (pc->op) {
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
            if (pc->args[2].kind == 4) {
                offset = -1;
            } else if (pc->args[2].kind == 2) {
                offset = pc->args[2].data.imm.value;
            } else {
                offset = -1;
            }
            break;
        case PC_T_LDR_5:
        case PC_T_STR_2:
            offset = 0;
            break;
        case PC_T_LDR_4:
        case PC_T_LDR_9:
        case PC_T_STR:
        case PC_T_STR_4:
            if (pc->args[2].kind == 2) {
                offset = pc->args[2].data.imm.value;
            } else {
                offset = -1;
            }
            break;
        case PC_LDMIA_4:
        case PC_STMIA_4:
        case PC_T_LDMIA:
        case PC_T_STMIA:
            offset = 0;
            break;
        case PC_LDMIB_4:
        case PC_STMIB_4:
            offset = 4;
            break;
        default:
            offset = -1;
            break;
    }
    return offset;
}

// 0x58B630 find_pair_by_add: of two word loads (or stores), one at [rX, #4] where rX = add rn,
// shifter and the other at [rn, shifter]: returns the lower one, or NULL; sets pair_through_add
// when the add overwrites its base and nothing in between interferes
static PCode* find_pair_by_add(PCode* a, PCode* b, Boolean ordered) {
    PCode* x;
    PCode* y;
    PCode* def;

    if (a->op == (SInt16)PC_LDR && b->op != PC_LDR) {
        return NULL;
    }
    if (a->op == (SInt16)PC_STR && b->op != PC_STR) {
        return NULL;
    }
    if (a->unk2B == 0xC) {
        x = a;
        y = b;
    } else if (b->unk2B == 0xC) {
        x = b;
        y = a;
    } else {
        return NULL;
    }
#if ARM_SINCE(126)
    // b114 (0x58C720) pairs the two in either order
    if (!precedes(y, x)) {
        return NULL;
    }
#endif
    def = DEFPCODE(&x->args[1]);
    if (def->op != PC_ADD ||
        x->args[2].data.imm.value != 4 ||
        y->args[1].data.reg.reg != def->args[1].data.reg.reg) {
        return NULL;
    }
    switch (def->unk2B) {
        case 2:
            if (y->unk2B != 0xD || y->args[2].data.reg.reg != def->args[2].data.reg.reg) {
                return NULL;
            }
            break;
        case 3:
            if (y->unk2B != 0xF ||
                y->args[2].data.reg.reg != def->args[2].data.reg.reg ||
                y->args[3].data.imm.value != def->args[3].data.imm.value) {
                return NULL;
            }
            break;
        case 5:
            if (y->unk2B != 0x11 ||
                y->args[2].data.reg.reg != def->args[2].data.reg.reg ||
                y->args[3].data.imm.value != def->args[3].data.imm.value) {
                return NULL;
            }
            break;
        case 7:
            if (y->unk2B != 0x13 ||
                y->args[2].data.reg.reg != def->args[2].data.reg.reg ||
                y->args[3].data.imm.value != def->args[3].data.imm.value) {
                return NULL;
            }
            break;
        case 9:
            if (y->unk2B != 0x15 ||
                y->args[2].data.reg.reg != def->args[2].data.reg.reg ||
                y->args[3].data.imm.value != def->args[3].data.imm.value) {
                return NULL;
            }
            break;
        case 1:
        case 4:
        case 6:
        case 8:
        case 10:
        case 11:
            return NULL;
    }
    if (ordered && y->args[0].data.reg.reg >= x->args[0].data.reg.reg) {
        return NULL;
    }
#if ARM_SINCE(136) // b131 (0x58B100) does not check the add's operands between it and y
    if (precedes(def, y)) {
        if (defined_between(y, def, &y->args[1]) || defined_between(y, def, &y->args[2])) {
            return NULL;
        }
    }
#endif
    if (def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        if (((x->flags & 2) && used_between(x, y, &y->args[0])) ||
            defined_between(x, y, &y->args[0]) ||
            defined_between(x, def, &x->args[1]) ||
            defined_between(def, y, &y->args[1])) {
            pair_through_add = 0;
        } else {
            pair_through_add = 1;
        }
    } else {
        pair_through_add = 0;
    }
    return y;
}

// 0x58B8E0 find_pair: two loads or stores of the same size from one base at adjacent offsets
// (aligned unless ARMv6; with ordered, the lower one also of the lower register): the lower one,
// or NULL
static PCode* find_pair(PCode* a, PCode* b, Boolean ordered) {
    int size;
    PCode* lo;
    PCode* hi;

    pair_through_add = 0;
    if ((a->flags & 0x80) || (b->flags & 0x80)) {
        return NULL;
    }
    if (a->args[1].kind == 2 || b->args[1].kind == 2) {
        return NULL;
    }
    if (access_size(a) != access_size(b)) {
        return NULL;
    }
    if (!b137_data_0063D594 && (a->unk2B != 0xC || b->unk2B != 0xC)) {
        return find_pair_by_add(a, b, ordered);
    }
    if (a->args[1].data.reg.reg != b->args[1].data.reg.reg) {
        return NULL;
    }
    switch (a->op) {
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_LDRD:
        case PC_STRD:
            if (a->args[0].data.reg.reg == a->args[1].data.reg.reg &&
                access_offset(a) < access_offset(b)) {
                return NULL;
            }
            if (b->args[0].data.reg.reg == b->args[1].data.reg.reg &&
                access_offset(b) < access_offset(a)) {
                return NULL;
            }
            break;
    }
    switch (a->op) {
        case PC_LDR:
        case PC_STR:
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_STR:
        case PC_T_STR_2:
            size = 4;
            break;
        case PC_LDRH:
        case PC_LDRSH:
        case PC_STRH:
            size = 2;
            break;
        case PC_LDRB:
        case PC_LDRSB:
        case PC_STRB:
        case PC_LDRD:
        case PC_STRD:
            size = 1;
            break;
        default:
            return NULL;
    }
    if (access_offset(a) == access_offset(b) + size) {
        lo = b;
        hi = a;
    } else if (access_offset(b) == access_offset(a) + size) {
        lo = a;
        hi = b;
    } else {
        return NULL;
    }
    if (!(PROCESSOR_FLAGS & 0x8000000) && (lo->args[2].data.imm.value & (size - 1))) {
        return NULL;
    }
    if (ordered && lo->args[0].data.reg.reg >= hi->args[0].data.reg.reg) {
        return NULL;
    }
    return lo;
}

// 0x58BB50 pkhbt_of_halfword_loads: pkhbt rd, (ldrh [rn, #o]), (ldrh [rn, #o+2]) becomes ldr rd,
// [rn, #o] (o word aligned, the halves in the byte order)
static int pkhbt_of_halfword_loads(PCode* pc) {
    PCode* d1;
    PCode* d2;
    PCode* lo;
    PCode* p;
    SInt32 offset;

    d1 = DEFPCODE(&pc->args[1]);
    if (d1->op != (SInt16)PC_LDRSH && d1->op != (SInt16)PC_LDRH) {
        return 0;
    }
    d2 = DEFPCODE(&pc->args[2]);
    if (d2->op != (SInt16)PC_LDRSH && d2->op != (SInt16)PC_LDRH) {
        return 0;
    }
    lo = find_pair(d1, d2, 0);
    if (!lo) {
        return 0;
    }
    if (copts.littleendian) {
        if (lo == d1) {
            return 0;
        }
    } else {
        if (lo == d2) {
            return 0;
        }
    }
    offset = lo->args[2].data.imm.value;
    if (offset & 3) {
        return 0;
    }
    p = emitpcodebefore(
        pc, PC_LDR, pc->args[0].data.reg.reg, 0xC, lo->args[1].data.reg.reg, 0, offset
    );
    DEFPCODE(&p->args[1]) = DEFPCODE(&lo->args[1]);
    p->flags |= MEMFLAGS(pc);
    if (d1->args[0].data.reg.reg == p->args[1].data.reg.reg) {
        deletepcode(d1);
    }
    if (d2->args[0].data.reg.reg == p->args[1].data.reg.reg) {
        deletepcode(d2);
    }
    deletepcode(pc);
    return 1;
}

// 0x58BC90 pkhbt_of_pair_ops: pkhbt rd, (op ra, rb), (op rc, re), lsl #16 becomes op2 rd,
// (pkhbt ra, rc, lsl #16), (pkhbt rb, re, lsl #16) (op1/op2: add/sadd16, sxtah/sadd16, sub/ssub16;
// commutative: the operands of the first may swap)
static int pkhbt_of_pair_ops(PCode* pc, SInt16 op1, SInt16 op2, Boolean commutative) {
    PCode* a;
    PCode* b;
    PCode* p1;
    PCode* p2;
    SInt16 i;
    SInt16 j;

    if (pc->unk2B != 3 || pc->args[3].data.imm.value != 16) {
        return 0;
    }
    a = DEFPCODE(&pc->args[1]);
    if (a->op != op1 || a->unk2B != 2) {
        return 0;
    }
    b = DEFPCODE(&pc->args[2]);
    if (b->op != op1 || b->unk2B != 2) {
        return 0;
    }
    if (used_between(pc, a, &a->args[0]) ||
        (a->args[0].data.reg.reg != pc->args[0].data.reg.reg &&
         bitvectorgetbit(a->args[0].data.reg.reg, liveness[a->args[0].arg].current))) {
        return 0;
    }
    if (used_between(pc, b, &b->args[0]) ||
        (b->args[0].data.reg.reg != pc->args[0].data.reg.reg &&
         bitvectorgetbit(b->args[0].data.reg.reg, liveness[b->args[0].arg].current))) {
        return 0;
    }
    if (defined_between(pc, a, &a->args[1]) || defined_between(pc, a, &a->args[2])) {
        return 0;
    }
    if (defined_between(pc, b, &b->args[1]) || defined_between(pc, b, &b->args[2])) {
        return 0;
    }
    i = 1;
    j = 2;
    if (a->args[0].data.reg.reg == a->args[2].data.reg.reg) {
        if (a->args[0].data.reg.reg == a->args[1].data.reg.reg || !commutative) {
            return 0;
        }
        i = 2;
        j = 1;
    }
    p1 = emitpcodebefore(
        pc,
        PC_PKHBT,
        a->args[0].data.reg.reg,
        a->args[i].data.reg.reg,
        3,
        b->args[1].data.reg.reg,
        16
    );
    DEFPCODE(&p1->args[1]) = DEFPCODE(&a->args[i]);
    DEFPCODE(&p1->args[2]) = DEFPCODE(&b->args[1]);
    p1->flags |= MEMFLAGS(a);
    p2 = emitpcodebefore(
        pc,
        PC_PKHBT,
        b->args[0].data.reg.reg,
        a->args[j].data.reg.reg,
        3,
        b->args[2].data.reg.reg,
        16
    );
    DEFPCODE(&p2->args[1]) = DEFPCODE(&a->args[j]);
    DEFPCODE(&p2->args[2]) = DEFPCODE(&b->args[2]);
    p2->flags |= MEMFLAGS(b);
    deletepcode(a);
    deletepcode(b);
    pc->op = op2;
    // the original takes the slots of the new instructions' destinations (not the instructions)
    DEFPCODE(&pc->args[1]) = DEFPCODE(&p1->args[0]);
    DEFPCODE(&pc->args[2]) = DEFPCODE(&p2->args[0]);
    return 1;
}

// 0x58BF60 pkhbt_of_adds: pkhbt of two adds becomes sadd16 of two pkhbts
static int pkhbt_of_adds(PCode* pc) {
    return pkhbt_of_pair_ops(pc, PC_ADD, PC_SADD16, 1);
}

// 0x58BF80 pkhbt_of_sxtahs: pkhbt of two sxtahs becomes sadd16 of two pkhbts
static int pkhbt_of_sxtahs(PCode* pc) {
    return pkhbt_of_pair_ops(pc, PC_SXTAH, PC_SADD16, 1);
}

// 0x58BFA0 pkhbt_of_subs: pkhbt of two subs becomes ssub16 of two pkhbts
static int pkhbt_of_subs(PCode* pc) {
    return pkhbt_of_pair_ops(pc, PC_SUB, PC_SSUB16, 0);
}

// 0x58BFC0 merge_alias: a merged access gets an alias covering both (to's and from's)
static void merge_alias(PCode* to, PCode* from) {
    Alias* a;
    Alias* b;

    a = to->alias;
    if (a && (b = from->alias)) {
        if (a == worst_case_ptr && b == worst_case_ptr) {
            to->alias = worst_case_ptr;
        } else if (a != worst_case_ptr && b != worst_case_ptr && a->object == b->object) {
            to->alias = make_alias(a->object, 0, 0);
        } else {
            to->alias = b137_func_00559820(a, b);
        }
    } else if (from->alias) {
        to->alias = from->alias;
    }
}

// 0x58C040 strh_pair_to_str: two strh to adjacent halfwords (ARMv6) become pkhbt and one str
static int strh_pair_to_str(PCode* pc) {
    PCode* p;
    PCode* lo;
    PCode* pk;
    PCode* st;

    if (pc->flags & 0x80) {
        return 0;
    }
    for (p = pc->prevPCode; p; p = p->prevPCode) {
        if (p->block != pc->block || (p->flags & 8)) {
            p = NULL;
            break;
        }
        if (p->op == PC_STRH && (lo = find_pair(pc, p, 0))) {
            break;
        }
    }
    if (!p) {
        return 0;
    }
    if (bitvectorgetbit(pc->args[0].data.reg.reg, liveness[0].current) ||
        used_between(pc, p, &p->args[0]) ||
        defined_between(pc, p, &p->args[0])) {
        return 0;
    }
    if (lo == pc && !(pc->args[2].data.imm.value & 3)) {
        if (copts.littleendian) {
            pk = emitpcodebefore(
                pc,
                PC_PKHBT,
                pc->args[0].data.reg.reg,
                pc->args[0].data.reg.reg,
                3,
                p->args[0].data.reg.reg,
                16
            );
            DEFPCODE(&pk->args[1]) = DEFPCODE(&pc->args[0]);
            DEFPCODE(&pk->args[2]) = DEFPCODE(&p->args[0]);
        } else {
            pk = emitpcodebefore(
                pc,
                PC_PKHBT,
                pc->args[0].data.reg.reg,
                p->args[0].data.reg.reg,
                3,
                pc->args[0].data.reg.reg,
                16
            );
            DEFPCODE(&pk->args[1]) = DEFPCODE(&p->args[0]);
            DEFPCODE(&pk->args[2]) = DEFPCODE(&pc->args[0]);
        }
        st = emitpcodebefore(
            pc,
            PC_STR,
            pk->args[0].data.reg.reg,
            pc->unk2B,
            pc->args[1].data.reg.reg,
            0,
            pc->args[2].data.imm.value
        );
        DEFPCODE(&st->args[0]) = pk;
        DEFPCODE(&st->args[1]) = DEFPCODE(&pc->args[1]);
        st->alias = pc->alias;
        st->flags |= MEMFLAGS(pc);
        st->flags |= MEMFLAGS(p);
        merge_alias(st, p);
        deletepcode(p);
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x58C200 mergeable_ops: may an instruction of op b join one of op a (word loads with ldm, word
// stores with stm)?
static int mergeable_ops(SInt16 a, SInt16 b) {
    switch (a) {
        case PC_LDR:
            switch (b) {
                case PC_LDMIA_4:
                case PC_LDMIB_4:
                case PC_LDR:
                    return 1;
            }
            return 0;
        case PC_LDMIA_4:
        case PC_LDMIB_4:
            if (b == PC_LDR) {
                return 1;
            }
            return 0;
        case PC_STR:
            switch (b) {
                case PC_STMIA_4:
                case PC_STMIB_4:
                case PC_STR:
                    return 1;
            }
            return 0;
        case PC_STMIA_4:
        case PC_STMIB_4:
            if (b == PC_STR) {
                return 1;
            }
            return 0;
        case PC_T_LDR_4:
        case PC_T_LDR_5:
            if (b == (SInt16)PC_T_LDR_4 || b == (SInt16)PC_T_LDR_5 || b == (SInt16)PC_T_LDMIA) {
                return 1;
            }
            return 0;
        case PC_T_LDMIA:
            if (b == (SInt16)PC_T_LDR_4 || b == (SInt16)PC_T_LDR_5) {
                return 1;
            }
            return 0;
        case PC_T_STR:
        case PC_T_STR_2:
            if (b == (SInt16)PC_T_STMIA || b == (SInt16)PC_T_STR || b == (SInt16)PC_T_STR_2) {
                return 1;
            }
            return 0;
        case PC_T_STMIA:
            if (b == (SInt16)PC_T_STR || b == (SInt16)PC_T_STR_2) {
                return 1;
            }
            return 0;
    }
    return 0;
}

// 0x58C330 store_between: is there a store after b and before a that may alias a?
static int store_between(PCode* a, PCode* b, int unused) {
    PCode* p;

    for (p = b->nextPCode; p != a; p = p->nextPCode) {
        if (p->flags & 4) {
            if (a->flags & 0x20) {
                return 1;
            }
            if ((p->flags & 0x20) || b137_func_00559DC0(p, a)) {
                return 1;
            }
        }
    }
    return 0;
}

// 0x58C390 can_move_across: may c (a or b) move to the other's place: nothing between them
// defines (or, for a load, uses) its registers and no store in between may alias a?
static int can_move_across(PCode* a, PCode* b, PCode* c) {
    PCodeArg* op;
    int n;
    int result;

    if (store_between(a, b, 0)) {
        return 0;
    }
    switch (c->op) {
        case PC_LDR:
        case PC_T_LDR_4:
        case PC_T_LDR_5:
            if (used_between(a, b, &c->args[0]) ||
                defined_between(a, b, &c->args[0]) ||
                defined_between(a, b, &c->args[1])) {
                return 0;
            }
            if (c->args[0].data.reg.reg == c->args[1].data.reg.reg && c == b) {
                return 0;
            }
            return 1;
        case PC_STR:
        case PC_T_STR:
        case PC_T_STR_2:
            if (defined_between(a, b, &c->args[0]) || defined_between(a, b, &c->args[1])) {
                return 0;
            }
            return 1;
        case PC_LDMIA_4:
        case PC_LDMIB_4:
        case PC_T_LDMIA:
            if (defined_between(a, b, &c->args[0])) {
                return 0;
            }
            // the original then checks the loaded registers in a loop over args[2..] that never
            // runs: MW folds n = argCount - 2 and the first n-- into one add of -3 and tests
            // its carry the wrong way round, leaving the loop when argCount >= 3 (every ldm)
            return 1;
        case PC_STMIA_4:
        case PC_STMIB_4:
        case PC_T_STMIA:
#if ARM_BEFORE(131)
            // b114 (0x58D410) and b126 (0x58BBE0) test the base first, then the stored registers
            // in a loop that never runs, as the ldm case's
            if (defined_between(a, b, &c->args[0])) {
                return 0;
            }
            return 1;
#endif
            result = 1;
            for (op = c->args + 2, n = c->argCount - 2; n; n--, op++) {
                if (op->kind == 0 && defined_between(a, b, op)) {
                    result = 0;
                }
            }
            if (defined_between(a, b, &c->args[0])) {
                result = 0;
            }
            return result;
    }
    return 0;
}

// 0x58C630 can_merge_pair: may a and b come together (a found by an add: pair_through_add)?
static int can_merge_pair(PCode* a, PCode* b) {
    if (store_between(a, b, 0)) {
        return 0;
    }
    if (pair_through_add) {
        pair_through_add = 0;
        return 1;
    }
    if (!can_move_across(a, b, b)) {
        return 0;
    }
    return can_move_across(a, b, a);
}

// 0x58C690 fits_multiple: does the load or store s extend the ldm/stm m's register list (its
// register above the others at the next offset, or for ib at offset 0 below them all)?
static int fits_multiple(PCode* m, PCode* s) {
    UInt32 mask;
    int offset;
    int n;
    int reg;
    int i;

    mask = m->args[1].data.imm.value;
    offset = access_offset(s);
    reg = s->args[0].data.reg.reg;
    n = 0;
    if (mask & (1 << reg)) {
        return 0;
    }
    if (offset == 0 && (m->op == (SInt16)PC_LDMIB_4 || m->op == (SInt16)PC_STMIB_4)) {
        for (i = 0; i < reg; i++) {
            if (mask & (1 << i)) {
                break;
            }
        }
        if (i == reg) {
            n -= 4;
        }
    } else {
        for (i = 15; i > reg; i--) {
            if (mask & (1 << i)) {
                return 0;
            }
        }
    }
    if (m->op == (SInt16)PC_LDMIB_4 || m->op == (SInt16)PC_STMIB_4) {
        n += 4;
    }
    for (i = 0; i < reg; i++) {
        if (mask & (1 << i)) {
            n += 4;
        }
    }
    if (offset == n) {
        return 1;
    }
    return 0;
}

// 0x58C780 find_multiple_pair: of a and b, the ldm/stm the other (a load or store from its base)
// can join, or NULL
static PCode* find_multiple_pair(PCode* a, PCode* b) {
    switch (a->op) {
        case PC_LDMIA_4:
        case PC_LDMIB_4:
        case PC_T_LDMIA:
            if (b->args[0].data.reg.reg == b->args[1].data.reg.reg) {
                return NULL;
            }
        case PC_STMIA_4:
        case PC_STMIB_4:
        case PC_T_STMIA:
            if (a->args[0].data.reg.reg != b->args[1].data.reg.reg) {
                return NULL;
            }
            if (fits_multiple(a, b)) {
                return a;
            }
    }
    switch (b->op) {
        case PC_LDMIA_4:
        case PC_LDMIB_4:
        case PC_STMIA_4:
        case PC_STMIB_4:
        case PC_T_LDMIA:
        case PC_T_STMIA:
            if (b->args[0].data.reg.reg != a->args[1].data.reg.reg) {
                return NULL;
            }
            if (fits_multiple(b, a)) {
                return b;
            }
            return NULL;
    }
    return NULL;
}

// 0x58C850 merge_load_store_multiple: a word load or store (or ldm/stm) merges with a neighbour in
// the block into one ldm/stm (or ldrd/strd pair); a load of what an earlier store wrote becomes a
// move (before coloring)
static int merge_load_store_multiple(PCode* pc) {
    PCode* anchor;
    PCode* p;
    PCode* lo;
    PCode* hi;
    PCode* m;
    PCodeArg* op;
    PCodeArg* q;
    UInt32 mask;
    UInt8 kind;
    UInt8 saved;
    int n;
    int k;
    SInt16 newop;

    anchor = pc;
    if (coloring) {
        return 0;
    }
    if (pc->flags & 0x80) {
        return 0;
    }
    for (p = pc->prevPCode; p; p = p->prevPCode) {
        if (p->block != pc->block || (p->flags & 8)) {
            p = NULL;
            break;
        }
        if (mergeable_ops(p->op, pc->op)) {
            if ((lo = find_pair(pc, p, 1)) || (lo = find_multiple_pair(pc, p))) {
                break;
            }
        }
        if (same_load(pc, p) && !defined_between(pc, p, &p->args[0])) {
            if (pc->args[0].data.reg.reg != p->args[0].data.reg.reg) {
                m = emitpcodebefore(pc, PC__MOV, pc->args[0].data.reg.reg, p->args[0].data.reg.reg);
                DEFPCODE(&m->args[1]) = DEFPCODE(&p->args[0]);
                m->flags |= MEMFLAGS(p);
            }
            deletepcode(pc);
            return 1;
        }
    }
    if (p) {
        hi = (lo == pc) ? p : pc;
        if ((access_offset(lo) == -1 && access_offset(hi) == 4) ||
            access_offset(lo) == 0 ||
            access_offset(lo) == 4) {
            saved = pair_through_add;
            if (can_merge_pair(pc, p)) {
                pair_through_add = saved;
                goto found;
            }
        }
    }
    p = pc;
    for (pc = pc->nextPCode; pc; pc = pc->nextPCode) {
        if (pc->block != p->block || (pc->flags & 8)) {
            pc = NULL;
            break;
        }
        if (mergeable_ops(pc->op, p->op)) {
            if ((lo = find_pair(p, pc, 1)) || (lo = find_multiple_pair(pc, p))) {
                break;
            }
        }
    }
    if (!pc) {
        return 0;
    }
found:
    hi = (lo == pc) ? p : pc;
    if (!((access_offset(lo) == -1 && access_offset(hi) == 4) ||
          access_offset(lo) == 0 ||
          access_offset(lo) == 4)) {
        return 0;
    }
    if (!can_merge_pair(pc, p)) {
        return 0;
    }
    switch (lo->op) {
        case PC_LDR:
            newop = access_offset(lo) == 4 ? PC_LDMIB_4 : PC_LDMIA_4;
            break;
        case PC_T_LDR_5:
            newop = PC_T_LDMIA;
            break;
        case PC_T_LDR_4:
            if (access_offset(lo) == 4) {
                return 0;
            }
            newop = PC_T_LDMIA;
            break;
        case PC_STR:
            newop = access_offset(lo) == 4 ? PC_STMIB_4 : PC_STMIA_4;
            break;
        case PC_T_STR_2:
            // the Thumb stores do not merge
            return 0;
        case PC_T_STR:
            // the original asks for the offset, then does not merge either way
            if (access_offset(lo) == 4) {
                return 0;
            }
            return 0;
        case PC_LDMIB_4:
            newop = access_offset(hi) == 0 ? PC_LDMIA_4 : PC_LDMIB_4;
            break;
        case PC_STMIB_4:
            newop = access_offset(hi) == 0 ? PC_STMIA_4 : PC_STMIB_4;
            break;
        case PC_LDMIA_4:
        case PC_STMIA_4:
        case PC_T_LDMIA:
        case PC_T_STMIA:
            newop = lo->op;
            break;
        default:
            return 0;
    }
    kind = lo->args[1].kind;
    if (kind == 2) {
        mask = (1 << hi->args[0].data.reg.reg) | lo->args[1].data.imm.value;
    } else if (hi->args[1].kind == 2) {
        // the original reads hi->args[0] here, not the register list in hi->args[1]
        mask = (1 << lo->args[0].data.reg.reg) | hi->args[0].data.imm.value;
    } else {
        mask = (1 << lo->args[0].data.reg.reg) | (1 << hi->args[0].data.reg.reg);
    }
    if (b137_data_0063D594 && !((1 << lo->args[1].data.reg.reg) & mask)) {
        return 0;
    }
    if (kind == 2) {
        m = emitpcodebefore(anchor, newop, lo->args[0].data.reg.reg, mask);
        DEFPCODE(&m->args[0]) = DEFPCODE(&pc->args[0]);
    } else if (lo->unk2B != 0xC) {
        m = emitpcodebefore(hi, newop, hi->args[1].data.reg.reg, mask);
        DEFPCODE(&m->args[0]) = DEFPCODE(&hi->args[1]);
    } else {
        m = emitpcodebefore(anchor, newop, lo->args[1].data.reg.reg, mask);
        DEFPCODE(&m->args[0]) = DEFPCODE(&pc->args[1]);
    }
    m->flags |= MEMFLAGS(pc);
    m->flags |= MEMFLAGS(p);
    m->alias = pc->alias;
    merge_alias(m, p);
    switch (m->op) {
        case PC_STMIA_4:
        case PC_STMIB_4:
        case PC_T_STMIA:
            // the original records every match on m->args[2], whichever operand matched
            // the original also searches the register lists of p and pc (kind 2) in loops over
            // their args[2..] that never run (see can_move_across: MW leaves a loop
            // for (k = argCount - 2; k--;) at once when argCount >= 3, as every ldm/stm has)
            for (op = m->args + 2, n = m->argCount - 2; n--; op++) {
                if (p->args[1].kind == 2) {
                } else if (op->data.reg.reg == p->args[0].data.reg.reg) {
                    DEFPCODE(&m->args[2]) = DEFPCODE(&p->args[0]);
                }
                if (pc->args[1].kind == 2) {
                } else if (op->data.reg.reg == pc->args[0].data.reg.reg) {
                    DEFPCODE(&m->args[2]) = DEFPCODE(&pc->args[0]);
                }
            }
            break;
    }
    deletepcode(lo);
    deletepcode(hi);
    return 1;
}

// 0x58CF90 fuse_smlabb_smulbb_to_smlad: add rd, rn, (smlabb (smulbb)) -> two pkhbt and an smlad
static int fuse_smlabb_smulbb_to_smlad(PCode* pc) {
    PCode* mla;
    PCode* mul;
    PCode* pk1;
    PCode* pk2;
    PCode* smlad;

    if (pc->unk2B != 2) {
        return 0;
    }
    mla = DEFPCODE(&pc->args[2]);
    if (mla->op != PC_SMLABB) {
        return 0;
    }
    mul = DEFPCODE(&mla->args[3]);
    if (mul->op != PC_SMULBB) {
        return 0;
    }
    if (defined_between(mla, mul, &mla->args[1]) || defined_between(mla, mul, &mul->args[2])) {
        return 0;
    }
    pk1 = emitpcodebefore(
        mul,
        PC_PKHBT,
        mul->args[0].data.reg.reg,
        mla->args[1].data.reg.reg,
        3,
        mul->args[1].data.reg.reg,
        16
    );
    DEFPCODE(&pk1->args[1]) = DEFPCODE(&mul->args[1]);
    DEFPCODE(&pk1->args[2]) = DEFPCODE(&mul->args[2]);
    pk2 = emitpcodebefore(
        mla,
        PC_PKHBT,
        mla->args[0].data.reg.reg,
        mla->args[2].data.reg.reg,
        3,
        mul->args[2].data.reg.reg,
        16
    );
    DEFPCODE(&pk2->args[1]) = DEFPCODE(&mla->args[1]);
    DEFPCODE(&pk2->args[2]) = DEFPCODE(&mla->args[2]);
    smlad = emitpcodebefore(
        pc,
        PC_SMLAD,
        pc->args[0].data.reg.reg,
        pk1->args[0].data.reg.reg,
        pk2->args[0].data.reg.reg,
        pc->args[1].data.reg.reg
    );
    DEFPCODE(&smlad->args[1]) = DEFPCODE(&pk1->args[0]);
    DEFPCODE(&smlad->args[2]) = DEFPCODE(&pk2->args[0]);
    DEFPCODE(&smlad->args[3]) = DEFPCODE(&pc->args[1]);
    smlad->flags |= (int)(pc->flags & 0x188E0);
    deletepcode(pc);
    deletepcode(mla);
    deletepcode(mul);
    return 1;
}

// 0x58D0F0 same_mem_operand: both operands are memory operands of the same object and offset
static int same_mem_operand(PCodeArg* a, PCodeArg* b) {
    if (a->kind != 4 || b->kind != 4) {
        return 0;
    }
    if (b->data.mem.obj != a->data.mem.obj) {
        return 0;
    }
    if (b->data.mem.offset != a->data.mem.offset) {
        return 0;
    }
    return 1;
}

// 0x58D130 thumb_same_address: do the Thumb loads/stores a and b (b before a) access the same address?
static int thumb_same_address(PCode* a, PCode* b) {
    if (defined_between(a, b, &b->args[1]) || store_between(a, b, 1)) {
        return 0;
    }
    switch (a->op) {
        case PC_T_LDR_9:
        case PC_T_STR_4:
            if (a->args[2].kind == 2 && b->args[2].kind == 2) {
                return a->args[2].data.imm.value == b->args[2].data.imm.value;
            }
            if (a->args[2].kind == 4 && b->args[2].kind == 4) {
                return same_mem_operand(&a->args[2], &b->args[2]);
            }
            return 0;
        case PC_T_LDR_4:
        case PC_T_LDRB:
        case PC_T_LDRH:
        case PC_T_STR:
        case PC_T_STRB:
        case PC_T_STRH:
            if (a->args[2].kind == 2 && b->args[2].kind == 2) {
                return a->args[1].data.reg.reg == b->args[1].data.reg.reg &&
                    a->args[2].data.imm.value == b->args[2].data.imm.value;
            }
            if (a->args[2].kind == 4 && b->args[2].kind == 4) {
                return same_mem_operand(&a->args[2], &b->args[2]);
            }
            return 0;
        case PC_T_LDR_5:
        case PC_T_LDRB_2:
        case PC_T_LDRH_2:
        case PC_T_STR_2:
        case PC_T_STRB_2:
        case PC_T_STRH_2:
            return a->args[1].data.reg.reg == b->args[1].data.reg.reg;
        case PC_T_LDRB_3:
        case PC_T_LDRH_3:
        case PC_T_LDRSB:
        case PC_T_LDRSH:
        case PC_T_STRB_3:
        case PC_T_STRH_3:
            if (defined_between(a, b, &b->args[2]) || used_between(a, b, &b->args[2])) {
                return 0;
            }
            return a->args[1].data.reg.reg == b->args[1].data.reg.reg &&
                a->args[2].data.reg.reg == b->args[2].data.reg.reg;
        default:
            return 0;
    }
}

// 0x58D290 arm_same_address: do the ARM loads/stores a and b (b before a) access the same address?
static int arm_same_address(PCode* a, PCode* b) {
    if (a->unk2B != b->unk2B) {
        return 0;
    }
    if (defined_between(a, b, &b->args[1]) || store_between(a, b, 1)) {
        return 0;
    }
    switch (a->unk2B) {
        case 0x0C:
            if (a->args[2].kind == 2 && b->args[2].kind == 2) {
                return a->args[1].data.reg.reg == b->args[1].data.reg.reg &&
                    a->args[2].data.imm.value == b->args[2].data.imm.value;
            }
            // (sic) a's kind twice
            if (a->args[2].kind == 4 && a->args[2].kind == 4) {
                return same_mem_operand(&a->args[2], &b->args[2]);
            }
            return 0;
        case 0x0D:
        case 0x0E:
        case 0x17:
        case 0x18:
            if (defined_between(a, b, &b->args[2])) {
                return 0;
            }
            return a->args[1].data.reg.reg == b->args[1].data.reg.reg &&
                a->args[2].data.reg.reg == b->args[2].data.reg.reg;
        case 0x0F:
        case 0x10:
        case 0x11:
        case 0x12:
        case 0x13:
        case 0x14:
        case 0x15:
        case 0x16:
            if (defined_between(a, b, &b->args[2])) {
                return 0;
            }
            return a->args[1].data.reg.reg == b->args[1].data.reg.reg &&
                a->args[2].data.reg.reg == b->args[2].data.reg.reg &&
                a->args[3].data.imm.value == b->args[3].data.imm.value;
        default:
            return 0;
    }
}

// 0x58D3F0 same_address: thumb_same_address for Thumb, arm_same_address for ARM
static int same_address(PCode* a, PCode* b) {
    if (b137_data_0063D594) {
        return thumb_same_address(a, b);
    }
    return arm_same_address(a, b);
}

// 0x58D420 load_store_pair_same_address: is a a load and b the matching store (same width) to the same
// address, neither volatile? swapped: compare the addresses the other way round
static int load_store_pair_same_address(PCode* a, PCode* b, Boolean swapped) {
    if ((a->flags & 0x80) || (b->flags & 0x80)) {
        return 0;
    }
    switch (a->op) {
        case PC_LDR:
            if (b->op != PC_STR) {
                return 0;
            }
            break;
        case PC_LDRH:
        case PC_LDRSH:
            if (b->op != PC_STRH) {
                return 0;
            }
            break;
        case PC_LDRB:
        case PC_LDRSB:
            if (b->op != PC_STRB) {
                return 0;
            }
            break;
        case PC_T_LDRB:
            if (b->op != PC_T_STRB) {
                return 0;
            }
            break;
        case PC_T_LDRB_2:
            if (b->op != PC_T_STRB_2) {
                return 0;
            }
            break;
        case PC_T_LDRB_3:
        case PC_T_LDRSB:
            if (b->op != PC_T_STRB_3) {
                return 0;
            }
            break;
        case PC_T_LDRH:
            if (b->op != PC_T_STRH) {
                return 0;
            }
            break;
        case PC_T_LDRH_2:
            if (b->op != PC_T_STRH_2) {
                return 0;
            }
            break;
        case PC_T_LDRH_3:
        case PC_T_LDRSH:
            if (b->op != PC_T_STRH_3) {
                return 0;
            }
            break;
        case PC_T_LDR_4:
            if (b->op != PC_T_STR) {
                return 0;
            }
            break;
        case PC_T_LDR_5:
            if (b->op != PC_T_STR_2) {
                return 0;
            }
            break;
        case PC_T_LDR_6:
            if (b->op != PC_T_STR_3) {
                return 0;
            }
            break;
        case PC_T_LDR_9:
            if (b->op != PC_T_STR_4) {
                return 0;
            }
            break;
        case PC_LDRD:
            if (b->op != PC_STRD) {
                return 0;
            }
            break;
        default:
            return 0;
    }
    if (swapped) {
        return same_address(b, a);
    }
    return same_address(a, b);
}

// 0x58D5F0 same_load: does the earlier load b read what the load a reads (same opcode and address,
// b's result not a's address register)?
static int same_load(PCode* a, PCode* b) {
    switch (a->op) {
        case PC_LDR:
        case PC_LDRB:
        case PC_LDRH:
        case PC_LDRSB:
        case PC_LDRSH:
        case PC_LDRD:
            switch (b->unk2B) {
                case 0x0C:
                    if (b->args[0].data.reg.reg == a->args[1].data.reg.reg) {
                        return 0;
                    }
                    if (a->op != b->op) {
                        return 0;
                    }
                    break;
                case 0x0D:
                case 0x0E:
                case 0x0F:
                case 0x10:
                case 0x11:
                case 0x12:
                case 0x13:
                case 0x14:
                case 0x15:
                case 0x16:
                case 0x17:
                case 0x18:
                    if (b->args[0].data.reg.reg == a->args[1].data.reg.reg) {
                        return 0;
                    }
                    if (b->args[0].data.reg.reg == a->args[2].data.reg.reg) {
                        return 0;
                    }
                    if (a->op != b->op) {
                        return 0;
                    }
                    break;
                default:
                    return 0;
            }
            // fall through: the same checks again
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
            if (b->args[0].data.reg.reg == a->args[1].data.reg.reg) {
                return 0;
            }
            if (a->op == b->op) {
                return same_address(a, b);
            }
            return 0;
        case PC_T_LDRB_3:
        case PC_T_LDRSB:
        case PC_T_LDRSH:
            if (b->args[0].data.reg.reg == a->args[1].data.reg.reg) {
                return 0;
            }
            if (b->args[0].data.reg.reg == a->args[2].data.reg.reg) {
                return 0;
            }
            if (a->op == b->op) {
                return same_address(a, b);
            }
            return 0;
        default:
            return 0;
    }
}

// 0x58D710 load_already_extended: is the value of def already what the extending load pc would give
// (value_extension: its size and extension)?
static int load_already_extended(PCode* pc, PCode* def) {
    int byte;
    int half;
    int zext;
    int sext;

    if (!value_extension(def, &byte, &half, &zext, &sext)) {
        return 0;
    }
    switch (pc->op) {
        case PC_LDRH:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
            return half && zext;
        case PC_LDRSH:
        case PC_T_LDRSH:
            return half && sext;
        case PC_LDRB:
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
            return byte && zext;
        case PC_LDRSB:
        case PC_T_LDRSB:
            return byte && sext;
        default:
            return 0;
    }
}

// 0x58D7F0 shift_pair_to_mov: mov rd, (lsl x, rn, #n) lsr/asr #n (n 16 or 24) of an rn already that
// small -> mov rd, rn
static int shift_pair_to_mov(PCode* pc) {
    PCode* lsl;
    PCode* mov;
    int byte;
    int half;
    int zext;
    int sext;
    Boolean c;

    if (!(lsl = mov_extend_pair(pc, &c))) {
        return 0;
    }
    if (!value_extension(DEFPCODE(&lsl->args[1]), &byte, &half, &zext, &sext)) {
        return 0;
    }
    if (used_between(pc, lsl, &lsl->args[0])) {
        return 0;
    }
    if (pc->args[2].data.imm.value == 24) {
        if (!byte) {
            return 0;
        }
        if (pc->unk2B == 7 && !sext) {
            return 0;
        }
        if (!zext) {
            return 0;
        }
    } else {
        if (pc->unk2B == 7 && !sext && !byte) {
            return 0;
        }
        if (!zext && !byte) {
            return 0;
        }
    }
    mov = emitpcodebefore(pc, PC__MOV, pc->args[0].data.reg.reg, lsl->args[1].data.reg.reg);
    DEFPCODE(&mov->args[1]) = DEFPCODE(&lsl->args[1]);
    mov->flags |= (int)(pc->flags & 0x188E0);
    if (mov->args[0].data.reg.reg == lsl->args[0].data.reg.reg) {
        deletepcode(lsl);
    }
    deletepcode(pc);
    return 1;
}

// 0x58D930 thumb_shift_pair_to_mov: lsr/asr rd, (lsl x, rn, #n), #n (n 16 or 24) of an rn already
// that small -> mov rd, rn (Thumb)
static int thumb_shift_pair_to_mov(PCode* pc) {
    PCode* lsl;
    PCode* mov;
    int byte;
    int half;
    int zext;
    int sext;

    if (!(lsl = t_extend_pair(pc))) {
        return 0;
    }
    if (!value_extension(DEFPCODE(&lsl->args[1]), &byte, &half, &zext, &sext)) {
        return 0;
    }
    if (used_between(pc, lsl, &lsl->args[0])) {
        return 0;
    }
    if (pc->args[2].data.imm.value == 24) {
        if (!byte) {
            return 0;
        }
        if (pc->op == PC_T_ASR && !sext) {
            return 0;
        }
        if (!zext) {
            return 0;
        }
    } else {
        if (pc->op == PC_T_ASR && !sext && !byte) {
            return 0;
        }
        if (!zext && !byte) {
            return 0;
        }
    }
    if (pc->args[0].data.reg.reg == lsl->args[1].data.reg.reg) {
        return 0;
    }
    mov = emitpcodebefore(pc, PC_T_MOV, pc->args[0].data.reg.reg, lsl->args[1].data.reg.reg);
    DEFPCODE(&mov->args[1]) = DEFPCODE(&lsl->args[1]);
    mov->flags |= (int)(pc->flags & 0x188E0);
    deletepcode(lsl);
    deletepcode(pc);
    return 1;
}

// 0x58DA80 redundant_extend: an extension (uxtb/uxth/sxtb/sxth, Thumb or ARM, or and #0xFF) of a value
// already extended that way -> a copy
static int redundant_extend(PCode* pc) {
    PCode* mov;
    int byte;
    int half;
    int zext;
    int sext;

    if (value_extension(DEFPCODE(&pc->args[1]), &byte, &half, &zext, &sext)) {
        switch (pc->op) {
            case PC_UXTH:
            case PC_T_UXTH:
                if (!zext) {
                    return 0;
                }
                break;
            case PC_SXTH:
            case PC_T_SXTH:
                if (!sext) {
                    return 0;
                }
                break;
            case PC_AND:
                if (pc->unk2B != 1 || pc->args[2].data.imm.value != 0xFF) {
                    return 0;
                }
            case PC_UXTB:
            case PC_T_UXTB:
                if (!zext || !byte) {
                    return 0;
                }
                break;
            case PC_SXTB:
            case PC_T_SXTB:
                if (!sext || !byte) {
                    return 0;
                }
                break;
            default:
                return 0;
        }
        if (b137_data_0063D594) {
            mov = emitpcodebefore(pc, PC_T_CPY, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        } else {
            mov = emitpcodebefore(pc, PC__MOV, pc->args[0].data.reg.reg, pc->args[1].data.reg.reg);
        }
        DEFPCODE(&mov->args[1]) = DEFPCODE(&pc->args[1]);
        mov->flags |= (int)(pc->flags & 0x188E0);
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x58DBE0 dead_store: an earlier store in the block to the same address, with no call or possibly
// aliasing access between, is deleted
static int dead_store(PCode* pc) {
    PCode* p;

    if (pc->cond != COND_AL) {
        return 0;
    }
    if ((pc->flags & 0x20) && !pc->alias) {
        return 0;
    }
    if (pc->flags & 0x80) {
        return 0;
    }
    for (p = pc->prevPCode; p; p = p->prevPCode) {
        if (p->block != pc->block || (p->flags & 8)) {
            return 0;
        }
        if ((p->flags & 0x20) && !p->alias) {
            return 0;
        }
        if (p->op == pc->op && same_address(pc, p)) {
            break;
        }
        if (pc->alias && p->alias && b137_func_00559DC0(pc, p)) {
            return 0;
        }
    }
    if (p) {
        deletepcode(p);
        return 1;
    }
    return 0;
}

// 0x58DCB0 forward_store_to_load: a load from where an earlier store in the block (no call between)
// wrote -> a copy (or an extension) of the stored register; or a copy of the stored value's own
// definition when that is already extended the load's way
static int forward_store_to_load(PCode* pc) {
    PCode* p;
    PCode* src;
    PCode* q;
    SInt16 op;

    if (pc->flags & 0x80) {
        return 0;
    }
    for (p = pc->prevPCode; p; p = p->prevPCode) {
        if (p->block != pc->block || (p->flags & 8)) {
            p = NULL;
            break;
        }
        if (load_store_pair_same_address(pc, p, 0)) {
            break;
        }
    }
    if (!p) {
        return 0;
    }
    if (defined_between(pc, p, &p->args[0])) {
        return 0;
    }
    if ((p->cond != COND_AL || pc->cond != COND_AL) && p->cond != pc->cond) {
        return 0;
    }
    src = DEFPCODE(&p->args[0]);
    if (load_already_extended(pc, src) && !defined_between(pc, src, &src->args[0])) {
        if (b137_data_0063D594) {
            if (PROCESSOR_FLAGS & 0x8000000) {
                p = b137_func_00501620(pc->args[0].data.reg.reg, src->args[0].data.reg.reg, 1);
                insertpcodebefore(pc, p);
            } else {
                // the Thumb copy sets the condition codes: none may be read before they are set again
                for (q = pc->nextPCode; q; q = q->nextPCode) {
                    if (q->flags & 0x400) {
                        return 0;
                    }
                    if (q->flags & 0x200) {
                        break;
                    }
                }
                p = b137_func_00501620(pc->args[0].data.reg.reg, src->args[0].data.reg.reg, 0);
                insertpcodebefore(pc, p);
            }
        } else {
            p = emitpcodebefore(pc, PC__MOV, pc->args[0].data.reg.reg, src->args[0].data.reg.reg);
        }
    } else if (PROCESSOR_FLAGS & 0x8000000) {
        src = p;
        switch (pc->op) {
            case PC_LDR:
                op = PC__MOV;
                break;
            case PC_LDRH:
                op = PC_UXTH;
                break;
            case PC_LDRSH:
                op = PC_SXTH;
                break;
            case PC_LDRB:
                op = PC_UXTB;
                break;
            case PC_LDRSB:
                op = PC_SXTB;
                break;
            case PC_T_LDR_4:
                op = PC_T_CPY;
                break;
            case PC_T_LDR_9:
                op = PC_T_CPY;
                break;
            case PC_T_LDRB:
                op = PC_T_UXTB;
                break;
            case PC_T_LDRH:
                op = PC_T_UXTH;
                break;
            case PC_T_LDRB_2:
                op = PC_T_UXTB;
                break;
            case PC_T_LDR_5:
                op = PC_T_CPY;
                break;
            case PC_T_LDRH_2:
                op = PC_T_UXTH;
                break;
            case PC_T_LDRB_3:
                op = PC_T_UXTB;
                break;
            case PC_T_LDRSB:
                op = PC_T_SXTB;
                break;
            case PC_T_LDRH_3:
                op = PC_T_UXTH;
                break;
            case PC_T_LDRSH:
                op = PC_T_SXTH;
                break;
            default:
                return 0;
        }
        if (b137_data_0063D594 || op == PC__MOV) {
            p = emitpcodebefore(pc, op, pc->args[0].data.reg.reg, p->args[0].data.reg.reg);
        } else {
            p = emitpcodebefore(pc, op, pc->args[0].data.reg.reg, 2, p->args[0].data.reg.reg);
        }
    } else {
        src = p;
        switch (pc->op) {
            case PC_LDRB:
                p = emitpcodebefore(
                    pc, PC_AND, pc->args[0].data.reg.reg, p->args[0].data.reg.reg, 1, 0xFF
                );
                break;
            case PC_LDR:
            case PC_T_LDR_4:
            case PC_T_LDR_5:
            case PC_T_LDR_6:
            case PC_T_LDR_9:
                if (b137_data_0063D594) {
                    if (PROCESSOR_FLAGS & 0x8000000) {
                        p = b137_func_00501620(
                            pc->args[0].data.reg.reg, p->args[0].data.reg.reg, 1
                        );
                        insertpcodebefore(pc, p);
                    } else {
                        for (q = pc->nextPCode; q; q = q->nextPCode) {
                            if (q->flags & 0x400) {
                                return 0;
                            }
                            if (q->flags & 0x200) {
                                break;
                            }
                        }
                        p = b137_func_00501620(
                            pc->args[0].data.reg.reg, p->args[0].data.reg.reg, 0
                        );
                        insertpcodebefore(pc, p);
                    }
                } else {
                    p = emitpcodebefore(
                        pc, PC__MOV, pc->args[0].data.reg.reg, p->args[0].data.reg.reg
                    );
                }
                break;
            default:
                return 0;
        }
    }
    DEFPCODE(&p->args[1]) = src;
    p->flags |= (int)(pc->flags & 0x188E0);
    deletepcode(pc);
    return 1;
}

// 0x58E090 encode_arm_imm: the ARM rotated-immediate encoding of value (rotation << 8 | imm8), or -1
static int encode_arm_imm(UInt32 value) {
    int i;
    UInt32 orig;

    orig = value;
    for (i = 0; i < 16; i++) {
        if (!(value & 0xFFFFFF00)) {
            if (orig != ((value << (32 + i * -2)) | (value >> (i * 2)))) {
                return -1;
            }
            return (i << 8) | value;
        }
        value = (value >> 30) | (value << 2);
    }
    return -1;
}

// 0x58E100 combine_orr_imm: orr rd, (orr rt, rn, #a), #b -> orr rd, rn, #(a|b) when that encodes
static int combine_orr_imm(PCode* pc) {
    PCode* def;
    PCode* orr;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != pc->op || def->unk2B != pc->unk2B || def->unk2B != 1) {
        return 0;
    }
    if (encode_arm_imm(def->args[2].data.imm.value | pc->args[2].data.imm.value) == -1) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1]) || used_between(pc, def, &def->args[0])) {
        return 0;
    }
    if (pc->args[2].data.imm.value == (pc->args[2].data.imm.value | def->args[2].data.imm.value) &&
        pc->args[1].data.reg.reg == def->args[1].data.reg.reg) {
        // nothing to add: pc goes when dead (and still reports no change)
        if (!bitvectorgetbit(pc->args[0].data.reg.reg, liveness[0].current)) {
            deletepcode(pc);
        }
        return 0;
    }
    orr = emitpcodebefore(
        pc,
        pc->op,
        pc->args[0].data.reg.reg,
        def->args[1].data.reg.reg,
        pc->unk2B,
        pc->args[2].data.imm.value | def->args[2].data.imm.value
    );
    DEFPCODE(&orr->args[1]) = DEFPCODE(&def->args[1]);
    if (def->args[0].data.reg.reg == pc->args[0].data.reg.reg ||
        def->args[0].data.reg.reg == def->args[1].data.reg.reg) {
        deletepcode(def);
    }
    deletepcode(pc);
    return 1;
}

// 0x58E210 thumb_copyq_to_mov: before coloring, a Thumb copy through ip (copyq) -> a plain mov,
// which sets the condition codes: only when nothing reads them before they are set again
static int thumb_copyq_to_mov(PCode* pc) {
    PCode* q;

    if (coloring) {
        return 0;
    }
    for (q = pc->nextPCode; q; q = q->nextPCode) {
        if (q->flags & 0x400) {
            return 0;
        }
        if (q->flags & 0x200) {
            break;
        }
    }
    pc->op = PC_T_MOV;
    pc->flags |= 0x200;
    return 1;
}

// 0x58E260 split_ldconst_operand: op rd, rn, (ldconst rt, #k) with k two rotated imm8 pieces ->
// op rd, rn, #(k - low); op rd, rd, #low
static int split_ldconst_operand(PCode* pc) {
    PCode* def;
    PCode* p;
    UInt32 low;

    if (pc->unk2B != 2) {
        return 0;
    }
    def = DEFPCODE(&pc->args[2]);
    if (def->op != PC_LDCONST) {
        return 0;
    }
    if (!(low = low_rotated_imm8(def->args[1].data.imm.value))) {
        return 0;
    }
    p = emitpcodebefore(
        pc,
        pc->op,
        pc->args[0].data.reg.reg,
        pc->args[1].data.reg.reg,
        1,
        def->args[1].data.imm.value & ~low
    );
    DEFPCODE(&p->args[1]) = DEFPCODE(&pc->args[1]);
    p = emitpcodebefore(pc, pc->op, pc->args[0].data.reg.reg, pc->args[0].data.reg.reg, 1, low);
    DEFPCODE(&p->args[1]) = p->prevPCode;
    deletepcode(pc);
    return 1;
}

// 0x58E300 ldconst_to_mov: ldconst rd, #k -> mov rd, #k, mvn rd, #~k, or mov rd, #-k; rsb rd, rd, #0
static int ldconst_to_mov(PCode* pc) {
    if (is_rotated_imm8(pc->args[1].data.imm.value)) {
        emitpcodebefore(pc, PC_MOV, pc->args[0].data.reg.reg, 1, pc->args[1].data.imm.value);
        deletepcode(pc);
        return 1;
    }
    if (is_rotated_imm8(~pc->args[1].data.imm.value)) {
        emitpcodebefore(pc, PC_MVN, pc->args[0].data.reg.reg, 1, ~pc->args[1].data.imm.value);
        deletepcode(pc);
        return 1;
    }
    if (is_rotated_imm8(-pc->args[1].data.imm.value)) {
        emitpcodebefore(pc, PC_MOV, pc->args[0].data.reg.reg, 1, -pc->args[1].data.imm.value);
        emitpcodebefore(pc, PC_RSB, pc->args[0].data.reg.reg, pc->args[0].data.reg.reg, 1, 0);
        deletepcode(pc);
        return 1;
    }
    return 0;
}

// 0x58E3E0 thumb_ldconst_to_mov: before coloring, when the condition codes are free, a Thumb
// ldconst rd, #k -> mov rd, #k; or mov #~k + mvn; or mov #-k + neg; or mov #k8 + lsl for a
// shifted imm8
static int thumb_ldconst_to_mov(PCode* pc) {
    SInt32 value;
    SInt32 v;
    UInt32 u;
    UInt32 shift;
    PCode* q;
    PCode* p;

    value = pc->args[1].data.imm.value;
    if (coloring) {
        return 0;
    }
    for (q = pc->nextPCode; q; q = q->nextPCode) {
        if (q->flags & 0x400) {
            return 0;
        }
        if (q->flags & 0x200) {
            break;
        }
    }
    if (value >= 0 && value <= 0xFF) {
        emitpcodebefore(pc, PC_T_MOV_2, pc->args[0].data.reg.reg, value);
        deletepcode(pc);
        return 1;
    }
    v = ~value;
    if (v >= 0 && v <= 0xFF) {
        emitpcodebefore(pc, PC_T_MOV_2, pc->args[0].data.reg.reg, v);
        p = emitpcodebefore(pc, PC_T_MVN, pc->args[0].data.reg.reg, pc->args[0].data.reg.reg);
        DEFPCODE(&p->args[1]) = p->prevPCode;
        deletepcode(pc);
        return 1;
    }
    v = -value;
    if (v >= 0 && v <= 0xFF) {
        emitpcodebefore(pc, PC_T_MOV_2, pc->args[0].data.reg.reg, v);
        p = emitpcodebefore(pc, PC_T_NEG, pc->args[0].data.reg.reg, pc->args[0].data.reg.reg);
        DEFPCODE(&p->args[1]) = p->prevPCode;
        deletepcode(pc);
        return 1;
    }
    u = value;
    if (is_rotated_imm8(u) && (!(value & 0xFF) || !(value & 0xFF000000))) {
        for (shift = 0; shift < 32; shift += 2) {
            if (!(u & 0xFFFFFF00)) {
                p = emitpcodebefore(pc, PC_T_MOV_2, pc->args[0].data.reg.reg, u);
                p = emitpcodebefore(
                    pc, PC_T_LSL, pc->args[0].data.reg.reg, p->args[0].data.reg.reg, 32 - shift
                );
                DEFPCODE(&p->args[1]) = p->prevPCode;
                deletepcode(pc);
                return 1;
            }
            u = (u >> 30) | (u << 2);
        }
    }
    return 0;
}

// 0x58E590 thumb_mov_through_mov: mov hd, (mov rt, hm) -> mov hd, hm (high-register mov, cpy on
// ARMv6, or a flag-setting Thumb mov when no flag setter lies between); dropped when hd is hm
static int thumb_mov_through_mov(PCode* pc) {
    PCode* def;
    PCode* p;

    def = DEFPCODE(&pc->args[1]);
    if (def->op != PC_T_MOV_3 || def->args[0].data.reg.reg != pc->args[1].data.reg.reg) {
        return 0;
    }
    if (defined_between(pc, def, &def->args[1])) {
        return 0;
    }
    if (pc->args[0].data.reg.reg != def->args[1].data.reg.reg) {
        if ((pc->args[0].data.reg.reg >= 8 && pc->args[0].data.reg.reg <= 15) ||
            (def->args[1].data.reg.reg >= 8 && def->args[1].data.reg.reg <= 15)) {
            p = emitpcodebefore(
                pc, PC_T_MOV_3, pc->args[0].data.reg.reg, def->args[1].data.reg.reg
            );
        } else if (PROCESSOR_FLAGS & 0x8000000) {
            p = emitpcodebefore(pc, PC_T_CPY, pc->args[0].data.reg.reg, def->args[1].data.reg.reg);
        } else {
            if (flags_set_between(pc, def)) {
                return 0;
            }
            p = emitpcodebefore(pc, PC_T_MOV, pc->args[0].data.reg.reg, def->args[1].data.reg.reg);
        }
        DEFPCODE(&p->args[1]) = DEFPCODE(&def->args[1]);
    }
    deletepcode(pc);
    return 1;
}

#if ARM_SINCE(137) // b131 and b136 keep the mla by zero of a 64-bit multiply by a constant
// 0x58E680 mla_by_zero: mla rd, rm, rs, rd with rm or rs set to 0 (mov #0) -> deleted
static int mla_by_zero(PCode* pc) {
    PCode* a;
    PCode* b;

    a = DEFPCODE(&pc->args[1]);
    b = DEFPCODE(&pc->args[2]);
    if (pc->args[0].data.reg.reg != pc->args[3].data.reg.reg) {
        return 0;
    }
    if ((a && a->op == PC_MOV && a->unk2B == 1 && a->args[1].data.imm.value == 0) ||
        (b && b->op == PC_MOV && b->unk2B == 1 && b->args[1].data.imm.value == 0)) {
        deletepcode(pc);
        return 1;
    }
    return 0;
}
#endif

// 0x58E6F0
void install_peephole_patterns(void) {
    install_pattern(PC_IANDI, andi_to_ext);
    install_pattern(PC_IEXTB, extb_of_ldb);
    install_pattern(PC_IEXTH, exth_of_ldh);
    install_pattern(PC_IEXTBU, extb_of_ldb);
    install_pattern(PC_IEXTBU, extbu_of_rsub255);
    install_pattern(PC_IEXTHU, exth_of_ldh);
#if ARM_BEFORE(126) // b114 also for iEXTB
    install_pattern(PC_IEXTB, exth_of_shri);
#endif
    install_pattern(PC_IEXTH, exth_of_shri);
    install_pattern(PC_ISTB, store_of_ext);
    install_pattern(PC_ISTBD, store_of_ext);
    install_pattern(PC_ISTBX, store_of_ext);
    install_pattern(PC_ISTH, store_of_ext);
    install_pattern(PC_ISTHD, store_of_ext);
    install_pattern(PC_ISTHX, store_of_ext);
    install_pattern(PC_ILDBD, indexed_of_add);
    install_pattern(PC_ILDHD, indexed_of_add);
    install_pattern(PC_ILDWD, indexed_of_add);
    install_pattern(PC_ISTBD, indexed_of_add);
    install_pattern(PC_ISTHD, indexed_of_add);
    install_pattern(PC_ISTWD, indexed_of_add);
    install_pattern(PC_ILDBD, offset_of_addi);
    install_pattern(PC_ILDHD, offset_of_addi);
    install_pattern(PC_ILDWD, offset_of_addi);
    install_pattern(PC_ISTBD, offset_of_addi);
    install_pattern(PC_ISTHD, offset_of_addi);
    install_pattern(PC_ISTWD, offset_of_addi);
    install_pattern(PC_IORI, ori_of_andi);
    if (!b137_data_0063D594) {
        install_pattern(PC_ILDWX, scaled_of_shli);
    }
    if (!b137_data_0063D594) {
        install_pattern(PC_ISTWX, scaled_of_shli);
    }
    if (!b137_data_0063D594) {
        install_pattern(PC_LMUL, lmul_of_extensions);
        install_pattern(PC_LADD, fold_lmul32_into_ladd);
    }
    install_pattern(PC_ISHLI, shli_of_andi);
#if ARM_BEFORE(126)
    install_pattern(PC_IBCONDI, ibcondi_of_postdec);
#endif
    install_pattern(PC_ADD, add_mul_to_mla);
    if (PROCESSOR_FLAGS & 0x20000000) {
        install_pattern(PC_ADD, add_smulbb_to_smlabb);
        install_pattern(PC_MUL, mul_to_smulbb);
        install_pattern(PC_SMULBB, smul_skip_extends);
        install_pattern(PC_SMLABB, smul_skip_extends);
    }
    install_pattern(PC_T_ADD, thumb_str_add4_to_stmia);
    install_pattern(PC_T_ADD_2, thumb_str_add4_to_stmia);
    install_pattern(PC_T_LDCONST, thumb_ldconst_to_mov);
    install_pattern(PC_LDCONST, ldconst_to_mov);
    install_pattern(PC_LDR, fold_shift_into_index);
    install_pattern(PC_LDRB, fold_shift_into_index);
    install_pattern(PC_STR, fold_shift_into_index);
    install_pattern(PC_STRB, fold_shift_into_index);
    install_pattern(PC_LDR, fold_add_into_address);
    install_pattern(PC_LDRB, fold_add_into_address);
    install_pattern(PC_STR, fold_add_into_address);
    install_pattern(PC_STRB, fold_add_into_address);
    install_pattern(PC_LDRH, fold_add_into_address_h);
    install_pattern(PC_LDRSB, fold_add_into_address_h);
    install_pattern(PC_LDRSH, fold_add_into_address_h);
    install_pattern(PC_STRH, fold_add_into_address_h);
    install_pattern(PC_T_LDRB, thumb_fold_add_into_address);
    install_pattern(PC_T_STRB, thumb_fold_add_into_address);
    install_pattern(PC_T_LDRH, thumb_fold_add_into_address);
    install_pattern(PC_T_STRH, thumb_fold_add_into_address);
    install_pattern(PC_T_LDR_4, thumb_fold_add_into_address);
    install_pattern(PC_T_STR, thumb_fold_add_into_address);
    install_pattern(PC_T_LDRB, thumb_fold_addi_into_offset);
    install_pattern(PC_T_STRB, thumb_fold_addi_into_offset);
    install_pattern(PC_T_LDRH, thumb_fold_addi_into_offset);
    install_pattern(PC_T_STRH, thumb_fold_addi_into_offset);
    install_pattern(PC_T_LDR_4, thumb_fold_addi_into_offset);
    install_pattern(PC_T_STR, thumb_fold_addi_into_offset);
    install_pattern(PC_LDR, pre_increment);
    install_pattern(PC_LDRB, pre_increment);
    install_pattern(PC_LDRH, pre_increment);
    install_pattern(PC_LDRSB, pre_increment);
    install_pattern(PC_LDRSH, pre_increment);
    install_pattern(PC_STR, pre_increment);
    install_pattern(PC_STRB, pre_increment);
    install_pattern(PC_STRH, pre_increment);
    install_pattern(PC_LDR, post_increment);
    install_pattern(PC_LDRB, post_increment);
    install_pattern(PC_LDRH, post_increment);
    install_pattern(PC_LDRSB, post_increment);
    install_pattern(PC_LDRSH, post_increment);
    install_pattern(PC_STR, post_increment);
    install_pattern(PC_STRB, post_increment);
    install_pattern(PC_STRH, post_increment);
    install_pattern(PC_B, b_after_cmp0);
#if ARM_BEFORE(126)
    install_pattern(PC_B, b_after_cmp_and);
#endif
    install_pattern(PC_T_B, t_b_after_cmp0);
#if ARM_BEFORE(126)
    install_pattern(PC_T_B, t_b_after_cmp_and);
#endif
    install_pattern(PC_T_AND, t_and_of_mvn);
    install_pattern(PC_ADC, fold_mov_into_operand2);
    install_pattern(PC_ADD, fold_mov_into_operand2);
    install_pattern(PC_AND, fold_mov_into_operand2);
    install_pattern(PC_BIC, fold_mov_into_operand2);
    install_pattern(PC_EOR, fold_mov_into_operand2);
    install_pattern(PC_ORR, fold_mov_into_operand2);
    install_pattern(PC_RSB, fold_mov_into_operand2);
    install_pattern(PC_RSC, fold_mov_into_operand2);
    install_pattern(PC_SBC, fold_mov_into_operand2);
    install_pattern(PC_SUB, fold_mov_into_operand2);
    install_pattern(PC_ADCS, fold_mov_into_operand2);
    install_pattern(PC_ADDS, fold_mov_into_operand2);
    install_pattern(PC_ANDS, fold_mov_into_operand2);
    install_pattern(PC_BICS, fold_mov_into_operand2);
    install_pattern(PC_EORS, fold_mov_into_operand2);
    install_pattern(PC_ORRS, fold_mov_into_operand2);
    install_pattern(PC_RSBS, fold_mov_into_operand2);
    install_pattern(PC_RSCS, fold_mov_into_operand2);
    install_pattern(PC_SBCS, fold_mov_into_operand2);
    install_pattern(PC_SUBS, fold_mov_into_operand2);
    install_pattern(PC_CMN, fold_mov_operand);
    install_pattern(PC_CMP, fold_mov_operand);
    install_pattern(PC_MOV, fold_mov_operand);
    install_pattern(PC_MOVS, fold_mov_operand);
    install_pattern(PC_MOV, shift_pair_to_mov);
    install_pattern(PC_MVN, fold_mov_operand);
    install_pattern(PC_MVNS, fold_mov_operand);
    install_pattern(PC_TEQ, fold_mov_operand);
    install_pattern(PC_TST, fold_mov_operand);
    install_pattern(PC_AND, and_to_tst);
    install_pattern(PC_ANDS, and_to_tst);
    install_pattern(PC_EOR, and_to_tst);
    install_pattern(PC_EORS, and_to_tst);
    install_pattern(PC_T_AND, thumb_and_to_tst);
    install_pattern(PC_T_LSL, t_shift_of_shift);
    install_pattern(PC_T_LSR, t_shift_of_shift);
    install_pattern(PC_T_LSR, thumb_shift_pair_to_mov);
    install_pattern(PC_T_ASR, t_shift_of_shift);
    install_pattern(PC_T_ASR, thumb_shift_pair_to_mov);
    install_pattern(PC_ADC, op_shift_of_mov_shift);
    install_pattern(PC_ADD, op_shift_of_mov_shift);
    install_pattern(PC_AND, op_shift_of_mov_shift);
    install_pattern(PC_BIC, op_shift_of_mov_shift);
    install_pattern(PC_EOR, op_shift_of_mov_shift);
    install_pattern(PC_ORR, op_shift_of_mov_shift);
    install_pattern(PC_RSB, op_shift_of_mov_shift);
    install_pattern(PC_RSC, op_shift_of_mov_shift);
    install_pattern(PC_SBC, op_shift_of_mov_shift);
    install_pattern(PC_SUB, op_shift_of_mov_shift);
    install_pattern(PC_CMN, mov_shift_of_mov_shift);
    install_pattern(PC_CMP, mov_shift_of_mov_shift);
    install_pattern(PC_MOV, mov_shift_of_mov_shift);
    install_pattern(PC_MVN, mov_shift_of_mov_shift);
    install_pattern(PC_TEQ, mov_shift_of_mov_shift);
    install_pattern(PC_TST, mov_shift_of_mov_shift);
    install_pattern(PC_T_LSL, t_lsl_of_shr_of_lsl);
    install_pattern(PC_T_ASR, t_shr_of_lsl_of_shr);
    install_pattern(PC_T_LSR, t_shr_of_lsl_of_shr);
    install_pattern(PC_ADC, op_shift_pair);
    install_pattern(PC_ADD, op_shift_pair);
    install_pattern(PC_AND, op_shift_pair);
    install_pattern(PC_BIC, op_shift_pair);
    install_pattern(PC_EOR, op_shift_pair);
    install_pattern(PC_ORR, op_shift_pair);
    install_pattern(PC_RSB, op_shift_pair);
    install_pattern(PC_RSC, op_shift_pair);
    install_pattern(PC_SBC, op_shift_pair);
    install_pattern(PC_SUB, op_shift_pair);
    install_pattern(PC_ORR, combine_orr_imm);
    install_pattern(PC_CMN, mov_shift_pair);
    install_pattern(PC_CMP, mov_shift_pair);
    install_pattern(PC_MOV, mov_shift_pair);
    install_pattern(PC_MVN, mov_shift_pair);
    install_pattern(PC_TEQ, mov_shift_pair);
    install_pattern(PC_TST, mov_shift_pair);
    install_pattern(PC_LDR, forward_store_to_load);
    install_pattern(PC_LDRH, forward_store_to_load);
    install_pattern(PC_LDRSH, forward_store_to_load);
    install_pattern(PC_LDRB, forward_store_to_load);
    install_pattern(PC_LDRSB, forward_store_to_load);
    install_pattern(PC_T_LDRB, forward_store_to_load);
    install_pattern(PC_T_LDRH, forward_store_to_load);
    install_pattern(PC_T_LDRB_2, forward_store_to_load);
    install_pattern(PC_T_LDRH_2, forward_store_to_load);
    install_pattern(PC_T_LDRB_3, forward_store_to_load);
    install_pattern(PC_T_LDRSB, forward_store_to_load);
    install_pattern(PC_T_LDRH_3, forward_store_to_load);
    install_pattern(PC_T_LDRSH, forward_store_to_load);
    install_pattern(PC_T_LDR_4, forward_store_to_load);
    install_pattern(PC_T_LDR_5, forward_store_to_load);
    install_pattern(PC_T_LDR_6, forward_store_to_load);
    install_pattern(PC_STR, dead_store);
    install_pattern(PC_STRH, dead_store);
    install_pattern(PC_STRB, dead_store);
    install_pattern(PC_T_STR, dead_store);
    install_pattern(PC_T_STR_2, dead_store);
    install_pattern(PC_T_STR_3, dead_store);
    install_pattern(PC_LDR, merge_load_store_multiple);
    install_pattern(PC_STR, merge_load_store_multiple);
    install_pattern(PC_LDMIA_4, merge_load_store_multiple);
    install_pattern(PC_STMIA_4, merge_load_store_multiple);
    install_pattern(PC_LDMIB_4, merge_load_store_multiple);
    install_pattern(PC_STMIB_4, merge_load_store_multiple);
    install_pattern(PC_T_LDR_4, merge_load_store_multiple);
    install_pattern(PC_T_STR, merge_load_store_multiple);
    install_pattern(PC_T_LDR_5, merge_load_store_multiple);
    install_pattern(PC_T_STR_2, merge_load_store_multiple);
    install_pattern(PC_T_COPYQ_L, thumb_copyq_to_mov);
    install_pattern(PC_T_COPYQ_B, thumb_copyq_to_mov);
    install_pattern(PC_T_MOV_3, thumb_mov_through_mov);
    install_pattern(PC_ADD, split_ldconst_operand);
    install_pattern(PC_SUB, split_ldconst_operand);
    install_pattern(PC_ORR, split_ldconst_operand);
    install_pattern(PC_AND, redundant_extend);
#if ARM_SINCE(137)
    install_pattern(PC_MLA, mla_by_zero);
#endif
    if (PROCESSOR_FLAGS & 0x8000000) {
        install_pattern(PC_ADD, add_reg_to_xtab);
        install_pattern(PC_ADD, fuse_smlabb_smulbb_to_smlad);
        install_pattern(PC_SXTAH, add_smulbb_to_smlabb);
        install_pattern(PC_SXTAH, add_mul_to_smlabb);
        install_pattern(PC_UMLAL, umlal_to_umaal);
        install_pattern(PC_UXTH, redundant_extend);
        install_pattern(PC_T_UXTH, redundant_extend);
        install_pattern(PC_SXTH, redundant_extend);
        install_pattern(PC_T_SXTH, redundant_extend);
        install_pattern(PC_UXTB, redundant_extend);
        install_pattern(PC_T_UXTB, redundant_extend);
        install_pattern(PC_SXTB, redundant_extend);
        install_pattern(PC_T_SXTB, redundant_extend);
        install_pattern(PC_CPY, fold_mov_operand);
        install_pattern(PC_PKHBT, pkhbt_of_halfword_loads);
        install_pattern(PC_PKHBT, pkhbt_of_adds);
        install_pattern(PC_PKHBT, pkhbt_of_sxtahs);
        install_pattern(PC_PKHBT, pkhbt_of_subs);
        install_pattern(PC_STRH, strh_pair_to_str);
    }
    sink_increments();
}
