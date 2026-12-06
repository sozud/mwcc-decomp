#ifndef ARM_PCODEASSEMBLY_H
#define ARM_PCODEASSEMBLY_H

#include "arm/PCode.h"
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)

// a relocation of the function's code (PCodeAssembly.c 0x5159F0), handed to the object writer
typedef struct ARMCodeReloc {
    struct ARMCodeReloc* next; // +0x00
    struct Object* obj; // +0x04: the target
    SInt32 offset; // +0x08: byte offset of the instruction or word
    SInt32 addend; // +0x0C
    SInt32 type; // +0x10: an ELF R_ARM_* type (ARMRelocType)
} ARMCodeReloc; // 0x14

// a mapping symbol ($a, $t, $d) at a byte offset of the function (0x515A50)
typedef struct ARMMappingSymbol {
    struct ARMMappingSymbol* next; // +0x00
    const char* name; // +0x04
    SInt32 offset; // +0x08
} ARMMappingSymbol; // 0x0C

#pragma pack(pop)

// the R_ARM_* types the encoder emits
typedef enum ARMRelocType {
    R_ARM_PC24 = 1, // b and bl to an object
    R_ARM_ABS32 = 2, // a data word
    R_ARM_REL32 = 3, // a data word, position-independent (-PIC)
    R_ARM_SBREL32 = 9, // a data word, static-base relative (-PID)
    R_ARM_THM_PC22 = 10, // Thumb bl
    R_ARM_THM_XPC22 = 16, // Thumb blx
    R_ARM_LDR_SBREL_11_0 = 35, // ldr/str [Rn, #sym]: static-base relative
    R_ARM_THM_JUMP11 = 102, // Thumb b
    R_ARM_THM_JUMP8 = 103 // Thumb b<cond>
} ARMRelocType;

extern UInt32 BE_EncodeInstruction(PCode* pcode);
extern void assemblefunction(Object* func, void* info, SInt32 size);

#ifdef __cplusplus
}
#endif

#endif
