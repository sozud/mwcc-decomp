// mwccarm b137's CodeGen.c (0x4716F0..0x4728E0): the back end's driver.
//
// CodeGen_Generator takes one function from the middle layer (CMiddleLayer.c 0x44E130) and
// runs the back end over it:
//   1. the IR optimizer over its statements (COpt_Optimizer) and ExpandIR (ExpandIR1..3), which
//      lowers the expression trees for the code generator;
//   2. the frame objects, the registers and the arguments, then the code generator over the
//      statements (CodeGenStmts.c, CodeGenExprs.c, CodeGenCalls.c): generic PCode (iADD, iLDW, ...)
//      between a prologue and an epilogue block;
//   3. with optimization: local CSE, loop invariants, dead code, coalescing and the
//      target-independent peephole; then the expansion of generic PCode into ARM or Thumb
//      instructions (PCodeExpandARM.c, PCodeExpandThumb.c), more local optimization, the
//      scheduler, the stack-relative loads and stores, and register coloring;
//   4. the frame sizes, the prologue and epilogue (StackFrame.c), the branch optimizations;
//   5. now or later (b137_data_0063D59B): the constant pools (ConstantPools.c), the instruction
//      offsets, the exception tables and assemblefunction (PCodeAssembly.c), which hands the code
//      to the object writer.
// The passes it calls that are not written yet are declared below by their b137 addresses.
#include "arm/UseDefChains.h"
#include "arm/CodeGen.h"
#include "arm/ObjGen.h"
#include "arm/PCode.h"
#include "arm/PCodeAssembly.h"
#include "arm/EnodeInfoHandler.h"
#include "arm/Liveness.h"
#include "arm/Peephole.h"
#include "arm/Scheduler.h"
#include "compiler/CDecl.h"
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CMachine.h"
#include "compiler/CMangler.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CompilerTools.h"
#include "compiler/CodeMotion.h"
#include "arm/LoopDetection.h"
#include "compiler/Registers.h"
#include "compiler/objects.h"
#include "compiler/tokens.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CInt64.h"
#include "compiler/IroLinearForm.h"
#include "compiler/IroUtil.h"

// compiler/CodeGen.h declares the PowerPC CodeGen_Generator (four arguments), so its names are here
extern CLabel* cleanreturnlabel;
extern Boolean needs_cleanup;
void assign_labels(Statement* stmt);

// the function and its state (CodeGen.c and its neighbours)
extern Object* b137_data_0063A8A0; // the function being generated
extern Object* b137_data_0063A7B0; // the same (the code generator's copy)
extern CLabel* b137_data_0063A138; // the label of the function's return (cleanreturnlabel too)
extern PCodeBlock* b137_data_0063A6DC; // the prologue block
extern PCodeBlock* b137_data_0063A728; // the epilogue block
extern int b137_data_0063A0B4; // nonzero: copies are the generic iCOPY (before expansion)
extern Boolean b137_data_0063D59B; // nonzero: assemble now, else keep the PCode for later
extern Boolean b137_data_0063D59C; // nonzero: print the PCode after each pass
extern UInt8 b137_data_0063D775; // the optimization level
extern UInt8 b137_data_0063D588; // the scheduler model (an index into b137_data_005DF88E)
extern Boolean b137_data_0063D763; // exception tables
extern Boolean b137_data_006464A5; // without optimization: the function has no frame code
extern UInt8 b137_data_0063D5A2;
extern UInt8 b137_data_006463A5;
extern SInt32 b137_data_0063A6EC;
extern SInt32 b137_data_0063A89C;
extern int removedcommonsubexpressions; // ValueNumbering.c

extern void b137_func_004EB880(void); // starts the function (optimizer state)
extern Object* b137_func_004716F0(void); // makes the static initializer function (__sinit_<file>)
extern void b137_func_004F9090(void* pos); // PCode.c: the source position of new instructions
extern void b137_func_004FA460(void); // starts the exception actions (Exceptions.c)
extern void ExpandIR_Dump(Statement* stmts, Object* func); // the IR after each pass (ExpandIR.c)
extern Statement* COpt_Optimizer(Object* func, Statement* stmts); // COptimizer.c, 0x4EA340
extern void ExpandIR(Statement* stmts); // ExpandIR1, ExpandIR2, ExpandIR3 (ExpandIR.c)
extern void b137_func_004FC760(void); // the frame objects (<base-of-local-variables>, ...)
void b137_func_00471820(Object* func);
extern void b137_func_004FB630(void* assign); // the arguments, through a register assigner
extern void b137_func_004F3DC0(
    Object* obj, SInt32 reg, SInt32 offset
); // an asm function's assigner (StackFrame.c)
extern void b137_func_004F3EA0(void); // an asm function's locals (StackFrame.c)
extern void b137_func_004FBD10(void); // the arguments and locals without optimization
extern void b137_func_00500460(
    Statement* stmts, CLabel* returnlabel
); // the statements (CodeGenStmts.c)
extern void mergeadjacentblocks(void); // BranchOpt.c
extern void removecommonsubexpressions(int postcoloring); // ValueNumbering.c
extern void b137_func_00505330(char* name, char* title); // lists the PCode (PCodeListing)
extern void coalesce_all_classes(void);
extern void expandloadsandstores(void); // the load and store expansion (0x50BEC0)
extern void PCodeExpandThumb(void); // expands the generic PCode into Thumb (PCodeExpandThumb.c)
extern void PCodeExpandARM(void); // expands the generic PCode into ARM (PCodeExpandARM.c)
extern void propagateshifteroperands(Object* proc); // ShifterOperandPropagation.c
extern void propagateaddressmodes(Object* proc); // AddressModePropagation.c
extern void b137_func_004FCFF0(int x); // expands the stack-relative loads and stores
extern void BE_ColorRegisters(Object* func);
extern void b137_func_004FD4F0(void); // computes the frame sizes (StackFrame.c)
extern void b137_func_004FC0E0(void);
extern void b137_func_004FDB50(PCodeBlock* prologue, void* info); // the prologue (StackFrame.c)
extern void b137_func_004FE270(PCodeBlock* epilogue, void* info); // the epilogue (StackFrame.c)
extern void b137_func_00503D70(void); // the branch optimizations
extern void branchoptimizations(void); // BranchOpt.c
extern void func_00461DF0(Object* func); // RegClasses.c: records the registers it writes
extern void b137_func_00514310(
    Object* func, Boolean sinit, void* info
); // keeps the PCode for later
extern void b137_func_00515860(void); // the constant pools (ConstantPools.c)
extern void b137_func_004FACB0(Object* func, SInt32 size); // the exception tables (Exceptions.c)
void b137_func_00472840(Object* func);

extern void CodeGen_InitExprHandlers(void); // CodeGenExprs.c

// 0x471680 (the plugin's initialize request): the expression handlers
void b137_func_00471680(void) {
    CodeGen_InitExprHandlers();
}

// 0x471690 (the plugin's terminate request): empty in b137
void b137_func_00471690(void) {}

extern void b137_func_00467300(
    TStreamPos* pos, TStreamElement* elem
); // CPrep.c: an element's position
extern void b137_func_004672D0(TStreamPos* pos); // CPrep.c

// 0x4716A0: a variable's code generation record, defined where the parser is
VarInfo* CodeGen_GetNewVarInfo(void) {
    VarInfo* vi = galloc(sizeof(VarInfo));

    memclrw(vi, sizeof(VarInfo));
    b137_func_00467300(&vi->deftoken, CPrep_CurStreamElement());
    b137_func_004672D0(&vi->deftoken);
    vi->reg = vi->regHi = -1;
    return vi;
}

// the registers live at the exit of a function that returns nothing (or in memory), a word or a
// pair (ExitLiveList)
extern ExitLiveList b137_data_006079E8; // none
extern ExitLiveList b137_data_005DF91A; // r0
extern ExitLiveList b137_data_005DF95E; // r0, r1
extern void b137_func_004F7A00(ExitLiveList* list); // Liveness.c: sets exitlive

// 0x471820 (CodeGen_Generator): the registers the function's result is live in at its exit
void b137_func_00471820(Object* func) {
    TypeFunc* functype = TYPE_FUNC(func->type);
    Type* rettype = functype->functype;

    if (rettype->type != TYPEVOID && CMach_GetFunctionResultClass(functype) != 1) {
        b137_func_004F7A00(rettype->size > 4 ? &b137_data_005DF95E : &b137_data_005DF91A);
    } else {
        b137_func_004F7A00(&b137_data_006079E8);
    }
}

// 0x471870: a PCode label for each label statement (a run of labels shares one)
void assign_labels(Statement* stmt) {
    Statement* last = NULL;

    while (stmt) {
        if (stmt->type == ST_LABEL && !stmt->label->pclabel) {
            if (last && last->type == ST_LABEL) {
                stmt->label->pclabel = last->label->pclabel;
            } else {
                stmt->label->pclabel = makepclabel();
            }
        }
        last = stmt;
        stmt = stmt->next;
    }
}

static void listing(char* name, char* title) {
    if (b137_data_0063D59C) {
        b137_func_00505330(name, title);
    }
}

// 0x4718C0
void CodeGen_Generator(CodeGenFunction* fn) {
    Statement* stmts;
    Object* func;
    char* name;
    Boolean optimize;
    PCodeBlock* entry;
    SInt32 size;

    func = fn->func;
    stmts = fn->stmts;
    info_unscoped_vars = NULL;
    info_scopes = NULL;
    b137_data_0063D5A2 = 0;
    b137_data_006463A5 = 0;
    b137_func_004EB880();
    if (fn->callOnModuleBind) {
        func = b137_func_004716F0();
        if (func->u.func.unk44[4]) {
            CError_Internal("CodeGen.c", 338);
        }
    }
    b137_data_0063A8A0 = b137_data_0063A7B0 = func;
    name = CMangler_GetLinkName(func)->name;
    optimize = !(func->qual & 4);
    needs_cleanup = 0;
    b137_data_0063A6EC = 0;
    b137_data_0063A89C = 0;
    b137_func_004F9090(NULL);
    b137_func_004FA460();
    cleanreturnlabel = b137_data_0063A138 = newlabel();
    b137_data_0063A138->pclabel = makepclabel();

    // the IR: optimized, then lowered for the code generator
    ExpandIR_Dump(stmts, func);
    stmts = COpt_Optimizer(func, stmts);
    ExpandIR_Dump(stmts, func);
    ExpandIR(stmts);
    ExpandIR_Dump(stmts, func);

    // the prologue and entry blocks, the frame, the registers and the arguments
    initpcode();
    pclabel(b137_data_0063A6DC = makepcblock(), makepclabel());
    b137_data_0063A6DC->flags |= fIsProlog;
    pclabel(entry = makepcblock(), makepclabel());
    pcbranch(b137_data_0063A6DC, entry->labels, 0);
    b137_func_004FC760();
    init_registers();
    b137_func_00471820(func);
    setmachineinfo(b137_data_005DF88E[b137_data_0063D588]);
    if (func->qual & 4) {
        b137_func_004FB630(b137_func_004F3DC0);
        b137_func_004F3EA0();
    } else {
        b137_func_004FBD10();
    }

    // instruction selection
    assign_labels(stmts);
    b137_func_00500460(stmts, b137_data_0063A138);
    b137_data_0063A0B4 = 1;
    pclabelhere(b137_data_0063A138->pclabel);
    b137_data_0063A728 = pclastblock;
    pclastblock->flags |= fIsEpilogue;
    deleteunreachableblocks();
    if (optimize && b137_data_0063D775 > 1) {
        mergeadjacentblocks();
    }
    listing(name, "AFTER INSTRUCTION SELECTION");

#if ARM_SINCE(126)
    if (optimize) {
#else
    // b114 (0x472930) finds the loops whether it optimizes or not (an asm function's too)
    {
#endif
        findloopsinflowgraph(0);
        if (computeusedefchains(1)) {
            analyzeloopsinflowgraph();
        }
    }
    if (optimize && b137_data_0063D775 > 0) {
        removecommonsubexpressions(0);
        if (removedcommonsubexpressions) {
            listing(name, "AFTER LOCAL COMMON SUBEXPRESSION ELIMINATION");
        }
        if (loopsinflowgraph) {
            if (computeusedefchains(1)) {
                moveloopinvariantcode(func);
            }
            if (movedloopinvariantcode) {
                listing(name, "AFTER LOCAL LOOP INVARIANT CODE MOTION");
                removecommonsubexpressions(0);
                listing(name, "AFTER CSE AFTER LOCAL LOOP INVARIANT CODE MOTION");
            }
        }
        deadcodeelimination(func);
    }
    coalesce_all_classes();
    listing(name, "AFTER REGISTER COALESCING");
    if (optimize && b137_data_0063D775 > 0) {
        peephole(func);
        listing(name, "AFTER TARGET-INDEPENDENT PEEPHOLING");
    }

    // generic PCode into ARM or Thumb instructions
    expandloadsandstores();
    if (b137_data_0063D59C) {
        b137_func_00505330(CMangler_GetLinkName(func)->name, "AFTER LOAD/STORE EXPANSION");
    }
    if (copts.thumb) {
        PCodeExpandThumb();
    } else {
        PCodeExpandARM();
    }
    b137_data_0063A0B4 = 0;
    listing(name, "AFTER PCODE EXPANSION");

    if (optimize && b137_data_0063D775 > 0) {
        if (loopsinflowgraph && computeusedefchains(1)) {
            moveloopinvariantcode(func);
        }
        removecommonsubexpressions(0);
        listing(name, "AFTER CSE AFTER CODE MOTION");
        propagateshifteroperands(func);
        propagateaddressmodes(func);
    }
    listing(name, "AFTER REAPPLY LOCAL OPTIMIZATIONS");
    if (optimize && b137_data_0063D775 > 0) {
        coalesce_all_classes();
        listing(name, "AFTER COALESCE");
        peephole(func);
        listing(name, "AFTER PEEPHOLE");
    }
    if (!copts.thumb &&
        optimize &&
        b137_data_0063D775 > 1 &&
        b137_data_005DF88E[b137_data_0063D588]) {
        scheduleinstructions();
    }
    b137_func_004FCFF0(0);
    listing(name, "AFTER EXPAND STACK RELATIVE LOADS AND STORES");

    // registers
    BE_ColorRegisters(func);
    listing(name, "AFTER REGISTER COLORING");
    if (copts.thumb) {
        PCodeExpandThumb();
    }
    if (optimize && b137_data_0063D775 > 0) {
        removecommonsubexpressions(1);
        listing(name, "BEFORE PEEPHOLE OPTIMIZATION");
        peephole(func);
        listing(name, "AFTER PEEPHOLE OPTIMIZATION");
    }

    // the frame
    b137_func_004FD4F0();
    if (optimize && b137_data_0063D775 > 0) {
        b137_func_004FC0E0();
    }
    if (optimize || !b137_data_006464A5) {
        b137_func_004FDB50(b137_data_0063A6DC, &fn->prologue_info);
        b137_func_004FE270(b137_data_0063A728, &fn->epilogue_info);
    }
    b137_func_00503D70();
    if (optimize && b137_data_0063D775 > 0) {
        branchoptimizations();
    }
    if (optimize && b137_data_0063D775 > 1 && b137_data_005DF88E[b137_data_0063D588]) {
        scheduleinstructions();
    }
    listing(name, "FINAL CODE");
    func_00461DF0(func);

    // the code
    if (!b137_data_0063D59B) {
        b137_func_00514310(func, fn->callOnModuleBind, &fn->info);
        return;
    }
    b137_func_00515860();
    size = assignpcodeoffsets();
    if (b137_data_0063D763 && !b137_data_006464A5) {
        b137_func_004FACB0(func, size);
    }
    b137_func_00472840(func);
    assemblefunction(func, &fn->info, size);
}

// 0x4725C0 (ObjGen_EmitCode): the object's alignment from its qualifiers (0: none)
SInt32 b137_func_004725C0(Object* obj) {
    switch (obj->qual & 0x1F000000) {
        case 0:
            return 0;
        case 0x1000000:
            return 1;
        case 0x2000000:
            return 2;
        case 0x3000000:
            return 4;
        case 0x4000000:
            return 8;
        case 0x5000000:
            return 0x10;
        case 0x6000000:
            return 0x20;
        case 0x7000000:
            return 0x40;
        case 0x8000000:
            return 0x80;
        case 0x9000000:
            return 0x100;
        case 0xA000000:
            return 0x200;
        case 0xB000000:
            return 0x400;
        case 0xC000000:
            return 0x800;
        case 0xD000000:
            return 0x1000;
        case 0xE000000:
            return 0x2000;
        default:
            return 0;
    }
}

// 0x4726C0: the object's alignment in its qualifiers (b137: 1 << (n - 1) bytes as n << 24, under
// 0x1F000000; the shared Q_ALIGNED_* values are another version's)
void b137_func_004726C0(Object* obj, SInt32 align) {
    obj->qual &= ~0x1F000000;
    switch (align) {
        case 0:
            break;
        case 1:
            obj->qual |= 0x1000000;
            break;
        case 2:
            obj->qual |= 0x2000000;
            break;
        case 4:
            obj->qual |= 0x3000000;
            break;
        case 8:
            obj->qual |= 0x4000000;
            break;
        case 0x10:
            obj->qual |= 0x5000000;
            break;
        case 0x20:
            obj->qual |= 0x6000000;
            break;
        case 0x40:
            obj->qual |= 0x7000000;
            break;
        case 0x80:
            obj->qual |= 0x8000000;
            break;
        case 0x100:
            obj->qual |= 0x9000000;
            break;
        case 0x200:
            obj->qual |= 0xA000000;
            break;
        case 0x400:
            obj->qual |= 0xB000000;
            break;
        case 0x800:
            obj->qual |= 0xC000000;
            break;
        case 0x1000:
            obj->qual |= 0xD000000;
            break;
        case 0x2000:
            obj->qual |= 0xE000000;
            break;
    }
}

// 0x472840 (CodeGen_Generator): the function is aligned as its most aligned block (blocks with
// flag 0x400, which it clears)
void b137_func_00472840(Object* func) {
    PCodeBlock* block;
    SInt32 align;
    SInt32 a;

    align = 0;
    for (block = pcbasicblocks; block; block = block->nextBlock) {
        if (block->align && (block->flags & 0x400)) {
            a = 1 << block->align;
            if (a > align) {
                align = a;
            }
            block->flags &= ~0x400;
        }
    }
    b137_func_004726C0(func, align);
}

// 0x4B7C20: a data object in a register takes over the register variable entry of its class and
// number; an object without a section gets the default one
void CodeGen_UpdateObject(Object* obj) {
    RegVarEntry* entry;
    ObjRegInfo reginfo;

    if (obj->datatype == DDATA && obj->u.data.reginfo.rclass) {
        reginfo = obj->u.data.reginfo;
        for (entry = b137_data_0063A814; entry; entry = entry->next) {
            if (reginfo.rclass == (char)entry->rclass) {
                if (reginfo.reg == (char)entry->reg) {
                    entry->object = obj;
                }
                break;
            }
        }
    }
    if (!obj->section) {
        obj->section = copts.unk024;
    }
    if ((obj->datatype == DFUNC || obj->datatype == DVFUNC) && (obj->qual & Q_ARM_20000000)) {
        obj->u.func.unk44[4] = TRUE;
    }
}

extern void b137_func_00521CD0(int code, ...);
extern void b137_func_00521D00(
    int code, ...
); // BackEndErrors.c: a back-end error // BackEndErrors.c: a warning at the token
struct CPrepPragma;

// the next token of the #pragma's line (0 at its end), in tk
#define PRAGMA_NEXT() (tk = notendofline() ? plex() : 0)

// 0x4B7CA0: name is one of the count names
static Boolean pragma_name_in(const char* name, const char* const* names, SInt32 count) {
    SInt32 i;

    for (i = 0; i < count; i++) {
        if (!strcmp(name, names[i])) {
            break;
        }
    }
    return i < count;
}

// 0x4B7CE0: #pragma define_section name "elf" ["bss" ["ro"]] [reloc] [access]: commas optional
Boolean b137_func_004B7CE0(struct CPrepPragma* pragma) {
    static const char* const relocs[] = {"far_abs", "abs32", "pcrel32", "sbrel32", "sbrel12"};
    static const char* const accesses[] = {"R", "RW", "RX", "RWX"};
    char* name;
    char* elfname;
    char* bssname = NULL;
    char* roname = NULL;
    char* reloc = NULL;
    char* access = NULL;
    Boolean haveaccess = FALSE;

    if (PRAGMA_NEXT() != TK_IDENTIFIER) {
        if (copts.warn_illpragma) {
            b137_func_00521CD0(2);
        }
        return FALSE;
    }
    name = tkidentifier->name;
    if (PRAGMA_NEXT() == ',') {
        PRAGMA_NEXT();
    }
    if (tk != TK_STRING) {
        if (copts.warn_illpragma) {
            b137_func_00521CD0(3);
        }
        return FALSE;
    }
    elfname = tkstring;
    if (PRAGMA_NEXT() == ',') {
        PRAGMA_NEXT();
    }
    if (tk == TK_STRING) {
        bssname = tkstring;
        if (PRAGMA_NEXT() == ',') {
            PRAGMA_NEXT();
        }
    }
    if (tk == TK_STRING) {
        roname = tkstring;
        if (PRAGMA_NEXT() == ',') {
            PRAGMA_NEXT();
        }
    }
    if (tk == TK_IDENTIFIER) {
        if (pragma_name_in(tkidentifier->name, relocs, 5)) {
            reloc = tkidentifier->name;
            if (PRAGMA_NEXT() == ',') {
                PRAGMA_NEXT();
            }
        } else if (pragma_name_in(tkidentifier->name, accesses, 4)) {
            access = tkidentifier->name;
            haveaccess = TRUE;
        } else {
            if (copts.warn_illpragma) {
                b137_func_00521CD0(5);
            }
            return FALSE;
        }
    }
    if (tk == TK_IDENTIFIER && !haveaccess) {
        if (!pragma_name_in(tkidentifier->name, accesses, 4)) {
            if (copts.warn_illpragma) {
                b137_func_00521CD0(4);
            }
            return FALSE;
        }
        access = tkidentifier->name;
    }
    if (!ObjGen_DeclareSection(name, elfname, bssname, roname, reloc, access)) {
        if (copts.warn_illpragma) {
            b137_func_00521CD0(6);
        }
        return FALSE;
    }
    return TRUE;
}

// 0x4B80F0: #pragma section name begin|end: the objects declared in between go in the section
// (copts.unk024)
Boolean b137_func_004B80F0(struct CPrepPragma* pragma) {
    SInt32 section;
    char* name;

    if (PRAGMA_NEXT() != TK_IDENTIFIER) {
        if (copts.warn_illpragma) {
            b137_func_00521CD0(2);
        }
        return FALSE;
    }
    section = ObjGen_FindSection(tkidentifier->name);
    name = tkidentifier->name;
    if (!section) {
        if (copts.warn_illpragma) {
            b137_func_00521CD0(2);
        }
        return FALSE;
    }
    if (PRAGMA_NEXT() != TK_IDENTIFIER) {
        if (copts.warn_illpragma) {
            b137_func_00521CD0(7);
        }
        return FALSE;
    }
    if (!strcmp(tkidentifier->name, "begin")) {
        if (copts.unk024) {
            if (copts.warn_illpragma) {
                b137_func_00521CD0(8, name);
            }
            return FALSE;
        }
        copts.unk024 = section;
        return TRUE;
    }
    if (!strcmp(tkidentifier->name, "end")) {
        if (copts.unk024 != section) {
            if (copts.warn_illpragma) {
                b137_func_00521CD0(9, name);
            }
            return FALSE;
        }
        copts.unk024 = 0;
        return TRUE;
    }
    if (copts.warn_illpragma) {
        b137_func_00521CD0(7);
    }
    return FALSE;
}

// 0x4B7990: __declspec(x) / __attribute__((x)) for ARM. A section's name, section("name"),
// far_call, interrupt("IRQ"|"FIQ"|"SWI"|"ABORT"|"UNDEF"), byte_access and no_byte_access
void CodeGen_ParseDeclSpec(HashNameNode* identifier, DeclInfo* declinfo) {
    SInt32 section;
    char* name;

    if ((section = ObjGen_FindSection(identifier->name))) {
        declinfo->section = section;
        return;
    }
    name = tkidentifier->name;
    if (!strcmp(name, "section")) {
        if ((tk = lex()) != TK_STRING) {
            CError_Error(22);
            return;
        }
        if ((section = ObjGen_FindSection(tkstring))) {
            declinfo->section = section;
        } else {
            b137_func_00521D00(3);
        }
#if ARM_SINCE( \
    136) // b126 and b131 have no far_call (nor interrupt flags): an unknown declspec there
    } else if (!strcmp(name, "far_call")) {
        declinfo->interruptflags = 1;
#endif
    } else if (!strcmp(name, "interrupt")) {
        if ((tk = lex()) != '(') {
            CError_Error(22);
            return;
        }
        if ((tk = lex()) != TK_STRING) {
            CError_Error(22);
            return;
        }
        if (!strcmp(tkstring, "IRQ")) {
            declinfo->interruptkind = 1;
        }
        if (!strcmp(tkstring, "FIQ")) {
            declinfo->interruptkind = 2;
        }
        if (!strcmp(tkstring, "SWI")) {
            declinfo->interruptkind = 4;
        }
        if (!strcmp(tkstring, "ABORT")) {
            declinfo->interruptkind = 8;
        }
        if (!strcmp(tkstring, "UNDEF")) {
            declinfo->interruptkind = 0x20;
        }
        if ((tk = lex()) != ')') {
            CError_Error(22);
        }
    } else if (!strcmp("byte_access", name)) {
        declinfo->qual |= 0x40000000;
    } else if (!strcmp("no_byte_access", name)) {
        declinfo->qual |= 0x80000000;
    } else {
        CError_Error(77);
    }
}

// 0x4B7BD0: the target's __attribute__ hook: only interrupt(...), and only if it set a kind
int func_004642D0(HashNameNode* name, Type* type, DeclInfo* declinfo) {
    UInt8 before;

    if (strcmp(tkidentifier->name, "interrupt")) {
        return 0;
    }
    before = declinfo->interruptkind;
    CodeGen_ParseDeclSpec(tkidentifier, declinfo);
    return before != declinfo->interruptkind;
}
// 0x4722C0: __has_intrinsic: the back end has no intrinsics of its own
Boolean CodeGen_HasIntrinsic(const char* name) {
    return FALSE;
}

extern Boolean IRO_IsSubableExpression(IROLinear* nd); // IroSubable.c
extern Boolean func_00555B60(IROLinear* linear, int* powvalue); // a 2^n constant: n

// 0x4722D0: the optimizer's hook 0: whether an expression is worth a common subexpression; a
// pointer plus a constant up to 0xFFF is not (it folds into the addressing mode)
Boolean CodeGen_IsSubableExpression(IROLinear* nd) {
    CInt64 value;
    CInt64 limit;

    if (nd->type == IROLinearOp2Arg && nd->nodetype == EADD && nd->rtype->type == TYPEPOINTER) {
        if (IRO_IsIntConstant(nd->u.diadic.right)) {
            value = nd->u.diadic.right->u.node->data.intval;
        } else if (IRO_IsIntConstant(nd->u.diadic.left)) {
            value = nd->u.diadic.left->u.node->data.intval;
        } else {
            return IRO_IsSubableExpression(nd);
        }
        CInt64_SetLong(&limit, 0xFFF);
        if (CInt64_LessEqual(value, limit)) {
            return 0;
        }
    }
    return IRO_IsSubableExpression(nd);
}

// 0x472390: the optimizer's address multiply hook: in ARM code, an int multiply by 2^n or a
// constant shift left, n up to 31, is part of an address (a shifted register operand)
Boolean CodeGen_IsAddressMultiply(IROLinear* nd) {
    Type* type;
    UInt8 op;
    CInt64 limit;
    int pow;

    if (!nd || copts.thumb || nd->type != IROLinearOp2Arg) {
        return 0;
    }
    type = nd->rtype;
    op = nd->nodetype;
    if (op != EMUL && op != ESHL) {
        return 0;
    }
    if (!(type->type == TYPEINT && TYPE_INTEGRAL(type)->integral < IT_17) || type->size > 4) {
        return 0;
    }
    if (op == ESHL) {
        if (!IRO_IsIntConstant(nd->u.diadic.right)) {
            return 0;
        }
        CInt64_SetULong(&limit, 31);
        return CInt64_LessEqualU(nd->u.diadic.right->u.node->data.intval, limit);
    }
    if (func_00555B60(nd->u.diadic.left, &pow) && pow <= 31) {
        return 1;
    }
    if (func_00555B60(nd->u.diadic.right, &pow) && pow <= 31) {
        return 1;
    }
    return 0;
}

// 0x472890: a call of func goes through its address loaded first: a function ObjGen gives no
// relocation class, or one with interrupt flags
Boolean CodeGen_CallThroughAddress(Object* func) {
    if (func->datatype != DFUNC && func->datatype != DVFUNC) {
        CError_Internal("CodeGen.c", 0x4AD);
    }
    if (ObjGen_GetObjectReloc(func)) {
#if ARM_SINCE(136)
        return func->u.func.interruptflags != 0;
#else
        return 0; // b131 has no interrupt flags (nor this function: its calls never load the address)
#endif
    }
    return 1;
}
