#include "compiler/mwcc_core.h"
#ifndef ARM_COPYPROPAGATION_H
#define ARM_COPYPROPAGATION_H

// mwccarm b137: the propagation framework (CopyPropagation.c, 0x591390..0x591F50): candidates that
// reach every use they would replace are propagated by a pass's own routines.

#include "arm/PCode.h"
#include "arm/UseDefChains.h"

typedef int (*PropIsCandidate)(PCode* pcode);
typedef int (*PropToUse)(int candidateID, int useID);
typedef void (*PropFinish)(int candidateID);

#pragma pack(push, 2)
typedef struct Propagation {
    PropIsCandidate iscandidate; // +0x00
    PropToUse touse; // +0x04
    PropFinish finish; // +0x08
    const char* name; // +0x0C
    const char* dumpname; // +0x10
    const char* nodumpname; // +0x14
    SInt32 candmask; // +0x18: a candidate with one of these flags is not propagated
    UInt8 unk1C[4];
    Boolean computesUseDefChains; // +0x20: the register chains are left computed
} Propagation;
#pragma pack(pop)

typedef struct CPPropInfo {
    UInt32* gen;
    UInt32* kill;
    UInt32* in; // the candidates that reach the block
    UInt32* out;
} CPPropInfo; // by block number

typedef struct Candidate {
    PCode* pcode;
    RegUseOrDef* list; // the uses it reaches
} Candidate;

extern int number_of_candidates;
extern Candidate* Candidates;
extern CPPropInfo* propinfo;
extern int propagated_instructions;
extern int recursive_propagation;

extern void propagateinstructions(
    Object* proc, Propagation* config, int passCount, Boolean localflag
);

#endif
