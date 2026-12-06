#include "compiler/mwcc_core.h"
#include "compiler/CError.h"
#if MWCCPSP
#include "compiler/CExpr.h"
#endif
#include "compiler/CClass.h"
#include "compiler/CFunc.h"
#include "compiler/CInt64.h"
#include "compiler/CMangler.h"
#include "compiler/CObjC.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#if MWCCPSP
#include "compiler/CScope.h"
#endif
#include "compiler/CPrepTokenizer.h"
#include "compiler/CTemplateNew.h"
#include "compiler/enode.h"
#include "compiler/InlineAsm.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/templates.h"
#include "compiler/types.h"
#include "compiler/Unmangle.h"
#include "driver/COSToolsCLT.h"
#include "driver/CWPlugins.h"
#include "driver/CWPluginsPrivate.h"
#include "driver/DropInCompilerLinker.h"
#include "driver/Files.h"
#if MWCC_ARM
#include "arm/CPreprocessor.h"
#endif
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct CErrorBuffer {
    char* start;
    char* end;
    UInt32 size;
    UInt32 remaining;
} CErrorBuffer;

#if OLD_IS(OLD_233)
// 2.3.3 lays out this unit's statics 2-byte aligned (cerror_lasterrorline at .bss+6)
#pragma pack(2)
#endif
TStreamElement* cerror_locktoken;
static TStreamElement* cerror_token;
static short cerror_errorcount;
static SInt32 cerror_lasterrorline;
char cerror_synchdata[32];
short cerror_synchoffset;
int CError_BreakPointcount;

static void CError_BufferAppendType(CErrorBuffer* eb, Type* ty, UInt32 qual);
static void CError_AppendObjectName(CErrorBuffer* eb, Object* obj);

#if MWCCPSP
// 3.0.1: errors can be expected (counted instead of reported) between
// CError_ExpectErrors and CError_CheckExpectedErrors
static Boolean cerror_unk9890;
static Boolean cerror_expecting;
static SInt32 cerror_expectcount;
static SInt32 cerror_expectcode; // 0: any error
#endif
#if MWCCPSP

// 3.0.1: defined first in the file and inlined into every CError.c
// function that asserts
extern char* func_004393A0(const CWFileSpec* spec); // the file's name (driver)

void CError_Internal(char* filename, int line) {
    char format[256];
    char buf[512];
    char* srcname;
    char* funcname;

#if MWCCPSP_NATIVE
    fprintf(stderr, "mwccpsp (native): internal error at %s:%d\n", filename, line);
    if (getenv("MWCC_NATIVE_BT")) {
        // debugging aid: where the assert fired
        extern int backtrace(void** buffer, int size);
        extern void backtrace_symbols_fd(void* const* buffer, int size, int fd);
        void* frames[64];
        backtrace_symbols_fd(frames, backtrace(frames, 64), 2);
    }
#endif
    // 3.0.1 also names the function being compiled and the source file
    srcname = func_004393A0(&cparamblkptr->sourcefile);
    if (cscope_currentfunc) {
        funcname = cscope_currentfunc->u.func.linkname ? cscope_currentfunc->u.func.linkname->name
                                                       : cscope_currentfunc->name->name;
    } else {
        funcname = "";
    }
    CompilerGetCString(5, format);
    snprintf(buf, sizeof(buf), format, filename, line, funcname, srcname);
    CError_ErrorMessage(10001 + CError_ERR_SHIFT, buf, TRUE, FALSE);
    longjmp(errorreturn, 1);
}

#endif
#if MWCC_ARM
extern void* b137_data_0063A730;
extern void* b137_func_00473F60(void* messages, void* filter);
static Boolean CError_MessageFilter(SInt32 kind, SInt32 id, const CWMessageRef* ref);
#endif
void CError_Init(void) {
    cerror_errorcount = 0;
    cerror_lasterrorline = -1;
    cerror_token = NULL;
    cerror_locktoken = NULL;
#if MWCCPSP
    cerror_expecting = FALSE;
    cerror_unk9890 = FALSE;
#endif
#if MWCC_ARM
    // 0x44A260: every message (the preprocessor's too) goes through the filter
    b137_func_00473F60(b137_data_0063A730, (void*)CError_MessageFilter);
#endif
}
#if MWCCPSP

#endif
#if MWCCPSP
void CError_ExpectErrors(SInt32 code) {
    cerror_expecting = TRUE;
    cerror_expectcount = 0;
    cerror_expectcode = code;
}

// count < 0: at least one error was expected
void CError_CheckExpectedErrors(SInt32 count) {
    cerror_expecting = FALSE;
    if (count >= 0) {
        if (cerror_expectcount != count) {
            CError_Error(0x13B); // a 3.0.1 message (past 2.4.7's table)
        }
    } else if (cerror_expectcount == 0) {
        CError_Error(0x13B);
    }
}
#endif

void CError_SetErrorToken(TStreamElement* token) {
    if (token && token->tokenfile) {
        cerror_token = token;
    }
}

void CError_SetNullErrorToken(void) {
    cerror_token = (TStreamElement*)-1;
}

void CError_LockErrorPos(TStreamElement* token, TStreamElement** saved) {
    *saved = cerror_locktoken;
    if (token && token->tokenfile) {
        cerror_locktoken = token;
    }
}

void CError_UnlockErrorPos(TStreamElement** saved) {
    cerror_locktoken = *saved;
}

void CError_ResetErrorSkip(void) {
    cerror_lasterrorline = -1;
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (57)
#endif
static void CError_GetErrorString(char* buf, short code) {
#if MWCCPSP
    // 3.0.1: message n is string n + 100 of the list
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 55
#endif
    CError_ASSERT(199, code >= ERR_ILLEGAL_CHARACTER_CONSTANT && code < ERR_MAX);
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
    COS_GetString(buf, 10000, code + 100);
#else
    CError_ASSERT(142, code >= ERR_ILLEGAL_CHARACTER_CONSTANT && code < ERR_MAX);
#if MWCC_OLD_LATE
    {
        // b52 (0x459030), as 3.0.1: message n is string n + 100 of the exe's
        // table (its COS_GetString is 3.0.1's, LoadString)
        extern int LoadStringA(void* instance, unsigned int id, char* buffer, int size);
        LoadStringA(NULL, code + 100, buf, 256);
    }
#elif MWCC_OLD
    COS_GetString(buf, 10000, code - 99 + CError_ERR_SHIFT);
#else
    COS_GetString(buf, 10000, code - 99);
#endif
#endif
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

static void CError_BufferInit(CErrorBuffer* eb, char* buf, SInt32 bufSize) {
    eb->start = eb->end = buf;
    eb->size = eb->remaining = bufSize - 1;
}

static void CError_BufferGrow(CErrorBuffer* eb, UInt32 amount) {
    char* newBuf;

    newBuf = lalloc(eb->size + amount);
    memcpy(newBuf, eb->start, eb->size);
    eb->start = newBuf;
    eb->end = newBuf + eb->size - eb->remaining;
    eb->size += amount;
    eb->remaining += amount;
}

static void CError_BufferAppendChar(CErrorBuffer* eb, char ch) {
    if (eb) {
        if (!eb->remaining) {
            CError_BufferGrow(eb, 256);
        }
        *(eb->end++) = ch;
        eb->remaining--;
    }
}

static void CError_BufferAppendString(CErrorBuffer* eb, const char* str) {
    UInt32 len;

    if (eb) {
        len = strlen(str);
        if (eb->remaining < len) {
#if MWCCPSP
            CError_BufferGrow(eb, len + 256);
#else
            CError_BufferGrow(eb, len);
#endif
        }
        memcpy(eb->end, str, len);
        eb->end += len;
        eb->remaining -= len;
    }
}

static void CError_BufferTerminate(CErrorBuffer* eb) {
    if (eb->remaining == 0) {
        CError_BufferGrow(eb, 1);
    }
    *eb->end = 0;
    eb->remaining = 0;
}

static void CError_BufferAppendQualifier(CErrorBuffer* eb, UInt32 qual) {
    if (qual & Q_PASCAL) {
        CError_BufferAppendString(eb, "pascal ");
    }
    if (qual & Q_CONST) {
        CError_BufferAppendString(eb, "const ");
    }
    if (qual & Q_VOLATILE) {
        CError_BufferAppendString(eb, "volatile ");
    }
    if (qual & Q_EXPLICIT) {
        CError_BufferAppendString(eb, "explicit ");
    }
    if (qual & Q_RESTRICT) {
        CError_BufferAppendString(eb, "restrict ");
    }
}

static void CError_BufferAppendTemplArgExpr(CErrorBuffer* eb, ENode* node) {
    char buf[32];

    if (node) {
        switch (node->type) {
            case EINTCONST:
                CInt64_PrintDec(buf, node->data.intval);
                CError_BufferAppendString(eb, buf);
                return;
            case EOBJREF:
                CError_BufferAppendChar(eb, '&');
                CError_AppendObjectName(eb, node->data.objref);
                return;
            default:
                break;
        }
    }

    CError_BufferAppendString(eb, "{targ_expr}");
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (82)
#endif
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 192 // b137 asserts
#endif
static void CError_BufferAppendTemplArg(CErrorBuffer* eb, TemplArg* targ) {
    switch (targ->pid.type) {
        case TPT_TYPE:
            CError_BufferAppendType(eb, targ->data.typeparam.type, targ->data.typeparam.qual);
            break;
        case TPT_NONTYPE:
            CError_BufferAppendTemplArgExpr(eb, targ->data.paramdecl.expr);
            break;
        case TPT_TEMPLATE:
            CError_BufferAppendType(eb, targ->data.ttargtype, 0);
            break;
        default:
#if MWCCPSP
            CError_FATAL(382);
#else
            CError_FATAL(300);
#endif
    }
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

static void CError_BufferAppendTemplArgs(CErrorBuffer* eb, TemplArg* targs) {
    if (!targs) {
        return;
    }
    CError_BufferAppendChar(eb, '<');
    while (targs) {
        CError_BufferAppendTemplArg(eb, targs);
        if (targs->next) {
            CError_BufferAppendString(eb, ", ");
        }
        targs = targs->next;
    }
    CError_BufferAppendChar(eb, '>');
}
#if MWCCPSP

#endif
#if MWCCPSP
extern TemplClassInst* CTemplTool_GetTemplClassInst(TypeClass* tclass);
#endif

static void CError_BufferAppendNameSpace(CErrorBuffer* eb, NameSpace* nspace) {
    TemplArg* targs;

    while (nspace) {
        if (nspace->name) {
            CError_BufferAppendNameSpace(eb, nspace->parent);
            if (nspace->theclass) {
                CError_BufferAppendString(eb, nspace->theclass->classname->name);
                if (nspace->theclass->flags & CLASS_IS_TEMPL_INST) {
#if MWCCPSP
                    targs = CTemplTool_GetTemplClassInst(nspace->theclass)->oargs;
                    if (!targs) {
                        targs = CTemplTool_GetTemplClassInst(nspace->theclass)->inst_args;
                    }
#else
                    if (!(targs = TEMPL_CLASS_INST(nspace->theclass)->oargs)) {
                        targs = TEMPL_CLASS_INST(nspace->theclass)->inst_args;
                    }
#endif
                    CError_BufferAppendTemplArgs(eb, targs);
                }
            } else {
                CError_BufferAppendString(eb, nspace->name->name);
            }
            CError_BufferAppendString(eb, "::");
            return;
        }
        nspace = nspace->parent;
    }
}

static void CError_BufferAppendPType(CErrorBuffer* eb, Type* ty) {
    switch (ty->type) {
        case TYPEPOINTER:
            CError_BufferAppendPType(eb, TYPE_POINTER(ty)->target);
            if (TYPE_POINTER(ty)->qual & Q_REFERENCE) {
                CError_BufferAppendString(eb, "&");
            } else {
                CError_BufferAppendString(eb, "*");
            }
            CError_BufferAppendQualifier(eb, TYPE_POINTER(ty)->qual);
            return;
        case TYPEMEMBERPOINTER:
            CError_BufferAppendPType(eb, TYPE_MEMBER_POINTER(ty)->ty1);
            CError_BufferAppendType(eb, TYPE_MEMBER_POINTER(ty)->ty2, 0);
            CError_BufferAppendString(eb, "::*");
            CError_BufferAppendQualifier(eb, TYPE_MEMBER_POINTER(ty)->qual);
            return;
        default:
            break;
    }
}

static void CError_BufferAppendTemplDepType(CErrorBuffer* eb, TypeTemplDep* type) {
    char buf[64];
    switch (type->dtype) {
        case TEMPLDEP_ARGUMENT:
            if (type->u.pid.nindex) {
                sprintf(buf, "T%ld_%ld", (SInt32)type->u.pid.nindex, (SInt32)type->u.pid.index);
            } else {
                sprintf(buf, "T%ld", (SInt32)type->u.pid.index);
            }
            CError_BufferAppendString(eb, buf);
            break;
        case TEMPLDEP_QUALNAME:
            CError_BufferAppendTemplDepType(eb, type->u.qual.type);
            CError_BufferAppendString(eb, "::");
            CError_BufferAppendString(eb, type->u.qual.name->name);
            break;
        case TEMPLDEP_TEMPLATE:
            CError_BufferAppendType(eb, (Type*)type->u.templ.templ, 0);
            CError_BufferAppendTemplArgs(eb, type->u.templ.args);
            break;
        case TEMPLDEP_ARRAY:
            CError_BufferAppendType(eb, type->u.array.type, 0);
            CError_BufferAppendChar(eb, '[');
            CError_BufferAppendTemplArgExpr(eb, type->u.array.index);
            CError_BufferAppendChar(eb, ']');
            break;
        case TEMPLDEP_QUALTEMPL:
            CError_BufferAppendTemplDepType(eb, type->u.qualtempl.type);
            CError_BufferAppendString(eb, "::");
            CError_BufferAppendTemplArgs(eb, type->u.qualtempl.args);
            break;
        case TEMPLDEP_BITFIELD:
            CError_BufferAppendType(eb, type->u.bitfield.type, 0);
            CError_BufferAppendChar(eb, '[');
            CError_BufferAppendTemplArgExpr(eb, type->u.bitfield.size);
            CError_BufferAppendChar(eb, ']');
            break;
        default:
            CError_FATAL(463);
    }
}

static void CError_BufferAppendFuncArgs(CErrorBuffer* eb, TypeFunc* tfunc, Boolean isMethod) {
    FuncArg* arg;
    UInt32 qual;

    qual = 0;
    CError_BufferAppendChar(eb, '(');
#if MWCCPSP
    if ((arg = tfunc->args) != NULL) {
#else
    if ((arg = tfunc->args)) {
#endif
        if (isMethod) {
#if !OLD_IS(OLD_233) // 2.3.3 (0x45A1BA): no qualifiers after a member pointer's
            qual = arg->qual;
#endif
            arg = arg->next;
            if (arg) {
                arg = arg->next;
            }
        } else if ((tfunc->flags & FUNC_METHOD) && !TYPE_METHOD(tfunc)->is_static) {
#if MWCCPSP
            // 3.0.1 shows a method's qualifiers after its name instead
#endif
#if !MWCCPSP
            qual = arg->qual;
#endif
            arg = arg->next;
            if (arg) {
                if ((tfunc->flags & FUNC_IS_DTOR) ||
                    ((tfunc->flags & FUNC_IS_CTOR) &&
                     (TYPE_METHOD(tfunc)->theclass->flags & CLASS_HAS_VBASES))) {
                    arg = arg->next;
                }
            }
        }

        while (arg) {
            if (arg == &elipsis || arg == &oldstyle) {
                CError_BufferAppendString(eb, "...");
                break;
            }

            CError_BufferAppendType(eb, arg->type, arg->qual);

            if ((arg = arg->next)) {
                CError_BufferAppendString(eb, ", ");
            } else {
                break;
            }
        }
    }
    CError_BufferAppendChar(eb, ')');
    if (qual) {
        CError_BufferAppendQualifier(eb, qual);
    }
}

static void CError_BufferAppendType(CErrorBuffer* eb, Type* ty, UInt32 qual) {
    Type* scan;
    Type* scan2;
    char buf[16];

    switch (ty->type) {
        case TYPEVOID:
            CError_BufferAppendQualifier(eb, qual);
            CError_BufferAppendString(eb, "void");
            return;
        case TYPEINT:
        case TYPEFLOAT:
            CError_BufferAppendQualifier(eb, qual);
            switch (TYPE_INTEGRAL(ty)->integral) {
                case IT_BOOL:
                    CError_BufferAppendString(eb, "bool");
                    return;
                case IT_CHAR:
                    CError_BufferAppendString(eb, "char");
                    return;
                case IT_UCHAR:
                    CError_BufferAppendString(eb, "unsigned char");
                    return;
                case IT_SCHAR:
                    CError_BufferAppendString(eb, "signed char");
                    return;
                case IT_WCHAR_T:
                    CError_BufferAppendString(eb, "wchar_t");
                    return;
                case IT_SHORT:
                    CError_BufferAppendString(eb, "short");
                    return;
                case IT_USHORT:
                    CError_BufferAppendString(eb, "unsigned short");
                    return;
                case IT_INT:
                    CError_BufferAppendString(eb, "int");
                    return;
                case IT_UINT:
                    CError_BufferAppendString(eb, "unsigned int");
                    return;
                case IT_LONG:
                    CError_BufferAppendString(eb, "long");
                    return;
                case IT_ULONG:
                    CError_BufferAppendString(eb, "unsigned long");
                    return;
                case IT_LONGLONG:
                    CError_BufferAppendString(eb, "long long");
                    return;
                case IT_ULONGLONG:
                    CError_BufferAppendString(eb, "unsigned long long");
                    return;
                case IT_FLOAT:
                    CError_BufferAppendString(eb, "float");
                    return;
                case IT_SHORTDOUBLE:
                    CError_BufferAppendString(eb, "short double");
                    return;
                case IT_DOUBLE:
                    CError_BufferAppendString(eb, "double");
                    return;
                case IT_LONGDOUBLE:
                    CError_BufferAppendString(eb, "long double");
                    return;
#if MWCC_PS2_SHARED // b210: 17 is __fixed__8x8, 18 __int128 (no TX_VEC_S)
                case IT_17:
                    CError_BufferAppendString(eb, "__fixed__8x8");
                    return;
                case IT_18:
                    CError_BufferAppendString(eb, "__int128");
                    return;
#elif MWCCPSP
                case IT_17:
                    CError_BufferAppendString(eb, "TX_VEC_S");
                    return;
                case IT_18:
                    CError_BufferAppendString(eb, "__int128");
                    return;
                case IT_VEC2X32FLOAT: // 3.0.1: the __fixed__8x8 slot
                    CError_BufferAppendString(eb, "__fixed__8x8");
                    return;
#else
#if MWCC_OLD
                // b69 0x455DB1: 19 integral cases (table 0x536010), 17 is
                // __fixed__8x8 and 18 __int128 (ATOM_INT128), no vec2x32float
                case IT_17:
                    CError_BufferAppendString(eb, "__fixed__8x8");
#else
                case IT_VEC2X32FLOAT:
                    CError_BufferAppendString(eb, "__vec2x32float__");
#endif
                    return;
#if MWCC_OLD
                case IT_18:
                    CError_BufferAppendString(eb, "__int128");
                    return;
#endif
#endif
                default:
#if MWCCPSP
                    CError_FATAL(658);
#else
                    CError_FATAL(584);
#endif
            }
        case TYPEENUM:
            CError_BufferAppendQualifier(eb, qual);
            CError_BufferAppendNameSpace(eb, TYPE_ENUM(ty)->nspace);
            if (TYPE_ENUM(ty)->enumname) {
                CError_BufferAppendString(eb, TYPE_ENUM(ty)->enumname->name);
            } else {
                CError_BufferAppendString(eb, "{unnamed-enum}");
            }
            return;
        case TYPESTRUCT:
            CError_BufferAppendQualifier(eb, qual);
            switch (TYPE_STRUCT(ty)->stype) {
                case STRUCT_TYPE_STRUCT:
                    CError_BufferAppendString(eb, "struct ");
                    break;
                case STRUCT_TYPE_UNION:
                    CError_BufferAppendString(eb, "union ");
                    break;
#if !MWCCPSP // 3.0.1 has no vector structs
#if !MWCC_OLD
                case STRUCT_VECTOR_UCHAR:
                case STRUCT_VECTOR_SCHAR:
                case STRUCT_VECTOR_BCHAR:
                case STRUCT_VECTOR_USHORT:
                case STRUCT_VECTOR_SSHORT:
                case STRUCT_VECTOR_BSHORT:
                case STRUCT_VECTOR_UINT:
                case STRUCT_VECTOR_SINT:
                case STRUCT_VECTOR_BINT:
                case STRUCT_VECTOR_FLOAT:
                case STRUCT_VECTOR_PIXEL:
                    break;
#endif
#endif
                default:
#if MWCCPSP
                    CError_FATAL(683);
#else
                    CError_FATAL(618);
#endif
            }
            if (TYPE_STRUCT(ty)->name) {
                CError_BufferAppendString(eb, TYPE_STRUCT(ty)->name->name);
            }
            return;
        case TYPECLASS:
            CError_BufferAppendQualifier(eb, qual);
#if MWCCPSP
            if (TYPE_CLASS(ty)->nspace) {
                CError_BufferAppendNameSpace(eb, TYPE_CLASS(ty)->nspace->parent);
            }
            if (TYPE_CLASS(ty)->classname) {
                CError_BufferAppendString(eb, TYPE_CLASS(ty)->classname->name);
                if (TYPE_CLASS(ty)->flags & CLASS_IS_TEMPL_INST) {
                    TemplArg* targs = CTemplTool_GetTemplClassInst(TYPE_CLASS(ty))->oargs;
                    if (!targs) {
                        targs = CTemplTool_GetTemplClassInst(TYPE_CLASS(ty))->inst_args;
                    }
                    CError_BufferAppendTemplArgs(eb, targs);
                }
            } else {
                CError_BufferAppendString(eb, "{unnamed-class}");
            }
            return;
#else
            CError_BufferAppendNameSpace(eb, TYPE_CLASS(ty)->nspace->parent);
            if (TYPE_CLASS(ty)->classname) {
                CError_BufferAppendString(eb, TYPE_CLASS(ty)->classname->name);
                if (TYPE_CLASS(ty)->flags & CLASS_IS_TEMPL_INST) {
                    CError_BufferAppendTemplArgs(
                        eb,
                        TEMPL_CLASS_INST(ty)->oargs ? TEMPL_CLASS_INST(ty)->oargs
                                                    : TEMPL_CLASS_INST(ty)->inst_args
                    );
                }
            } else {
                CError_BufferAppendString(eb, "{unnamed-class}");
            }
            return;
#endif
        case TYPEPOINTER:
        case TYPEMEMBERPOINTER:
            scan = ty;
next_ptr:
            switch (scan->type) {
                case TYPEPOINTER:
                    scan = TYPE_POINTER(scan)->target;
                    goto next_ptr;
                case TYPEMEMBERPOINTER:
                    scan = TYPE_MEMBER_POINTER(scan)->ty1;
                    goto next_ptr;
                default:
                    break;
            }

            CError_BufferAppendQualifier(eb, qual);
            switch (scan->type) {
                case TYPEFUNC:
                    if (TYPE_FUNC(scan)->flags & FUNC_PASCAL) {
                        CError_BufferAppendString(eb, "pascal ");
                    }
#if MWCCPSP || OLD_IS(OLD_233) // 2.3.3: with the return type's qualifiers
                    CError_BufferAppendType(eb, TYPE_FUNC(scan)->functype, TYPE_FUNC(scan)->qual);
#else
                    CError_BufferAppendType(eb, TYPE_FUNC(scan)->functype, 0);
#endif
                    CError_BufferAppendString(eb, " (");
                    CError_BufferAppendPType(eb, ty);
                    CError_BufferAppendChar(eb, ')');
                    CError_BufferAppendFuncArgs(eb, TYPE_FUNC(scan), ty->type == TYPEMEMBERPOINTER);
                    return;
                case TYPEARRAY:
                    scan2 = scan;
                    while (scan->type == TYPEARRAY) {
                        scan = TYPE_POINTER(scan)->target;
                    }
                    CError_BufferAppendType(eb, scan, 0);
                    CError_BufferAppendString(eb, " (");
                    CError_BufferAppendPType(eb, ty);
                    CError_BufferAppendChar(eb, ')');
                    ty = scan2;
                    goto append_array_lengths;
                default:
                    CError_BufferAppendType(eb, scan, 0);
                    CError_BufferAppendChar(eb, ' ');
                    CError_BufferAppendPType(eb, ty);
                    return;
            }
            break;
        case TYPEFUNC:
            if (TYPE_FUNC(ty)->flags & FUNC_PASCAL) {
                CError_BufferAppendString(eb, "pascal ");
            }
            CError_BufferAppendQualifier(eb, qual);
#if MWCCPSP
            // 3.0.1: the return type keeps its qualifiers; a member function's
            // cv-qualifiers follow the argument list
            CError_BufferAppendType(eb, TYPE_FUNC(ty)->functype, TYPE_FUNC(ty)->qual);
            CError_BufferAppendChar(eb, ' ');
            CError_BufferAppendFuncArgs(eb, TYPE_FUNC(ty), FALSE);
            if (TYPE_FUNC(ty)->flags & FUNC_CONST) {
                CError_BufferAppendString(eb, "const ");
            }
            if (TYPE_FUNC(ty)->flags & FUNC_VOLATILE) {
                CError_BufferAppendString(eb, "volatile ");
            }
#else
            CError_BufferAppendType(eb, TYPE_FUNC(ty)->functype, 0);
            CError_BufferAppendChar(eb, ' ');
            CError_BufferAppendFuncArgs(eb, TYPE_FUNC(ty), FALSE);
#endif
            return;
        case TYPEARRAY:
            CError_BufferAppendQualifier(eb, qual);
            scan = ty;
            while (scan->type == TYPEARRAY) {
                scan = TYPE_POINTER(scan)->target;
            }
            CError_BufferAppendType(eb, scan, 0);
append_array_lengths:
            while (ty->type == TYPEARRAY) {
                CError_BufferAppendChar(eb, '[');
                if (ty->size != 0 && TYPE_POINTER(ty)->target->size != 0) {
                    sprintf(buf, "%ld", ty->size / TYPE_POINTER(ty)->target->size);
                    CError_BufferAppendString(eb, buf);
                }
                CError_BufferAppendChar(eb, ']');
                ty = TYPE_POINTER(ty)->target;
            }
            return;
        case TYPETEMPLATE:
            CError_BufferAppendQualifier(eb, qual);
            CError_BufferAppendTemplDepType(eb, TYPE_TEMPLATE(ty));
            return;
        case TYPETEMPLDEPEXPR:
#if MWCCPSP
            CError_BufferAppendString(eb, "__T?");
#else
            CError_BufferAppendString(eb, "T");
#endif
            return;
        case TYPEBITFIELD:
            sprintf(buf, "bitfield:%ld", (SInt32)TYPE_BITFIELD(ty)->bitlength);
            CError_BufferAppendString(eb, buf);
            return;
#if MWCCPSP
        case TYPEILLEGAL:
            CError_BufferAppendString(eb, "???");
            return;
#endif
        default:
#if MWCCPSP
            CError_FATAL(833);
#else
            CError_FATAL(752);
#endif
    }
}

char* CError_GetTypeName(Type* ty, UInt32 qual, Boolean useGlobalHeap) {
    CErrorBuffer eb;
    char buf[256];
    char* ptr;

    CError_BufferInit(&eb, buf, sizeof(buf));
    CError_BufferAppendType(&eb, ty, qual);
    CError_BufferTerminate(&eb);

    if (useGlobalHeap) {
        ptr = galloc(eb.size + 1);
    } else {
        ptr = lalloc(eb.size + 1);
    }

    return strcpy(ptr, eb.start);
}

static void CError_AppendUnqualFunctionName(
    CErrorBuffer* eb, NameSpace* nspace, HashNameNode* name, TypeFunc* tfunc
) {
    Boolean isCtorDtor = FALSE;
    char* opname;

    if (nspace && nspace->theclass) {
        if (name == constructor_name_node) {
            CError_BufferAppendString(eb, nspace->theclass->classname->name);
            isCtorDtor = TRUE;
        } else if (name == destructor_name_node) {
            CError_BufferAppendChar(eb, '~');
            CError_BufferAppendString(eb, nspace->theclass->classname->name);
            isCtorDtor = TRUE;
        }
    }

    if (!isCtorDtor) {
        opname = CMangler_GetOperator(name);
        if (!opname) {
            if (tfunc && (tfunc->flags & FUNC_CONVERSION)) {
                CError_BufferAppendString(eb, "operator ");
                CError_BufferAppendType(eb, tfunc->functype, tfunc->qual);
            } else {
                CError_BufferAppendString(eb, name->name);
            }
        } else {
            CError_BufferAppendString(eb, opname);
        }
    }
}

static void CError_AppendFunctionName(
    CErrorBuffer* eb, NameSpace* nspace, HashNameNode* name, TemplArg* templargs, TypeFunc* tfunc
) {
    while (nspace->is_templ && nspace->parent) {
        nspace = nspace->parent;
    }

    CError_BufferAppendNameSpace(eb, nspace);
    CError_AppendUnqualFunctionName(eb, nspace, name, tfunc);
    CError_BufferAppendTemplArgs(eb, templargs);
    if (tfunc) {
        if (!templargs && (tfunc->flags & FUNC_IS_TEMPL)) {
            CError_BufferAppendString(eb, "<...>");
        }
        CError_BufferAppendFuncArgs(eb, tfunc, FALSE);
    } else {
        CError_BufferAppendString(eb, "()");
    }
}

static void CError_AppendObjectName(CErrorBuffer* eb, Object* obj) {
    if (obj->type->type == TYPEFUNC) {
        CError_AppendFunctionName(
            eb,
            obj->nspace,
            obj->name,
#if OLD_IS(OLD_233)
            OBJ_FUNC_INST(obj) ? OBJ_FUNC_INST(obj)->args : NULL,
#else
            obj->u.func.inst ? obj->u.func.inst->args : NULL,
#endif
            TYPE_FUNC(obj->type)
        );
#if MWCCPSP
        if (TYPE_FUNC(obj->type)->flags & FUNC_CONST) {
            CError_BufferAppendString(eb, " const");
        }
        if (TYPE_FUNC(obj->type)->flags & FUNC_VOLATILE) {
            CError_BufferAppendString(eb, " volatile");
        }
#endif
    } else {
        CError_BufferAppendNameSpace(eb, obj->nspace);
        CError_BufferAppendString(eb, obj->name->name);
    }
}

static void CError_AppendMethodName(CErrorBuffer* eb, ObjCMethod* meth) {
    ObjCMethodArg* arg;

    CError_BufferAppendChar(eb, meth->is_class_method ? '+' : '-');
    CError_BufferAppendChar(eb, '(');
    CError_BufferAppendType(eb, meth->return_type, meth->return_qual);
    CError_BufferAppendChar(eb, ')');
    for (arg = meth->selector_args; arg; arg = arg->next) {
        if (arg->selector) {
            CError_BufferAppendString(eb, arg->selector->name);
        }
        if (arg->type) {
            CError_BufferAppendString(eb, ":(");
            CError_BufferAppendType(eb, arg->type, arg->qual);
            CError_BufferAppendChar(eb, ')');
        }
    }
    if (meth->has_valist) {
        CError_BufferAppendString(eb, ",...");
    }
}

char* CError_GetQualifiedName(NameSpace* nspace, HashNameNode* name) {
    CErrorBuffer eb;
    char buf[256];
    char* ptr;

    CError_BufferInit(&eb, buf, sizeof(buf));
    CError_BufferAppendNameSpace(&eb, nspace);
    CError_BufferAppendString(&eb, name->name);
    CError_BufferTerminate(&eb);

    ptr = lalloc(eb.size + 1);
    return strcpy(ptr, eb.start);
}

#if MWCC_PS2_SHARED && !MWCC_OLD
// mwccps2 (b198 CError_GetFunctionName, b210): a name that outgrew the stack buffer is
// returned as is, only one still in it is copied (the PS2 b198 decompilation's)
char* CError_GetFunctionName(NameSpace* nspace, HashNameNode* name, TypeFunc* tfunc) {
    char buf[256];
    CErrorBuffer eb;
    char* ptr;

    CError_BufferInit(&eb, buf, sizeof(buf));
    CError_AppendFunctionName(&eb, nspace, name, 0, tfunc);
    CError_BufferTerminate(&eb);

    if (eb.start != buf) {
        ptr = eb.start;
    } else {
        ptr = strcpy(lalloc(eb.size + 1), eb.start);
    }
    return ptr;
}
#else
char* CError_GetFunctionName(NameSpace* nspace, HashNameNode* name, TypeFunc* tfunc) {
    CErrorBuffer eb;
    char buf[256];
    char* ptr;

    CError_BufferInit(&eb, buf, sizeof(buf));
    CError_AppendFunctionName(&eb, nspace, name, 0, tfunc);
    CError_BufferTerminate(&eb);

    ptr = lalloc(eb.size + 1);
    return strcpy(ptr, eb.start);
}
#endif

char* CError_GetObjectName(Object* obj) {
    CErrorBuffer eb;
    char buf[256];
    char* ptr;

    CError_BufferInit(&eb, buf, sizeof(buf));
    CError_AppendObjectName(&eb, obj);
    CError_BufferTerminate(&eb);

#if MWCCPSP
    // 3.0.1: a name that outgrew the stack buffer is already on the heap
    if (eb.start != buf) {
        return eb.start;
    }
#endif
    ptr = lalloc(eb.size + 1);
    return strcpy(ptr, eb.start);
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (111)
#endif
char* CError_GetNameString(NameSpace* nspace, HashNameNode* operatorName) {
    CErrorBuffer eb;
    char buf[256];
    char* opStr;

#if MWCCPSP
    CError_ASSERT(1084, operatorName);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(924, operatorName);
#else
    CError_ASSERT(973, operatorName);
#endif
#endif

    opStr = CMangler_GetOperator(operatorName);
    if (!opStr) {
        opStr = operatorName->name;
    }

    if (nspace && nspace->name) {
        CError_BufferInit(&eb, buf, sizeof(buf));
        CError_BufferAppendNameSpace(&eb, nspace);
        CError_BufferAppendString(&eb, opStr);
        CError_BufferTerminate(&eb);
        return strcpy(lalloc(eb.size + 1), eb.start);
    } else {
        return opStr;
    }
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCC_ARM
// b137 reports through its message table (Messages.c), the lexer saying where (0x4D46A0)
extern void* b137_data_0063A730; // the message table (MWC_main)
extern void* b137_func_00473F60(void* messages, void* filter);
extern Boolean msg_vreport(
    void* messages,
    SInt32 kind,
    const CWMessageRef* ref,
    const char* line2,
    SInt32 id,
    const char* fmt,
    va_list ap
);
extern Boolean msg_report_id(
    void* messages, SInt32 kind, const CWMessageRef* ref, const char* line2, SInt32 id, ...
);
extern Boolean lexer_message_ref(
    CWMessageRef* ref,
    char* line,
    SInt32 size,
    TStreamPos* pos,
    TStreamPos* pos2,
    SInt32 len,
    Boolean real
);
extern SInt32 lexer_getlines(void);
extern PrepToken cprep_lextoken;
extern TStreamElement* ts_first;
extern UInt8 b137_data_006463A3; // fatal errors

// 0x44BC80
static void CError_Abort(void) {
    longjmp(errorreturn, 1);
}

// 0x44BC90: the message table's filter: errors expected are counted, a line's errors after its
// first are not reported (too many: the compile ends)
static Boolean CError_MessageFilter(SInt32 kind, SInt32 id, const CWMessageRef* ref) {
    char buf[256];

    if (cerror_expecting) {
        if (!cerror_expectcode || cerror_expectcode == id) {
            cerror_expectcount++;
            cerror_token = NULL;
            cerror_lasterrorline = lexer_getlines();
            return FALSE;
        }
        if (cerror_lasterrorline == lexer_getlines()) {
            return FALSE;
        }
    }
    if (kind == messagetypeError) {
        anyerrors = TRUE;
        b137_data_006463A3 = anyerrors;
        fatalerrors = anyerrors; // one variable in b137
    }
    if (in_assembler || cerror_lasterrorline != lexer_getlines()) {
        if (kind == messagetypeError) {
            cerror_lasterrorline = lexer_getlines();
            cerror_errorcount = 0;
        }
        return TRUE;
    }
    if (kind && cerror_errorcount++ >= 50) {
        if (cerror_errorcount > 60) {
            CError_Abort();
        }
        tk = lex();
        cerror_errorcount = 0;
        if (tk == 0) {
            CompilerGetCString(1, buf);
            CWReportMessage(cparamblkptr->context, NULL, buf, NULL, messagetypeError, id);
            CError_Abort();
        }
    }
    cerror_token = NULL;
    return FALSE;
}

// 0x44BDF0: the template instantiations being made, a message each (copts.emit_templ_stack); the
// native TemplStack has no position (b137's at +4), so none is placed and none reported
static void CError_ReportInstantiations(short kind) {
    TemplStack* stack;

    if (copts.emit_templ_stack && !cprep_nomem_exit && (stack = ctempl_curinstance)) {
        b137_func_00473F60(b137_data_0063A730, NULL);
        ctempl_curinstance = NULL;
        ctempl_curinstance = stack;
    }
}

// 0x44BF30
void CError_ErrorMessage(int errTable, char* str, Boolean isTerminal, Boolean isWarning) {
    void* filter;
    TStreamElement* token;
    TStreamPos* pos;
    CWMessageRef ref;
    CWMessageRef* refp;
    char line[0x80];
    short kind;

    filter =
        b137_func_00473F60(b137_data_0063A730, isTerminal ? NULL : (void*)CError_MessageFilter);
    token = cerror_token ? cerror_token : cerror_locktoken;
    refp = NULL;
    line[0] = 0;
    pos = NULL;
    if (token != (TStreamElement*)-1 && !cprep_nomem_exit) {
        if (token && !token->tokenfile) {
            token = NULL;
        }
        if (token) {
            pos = (TStreamPos*)&token->tokenfile;
        } else if (ts_first < ts_current) {
            pos = (TStreamPos*)&ts_current[-1].tokenfile;
        } else {
            pos = &cprep_lextoken.pos;
        }
        if (lexer_message_ref(&ref, line, sizeof(line), pos, NULL, 0, FALSE)) {
            refp = &ref;
        } else {
            pos = NULL;
        }
    }
    kind = isWarning ? messagetypeWarning : messagetypeError;
    if (msg_vreport(b137_data_0063A730, kind, refp, line, errTable, str, NULL)) {
        if (CWDisplayLines(cparamblkptr->context, lexer_getlines()) != cwNoErr) {
            CError_UserBreak();
        }
        if (pos &&
            pos->tokenfile &&
            ((PrepFile*)pos->tokenfile)->kind == PREPFILE_STRING &&
            lexer_message_ref(&ref, line, sizeof(line), pos, NULL, 0, TRUE)) {
            b137_func_00473F60(b137_data_0063A730, NULL);
            msg_report_id(b137_data_0063A730, messagetypeInfo, &ref, line, 0x150);
        }
        CError_ReportInstantiations(kind);
    }
    cerror_token = NULL;
    b137_func_00473F60(b137_data_0063A730, filter);
}
#else
void CError_ErrorMessage(int errTable, char* str, Boolean isTerminal, Boolean isWarning) {
    CWMessageRef myref;
    TStreamElement* token;
    int messagetype;
    CPrepFileInfo* tokenfile;
    char buf[128];
    CWMessageRef* ref;
    short tokensize;

    if (CWDisplayLines(cparamblkptr->context, lines) != cwNoErr) {
        CError_UserBreak();
    }
#if MWCCPSP
    if (cerror_expecting && (cerror_expectcode == 0 || cerror_expectcode == errTable)) {
        cerror_expectcount++;
        return;
    }
#endif

    if (!in_assembler && !isTerminal && cerror_lasterrorline == lines) {
        if (cerror_errorcount++ >= 50) {
            if (cerror_errorcount > 60) {
                longjmp(errorreturn, 1);
            }
            tk = lex();
            cerror_errorcount = 0;
            if (tk == 0) {
                CompilerGetCString(1, buf);
                CWReportMessage(cparamblkptr->context, NULL, buf, NULL, messagetypeError, errTable);
                longjmp(errorreturn, 1);
            }
        }
    } else {
        if (!isWarning) {
            cerror_lasterrorline = lines;
            cerror_errorcount = 0;
        }
        if (copts.warningerrors) {
            isWarning = FALSE;
        }

        if (cerror_token) {
            token = cerror_token;
        } else if (cerror_locktoken) {
            token = cerror_locktoken;
        } else {
            token = NULL;
        }
        if ((SInt32)token == -1) {
            ref = NULL;
#if MWCC_PS2_SHARED
            buf[0] = 0; // b210 reports an empty line of context
#endif
        } else {
            CPrep_GetTokenContext(
                token,
                &tokenfile,
                &myref.selectionoffset,
                &tokensize,
                &myref.linenumber,
                buf,
                &myref.tokenoffset,
                &myref.tokenlength,
                cerror_synchdata,
                &cerror_synchoffset
            );
            myref.selectionlength = tokensize;
            myref.sourcefile = tokenfile->textfile;
            ref = &myref;
        }
        messagetype = isWarning ? messagetypeWarning : messagetypeError;
        if (!isWarning) {
            fatalerrors = anyerrors = TRUE;
        }
#if MWCCPSP
        if (CWReportMessage(cparamblkptr->context, ref, str, buf, messagetype, errTable) !=
                cwNoErr &&
            errTable != 10100) {
            longjmp(errorreturn, 1);
        }
#else
        if (CWReportMessage(cparamblkptr->context, ref, str, buf, messagetype, errTable) !=
            cwNoErr) {
            longjmp(errorreturn, 1);
        }
#endif
    }

    cerror_token = NULL;
}
#endif

static void CError_BufferAppendTemplateStack(CErrorBuffer* eb) {
    TemplStack* stack[64];
    TemplStack* scan;
    int index;
    int indent;
    int count;
#if MWCC_OLD
    int b69_dead;
    int b69_dead2;
#endif

    scan = ctempl_curinstance;
#if MWCC_OLD
    for (b69_dead = count = 0; scan && count < 64; b69_dead2 = count++) {
#else
    for (count = 0; scan && count < 64; count++) {
#endif
        stack[count] = scan;
        scan = scan->next;
    }

    for (index = count - 1; index >= 0; index--) {
        CError_BufferAppendChar(eb, '\n');
        for (indent = index; indent < count; indent++) {
            CError_BufferAppendChar(eb, ' ');
        }
#if MWCC_PS2_SHARED
        if (stack[index]->is_poi) {
            CError_BufferAppendString(eb, "(point of instantiation: '");
        } else {
            CError_BufferAppendString(eb, "(instantiating: '");
        }
#elif MWCCPSP
        CError_BufferAppendString(
            eb, stack[index]->is_poi ? "(point of instantiation: '" : "(instantiating: '"
        );
#else
    CError_BufferAppendString(eb, "(instantiating: '");
#endif
        if (stack[index]->is_func) {
            CError_AppendObjectName(eb, stack[index]->u.func);
        } else {
            CError_BufferAppendType(eb, (Type*)stack[index]->u.theclass, 0);
        }
        CError_BufferAppendString(eb, "')");
    }

// b210 and b219 leave the buffer unterminated (the byte after it is 0 in the originals, and
// b210's caller's stack buffer happens to hold a 0 there under wibo); the natives terminate it
// (b137, 0x44C130, does not: its caller appends the #include chain after it)
#if (PSP_BEFORE(PSP_SHARED_FIRST) || MWCC_OLD) && !MWCC_ARM
    CError_BufferTerminate(eb);
#elif MWCC_PS2_SHARED && MWCCPSP_NATIVE && !MWCC_ARM
    // a terminator that leaves the buffer open: CError_ErrorMessageVA appends the #include chain
    // after it (CError_BufferTerminate's remaining = 0 would put that past the end)
    if (!eb->remaining) {
        CError_BufferGrow(eb, 1);
    }
    *eb->end = 0;
#endif
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (124)
#endif
#if MWCCPSP
extern char* func_0043FFC0(void); // CPrep: the #include chain, or NULL at top level
#endif
#if MWCCPSP

#undef CError_PS2_SHIFT
#define CError_PS2_SHIFT 124 // mwccps2: its assert is at line 0x512
#endif
#undef CError_PSP_SHIFT
#define CError_PSP_SHIFT 124 // b219 asserts
#if MWCC_ARM
extern char* lexer_include_chain(Boolean all, Boolean macros);

// 0x44AD40: throw(type, ...)
static void CError_BufferAppendExceptSpec(CErrorBuffer* eb, ExceptSpecList* list) {
    if (list) {
        CError_BufferAppendString(eb, "throw(");
        if (list->type) {
            for (;;) {
                CError_BufferAppendType(eb, list->type, list->qual);
                if (!(list = list->next)) {
                    break;
                }
                CError_BufferAppendString(eb, ", ");
            }
        }
        CError_BufferAppendString(eb, ")");
    }
}

// 0x44C210: the message table's formatter: format's arguments (%e %f %i %n %o %t %u %x) in buf,
// the instantiations and the #include chain after them (format NULL: nothing)
char* b137_func_0044C210(char* buf, SInt32 size, const char* format, va_list list) {
    CErrorBuffer eb;
    char tmp[256];
    char path[260];
    const char* p;
    Type* type;
    UInt32 qual;
    char* stack;

    if (!format) {
        return NULL;
    }
    CError_BufferInit(&eb, buf, size);
    p = format;
    while (*p) {
        if (*p != '%') {
            CError_BufferAppendChar(&eb, *(p++));
            continue;
        }
        switch (p[1]) {
            case '%':
                CError_BufferAppendChar(&eb, '%');
                break;
            case 'e':
                CError_BufferAppendExceptSpec(&eb, va_arg(list, ExceptSpecList*));
                break;
            case 'f':
                COS_FileGetPathName(path, va_arg(list, const COSFileSpec*), NULL);
                CError_BufferAppendString(&eb, path);
                break;
            case 'i':
                sprintf(tmp, "%ld", va_arg(list, SInt32));
                CError_BufferAppendString(&eb, tmp);
                break;
            case 'n':
                MWUnmangle(va_arg(list, const char*), tmp, sizeof(tmp));
                CError_BufferAppendString(&eb, tmp);
                break;
            case 'o':
                CError_AppendObjectName(&eb, va_arg(list, Object*));
                break;
            case 't':
                type = va_arg(list, Type*);
                qual = va_arg(list, UInt32);
                CError_BufferAppendType(&eb, type, qual);
                break;
            case 'u':
                CError_BufferAppendString(&eb, va_arg(list, const char*));
                break;
            case 'x':
                sprintf(tmp, "%x", va_arg(list, UInt32));
                CError_BufferAppendString(&eb, tmp);
                break;
            default:
                CError_Internal("CError.c", 1839);
                goto done;
        }
        p += 2;
    }
done:
    CError_BufferAppendTemplateStack(&eb);
    if (copts.show_error_filestack && (stack = lexer_include_chain(FALSE, TRUE))) {
        CError_BufferAppendString(&eb, "\n(included from:\n");
        CError_BufferAppendString(&eb, stack);
        CError_BufferAppendChar(&eb, ')');
    }
    CError_BufferTerminate(&eb);
    return eb.start;
}

// 0x44C4F0
void CError_ErrorMessageVA(
    int code, const char* format, va_list list, Boolean isTerminal, Boolean isWarning
) {
    char buf[256];

    CError_ErrorMessage(
        code, b137_func_0044C210(buf, sizeof(buf), format, list), isTerminal, isWarning
    );
}
#else
void CError_ErrorMessageVA(
    int code, const char* format, va_list list, Boolean isTerminal, Boolean isWarning
) {
    CErrorBuffer eb;
    char buf[256];
    char unmangleBuf[256];
#if MWCC_PS2_SHARED
    char pathBuf[260]; // mwccps2 b210: MAX_PATH (the frame is 0xFC bytes smaller)
#elif MWCCPSP
    char pathBuf[512];
#endif
    SInt32 moddate;
    Type* type;
    UInt32 qual;
    const char* p;
#if MWCCPSP
    CWFileSpec* spec;
#else
    FSSpec* spec;
#endif
    HashNameNode* file;
    CError_BufferInit(&eb, buf, sizeof(buf));

    p = format;
    do {
        switch (p[0]) {
            case 0:
                break;
            case '%':
                switch (p[1]) {
                    case 'n':
                        MWUnmangle(va_arg(list, const char*), unmangleBuf, sizeof(unmangleBuf));
                        CError_BufferAppendString(&eb, unmangleBuf);
                        p += 2;
                        continue;
                    case 'u':
                        CError_BufferAppendString(&eb, va_arg(list, const char*));
                        p += 2;
                        continue;
                    case 'o':
                        CError_AppendObjectName(&eb, va_arg(list, Object*));
                        p += 2;
                        continue;
#if !MWCCPSP // 3.0.1 has no %m
                    case 'm':
                        CError_AppendMethodName(&eb, va_arg(list, ObjCMethod*));
                        p += 2;
                        continue;
#endif
                    case 't':
                        type = va_arg(list, Type*);
                        qual = va_arg(list, UInt32);
                        CError_BufferAppendType(&eb, type, qual);
                        p += 2;
                        continue;
                    case '%':
                        CError_BufferAppendChar(&eb, '%');
                        p += 2;
                        continue;
                    case 'i':
                        sprintf(unmangleBuf, "%ld", va_arg(list, SInt32));
                        CError_BufferAppendString(&eb, unmangleBuf);
                        p += 2;
                        continue;
                    case 'f':
#if MWCCPSP
                        spec = va_arg(list, CWFileSpec*);
#else
                        spec = va_arg(list, FSSpec*);
#endif
#if MWCCPSP
                        COS_FileGetPathName(pathBuf, (const COSFileSpec*)spec, NULL);
                        CError_BufferAppendString(&eb, pathBuf);
#else
                        file = CTool_GetPathName(spec, &moddate);
                        CError_BufferAppendString(&eb, file->name);
#endif
                        p += 2;
                        continue;
                    default:
                        CError_FATAL(1174);
                }
                break;
            default:
                CError_BufferAppendChar(&eb, *(p++));
                continue;
        }
        break;
    } while (1);

    CError_BufferAppendTemplateStack(&eb);
#if MWCCPSP
    if (copts.show_error_filestack) {
        const char* stack = func_0043FFC0();
        if (stack) {
            CError_BufferAppendString(&eb, "\n(included from:\n");
            CError_BufferAppendString(&eb, stack);
            CError_BufferAppendChar(&eb, ')');
        }
    }
    CError_BufferTerminate(&eb);
#endif
    CError_ErrorMessage(code, eb.start, isTerminal, isWarning);
}
#endif
#undef CError_PSP_SHIFT
#define CError_PSP_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCCPSP
#undef CError_PS2_SHIFT
#define CError_PS2_SHIFT 0
#endif

static void CError_VAErrorMessage(int code, va_list list, Boolean isTerminal, Boolean isWarning) {
    char buf[256];

    CError_GetErrorString(buf, code);
#if MWCCPSP
    CError_ErrorMessageVA(code + CError_MSG_BASE, buf, list, isTerminal, isWarning);
#else
#if MWCC_OLD
    CError_ErrorMessageVA(code + CError_MSG_BASE, buf, list, isTerminal, isWarning);
#else
    CError_ErrorMessageVA(code + 10000, buf, list, isTerminal, isWarning);
#endif
#endif
}

void CError_Error(int code, ...) {
    va_list va;

    if (trychain) {
        longjmp(trychain->jmpbuf, 1);
    }

    va_start(va, code);
    CError_VAErrorMessage(code, va, FALSE, FALSE);
    va_end(va);

    if (in_assembler && !preprocessing_only) {
        AssemblerError();
    }
}

void CError_ErrorTerm(short code) {
    CError_GetErrorString(string, code);
#if MWCCPSP
    CError_ErrorMessage(code + CError_MSG_BASE, string, FALSE, FALSE);
#else
#if MWCC_OLD
    CError_ErrorMessage(code + CError_MSG_BASE, string, FALSE, FALSE);
#else
    CError_ErrorMessage(code + 10000, string, FALSE, FALSE);
#endif
#endif
    longjmp(errorreturn, 1);
}

void CError_ErrorSkip(int code, ...) {
    va_list va;

    if (trychain) {
        longjmp(trychain->jmpbuf, 1);
    }

    va_start(va, code);
    CError_VAErrorMessage(code, va, FALSE, FALSE);
    va_end(va);

    if (tk != ';' && tk != ')' && tk != '}' && tk != ',' && tk != ']') {
        tk = lex();
    }
}

#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (147)
#endif
#if MWCCPSP
void CError_ErrorFuncCall(
    short code, NameSpaceObjectList* args, ENode* objexpr, ENodeList* argNodes
) {
#else
void CError_ErrorFuncCall(short code, NameSpaceObjectList* args, ENodeList* argNodes) {
#endif
    CErrorBuffer eb;
    char buf[256];
    char* p;
    ENodeList* argscan;

    if (trychain) {
        longjmp(trychain->jmpbuf, 1);
    }

    CError_GetErrorString(string, code);
    CError_BufferInit(&eb, buf, sizeof(buf));
#if PS2_BEFORE(119) && !defined(__MWERKS__)
    // the message is never terminated (CError_BufferAppendTemplateStack): the stack of the
    // original past it was zero in every case seen
    memset(buf, 0, sizeof(buf));
#endif

    while (args && args->object->otype != OT_OBJECT) {
        args = args->next;
    }
    CError_ASSERT(1268, args);

    p = string;
    do {
        switch (*p) {
            case 0:
                goto exit_main_loop;
            case '*':
                if (OBJECT(args->object)->type->type == TYPEFUNC) {
                    CError_AppendUnqualFunctionName(
                        &eb,
                        OBJECT(args->object)->nspace,
                        OBJECT(args->object)->name,
                        TYPE_FUNC(OBJECT(args->object)->type)
                    );
                    if (TYPE_FUNC(OBJECT(args->object)->type)->flags & FUNC_METHOD) {
                        if (TYPE_FUNC(OBJECT(args->object)->type)->flags & FUNC_IS_CTOR) {
                            if (TYPE_METHOD(OBJECT(args->object)->type)->theclass->flags &
                                CLASS_HAS_VBASES) {
                                if (argNodes) {
                                    argNodes = argNodes->next;
                                }
                            }
                        }
                    }
                } else {
                    CError_BufferAppendString(&eb, OBJECT(args->object)->name->name);
                }
                CError_BufferAppendChar(&eb, '(');
                argscan = argNodes;
                while (argscan) {
#if MWCCPSP
                    if (copts.cplusplus && CExpr_IsLValue(argscan->node)) {
                        CError_BufferAppendString(&eb, "{lval} ");
                    }
#endif
                    CError_BufferAppendType(
#if MWCC_ARM
                        &eb, argscan->node->rtype, ENODE_QUALS(argscan->node)
#else
                        &eb, argscan->node->rtype, argscan->node->flags & ENODE_FLAG_QUALS
#endif
                    );
                    if ((argscan = argscan->next)) {
                        CError_BufferAppendString(&eb, ", ");
                    } else {
                        break;
                    }
                }
                CError_BufferAppendChar(&eb, ')');
                break;
            default:
                CError_BufferAppendChar(&eb, *p);
        }
        p++;
    } while (1);

exit_main_loop:
    while (args) {
        if (args->object->otype == OT_OBJECT) {
            CError_BufferAppendChar(&eb, '\n');
            CError_BufferAppendChar(&eb, '\'');
            CError_AppendObjectName(&eb, (Object*)args->object);
            CError_BufferAppendChar(&eb, '\'');
#if MWCCPSP
            if (IS_TYPE_FUNC(OBJECT(args->object)->type) &&
                (TYPE_FUNC(OBJECT(args->object)->type)->flags & FUNC_METHOD) &&
                !(TYPE_FUNC(OBJECT(args->object)->type)->flags & (FUNC_IS_CTOR | FUNC_IS_DTOR))) {
                CError_BufferAppendString(
                    &eb,
                    TYPE_METHOD(OBJECT(args->object)->type)->is_static ? " (static)"
                                                                       : " (non-static)"
                );
            }
#endif
        }
        args = args->next;
    }

    CError_BufferAppendTemplateStack(&eb);
#if MWCCPSP
    CError_ErrorMessage(CError_MSG_BASE + code, eb.start, FALSE, FALSE);
#else
#if MWCC_OLD
    CError_ErrorMessage(CError_MSG_BASE + code, eb.start, FALSE, FALSE);
#else
    CError_ErrorMessage(10000 + code, eb.start, FALSE, FALSE);
#endif
#endif
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif

#if MWCCPSP
// 0x44FF40
void CError_OverloadedFunctionError2(
    Object* obj, ObjectList* olst, ENode* objexpr, ENodeList* argNodes
) {
#else
void CError_OverloadedFunctionError2(Object* obj, ObjectList* olst, ENodeList* argNodes) {
#endif
    NameSpaceObjectList first;
    NameSpaceObjectList* current;

    first.object = (ObjBase*)obj;
    current = &first;
    while (olst) {
        current->next = lalloc(sizeof(NameSpaceObjectList));
        current = current->next;
        current->object = (ObjBase*)olst->object;
        olst = olst->next;
    }
    current->next = NULL;

#if MWCCPSP
    CError_ErrorFuncCall(ERR_FUNCTION_CALL_AMBIGUOUS, &first, objexpr, argNodes);
#else
    CError_ErrorFuncCall(ERR_FUNCTION_CALL_AMBIGUOUS, &first, argNodes);
#endif
}

void CError_OverloadedFunctionError(Object* obj, ObjectList* olst) {
    CErrorBuffer eb;
    char buf[256];

    if (trychain) {
        longjmp(trychain->jmpbuf, 1);
    }

    CError_GetErrorString(string, ERR_AMBIGUOUS_ACCESS_OVERLOADED_FUNCTION);
    CError_BufferInit(&eb, buf, sizeof(buf));
    CError_BufferAppendString(&eb, string);

    if (obj) {
        CError_BufferAppendChar(&eb, '\n');
        CError_BufferAppendChar(&eb, '\'');
        CError_AppendObjectName(&eb, obj);
        CError_BufferAppendChar(&eb, '\'');
    }
    while (olst) {
        CError_BufferAppendChar(&eb, '\n');
        CError_BufferAppendChar(&eb, '\'');
        CError_AppendObjectName(&eb, olst->object);
        CError_BufferAppendChar(&eb, '\'');
        olst = olst->next;
    }
    CError_BufferAppendTemplateStack(&eb);
    CError_ErrorMessage(10199, eb.start, FALSE, FALSE);
}

void CError_AbstractClassError(TypeClass* tclass) {
    Object* result = CClass_CheckPures(tclass);
    if (!result) {
        CError_Error(ERR_ILLEGAL_USE_ABSTRACT_CLASS_TYPE, tclass, 0);
    } else {
        CError_Error(ERR_ILLEGAL_USE_ABSTRACT_CLASS, result);
    }
}

void CError_Warning(int code, ...) {
    va_list va;
#if OLD_IS(OLD_233) // 2.3.3 (0x45B6F0) has no supress_warnings
    if (trychain) {
#else
    if (trychain || copts.supress_warnings) {
#endif
        return;
    }

    va_start(va, code);
    CError_VAErrorMessage(code, va, FALSE, TRUE);
    va_end(va);
}

void CError_BreakPoint(const char* a, const char* b) {
    if (!a || !strcmp(a, b)) {
        CError_BreakPointcount++;
    }
}

#if !MWCCPSP
void CError_Internal(char* filename, int line) {
    char format[128];
    CompilerGetCString(5, format);
    sprintf(string, format, filename, line);
    CError_ErrorMessage(10001, string, TRUE, FALSE);
    longjmp(errorreturn, 1);
    CError_BreakPoint(NULL, NULL);
}
#endif

void CError_ExpressionTooComplex(void) {
    CompilerGetCString(6, string);
    CError_ErrorMessage(10002, string, TRUE, FALSE);
    longjmp(errorreturn, 1);
}

void CError_NoMem(void) {
    cprep_nomem_exit = TRUE;
    longjmp(errorreturn, 1);
}

void CError_UserBreak(void) {
    CompilerGetCString(8, string);
#if MWCCPSP
    // 3.0.1 drops the preprocessor output and the object data
    if (cparamblkptr->preprocess && pplist.data) {
        FreeGList(&pplist);
    }
    cparamblkptr->object.objectdata = NULL;
#endif
    longjmp(errorreturn, 1);
}

void CError_CannotOpen(void) {
    CompilerGetCString(9, string);
    CWReportMessage(cparamblkptr->context, NULL, string, NULL, messagetypeError, 0);
    longjmp(errorreturn, 1);
}

void CError_QualifierCheck(UInt32 qual) {
    if (qual) {
        Boolean anything = FALSE;

        if (qual & Q_CONST) {
            CError_Error(ERR_ILLEGAL_USE, "const");
            anything = TRUE;
        }
        if (qual & Q_VOLATILE) {
            CError_Error(ERR_ILLEGAL_USE, "volatile");
            anything = TRUE;
        }
        if (qual & Q_RESTRICT) {
            CError_Error(ERR_ILLEGAL_USE, "restrict");
            anything = TRUE;
        }
        if (qual & Q_ASM) {
            CError_Error(ERR_ILLEGAL_USE, "asm");
            anything = TRUE;
        }
        if (qual & Q_PASCAL) {
            CError_Error(ERR_ILLEGAL_USE, "pascal");
            anything = TRUE;
        }
        if (qual & Q_INLINE) {
            CError_Error(ERR_ILLEGAL_USE, "inline");
            anything = TRUE;
        }
        if (qual & Q_REFERENCE) {
            CError_Error(ERR_ILLEGAL_USE, "& reference type");
            anything = TRUE;
        }
        if (qual & Q_EXPLICIT) {
            CError_Error(ERR_ILLEGAL_USE, "explicit");
            anything = TRUE;
        }
        if (qual & Q_MUTABLE) {
            CError_Error(ERR_ILLEGAL_USE, "mutable");
            anything = TRUE;
        }
        if (qual & Q_VIRTUAL) {
            CError_Error(ERR_ILLEGAL_USE, "virtual");
            anything = TRUE;
        }
#if !MWCCPSP
        if (qual & Q_FRIEND) {
            CError_Error(ERR_ILLEGAL_USE, "friend");
            anything = TRUE;
        }
#endif
        if (qual & Q_IN) {
            CError_Error(ERR_ILLEGAL_USE, "in");
            anything = TRUE;
        }
        if (qual & Q_OUT) {
            CError_Error(ERR_ILLEGAL_USE, "out");
            anything = TRUE;
        }
        if (qual & Q_INOUT) {
            CError_Error(ERR_ILLEGAL_USE, "inout");
            anything = TRUE;
        }
        if (qual & Q_BYCOPY) {
            CError_Error(ERR_ILLEGAL_USE, "bycopy");
            anything = TRUE;
        }
        if (qual & Q_BYREF) {
            CError_Error(ERR_ILLEGAL_USE, "byref");
            anything = TRUE;
        }
        if (qual & Q_ONEWAY) {
            CError_Error(ERR_ILLEGAL_USE, "oneway");
            anything = TRUE;
        }
        if (qual & Q_INTERRUPT) {
            CError_Error(ERR_ILLEGAL_USE, "__declspec(interrupt)");
            anything = TRUE;
        }
        if (qual & Q_ALIGNED_MASK) {
            CError_Error(ERR_ILLEGAL_USE, "__attribute__((aligned(?)))");
            anything = TRUE;
        }

        if (!anything) {
            CError_Error(ERR_ILLEGAL_TYPE_QUALIFIERS);
        }
    }
}

#pragma pack(2)
