#ifndef COMPILER_IROSERIALIZEASSIGNMENTS_H
#define COMPILER_IROSERIALIZEASSIGNMENTS_H

#include "compiler/common.h"

#if MWCCPS2 && !MWCC_CORE
extern void ps2_serialize_assignment_5A22F0(IROLinear* expr, IROLinear* before);
extern void ps2_serialize_statement_5A2410(IROLinear* start, IROLinear* end);
extern void IRO_SerializeAllAssignments(void);
#endif

#endif
