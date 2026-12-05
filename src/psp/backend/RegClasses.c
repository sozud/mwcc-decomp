#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"
#include "psp/BE.h"
#include "compiler/Registers.h"
#include "compiler/CParser.h"
#include "compiler/CError.h"
#include "psp/RegClasses.h"
#include "psp/RegisterInfo.h"

// mwccpsp 3.0.1, 0x462050..0x4622E0: per-register-class bookkeeping (seven
// classes of up to 128 registers). The original unit name is not known; the
// functions sit just before ObjGen.c in the link. Tables are named by
// address until they are identified.

extern SInt32 data_00625A98[7];
extern SInt32 data_00624588[7];
extern SInt32 data_00624BCC[7];
extern SInt32 data_00625350;
extern void bitvectorinitialize(UInt32* bv, UInt32 size, UInt32 initial);

// VarInfo's 3.0.1 layout is not rebuilt yet; these are its register fields.
#define VARINFO_FLAGS(vi) (*(UInt8*)&((VarInfo*)(vi))->flags) // +0x26
#define VARINFO_RCLASS(vi) (*(char*)&((VarInfo*)(vi))->rclass) // +0x27
#define VARINFO_REG(vi) (*(SInt16*)&((VarInfo*)(vi))->reg) // +0x28
#define OBJECT_VARINFO(obj) (*(void**)&((Object*)(obj))->u.var.info) // +0x28

// The registers a function writes, per class, kept by name for callers
// (0x461DF0, 0x461E40).
typedef struct FuncRegUse {
    struct FuncRegUse* next;
    Object* func;
    UInt32 written[7];
} FuncRegUse; // 0x24

extern FuncRegUse* data_005EAD88[0x80];

// 0x461D60: the registers a function with internal linkage was recorded
// to use, per class; -1 if not known
void func_00461D60(Object* func, SInt32* regs) {
    RegClass301 rclass;
    FuncRegUse* e;

    for (rclass = 0; rclass < 7; rclass++) {
        regs[rclass] = -1;
    }
    if (!CParser_HasInternalLinkage(func)) {
        return;
    }
    for (e = data_005EAD88[func->name->hashval & 0x7F]; e; e = e->next) {
        if (e->func == func) {
            break;
        }
    }
    if (!e) {
        return;
    }
    for (rclass = 0; rclass < 7; rclass++) {
        regs[rclass] = e->written[rclass];
    }
}

void func_00461DF0(Object* func) {
    FuncRegUse* r = galloc(sizeof(FuncRegUse));

    r->func = func;
    func_00461E40(r->written);
    r->next = data_005EAD88[func->name->hashval & 0x7F];
    data_005EAD88[func->name->hashval & 0x7F] = r;
}

void func_00461E40(UInt32* written) {
    RegClass301 i;
    MPCodeBlock* block;
    MPCode* pc;
    MOperand* op;
    UInt32 n;

    for (i = 0; i < 7; i++) {
        written[i] = 0;
    }
    for (block = data_00624FD0; block; block = block->next) {
        for (pc = block->first; pc; pc = pc->next) {
            for (n = pc->argcount, op = pc->args; n--; op++) {
                if (op->kind == 0 && (op->flags & 2)) {
                    written[(char)op->rclass] |= BIT32(op->reg);
                }
            }
        }
    }
}

// 0x461EE0 (ObjGen_Setup): forget every function's register use
void func_00461EE0(void) {
    int i;

    for (i = 0; i < 0x80; i++) {
        data_005EAD88[i] = NULL;
    }
}

// 0x461F50
SInt32 func_00461F50(void) {
    RegClass301 rclass;
    SInt32 total;

    total = 0;
    for (rclass = 0; rclass < 7; rclass++) {
        total += data_006241E0[rclass];
    }
    return total;
}

// 0x461F80
void func_00461F80(void) {
    RegClass301 rclass;

    for (rclass = 0; rclass < 7; rclass++) {
        if (data_00625A98[rclass] < data_00624588[rclass]) {
            data_00625A98[rclass] = data_00624588[rclass];
        } else {
            data_00624588[rclass] = data_00625A98[rclass];
        }
    }
}

// 0x461FC0
void func_00461FC0(void) {
    RegClass301 rclass;

    for (rclass = 0; rclass < 7; rclass++) {
#if MWCCPS2
        if (data_00625A98[rclass] < 0 || data_00625A98[rclass] >= 0x7FF8) {
#else
        if (data_00625A98[rclass] < 0 || data_00625A98[rclass] > 0x7FF7) {
#endif
            CError_Error(0x14F);
        }
    }
    if (data_00625350) {
        return;
    }
    for (rclass = 0; rclass < 7; rclass++) {
#if MWCCPS2
        if (data_00625A98[rclass] > data_00624588[rclass]) {
#else
        if (data_00624588[rclass] < data_00625A98[rclass]) {
#endif
            data_00624588[rclass] = data_00625A98[rclass];
        }
        if (data_00625A98[rclass] > 0x100) {
            data_00625A98[rclass] = data_00624BCC[rclass];
        }
    }
}

void func_00462050(void) {
    RegClass301 rclass;

    for (rclass = 0; rclass < 7; rclass++) {
        data_00624588[rclass] = data_00625A98[rclass];
        data_00624BCC[rclass] = data_00624588[rclass];
    }
}

SInt32 func_00462090(char rclass) {
    SInt32 reg;

    reg = -1;
    if (data_00625478[rclass] < data_00624670[rclass]) {
        reg = data_0060EF70[rclass][data_00625478[rclass]++];
    }
    return reg;
}

#if MWCCPS2
// b210: at most 32 registers per class, so the free set is one word
UInt32 func_004620D0(char rclass) {
    UInt32 mask;
    SInt32 i;
    SInt32 reg;

    mask = 0;
    for (i = 0; i < data_006241E0[rclass]; i++) {
        reg = data_0060E038[rclass][i];
        if (!data_0060FEE8[rclass][reg]) {
            mask |= 1 << reg;
        }
    }
    return mask;
}
#else
UInt32* func_004620D0(char rclass) {
    UInt32* bv;
    SInt32 i;
    SInt32 reg;

    bv = oalloc(((data_00624744[rclass] + 31) >> 5) * 4);
    bitvectorinitialize(bv, data_00624744[rclass], 0);
    for (i = 0; i < data_006241E0[rclass]; i++) {
        reg = data_0060E038[rclass][i];
        if (!data_0060FEE8[rclass][reg]) {
            bv[reg >> 5] |= BIT32(reg);
        }
    }
    return bv;
}
#endif

SInt32 func_00462160(char rclass) {
    SInt32 count;
    SInt32 i;

    count = 0;
    for (i = 0; i < data_00624744[rclass]; i++) {
        if (!data_0060FEE8[rclass][i]) {
            count++;
        }
    }
    return count;
}

#if MWCCPS2
// b210/b198 (0x46D600): a variable kept in the register it arrived in
void retain_register(Object* obj, RegClass rclass, short reg) {
    VarInfo* vi;

    vi = obj->u.var.info;
    data_0060FEE8[rclass][reg] = 1;
    vi->flags |= 2;
    vi->rclass = rclass;
    vi->reg = reg;
}

#endif
#if MWCCPS2 && !(MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52)
void func_004621A0(Object* obj, char rclass) {
    void* vi;
    SInt16 reg;
    int i;

    vi = OBJECT_VARINFO(obj);
    for (i = 0; i < data_00624670[rclass]; i++) {
        if (!data_0060FEE8[rclass][data_0060EF70[rclass][i]]) {
            reg = data_0060EF70[rclass][i];
            data_0060FEE8[rclass][reg] = 1;
            data_00625478[rclass]++;
            data_00624C1C[rclass]--;
            break;
        }
    }
    VARINFO_FLAGS(vi) |= 2;
    VARINFO_RCLASS(vi) = rclass;
    VARINFO_REG(vi) = reg;
}
#else
void func_004621A0(Object* obj, char rclass) {
    void* vi;
    SInt16 reg;

    vi = OBJECT_VARINFO(obj);
    reg = data_0060EF70[rclass][data_00625478[rclass]++];
    data_00624C1C[rclass]--;
    data_0060FEE8[rclass][reg] = 1;
    VARINFO_FLAGS(vi) |= 2;
    VARINFO_RCLASS(vi) = rclass;
    VARINFO_REG(vi) = reg;
}
#endif

void func_004621F0(void) {
    RegClass301 rclass;
    int i;

    for (rclass = 0; rclass < 7; rclass++) {
        for (i = 0; i < BE_MAX_CLASS_REGS; i++) { // b210: 32
            data_0060FEE8[rclass][i] = 0;
        }
    }
    for (rclass = 0; rclass < 7; rclass++) {
        data_00625478[rclass] = 0;
    }
    data_00625350 = 1;
    func_004B8C50();
    for (rclass = 0; rclass < 7; rclass++) {
        data_00625A98[rclass] = data_00624744[rclass];
    }
    coloring = 1;
}

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
void func_004622D0(void) {}
#else
void func_004622D0(void) {}
#endif
