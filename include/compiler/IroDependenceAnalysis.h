#ifndef COMPILER_IRODEPENDENCEANALYSIS_H
#define COMPILER_IRODEPENDENCEANALYSIS_H

#include "compiler/common.h"
#include "compiler/IroLoop301.h"
#include "compiler/IroUtil.h"

typedef struct IRODependenceAccess {
    UInt16 flags; // +0
    IROLinear* linear; // +4
    IROAddrRecord301* address; // +8
    IROLinear* scale; // +0xC
    struct IRODependenceAccess* next; // +0x10
    SInt32 number; // +0x14
} IRODependenceAccess;

typedef struct IRODependenceList {
    struct IRODependenceAssignment* assignment; // +0
    struct IRODependenceList* next; // +4
} IRODependenceList;

typedef struct IRODependenceAssignment {
    SInt32 number; // +0
    IRODependenceList* strong; // +4
    IRODependenceList* weak; // +8
    IROLinear* linear; // +0xC
    IRODependenceAccess* loads; // +0x10
    IRODependenceAccess* lastLoad; // +0x14
    IRODependenceAccess* stores; // +0x18
    struct IRODependenceAssignment* next; // +0x1C
    UInt8 flags; // +0x20
    void* x24; // +0x24
} IRODependenceAssignment;

typedef struct IRODependenceSearch {
    Boolean* found; // +0
    IRODependenceAccess* access; // +4
} IRODependenceSearch;

extern void IRO_FreeLoopAssignmentList(void);
extern void IRO_BuildInOutLists(
    IRONaturalLoop* loop, void (*mode)(SInt32 size, IRODependenceAccess* access), int* count
);
extern Boolean IRO_LoopHasStrongStoreStoreDependencies(int a, int b, Boolean c);
extern Boolean IRO_LoopHasStrongStoreLoadDependencies(int a, int b, Boolean c);

#endif
