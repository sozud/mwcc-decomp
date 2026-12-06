#include "compiler/mwcc_core.h"
// mwccarm b137's InlineAsm.c (0x4E1340..0x4E2460): the target-independent half of the inline
// assembler. It scans asm statements and asm functions line by line, defines their labels, and
// evaluates constant expressions; InlineAsmARM.c (0x521D60..0x5263C0) scans the directives and
// instructions and turns them into PCode.
#include "arm/CMiddleLayer.h"
#include "arm/InlineAsmARM.h"
#include "compiler/InlineAsm.h"
#include "compiler/CError.h"
#include "compiler/CExpr.h"
#include "compiler/CFunc.h"
#include "compiler/CInline.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CompilerTools.h"
#include "compiler/COptimizer.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CScope.h"
#include "compiler/objects.h"
#include "compiler/Registers.h"
#include "compiler/scopes.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

extern short CPrep_LexKeywords(Boolean keywords); // CPrep.c's 0x466F50
extern void* b137_func_004E5910(void); // GCCInlineAsm.c: the operand of a %n (not decompiled)

int allow_array_expressions = TRUE; // 0x5E5C0A
UInt8 volatileasm = TRUE; // 0x5ED9E0
Boolean InlineAsm_gccmode_arm; // 0x6464AA: the statement is a GCC asm's
int backtracking; // 0x63A70C
jmp_buf backtrack; // 0x639830
jmp_buf InlineAsm_assemblererror; // 0x637138
Boolean InlineAsm_setjmp_valid; // 0x64652F
static Boolean first_tail; // 0x646534
static char buffer[1024]; // 0x60E3EC
static int ASMstmtnb; // 0x60E3E8
static SInt32 locallabels[10]; // 0x60E7EC: how many of each local label 0..9 are defined

// 0x4E1340: the next token: no keywords but sizeof
short InlineAsm_Lex(void) {
    short t = CPrep_LexKeywords(FALSE);

    if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "sizeof")) {
        return TK_SIZEOF;
    }
    return t;
}

// 0x4E13A0: an error stops the statement (CError_Error calls it in the assembler)
void AssemblerError(void) {
    if (InlineAsm_setjmp_valid) {
        longjmp(InlineAsm_assemblererror, 1);
    }
}

// 0x4E13C0: a syntax error, or the mnemonic's next opcode tried when backtracking
void InlineAsm_SyntaxError(short code) {
    if (backtracking) {
        longjmp(backtrack, 1);
    }

    if (tk == TK_EOL || tk == ';') {
        code = ERR_UNEXPECTED_END_LINE;
    }
    CError_Error(code);
}

// 0x4E1410
CLabel* InlineAsm_LookupLabel(HashNameNode* name) {
    CLabel* label;

    for (label = Labels; label; label = label->next) {
        if (name == label->name) {
            break;
        }
    }

    return label;
}

// 0x4E1440
CLabel* InlineAsm_DeclareLabel(HashNameNode* name) {
    CLabel* label = newlabel();
    label->name = name;
    label->next = Labels;
    Labels = label;
    return label;
}

// 0x4E1460
static void InlineAsm_DefineLabel(HashNameNode* name) {
    CLabel* label;
    Statement* stmt;

    if (!(label = InlineAsm_LookupLabel(name))) {
        label = InlineAsm_DeclareLabel(name);
    } else {
        if (label->stmt) {
            CError_Error(ERR_LABEL_REDEFINED, name->name);
        }
    }

    stmt = CFunc_AppendStatement(ST_LABEL);
    stmt->label = label;
    label->stmt = stmt;
}

void InlineAsm_DefineLabelARM(HashNameNode* name) {
    InlineAsm_DefineLabel(name);
}

// 0x4E14B0: what a name stands for: a label, a constant, an object or a type
Boolean InlineAsm_LookupSymbolOrTag(HashNameNode* name, IALookupResult* result, Boolean allow_tag) {
    Object* object;
    NameSpace* nspace;
    NameSpaceObjectList* list;

    result->name = name;
    result->object = NULL;
    result->label = NULL;
    result->type = NULL;
    result->has_value = FALSE;

    if ((result->label = InlineAsm_LookupLabel(name))) {
        return TRUE;
    }

    for (nspace = cscope_current; nspace; nspace = nspace->parent) {
        if ((list = CScope_FindName(nspace, name))) {
            switch (list->object->otype) {
                case OT_ENUMCONST:
                    result->has_value = TRUE;
                    result->value = OBJ_ENUM_CONST(list->object)->val;
                    return TRUE;
                case OT_OBJECT:
                    object = OBJECT(list->object);
                    while (object->datatype == DALIAS) {
                        object = object->u.alias.object;
                    }
                    if (object->datatype == DABSOLUTE) {
                        result->has_value = TRUE;
                        CInt64_SetLong(&result->value, object->u.address);
                    } else {
                        if (object->datatype == DDATA && (object->qual & Q_INLINE_DATA)) {
                            CInline_ObjectAddrRef(object);
                        }
                        result->object = object;
                    }
                    return TRUE;
                case OT_TYPE:
                    result->type = OBJ_TYPE(list->object)->type;
                    return TRUE;
                case OT_TYPETAG:
                    if (allow_tag) {
                        result->type = OBJ_TYPE_TAG(list->object)->type;
                        return TRUE;
                    }
                    return FALSE;
                case OT_NAMESPACE:
                case OT_MEMBERVAR:
                    return FALSE;
                default:
                    CError_Internal("InlineAsm.c", 318);
            }
        }
    }

    return FALSE;
}

// 0x4E1610
Boolean InlineAsm_LookupSymbol(HashNameNode* name, IALookupResult* result) {
    return InlineAsm_LookupSymbolOrTag(name, result, FALSE);
}

// 0x4E1630
static ObjMemberVar* isbaseclassmember(ClassList* bases, HashNameNode* name) {
    ObjMemberVar* ivar = NULL;
    NameSpaceObjectList* list;
    TypeClass* base;

    for (; bases && (base = bases->base); bases = ivar ? NULL : bases->next) {
        list = CScope_FindName(base->nspace, name);
        if (list && list->object->otype == OT_MEMBERVAR) {
            ivar = galloc(sizeof(ObjMemberVar));
            memclrw(ivar, sizeof(ObjMemberVar));
            *ivar = *OBJ_MEMBER_VAR(list->object);
            ivar->offset += bases->offset;
        } else {
            ivar = isbaseclassmember(base->bases, name);
        }
    }

    return ivar;
}

// 0x4E16E0
static ObjMemberVar* isclassmember(TypeClass* tclass, HashNameNode* name) {
    NameSpaceObjectList* list;
    ObjMemberVar* ivar;

    list = CScope_FindName(tclass->nspace, name);
    if (list && list->object->otype == OT_MEMBERVAR) {
        return OBJ_MEMBER_VAR(list->object);
    }
    if ((ivar = isbaseclassmember(tclass->bases, name))) {
        return ivar;
    }
    return NULL;
}

// 0x4E1720: the offset of a member path (.a.b) in a struct or class
SInt32 InlineAsm_StructMemberOffset(Type* type) {
    StructMember* member;
    ObjMemberVar* ivar;
    SInt32 offset = 0;

    do {
        if (IS_TYPE_STRUCT(type)) {
            tk = InlineAsm_Lex();
            if (tk != TK_IDENTIFIER) {
                InlineAsm_SyntaxError(ERR_IDENTIFIER_EXPECTED);
            }
            if (!(member = ismember(TYPE_STRUCT(type), tkidentifier))) {
                CError_Error(ERR_NOT_STRUCT_UNION_CLASS_MEMBER, tkidentifier->name);
            }
            offset += member->offset;
            type = member->type;
            tk = InlineAsm_Lex();
        } else if (IS_TYPE_CLASS(type)) {
            tk = InlineAsm_Lex();
            if (tk != TK_IDENTIFIER) {
                InlineAsm_SyntaxError(ERR_IDENTIFIER_EXPECTED);
            }
            ivar = isclassmember(TYPE_CLASS(type), tkidentifier);
            if (!ivar) {
                CError_Error(ERR_NOT_STRUCT_UNION_CLASS_MEMBER, tkidentifier->name);
            }
            offset += ivar->offset;
            type = ivar->type;
            tk = InlineAsm_Lex();
        } else {
            CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
        }
    } while (tk == '.');

    return offset;
}

// 0x4E1810: the offset of a member and element path (.a[2].b)
SInt32 InlineAsm_StructArrayMemberOffset(Type* type) {
    StructMember* member;
    ObjMemberVar* ivar;
    SInt32 offset = 0;

    do {
        if (tk == '.') {
            if (IS_TYPE_STRUCT(type)) {
                tk = InlineAsm_Lex();
                if (tk != TK_IDENTIFIER) {
                    InlineAsm_SyntaxError(ERR_IDENTIFIER_EXPECTED);
                }
                if (!(member = ismember(TYPE_STRUCT(type), tkidentifier))) {
                    CError_Error(ERR_NOT_STRUCT_UNION_CLASS_MEMBER, tkidentifier->name);
                }
                offset += member->offset;
                type = member->type;
                tk = InlineAsm_Lex();
            } else if (IS_TYPE_CLASS(type)) {
                tk = InlineAsm_Lex();
                if (tk != TK_IDENTIFIER) {
                    InlineAsm_SyntaxError(ERR_IDENTIFIER_EXPECTED);
                }
                ivar = isclassmember(TYPE_CLASS(type), tkidentifier);
                if (!ivar) {
                    CError_Error(ERR_NOT_STRUCT_UNION_CLASS_MEMBER, tkidentifier->name);
                }
                offset += ivar->offset;
                type = ivar->type;
                tk = InlineAsm_Lex();
            } else {
                CError_Error(ERR_NOT_STRUCT_UNION_CLASS);
            }
        } else {
            if (IS_TYPE_ARRAY(type)) {
                type = TPTR_TARGET(type);
                tk = InlineAsm_Lex();
                offset += InlineAsm_ConstantExpression() * type->size;
                if (tk != ']') {
                    InlineAsm_SyntaxError(ERR_RBRACKET_EXPECTED);
                }
                tk = InlineAsm_Lex();
            } else {
                CError_Error(ERR_POINTER_ARRAY_REQUIRED);
            }
        }
    } while (tk == '.' || tk == '[');

    return offset;
}

static void InlineAsm_GCCOperandUnported(void) {
    // b137 reads the GCC operand's record (0x4E5910); GCC asm statements (0x4E5A10) are not
    // decompiled, so the mode is never set
    b137_func_004E5910();
    CError_Internal("InlineAsm.c", __LINE__);
}

// 0x4E1950
static CInt64 PrimaryExpression(void) {
    IALookupResult result;
    CInt64 value;

    CInt64_SetULong(&value, 0);
    switch (tk) {
        case TK_IDENTIFIER:
            if (!InlineAsm_LookupSymbol(tkidentifier, &result)) {
                InlineAsm_SyntaxError(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                break;
            }
            if (result.has_value) {
                tk = InlineAsm_Lex();
                return result.value;
            }
            if (!result.type || !(IS_TYPE_STRUCT(result.type) || IS_TYPE_CLASS(result.type))) {
                InlineAsm_SyntaxError(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                break;
            }
            tk = InlineAsm_Lex();
            if (tk != '.') {
                InlineAsm_SyntaxError(ERR_UNEXPECTED_TOKEN);
            }
            if (allow_array_expressions) {
                CInt64_SetLong(&value, InlineAsm_StructArrayMemberOffset(result.type));
            } else {
                CInt64_SetLong(&value, InlineAsm_StructMemberOffset(result.type));
            }
            return value;
        case TK_INTCONST:
            value = tkintconst;
            tk = InlineAsm_Lex();
            return value;
        case TK_SIZEOF:
            CInt64_SetLong(&value, scansizeof());
            return value;
        case '+':
            tk = InlineAsm_Lex();
            return PrimaryExpression();
        case '-':
            tk = InlineAsm_Lex();
            return CInt64_Neg(PrimaryExpression());
        case '!':
            tk = InlineAsm_Lex();
            return CInt64_Not(PrimaryExpression());
        case '~':
            tk = InlineAsm_Lex();
            return CInt64_Inv(PrimaryExpression());
        case '(':
            tk = InlineAsm_Lex();
            value = InlineAsm_Int64Expression();
            if (tk != ')') {
                InlineAsm_SyntaxError(ERR_RPAREN_EXPECTED);
            }
            tk = InlineAsm_Lex();
            return value;
        case '%':
            if (InlineAsm_gccmode_arm) {
                tk = InlineAsm_Lex();
                InlineAsm_GCCOperandUnported();
            }
            InlineAsm_SyntaxError(ERR_UNEXPECTED_TOKEN);
            break;
        default:
            InlineAsm_SyntaxError(ERR_UNEXPECTED_TOKEN);
            break;
    }
    return value;
}

// 0x4E1C10: the rest of a binary expression, by operator precedence
static CInt64 ConstantExpressionTail(CInt64 value) {
    CInt64 right;
    short left;
    short prec;
    Boolean first;

    first = first_tail;
    first_tail = FALSE;
    for (;;) {
        left = tk;
        tk = InlineAsm_Lex();
        right = PrimaryExpression();
        if (!(prec = GetPrec(tk))) {
            return CMach_CalcIntDiadic(TYPE(&stsignedlonglong), value, left, right);
        }
        if (GetPrec(left) >= prec) {
            value = CMach_CalcIntDiadic(TYPE(&stsignedlonglong), value, left, right);
            if (!first && GetPrec(left) > prec) {
                return value;
            }
        } else {
            value = CMach_CalcIntDiadic(
                TYPE(&stsignedlonglong), value, left, ConstantExpressionTail(right)
            );
            if (!GetPrec(tk)) {
                return value;
            }
        }
    }
}

// 0x4E1D40
CInt64 InlineAsm_Int64Expression(void) {
    CInt64 value;

    first_tail = TRUE;
    value = PrimaryExpression();
    if (GetPrec(tk)) {
        value = ConstantExpressionTail(value);
    }
    return value;
}

// 0x4E1DA0
SInt32 InlineAsm_ConstantExpression(void) {
    CInt64 value = InlineAsm_Int64Expression();

    return CInt64_GetULong(&value);
}

// 0x4E1DC0: the name of local label n (0..9) of this statement, or of the next one defined
static HashNameNode* MakeLocalLabel(SInt32 n, Boolean next) {
    char buf[80];

    if (n > 9 || n < 0) {
        CError_Internal("InlineAsm.c", 728);
    }
    sprintf(buf, "@%i_%i_%i", ASMstmtnb, (int)n, (int)(locallabels[n] + (next ? 1 : 0)));
    return GetHashNameNodeExport(buf);
}

// 0x4E1E30: a label at the start of the line: "n:", "@name" with an optional ':', or "name:"
static void ScanOptionalLabel(void) {
    HashNameNode* name;
    SInt32 n;

    if (tk == TK_INTCONST) {
        if (lookahead() == ':') {
            n = CInt64_GetULong(&tkintconst);
            if (n > 9 || n < 0) {
                InlineAsm_SyntaxError(ERR_NUMBER_OUT_RANGE);
                n = 0;
            }
            InlineAsm_DefineLabel(MakeLocalLabel(n, TRUE));
            locallabels[n]++;
            tk = InlineAsm_Lex();
            tk = InlineAsm_Lex();
        }
    } else if (tkidentifier->name[0] == '@') {
        InlineAsm_DefineLabel(tkidentifier);
        tk = InlineAsm_Lex();
        if (tk == ':') {
            tk = InlineAsm_Lex();
        }
    } else {
        name = tkidentifier;
        if (lookahead() == ':') {
            tkidentifier = name;
            InlineAsm_DefineLabel(name);
            tk = InlineAsm_Lex();
            tk = InlineAsm_Lex();
        } else {
            tkidentifier = name;
        }
    }
}

// 0x4E1F20: the lines up to the end token; an error skips the rest of its line
static void ScanStatements(volatile short endToken, Boolean unused, Boolean init) {
    if (init) {
        InlineAsm_InitializeARM();
    }

    if (setjmp(InlineAsm_assemblererror)) {
        InlineAsm_setjmp_valid = FALSE;
        if (InlineAsm_gccmode_arm) {
            return;
        }
        while (tk != ';' && tk != TK_EOL && tk != endToken && tk != '}' && tk) {
            tk = InlineAsm_Lex();
        }
        if (tk == ';' || tk == TK_EOL) {
            tk = InlineAsm_Lex();
        }
        ScanStatements(endToken, unused, FALSE);
        return;
    }

    InlineAsm_setjmp_valid = TRUE;
    while (tk && tk != endToken) {
        backtracking = 0;
        if (tk == '.') {
            InlineAsm_ScanDirective();
        } else if (tk == TK_IDENTIFIER) {
            ScanOptionalLabel();
            if (tk == TK_IDENTIFIER) {
                InlineAsm_ScanInstruction();
            }
        } else if (tk == TK_INTCONST) {
            ScanOptionalLabel();
            if (tk == TK_IDENTIFIER) {
                InlineAsm_ScanInstruction();
            }
        }

        if (tk == ';' || tk == TK_EOL) {
            CPrep_TokenStreamFlush();
            tk = InlineAsm_Lex();
        } else {
            CPrep_CurStreamElement();
            if (tk != endToken && tk) {
                if (!endToken) {
                    CError_Error(ERR_RPAREN_EXPECTED);
                } else {
                    CError_Error(ERR_END_LINE_EXPECTED);
                }
            }
        }
    }
}

// 0x4E2100: an asm statement's or function's lines, with the assembler set up first
void InlineAsm_ScanFunction(volatile short endToken) {
    ScanStatements(endToken, FALSE, TRUE);
}

// 0x4E2120: an asm statement: asm { ... } or asm ( ... ), or a GCC asm's text
void InlineAsm_Assemble(Boolean gccmode, Boolean isvolatile) {
    short endToken;
    Boolean save;

    volatileasm = isvolatile;
    InlineAsm_gccmode_arm = gccmode;
    if (gccmode) {
        endToken = 0;
    } else if (tk == '(') {
        endToken = ')';
    } else {
        endToken = '}';
    }
    ASMstmtnb++;
    memclrw(locallabels, sizeof(locallabels));
    cprep_eoltokens = TRUE;
    InlineAsm_setjmp_valid = FALSE;
    save = CPrep_SetInAssembler(TRUE);
    tk = InlineAsm_Lex();
    InlineAsm_ScanFunction(endToken);
    CPrep_SetInAssembler(save);
    cprep_eoltokens = FALSE;
    InlineAsm_setjmp_valid = FALSE;
}

// 0x4E21C0: where the statement's objects and labels are, for the IR stream and the middle layer
void InlineAsm_GetObjectRefs(Statement* stmt, CMiddleLayerAsmObjects* objs) {
    ARMInlineAsm* ia = (ARMInlineAsm*)stmt->expr;
    ARMAsmOperand* op;
    CMiddleLayerAsmRef* ref;
    SInt32 i;

    if (!ia) {
        memclrw(objs, sizeof(CMiddleLayerAsmObjects));
        return;
    }

    objs->base = ia;
    objs->size = ARMINLINEASM_SIZE(ia->argcount);
    objs->refs = NULL;
    for (i = 0, op = ia->args; i < ia->argcount; i++, op++) {
        switch (op->type) {
            case ARMAsmOpnd_Reg:
                if (!op->u.reg.object) {
                    break;
                }
                ref = lalloc(sizeof(CMiddleLayerAsmRef));
                memclrw(ref, sizeof(CMiddleLayerAsmRef));
                ref->next = objs->refs;
                ref->isLabel = 0;
                ref->offset = (char*)&op->u.reg.object - (char*)ia;
                objs->refs = ref;
                break;
            case ARMAsmOpnd_GlobalObj:
            case ARMAsmOpnd_LocalObj:
                ref = lalloc(sizeof(CMiddleLayerAsmRef));
                memclrw(ref, sizeof(CMiddleLayerAsmRef));
                ref->next = objs->refs;
                ref->isLabel = 0;
                ref->offset = (char*)&op->u.obj.obj - (char*)ia;
                objs->refs = ref;
                break;
            case ARMAsmOpnd_Lab:
                ref = lalloc(sizeof(CMiddleLayerAsmRef));
                memclrw(ref, sizeof(CMiddleLayerAsmRef));
                ref->next = objs->refs;
                ref->isLabel = 1;
                ref->offset = (char*)&op->u.lab.label - (char*)ia;
                objs->refs = ref;
                break;
            case ARMAsmOpnd_LabDiff:
                ref = lalloc(sizeof(CMiddleLayerAsmRef));
                memclrw(ref, sizeof(CMiddleLayerAsmRef));
                ref->next = objs->refs;
                ref->isLabel = 1;
                ref->offset = (char*)&op->u.labdiff.label1 - (char*)ia;
                objs->refs = ref;
                ref = lalloc(sizeof(CMiddleLayerAsmRef));
                memclrw(ref, sizeof(CMiddleLayerAsmRef));
                ref->next = objs->refs;
                ref->isLabel = 1;
                ref->offset = (char*)&op->u.labdiff.label2 - (char*)ia;
                objs->refs = ref;
                break;
        }
    }
}

// 0x4E2350: the statement's record replaced by a copy (the IR stream's)
void InlineAsm_SetObjectRefs(Statement* stmt, CMiddleLayerAsmObjects* objs) {
    void* copy = galloc(objs->size);

    memcpy(copy, objs->base, objs->size);
    stmt->expr = (ENode*)copy;
}

// 0x4E2380: the locals the statement uses: a register operand's variable may stay in a register,
// a local whose address is taken may not
void InlineAsm_CheckLocalUsage(Statement* stmt) {
    ARMInlineAsm* ia = (ARMInlineAsm*)stmt->expr;
    ARMAsmOperand* op;
    SInt32 i;

    for (i = 0, op = ia->args; i < ia->argcount; i++, op++) {
        switch (op->type) {
            case ARMAsmOpnd_Reg:
                if (op->u.reg.object) {
                    SetVarUsage(op->u.reg.object, FALSE);
                }
                break;
            case ARMAsmOpnd_LocalObj:
                SetVarUsage(op->u.obj.obj, TRUE);
                break;
        }
    }
}

// 0x4E23E0: the statement's index-th label, or NULL
static CLabel* InlineAsm_GetLabel(Statement* stmt, SInt32 index) {
    ARMInlineAsm* ia = (ARMInlineAsm*)stmt->expr;
    ARMAsmOperand* op;
    SInt32 n;
    SInt32 i;

    if (!ia) {
        return NULL;
    }
    n = 0;
    for (i = 0, op = ia->args; i < ia->argcount; i++, op++) {
        if (op->type == ARMAsmOpnd_Lab && n++ == index) {
            return op->u.lab.label;
        }
        if (op->type == ARMAsmOpnd_LabDiff) {
            if (n++ == index) {
                return op->u.labdiff.label1;
            }
            if (n++ == index) {
                return op->u.labdiff.label2;
            }
        }
    }
    return NULL;
}

// b137's callers loop over the labels by index; the shared front end and optimizer ask for the
// first and the second, as many as an ARM statement can hold (one label, or a label difference)
CLabel* InlineAsm_GetReferencedLabel(Statement* stmt) {
    return InlineAsm_GetLabel(stmt, 0);
}

CLabel* InlineAsm_GetReferencedLabel2(Statement* stmt) {
    return InlineAsm_GetLabel(stmt, 1);
}

// 0x4E2460: the statement as text, for the optimizer's dumps
char* InlineAsm_DumpStatement(const Statement* stmt) {
    ARMInlineAsm* ia = (ARMInlineAsm*)stmt->expr;
    ARMAsmOperand* op;
    char buf[1024];
    char ch;
    SInt32 i;

    strcpy(buffer, "\"");
    strcat(buffer, func_00481FE0(ia));
    strcat(buffer, "\"");
    for (i = 0, op = ia->args; i < ia->argcount; i++, op++) {
        switch (op->type) {
            case ARMAsmOpnd_Imm:
                // b137 prints the first word of the CInt64, its high word
                sprintf(buf, " imm(%ld)", (long)op->u.imm.hi);
                break;
            case ARMAsmOpnd_Reg:
                if (op->u.reg.effect & 2) {
                    ch = (op->u.reg.effect & 1) ? '+' : '=';
                } else {
                    ch = (op->u.reg.effect & 1) ? ' ' : '0';
                }
                if (op->u.reg.object) {
                    sprintf(buf, "%creg(%s)", ch, op->u.reg.object->name->name);
                } else if (op->u.reg.rclass >= 0) {
                    sprintf(
                        buf,
                        "%creg(%s%d)",
                        ch,
                        register_class_name[op->u.reg.rclass],
                        (int)op->u.reg.num
                    );
                } else {
                    sprintf(buf, "%creg({?%d}%d)", ch, (int)op->u.reg.rclass, (int)op->u.reg.num);
                }
                break;
            case ARMAsmOpnd_GlobalObj:
            case ARMAsmOpnd_LocalObj:
                if (op->u.obj.offset > 0) {
                    sprintf(buf, " obj(%s+%ld)", op->u.obj.obj->name->name, (long)op->u.obj.offset);
                } else if (op->u.obj.offset < 0) {
                    sprintf(
                        buf, " obj(%s-%ld)", op->u.obj.obj->name->name, (long)-op->u.obj.offset
                    );
                } else {
                    sprintf(buf, " obj(%s)", op->u.obj.obj->name->name);
                }
                break;
            case ARMAsmOpnd_Lab:
                sprintf(buf, " lab(%s)", op->u.lab.label->name->name);
                break;
            case ARMAsmOpnd_LabDiff:
                sprintf(
                    buf,
                    " labdiff(%s-%s%c%d)",
                    op->u.labdiff.label1->name->name,
                    op->u.labdiff.label2->name->name,
                    op->negated == 1 ? '-' : '+',
                    (int)(op->negated ? op->u.labdiff.offset : 0)
                );
                break;
        }
        strcat(buffer, buf);
    }
    return buffer;
}
