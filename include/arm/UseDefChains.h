#include "compiler/mwcc_core.h"
#ifndef ARM_USEDEFCHAINS_H
#define ARM_USEDEFCHAINS_H

// mwccarm b137: the back end's use-def chains (UseDefChains.c, 0x506510..0x507BF0). It is 3.0.1's
// (src/psp/backend/UseDefChains301.c) over b137's PCode, with one register class, a memory budget
// that each step checks before it allocates, and an alias per object for the pointer accesses.

#include "arm/PCode.h"
#include "compiler/BitVectors.h"

#pragma pack(push, 2)

struct UseOrDef {
    PCode* pcode; // +0
    UInt8 kind; // +4: 0 a register, 4 memory
    char arg; // +5: the register class; memory: 0 direct, 1 indirect
    union {
        SInt16 reg;
        Object* object;
    } u; // +6
}; // 0xA

#pragma pack(pop)

struct RegUseOrDef {
    RegUseOrDef* next;
    int id;
};

struct ObjectUseDef {
    ObjectUseDef* next; // +0x00
    ObjectUseDef* leftchild; // +0x04
    ObjectUseDef* rightchild; // +0x08
    Object* object; // +0x0C
    RegUseOrDef* uses; // +0x10
    RegUseOrDef* defs; // +0x14
    struct Alias* alias; // +0x18: the whole object's, made when a pointer access asks
    short directdefs; // +0x1C
    short directuses; // +0x1E
    short indirectdefs; // +0x20
    short indirectuses; // +0x22
}; // 0x24

typedef struct UseDefInfo {
    SInt32 usestart; // +0x00
    SInt32 usecount; // +0x04
    SInt32 defstart; // +0x08
    SInt32 defcount; // +0x0C
    BitVectorRange* defgen; // +0x10
    CompressedBitVector* defkill; // +0x14
    UInt32* defin; // +0x18
    UInt32* defout; // +0x1C
    BitVectorRange* usegen; // +0x20
    CompressedBitVector* usekill; // +0x24
    UInt32* usein; // +0x28
    UInt32* useout; // +0x2C
} UseDefInfo; // 0x30, by block number

extern int number_of_Defs;
extern UseOrDef* Defs;
extern RegUseOrDef** reg_Defs[RegClassMax];
extern int number_of_Uses;
extern UseOrDef* Uses;
extern RegUseOrDef** reg_Uses[RegClassMax];
extern UseDefInfo* usedefinfo;
extern ObjectUseDef* objectusedefs;
extern ObjectUseDef* objectusedeflist;
extern SInt32 last_usedef_register[RegClassMax];

extern ObjectUseDef* findobjectusedef(Object* object);
extern int computeusedefchains(int includeMemory);
extern int precedes(PCode* a, PCode* b);
extern int canidate_reaches_use(
    PCode* candidate, int defID, int reg, PCode* use, UInt32* defvec, char rclass
);

#endif
