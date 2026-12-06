#include "compiler/mwcc_core.h"
// mwccarm b137's inline assembler mnemonic table (InlineAsmTables.c, 0x595D60..0x596000): each name
// keeps the opcodes it can stand for, with the condition and a flag of each, in the order the
// assembler's set-up added them (InlineAsmARM.c's 0x521F20); the instruction scanner tries them in
// that order
#include "arm/InlineAsmARM.h"
#include "compiler/CompilerTools.h"
#include <ctype.h>
#include <string.h>

static ARMAsmMnemonic* asm_mnemonics[256]; // 0x62FAC0

// 0x595D60: the table emptied
void InlineAsm_InitMnemonics(void) {
    int i;

    for (i = 0; i < 256; i++) {
        asm_mnemonics[i] = NULL;
    }
}

// 0x595DD0: an array moved to a larger allocation
static void InlineAsm_GrowArray(SInt32** array, SInt32 count, SInt32 newcap) {
    SInt32* old;
    SInt32 i;

    old = *array;
    *array = lalloc(newcap * sizeof(SInt32));
    for (i = 0; i < count; i++) {
        (*array)[i] = old[i];
    }
}

// 0x595E80: an opcode added under its name (b137 returns &entry->name)
static ARMAsmMnemonic* InlineAsm_AddMnemonic(char* name, SInt32 opcode) {
    ARMAsmMnemonic** bucket;
    ARMAsmMnemonic* m;

    bucket = &asm_mnemonics[CHash(name) & 0xFF];
    for (m = *bucket; m; m = m->next) {
        if (!strcmp(m->name, name)) {
            if (m->count == m->cap) {
                InlineAsm_GrowArray(&m->opcodes, m->cap, m->cap * 2);
                InlineAsm_GrowArray(&m->conds, m->cap, m->cap * 2);
                InlineAsm_GrowArray(&m->flags, m->cap, m->cap * 2);
                m->cap <<= 1;
            }
            // b137 leaves the new condition and flag as they were (lalloc'd); an opcode entered
            // without them is unconditional (AL) here
            m->conds[m->count] = 14;
            m->flags[m->count] = 0;
            m->opcodes[m->count++] = opcode;
            return m;
        }
    }

    m = lalloc(sizeof(ARMAsmMnemonic));
    m->name = lalloc(strlen(name) + 1);
    strcpy(m->name, name);
    m->cap = 4;
    m->opcodes = lalloc(m->cap * sizeof(SInt32));
    m->conds = lalloc(m->cap * sizeof(SInt32));
    m->flags = lalloc(m->cap * sizeof(SInt32));
    m->count = 1;
    m->opcodes[0] = opcode;
    m->conds[0] = 14;
    m->flags[0] = 0;
    m->next = *bucket;
    *bucket = m;
    return m;
}

void InlineAsm_InsertMnemonic(char* name, SInt32 opcode) {
    InlineAsm_AddMnemonic(name, opcode);
}

// 0x595FC0: an opcode added under its name with its condition and flag
void InlineAsm_InsertMnemonicCond(char* name, SInt32 opcode, SInt32 cond, SInt32 flag) {
    ARMAsmMnemonic* m = InlineAsm_AddMnemonic(name, opcode);

    m->conds[m->count - 1] = cond;
    m->flags[m->count - 1] = flag;
}

// 0x596000: a name's entry, or NULL; the name is lowercased in place first (0x4426B0)
ARMAsmMnemonic* InlineAsm_LookupMnemonic(char* name) {
    ARMAsmMnemonic* m;
    char* p;

    for (p = name; (*p = tolower((unsigned char)*p)); p++) {}

    for (m = asm_mnemonics[(UInt8)CHash(name)]; m; m = m->next) {
        if (!strcmp(m->name, name)) {
            return m;
        }
    }
    return NULL;
}
