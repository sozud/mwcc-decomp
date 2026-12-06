// mwccarm b137's load and store expansion (0x50BC40..0x50BF90, between Peephole.c and
// PCodeExpandThumb.c; no assert names the file). Before the generic PCode is expanded, a byte,
// halfword or word access to an object whose offset the instruction cannot reach becomes the
// object's address (iLDA of its high bits) in a new register and a displaced access: always for a
// static object (from its section's base), and in Thumb for a local of fewer than 4 bytes (from the
// object itself, or from the frame's base objects).
#include "arm/PCode.h"
#include "arm/ObjGen.h"
#include "arm/StackFrame.h"
#include "compiler/Alias.h"
#include "compiler/objects.h"

extern SInt32 used_virtual_registers[RegClassMax];
extern Boolean b137_data_0063D594; // Thumb
extern int b137_func_004F9680(Object* obj); // the local is an incoming argument
extern void b137_func_005015A0(PCode* from, PCode* to); // PCodeInfo.c: the memory flags and alias
extern SInt32 b137_func_00501690(Boolean issigned, int size); // PCodeInfo.c: the reach of an access
extern Alias* Alias_MakeDisplAlias301(Alias* alias, SInt32 offset, SInt32 size);

// past this many virtual registers, every expansion shares one base register
#define MAX_VIRTUAL_REGS 0x511F

static int have_local_base; // 0x627DE0
static int local_base; // 0x627DE4
static int have_static_base; // 0x627DD8
static int static_base; // 0x627DDC

// 0x50BC40
static Boolean is_static_access(PCode* pcode) {
    return pcode->args[1].data.mem.obj->datatype != DLOCAL;
}

// 0x50BC50: from the base of the object's section
static void expand_static_access(PCode* pcode, short op, int size) {
    SInt32 mask;
    int reg;
    Object* obj;
    SInt32 offset;
    Object* base;
    SInt32 baseoffset;
    int basereg;
    SInt32 hi;

    // b137 tests the signed flag (flags2) through a byte: it is always clear here
    mask = b137_func_00501690((UInt8)(pcode->flags & PCODE_FLAGS2(0x2000000)), size);
    reg = pcode->args[0].data.reg.reg;
    obj = pcode->args[1].data.mem.obj;
    offset = pcode->args[1].data.mem.offset;
    baseoffset = 0;
    if (used_virtual_registers[0] < MAX_VIRTUAL_REGS) {
        basereg = used_virtual_registers[0]++;
    } else {
        if (!have_static_base) {
            static_base = used_virtual_registers[0]++;
            have_static_base = 1;
        }
        basereg = static_base;
    }
    ObjGen_GetSectionRelative(obj, &base, &baseoffset);
    offset += baseoffset;
    hi = ~mask & offset;
    emitpcodebefore(pcode, PC_ILDA, basereg, base, hi);
    if (pcode->alias && pcode->alias->object) {
        pcode->prevPCode->alias = Alias_MakeDisplAlias301(pcode->alias, hi - baseoffset, 1);
    } else {
        pcode->prevPCode->alias = pcode->alias;
    }
    emitpcodebefore(pcode, op, reg, basereg, offset & mask);
    b137_func_005015A0(pcode, pcode->prevPCode);
    pcode->prevPCode->alias = pcode->alias;
    deletepcode(pcode);
}

// 0x50BD90: a local beyond the reach from its own address, else from the frame's base object
static void expand_local_access(PCode* pcode, short op, int size) {
    SInt32 mask;
    int reg;
    Object* obj;
    SInt32 offset;
    SInt32 hi;
    SInt32 lo;
    int basereg;

    mask = b137_func_00501690((UInt8)(pcode->flags & PCODE_FLAGS2(0x2000000)), size);
    obj = pcode->args[1].data.mem.obj;
    offset = pcode->args[1].data.mem.offset;
    reg = pcode->args[0].data.reg.reg;
    if (obj->u.var.offset + offset > mask) {
        hi = ~mask & offset;
        lo = offset & mask;
    } else {
        if (size < 4) {
            offset += arg_offset_adjust(obj);
        }
        hi = 0;
        lo = obj->u.var.offset + offset;
        if (b137_func_004F9680(obj)) {
            obj = base_of_args;
        } else {
            obj = base_of_locals;
        }
    }
    if (used_virtual_registers[0] < MAX_VIRTUAL_REGS) {
        basereg = used_virtual_registers[0]++;
    } else {
        if (!have_local_base) {
            local_base = used_virtual_registers[0]++;
            have_local_base = 1;
        }
        basereg = local_base;
    }
    emitpcodebefore(pcode, PC_ILDA, basereg, obj, hi);
    emitpcodebefore(pcode, op, reg, basereg, lo);
    b137_func_005015A0(pcode, pcode->prevPCode);
    deletepcode(pcode);
}

// 0x50BEC0
void expandloadsandstores(void) {
    PCodeBlock* block;
    PCode* pcode;
    short op;
    int size;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            switch (pcode->op) {
                case PC_ILDB:
                    op = PC_ILDBD;
                    size = 1;
                    break;
                case PC_ISTB:
                    op = PC_ISTBD;
                    size = 1;
                    break;
                case PC_ILDH:
                    op = PC_ILDHD;
                    size = 2;
                    break;
                case PC_ISTH:
                    op = PC_ISTHD;
                    size = 2;
                    break;
                case PC_ILDW:
                    op = PC_ILDWD;
                    size = 4;
                    break;
                case PC_ISTW:
                    op = PC_ISTWD;
                    size = 4;
                    break;
                default:
                    continue;
            }
            if (is_static_access(pcode)) {
                expand_static_access(pcode, op, size);
            } else if (size < 4 && b137_data_0063D594 && pcode->op != PC_ILDA) {
                expand_local_access(pcode, op, size);
            }
        }
    }
}
