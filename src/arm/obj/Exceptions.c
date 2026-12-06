#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/Alias.h"
#include "compiler/CError.h"
#include "compiler/CException.h"
#include "compiler/CFunc.h"
#include "compiler/CInit.h"
#include "compiler/CompilerTools.h"
#include "compiler/Exceptions.h"
#include "compiler/objects.h"
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "arm/ObjGen.h"
#include "arm/StackFrame.h"
#include "compiler/CParser.h"

// mwccarm b137 Exceptions.c (0x4F9390..0x4FAFD0): the exception tables of the ARM back end. It
// is PSP 3.0.1's (src/psp/backend/Exceptions.c) reworked: the action kinds b137 adds, the
// register locals the unwinder needs noted as aliases, the tables written through ObjGen.
// Functions are in link order.

typedef struct EANode {
    struct EANode* dagListNext;
    struct EANode* prev;
    ExceptionAction* action;
    UInt16 count;
    UInt16 actionOffset;
} EANode;

typedef struct PCAction {
    struct PCAction* next;
    struct PCAction* prev;
    PCode* firstInstr;
    PCode* lastInstr;
    ExceptionAction* actions;
    EANode* node;
} PCAction;

typedef struct ExceptLocal {
    struct ExceptLocal* next;
    Object* object;
} ExceptLocal; // a local an action names, once per function

EANode* DAG[EAT_NACTIONS]; // 0x63A0B8: the nodes made, by action type
static GList exceptmodule; // 0x616438: the table being built
static ObjDataReloc* except_refs; // 0x616434
static ObjDataReloc* last_except_ref; // 0x616430
static PCAction* pc_actions; // 0x61644C
static PCAction* last_pc_action; // 0x616448
static ExceptLocal* except_locals; // 0x63A86C
extern Alias* worst_case_func; // the alias the register locals join

extern int is_register_variable(Object* obj); // CodeGenExprs.c
extern void add_alias_member(Alias* parent, Alias* child);
extern int b137_func_004F3FA0(Object* obj); // a local's register, or -1
static RegClass exceptionlocalclass(Object* obj);

// 0x4F9390: a signed value in one to four bytes, its length in the low bits of the first
int func_0049F2A0(SInt32 value, UInt8* p) {
    if (value >= -0x40 && value < 0x40) {
        p[0] = value << 1;
        return 1;
    }
    if (value >= -0x2000 && value < 0x2000) {
        p[0] = ((value >> 8) << 2) | 1;
        p[1] = value;
        return 2;
    }
    if (value >= -0x100000 && value < 0x100000) {
        p[0] = ((value >> 16) << 3) | 3;
        p[1] = value >> 8;
        p[2] = value;
        return 3;
    }
    if (value >= -0x10000000 && value < 0x10000000) {
        p[0] = ((value >> 24) << 3) | 7;
        p[1] = value >> 16;
        p[2] = value >> 8;
        p[3] = value;
        return 4;
    }
    CError_FATAL(160);
    return 0;
}

// 0x4F9450: an unsigned value, as func_0049F2A0
int func_0049F1F0(UInt32 value, UInt8* p) {
    if (value < 0x80) {
        p[0] = value << 1;
        return 1;
    }
    if (value < 0x4000) {
        p[0] = ((value >> 8) << 2) | 1;
        p[1] = value;
        return 2;
    }
    if (value < 0x200000) {
        p[0] = ((value >> 16) << 3) | 3;
        p[1] = value >> 8;
        p[2] = value;
        return 3;
    }
    if (value < 0x20000000) {
        p[0] = ((value >> 24) << 3) | 7;
        p[1] = value >> 16;
        p[2] = value >> 8;
        p[3] = value;
        return 4;
    }
    CError_FATAL(217);
    return 0;
}

// 0x4F9500: makeEAnode: the node for an action chain, shared between chains with the same tail
EANode* func_0049F130(ExceptionAction* ea) {
    EANode* prev;
    EANode* node;
    EANode* parent;

    for (node = DAG[ea->type]; node; node = node->dagListNext) {
        if (node->action == ea) {
            return node;
        }
    }
    if (ea->prev) {
        prev = func_0049F130(ea->prev);
    } else {
        prev = NULL;
    }
    parent = prev;
    for (node = DAG[ea->type]; node; node = node->dagListNext) {
        if (node->prev == parent && CExcept_ActionCompare(node->action, ea)) {
            return node;
        }
    }
    node = lalloc(sizeof(EANode));
    node->prev = prev;
    node->action = ea;
    node->count = 0;
    node->dagListNext = DAG[ea->type];
    DAG[ea->type] = node;
    if (prev) {
        prev->count++;
    }
    return node;
}

// 0x4F95C0: append a signed value to the table
void Exceptions_PutSigned(SInt32 value) {
    UInt8 buf[4];

    AppendGListData(&exceptmodule, buf, func_0049F2A0(value, buf));
}

// 0x4F95F0: append an unsigned value to the table
void func_0049F100(UInt32 value) {
    UInt8 buf[4];

    AppendGListData(&exceptmodule, buf, func_0049F1F0(value, buf));
}

// 0x4F9620: a word for obj's address, relocated
void Exceptions_PutReloc(Object* obj) {
    ObjDataReloc* ref;
    SInt32 offset;

    offset = exceptmodule.size;
    AppendGListLong(&exceptmodule, 0);
    if (!obj) {
        return;
    }
    ref = lalloc(sizeof(ObjDataReloc));
    ref->next = NULL;
    ref->target = obj;
    ref->offset = offset;
    ref->addend = 0;
    if (except_refs) {
        last_except_ref->next = ref;
    } else {
        except_refs = ref;
    }
    last_except_ref = ref;
}

// 0x4F9680: whether a local lives in a register the unwinder restores
int Exceptions_IsSavedRegisterLocal(Object* obj) {
    VarInfo* vi;

    vi = obj->datatype == DLOCAL ? obj->u.var.info : NULL;
    if (vi && (vi->flags & 1)) {
        return 1;
    }
    return 0;
}

// a local's offset from sp (StackFrame.c has the same)
static inline SInt32 local_offset(Object* obj) {
    if (Exceptions_IsSavedRegisterLocal(obj)) {
        return b137_data_0063CF8C - 0x10 + obj->u.var.offset;
    }
    return ((obj->u.var.info->flags & 0x80) ? b137_data_0063A278
                                            : b137_data_0063A278 + b137_data_0063A17C) +
        obj->u.var.offset;
}

static inline UInt32 CodeOffset(CLabel* label) {
    return label->pclabel->block->codeOffset;
}

// 0x4F96B0: allocateactioninfo: the records for node's chain of actions, up to a chain written
// before
void func_0049E330(EANode* node) {
    ExceptionAction* ea;
    int flags;
    int reg;
    int reg2;
    int i;

    while (node && (node->actionOffset == 0 || node->prev == NULL)) {
        if (node->actionOffset == 0) {
            node->actionOffset = exceptmodule.size;
        }
        flags = node->prev ? 0 : 0x80;
        ea = node->action;
        switch (ea->type) {
            case EAT_DESTROYLOCAL:
                AppendGListByte(&exceptmodule, flags | 2);
                Exceptions_PutSigned(local_offset(ea->data.destroy_local.local));
                Exceptions_PutReloc(ea->data.destroy_local.dtor);
                break;
            case EAT_DESTROYLOCALCOND:
                reg = b137_func_004F3FA0(ea->data.destroy_local_cond.cond);
                if (reg != -1) {
                    flags |= 0x40;
                }
                AppendGListByte(&exceptmodule, flags | 3);
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.destroy_local_cond.cond)
                );
                Exceptions_PutSigned(local_offset(ea->data.destroy_local_cond.local));
                Exceptions_PutReloc(ea->data.destroy_local_cond.dtor);
                break;
            case EAT_DESTROYLOCALOFFSET:
                AppendGListByte(&exceptmodule, flags | 2);
                Exceptions_PutSigned(
                    local_offset(ea->data.destroy_local_offset.local) +
                    ea->data.destroy_local_offset.offset
                );
                Exceptions_PutReloc(ea->data.destroy_local_offset.dtor);
                break;
            case EAT_DESTROYLOCALPOINTER:
                reg = b137_func_004F3FA0(ea->data.destroy_local_pointer.pointer);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 4);
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.destroy_local_pointer.pointer)
                );
                Exceptions_PutReloc(ea->data.destroy_local_pointer.dtor);
                break;
            case EAT_DESTROYLOCALARRAY:
                AppendGListByte(&exceptmodule, flags | 5);
                Exceptions_PutSigned(local_offset(ea->data.destroy_local_array.localarray));
                func_0049F100(ea->data.destroy_local_array.elements);
                func_0049F100(ea->data.destroy_local_array.element_size);
                Exceptions_PutReloc(ea->data.destroy_local_array.dtor);
                break;
            case EAT_ARM21:
                reg = b137_func_004F3FA0(ea->data.arm21.object);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 0x12);
                Exceptions_PutSigned(reg != -1 ? reg : local_offset(ea->data.arm21.object));
                reg = b137_func_004F3FA0(ea->data.arm21.x4);
                AppendGListByte(&exceptmodule, reg != -1 ? 0x20 : 0);
                Exceptions_PutSigned(reg != -1 ? reg : local_offset(ea->data.arm21.x4));
                func_0049F100(ea->data.arm21.xC);
                Exceptions_PutReloc(ea->data.arm21.dtor);
                break;
            case EAT_ARM19:
                reg = b137_func_004F3FA0(ea->data.arm19.object);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 0x10);
                Exceptions_PutSigned(reg != -1 ? reg : local_offset(ea->data.arm19.object));
                Exceptions_PutSigned(ea->data.arm19.x10);
                Exceptions_PutReloc(ea->data.arm19.dtor2);
                Exceptions_PutSigned(ea->data.arm19.x14);
                Exceptions_PutReloc(ea->data.arm19.dtor);
                break;
            case EAT_ARM20:
                reg = b137_func_004F3FA0(ea->data.arm19.object);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 0x11);
                Exceptions_PutSigned(reg != -1 ? reg : local_offset(ea->data.arm19.object));
                Exceptions_PutSigned(ea->data.arm19.x10);
                reg = b137_func_004F3FA0(ea->data.arm19.dtor2);
                AppendGListByte(&exceptmodule, reg != -1 ? 0x20 : 0);
                Exceptions_PutSigned(reg != -1 ? reg : local_offset(ea->data.arm19.dtor2));
                Exceptions_PutSigned(ea->data.arm19.x14);
                Exceptions_PutReloc(ea->data.arm19.dtor);
                break;
            case EAT_DESTROYBASE:
                reg = b137_func_004F3FA0(ea->data.destroy_base.objectptr);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 6);
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.destroy_base.objectptr)
                );
                Exceptions_PutSigned(ea->data.destroy_base.offset);
                Exceptions_PutReloc(ea->data.destroy_base.dtor);
                break;
            case EAT_DESTROYMEMBER:
                reg = b137_func_004F3FA0(ea->data.destroy_member.objectptr);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 7);
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.destroy_member.objectptr)
                );
                Exceptions_PutSigned(ea->data.destroy_member.offset);
                Exceptions_PutReloc(ea->data.destroy_member.dtor);
                break;
            case EAT_DESTROYMEMBERCOND:
                reg2 = b137_func_004F3FA0(ea->data.destroy_member_cond.cond);
                if (reg2 != -1) {
                    flags |= 0x40;
                }
                reg = b137_func_004F3FA0(ea->data.destroy_member_cond.objectptr);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 8);
                Exceptions_PutSigned(
                    reg2 != -1 ? reg2 : local_offset(ea->data.destroy_member_cond.cond)
                );
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.destroy_member_cond.objectptr)
                );
                Exceptions_PutSigned(ea->data.destroy_member_cond.offset);
                Exceptions_PutReloc(ea->data.destroy_member_cond.dtor);
                break;
            case EAT_DESTROYMEMBERARRAY:
                reg = b137_func_004F3FA0(ea->data.destroy_member_array.objectptr);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 9);
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.destroy_member_array.objectptr)
                );
                Exceptions_PutSigned(ea->data.destroy_member_array.offset);
                func_0049F100(ea->data.destroy_member_array.elements);
                func_0049F100(ea->data.destroy_member_array.element_size);
                Exceptions_PutReloc(ea->data.destroy_member_array.dtor);
                break;
            case EAT_DELETEPOINTER:
                reg = b137_func_004F3FA0(ea->data.delete_pointer.pointerobject);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 0xA);
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.delete_pointer.pointerobject)
                );
                Exceptions_PutReloc(ea->data.delete_pointer.deletefunc);
                break;
            case EAT_DELETELOCALPOINTER:
                reg = b137_func_004F3FA0(ea->data.delete_pointer.pointerobject);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 0x13);
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.delete_pointer.pointerobject)
                );
                break;
            case EAT_DELETEPOINTERCOND:
                reg2 = b137_func_004F3FA0(ea->data.delete_pointer_cond.cond);
                if (reg2 != -1) {
                    flags |= 0x40;
                }
                reg = b137_func_004F3FA0(ea->data.delete_pointer_cond.pointerobject);
                if (reg != -1) {
                    flags |= 0x20;
                }
                AppendGListByte(&exceptmodule, flags | 0xB);
                Exceptions_PutSigned(
                    reg2 != -1 ? reg2 : local_offset(ea->data.delete_pointer_cond.cond)
                );
                Exceptions_PutSigned(
                    reg != -1 ? reg : local_offset(ea->data.delete_pointer_cond.pointerobject)
                );
                Exceptions_PutReloc(ea->data.delete_pointer_cond.deletefunc);
                break;
            case EAT_CATCHBLOCK:
                AppendGListByte(&exceptmodule, flags | 0xC);
                Exceptions_PutReloc(ea->data.catch_block.catch_typeid);
                func_0049F100(CodeOffset(ea->data.catch_block.catch_label));
                Exceptions_PutSigned(local_offset(ea->data.catch_block.catch_info_object));
                break;
            case EAT_ACTIVECATCHBLOCK:
                AppendGListByte(&exceptmodule, flags | 0xD);
                Exceptions_PutSigned(local_offset(ea->data.active_catch_block.catch_info_object));
                break;
            case EAT_TERMINATE:
                AppendGListByte(&exceptmodule, flags | 0xE);
                break;
            case EAT_SPECIFICATION:
                AppendGListByte(&exceptmodule, flags | 0xF);
                func_0049F100(ea->data.specification.unexp_ids);
                func_0049F100(CodeOffset(ea->data.specification.unexp_label));
                Exceptions_PutSigned(local_offset(ea->data.specification.unexp_info_object));
                for (i = 0; i < ea->data.specification.unexp_ids; i++) {
                    Exceptions_PutReloc(ea->data.specification.unexp_id[i]);
                }
                break;
            default:
                CError_FATAL(2230);
                break;
        }
        node = node->prev;
    }
    if (node) {
        reg = node->actionOffset - exceptmodule.size;
        AppendGListByte(&exceptmodule, 1);
        Exceptions_PutSigned(reg);
    }
}

// 0x4FA460
void initializeexceptiontables(void) {
    int i;

    for (i = 0; i < EAT_NACTIONS; i++) {
        DAG[i] = NULL;
    }
    pc_actions = last_pc_action = NULL;
    except_locals = NULL;
}

// 0x4FA4F0: the register locals the actions name
int countexceptionactionregisters(ExceptionAction* actions) {
    int count = 0;

    while (actions) {
        switch (actions->type) {
            case EAT_DESTROYLOCALCOND:
                if (is_register_variable(actions->data.destroy_local_cond.cond)) {
                    count++;
                }
                break;
            case EAT_DESTROYLOCALPOINTER:
                if (is_register_variable(actions->data.destroy_local_pointer.pointer)) {
                    count++;
                }
                break;
            case EAT_DESTROYMEMBER:
                if (is_register_variable(actions->data.destroy_member.objectptr)) {
                    count++;
                }
                break;
            case EAT_DESTROYBASE:
                if (is_register_variable(actions->data.destroy_base.objectptr)) {
                    count++;
                }
                break;
            case EAT_DESTROYMEMBERCOND:
                if (is_register_variable(actions->data.destroy_member_cond.cond)) {
                    count++;
                }
                if (is_register_variable(actions->data.destroy_member_cond.objectptr)) {
                    count++;
                }
                break;
            case EAT_DESTROYMEMBERARRAY:
                if (is_register_variable(actions->data.destroy_member_array.objectptr)) {
                    count++;
                }
                break;
            case EAT_DELETEPOINTER:
            case EAT_DELETELOCALPOINTER:
                if (is_register_variable(actions->data.delete_pointer.pointerobject)) {
                    count++;
                }
                break;
            case EAT_DELETEPOINTERCOND:
                if (is_register_variable(actions->data.delete_pointer_cond.cond)) {
                    count++;
                }
                if (is_register_variable(actions->data.delete_pointer_cond.pointerobject)) {
                    count++;
                }
                break;
            case EAT_ARM19:
            case EAT_ARM20:
                if (is_register_variable(actions->data.arm19.object)) {
                    count++;
                }
                if (is_register_variable(actions->data.arm19.dtor2)) {
                    count++;
                }
                break;
            case EAT_ARM21:
                if (is_register_variable(actions->data.arm21.object)) {
                    count++;
                }
                if (is_register_variable(actions->data.arm21.x4)) {
                    count++;
                }
                break;
            default:
                break;
        }
        actions = actions->prev;
    }
    return count;
}

// 0x4FA5A0: a local an action names: noted once, and a local in memory joins the alias
static void noteexceptionlocal(Object* obj) {
    ExceptLocal* local;

    if (!obj) {
        return;
    }
    if (obj->otype != OT_OBJECT) {
        return;
    }
    if (obj->datatype != DLOCAL) {
        return;
    }
    for (local = except_locals; local; local = local->next) {
        if (local->object == obj) {
            return;
        }
    }
    local = lalloc(sizeof(ExceptLocal));
    memclrw(local, sizeof(ExceptLocal));
    local->object = obj;
    local->next = except_locals;
    except_locals = local;
    if (!is_register_variable(obj)) {
        add_alias_member(worst_case_func, make_alias(obj, 0, 0));
    }
}

// a register operand for each register local the unwinder reads
#define NOTE_REG(o) \
    reg = b137_func_004F3FA0(obj = (o)); \
    if (reg != -1) { \
        ops->kind = 0; \
        ops->arg = exceptionlocalclass(obj); \
        ops->data.reg.reg = reg; \
        ops->data.reg.effect = 9; \
        ops++; \
    }

// 0x4FA630: the locals the actions name, and an operand for each one in a register
void noteexceptionactionregisters(ExceptionAction* actions, PCodeArg* ops) {
    Object* obj;
    int reg;

    while (actions) {
        switch (actions->type) {
            case EAT_DESTROYLOCALCOND:
                noteexceptionlocal(actions->data.destroy_local_cond.local);
                noteexceptionlocal(actions->data.destroy_local_cond.cond);
                NOTE_REG(actions->data.destroy_local_cond.cond)
                break;
            case EAT_DESTROYLOCALPOINTER:
                noteexceptionlocal(actions->data.destroy_local_pointer.pointer);
                NOTE_REG(actions->data.destroy_local_pointer.pointer)
                break;
            case EAT_DESTROYMEMBER:
                noteexceptionlocal(actions->data.destroy_member.objectptr);
                NOTE_REG(actions->data.destroy_member.objectptr)
                break;
            case EAT_DESTROYBASE:
                noteexceptionlocal(actions->data.destroy_base.objectptr);
                NOTE_REG(actions->data.destroy_base.objectptr)
                break;
            case EAT_DESTROYMEMBERCOND:
                noteexceptionlocal(actions->data.destroy_member_cond.objectptr);
                noteexceptionlocal(actions->data.destroy_member_cond.cond);
                NOTE_REG(actions->data.destroy_member_cond.cond)
                NOTE_REG(actions->data.destroy_member_cond.objectptr)
                break;
            case EAT_DESTROYMEMBERARRAY:
                NOTE_REG(actions->data.destroy_member_array.objectptr)
                break;
            case EAT_DELETEPOINTER:
            case EAT_DELETELOCALPOINTER:
                NOTE_REG(actions->data.delete_pointer.pointerobject)
                break;
            case EAT_DELETEPOINTERCOND:
                noteexceptionlocal(actions->data.delete_pointer_cond.pointerobject);
                noteexceptionlocal(actions->data.delete_pointer_cond.cond);
                NOTE_REG(actions->data.delete_pointer_cond.cond)
                NOTE_REG(actions->data.delete_pointer_cond.pointerobject)
                break;
            case EAT_DESTROYLOCAL:
                noteexceptionlocal(actions->data.destroy_local.local);
                break;
            case EAT_DESTROYLOCALOFFSET:
                noteexceptionlocal(actions->data.destroy_local_offset.local);
                break;
            case EAT_DESTROYLOCALARRAY:
                noteexceptionlocal(actions->data.destroy_local_array.localarray);
                break;
            case EAT_ARM19:
            case EAT_ARM20:
                noteexceptionlocal(actions->data.arm19.object);
                if (actions->data.arm19.dtor2->datatype != DLOCAL) {
                    noteexceptionlocal(actions->data.arm19.dtor2);
                }
                NOTE_REG(actions->data.arm19.object)
                NOTE_REG(actions->data.arm19.dtor2)
                break;
            case EAT_DESTROYPARTIALARRAY:
                noteexceptionlocal(actions->data.destroy_partial_array.arraypointer);
                noteexceptionlocal(actions->data.destroy_partial_array.arraycounter);
                noteexceptionlocal(actions->data.destroy_partial_array.element_size);
                break;
            case EAT_ARM21:
                noteexceptionlocal(actions->data.arm21.object);
                noteexceptionlocal(actions->data.arm21.x4);
                NOTE_REG(actions->data.arm21.object)
                NOTE_REG(actions->data.arm21.x4)
                break;
            case EAT_CATCHBLOCK:
                noteexceptionlocal(actions->data.catch_block.catch_object);
                noteexceptionlocal(actions->data.catch_block.catch_info_object);
                break;
            case EAT_ACTIVECATCHBLOCK:
                noteexceptionlocal(actions->data.active_catch_block.catch_info_object);
                break;
            case EAT_SPECIFICATION:
            case EAT_TERMINATE:
                break;
            default:
                CError_FATAL(3173);
        }
        actions = actions->prev;
    }
}

// 0x4FAA30: a local's register class, or none
static RegClass exceptionlocalclass(Object* obj) {
    VarInfo* vi;

    vi = obj->datatype == DLOCAL ? obj->u.var.info : NULL;
    if (vi && (vi->flags & 2)) {
        return vi->rclass;
    }
    return -2;
}

// 0x4FAA60: the actions in effect from an instruction on
void recordexceptionactions(PCode* instr, ExceptionAction* actions) {
    PCAction* pca;

    if (!actions && (!last_pc_action || !last_pc_action->actions)) {
        return;
    }

    pca = lalloc(sizeof(PCAction));
    pca->next = NULL;
    pca->firstInstr = pca->lastInstr = instr;
    pca->actions = actions;
    pca->prev = last_pc_action;
    if (last_pc_action) {
        last_pc_action->next = pca;
    } else {
        pc_actions = pca;
    }
    last_pc_action = pca;

    pcnewlabelhere();
    while (actions) {
        if (actions->type == EAT_CATCHBLOCK) {
            pcbranch(instr->block, actions->data.catch_block.catch_label->pclabel, 2);
        } else if (actions->type == EAT_SPECIFICATION) {
            pcbranch(instr->block, actions->data.specification.unexp_label->pclabel, 2);
        }
        actions = actions->prev;
    }
}

// 0x4FAB10
static void deleteexceptionaction(PCAction* pca) {
    if (pca->prev) {
        pca->prev->next = pca->next;
    } else {
        pc_actions = pca->next;
    }

    if (pca->next) {
        pca->next->prev = pca->prev;
    }
}

// 0x4FAB40: the ranges of the same actions merged; the number left
static int mergeexceptionactions(void) {
    int count;
    int i;
    PCAction* pca;
    PCAction* prev;

    if (!pc_actions) {
        return 0;
    }

    for (pca = pc_actions; pca; pca = pca->next) {
        if (pca->firstInstr->block->flags & fDeleted) {
            deleteexceptionaction(pca);
        }
    }

    if (!pc_actions) {
        return 0;
    }

    for (i = 0; i < EAT_NACTIONS; i++) {
        DAG[i] = NULL;
    }

    for (pca = pc_actions; pca; pca = pca->next) {
        pca->node = pca->actions ? func_0049F130(pca->actions) : NULL;
    }

    prev = pc_actions;
    for (pca = pc_actions->next; pca; pca = pca->next) {
        if (pca->node == prev->node) {
            prev->lastInstr = pca->lastInstr;
            deleteexceptionaction(pca);
        } else {
            prev = pca;
        }
    }

    count = 0;
    for (pca = pc_actions; pca; pca = pca->next) {
        if (!pca->actions) {
            deleteexceptionaction(pca);
        } else {
            count++;
        }
    }

    return count;
}

// the end of an instruction, as the table counts
static inline UInt32 TablePC(PCode* pc) {
    return pc->offset + opcodeinfo[pc->op].size;
}

// 0x4FACB0: dumpexceptiontables: the frame description, the ranges (sized by trial until the
// encoding fits) and the action records
void dumpexceptiontables(Object* func, SInt32 size) {
    EANode* node;
    PCAction* pca;
    UInt8* p;
    SInt32 rangesize;
    SInt32 start;
    UInt32 last;
    UInt32 first;
    UInt32 length;
    int count;

    count = mergeexceptionactions();
    InitGList(&exceptmodule, 256);
    except_refs = last_except_ref = NULL;
    rangesize = count * 12;
    for (;;) {
        StackFrame_WriteFrameInfo(&exceptmodule);
        start = exceptmodule.size;
        AppendGListNoData(&exceptmodule, rangesize);
        AppendGListByte(&exceptmodule, 0);
        for (pca = pc_actions; pca; pca = pca->next) {
            for (node = pca->node; node; node = node->prev) {
                node->actionOffset = 0;
            }
        }
        for (pca = pc_actions; pca; pca = pca->next) {
            node = pca->node;
            if (node->count == 0 && node->actionOffset == 0) {
                func_0049E330(node);
            }
        }
        p = (UInt8*)*exceptmodule.data + start;
        last = 0;
        for (pca = pc_actions; pca; pca = pca->next) {
            first = TablePC(pca->firstInstr);
            length = TablePC(pca->lastInstr) - first;
            CError_ASSERT(3464, first >= last);
            p += func_0049F1F0(first - last, p);
            p += func_0049F1F0(length, p);
            p += func_0049F1F0(pca->node->actionOffset, p);
            last = first + length;
        }
        length = p - ((UInt8*)*exceptmodule.data + start);
        if (length == rangesize) {
            break;
        }
        exceptmodule.size = 0;
        rangesize = length;
        except_refs = last_except_ref = NULL;
    }
    LockGList(&exceptmodule);
    ObjGen_DeclareExceptionTables(func, size, *exceptmodule.data, exceptmodule.size, except_refs);
    FreeGList(&exceptmodule);
}

// 0x4FAEB0: whether two locals are the same variable (an inlined copy's)
static Boolean Exceptions_SameLocal(Object* a, Object* b) {
    Boolean result;

    if (a != b) {
        result = 0;
        if (a->nspace == b->nspace &&
            a->name == b->name &&
            is_typesame(a->type, b->type) &&
            a->u.var.uid == b->u.var.uid &&
            a->u.var.realObj == b->u.var.realObj) {
            result = 1;
        }
        return result;
    }
    return 1;
}

// 0x4FAF10
Boolean Exceptions_SameName(Object* a, Object* b) {
    if (a == b) {
        return 1;
    }
    return a->name == b->name && a->type == b->type;
}

// 0x4FAF40: the copy of a local in either list, or the object itself when it is not a local
Object* Exceptions_FindLocal(Object* obj, ObjectList* list1, ObjectList* list2) {
    ObjectList* found;
    ObjectList* list;

    found = NULL;
    if (!obj) {
        return NULL;
    }
    if (obj->datatype != DLOCAL) {
        return obj;
    }
    for (list = list1; list; list = list->next) {
        if (Exceptions_SameLocal(obj, list->object)) {
            found = list;
        }
    }
    for (list = list2; list; list = list->next) {
        if (Exceptions_SameLocal(obj, list->object)) {
            found = list;
        }
    }
    if (found) {
        return found->object;
    }
    CError_FATAL(3603);
    return NULL;
}
