#ifndef COMPILER_SCOPES_H
#define COMPILER_SCOPES_H

#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

#if MWCC_ARM // b137 packs it (0x22 bytes)
#pragma pack(push, 2)
#endif
struct NameSpace {
    NameSpace* parent;
    HashNameNode* name;
    NameSpaceList* usings;
    TypeClass* theclass;
#if !OLD_IS(OLD_233)
    NameSpaceName* tparams;
#endif
    union {
        NameSpaceName** hash;
        NameSpaceName* list;
    } data;
    UInt32 names;
    Boolean is_hash;
    Boolean is_global;
    Boolean is_unnamed;
    Boolean is_templ;
#if MWCC_ARM
    UInt8 unk20[2]; // b137: 0x22 bytes (CScope_NewHashNameSpace); not known yet
#endif
#if OLD_IS(OLD_233)
    // 2.3.3: is_hash at +0x18, is_unnamed at +0x1A (dispmap.py: 0x1C/0x1E ->
    // 0x18/0x1A in CPrec_GetNameSpacePatch, CParser_ParseNameSpace): one pointer
    // fewer before data; tparams is ours alone (which pointer is unverified)
    NameSpaceName* tparams;
#endif
};
#if MWCC_ARM
#pragma pack(pop)
#endif
struct NameSpaceList {
    NameSpaceList* next;
    NameSpace* nspace;
};
struct NameSpaceObjectList {
    NameSpaceObjectList* next;
    ObjBase* object;
};
struct NameSpaceName {
    NameSpaceName* next;
    HashNameNode* name;
    NameSpaceObjectList first;
};

#ifdef __cplusplus
}
#endif

#endif
