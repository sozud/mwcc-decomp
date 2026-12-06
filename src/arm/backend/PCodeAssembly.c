// mwccarm b137's PCodeAssembly.c (0x5159F0..0x517570): ARM machine code from expanded PCode.
// BE_EncodeInstruction walks the opcode's operand format (OpcodeInfo.format) as vformatpcode
// builds it and ORs each operand's field into the opcode's base encoding (OpcodeInfo.insn).
// assemblefunction encodes every instruction of the function into a buffer, with its relocations
// and mapping symbols, and hands them to the object writer.
#include "arm/PCodeAssembly.h"
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "arm/Opcodes.h"
#include "arm/Runtime.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"

#define PCODE_FLAGS_HI(pcode) (((UInt32*)&(pcode)->flags)[1])

// the frame: a local's offset from the stack pointer once the frame sizes are known (StackFrame.c)
extern Boolean b137_func_004F9680(Object* obj); // the local lives in the incoming-argument area
extern SInt32 b137_data_0063CF8C; // the incoming arguments' base
extern SInt32 b137_data_0063A278; // the locals' base
extern SInt32 b137_data_0063A17C; // the size of the area between (outgoing arguments, spills)
// the object writer (ObjGen.c)
extern UInt8 b137_func_004EAB20(Object* obj); // the section class of a data object (4: static base)
extern void b137_func_004EBA40(
    Object* func, void* info, UInt8* code, SInt32 size, ARMCodeReloc* relocs, ARMMappingSymbol* syms
);
extern void b137_func_00521D00(int code, ...); // BackEndErrors.c: a back-end error
extern void b137_func_00521D30(SInt32 code, ...); // BackEndErrors.c: a warning
extern UInt32 b137_data_0063D58A; // copts +0x10: the processor features (0x10000000: XScale)
extern UInt8 b137_data_0063D5AB; // copts +0x31: switch tables of 32-bit offsets

static ARMMappingSymbol* mapsyms_tail; // 0x627E18
static ARMMappingSymbol* mapsyms; // 0x627E1C
static ARMCodeReloc* relocs_tail; // 0x627E20
static ARMCodeReloc* relocs; // 0x627E24

// per shifter-operand kind (pcode->unk2B) and addressing mode, the bits it sets (0x5ED080)
static const UInt32 mode2_bits[0x34] = {
    0x00000000, 0x02000000, 0x00000000, 0x00000000, 0x00000010, 0x00000020, 0x00000030, 0x00000040,
    0x00000050, 0x00000060, 0x00000070, 0x00000060, 0x01000000, 0x03800000, 0x03000000, 0x03800000,
    0x03000000, 0x03800020, 0x03000020, 0x03800040, 0x03000040, 0x03800060, 0x03000060, 0x03800060,
    0x03000060, 0x01200000, 0x03A00000, 0x03200000, 0x03A00000, 0x03200000, 0x03A00020, 0x03200020,
    0x03A00040, 0x03200040, 0x03A00060, 0x03200060, 0x03A00060, 0x03200060, 0x00000000, 0x02800000,
    0x02000000, 0x02800000, 0x02000000, 0x02800020, 0x02000020, 0x02800040, 0x02000040, 0x02800060,
    0x02000060, 0x02800060, 0x02000060, 0x00800000
};
// the same for addressing mode 5, the coprocessor loads and stores (0x5ED220)
static const UInt32 mode5_bits[0x34] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x01000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x01200000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00200000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00800000
};
// the same for addressing mode 3 (0x5ED150)
static const UInt32 mode3_bits[0x34] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x01400000, 0x01800000, 0x01000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x01600000, 0x01A00000, 0x01200000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00400000, 0x00800000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00800000
};

// 0x5159F0
static void add_reloc(PCode* pcode, int type, Object* obj, SInt32 addend) {
    ARMCodeReloc* reloc = galloc(sizeof(ARMCodeReloc));
    memclrw(reloc, sizeof(ARMCodeReloc));
    reloc->obj = obj;
    reloc->offset = pcode->offset;
    reloc->addend = addend;
    reloc->type = type;
    if (relocs_tail) {
        relocs_tail->next = reloc;
        relocs_tail = reloc;
    } else {
        relocs = relocs_tail = reloc;
    }
}

// 0x515A50
static void add_mapping_symbol(SInt32 offset, const char* name) {
    ARMMappingSymbol* sym = galloc(sizeof(ARMMappingSymbol));
    memclrw(sym, sizeof(ARMMappingSymbol));
    sym->name = name;
    sym->offset = offset;
    if (mapsyms_tail) {
        mapsyms_tail->next = sym;
        mapsyms_tail = sym;
    } else {
        mapsyms = mapsyms_tail = sym;
    }
}

// 0x515AA0
static void write_halfword(UInt8* buf, SInt32 offset, UInt32 value) {
    if (!copts.littleendian) {
        buf[offset] = value >> 8;
        buf[offset + 1] = value;
    } else {
        buf[offset] = value;
        buf[offset + 1] = value >> 8;
    }
}

// 0x515AE0
static void write_word(UInt8* buf, SInt32 offset, UInt32 value) {
    if (!copts.littleendian) {
        buf[offset] = value >> 24;
        buf[offset + 1] = value >> 16;
        buf[offset + 2] = value >> 8;
        buf[offset + 3] = value;
    } else {
        buf[offset] = value;
        buf[offset + 1] = value >> 8;
        buf[offset + 2] = value >> 16;
        buf[offset + 3] = value >> 24;
    }
}

// 0x515B50: a data-processing immediate: rotate << 8 | imm8
static UInt32 encode_rotated_imm8(UInt32 value) {
    int rot;

    for (rot = 0; rot < 16; rot++) {
        if (!(value & 0xFFFFFF00)) {
            return (rot << 8) | value;
        }
        value = (value << 2) | (value >> 30);
    }
    CError_Internal("PCodeAssembly.c", 341);
}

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

// a label's byte offset in the function
#define LABEL_OFFSET(arg) ((arg)->data.label.label->block->codeOffset)

// the register field a format letter names: Rd, Rm, Rn or Rs
static UInt32 register_field(PCodeArg* arg, char field, int line) {
    SInt32 reg = arg->data.reg.reg;
    switch (field) {
        case 'd':
            return (reg & 0xF) << 12;
        case 'm':
            return reg & 0xF;
        case 'n':
            return (reg & 0xF) << 16;
        case 's':
            return (reg & 0xF) << 8;
    }
    CError_Internal("PCodeAssembly.c", line);
    return 0;
}

// 0x515B90
UInt32 BE_EncodeInstruction(PCode* pcode) {
    OpcodeInfo* info;
    const char* format;
    UInt32 insn;
    PCodeArg* arg;
    SInt32 offset;
    Object* obj;
    SInt32 i;
    UInt32 mask;
    int type;

    info = &opcodeinfo[pcode->op];
    format = info->format;
    insn = info->insn;
    if (PCODE_FLAGS_HI(pcode) & fHasCond) {
        if (pcode->op == 0x1D4) {
            insn |= (pcode->cond & 0xF) << 8; // Thumb b<cond>
        } else {
            insn |= (pcode->cond & 0xF) << 28;
        }
    }

    arg = pcode->args;
    while (*format) {
        switch (*format++) {
            case 'M':
                format += 2;
                break;
            case ';':
                format = ""; // the implicit operands after ';' have no field
                break;
            case 'L':
            case 'P':
            case 'T':
            case 'V':
                arg++;
                break;
            case 'R':
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 15) {
                    CError_Internal("PCodeAssembly.c", 0x1D4);
                }
                insn |= register_field(arg, *format++, 0x1DA);
                arg++;
                break;
            case 'Q':
                mask = arg->data.imm.value;
                insn |= mask & 0xFFFF;
                arg++;
                for (i = 0; i <= 15; i++) {
                    if ((1 << i) & mask) {
                        arg++;
                    }
                }
                break;
            case 'q':
                // Thumb push (0x207) and pop (0x208): lr and pc are bit 8 (0x208 unverified)
                mask = arg->data.imm.value;
                insn |= mask & 0xFF;
                if (pcode->op == 0x208) {
                    if (mask & 0x4000) {
                        insn |= 0x100;
                    }
                } else if (pcode->op == 0x207 && (mask & 0x8000)) {
                    insn |= 0x100;
                }
                arg++;
                for (i = 0; i <= 15; i++) {
                    if ((1 << i) & mask) {
                        arg++;
                    }
                }
                break;
            case 'i':
                switch (*format) {
                    case '0':
                        insn |= encode_rotated_imm8(arg->data.imm.value);
                        format++;
                        break;
                    case '=':
                        format++;
                        insn = arg->data.imm.value;
                        break;
                    case '1': // ssat and usat (ARMv6): the saturating width
                        switch (pcode->op) {
                            case 0x14B:
                                insn |= ((arg->data.imm.value - 1) & 0x1F) << 16;
                                break;
                            case 0x14C:
                                insn |= ((arg->data.imm.value - 1) & 0xF) << 16;
                                break;
                            case 0x169:
                                insn |= (arg->data.imm.value & 0x1F) << 16;
                                break;
                            case 0x16A:
                                insn |= (arg->data.imm.value & 0xF) << 16;
                                break;
                            default:
                                CError_Internal("PCodeAssembly.c", 0x271);
                                break;
                        }
                        format++;
                        break;
                    case '3':
                        insn |= (arg->data.imm.value & 7) << 6;
                        format++;
                        break;
                    case '4':
                        insn |= arg->data.imm.value & 0x1F;
                        if (pcode->op == 0x10A || pcode->op == 0x10C) {
                            insn |= 0x20000;
                        }
                        format++;
                        break;
                    case '5':
                        insn |= (arg->data.imm.value & 0x1F) << 6;
                        format++;
                        break;
                    case '6':
                        insn |= ((arg->data.imm.value >> 1) & 0x1F) << 6;
                        format++;
                        break;
                    case '7':
                        insn |= ((arg->data.imm.value >> 2) & 0x1F) << 6;
                        format++;
                        break;
                    case '8':
                        insn |= (UInt8)arg->data.imm.value;
                        format++;
                        break;
                    case '9':
                        insn |= (arg->data.imm.value >> 2) & 0x7F;
                        format++;
                        break;
                    default:
                        insn = arg->data.imm.value;
                        break;
                }
                arg++;
                break;
            case 'l':
                switch (*format) {
                    case '1': // Thumb bl and blx: the two 11-bit halves
                        if (arg->kind == 4) {
                            add_reloc(
                                pcode,
                                pcode->op == 0x21F ? R_ARM_THM_XPC22 : R_ARM_THM_PC22,
                                arg->data.mem.obj,
                                arg->data.mem.offset - 4
                            );
                        } else {
                            offset = LABEL_OFFSET(arg) - (pcode->offset + 4);
                            insn |= (((offset >> 12) & 0x7FF) << 16) | ((offset >> 1) & 0x7FF);
                        }
                        format++;
                        break;
                    case '2': // Thumb b<cond>
                        if (arg->kind == 4) {
                            add_reloc(
                                pcode, R_ARM_THM_JUMP8, arg->data.mem.obj, arg->data.mem.offset - 4
                            );
                        } else {
                            insn |= (UInt8)((LABEL_OFFSET(arg) - (pcode->offset + 4)) >> 1);
                        }
                        format++;
                        break;
                    case '3': // Thumb b
                        if (arg->kind == 4) {
                            add_reloc(
                                pcode, R_ARM_THM_JUMP11, arg->data.mem.obj, arg->data.mem.offset - 4
                            );
                        } else {
                            insn |= ((LABEL_OFFSET(arg) - (pcode->offset + 4)) >> 1) & 0x7FF;
                        }
                        format++;
                        break;
                    case '4': { // a Thumb switch table entry: the label and the entry's index
                        PCodeArg* label = arg;

                        if (arg->kind != 6) {
                            CError_Internal("PCodeAssembly.c", 0x2D5);
                        }
                        arg++;
                        offset = LABEL_OFFSET(label) - (pcode->offset + 2);
                        if (copts.thumb && !b137_data_0063D5AB) {
                            offset += arg->data.imm.value * 2;
                            if (offset < -0x7FFF || offset > 0x7FFF) {
                                CError_SetErrorToken((TStreamElement*)pcode->srcpos);
                                b137_func_00521D00(0x1E);
                            }
                            insn |= offset & 0xFFFF;
                        } else {
                            insn |= arg->data.imm.value * 4 + offset;
                        }
                        format += 3;
                        break;
                    }
                    default:
                        if (arg->kind == 4) {
                            add_reloc(
                                pcode, R_ARM_PC24, arg->data.mem.obj, arg->data.mem.offset - 8
                            );
                        } else {
                            insn |= ((LABEL_OFFSET(arg) - (pcode->offset + 8)) >> 2) & 0xFFFFFF;
                        }
                        break;
                }
                arg++;
                break;
            case 'x':
                if (arg->kind == 6) {
                    // a label as data (a switch table entry): relative to its function
                    obj = PCODE_LABEL_OBJ(arg);
                    if (obj->datatype != DFUNC && obj->datatype != DVFUNC) {
                        CError_Internal("PCodeAssembly.c", 0x2F9);
                    }
                    offset = LABEL_OFFSET(arg);
                    if (copts.thumb) {
                        offset--;
                    }
                    add_reloc(pcode, copts.PIC ? R_ARM_REL32 : R_ARM_ABS32, obj, offset);
                    arg++;
                    break;
                }
                // fall through: an object or a constant
            case 'a':
                if (arg->kind == 4) {
                    obj = arg->data.mem.obj;
                    if (obj->datatype == DDATA ||
                        obj->datatype == DFUNC ||
                        obj->datatype == DVFUNC) {
                        if (!is_const_object(obj) &&
                            obj->datatype == DDATA &&
                            copts.PID &&
                            !copts.pace_native_object) {
                            type = R_ARM_SBREL32;
                        } else if ((obj->datatype == DFUNC || obj->datatype == DVFUNC) &&
                                   copts.PIC) {
                            type = R_ARM_REL32;
                        } else if (is_const_object(obj) && copts.PIC) {
                            type = R_ARM_REL32;
                        } else {
                            type = R_ARM_ABS32;
                        }
                        add_reloc(pcode, type, obj, arg->data.mem.offset);
                    } else if (obj->datatype == DLOCAL) {
                        insn = arg->data.mem.offset + local_offset(obj);
                    } else {
                        CError_Internal("PCodeAssembly.c", 0x314);
                    }
                } else if (arg->kind == 2) {
                    insn = arg->data.imm.value;
                } else {
                    CError_Internal("PCodeAssembly.c", 0x31A);
                }
                arg++;
                break;
            case 's':
            case 't':
                insn |= mode2_bits[pcode->unk2B];
                switch (pcode->unk2B) {
                    case 1:
                        insn |= encode_rotated_imm8(arg->data.imm.value);
                        arg++;
                        break;
                    case 2:
                    case 11:
                        if (pcode->op == 0x113) {
                            insn &= ~0x40;
                        }
                        insn |= arg->data.reg.reg & 0xF;
                        arg++;
                        break;
                    case 3:
                    case 9:
                        // lsl #0 is the register itself and ror #0 is rrx
                        if (arg[1].data.imm.value == 0) {
                            CError_Internal("PCodeAssembly.c", 0x35D);
                        }
                    case 5:
                    case 7:
                        insn |= (arg[0].data.reg.reg & 0xF) | ((arg[1].data.imm.value & 0x1F) << 7);
                        arg += 2;
                        break;
                    case 4:
                    case 6:
                    case 8:
                    case 10:
                        insn |= (arg[0].data.reg.reg & 0xF) | ((arg[1].data.reg.reg & 0xF) << 8);
                        arg += 2;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x36E);
                        break;
                }
                break;
            case '2':
                if (*format == 'l') {
                    format++;
                }
            case 'p':
                insn |= mode2_bits[pcode->unk2B];
                switch (pcode->unk2B) {
                    case 0x0C:
                    case 0x19:
                    case 0x26:
                        if (arg[1].kind == 2) {
                            offset = arg[1].data.imm.value;
                        } else {
                            obj = arg[1].data.mem.obj;
                            offset = arg[1].data.mem.offset;
                            if (obj->datatype == DLOCAL) {
                                offset += local_offset(obj);
                                if (offset < 0 || offset > 0xFFF) {
                                    CError_Internal("PCodeAssembly.c", 0x380);
                                }
                            } else {
                                if (b137_func_004EAB20(obj) != 4) {
                                    CError_Internal("PCodeAssembly.c", 0x383);
                                }
                                add_reloc(pcode, R_ARM_LDR_SBREL_11_0, obj, offset);
                                offset = 0;
                            }
                        }
                        if (offset < 0) {
                            offset = -offset;
                        } else {
                            insn |= 0x800000;
                        }
                        insn |= ((arg[0].data.reg.reg & 0xF) << 16) | (offset & 0xFFF);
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
                        insn |= ((arg[0].data.reg.reg & 0xF) << 16) | (arg[1].data.reg.reg & 0xF);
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
                        insn |= ((arg[0].data.reg.reg & 0xF) << 16) | (arg[1].data.reg.reg & 0xF) |
                            ((arg[2].data.imm.value & 0x1F) << 7);
                        arg += 3;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x3BE);
                        break;
                }
                break;
            case '3':
                insn |= mode3_bits[pcode->unk2B];
                switch (pcode->unk2B) {
                    case 0x0C:
                    case 0x19:
                    case 0x26:
                        if (arg[1].kind == 2) {
                            offset = arg[1].data.imm.value;
                        } else {
                            obj = arg[1].data.mem.obj;
                            if (obj->datatype != DLOCAL) {
                                CError_Internal("PCodeAssembly.c", 0x3CC);
                            }
                            offset = arg[1].data.mem.offset + local_offset(obj);
                            if (offset < 0 || offset > 0xFF) {
                                CError_Internal("PCodeAssembly.c", 0x3CE);
                            }
                        }
                        if (offset < 0) {
                            offset = -offset;
                        } else {
                            insn |= 0x800000;
                        }
                        insn |= ((arg[0].data.reg.reg & 0xF) << 16) | (((offset >> 4) & 0xF) << 8) |
                            (offset & 0xF);
                        arg += 2;
                        break;
                    case 0x0D:
                    case 0x0E:
                    case 0x1A:
                    case 0x1B:
                    case 0x27:
                    case 0x28:
                        insn |= ((arg[0].data.reg.reg & 0xF) << 16) | (arg[1].data.reg.reg & 0xF);
                        arg += 2;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x3E4);
                        break;
                }
                break;
            case 'C': // a coprocessor instruction's ARM register
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 15) {
                    CError_Internal("PCodeAssembly.c", 0x197);
                }
                switch (*format) {
                    case 'd':
                        insn |= (arg->data.reg.reg & 0xF) << 12;
                        format++;
                        break;
                    case 'm':
                        insn |= arg->data.reg.reg & 0xF;
                        format++;
                        break;
                    case 'n':
                        insn |= (arg->data.reg.reg & 0xF) << 16;
                        format++;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x19E);
                        break;
                }
                arg++;
                break;
            case 'A': // an XScale accumulator (acc0 only)
                if (!(b137_data_0063D58A & 0x10000000)) {
                    CError_Internal("PCodeAssembly.c", 0x1A4);
                }
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 7) {
                    CError_Internal("PCodeAssembly.c", 0x1A5);
                }
                if (arg->data.reg.reg != 0) {
                    CError_Internal("PCodeAssembly.c", 0x1A7);
                }
                switch (*format++) {
                    case 'm':
                        insn |= arg->data.reg.reg & 7;
                        break;
                    case 'n':
                        insn |= (arg->data.reg.reg & 7) << 5;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x1AB);
                        break;
                }
                arg++;
                break;
            case 'D': // a VFP double register
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 15) {
                    CError_Internal("PCodeAssembly.c", 0x1B0);
                }
                switch (*format) {
                    case 'd':
                        insn |= (arg->data.reg.reg & 0xF) << 12;
                        format++;
                        break;
                    case 'm':
                        insn |= arg->data.reg.reg & 0xF;
                        format++;
                        break;
                    case 'n':
                        insn |= (arg->data.reg.reg & 0xF) << 16;
                        format++;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x1B7);
                        break;
                }
                arg++;
                break;
            case 'S': // a VFP single register: four bits and the low bit apart
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 31) {
                    CError_Internal("PCodeAssembly.c", 0x1BC);
                }
                switch (*format) {
                    case 'd':
                        insn |= (((arg->data.reg.reg >> 1) & 0xF) << 12) |
                            ((arg->data.reg.reg & 1) << 22);
                        format++;
                        break;
                    case 'm':
                        insn |= ((arg->data.reg.reg >> 1) & 0xF) | ((arg->data.reg.reg & 1) << 5);
                        format++;
                        break;
                    case 'n':
                        insn |= (((arg->data.reg.reg >> 1) & 0xF) << 16) |
                            ((arg->data.reg.reg & 1) << 7);
                        format++;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x1CF);
                        break;
                }
                arg++;
                break;
            case 'r': // a Thumb low register
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 7) {
                    CError_Internal("PCodeAssembly.c", 0x1DF);
                }
                switch (*format++) {
                    case 'd':
                        insn |= arg->data.reg.reg & 7;
                        break;
                    case 'm':
                        insn |= (arg->data.reg.reg & 7) << 3;
                        break;
                    case 'n':
                        insn |= (arg->data.reg.reg & 7) << 6;
                        break;
                    case 'x':
                        insn |= (arg->data.reg.reg & 7) << 8;
                        break;
                    case 'q':
                        if (!copts.littleendian) {
                            insn |= (arg->data.reg.reg & 7) << 19;
                        } else {
                            insn |= (arg->data.reg.reg & 0xF) << 16;
                        }
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x1EB);
                        break;
                }
                arg++;
                break;
            case 'h': // a Thumb high register
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 15) {
                    CError_Internal("PCodeAssembly.c", 0x1F0);
                }
                switch (*format++) {
                    case 'd':
                        insn |= (arg->data.reg.reg & 7) | (((arg->data.reg.reg >> 3) & 1) << 7);
                        break;
                    case 'm':
                        insn |= (arg->data.reg.reg & 0xF) << 3;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x1F7);
                        break;
                }
                arg++;
                break;
            case 'H': // two registers: Rd and Rn
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 15) {
                    CError_Internal("PCodeAssembly.c", 0x1FE);
                }
                insn |= ((arg[0].data.reg.reg & 0xF) << 12) | ((arg[1].data.reg.reg & 0xF) << 16);
                arg += 2;
                break;
            case 'X': // ldrd and strd: an even register and the next
                if (arg->data.reg.reg < 0 || arg->data.reg.reg > 14 || (arg->data.reg.reg % 2)) {
                    CError_Internal("PCodeAssembly.c", 0x205);
                }
                insn |= (arg->data.reg.reg & 0xF) << 12;
                arg += 2;
                break;
            case 'Y':
                format++;
                arg++;
                if (*format == 'f') {
                    insn |= (arg->data.imm.value & 0xF) << 16;
                    format++;
                    arg++;
                }
                break;
            case 'y':
                insn |= (arg->data.reg.reg & 0xF) << 16;
                format++;
                arg++;
                break;
            case 'J': { // a VFP register list: its first register and its length
                Boolean single;
                SInt32 first;
                SInt32 count;
                SInt32 last;
                UInt32 bits;

                single = *format == '0' || *format == '3';
                last = single ? 31 : 15;
                first = 0;
                count = 0;
                mask = arg->data.imm.value;
                bits = mask;
                while (!(bits & 1)) {
                    bits >>= 1;
                    first++;
                }
                while (bits & 1) {
                    bits >>= 1;
                    count++;
                }
                switch (*format) {
                    case '0':
                        insn |= (((first >> 1) & 0xF) << 12) | ((first & 1) << 22) | (count & 0xFF);
                        break;
                    case '1':
                        insn |= ((first & 0xF) << 12) | ((count * 2) & 0xFF);
                        break;
                    case '2':
                        insn |= ((first & 0xF) << 12) | ((count * 2 + 1) & 0xFF);
                        break;
                    case '3':
                        insn |= ((first >> 1) & 0xF) | ((first & 1) << 5);
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x256);
                        break;
                }
                arg++;
                for (i = 0; i <= last; i++) {
                    if ((1 << i) & mask) {
                        arg++;
                    }
                }
                format++;
                break;
            }
            case 'n':
                insn |= (arg->data.imm.value & 0xF) << 8;
                arg++;
                break;
            case 'o': // a coprocessor opcode
                switch (*format) {
                    case '1':
                        insn |= (arg->data.imm.value & 0xF) << 20;
                        format++;
                        break;
                    case '2':
                        insn |= (arg->data.imm.value & 7) << 5;
                        format++;
                        break;
                    case '3':
                        insn |= (arg->data.imm.value & 7) << 21;
                        format++;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x294);
                        break;
                }
                arg++;
                break;
            case 'b': // bkpt's 16 bits, or a Thumb bkpt's 8
                if (*format == '8') {
                    insn |= (UInt8)arg->data.imm.value;
                    format++;
                } else {
                    insn |=
                        (arg->data.imm.value & 0xF) | (((arg->data.imm.value >> 4) & 0xFFF) << 8);
                }
                arg++;
                break;
            case 'v': // swi's 24 bits, or a Thumb swi's 8
                if (*format == '8') {
                    insn |= arg->data.imm.value & 0xFF;
                    format++;
                } else {
                    insn |= arg->data.imm.value & 0xFFFFFF;
                }
                arg++;
                break;
            case 'd': // a Thumb word offset: 5 bits (d7) or 8
                if (*format == '7') {
                    if (arg->kind == 4) {
                        obj = arg->data.mem.obj;
                        if (obj->datatype != DLOCAL) {
                            CError_Internal("PCodeAssembly.c", 0x322);
                        }
                        insn |= (((arg->data.mem.offset + local_offset(obj)) >> 2) & 0x1F) << 6;
                    } else if (arg->kind == 6) {
                        insn |= ((LABEL_OFFSET(arg) - (pcode->offset + 4)) & 0x1F) << 6;
                    } else if (arg->kind == 2) {
                        insn |= ((arg->data.imm.value >> 2) & 0x1F) << 6;
                    } else {
                        CError_Internal("PCodeAssembly.c", 0x32D);
                    }
                    format++;
                } else {
                    if (arg->kind == 4) {
                        obj = arg->data.mem.obj;
                        if (obj->datatype != DLOCAL) {
                            CError_Internal("PCodeAssembly.c", 0x334);
                        }
                        insn |= (UInt8)((arg->data.mem.offset + local_offset(obj)) >> 2);
                    } else if (arg->kind == 6) {
                        insn |= (UInt8)(LABEL_OFFSET(arg) - (pcode->offset + 4));
                    } else if (arg->kind == 2) {
                        insn |= (arg->data.imm.value >> 2) & 0xFF;
                    } else {
                        CError_Internal("PCodeAssembly.c", 0x33F);
                    }
                }
                arg++;
                break;
            case '5':
            case 'F': // addressing mode 5: the coprocessor loads and stores
                insn |= mode5_bits[pcode->unk2B];
                switch (pcode->unk2B) {
                    case 0x0C:
                    case 0x19:
                    case 0x26:
                        if (arg[1].kind == 2) {
                            offset = arg[1].data.imm.value;
                        } else {
                            obj = arg[1].data.mem.obj;
                            offset = arg[1].data.mem.offset;
                            if (obj->datatype != DLOCAL) {
                                CError_Internal("PCodeAssembly.c", 0x3F9);
                            } else {
                                offset += local_offset(obj);
                                if (offset < 0 || offset > 0x3FF) {
                                    CError_Internal("PCodeAssembly.c", 0x3F5);
                                }
                                if (offset % 4) {
                                    CError_Internal("PCodeAssembly.c", 0x3F6);
                                }
                            }
                        }
                        if (offset < 0) {
                            offset = -offset;
                        } else {
                            insn |= 0x800000;
                        }
                        insn |= ((arg[0].data.reg.reg & 0xF) << 16) | ((offset >> 2) & 0xFFF);
                        arg += 2;
                        break;
                    case 0x33:
                        if (arg[1].kind != 2) {
                            CError_Internal("PCodeAssembly.c", 0x40E);
                        }
                        insn |=
                            ((arg[0].data.reg.reg & 0xF) << 16) | (arg[1].data.imm.value & 0xFFF);
                        arg += 2;
                        break;
                    default:
                        CError_Internal("PCodeAssembly.c", 0x414);
                        break;
                }
                break;
            case 'm':
                if (arg->kind != 2) {
                    CError_Internal("PCodeAssembly.c", 0x418);
                }
                format++;
                insn |= arg->data.imm.value;
                arg++;
                break;
            case '!':
            case '#':
            case '+':
            case ',':
            case '=':
            case '[':
            case ']':
            case '^':
                break;
            default:
                CError_Internal("PCodeAssembly.c", 0x41E);
                break;
        }
    }
    return insn;
}

// 0x517130: the call pseudo-instructions become their instructions
static void expand_calls(void) {
    PCodeBlock* block;
    PCode* pcode;
    PCode* next;
    PCode* newpc;
    SInt16 reg;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = next) {
            next = pcode->nextPCode;
            switch (pcode->op) {
                case PC_CALL_2:
                    // call sym: bl sym
                    if (pcode->args[0].kind != 4) {
                        CError_Internal("PCodeAssembly.c", 0x43E);
                    }
                    newpc = emitpcodebefore(pcode, PC_BL, 0, NULL, pcode->args[0].data.mem.obj);
                    newpc->offset = pcode->offset;
                    newpc->cond = pcode->cond;
                    break;
                case PC_CALL_3:
                    // call [Rm]: mov lr, pc, then bx Rm (interworking) or mov pc, Rm
                    reg = pcode->args[0].data.reg.reg;
                    if (reg == 14) {
                        CError_Internal("PCodeAssembly.c", 0x445);
                    }
                    newpc = emitpcodebefore(pcode, PC__MOV, 14, 15);
                    newpc->offset = pcode->offset;
                    newpc->cond = pcode->cond;
                    if (copts.interworking) {
                        newpc = emitpcodebefore(pcode, PC_BX, reg);
                    } else {
                        newpc = emitpcodebefore(pcode, PC__MOV, 15, reg);
                    }
                    newpc->offset = pcode->offset + 4;
                    newpc->cond = pcode->cond;
                    break;
                case 0x1D9:
                    // Thumb call sym: the bl pair
                    if (pcode->args[0].kind != 4) {
                        CError_Internal("PCodeAssembly.c", 0x452);
                    }
                    newpc = emitpcodebefore(pcode, 0x1D7, 0, NULL, pcode->args[0].data.mem.obj);
                    newpc->offset = pcode->offset;
                    break;
                case 0x1DA:
                    // Thumb call [Rm]: mov lr, pc and mov pc, Rm; interworking, a bx Rm after it
                    // (flag 0x100000; a warning before ARMv5) or a bl to the runtime's
                    // __call_via_rN
                    reg = pcode->args[0].data.reg.reg;
                    if (!copts.interworking) {
                        newpc = emitpcodebefore(pcode, PC_T_MOV_3, 14, 15);
                        newpc->offset = pcode->offset;
                        newpc->cond = pcode->cond;
                        newpc = emitpcodebefore(pcode, PC_T_MOV_3, 15, reg);
                        newpc->offset = pcode->offset + 2;
                    } else if (pcode->flags & 0x100000) {
                        if (!(b137_data_0063D58A & 0x40000000)) {
                            b137_func_00521D30(0x1F);
                        }
                        newpc = emitpcodebefore(pcode, PC_T_MOV_3, 14, 15);
                        newpc->offset = pcode->offset;
                        newpc->cond = pcode->cond;
                        newpc = emitpcodebefore(pcode, PC_T_BX, reg);
                        newpc->offset = pcode->offset + 2;
                    } else if (reg <= 7) {
                        newpc = emitpcodebefore(
                            pcode, 0x1D7, 0, NULL, CodeGen_GetRuntimeObject(RT_CALL_VIA_R0 + reg)
                        );
                        newpc->offset = pcode->offset;
                    }
                    break;
                default:
                    continue;
            }
            deletepcode(pcode);
        }
    }
}

// 0x517390: encode the function into its code, with its relocations and mapping symbols
void assemblefunction(Object* func, void* info, SInt32 size) {
    const char* code_sym;
    const char* cur_sym;
    UInt8* buf;
    PCodeBlock* block;
    PCode* pcode;
    UInt32 insn;

    code_sym = cur_sym = copts.thumb ? "$t" : "$a";
    expand_calls();
    buf = lalloc(size);
    relocs_tail = relocs = NULL;
    mapsyms_tail = mapsyms = NULL;
    add_mapping_symbol(0, cur_sym);

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            if (pcode->op == PC_DCD || pcode->op == 0x1E2) {
                if (cur_sym[1] != 'd') {
                    cur_sym = "$d";
                    add_mapping_symbol(pcode->offset, cur_sym);
                }
            } else if (cur_sym[1] != code_sym[1]) {
                cur_sym = code_sym;
                add_mapping_symbol(pcode->offset, cur_sym);
            }
            if (pcode->flags & 0x1000) {
                CError_Internal("PCodeAssembly.c", 0x4C2); // a generic instruction was not expanded
            }
            insn = BE_EncodeInstruction(pcode);
            if (pcode->op == 0x1D7 || pcode->op == 0x21F) {
                // Thumb bl and blx: two halfwords
                write_halfword(buf, pcode->offset, insn >> 16);
                write_halfword(buf, pcode->offset + 2, insn & 0xFFFF);
            } else if (opcodeinfo[pcode->op].size == 2) {
                write_halfword(buf, pcode->offset, insn);
            } else {
                write_word(buf, pcode->offset, insn);
            }
        }
    }

    b137_func_004EBA40(func, info, buf, size, relocs, mapsyms);
}
