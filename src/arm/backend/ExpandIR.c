// mwccarm b137's ExpandIR.c (0x4FB510..0x4FB5A0): the three IR expansion passes between the
// optimizer and the code generator. Each (ExpandIR1.c, ExpandIR2.c, ExpandIR3.c) rewrites the
// expression trees of the statements with a table-driven tree matcher (a BURS labeler and
// reducer generated from rules), so that the code generator only meets the ENode kinds it has
// handlers for.
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/common.h"

extern void ExpandIR1(Statement* stmts);
extern void ExpandIR2(Statement* stmts); // 0x582AD0
extern void ExpandIR3(Statement* stmts); // 0x583280
extern Object* b137_data_0063A7B0; // the function being generated

SInt32 b137_data_00616460; // cleared at setup; nothing else in b137 uses it

// 0x4FB510 (ObjGen_Setup)
void b137_func_004FB510(void) {
    b137_data_00616460 = 0;
}

// 0x4FB520 (the cleanup after ObjGen_Finish): empty in b137
void b137_func_004FB520(void) {}

// 0x4FB530: the IR after each pass (empty in the release build)
void ExpandIR_Dump(Statement* stmts, Object* func) {}

// 0x4FB540
void ExpandIR(Statement* stmts) {
    if (stmts->type != ST_NOP) {
        stmts = CFunc_InsertBeforeStatement(ST_NOP, stmts);
    }
    if (stmts->type != ST_NOP) {
        CError_Internal("ExpandIR.c", 47);
    }
    ExpandIR1(stmts);
    ExpandIR_Dump(stmts, b137_data_0063A7B0);
    ExpandIR2(stmts);
    ExpandIR_Dump(stmts, b137_data_0063A7B0);
    ExpandIR3(stmts);
}
