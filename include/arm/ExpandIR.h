#ifndef ARM_EXPANDIR_H
#define ARM_EXPANDIR_H

// mwccarm b137's IR expansion passes (ExpandIR.c, ExpandIR1.c, ExpandIR2.c, ExpandIR3.c)
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// the root kinds a statement's expression is matched under (past the ENode kinds)
enum {
    EXPAND_ROOT_VOID = 0x72, // an expression statement: its value is not used
    EXPAND_ROOT_VALUE = 0x73, // a returned or switched-on value, a call argument
    EXPAND_ROOT_COND = 0x74 // the condition of an if-goto
};

extern void ExpandIR1(Statement* stmts); // 0x581CA0
extern void ExpandIR2(Statement* stmts); // 0x582AD0
extern void ExpandIR3(Statement* stmts); // 0x583280

// ExpandIR1.c's node helpers, which ExpandIR3.c calls too
extern ENode* expand_copy_node(ENode* node); // 0x582100
extern ENode* expand_comma_value(ENode** expr, ENode* temp); // 0x582150: (temp = e, *temp)
extern ENode* expand_dup_lvalue(ENode* expr); // 0x582220: another reference to a temporary
extern void expand_test(ENode** expr); // 0x581E10: e != 0

#ifdef __cplusplus
}
#endif

#endif
