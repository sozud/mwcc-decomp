#ifndef ARM_ENODEINFOHANDLER_H
#define ARM_ENODEINFOHANDLER_H

// mwccarm b137's EnodeInfoHandler.c: the lexical scopes of a function for its debug information,
// built from the EINFO statements as ExpandIR2 meets them
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// a source position: the statement's line and file offset (Statement +0x1A, +0x1E)
typedef struct InfoPosition {
    struct InfoPosition* next;
    SInt32 sourceline;
    SInt32 sourceoffset;
} InfoPosition;

// a variable declared in a scope
typedef struct InfoVar {
    struct InfoVar* next;
    HashNameNode* name;
    struct InfoScope* scope;
} InfoVar;

// a lexical scope (0x18 bytes)
typedef struct InfoScope {
    struct InfoScope* next; // the next scope at the same level
    struct InfoScope* children;
    struct InfoScope* parent;
    InfoVar* vars;
    InfoPosition* begin;
    InfoPosition* end;
} InfoScope;

// the kinds of EINFO node (the byte at +0x1C)
// (0x4F9320's jump table: 1, 2 and 6 are ignored; the front end makes 3, 4 and 5, 0x4A5A80)
enum {
    EINFO_NONE = 0,
    EINFO_BEGINSCOPE = 3,
    EINFO_ENDSCOPE = 4,
    EINFO_VARIABLE = 5
};

extern InfoScope* info_scopes; // 0x63BA78: the outermost scopes
extern InfoVar* info_unscoped_vars; // 0x63CCE4: variables declared outside every scope
extern void EnodeInfoHandler(ENode* expr, Statement* stmt); // 0x4F9320

#ifdef __cplusplus
}
#endif

#endif
