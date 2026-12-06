#include "arm/PCodeInfo.h"
#include <stdio.h>
#include "arm/PCode.h"
#include "arm/LoopDetection.h"
#include <ctype.h>
#include <stdarg.h>
#include "compiler/Alias.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/Registers.h"
#include "compiler/objects.h"

extern int b137_data_0063A0B4; // nonzero: copies are the generic iCOPY (before expansion)
extern Boolean b137_data_0063D594; // nonzero: copies go through b137_func_00501620
PCode* b137_func_00501620(int dst, int src, Boolean anyreg);
extern char* condnames[16];
extern UInt32 b137_data_0063D58A; // copts +0x10: the processor features
static char opcodename_buf[16];
int nbytes_loaded_or_stored_by(PCode* pcode);

#define PCODE_FLAGS_LO(pcode) (((UInt32*)&(pcode)->flags)[0])
#define PCODE_FLAGS_HI(pcode) (((UInt32*)&(pcode)->flags)[1])
#define PCODE_ALLOC(size) (!b137_data_0063D59B ? galloc(size) : lalloc(size))
#define VA_INT(args) va_arg(args, int)
#define VA_PTR(args) va_arg(args, void*) // a pointer operand (natively wider than an int)

extern Boolean b137_data_0063D59B; // nonzero: PCode in the local heap (PCode.c)
extern Boolean b137_data_0063D58D; // copts +0x13: 0x10 allows 'A' operands
Boolean b137_func_005015F0(Object* obj);
extern Boolean b137_func_00446CB0(Type* type, UInt32 qual); // CParser.c: a const type
extern void b137_func_004FCFF0(int postcoloring); // StackFrame.c: stack-relative loads and stores
void pcsetmemoperand(PCode* pcode, PCodeArg* arg, Object* obj, SInt32 offset);

// build an instruction from its opcode's operand format (OpcodeInfo.format) and the arguments:
//   '#' first: the number of registers that follow the format's operands
//   '=' write, '+' read and write (else read) before a register operand
//   R r h  a GPR; L T V P  lr sp ip pc; H X  a register pair; C D S  other classes (-1)
//   b i n o v c  an immediate; I  a 64-bit constant; l x a d  a label or memory operand
//   s t  a shifter operand (its kind in unk2B); 2 3 5 F p  an addressing mode
//   Q q J  register lists; m  a mask from letters; Y y  status registers
PCode* vformatpcode(VarArgShort op, va_list args) {
    OpcodeInfo* info;
    const char* format;
    int nregs;
    PCode* pcode;
    PCodeArg* arg;
    int effect;
    SInt32 mask;
    SInt32 i;
    SInt32 max;
    char rclass;
    int shift;
    int c;
    SInt32 bit_a;
    SInt32 bit_i;
    SInt32 bit_f;
    void* p;
    Object* obj;

    info = &opcodeinfo[op];
    format = info->format;
    nregs = 0;
    if (*format == '#') {
        nregs = VA_INT(args);
        format++;
    }
    pcode = PCODE_ALLOC(PCODE_SIZE(info->maxOperands + nregs));
    memclrw(pcode, PCODE_SIZE(info->maxOperands + nregs));
    pcode->op = op;
    pcode->cond = COND_AL;
    pcode->unk2B = 0;
    PCODE_FLAGS_LO(pcode) = info->flags;
    PCODE_FLAGS_HI(pcode) = info->flags2;
    pcode->alias = NULL;
    if (PCODE_FLAGS_LO(pcode) & 0x60006) {
        PCODE_FLAGS_LO(pcode) |= 0x20;
    }

    arg = pcode->args;
    while (*format) {
        effect = 1;
        if (*format == '=') {
            effect = 2;
            format++;
        } else if (*format == '+') {
            effect = 3;
            format++;
        }
        switch (*format++) {
            case '*':
                while (isdigit(*format)) {
                    format++;
                }
                break;
            case 'M':
                format += 2;
                break;
            case 'C':
                arg->kind = 0;
                arg->arg = -1;
                arg->data.reg.reg = VA_INT(args);
                format++;
                arg->data.reg.effect = effect & ~3;
                arg++;
                break;
            case 'A':
                if (!(b137_data_0063D58D & 0x10)) {
                    CError_Internal("PCodeInfo.c", 969);
                }
                arg->kind = 1;
                arg->arg = -1;
                arg->data.reg.reg = VA_INT(args);
                format++;
                if (arg->data.reg.reg != 0) {
                    CError_Internal("PCodeInfo.c", 976);
                }
                arg->data.reg.effect = effect;
                arg++;
                break;
            case 'D':
            case 'S':
                arg->kind = 0;
                arg->arg = -1;
                arg->data.reg.reg = VA_INT(args);
                arg->data.reg.effect = effect;
                effect &= ~3;
                format++;
                arg->data.reg.effect = effect;
                arg++;
                break;
            case 'R':
            case 'h':
            case 'r':
                arg->kind = 0;
                arg->arg = 0;
                arg->data.reg.reg = VA_INT(args);
                format++;
                arg->data.reg.effect = effect;
                if (arg->data.reg.reg == 15 && (effect & 2)) {
                    PCODE_FLAGS_LO(pcode) |= 0x100;
                }
                arg++;
                break;
            case 'H':
                arg[0].kind = 0;
                arg[0].arg = 0;
                arg[0].data.reg.reg = VA_INT(args);
                arg[0].data.reg.effect = effect;
                arg[1].kind = 0;
                arg[1].arg = 0;
                arg[1].data.reg.reg = VA_INT(args);
                arg[1].data.reg.effect = effect;
                arg += 2;
                break;
            case 'X':
                arg[0].kind = 0;
                arg[0].arg = 0;
                arg[0].data.reg.reg = VA_INT(args);
                if (arg[0].data.reg.reg % 2 != 0) {
                    CError_Internal("PCodeInfo.c", 1029);
                }
                arg[0].data.reg.effect = effect;
                arg[1].kind = 0;
                arg[1].arg = 0;
                arg[1].data.reg.reg = arg[0].data.reg.reg + 1;
                arg[1].data.reg.effect = effect;
                arg += 2;
                break;
            case 'L':
                arg->kind = 0;
                arg->arg = 0;
                arg->data.reg.reg = 14;
                arg->data.reg.effect = effect;
                arg++;
                break;
            case 'P':
                arg->kind = 0;
                arg->arg = 0;
                arg->data.reg.reg = 15;
                arg->data.reg.effect = effect;
                if (effect & 2) {
                    PCODE_FLAGS_LO(pcode) |= 0x100;
                }
                arg++;
                break;
            case 'T':
                arg->kind = 0;
                arg->arg = 0;
                arg->data.reg.reg = 13;
                arg->data.reg.effect = effect;
                arg++;
                break;
            case 'V':
                arg->kind = 0;
                arg->arg = 0;
                arg->data.reg.reg = 12;
                arg->data.reg.effect = effect;
                arg++;
                break;
            case 'Q':
            case 'q':
                mask = VA_INT(args);
                arg->kind = 2;
                arg->data.imm.value = mask;
                arg++;
                for (i = 0; i <= 15; i++) {
                    if ((1 << i) & mask) {
                        arg->kind = 0;
                        arg->arg = 0;
                        arg->data.reg.reg = i;
                        arg->data.reg.effect = effect;
                        arg++;
                    }
                }
                break;
            case 'm':
                shift = 0;
                if (!isdigit(*format)) {
                    CError_Internal("PCodeInfo.c", 1093);
                }
                if (*format == 1) {
                    shift = 5;
                }
                arg->kind = 2;
                arg->data.imm.value = 0;
                c = (UInt8)VA_INT(args);
                format++;
                bit_a = 4 << shift;
                bit_i = 2 << shift;
                bit_f = 1 << shift;
                while (isalpha((char)c) && islower((char)c)) {
                    switch ((char)c) {
                        case 'a':
                            arg->data.imm.value |= bit_a;
                            VA_INT(args);
                            break;
                        case 'i':
                            arg->data.imm.value |= bit_i;
                            VA_INT(args);
                            break;
                        case 'f':
                            arg->data.imm.value |= bit_f;
                            VA_INT(args);
                            break;
                        default:
                            CError_Internal("PCodeInfo.c", 1117);
                            break;
                    }
                    c = (UInt8)VA_INT(args);
                }
                break;
            case 'J':
                rclass = -1;
                max = 15;
                if (*format == '0' || *format == '3') {
                    rclass = -1;
                    max = 31;
                }
                mask = VA_INT(args);
                arg->kind = 2;
                arg->data.imm.value = mask;
                format++;
                arg++;
                for (i = 0; i <= max; i++) {
                    if (mask & (1 << i)) {
                        arg->kind = 0;
                        arg->arg = rclass;
                        arg->data.reg.reg = i;
                        arg->data.reg.effect = effect & ~3;
                        arg++;
                    }
                }
                break;
            case 'Y':
                arg->kind = 1;
                arg->data.reg.reg = (*format++ == 'C') ? 0 : 1;
                arg->data.reg.effect = effect;
                arg++;
                if (*format == 'f') {
                    arg->kind = 2;
                    arg->data.imm.value = VA_INT(args);
                    format++;
                    arg++;
                }
                break;
            case 'y':
                arg->kind = 1;
                arg->data.reg.reg = VA_INT(args);
                format++;
                arg->data.reg.effect = effect & ~3;
                arg++;
                break;
            case 'b':
            case 'i':
            case 'n':
            case 'o':
            case 'v':
                c = *format;
                if (isdigit((char)c) || (char)c == '=') {
                    format++;
                }
            case 'c':
                arg->kind = 2;
                arg->data.imm.value = VA_INT(args);
                arg++;
                break;
            case 'I':
                p = VA_PTR(args);
                arg->kind = 3;
                arg->data.imm.value = ((SInt32*)p)[0];
                *(SInt32*)&arg->data.imm.obj = ((SInt32*)p)[1];
                arg++;
                break;
            case 'l':
                if (isdigit(*format)) {
                    format++;
                }
                p = VA_PTR(args);
                if (p) {
                    arg->kind = 6;
                    arg->data.label.label = p;
                } else {
                    arg->kind = 4;
                    arg->data.mem.obj = (Object*)VA_PTR(args);
                    arg->data.mem.offset = 0;
                }
                arg++;
                break;
            case 'x':
                p = VA_PTR(args);
                if (p) {
                    arg->kind = 6;
                    arg->data.label.label = p;
#ifdef __LP64__
                    PCODE_LABEL_OBJ(arg) = (Object*)VA_PTR(args);
#else
                    *(SInt32*)&arg->data.imm.obj = VA_INT(args);
#endif
                    if (!PCODE_LABEL_OBJ(arg)) {
                        CError_Internal("PCodeInfo.c", 1227);
                    }
                } else {
                    obj = (Object*)VA_PTR(args);
                    if (!obj) {
                        arg->kind = 2;
                        arg->data.imm.value = VA_INT(args);
                    } else {
                        if (obj == (Object*)-1) {
                            CError_Internal("PCodeInfo.c", 1231);
                        }
                        pcsetmemoperand(pcode, arg, obj, VA_INT(args));
                    }
                }
                arg++;
                break;
            case 'a':
            case 'd':
                if (isdigit(*format)) {
                    format++;
                }
                obj = (Object*)VA_PTR(args);
                if (!obj) {
                    arg->kind = 2;
                    arg->data.imm.value = VA_INT(args);
                } else {
                    if (obj == (Object*)-1) {
                        CError_Internal("PCodeInfo.c", 1244);
                    }
                    pcsetmemoperand(pcode, arg, obj, VA_INT(args));
                }
                arg++;
                break;
            case 's':
                pcode->unk2B = VA_INT(args);
                switch (pcode->unk2B) {
                    case 3:
                    case 5:
                    case 7:
                    case 9:
                        arg->kind = 0;
                        arg->arg = 0;
                        arg->data.reg.reg = VA_INT(args);
                        arg->data.reg.effect = 1;
                        arg++;
                    case 1:
                        arg->kind = 2;
                        arg->data.imm.value = VA_INT(args);
                        arg++;
                        break;
                    case 4:
                    case 6:
                    case 8:
                    case 10:
                        arg->kind = 0;
                        arg->arg = 0;
                        arg->data.reg.reg = VA_INT(args);
                        arg->data.reg.effect = 1;
                        arg++;
                    case 2:
                    case 11:
                        arg->kind = 0;
                        arg->arg = 0;
                        arg->data.reg.reg = VA_INT(args);
                        arg->data.reg.effect = 1;
                        arg++;
                        break;
                    default:
                        CError_Internal("PCodeInfo.c", 1290);
                        break;
                }
                break;
            case 't':
                pcode->unk2B = VA_INT(args);
                switch (pcode->unk2B) {
                    case 2:
                    case 9:
                        arg->kind = 0;
                        arg->arg = 0;
                        arg->data.reg.reg = VA_INT(args);
                        arg->data.reg.effect = 1;
                        arg++;
                        if (pcode->unk2B == 9) {
                            arg->kind = 2;
                            arg->data.imm.value = VA_INT(args);
                            arg++;
                        }
                        break;
                    default:
                        CError_Internal("PCodeInfo.c", 1311);
                        break;
                }
                break;
            case '2':
                if (*format == 'l') {
                    format++;
                    if (pcode->unk2B >= 0x19) {
                        CError_Internal("PCodeInfo.c", 1319);
                    }
                }
            case '3':
            case '5':
            case 'F':
            case 'p':
                pcode->unk2B = VA_INT(args);
                switch (pcode->unk2B) {
                    case 0x0C:
                    case 0x19:
                    case 0x26:
                        arg[0].kind = 0;
                        arg[0].arg = 0;
                        arg[0].data.reg.reg = VA_INT(args);
                        arg[0].data.reg.effect = (pcode->unk2B >= 0x19) ? 3 : 1;
                        obj = (Object*)VA_PTR(args);
                        if (obj) {
                            pcsetmemoperand(pcode, &arg[1], obj, VA_INT(args));
                        } else {
                            arg[1].kind = 2;
                            arg[1].data.imm.value = VA_INT(args);
                        }
                        arg += 2;
                        break;
                    case 0x0D:
                    case 0x0E:
                    case 0x17:
                    case 0x18:
                    case 0x1A:
                    case 0x1B:
                    case 0x24:
                    case 0x25:
                    case 0x27:
                    case 0x28:
                    case 0x31:
                    case 0x32:
                        arg[0].kind = 0;
                        arg[0].arg = 0;
                        arg[0].data.reg.reg = VA_INT(args);
                        arg[0].data.reg.effect = (pcode->unk2B >= 0x19) ? 3 : 1;
                        arg[1].kind = 0;
                        arg[1].arg = 0;
                        arg[1].data.reg.reg = VA_INT(args);
                        arg[1].data.reg.effect = 1;
                        arg += 2;
                        break;
                    case 0x0F:
                    case 0x10:
                    case 0x11:
                    case 0x12:
                    case 0x13:
                    case 0x14:
                    case 0x15:
                    case 0x16:
                    case 0x1C:
                    case 0x1D:
                    case 0x1E:
                    case 0x1F:
                    case 0x20:
                    case 0x21:
                    case 0x22:
                    case 0x23:
                    case 0x29:
                    case 0x2A:
                    case 0x2B:
                    case 0x2C:
                    case 0x2D:
                    case 0x2E:
                    case 0x2F:
                    case 0x30:
                        arg[0].kind = 0;
                        arg[0].arg = 0;
                        arg[0].data.reg.reg = VA_INT(args);
                        arg[0].data.reg.effect = (pcode->unk2B >= 0x19) ? 3 : 1;
                        arg[1].kind = 0;
                        arg[1].arg = 0;
                        arg[1].data.reg.reg = VA_INT(args);
                        arg[1].data.reg.effect = 1;
                        arg[2].kind = 2;
                        arg[2].data.imm.value = VA_INT(args);
                        arg += 3;
                        break;
                    case 0x33:
                        arg[0].kind = 0;
                        arg[0].arg = 0;
                        arg[0].data.reg.reg = VA_INT(args);
                        if (VA_INT(args)) {
                            CError_Internal("PCodeInfo.c", 1410);
                        } else {
                            arg[1].kind = 2;
                            arg[1].data.imm.value = VA_INT(args);
                        }
                        arg += 2;
                        break;
                    default:
                        CError_Internal("PCodeInfo.c", 1418);
                        break;
                }
                break;
            case '!':
            case ',':
            case ';':
            case '[':
            case ']':
            case '^':
                break;
            default:
                CError_Internal("PCodeInfo.c", 1424);
                break;
        }
    }
    pcode->argCount = (arg - pcode->args) + nregs;
    return pcode;
}

// a memory operand (obj + offset); a load or store also gets the object's alias and volatility
void pcsetmemoperand(PCode* pcode, PCodeArg* arg, Object* obj, SInt32 offset) {
    arg->kind = 4;
    arg->data.mem.obj = obj;
    arg->data.mem.offset = offset;
    if (PCODE_FLAGS_LO(pcode) & 0x60006) {
        pcode->alias = make_alias(obj, offset, nbytes_loaded_or_stored_by(pcode));
        PCODE_FLAGS_LO(pcode) &= ~0x20;
        if (!is_volatile_object(obj)) {
            if (b137_func_005015F0(obj)) {
                PCODE_FLAGS_LO(pcode) |= 0x40;
            }
        } else {
            PCODE_FLAGS_LO(pcode) |= 0x80;
        }
    }
}

// the mnemonic of op with its condition ("addne")
char* opcodename(SInt16 op, UInt8 cond) {
    snprintf(opcodename_buf, sizeof(opcodename_buf), opcodeinfo[op].name, condnames[cond]);
    return opcodename_buf;
}

PCode* makecopyinstruction(PCodeArg* src, PCodeArg* dst) {
    SInt16 op;

    if (b137_data_0063A0B4) {
        op = PC_ICOPY;
    } else if (b137_data_0063D594) {
        return b137_func_00501620(dst->data.reg.reg, src->data.reg.reg, 0);
    } else {
        op = PC__MOV;
    }
    return makepcode(op, dst->data.reg.reg, src->data.reg.reg);
}

int nbytes_loaded_or_stored_by(PCode* pcode) {
    if (!(pcode->flags & (fIsRead | fIsWrite | fIsCall | 0x60000))) {
        CError_Internal("PCodeInfo.c", 2089);
    }
    if (pcode->flags & PCODE_FLAGS2(fByte)) {
        return 1;
    }
    if (pcode->flags & PCODE_FLAGS2(fHalf)) {
        return 2;
    }
    if (pcode->flags & PCODE_FLAGS2(fWord)) {
        return 4;
    }
    if (pcode->flags & PCODE_FLAGS2(fDouble)) {
        return 8;
    }
    if (pcode->flags & 0x200000) {
        return (pcode->argCount - 2) * 4;
    }
    if (pcode->flags & fIsCall) {
        return 0;
    }
    CError_Internal("PCodeInfo.c", 2096);
}

// whether value is an ARM data-processing immediate: an 8-bit value rotated right by an even amount
int is_rotated_imm8(UInt32 value) {
    int rot = 0;
    do {
        if (!(value & 0xFFFFFF00)) {
            return 1;
        }
        value = (value >> 30) | (value << 2);
        rot += 2;
    } while (rot < 32);
    return 0;
}

// the 8-bit window of value from its lowest set bit pair, if that alone is an immediate, else 0
UInt32 low_rotated_imm8(UInt32 value) {
    UInt32 mask = 0xFFFFFF00;
    int shift;
    UInt32 part;

    for (shift = 0; shift < 24; shift += 2) {
        if ((3 << shift) & value) {
            break;
        }
        mask = (mask >> 30) | (mask << 2);
    }
    part = value & mask; // b137 keeps value and part apart (ebx, ebp): not matched yet
    if (is_rotated_imm8(part)) {
        return part;
    }
    return 0;
}

extern SInt32 frame_pointer; // StackFrame.c: the frame base register (sp, or the frame pointer)
extern SInt32 objgen_sbreg; // ObjGen.c: the static base register

// 0x501190 (InterferenceGraph.c): the value the instruction computes does not depend on where it
// is (a constant, an address, the frame base or the static base plus a constant), so it can be
// recomputed instead of spilled
int is_location_independent(PCode* pcode) {
    if (pcode->cond != COND_AL) {
        return 0;
    }
    if (PCODE_FLAGS_LO(pcode) & 0x300) {
        return 0;
    }
    switch (pcode->op) {
        case PC_ILDA:
        case PC_ILDC:
        case PC_LDA:
        case PC_LDCONST:
        case PC_T_ADD_5:
        case PC_T_LDA:
        case PC_T_LDCONST:
            return 1;
        case PC_MOV:
            return pcode->unk2B == 1;
        case PC_T_MOV_2:
            return 1;
        case PC__MOV:
        case PC_T_MOV:
            if (pcode->args[1].data.reg.reg == frame_pointer) {
                return 1;
            }
            if (copts.PID &&
                !copts.pace_native_object &&
                pcode->args[1].data.reg.reg == objgen_sbreg) {
                return 1;
            }
            return 0;
        case PC_ADD:
            return pcode->unk2B == 1 && pcode->args[1].data.reg.reg == frame_pointer;
        default:
            return 0;
    }
}

// 0x5015A0: an instruction that replaces another (to, from) takes its memory flags (volatile 0x80,
// const 0x40, signed), its pair flag and its alias, or none when it may alias anything (0x20)
void b137_func_005015A0(PCode* from, PCode* to) {
    to->flags |= from->flags & (0xC0 | PCODE_FLAGS2(0x2000000));
    to->args[0].data.reg.effect |= from->args[0].data.reg.effect & 0x20;
    if (!(from->flags & 0x20)) {
        to->flags &= ~0x20;
        to->alias = from->alias;
    } else {
        to->flags |= 0x20;
        to->alias = NULL;
    }
}

// 0x5015F0: the object is read-only (const, CParser.c 0x446CB0)
Boolean b137_func_005015F0(Object* obj) {
    return b137_func_00446CB0(obj->type, obj->qual);
}

// 0x501610 (BE_ColorRegisters, after spilling): the stack-relative loads and stores again
void b137_func_00501610(void) {
    b137_func_004FCFF0(1);
}

// 0x501620: a Thumb register copy: mov between low registers, else (anyreg) cpy with ARMv6 or the
// copy pseudo-instruction for the byte order
PCode* b137_func_00501620(int dst, int src, Boolean anyreg) {
    PCode* p;

    if (anyreg) {
        if (!(*(UInt32*)((char*)&copts + 0x10) & 0x8000000)) {
            if (!copts.littleendian) {
                p = makepcode(PC_T_COPYQ_B, dst, src);
            } else {
                p = makepcode(PC_T_COPYQ_L, dst, src);
            }
        } else {
            p = makepcode(PC_T_CPY, dst, src);
        }
        return p;
    }
    return makepcode(PC_T_MOV, dst, src);
}

// 0x501690: the largest offset a load or store of size bytes reaches (ldrsb and ldrsh: 0xFF)
SInt32 b137_func_00501690(Boolean issigned, int size) {
    switch (size) {
        case 1:
            if (b137_data_0063D594) {
                return 0x1F;
            }
            return issigned ? 0xFF : 0xFFF;
        case 2:
            return b137_data_0063D594 ? 0x3F : 0xFF;
        case 4:
            return b137_data_0063D594 ? 0x7F : 0xFFF;
        default:
            CError_Internal("PCodeInfo.c", 2422);
            break;
    }
}

// 0x501BE0: a branch's (or a switch block's instruction's) label operand
PCodeArg* pcode_branchtarget(PCode* pcode) {
    SInt32 i;

    if (!(pcode->flags & 9) && !(pcode->block->flags & 0x10)) {
        return NULL;
    }
    for (i = 0; i < pcode->argCount; i++) {
        if (pcode->args[i].kind == 6) {
            return &pcode->args[i];
        }
    }
    return NULL;
}

// 0x501C40
void pcode_setbranchtarget(PCode* pcode, PCodeLabel* label) {
    PCodeArg* arg;

    arg = pcode_branchtarget(pcode);
    if (arg && arg->kind == 6) {
        arg->data.label.label = label;
    } else {
        CError_Internal("PCodeInfo.c", 2681);
    }
}

// 0x501C80: a branch to the label (the generic one before the PCode expansion)
PCode* pcode_makebranch(PCodeLabel* label) {
    short op;

    if (b137_data_0063A0B4) {
        op = PC_BRA;
    } else if (copts.thumb) {
        op = PC_T_B_2;
    } else {
        op = PC_B;
    }
    return makepcode(op, label);
}

// 0x501CC0
Boolean pcode_hasbranchtarget(PCode* pcode) {
    return pcode_branchtarget(pcode) != NULL;
}

Boolean can_reuse_value(PCode* from, PCode* pcode);

#define ARMV6() (b137_data_0063D58A & 0x8000000) // copts +0x10: the processor features (ARMv6)

// no instruction marked 0x400 comes before the next one marked 0x200 (or the end)
static inline Boolean noblockbeforenext(PCode* pcode) {
    PCode* p;

    for (p = pcode->nextPCode; p; p = p->nextPCode) {
        if (p->flags & 0x400) {
            return 0;
        }
        if (p->flags & 0x200) {
            break;
        }
    }
    return 1;
}

// 0x501300 (ValueNumbering.c): what reusing the register a store left a value in takes for a load
// of the same location: 0 it cannot, 1 a copy, 2 zero extending a byte, 3 a halfword, 4 sign
// extending a byte, 5 a halfword
int can_reuse_stored_value(PCode* store, PCode* load) {
    if ((store->cond != COND_AL || load->cond != COND_AL) && store->cond != load->cond) {
        return 0;
    }
    switch (load->op) {
        case PC_ILDW:
        case PC_ILDWD:
        case PC_ILDWS:
        case PC_ILDWX:
            switch (store->op) {
                case PC_ISTW:
                case PC_ISTWD:
                case PC_ISTWS:
                case PC_ISTWX:
                    return 1;
            }
            return 0;
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_LDR_6:
        case PC_T_LDR_9:
        case PC_T_LDR_10:
            if (!ARMV6() && !noblockbeforenext(load)) {
                return 0;
            }
        case PC_LDR:
            switch (store->op) {
                case PC_STR:
                case PC_T_STR:
                case PC_T_STR_2:
                case PC_T_STR_3:
                case PC_T_STR_4:
                case PC_T_STR_5:
                    return 1;
            }
            return 0;
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
            if (!ARMV6()) {
                return 0;
            }
        case PC_LDRB:
            switch (store->op) {
                case PC_STR:
                case PC_STRB:
                case PC_STRH:
                case PC_T_STR:
                case PC_T_STR_2:
                case PC_T_STR_3:
                case PC_T_STR_4:
                case PC_T_STRB:
                case PC_T_STRB_2:
                case PC_T_STRB_3:
                case PC_T_STRH:
                case PC_T_STRH_2:
                case PC_T_STRH_3:
                    return 2;
            }
            return 0;
        case PC_LDRH:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
            if (!ARMV6()) {
                return 0;
            }
            switch (store->op) {
                case PC_STR:
                case PC_STRH:
                case PC_T_STR:
                case PC_T_STR_2:
                case PC_T_STR_3:
                case PC_T_STR_4:
                case PC_T_STRH:
                case PC_T_STRH_2:
                case PC_T_STRH_3:
                    return 3;
            }
            return 0;
        case PC_LDRSB:
        case PC_T_LDRSB:
            if (!ARMV6()) {
                return 0;
            }
            switch (store->op) {
                case PC_STR:
                case PC_STRB:
                case PC_STRH:
                case PC_T_STR:
                case PC_T_STR_2:
                case PC_T_STR_3:
                case PC_T_STR_4:
                case PC_T_STRB:
                case PC_T_STRB_2:
                case PC_T_STRB_3:
                case PC_T_STRH:
                case PC_T_STRH_2:
                case PC_T_STRH_3:
                    return 4;
            }
            return 0;
        case PC_LDRSH:
        case PC_T_LDRSH:
            if (!ARMV6()) {
                return 0;
            }
            switch (store->op) {
                case PC_STR:
                case PC_STRH:
                case PC_T_STR:
                case PC_T_STR_2:
                case PC_T_STR_3:
                case PC_T_STR_4:
                case PC_T_STRH:
                case PC_T_STRH_2:
                case PC_T_STRH_3:
                    return 5;
            }
            return 0;
    }
    return 0;
}

// 0x501710 (ValueNumbering.c): an instruction worth reusing: a comparison only when optimizing
// harder, a constant only when not cheap or not yet in a virtual register
int is_cse_worthwhile(PCode* pcode, int moreaggressive) {
    SInt32 value;

    switch (pcode->op) {
        case PC_CMP:
        case PC_T_CMP:
        case PC_T_CMP_2:
            if (!moreaggressive) {
                return 0;
            }
            break;
        case PC_ILDC:
            value = pcode->args[1].data.imm.value;
            if (b137_data_0063D594) {
                if (value >= 0 &&
                    value <= 0xFF &&
                    pcode->args[0].data.reg.reg < n_real_registers[pcode->args[0].arg]) {
                    return 0;
                }
            } else if (is_rotated_imm8(value) &&
                       pcode->args[0].data.reg.reg < n_real_registers[pcode->args[0].arg]) {
                return 0;
            }
            break;
        case PC_LDCONST:
            if (is_rotated_imm8(pcode->args[1].data.imm.value) &&
                coloring &&
                pcode->args[0].data.reg.reg < n_real_registers[pcode->args[0].arg]) {
                return 0;
            }
            break;
        case PC_MOV:
            if (pcode->unk2B == 1 &&
                coloring &&
                pcode->args[0].data.reg.reg < n_real_registers[pcode->args[0].arg]) {
                return 0;
            }
            break;
        case PC_T_LDCONST:
            value = pcode->args[1].data.imm.value;
            if (value < 0 || value > 0xFF) {
                break;
            }
        case PC_T_MOV_2:
            if (coloring && pcode->args[0].data.reg.reg < n_real_registers[pcode->args[0].arg]) {
                return 0;
            }
            break;
    }
    return 1;
}

// 0x501960 (ValueNumbering.c): the instruction that gives dst what a load would, from the register
// src a store left the value in (kind: can_reuse_stored_value)
PCode* makecopyforload(PCode* load, int kind, PCodeArg* src, PCodeArg* dst) {
    switch (kind) {
        case 1:
            switch (load->op) {
                case PC_ILDW:
                case PC_ILDWD:
                case PC_ILDWS:
                case PC_ILDWX:
                    return makepcode(PC_ICOPY, dst->data.reg.reg, src->data.reg.reg);
                case PC_LDR:
                    return makepcode(PC__MOV, dst->data.reg.reg, src->data.reg.reg);
                case PC_T_LDR_4:
                case PC_T_LDR_5:
                case PC_T_LDR_6:
                case PC_T_LDR_9:
                case PC_T_LDR_10:
                    if ((src->data.reg.reg >= 8 && src->data.reg.reg <= 15) ||
                        (dst->data.reg.reg >= 8 && dst->data.reg.reg <= 15)) {
                        return makepcode(PC_T_MOV_3, dst->data.reg.reg, src->data.reg.reg);
                    }
                    if (ARMV6()) {
                        return b137_func_00501620(dst->data.reg.reg, src->data.reg.reg, 1);
                    }
                    return b137_func_00501620(dst->data.reg.reg, src->data.reg.reg, 0);
            }
            break;
        case 2:
            if (b137_data_0063D594 && ARMV6()) {
                return makepcode(PC_T_UXTB, dst->data.reg.reg, src->data.reg.reg);
            }
            if (ARMV6()) {
                return makepcode(PC_UXTB, dst->data.reg.reg, 2, src->data.reg.reg);
            }
            return makepcode(PC_AND, dst->data.reg.reg, src->data.reg.reg, 1, 0xFF);
        case 3:
            if (!ARMV6()) {
                break;
            }
            if (b137_data_0063D594) {
                return makepcode(PC_T_UXTH, dst->data.reg.reg, src->data.reg.reg);
            }
            return makepcode(PC_UXTH, dst->data.reg.reg, 2, src->data.reg.reg);
        case 4:
            if (!ARMV6()) {
                break;
            }
            if (b137_data_0063D594) {
                return makepcode(PC_T_SXTB, dst->data.reg.reg, src->data.reg.reg);
            }
            return makepcode(PC_SXTB, dst->data.reg.reg, 2, src->data.reg.reg);
        case 5:
            if (!ARMV6()) {
                break;
            }
            if (b137_data_0063D594) {
                return makepcode(PC_T_SXTH, dst->data.reg.reg, src->data.reg.reg);
            }
            return makepcode(PC_SXTH, dst->data.reg.reg, 2, src->data.reg.reg);
        default:
            CError_Internal("PCodeInfo.c", 2633);
    }
    CError_Internal("PCodeInfo.c", 2636);
    return NULL;
}

// 0x501CD0 (ValueNumbering.c): a constant load
Boolean is_constant_load(PCode* pcode) {
    switch (pcode->op) {
        case PC_LDCONST:
            return 1;
        case PC_T_LDCONST:
            return 1;
    }
    return 0;
}

// 0x501D00
static Boolean is_uimm3(SInt32 value) {
    if (value >= 0 && value <= 7) {
        return 1;
    }
    return 0;
}

// 0x501D20
static Boolean is_uimm8(SInt32 value) {
    if (value >= 0 && value <= 0xFF) {
        return 1;
    }
    return 0;
}

// 0x501D40 (ValueNumbering.c): the constant pcode loads made in one instruction from the register
// an available constant from was loaded into, or none
PCode* derive_constant(PCode* pcode, PCode* from) {
    SInt32 value;
    SInt32 fromvalue;
    UInt32 i;

    if (!can_reuse_value(from, pcode)) {
        return NULL;
    }
    value = pcode->args[1].data.imm.value;
    if (!b137_data_0063D594) {
        if (is_rotated_imm8(value)) {
            return NULL;
        }
        fromvalue = from->args[1].data.imm.value;
        if (is_rotated_imm8(fromvalue - value)) {
            return makepcode(
                PC_SUB,
                pcode->args[0].data.reg.reg,
                from->args[0].data.reg.reg,
                1,
                fromvalue - value
            );
        }
        if (is_rotated_imm8(value - fromvalue)) {
            return makepcode(
                PC_ADD,
                pcode->args[0].data.reg.reg,
                from->args[0].data.reg.reg,
                1,
                value - fromvalue
            );
        }
        for (i = 1; i < 25; i++) {
            if (value == fromvalue << i) {
                return makepcode(
                    PC_MOV, pcode->args[0].data.reg.reg, 3, from->args[0].data.reg.reg, i
                );
            }
        }
        for (i = 1; i < 25; i++) {
            if (value == (UInt32)fromvalue >> i) {
                return makepcode(
                    PC_MOV, pcode->args[0].data.reg.reg, 5, from->args[0].data.reg.reg, i
                );
            }
        }
        for (i = 1; i < 25; i++) {
            if (value == fromvalue >> i) {
                return makepcode(
                    PC_MOV, pcode->args[0].data.reg.reg, 7, from->args[0].data.reg.reg, i
                );
            }
        }
        if ((value & fromvalue) == value && is_rotated_imm8(fromvalue ^ value)) {
            return makepcode(
                PC_BIC,
                pcode->args[0].data.reg.reg,
                from->args[0].data.reg.reg,
                1,
                fromvalue ^ value
            );
        }
        if (is_rotated_imm8(fromvalue + value)) {
            return makepcode(
                PC_RSB,
                pcode->args[0].data.reg.reg,
                from->args[0].data.reg.reg,
                1,
                fromvalue + value
            );
        }
        return NULL;
    }

    if (is_uimm8(value)) {
        return NULL;
    }
    if (!noblockbeforenext(pcode)) {
        return NULL;
    }
    fromvalue = from->args[1].data.imm.value;
    if (is_uimm3(fromvalue - value)) {
        return makepcode(
            PC_T_SUB, pcode->args[0].data.reg.reg, from->args[0].data.reg.reg, fromvalue - value
        );
    }
    if (is_uimm3(value - fromvalue)) {
        return makepcode(
            PC_T_ADD, pcode->args[0].data.reg.reg, from->args[0].data.reg.reg, value - fromvalue
        );
    }
    if (is_uimm8(fromvalue - value)) {
        if (pcode->args[0].data.reg.reg != from->args[0].data.reg.reg) {
            emitpcodebefore(
                pcode,
                ARMV6() ? PC_T_CPY : PC_T_MOV,
                pcode->args[0].data.reg.reg,
                from->args[0].data.reg.reg
            );
        }
        return makepcode(PC_T_SUB_2, pcode->args[0].data.reg.reg, fromvalue - value);
    }
    if (is_uimm8(value - fromvalue)) {
        if (pcode->args[0].data.reg.reg != from->args[0].data.reg.reg) {
            emitpcodebefore(
                pcode,
                ARMV6() ? PC_T_CPY : PC_T_MOV,
                pcode->args[0].data.reg.reg,
                from->args[0].data.reg.reg
            );
        }
        return makepcode(PC_T_ADD_2, pcode->args[0].data.reg.reg, value - fromvalue);
    }
    for (i = 1; i < 25; i++) {
        if (value == fromvalue << i) {
            return makepcode(PC_T_LSL, pcode->args[0].data.reg.reg, from->args[0].data.reg.reg, i);
        }
    }
    for (i = 1; i < 25; i++) {
        if (value == (UInt32)fromvalue >> i) {
            return makepcode(PC_T_LSR, pcode->args[0].data.reg.reg, from->args[0].data.reg.reg, i);
        }
    }
    for (i = 1; i < 25; i++) {
        if (value == fromvalue >> i) {
            return makepcode(PC_T_ASR, pcode->args[0].data.reg.reg, from->args[0].data.reg.reg, i);
        }
    }
    return NULL;
}

// 0x5021E0: a constant cheap enough to load again where it is needed
static int is_cheap_constant(PCode* pcode) {
    SInt32 value;

    switch (pcode->op) {
        case PC_ILDC:
            value = pcode->args[1].data.imm.value;
            if (b137_data_0063D594 && value >= 0 && value <= 0xFF) {
                return 1;
            }
            if (!b137_data_0063D594 && is_rotated_imm8(value)) {
                return 1;
            }
            return 0;
        case PC_LDCONST:
            if (is_rotated_imm8(pcode->args[1].data.imm.value)) {
                return 1;
            }
            return 0;
        case PC_MOV:
            if (pcode->unk2B == 1) {
                return 1;
            }
            return 0;
        case PC_T_LDCONST:
            value = pcode->args[1].data.imm.value;
            if (value >= 0 || value <= 0xFF) {
                return 1;
            }
            return 0;
        case PC_T_MOV_2:
            return 1;
    }
    return 0;
}

static Boolean reuse_inpreheader; // 0x616B10
static PCode* reuse_from; // 0x616B12
static PCode* reuse_pcode; // 0x616B16

// 0x502290 (walkloops): either instruction is in the loop's preheader
static void findreuseinpreheader(Loop* loop) {
    if (!reuse_inpreheader &&
        (reuse_from->block == loop->preheader || reuse_pcode->block == loop->preheader)) {
        reuse_inpreheader = 1;
    }
}

// 0x5022C0 (ValueNumbering.c): pcode may reuse the value from computed: not a cheap constant
// loaded in a loop's preheader (the loops keep those), nor across a Thumb instruction marked 0x400
Boolean can_reuse_value(PCode* from, PCode* pcode) {
    if (loopsinflowgraph && coloring && is_cheap_constant(from)) {
        reuse_pcode = pcode;
        reuse_from = from;
        reuse_inpreheader = 0;
        walkloops(findreuseinpreheader);
        if (reuse_inpreheader) {
            return 0;
        }
    }
    if (b137_data_0063D594 && !(pcode->flags & 0x200) && !noblockbeforenext(pcode)) {
        return 0;
    }
    return 1;
}

// 0x501860 (CodeMotion.c): what makecopyforload makes of a load's value promoted to a register (as
// can_reuse_stored_value; b137 gives a signed halfword the signed byte's 4), or 0
int load_kind(PCode* load) {
    switch (load->op) {
        case PC_ILDW:
        case PC_ILDWD:
        case PC_ILDWS:
        case PC_ILDWX:
        case PC_LDR:
            return 1;
        case PC_LDRB:
            return 2;
        case PC_T_LDRB:
        case PC_T_LDRB_2:
        case PC_T_LDRB_3:
            if (ARMV6()) {
                return 2;
            }
            break;
        case PC_LDRH:
        case PC_T_LDRH:
        case PC_T_LDRH_2:
        case PC_T_LDRH_3:
            if (ARMV6()) {
                return 3;
            }
            break;
        case PC_LDRSB:
        case PC_T_LDRSB:
            if (ARMV6()) {
                return 4;
            }
            break;
        case PC_LDRSH:
        case PC_T_LDRSH:
            if (ARMV6()) {
                return 4;
            }
            break;
        case PC_T_LDR_4:
        case PC_T_LDR_5:
        case PC_T_LDR_6:
        case PC_T_LDR_9:
        case PC_T_LDR_10:
            if (!ARMV6() && !noblockbeforenext(load)) {
                return 0;
            }
            return 1;
    }
    return 0;
}

// 0x502360: a block's end padded with nops for an alignment (assignpcodeoffsets): the bytes the
// nops take
SInt32 b137_func_00502360(PCodeBlock* block, SInt32 bytes) {
    SInt32 n;
    SInt16 op;
    SInt32 i;

    if (!block) {
        return 0;
    }
    n = copts.thumb ? bytes / 2 : bytes / 4;
    op = copts.thumb ? PC_T_NOP : PC_NOP_2;
    for (i = 0; i < n; i++) {
        appendpcode(block, makepcode(op));
    }
    return copts.thumb ? n * 2 : n * 4;
}
