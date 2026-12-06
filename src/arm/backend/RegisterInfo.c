#include "compiler/RegisterInfo.h"
#include "compiler/CError.h"
#include "compiler/CParser.h"
#include "compiler/common.h"
#include "compiler/objects.h"
#include "compiler/types.h"

// mwccarm b137 RegisterInfo.c (0x526550..0x527440; b137 names it from 0x527070): the target's register facts and the
// explicit register variables (`register int x asm("r4")`, whose RegInfo list the parser keeps).
// The PowerPC back end's RegisterInfo.c (src/compiler/backend) is the model for the names; b137
// has one register class, the GPRs (class 0).

extern UInt8 reg_state[RegClassMax][RegisterMax];
extern char* register_class_name[RegClassMax];
extern RegInfo* b137_data_0063A814; // the explicit register variables (reg_info_list)
extern SInt32 b137_data_0063CD38[RegClassMax]; // the registers explicit register variables may take
extern Boolean b137_data_0063D594; // Thumb code
extern UInt8 b137_data_006463A5; // nonzero: assign the explicit register variables
extern void b137_func_00553350(int error, ...); // a back-end error
extern void b137_func_00521D00(int warning, ...); // a back-end warning
extern void* memset(void* dst, int c, unsigned long n);
extern SInt32 n_real_registers[RegClassMax];
extern SInt32 n_scratch_registers[RegClassMax];
extern SInt32 scratch_registers[RegClassMax][RegisterMax];
extern Boolean uses_frame_pointer; // 0x6464A7
extern SInt32 frame_pointer; // 0x63A704: the frame base register (sp, or the frame pointer)
extern SInt32 objgen_sbreg; // the static base register
extern Boolean b137_data_006464A5; // the function makes no calls (but of runtime routines)
extern SInt32 b137_data_0063A7C4; // Thumb: the last nonvolatile register, kept for large offsets

// 0x526550: the register class a value of the type lives in, -2 if none (an aggregate, a long
// long, a member pointer of more than a word)
char b137_func_00526550(Type* type) {
    switch (type->type) {
        case TYPEINT:
            if (TYPE_INTEGRAL(type)->integral < 0x11) {
                return 0;
            }
            return -2;
        case TYPEFLOAT:
            return 0;
        case TYPEENUM:
        case TYPEPOINTER:
            return 0;
        case TYPEMEMBERPOINTER:
            if (type->type == TYPEMEMBERPOINTER && type->size == 4) {
                return 0;
            }
            return -2;
        default:
            return -2;
    }
}

// 0x526B00 (init_registers): the GPRs, the reserved ones (pc, sp, the static base and the frame
// pointer; the high registers in Thumb), the nonvolatile registers in the order they are taken and
// the scratch registers calls clobber
void init_target_registers(void) {
    int reg;

    register_class_name[0] = "GPR";
    register_class_format[0] = "r%ld";
    n_real_registers[0] = 16;
    reg_state[0][15] = RegState_Reserved;
    reg_state[0][13] = RegState_Reserved;
    if ((copts.PID && !copts.pace_native_object) || copts.pace_native_object) {
        reg_state[0][9] = RegState_Reserved;
    }
    if (copts.pace_native_object) {
        reg_state[0][10] = RegState_Reserved;
    }
    if (copts.thumb) {
        reg_state[0][14] = RegState_Reserved;
        reg_state[0][12] = RegState_Reserved;
        reg_state[0][11] = RegState_Reserved;
        reg_state[0][10] = RegState_Reserved;
        reg_state[0][9] = RegState_Reserved;
        reg_state[0][8] = RegState_Reserved;
    }
    if (uses_frame_pointer) {
        frame_pointer = copts.thumb ? 7 : 11;
        reg_state[0][frame_pointer] = RegState_Reserved;
    } else {
        frame_pointer = 13;
    }
    objgen_sbreg = copts.pace_native_object ? 10 : 9;

    n_nonvolatile_registers[0] = 0;
    if (b137_data_006464A5 && !copts.thumb) {
        nonvolatile_registers[0][n_nonvolatile_registers[0]++] = 14;
    }
    for (reg = 4; reg <= 11; reg++) {
        if (reg_state[0][reg] != RegState_Reserved) {
            nonvolatile_registers[0][n_nonvolatile_registers[0]++] = reg;
        }
    }
    assignable_registers[0] = n_nonvolatile_registers[0] - 1;
    if (copts.thumb) {
        b137_data_0063A7C4 = nonvolatile_registers[0][assignable_registers[0]];
        assignable_registers[0]--;
    }

    n_scratch_registers[0] = 0;
    scratch_registers[0][n_scratch_registers[0]++] = 0;
    scratch_registers[0][n_scratch_registers[0]++] = 1;
    scratch_registers[0][n_scratch_registers[0]++] = 2;
    scratch_registers[0][n_scratch_registers[0]++] = 3;
    if (!copts.thumb) {
        if (!b137_data_006464A5) {
            scratch_registers[0][n_scratch_registers[0]++] = 14;
        }
        scratch_registers[0][n_scratch_registers[0]++] = 12;
    }
    optimizing = copts.optimization_level != 0;
}

// 0x527070
char GetRegisterClassName(RegClass rclass) {
    switch (rclass) {
        case 0:
            return 'r';
        default:
            CError_Internal("RegisterInfo.c", 320);
            return '?';
    }
}

// 0x5270A0 (BE_ColorRegisters): empty in b137
void b137_func_005270A0(RegClass rclass) {}

// 0x5270B0 (InterferenceGraph.c): empty in b137
void b137_func_005270B0(void) {}

// 0x5270C0: an explicit register variable takes its register
void b137_func_005270C0(Object* obj, ObjRegInfo* ri) {
    char rclass;
    char reg;
    VarInfo* vi;

    rclass = ri->rclass - 1;
    if (rclass < 0 || rclass >= RegClassMax) {
        CError_Internal("RegisterInfo.c", 377);
    }
    reg = ri->reg;
    if (reg_state[rclass][reg]) {
        b137_func_00553350(10, obj, register_class_name[rclass], reg);
        return;
    }
    reg_state[rclass][reg] = 1;
    vi = obj->datatype == DLOCAL ? obj->u.var.info : NULL;
    vi->rclass = rclass;
    vi->flags |= VarInfoFlag_InReg;
    vi->reg = ri->reg;
    vi->regHi = 0;
}

// 0x527160: assigns a class's explicit register variables; a register skipped below one in use
// is a warning. Returns the first register after them (the first nonvolatile one after a warning).
int b137_func_00527160(RegClass rclass) {
    SInt32 used[16];
    RegInfo* ri;
    Object* obj;
    VarInfo* vi;
    char name[2];
    int i;
    int reg;
    int first;
    int top;
    int warned;

    first = top = GetABIFirstNonVolatile(rclass);
    for (i = 0; i < 16; i++) {
        used[i] = 0;
    }
    for (ri = b137_data_0063A814; ri; ri = ri->next) {
        if (rclass == (char)(ri->reginfo.rclass - 1)) {
            reg = ri->reginfo.reg;
            used[reg - first] = reg;
            if (reg >= top) {
                top = reg + 1;
            }
            obj = ri->object;
            if (obj && obj->otype == OT_OBJECT) {
                vi = obj->datatype == DLOCAL ? obj->u.var.info : NULL;
                if (vi->reg) {
                    CError_Internal("RegisterInfo.c", 428);
                }
                b137_func_005270C0(obj, &ri->reginfo);
            } else {
                b137_func_00553350(11, ri->name->name);
            }
        }
    }
    warned = 0;
    for (i = 0; i < b137_data_0063CD38[rclass]; i++) {
        if (!used[i]) {
            for (i++; i < b137_data_0063CD38[rclass]; i++) {
                if (used[i]) {
                    name[0] = GetRegisterClassName(rclass);
                    name[1] = 0;
                    b137_func_00521D00(0x13, name, used[i] - 1);
                    warned++;
                    break;
                }
            }
        }
    }
    return warned ? first : top;
}

// 0x527320
int GetABIFirstNonVolatile(RegClass rclass) {
    switch (rclass) {
        case 0:
            return nonvolatile_registers[0][0];
        default:
            return -1;
    }
}

// 0x527340 (Coloring.c): the variable is bound to a register of its own
int b137_func_00527340(Object* obj) {
    ObjRegInfo* ri = Registers_GetRegInfo(obj);

    if (ri && ri->rclass) {
        return 1;
    }
    return 0;
}

// 0x527370 (ObjGen_Setup): no explicit register variables yet, and how many registers they may take
void b137_func_00527370(void) {
    RegClass rclass;
    int n;

    b137_data_0063A814 = NULL;
    b137_data_006463A5 = 1;
    for (rclass = 0; rclass < RegClassMax; rclass++) {
        if (b137_data_0063D594) {
            n = 7;
        } else {
            n = 12;
        }
        b137_data_0063CD38[rclass] = n - GetABIFirstNonVolatile(rclass) - 3;
    }
}

// 0x5273D0 (ObjGen.c): assigns the explicit register variables of every class
void b137_func_005273D0(void) {
    RegClass rclass;

    if (b137_data_006463A5) {
        memset(reg_state, 0, sizeof(reg_state));
        for (rclass = 0; rclass < RegClassMax; rclass++) {
            b137_func_00527160(rclass);
        }
    }
}

// 0x527410
ObjRegInfo* Registers_GetRegInfo(Object* obj) {
    if (obj) {
        switch (obj->datatype) {
            case DDATA:
                return &obj->u.data.reginfo;
            default:
                return NULL;
        }
    }
    return NULL;
}
