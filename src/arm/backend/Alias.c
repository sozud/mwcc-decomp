// mwccarm b137 Alias.c (0x559010..0x55A230): the alias sets of the memory accesses, 3.0.1's
// (src/compiler/optimizer/Alias.c) over b137's PCode, reworked:
//   - a set's members are found in a hash table on (parent, child) (AliasMember.hashNext), and a set
//     may hold another set (worst_case_func holds worst_case_ptr); the member vectors are closed
//     over the sets they hold (Alias_GatherMembervecs301);
//   - an access beyond its object makes the worst case, and two accesses through the worst case
//     alias whenever one of them is to a virtual object (a restricted or const pointer's target);
//   - killing an alias's value walks what contains it and what it contains (kill_related);
//   - the alias information itself is gathered by gather_alias_info (AliasPropagation.c);
//   - b137 inlines only what is declared inline, so the small helpers are called.
#include "arm/PCode.h"
#include "compiler/Alias.h"
#include "compiler/BitVectors.h"
#include "compiler/CClass.h"
#include "compiler/CError.h"
#include "compiler/CMachine.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"
#include "compiler/types.h"

#define ALIAS_HASH 2039
#define MEMBER_HASH 1997

extern Boolean b137_data_0063D59B; // nonzero: the PCode is assembled now (local heap), else kept
extern int nextvaluenumber;
extern void killmemory(Alias* alias, PCode* newValue); // 0x504260 (local CSE)
extern int nbytes_loaded_or_stored_by(PCode* pcode); // PCodeInfo.c
extern Boolean b137_func_00444C30(Object* a, Object* b); // the same object (a == b)
extern char b137_func_00526550(Type* type); // -2: an aggregate (RegisterInfo.c region)
extern Boolean b137_func_00446CB0(Type* type, UInt32 qual); // CParser.c: read-only data?
extern int b137_func_00581970(UInt32* dst, UInt32* src, SInt32 len); // union, nonzero if dst grew
extern void gather_alias_info(void); // AliasPropagation.c: the alias of each memory access

Alias* aliases; // 0x63A1BC: all of them, last made first
Alias* alias_sets; // 0x63A2A4: the sets, through nextSet
Alias* worst_case_ptr; // 0x63BB8C: what a pointer may reach
Alias* worst_case_func; // 0x63A134: what a call may reach (worst_case_ptr and the local statics)
Alias* b137_data_0063A7A8; // a third set (b137_func_00599050)
Boolean b137_data_0064642C; // the locals reached through pointers are in the worst case
Object worst_case_obj;

// (b137 lays these out last first)
static UInt32* killed_up; // 0x62E648: aliases killed through what contains them
static UInt32* killed_down; // 0x62E644: through what they contain
static Alias* set_aliases;
static int n_aliases;
static int n_gathered_aliases;
static Alias* alias_hash[ALIAS_HASH];
static AliasMember* member_hash[MEMBER_HASH];

static TypePointer worst_case_memory_type = {TYPEARRAY, 0xFFFFFF, TYPE(&stchar)};
static TypePointer virtual_object_type = {TYPEARRAY, 0xFFFFFF, TYPE(&stchar)};

void add_alias_member(Alias* parent, Alias* child);
void Alias_GatherMembervecs301(void);

#define ALIAS_ALLOC(size) (!b137_data_0063D59B ? galloc(size) : lalloc(size))

// 0x559010: a constant that no store can change
static Boolean is_safe_const(Object* obj) {
    Type* type;

    type = obj->type;
    while (IS_TYPE_ARRAY(type)) {
        type = TPTR_TARGET(type);
    }
    if (b137_func_00526550(type) != -2 || type->type == TYPESTRUCT) {
        return is_const_object(obj);
    }
    if (type->type == TYPECLASS) {
        return is_const_object(obj) && CClass_IsPODClass(TYPE_CLASS(type));
    }
    return 0;
}

// 0x559070
Boolean is_virtual_alias(Alias* alias) {
    if (alias->object && alias->object->type == TYPE(&virtual_object_type)) {
        return 1;
    }
    return 0;
}

// 0x559090: may a pointer reach it?
Boolean b137_func_00559090(Alias* alias) {
    if (alias->type == AliasType_Set) {
        return 1;
    }
    if (is_virtual_alias(alias) && bitvectorgetbit(alias->index, worst_case_ptr->membervec)) {
        return 1;
    }
    return 0;
}

// 0x5590E0
static Boolean is_virtual_or_local_static(Object* obj) {
    if (obj->type == TYPE(&virtual_object_type)) {
        return 1;
    }
    if (obj->datatype == DDATA && obj->u.data.islocalstatic) {
        return 1;
    }
    return 0;
}

// 0x559110
static Boolean is_local_static(Object* obj) {
    if (obj->datatype == DDATA && obj->u.data.islocalstatic) {
        return 1;
    }
    return 0;
}

// 0x559130: the target of a restricted pointer, or of one to read-only data, gets its own object;
// one to data a store may change is in the worst case
Alias* make_distinct_virtual_alias(Object* obj) {
    Boolean is_readonly;
    Boolean unrestricted;
    Type* type;
    Object* object;
    HashNameNode* name;
    Alias* alias;

    is_readonly = 0;
    unrestricted = 0;
    type = obj->type;
    if (obj->type->type != TYPEPOINTER) {
        return NULL;
    }
    if (!(CParser_GetTypeQualifiers(obj->type, obj->qual) & Q_RESTRICT)) {
        if (b137_func_00446CB0(TPTR_TARGET(type), obj->qual)) {
            if (IS_TYPE_CLASS(type) && !CClass_IsPODClass(TYPE_CLASS(type))) {
                unrestricted = 1;
            }
            is_readonly = 1;
        } else {
            unrestricted = 1;
        }
    }
    name = CParser_GetUniqueName();
    object = ALIAS_ALLOC(sizeof(Object));
    memclrw(object, sizeof(Object));
    object->otype = OT_OBJECT;
    object->type = TYPE(&virtual_object_type);
    object->datatype = DDATA;
    object->name = name;
    if (is_readonly) {
        object->qual = Q_CONST;
    }
    alias = make_alias(object, 0x7FFFFF, 1);
    if (unrestricted) {
        add_alias_member(worst_case_ptr, alias);
    }
    return alias;
}

// 0x559230
void add_aliased_locals_to_worst_case(Alias* alias) {
    AliasMember* member;

    if (alias->type == AliasType_Set) {
        for (member = alias->parents; member; member = member->nextParent) {
            add_aliased_locals_to_worst_case(member->child);
        }
    } else if (alias->type == AliasType_Object || alias->type == AliasType_ObjectPart) {
        if (alias->object->datatype == DLOCAL) {
            add_alias_member(worst_case_ptr, make_alias(alias->object, 0, 0));
        } else if (is_virtual_or_local_static(alias->object) && !is_safe_const(alias->object)) {
            add_alias_member(worst_case_ptr, make_alias(alias->object, 0, 0));
        }
    } else {
        CError_Internal("Alias.c", 942);
    }
}

static Alias* make_alias_set(void);

// 0x5592E0
void initialize_aliases(void) {
    int i;

    memclrw(&worst_case_obj, sizeof(Object));
    worst_case_obj.otype = OT_OBJECT;
    worst_case_obj.type = TYPE(&worst_case_memory_type);
    worst_case_obj.datatype = DDATA;
    worst_case_obj.name = GetHashNameNode("@worst_case@");
    b137_data_0064642C = 0;
    aliases = NULL;
    alias_sets = NULL;
    set_aliases = NULL;
    n_aliases = 0;
    n_gathered_aliases = 0;
    for (i = 0; i < ALIAS_HASH; i++) {
        alias_hash[i] = NULL;
    }
    for (i = 0; i < MEMBER_HASH; i++) {
        member_hash[i] = NULL;
    }
    b137_data_0063A7A8 = make_alias_set();
    worst_case_ptr = make_alias_set();
    worst_case_func = make_alias_set();
    add_alias_member(worst_case_ptr, make_alias(&worst_case_obj, 0, 0));
    add_alias_member(worst_case_func, worst_case_ptr);
    Alias_GatherMembervecs301();
}

// 0x559500
static UInt32 hash_alias(Object* object, SInt32 offset, SInt32 size) {
    if (!size) {
        size = object->type->size;
    }
    return (UInt32)(object->name->hashval * (offset + 1) * size) % ALIAS_HASH;
}

// 0x559550
static Alias* create_alias(
    AliasType type, Object* object, SInt32 offset, SInt32 size, Boolean addToHash
) {
    Alias* alias;
    UInt32 hash;

    alias = ALIAS_ALLOC(sizeof(Alias));
    memclrw(alias, sizeof(Alias));
    alias->type = type;
    alias->index = n_aliases++;
    alias->next = aliases;
    aliases = alias;
    if (type == AliasType_Set) {
        alias->nextSet = alias_sets;
        alias_sets = alias;
    } else {
        alias->object = object;
        alias->offset = offset;
        alias->size = size;
        if (addToHash) {
            hash = hash_alias(object, offset, size);
            alias->hashNext = alias_hash[hash];
            alias_hash[hash] = alias;
        }
    }
    return alias;
}

// 0x559610
static Alias* find_alias(Object* object, SInt32 offset, SInt32 size) {
    Alias* alias;

    for (alias = alias_hash[hash_alias(object, offset, size)]; alias; alias = alias->hashNext) {
        if (b137_func_00444C30(alias->object, object) &&
            alias->offset == offset &&
            alias->size == size) {
            return alias;
        }
    }
    return NULL;
}

// 0x559670: the alias of size bytes at offset in object (0: all of it); beyond the object, the
// worst case
Alias* make_alias(Object* object, SInt32 offset, SInt32 size) {
    Alias* alias;
    Alias* whole;

    CError_ASSERT(1107, object);
    if (!size) {
        offset = 0;
        size = object->type->size;
    }
    alias = find_alias(object, offset, size);
    if (!alias) {
        if (offset > 0 || size != object->type->size) {
            whole = make_alias(object, 0, object->type->size);
            alias = create_alias(AliasType_ObjectPart, object, offset, size, 1);
            add_alias_member(whole, alias);
        } else {
            alias = create_alias(AliasType_Object, object, offset, size, 1);
        }
        switch (object->datatype) {
            case DLOCAL:
                break;
            default:
                if (!is_safe_const(object)) {
                    if (!is_virtual_or_local_static(object)) {
                        add_alias_member(worst_case_ptr, make_alias(object, 0, 0));
                    } else if (is_local_static(object)) {
                        add_alias_member(worst_case_func, make_alias(object, 0, 0));
                    }
                }
        }
    }
    if ((object->type->type != TYPEARRAY || object->type->size > 0) &&
        offset + size > object->type->size) {
        add_alias_member(worst_case_ptr, make_alias(object, 0, 0));
        return worst_case_ptr;
    }
    return alias;
}

// 0x559800
static Alias* make_alias_set(void) {
    return create_alias(AliasType_Set, NULL, 0, 0, 0);
}

// 0x559820 (create_alias_union): an alias for both
Alias* b137_func_00559820(Alias* a, Alias* b) {
    if (a == b) {
        return a;
    }
    if (a->type != AliasType_Set && b->type != AliasType_Set && a->object == b->object) {
        return make_alias(a->object, 0, 0);
    }
    add_alias_member(worst_case_ptr, a);
    add_alias_member(worst_case_ptr, b);
    return worst_case_ptr;
}

// 0x559880: child is a member of parent
static AliasMember* add_member(Alias* parent, Alias* child) {
    AliasMember* member;
    int hash;

    hash = ((parent->index << 8) ^ child->index) % MEMBER_HASH;
    for (member = member_hash[hash]; member; member = member->hashNext) {
        if (member->parent == parent && member->child == child) {
            return member;
        }
    }
    member = ALIAS_ALLOC(sizeof(AliasMember));
    memclrw(member, sizeof(AliasMember));
    member->parent = parent;
    member->child = child;
    member->hash = hash;
    member->hashNext = member_hash[hash];
    member_hash[hash] = member;
    member->nextParent = parent->parents;
    parent->parents = member;
    member->nextChild = child->children;
    child->children = member;
    return member;
}

// 0x559950: a set's members are whole objects
void add_alias_member(Alias* parent, Alias* child) {
    if (parent == child) {
        return;
    }
    if (parent->type == AliasType_Set) {
        if (child->type == AliasType_ObjectPart) {
            child = make_alias(child->object, 0, 0);
        }
    } else if (child->type == AliasType_Set) {
        CError_Internal("Alias.c", 1501);
    }
    add_member(parent, child);
}

// 0x5599B0
static Boolean aliases_overlap(Alias* a, Alias* b) {
    return (
        a->offset == b->offset ||
        (a->offset > b->offset && a->offset < (b->offset + b->size)) ||
        (b->offset > a->offset && b->offset < (a->offset + a->size))
    );
}

// 0x559A00: size bytes at offset from alias's
Alias* Alias_MakeDisplAlias301(Alias* alias, SInt32 offset, SInt32 size) {
    Alias* a;

    if (size && alias->size != alias->object->type->size) {
        a = make_alias(alias->object, alias->offset + offset, size);
    } else {
        a = make_alias(alias->object, 0, 0);
    }
    CError_ASSERT(1548, a);
    return a;
}

#define VEC_BYTES(n) (4 * (((n) + 31) >> 5))

// 0x559A70: each set's members (and their parts), then the members of the sets it holds
void Alias_GatherMembervecs301(void) {
    Alias* alias;
    AliasMember* member;
    AliasMember* member2;
    int changed;

    for (alias = alias_sets; alias; alias = alias->next) {
        if (!alias->membervec || VEC_BYTES(n_gathered_aliases) != VEC_BYTES(n_aliases)) {
            alias->membervec = lalloc(VEC_BYTES(n_aliases));
        }
        bitvectorinitialize(alias->membervec, n_aliases, 0);
        for (member = alias->parents; member; member = member->nextParent) {
            bitvectorsetbit(member->child->index, alias->membervec);
            if (member->child->type != AliasType_Set) {
                for (member2 = member->child->parents; member2; member2 = member2->nextParent) {
                    bitvectorsetbit(member2->child->index, alias->membervec);
                }
            }
        }
    }
    do {
        changed = 0;
        for (alias = alias_sets; alias; alias = alias->next) {
            if (alias->type == AliasType_Set) {
                for (member = alias->parents; member; member = member->nextParent) {
                    if (member->child->type == AliasType_Set &&
                        b137_func_00581970(alias->membervec, member->child->membervec, n_aliases)) {
                        changed = 1;
                    }
                }
            }
        }
    } while (changed);
    if (!killed_up || VEC_BYTES(n_gathered_aliases) != VEC_BYTES(n_aliases)) {
        killed_up = lalloc(VEC_BYTES(n_aliases));
        killed_down = lalloc(VEC_BYTES(n_aliases));
    }
    n_gathered_aliases = n_aliases;
}

// 0x559C30 (gather_alias_info)
void b137_func_00559C30(void) {
    gather_alias_info();
    Alias_GatherMembervecs301();
}

// 0x559C40
static Boolean may_alias_alias(Alias* a, Alias* b) {
    if (a->type != AliasType_Set &&
        b->type != AliasType_Set &&
        a->object != b->object &&
        bitvectorgetbit(a->index, worst_case_ptr->membervec) &&
        bitvectorgetbit(b->index, worst_case_ptr->membervec)) {
        if (is_virtual_alias(a) || is_virtual_alias(b)) {
            return 1;
        }
    }
    switch ((a->type * 3) + b->type) {
        case (AliasType_Object * 3) + AliasType_Object:
            return a == b;
        case (AliasType_Object * 3) + AliasType_ObjectPart:
        case (AliasType_ObjectPart * 3) + AliasType_Object:
            return b137_func_00444C30(a->object, b->object);
        case (AliasType_ObjectPart * 3) + AliasType_ObjectPart:
            return b137_func_00444C30(a->object, b->object) && aliases_overlap(a, b);
        case (AliasType_Object * 3) + AliasType_Set:
        case (AliasType_ObjectPart * 3) + AliasType_Set:
            return bitvectorgetbit(a->index, b->membervec) != 0;
        case (AliasType_Set * 3) + AliasType_Object:
        case (AliasType_Set * 3) + AliasType_ObjectPart:
            return bitvectorgetbit(b->index, a->membervec) != 0;
        case (AliasType_Set * 3) + AliasType_Set:
            return (a == b) || !bitvectorintersectionisempty(a->membervec, b->membervec, n_aliases);
        default:
            CError_Internal("Alias.c", 1856);
            return 1;
    }
}

// 0x559DC0 (may_alias)
Boolean b137_func_00559DC0(PCode* a, PCode* b) {
    return may_alias_alias(a->alias, b->alias);
}

// 0x559DE0
Boolean uniquely_aliases(PCode* a, PCode* b) {
    SInt32 size;

    if (may_alias_alias(a->alias, b->alias) &&
        a->alias &&
        b->alias &&
        a->alias == b->alias &&
        a->alias->type != AliasType_Set &&
        b->alias->type != AliasType_Set &&
        b->alias->size == (size = a->alias->size) &&
        size == nbytes_loaded_or_stored_by(a) &&
        size == nbytes_loaded_or_stored_by(b)) {
        return 1;
    }
    return 0;
}

// 0x559E50
Boolean may_alias_alias_of(PCode* pcode, Alias* alias) {
    return may_alias_alias(pcode->alias, alias);
}

// 0x559E70
Boolean uniquely_aliases_alias(PCode* a, Alias* b) {
    SInt32 size;

    if (may_alias_alias(a->alias, b) &&
        a->alias &&
        b &&
        a->alias == b &&
        a->alias->type != AliasType_Set &&
        b->type != AliasType_Set &&
        b->size == (size = a->alias->size) &&
        size == nbytes_loaded_or_stored_by(a)) {
        return 1;
    }
    return 0;
}

// 0x559ED0
Boolean may_alias_object(PCode* pcode, Object* object) {
    return may_alias_alias(pcode->alias, make_alias(object, 0, 0));
}

// 0x559F00
Boolean must_alias_object(PCode* pcode, Object* object) {
    if (pcode->alias->type != AliasType_Set &&
        pcode->alias->object == object &&
        pcode->alias->size == object->type->size &&
        pcode->alias->size == nbytes_loaded_or_stored_by(pcode)) {
        return 1;
    }
    return 0;
}

// 0x559F40
void initialize_alias_values(void) {
    Alias* alias;

    for (alias = aliases; alias; alias = alias->next) {
        alias->valuenumber = nextvaluenumber++;
        alias->valuepcode = NULL;
    }
}

// 0x559F70: kills the values of what contains alias (up) and of what it holds (down); a virtual
// object's sets always
static void kill_related(Alias* alias, int up, int down) {
    AliasMember* member;
    Alias* other;

    if (up) {
        bitvectorsetbit(alias->index, killed_up);
        for (member = alias->parents; member; member = member->nextParent) {
            if ((other = member->child) && !bitvectorgetbit(other->index, killed_up)) {
                killmemory(other, NULL);
                kill_related(member->child, 1, 0);
            }
        }
    }
    if (is_virtual_alias(alias)) {
        for (member = alias->children; member; member = member->nextChild) {
            if ((other = member->parent)) {
                killmemory(other, NULL);
                kill_related(member->parent, 1, 0);
            }
        }
    }
    if (down) {
        bitvectorsetbit(alias->index, killed_down);
        for (member = alias->children; member; member = member->nextChild) {
            if ((other = member->parent) && !bitvectorgetbit(other->index, killed_down)) {
                killmemory(other, NULL);
                kill_related(member->parent, 0, 1);
            }
        }
    }
}

// 0x55A090: pcode stores to alias: what it may overlap loses its value
void update_alias_value(Alias* alias, PCode* pcode) {
    AliasMember* member;
    AliasMember* member2;

    CError_ASSERT(2108, alias);
    bitvectorinitialize(killed_up, n_aliases, 0);
    bitvectorinitialize(killed_down, n_aliases, 0);
    switch (alias->type) {
        case AliasType_Object:
            killmemory(alias, pcode);
            kill_related(alias, 1, 1);
            break;
        case AliasType_ObjectPart:
            killmemory(alias, pcode);
            bitvectorsetbit(alias->index, killed_up);
            for (member = alias->children; member; member = member->nextChild) {
                if (member->parent->type == AliasType_Object) {
                    for (member2 = member->parent->parents; member2;
                         member2 = member2->nextParent) {
                        if (member2->child != alias && aliases_overlap(alias, member2->child)) {
                            killmemory(member2->child, NULL);
                        }
                        bitvectorsetbit(member2->child->index, killed_up);
                    }
                    bitvectorsetbit(member->parent->index, killed_up);
                } else {
                    CError_Internal("Alias.c", 2169);
                }
                killmemory(member->parent, NULL);
                kill_related(member->parent, 1, 1);
            }
            break;
        case AliasType_Set:
            killmemory(alias, NULL);
            kill_related(alias, 1, 1);
            break;
    }
}

// 0x55A200
void update_all_alias_values(void) {
    Alias* alias;

    for (alias = aliases; alias; alias = alias->next) {
        killmemory(alias, NULL);
    }
}
