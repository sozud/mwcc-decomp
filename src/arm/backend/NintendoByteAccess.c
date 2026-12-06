// mwccarm b137's NintendoByteAccess.c (0x590700..0x591390): byte loads and stores done with words.
//
// Memory that cannot take byte accesses (the Nintendo DS's VRAM) is reached by word accesses
// instead. PCodeExpandARM.c and PCodeExpandThumb.c call b137_func_00591280 on every ldrb, ldrsb and
// strb they emit; under the copts flags below it reports the access, or replaces it:
//   - ARM loads: ldr from the byte's address (the ARM9 rotates the addressed byte into the low
//     bits), then and 0xFF or a sign extension;
//   - ARM stores: swpb (stores only), or ldr of the aligned word, the byte merged in with a rotation
//     and str (loads and stores);
//   - Thumb: the address split into the aligned word and the byte's bit offset, ldr and shifts for
//     a load, ldr, bic, orr and str for a store.
// An access is left alone when its object (memory operand, else alias) says so (see nba_needed).
#include "arm/PCode.h"
#include "compiler/Alias.h"
#include "compiler/CError.h"
#include "compiler/CMangler.h"
#include "compiler/CParser.h"
#include "compiler/objects.h"

extern SInt32 used_virtual_registers[RegClassMax];
#define ALLOC_REG() (used_virtual_registers[0]++)

// copts +0x29 .. +0x2F (not named in our CompilerLinkerOptions)
#define NBA_ON (*((UInt8*)&copts + 0x29)) // rewrite byte accesses
#define NBA_MODE (*((UInt8*)&copts + 0x2A)) // 1 stores, 2 loads and stores
#define NBA_KEEP_LOCALS (*((UInt8*)&copts + 0x2B)) // leave locals (not arguments) alone
#define NBA_KEEP_OTHERS (*((UInt8*)&copts + 0x2C)) // leave other objects alone
#define NBA_REPORT (*((UInt8*)&copts + 0x2D)) // report each byte access
#define NBA_REPORT_KIND (*((UInt8*)&copts + 0x2E)) // 1 a warning, 2 an error
#define NBA_REPORT_ONLY (*((UInt8*)&copts + 0x2F)) // report, do not rewrite

#define NBA_LOADS (NBA_ON && NBA_MODE == 2)
#define NBA_STORES ((NBA_ON && NBA_MODE == 2) || (NBA_ON && NBA_MODE == 1))

// the operands of the byte access
#define REG(n) (pcode->args[n].data.reg.reg)
#define IMM(n) (pcode->args[n].data.imm.value)

// Object.qual bits b137 reads here
#define Q_NBA_OFF 0x40000000 // never rewritten
#define Q_NBA_ON 0x80000000 // always rewritten

extern Object* b137_data_0063A7B0; // the function being generated
extern void b137_func_00521D00(SInt32 code, ...); // BackEndErrors.c: an error
extern void b137_func_00521D30(SInt32 code, ...); // BackEndErrors.c: a warning
extern int b137_func_004F9680(Object* obj); // the local is an incoming argument
extern void b137_func_005015A0(PCode* from, PCode* to); // PCodeInfo.c: the memory flags of a copy
extern void b137_func_005158C0(PCode* pcode); // ConstantPools.c: an address load

// 0x590700: warning 16, a byte access in the function
static void nba_warning(PCode* pcode, char* opname) {
    char* name;

    name = CMangler_GetLinkName(b137_data_0063A7B0)->name;
    CError_SetErrorToken((TStreamElement*)pcode->srcpos);
    b137_func_00521D30(16, opname, name);
}

// 0x590740: the same as an error
static void nba_error(PCode* pcode, char* opname) {
    char* name;

    name = CMangler_GetLinkName(b137_data_0063A7B0)->name;
    CError_SetErrorToken((TStreamElement*)pcode->srcpos);
    b137_func_00521D00(16, opname, name);
}

#define NBA_REPORT_AS(opname) \
    if (NBA_REPORT && NBA_REPORT_KIND == 1) { \
        nba_warning(pcode, opname); \
    } else if (NBA_REPORT && NBA_REPORT_KIND == 2) { \
        nba_error(pcode, opname); \
    }

// 0x590780: report a byte access that would be rewritten (b137 leaves out Thumb's ldrb [rm])
static void nba_report(PCode* pcode) {
    switch (pcode->op) {
        case PC_LDRB:
            if (NBA_LOADS) {
                NBA_REPORT_AS("LDRB");
            }
            break;
        case PC_LDRSB:
            if (NBA_LOADS) {
                NBA_REPORT_AS("LDRSB");
            }
            break;
        case PC_STRB:
            if (NBA_STORES) {
                NBA_REPORT_AS("STRB");
            }
            break;
        case PC_T_LDRB:
        case PC_T_LDRB_3:
            if (NBA_LOADS) {
                NBA_REPORT_AS("LDRB");
            }
            break;
        case PC_T_LDRSB:
            if (NBA_LOADS) {
                NBA_REPORT_AS("LDRSB");
            }
            break;
        case PC_T_STRB:
        case PC_T_STRB_2:
        case PC_T_STRB_3:
            if (NBA_STORES) {
                NBA_REPORT_AS("STRB");
            }
            break;
    }
}

// 0x590A50: is the access rewritten? By the object's qualifiers, else arguments always, locals
// and other objects unless their flag keeps them, an unknown object unless both do
static Boolean nba_needed(PCode* pcode) {
    Object* obj;

    obj = NULL;
    if (pcode->args[2].kind == 4) {
        obj = pcode->args[2].data.mem.obj;
    }
    if (!obj) {
        if (pcode->alias) {
            obj = pcode->alias->object;
        }
    }
    if (obj) {
        if (obj->qual & Q_NBA_OFF) {
            return 0;
        }
        if (obj->qual & Q_NBA_ON) {
            return 1;
        }
        if (obj->datatype == DLOCAL) {
            if (b137_func_004F9680(obj)) {
                return 1;
            }
            if (NBA_KEEP_LOCALS) {
                return 0;
            }
            return 1;
        }
        if (NBA_KEEP_OTHERS) {
            return 0;
        }
        return 1;
    }
    if (NBA_KEEP_LOCALS && NBA_KEEP_OTHERS) {
        return 0;
    }
    return 1;
}

// 0x590AF0: ldrb, ldrsb rd, [rn, ...]: ldr rd from the same address, then the byte out of the
// rotated word
static void nba_arm_load(PCode* pcode) {
    SInt32 mode;
    SInt32 rn;
    PCode* p;
    SInt32 rd;

    if (!NBA_LOADS || !nba_needed(pcode)) {
        return;
    }
    mode = pcode->unk2B;
    rd = REG(0);
    rn = REG(1);
    switch (mode) {
        case 0x0C:
            if (pcode->args[2].kind == 4) {
                p = emitpcodebefore(
                    pcode,
                    PC_LDR,
                    rd,
                    mode,
                    rn,
                    pcode->args[2].data.mem.obj,
                    pcode->args[2].data.mem.offset
                );
            } else {
                p = emitpcodebefore(pcode, PC_LDR, rd, mode, rn, 0, IMM(2));
            }
            break;
        case 0x0D:
        case 0x0E:
            p = emitpcodebefore(pcode, PC_LDR, rd, mode, rn, REG(2));
            break;
        default:
            CError_Internal("NintendoByteAccess.c", 244);
            break;
    }
    p->cond = pcode->cond;
    p->flags |= 0x100;
    b137_func_005015A0(pcode, p);
    switch (pcode->op) {
        case PC_LDRB:
            emitpcodebefore(pcode, PC_AND, rd, rd, 1, 0xFF);
            break;
        case PC_LDRSB:
            emitpcodebefore(pcode, PC_MOV, rd, 3, rd, 24);
            emitpcodebefore(pcode, PC_MOV, rd, 7, rd, 24);
            break;
        default:
            CError_Internal("NintendoByteAccess.c", 262);
            break;
    }
    deletepcode(pcode);
}

// 0x590C40: strb rd, [rn, ...]: the address into a register, then swpb (stores only), or ldr of the
// aligned word, the byte merged in at its rotation and str (loads and stores)
static void nba_arm_store(PCode* pcode) {
    SInt32 word;
    Object* obj;
    SInt32 offset;
    SInt32 addr;
    SInt32 rd;
    SInt32 tmp;
    PCode* p;

    if (!nba_needed(pcode)) {
        return;
    }
    switch (pcode->unk2B) {
        case 0x0C:
            if (pcode->args[2].kind == 4) {
                obj = pcode->args[2].data.mem.obj;
                offset = pcode->args[2].data.mem.offset;
                addr = ALLOC_REG();
                p = emitpcodebefore(pcode, PC_LDA, addr, obj, offset);
                b137_func_005158C0(p);
            } else {
                if (pcode->args[2].kind != 2) {
                    CError_Internal("NintendoByteAccess.c", 303);
                }
                if ((offset = IMM(2))) {
                    addr = ALLOC_REG();
                    emitpcodebefore(pcode, PC_IADDI, addr, REG(1), offset);
                } else {
                    addr = REG(1);
                }
            }
            break;
        case 0x0D:
            addr = ALLOC_REG();
            emitpcodebefore(pcode, PC_ADD, addr, REG(1), 2, REG(2));
            break;
        case 0x0E:
            addr = ALLOC_REG();
            emitpcodebefore(pcode, PC_SUB, addr, REG(1), 2, REG(2));
            break;
        default:
            CError_Internal("NintendoByteAccess.c", 326);
            break;
    }
    rd = REG(0);
    tmp = ALLOC_REG();
    if (NBA_LOADS) {
        word = ALLOC_REG();
        emitpcodebefore(pcode, PC_AND, tmp, rd, 1, 0xFF);
        emitpcodebefore(pcode, PC_LDR, word, 0x0C, addr, 0, 0);
        emitpcodebefore(pcode, PC_BIC, word, word, 1, 0xFF);
        emitpcodebefore(pcode, PC_ORR, word, tmp, 2, word);
        emitpcodebefore(pcode, PC_AND, tmp, addr, 1, 3);
        emitpcodebefore(pcode, PC_RSB, tmp, tmp, 1, 4);
        emitpcodebefore(pcode, PC_MOV, tmp, 3, tmp, 3);
        emitpcodebefore(pcode, PC_MOV, word, 10, word, tmp);
        p = emitpcodebefore(pcode, PC_STR, word, 0x0C, addr, 0, 0);
        p->cond = pcode->cond;
        b137_func_005015A0(pcode, p);
        deletepcode(pcode);
    } else {
        p = emitpcodebefore(pcode, PC_SWPB, tmp, rd, addr);
        p->cond = pcode->cond;
        b137_func_005015A0(pcode, p);
        if (!pcode->alias) {
            p->alias = worst_case_ptr;
        }
        deletepcode(pcode);
    }
}

// 0x590EB0: Thumb ldrb, ldrsb rd, [rm, ...]: ldr of the aligned word, shifted by the byte's bit
// offset
static void nba_thumb_load(PCode* pcode) {
    SInt32 addr;
    PCode* p;
    SInt32 rd;
    SInt32 shift;

    if (!nba_needed(pcode)) {
        return;
    }
    addr = ALLOC_REG();
    rd = REG(0);
    shift = ALLOC_REG();
    switch (pcode->op) {
        case PC_T_LDRB:
            if (IMM(2)) {
                emitpcodebefore(pcode, PC_IADDI, addr, REG(1), IMM(2));
            } else {
                emitpcodebefore(pcode, PC_ICOPY, addr, REG(1));
            }
            break;
        case PC_T_LDRB_2:
            emitpcodebefore(pcode, PC_ICOPY, addr, REG(1));
            break;
        case PC_T_LDRB_3:
        case PC_T_LDRSB:
            emitpcodebefore(pcode, PC_T_ADD_3, addr, REG(1), REG(2));
            break;
        default:
            CError_Internal("NintendoByteAccess.c", 423);
            break;
    }
    emitpcodebefore(pcode, PC_T_LSL, shift, addr, 30);
    emitpcodebefore(pcode, PC_T_LSR, shift, shift, 27);
    emitpcodebefore(pcode, PC_T_LSR, addr, addr, 2);
    emitpcodebefore(pcode, PC_T_LSL, addr, addr, 2);
    p = emitpcodebefore(pcode, PC_T_LDR_5, rd, addr);
    switch (pcode->op) {
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
            emitpcodebefore(pcode, PC_T_LSR_2, rd, shift);
            emitpcodebefore(pcode, PC_T_MOV_2, shift, 0xFF);
            emitpcodebefore(pcode, PC_T_AND, rd, shift);
            break;
        case PC_T_LDRSB:
            emitpcodebefore(pcode, PC_T_ADD_2, shift, 8);
            emitpcodebefore(pcode, PC_T_ROR, rd, shift);
            emitpcodebefore(pcode, PC_T_ASR, rd, rd, 24);
            break;
        default:
            CError_Internal("NintendoByteAccess.c", 474);
            break;
    }
    p->cond = pcode->cond;
    p->flags |= 0x100;
    b137_func_005015A0(pcode, p);
    deletepcode(pcode);
}

// 0x591090: Thumb strb rd, [rm, ...]: ldr of the aligned word, the byte cleared and or-ed in at its
// bit offset, str
static void nba_thumb_store(PCode* pcode) {
    SInt32 addr;
    SInt32 value;
    SInt32 mask;
    SInt32 word;
    Object* obj;
    SInt32 offset;
    PCode* p;

    if (!nba_needed(pcode)) {
        return;
    }
    addr = ALLOC_REG();
    value = ALLOC_REG();
    mask = ALLOC_REG();
    word = ALLOC_REG();
    switch (pcode->op) {
        case PC_T_STRB:
            if (IMM(2)) {
                emitpcodebefore(pcode, PC_IADDI, addr, REG(1), IMM(2));
            } else {
                emitpcodebefore(pcode, PC_ICOPY, addr, REG(1));
            }
            break;
        case PC_T_STRB_2:
            emitpcodebefore(pcode, PC_ICOPY, addr, REG(1));
            break;
        case PC_T_STRB_3:
            emitpcodebefore(pcode, PC_T_ADD_3, addr, REG(1), REG(2));
            break;
        default:
            CError_Internal("NintendoByteAccess.c", 527);
            break;
    }
    emitpcodebefore(pcode, PC_ICOPY, value, REG(0));
    emitpcodebefore(pcode, PC_T_MOV_2, mask, 0xFF);
    emitpcodebefore(pcode, PC_T_LSL, word, addr, 30);
    emitpcodebefore(pcode, PC_T_LSR, word, word, 27);
    emitpcodebefore(pcode, PC_T_LSR, addr, addr, 2);
    emitpcodebefore(pcode, PC_T_LSL, addr, addr, 2);
    emitpcodebefore(pcode, PC_T_LSL_2, mask, word);
    emitpcodebefore(pcode, PC_T_LSL_2, value, word);
    emitpcodebefore(pcode, PC_T_LDR_5, word, addr);
    emitpcodebefore(pcode, PC_T_AND, value, mask);
    emitpcodebefore(pcode, PC_T_BIC, word, mask);
    emitpcodebefore(pcode, PC_T_ORR, word, value);
    p = emitpcodebefore(pcode, PC_T_STR_2, word, addr);
    p->cond = pcode->cond;
    b137_func_005015A0(pcode, p);
    deletepcode(pcode);
}

// 0x591280: a byte load or store the expansion emitted
void b137_func_00591280(PCode* pcode) {
    if (!NBA_ON || !NBA_MODE) {
        return;
    }
    if (NBA_REPORT && NBA_REPORT_KIND) {
        nba_report(pcode);
    }
    if (NBA_REPORT_ONLY) {
        return;
    }
    switch (pcode->op) {
        case PC_LDRB:
        case PC_LDRSB:
            if (NBA_LOADS) {
                nba_arm_load(pcode);
            }
            break;
        case PC_STRB:
            if (NBA_STORES) {
                nba_arm_store(pcode);
            }
            break;
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
        case PC_T_LDRSB:
            if (NBA_LOADS) {
                nba_thumb_load(pcode);
            }
            break;
        case PC_T_STRB:
        case PC_T_STRB_2:
        case PC_T_STRB_3:
            if (NBA_STORES) {
                nba_thumb_store(pcode);
            }
            break;
    }
}
