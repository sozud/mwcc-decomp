#include "compiler/mwcc_core.h"
#ifndef COMPILER_ALIAS_H
#define COMPILER_ALIAS_H

#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)
typedef struct AliasMember AliasMember;

typedef enum AliasType {
    AliasType_Object,
    AliasType_ObjectPart,
    AliasType_Set
} AliasType;

struct Alias {
    Alias* next;
#if MWCC_ARM
    Alias* nextSet; // +0x04: mwccarm b137: the next alias set (create_alias)
#endif
    Alias* hashNext;
    AliasMember* children;
    AliasMember* parents;
    Object* object;
    SInt32 offset;
    SInt32 size;
    int valuenumber;
    PCode* valuepcode;
#if MWCC_OLD
    UInt32* membervec;
    int index;
    AliasType type;
#else
    UInt32* membervec;
    int index;
#if MWCC_ARM
    UInt8 type; // +0x30
    UInt8 pad31; // mwccarm b137: sizeof(Alias) is 0x32 (create_alias)
#elif MWCCPSP
    UInt8 type; // 3.0.1: one byte (add_aliased_locals_to_worst_case)
    UInt8 pad2D[3]; // 3.0.1: sizeof(Alias) is 0x30 (create_alias)
#else
    AliasType type;
#endif
#endif
};

struct AliasMember {
    AliasMember* nextParent;
    AliasMember* nextChild;
    Alias* parent;
    Alias* child;
#if MWCC_ARM
    AliasMember* hashNext; // +0x10: mwccarm b137 finds a member in a hash table on (parent, child)
    UInt16 hash; // +0x14
#endif
};
#pragma pack(pop)

extern Alias* worst_case_ptr;
#if VERSION >= VERSION_GC_2_5
extern Alias* worst_case_func;
#endif
extern Object worst_case_obj;

extern void initialize_aliases(void);
extern Alias* make_alias(Object* object, SInt32 offset, SInt32 size);
#if VERSION < VERSION_GC_2_5
extern Alias* make_distinct_virtual_alias(Object* obj, SInt32 offset, SInt32 size);
#else
extern Alias* make_distinct_virtual_alias(Object* obj);
#endif
extern void gather_alias_info(void);
extern Boolean may_alias(PCode* a, PCode* b);
#if VERSION == VERSION_GC_2_0P2
extern Boolean is_direct_small_data_access(PCode* pcode);
extern Boolean may_alias_scheduling(PCode* a, PCode* b);
extern void update_small_data_values(PCode* pcode);
#endif
#if VERSION < VERSION_GC_2_5
extern Boolean uniquely_aliases(PCode* a, PCode* b);
#endif
extern Boolean may_alias_object(PCode* pcode, Object* object);
#if VERSION >= VERSION_GC_2_5
extern Boolean must_alias_object(PCode* pcode, Object* object);
#endif
extern void initialize_alias_values(void);
extern void update_alias_value(Alias* alias, PCode* pcode);
extern void update_all_alias_values(void);

#ifdef __cplusplus
}
#endif

#endif
