// mwccarm b137: the front end's standard library functions (CLibrary.c, 0x490BE0 .. 0x49153F).
// A function declared extern "C" with a table entry's prototype, inside one of the entry's
// headers, is a library function: its type gets 0x1000000 (ExpandIR3.c inlines memset, memcpy
// and strcpy; BackEndMacros.c folds calls) and the entry's side-effect flags.
#include "compiler/mwcc_core.h"
#include "compiler/common.h"
#include "compiler/CABI.h"
#include "compiler/CDecl.h"
#include "compiler/CError.h"
#include "compiler/CFunc.h"
#include "compiler/CMachine.h"
#include "compiler/CParser.h"
#include "compiler/CScope.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"
#include "compiler/scopes.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include <stdlib.h>
#include <string.h>

struct CPrepPragma;
struct PrepFile;

extern int COS_stricmp(const char* a, const char* b);
extern struct PrepFile* lexer_find_open_file(const char* name); // CPrepLexer.c (0x4D5550)
extern Boolean CScope_IsStdNameSpace(NameSpace* nspace);

#define FUNC_LIBRARY 0x1000000

// 0x5E3008: a library function: its name, its prototype (CLibrary_ParseType's letters), the
// headers that declare it (comma separated) and the TypeFunc +0x1C flags it gets
typedef struct CLibraryFunc {
    const char* name;
    const char* proto;
    const char* headers;
    UInt16 flags;
} CLibraryFunc;

static CLibraryFunc clibrary_funcs[] = {
    {"abort", "V(V)", "stdlib.h,cstdlib", 0x20},
    {"abs", "I(I)", "stdlib.h,cstdlib", 0x3},
    {"acos", "D(D)", "math.h,cmath", 0xF},
    {"acosf", "F(F)", "math.h,cmath", 0xF},
    {"acosh", "D(D)", "math.h,cmath", 0xF},
    {"acoshf", "F(F)", "math.h,cmath", 0xF},
    {"acoshl", "lD(lD)", "math.h,cmath", 0xF},
    {"acosl", "lD(lD)", "math.h,cmath", 0xF},
    {"asin", "D(D)", "math.h,cmath", 0xF},
    {"asinf", "F(F)", "math.h,cmath", 0xF},
    {"asinh", "D(D)", "math.h,cmath", 0xF},
    {"asinhf", "F(F)", "math.h,cmath", 0xF},
    {"asinhl", "lD(lD)", "math.h,cmath", 0xF},
    {"asinl", "lD(lD)", "math.h,cmath", 0xF},
    {"atan", "D(D)", "math.h,cmath", 0xF},
    {"atan2", "D(D,D)", "math.h,cmath", 0xF},
    {"atan2f", "F(F,F)", "math.h,cmath", 0xF},
    {"atan2l", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"atanf", "F(F)", "math.h,cmath", 0xF},
    {"atanh", "D(D)", "math.h,cmath", 0xF},
    {"atanhf", "F(F)", "math.h,cmath", 0xF},
    {"atanhl", "lD(lD)", "math.h,cmath", 0xF},
    {"atanl", "lD(lD)", "math.h,cmath", 0xF},
    {"cbrt", "D(D)", "math.h,cmath", 0xF},
    {"cbrtf", "F(F)", "math.h,cmath", 0xF},
    {"cbrtl", "lD(lD)", "math.h,cmath", 0xF},
    {"ceil", "D(D)", "math.h,cmath", 0xF},
    {"ceilf", "F(F)", "math.h,cmath", 0xF},
    {"ceill", "lD(lD)", "math.h,cmath", 0xF},
    {"copysign", "D(D,D)", "math.h,cmath", 0xF},
    {"copysignf", "F(F,F)", "math.h,cmath", 0xF},
    {"copysignl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"cos", "D(D)", "math.h,cmath", 0xF},
    {"cosf", "F(F)", "math.h,cmath", 0xF},
    {"cosh", "D(D)", "math.h,cmath", 0xF},
    {"coshf", "F(F)", "math.h,cmath", 0xF},
    {"coshl", "lD(lD)", "math.h,cmath", 0xF},
    {"cosl", "lD(lD)", "math.h,cmath", 0xF},
    {"erf", "D(D)", "math.h,cmath", 0xF},
    {"erfc", "D(D)", "math.h,cmath", 0xF},
    {"erfcf", "F(F)", "math.h,cmath", 0xF},
    {"erfcl", "lD(lD)", "math.h,cmath", 0xF},
    {"erff", "F(F)", "math.h,cmath", 0xF},
    {"erfl", "lD(lD)", "math.h,cmath", 0xF},
    {"exp", "D(D)", "math.h,cmath", 0xF},
    {"exp2", "D(D)", "math.h,cmath", 0xF},
    {"exp2f", "F(F)", "math.h,cmath", 0xF},
    {"exp2l", "lD(lD)", "math.h,cmath", 0xF},
    {"expf", "F(F)", "math.h,cmath", 0xF},
    {"expl", "lD(lD)", "math.h,cmath", 0xF},
    {"expm1", "D(D)", "math.h,cmath", 0xF},
    {"expm1f", "F(F)", "math.h,cmath", 0xF},
    {"expm1l", "lD(lD)", "math.h,cmath", 0xF},
    {"fabs", "D(D)", "math.h,cmath", 0xB},
    {"fabsf", "F(F)", "math.h,cmath", 0xB},
    {"fabsl", "lD(lD)", "math.h,cmath", 0xB},
    {"fdim", "D(D,D)", "math.h,cmath", 0xF},
    {"fdimf", "F(F,F)", "math.h,cmath", 0xF},
    {"fdiml", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"floor", "D(D)", "math.h,cmath", 0xF},
    {"floorf", "F(F)", "math.h,cmath", 0xF},
    {"floorl", "lD(lD)", "math.h,cmath", 0xF},
    {"fma", "D(D,D,D)", "math.h,cmath", 0xF},
    {"fmaf", "F(F,F,F)", "math.h,cmath", 0xF},
    {"fmal", "lD(lD,lD,lD)", "math.h,cmath", 0xF},
    {"fmax", "D(D,D)", "math.h,cmath", 0xF},
    {"fmaxf", "F(F,F)", "math.h,cmath", 0xF},
    {"fmaxl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"fmin", "D(D,D)", "math.h,cmath", 0xF},
    {"fminf", "F(F,F)", "math.h,cmath", 0xF},
    {"fminl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"fmod", "D(D,D)", "math.h,cmath", 0xF},
    {"fmodf", "F(F,F)", "math.h,cmath", 0xF},
    {"fmodl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"frexp", "D(D,I*)", "math.h,cmath", 0xC},
    {"frexpf", "F(F,I*)", "math.h,cmath", 0xC},
    {"frexpl", "lD(lD,I*)", "math.h,cmath", 0xC},
    {"hypot", "D(D,D)", "math.h,cmath", 0xF},
    {"hypotf", "F(F,F)", "math.h,cmath", 0xF},
    {"hypotl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"ilogb", "I(D)", "math.h,cmath", 0xF},
    {"ilogbf", "I(F)", "math.h,cmath", 0xF},
    {"ilogbl", "I(lD)", "math.h,cmath", 0xF},
    {"ldexp", "D(D,I)", "math.h,cmath", 0xF},
    {"ldexpf", "F(F,I)", "math.h,cmath", 0xF},
    {"ldexpl", "lD(lD,I)", "math.h,cmath", 0xF},
    {"lgamma", "D(D)", "math.h,cmath", 0xF},
    {"lgammaf", "F(F)", "math.h,cmath", 0xF},
    {"lgammal", "lD(lD)", "math.h,cmath", 0xF},
    {"llrint", "lL(D)", "math.h,cmath", 0xF},
    {"llrintf", "lL(F)", "math.h,cmath", 0xF},
    {"llrintl", "lL(lD)", "math.h,cmath", 0xF},
    {"llround", "lL(D)", "math.h,cmath", 0xF},
    {"llroundf", "lL(F)", "math.h,cmath", 0xF},
    {"llroundl", "lL(lD)", "math.h,cmath", 0xF},
    {"log", "D(D)", "math.h,cmath", 0xF},
    {"log10", "D(D)", "math.h,cmath", 0xF},
    {"log10f", "F(F)", "math.h,cmath", 0xF},
    {"log10l", "lD(lD)", "math.h,cmath", 0xF},
    {"log1p", "D(D)", "math.h,cmath", 0xF},
    {"log1pf", "F(F)", "math.h,cmath", 0xF},
    {"log1pl", "lD(lD)", "math.h,cmath", 0xF},
    {"log2", "D(D)", "math.h,cmath", 0xF},
    {"log2f", "F(F)", "math.h,cmath", 0xF},
    {"log2l", "lD(lD)", "math.h,cmath", 0xF},
    {"logb", "D(D)", "math.h,cmath", 0xF},
    {"logbf", "F(F)", "math.h,cmath", 0xF},
    {"logbl", "lD(lD)", "math.h,cmath", 0xF},
    {"logf", "F(F)", "math.h,cmath", 0xF},
    {"logl", "lD(lD)", "math.h,cmath", 0xF},
    {"lrint", "L(D)", "math.h,cmath", 0xF},
    {"lrintf", "L(F)", "math.h,cmath", 0xF},
    {"lrintl", "L(lD)", "math.h,cmath", 0xF},
    {"lround", "L(D)", "math.h,cmath", 0xF},
    {"lroundf", "L(F)", "math.h,cmath", 0xF},
    {"lroundl", "L(lD)", "math.h,cmath", 0xF},
    {"modf", "D(D,D*)", "math.h,cmath", 0xC},
    {"modff", "F(F,F*)", "math.h,cmath", 0xC},
    {"modfl", "lD(lD,lD*)", "math.h,cmath", 0xC},
    {"nan", "D(Cc*)", "math.h,cmath", 0xD},
    {"nanf", "F(Cc*)", "math.h,cmath", 0xD},
    {"nanl", "lD(Cc*)", "math.h,cmath", 0xD},
    {"nearbyint", "D(D)", "math.h,cmath", 0xF},
    {"nearbyintf", "F(F)", "math.h,cmath", 0xF},
    {"nearbyintl", "lD(lD)", "math.h,cmath", 0xF},
    {"nextafter", "D(D,D)", "math.h,cmath", 0xF},
    {"nextafterf", "F(F,F)", "math.h,cmath", 0xF},
    {"nextafterl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"nexttoward", "D(D,lD)", "math.h,cmath", 0xF},
    {"nexttowardf", "F(F,lD)", "math.h,cmath", 0xF},
    {"nexttowardl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"pow", "D(D,D)", "math.h,cmath", 0xF},
    {"powf", "F(F,F)", "math.h,cmath", 0xF},
    {"powl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"remainder", "D(D,D)", "math.h,cmath", 0xF},
    {"remainderf", "F(F,F)", "math.h,cmath", 0xF},
    {"remainderl", "lD(lD,lD)", "math.h,cmath", 0xF},
    {"remquo", "D(D,D,I*)", "math.h,cmath", 0xC},
    {"remquof", "F(F,F,I*)", "math.h,cmath", 0xC},
    {"remquol", "lD(lD,lD,I*)", "math.h,cmath", 0xC},
    {"rint", "D(D)", "math.h,cmath", 0xF},
    {"rintf", "F(F)", "math.h,cmath", 0xF},
    {"rintl", "lD(lD)", "math.h,cmath", 0xF},
    {"round", "D(D)", "math.h,cmath", 0xF},
    {"roundf", "F(F)", "math.h,cmath", 0xF},
    {"roundl", "lD(lD)", "math.h,cmath", 0xF},
    {"scalbln", "D(D,L)", "math.h,cmath", 0xF},
    {"scalblnf", "F(F,L)", "math.h,cmath", 0xF},
    {"scalblnl", "lD(lD,L)", "math.h,cmath", 0xF},
    {"scalbn", "D(D,I)", "math.h,cmath", 0xF},
    {"scalbnf", "F(F,I)", "math.h,cmath", 0xF},
    {"scalbnl", "lD(lD,I)", "math.h,cmath", 0xF},
    {"sin", "D(D)", "math.h,cmath", 0xF},
    {"sinf", "F(F)", "math.h,cmath", 0xF},
    {"sinh", "D(D)", "math.h,cmath", 0xF},
    {"sinhf", "F(F)", "math.h,cmath", 0xF},
    {"sinhl", "lD(lD)", "math.h,cmath", 0xF},
    {"sinl", "lD(lD)", "math.h,cmath", 0xF},
    {"sqrt", "D(D)", "math.h,cmath", 0xF},
    {"sqrtf", "F(F)", "math.h,cmath", 0xF},
    {"sqrtl", "lD(lD)", "math.h,cmath", 0xF},
    {"tan", "D(D)", "math.h,cmath", 0xF},
    {"tanf", "F(F)", "math.h,cmath", 0xF},
    {"tanh", "D(D)", "math.h,cmath", 0xF},
    {"tanhf", "F(F)", "math.h,cmath", 0xF},
    {"tanhl", "lD(lD)", "math.h,cmath", 0xF},
    {"tanl", "lD(lD)", "math.h,cmath", 0xF},
    {"tgamma", "D(D)", "math.h,cmath", 0xF},
    {"tgammaf", "F(F)", "math.h,cmath", 0xF},
    {"tgammal", "lD(lD)", "math.h,cmath", 0xF},
    {"trunc", "D(D)", "math.h,cmath", 0xF},
    {"truncf", "F(F)", "math.h,cmath", 0xF},
    {"truncl", "lD(lD)", "math.h,cmath", 0xF},
    {"isdigit", "I(I)", "ctype.h,cctype", 0x1},
    {"isxdigit", "I(I)", "ctype.h,cctype", 0x1},
    {"isalnum", "I(I)", "ctype.h,cctype", 0x1},
    {"isalpha", "I(I)", "ctype.h,cctype", 0x1},
    {"iscntrl", "I(I)", "ctype.h,cctype", 0x1},
    {"isgraph", "I(I)", "ctype.h,cctype", 0x1},
    {"islower", "I(I)", "ctype.h,cctype", 0x1},
    {"isprint", "I(I)", "ctype.h,cctype", 0x1},
    {"ispunct", "I(I)", "ctype.h,cctype", 0x1},
    {"isspace", "I(I)", "ctype.h,cctype", 0x1},
    {"isupper", "I(I)", "ctype.h,cctype", 0x1},
    {"tolower", "I(I)", "ctype.h,cctype", 0x1},
    {"toupper", "I(I)", "ctype.h,cctype", 0x1},
    {"feclearexcept", "V(I)", "fenv.h", 0x19},
    {"fegetround", "I(V)", "fenv.h", 0x9},
    {"feraiseexcept", "V(I)", "fenv.h", 0x19},
    {"fesetenv", "V('fenv_t'c*)", "fenv.h", 0x11},
    {"fesetexceptflag", "V('fexcept_t'c*,I)", "fenv.h", 0x19},
    {"fesetround", "I(I)", "fenv.h", 0x19},
    {"fetestexcept", "I(I)", "fenv.h", 0x9},
    {"feupdateenv", "V('fenv_t'c*)", "fenv.h", 0x11},
    {"fegetenv", "V('fenv_t'*)", "fenv.h", 0x8},
    {"fegetexceptflag", "V('fexcept_t'*,I)", "fenv.h", 0x8},
    {"feholdexcept", "I('fenv_t'*)", "fenv.h", 0x18},
    {"strtoimax", "'intmax_t'(Cc*,C**,I)", "inttypes.h,cinttypes", 0x4},
    {"strtoumax", "'uintmax_t'(Cc*,C**,I)", "inttypes.h,cinttypes", 0x4},
    {"wcstoimax", "'intmax_t'(Wc*,W**,I)", "inttypes.h,cinttypes", 0x4},
    {"wcstoumax", "'uintmax_t'(Wc*,W**,I)", "inttypes.h,cinttypes", 0x4},
    {"localeconv", "'lconv'*(V)", "locale.h,clocale", 0x0},
    {"setlocale", "C*(I,Cc*)", "locale.h,clocale", 0x0},
    {"setjmp", "I(A)", "setjmp.h,csetjmp", 0x40},
    {"longjmp", "V(A,I)", "setjmp.h,csetjmp", 0x60},
    {"raise", "II", "signal.h,csignal", 0x0},
    {"signal", "(V(I))*(I,(V(I))*)", "signal.h,csignal", 0x0},
    {"va_arg", "?(?,?)", "stdarg.h,cstdarg,varargs.h", 0x0},
    {"va_copy", "?(?)", "stdarg.h,cstdarg,varargs.h", 0x0},
    {"va_end", "V(?)", "stdarg.h,cstdarg,varargs.h", 0x0},
    {"va_start", "V(?,?)", "stdarg.h,cstdarg,varargs.h", 0x0},
    {"fopen", "'FILE'*(Cc*,Cc*)", "stdio.h,cstdio", 0x4},
    {"getchar", "I(V)", "stdio.h,cstdio", 0x4},
    {"perror", "V(Cc*)", "stdio.h,cstdio", 0x4},
    {"printf", "I(Cc*,.)", "stdio.h,cstdio", 0x4},
    {"putchar", "I(I)", "stdio.h,cstdio", 0x4},
    {"puts", "I(Cc*)", "stdio.h,cstdio", 0x4},
    {"remove", "I(Cc*)", "stdio.h,cstdio", 0x4},
    {"rename", "I(Cc*,Cc*)", "stdio.h,cstdio", 0x4},
    {"tmpfile", "'FILE'*(V)", "stdio.h,cstdio", 0x4},
    {"vprintf", "I(Cc*,?)", "stdio.h,cstdio", 0x4},
    {"clearerr", "V('FILE'*)", "stdio.h,cstdio", 0x4},
    {"fclose", "I('FILE'*)", "stdio.h,cstdio", 0x4},
    {"feof", "I('FILE'*)", "stdio.h,cstdio", 0x4},
    {"ferror", "I('FILE'*)", "stdio.h,cstdio", 0x4},
    {"fflush", "I('FILE'*)", "stdio.h,cstdio", 0x4},
    {"fgetc", "I('FILE'*)", "stdio.h,cstdio", 0x4},
    {"fgetpos", "I('FILE'*,'fpos_t'*)", "stdio.h,cstdio", 0x4},
    {"fgets", "C*(C*,I,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"fprintf", "I('FILE'*,Cc*,.)", "stdio.h,cstdio", 0x4},
    {"fputc", "I(I,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"fputs", "I(Cc*,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"fread", "S(V*,S,S,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"freopen", "'FILE'*(Cc*,Cc*,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"fscanf", "I('FILE'*,Cc*,.)", "stdio.h,cstdio", 0x4},
    {"fseek", "I('FILE'*,L,I)", "stdio.h,cstdio", 0x4},
    {"fsetpos", "I('FILE'*,'fpos_t'c*)", "stdio.h,cstdio", 0x4},
    {"ftell", "L('FILE'*)", "stdio.h,cstdio", 0x4},
    {"fwrite", "S(Vc*,S,S,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"getc", "I('FILE'*)", "stdio.h,cstdio", 0x4},
    {"gets", "C*(C*)", "stdio.h,cstdio", 0x4},
    {"putc", "I(I,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"rewind", "V('FILE'*)", "stdio.h,cstdio", 0x4},
    {"scanf", "I(Cc*,.)", "stdio.h,cstdio", 0x4},
    {"setbuf", "V('FILE'*,C*)", "stdio.h,cstdio", 0x4},
    {"setvbuf", "I('FILE'*,C*,I,S)", "stdio.h,cstdio", 0x4},
    {"snprintf", "I(C*,S,Cc*,.)", "stdio.h,cstdio", 0x4},
    {"sprintf", "I(C*,Cc*,.)", "stdio.h,cstdio", 0x4},
    {"sscanf", "I(Cc*,Cc*,.)", "stdio.h,cstdio", 0x4},
    {"tmpnam", "C*(C*)", "stdio.h,cstdio", 0x4},
    {"ungetc", "I(I,'FILE'*)", "stdio.h,cstdio", 0x4},
    {"vfprintf", "I('FILE'*,Cc*,?)", "stdio.h,cstdio", 0x4},
    {"vfscanf", "I('FILE'*,Cc*,?)", "stdio.h,cstdio", 0x4},
    {"vscanf", "I(Cc*,?)", "stdio.h,cstdio", 0x4},
    {"vsnprintf", "I(C*,S,Cc*,?)", "stdio.h,cstdio", 0x4},
    {"vsprintf", "I(C*,Cc*,?)", "stdio.h,cstdio", 0x4},
    {"vsscanf", "I(Cc*,Cc*,?)", "stdio.h,cstdio", 0x4},
    {"bsearch", "V*(Vc*,Vc*,S,S,(I(Vc*,Vc*))*)", "stdlib.h,cstdlib", 0x0},
    {"qsort", "V(V*,S,S,(I(Vc*,Vc*))*)", "stdlib.h,cstdlib", 0x0},
    {"labs", "L(L)", "stdlib.h,cstdlib", 0x3},
    {"llabs", "lL(lL)", "stdlib.h,cstdlib", 0x3},
    {"atexit", "I((V(V))*)", "stdlib.h,cstdlib", 0x0},
    {"atof", "D(Cc*)", "stdlib.h,cstdlib", 0x4},
    {"atoi", "I(Cc*)", "stdlib.h,cstdlib", 0x4},
    {"atol", "L(Cc*)", "stdlib.h,cstdlib", 0x4},
    {"atoll", "lL(Cc*)", "stdlib.h,cstdlib", 0x4},
    {"calloc", "V*(S,S)", "stdlib.h,cstdlib", 0x0},
    {"div", "'div_t'(I,I)", "stdlib.h,cstdlib", 0x3},
    {"exit", "V(I)", "stdlib.h,cstdlib", 0x20},
    {"free", "V(V*)", "stdlib.h,cstdlib", 0x0},
    {"getenv", "C*(Cc*)", "stdlib.h,cstdlib", 0x0},
    {"ldiv", "'ldiv_t'(L,L)", "stdlib.h,cstdlib", 0x3},
    {"lldiv", "'lldiv_t'(lL,lL)", "stdlib.h,cstdlib", 0x3},
    {"malloc", "V*(S)", "stdlib.h,cstdlib", 0x0},
    {"mblen", "I(Cc*,S)", "stdlib.h,cstdlib", 0x1},
    {"rand", "I(V)", "stdlib.h,cstdlib", 0x0},
    {"srand", "V(+I)", "stdlib.h,cstdlib", 0x0},
    {"system", "I(Cc*)", "stdlib.h,cstdlib", 0x0},
    {"mbstowcs", "S(W*,Cc*,S)", "stdlib.h,cstdlib", 0x0},
    {"mbtowc", "I(W*,Cc*,S)", "stdlib.h,cstdlib", 0x0},
    {"realloc", "V*(V*,S)", "stdlib.h,cstdlib", 0x0},
    {"strtod", "D(Cc*,C**)", "stdlib.h,cstdlib", 0x4},
    {"strtof", "F(Cc*,C**)", "stdlib.h,cstdlib", 0x4},
    {"strtol", "L(Cc*,C**,I)", "stdlib.h,cstdlib", 0x4},
    {"strtold", "lD(Cc*,C**)", "stdlib.h,cstdlib", 0x4},
    {"strtoll", "lL(Cc*,C**,I)", "stdlib.h,cstdlib", 0x4},
    {"strtoul", "+L(Cc*,C**,I)", "stdlib.h,cstdlib", 0x4},
    {"strtoull", "+lL(Cc*,C**,I)", "stdlib.h,cstdlib", 0x4},
    {"wcstombs", "S(C*,Wc*,S)", "stdlib.h,cstdlib", 0x4},
    {"wctomb", "I(C*,W)", "stdlib.h,cstdlib", 0x4},
    {"memcmp", "I(Vc*,Vc*,S)", "string.h,cstring,memory.h", 0x1},
    {"strcmp", "I(Cc*,Cc*)", "string.h,cstring,memory.h", 0x1},
    {"strcspn", "S(Cc*,Cc*)", "string.h,cstring,memory.h", 0x1},
    {"strlen", "S(Cc*)", "string.h,cstring,memory.h", 0x1},
    {"strncmp", "I(Cc*,Cc*,S)", "string.h,cstring,memory.h", 0x1},
    {"strspn", "S(Cc*,Cc*)", "string.h,cstring,memory.h", 0x1},
    {"memchr", "V/c*(V/c*,I,S)", "string.h,cstring,memory.h", 0x1},
    {"strchr", "C/c*(C/c*,I)", "string.h,cstring,memory.h", 0x1},
    {"strcoll", "I(Cc*,Cc*)", "string.h,cstring,memory.h", 0x1},
    {"strerror", "C*(I)", "string.h,cstring,memory.h", 0x0},
    {"strpbrk", "C/c*(C/c*,Cc*)", "string.h,cstring,memory.h", 0x1},
    {"strrchr", "C/c*(C/c*,I)", "string.h,cstring,memory.h", 0x1},
    {"strstr", "C/c*(C/c*,Cc*)", "string.h,cstring,memory.h", 0x1},
    {"memcpy", "V*(V*,Vc*,S)", "string.h,cstring,memory.h", 0x0},
    {"memmove", "V*(V*,Vc*,S)", "string.h,cstring,memory.h", 0x0},
    {"memset", "V*(V*,I,S)", "string.h,cstring,memory.h", 0x0},
    {"strcat", "C*(C*,Cc*)", "string.h,cstring,memory.h", 0x0},
    {"strcpy", "C*(C*,Cc*)", "string.h,cstring,memory.h", 0x0},
    {"strncat", "C*(C*,Cc*,S)", "string.h,cstring,memory.h", 0x0},
    {"strncpy", "C*(C*,Cc*,S)", "string.h,cstring,memory.h", 0x0},
    {"strtok", "C*(C*,Cc*)", "string.h,cstring,memory.h", 0x0},
    {"strxfrm", "S(C*,Cc*,S)", "string.h,cstring,memory.h", 0x0},
    {"asctime", "C*('tm'c*)", "time.h,ctime", 0x0},
    {"clock", "'clock_t'(V)", "time.h,ctime", 0x0},
    {"ctime", "C*('time_t'c*)", "time.h,ctime", 0x0},
    {"difftime", "D('time_t','time_t')", "time.h,ctime", 0x3},
    {"gmtime", "'tm'*('time_t'c*)", "time.h,ctime", 0x0},
    {"localtime", "'tm'*('time_t'c*)", "time.h,ctime", 0x0},
    {"mktime", "'time_t'('tm'*)", "time.h,ctime", 0x1},
    {"strftime", "'size_t'(C*,S,Cc*,'tm'c*)", "time.h,ctime", 0x0},
    {"time", "'time_t'('time_t'*)", "time.h,ctime", 0x0},
    {"btowc", "'wint_t'(I)", "wchar.h,cwchar", 0x1},
    {"mbsinit", "I('mbstate_t'c*)", "wchar.h,cwchar", 0x0},
    {"wcstol", "L(Wc*,W**,I)", "wchar.h,cwchar", 0x4},
    {"wcstoll", "lL(Wc*,W**,I)", "wchar.h,cwchar", 0x4},
    {"wcstoul", "+L(Wc*,W**,I)", "wchar.h,cwchar", 0x4},
    {"wcstoull", "+lL(Wc*,W**,I)", "wchar.h,cwchar", 0x4},
    {"wcstod", "D(Wc*,W**)", "wchar.h,cwchar", 0x4},
    {"wcstof", "F(Wc*,W**)", "wchar.h,cwchar", 0x4},
    {"wcstold", "lD(Wc*,W**)", "wchar.h,cwchar", 0x4},
    {"wmemchr", "W/c*(W/c*,W,S)", "wchar.h,cwchar", 0x1},
    {"wmemcmp", "I(Wc*,Wc*,S)", "wchar.h,cwchar", 0x1},
    {"wmemcpy", "W*(W*,Wc*,S)", "wchar.h,cwchar", 0x0},
    {"wmemmove", "W*(W*,Wc*,S)", "wchar.h,cwchar", 0x0},
    {"wmemset", "W*(W*,W,S)", "wchar.h,cwchar", 0x0},
    {"vwprintf", "I(Wc*,?)", "wchar.h,cwchar", 0x0},
    {"vfwprintf", "I('FILE'*,Wc*,?)", "wchar.h,cwchar", 0x4},
    {"vswprintf", "I(W*,S,Wc*,?)", "wchar.h,cwchar", 0x4},
    {"wprintf", "I(Wc*,.)", "wchar.h,cwchar", 0x4},
    {"fwprintf", "I('FILE'*,Wc*,.)", "wchar.h,cwchar", 0x4},
    {"swprintf", "I(W*,S,Wc*,.)", "wchar.h,cwchar", 0x4},
    {"fwscanf", "I('FILE'*,Wc*,.)", "wchar.h,cwchar", 0x4},
    {"swscanf", "I(Wc*,Wc*,.)", "wchar.h,cwchar", 0x4},
    {"vswscanf", "I(Wc*,Wc*,?)", "wchar.h,cwchar", 0x4},
    {"vwscanf", "I(Wc*,?)", "wchar.h,cwchar", 0x4},
    {"vfwscanf", "I('FILE'*,Wc*,?)", "wchar.h,cwchar", 0x4},
    {"wscanf", "I(Wc*,.)", "wchar.h,cwchar", 0x4},
    {"getwchar", "'wint_t'(V)", "wchar.h,cwchar", 0x4},
    {"putwchar", "'wint_t'(W)", "wchar.h,cwchar", 0x4},
    {"fgetwc", "'wint_t'('FILE'*)", "wchar.h,cwchar", 0x4},
    {"fgetws", "W*(W*,I,'FILE'*)", "wchar.h,cwchar", 0x4},
    {"fputwc", "'wint_t'(W,'FILE'*)", "wchar.h,cwchar", 0x4},
    {"fputws", "I(Wc*,'FILE'*)", "wchar.h,cwchar", 0x4},
    {"getwc", "'wint_t'('FILE'*)", "wchar.h,cwchar", 0x4},
    {"putwc", "'wint_t'(W,'FILE'*)", "wchar.h,cwchar", 0x4},
    {"ungetwc", "'wint_t'('wint_t','FILE'*)", "wchar.h,cwchar", 0x4},
    {"wcschr", "W/c*(W/c*,W)", "wchar.h,cwchar", 0x1},
    {"wcscmp", "I(Wc*,Wc*)", "wchar.h,cwchar", 0x1},
    {"wcscoll", "I(Wc*,Wc*)", "wchar.h,cwchar", 0x1},
    {"wcscspn", "S(Wc*,Wc*)", "wchar.h,cwchar", 0x1},
    {"wcslen", "S(Wc*)", "wchar.h,cwchar", 0x1},
    {"wcsncmp", "I(Wc*,Wc*,S)", "wchar.h,cwchar", 0x1},
    {"wcspbrk", "W/c*(W/c*,Wc*)", "wchar.h,cwchar", 0x1},
    {"wcsrchr", "W/c*(W/c*,W)", "wchar.h,cwchar", 0x1},
    {"wcsspn", "S(Wc*,Wc*)", "wchar.h,cwchar", 0x1},
    {"wcsstr", "W/c*(W/c*,Wc*)", "wchar.h,cwchar", 0x1},
    {"wcscat", "W*(W*,Wc*)", "wchar.h,cwchar", 0x0},
    {"wcscpy", "W*(W*,Wc*)", "wchar.h,cwchar", 0x0},
    {"wcsncat", "W*(W*,Wc*,S)", "wchar.h,cwchar", 0x0},
    {"wcsncpy", "W*(W*,Wc*,S)", "wchar.h,cwchar", 0x0},
    {"wcstok", "W*(W*,Wc*,W**)", "wchar.h,cwchar", 0x0},
    {"wcsxfrm", "S(W*,Wc*,S)", "wchar.h,cwchar", 0x0},
    {"wctob", "I('wint_t')", "wchar.h,cwchar", 0x1},
    {"fwide", "I('FILE'*,I)", "wchar.h,cwchar,stdio.h,cstdio", 0x4},
    {"mbrlen", "S(Cc*,S,'mbstate_t'*)", "wchar.h,cwchar", 0x0},
    {"mbrtowc", "S(W*,Cc*,S,'mbstate_t'*)", "wchar.h,cwchar", 0x4},
    {"mbsrtowcs", "S(W*,Cc**,S,'mbstate_t'*)", "wchar.h,cwchar", 0x4},
    {"wcrtomb", "S(C*,W,'mbstate_t'*)", "wchar.h,cwchar", 0x4},
    {"wcsftime", "'size_t'(W*,S,Wc*,'tm'c*)", "wchar.h,cwchar", 0x0},
    {"wcsrtombs", "S(C*,Wc**,S,'mbstate_t'*)", "wchar.h,cwchar", 0x4},
    {"iswalnum", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswalpha", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswcntrl", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswctype", "I('wint_t','wctype_t')", "wctype.h,cwctype", 0x1},
    {"iswdigit", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswgraph", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswlower", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswprint", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswpunct", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswspace", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswupper", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"iswxdigit", "I('wint_t')", "wctype.h,cwctype", 0x1},
    {"towctrans", "'wint_t'('wint_t','wctrans_t')", "wctype.h,cwctype", 0x1},
    {"towlower", "'wint_t'('wint_t')", "wctype.h,cwctype", 0x1},
    {"towupper", "'wint_t'('wint_t')", "wctype.h,cwctype", 0x1},
    {"wctrans", "'wctrans_t'(Cc*)", "wctype.h,cwctype", 0x1},
    {"wctype", "'wctype_t'(Cc*)", "wctype.h,cwctype", 0x1},
    {NULL, NULL, NULL, 0},
};

HashNameNode* clibrary_name; // 0x607D54: the library a pragma named

SInt32 clibrary_checking; // 0x607D50: #pragma debug_stdlibfuncchecking (counted)

static SInt32 clibrary_count; // 0x607D58
static CLibraryFunc*
    clibrary_sorted[sizeof(clibrary_funcs) / sizeof(clibrary_funcs[0])]; // 0x607D5C

extern short notendofline(void);
extern short plex(void);
extern char* tkstring;

static TypeFunc* CLibrary_ParseFuncType(const char** proto, UInt32* qual);

// 0x490BE0
static int CLibrary_CompareFuncs(const void* a, const void* b) {
    return strcmp((*(CLibraryFunc**)a)->name, (*(CLibraryFunc**)b)->name);
}

// 0x490C00: the table is sorted by name (CParser_Setup)
void CLibrary_Setup(void) {
    SInt32 i;

    i = 0;
    while (clibrary_funcs[i].name) {
        clibrary_sorted[i] = &clibrary_funcs[i];
        i++;
    }
    clibrary_count = i;
    qsort(clibrary_sorted, i, sizeof(CLibraryFunc*), CLibrary_CompareFuncs);
    clibrary_name = NULL;
    clibrary_checking = 0;
}

// 0x490C70
static int CLibrary_CompareName(const void* key, const void* entry) {
    return strcmp((const char*)key, (*(CLibraryFunc**)entry)->name);
}

// 0x490C90: the entry named name, or NULL
static CLibraryFunc* CLibrary_Find(const char* name) {
    CLibraryFunc** found;

    found =
        bsearch(name, clibrary_sorted, clibrary_count, sizeof(CLibraryFunc*), CLibrary_CompareName);
    if (found) {
        return *found;
    }
    return NULL;
}

// 0x490CC0: under #pragma strictheaderchecking, the function is declared inside one of the
// entry's headers (the file being read, or a #pragma implements_std_header name)
static Boolean CLibrary_InHeader(Object* obj, CLibraryFunc* entry) {
    char name[256];
    const char* start;
    const char* p;
    int len;

    if (!copts.strictheaderchecking || !(p = entry->headers)) {
        return TRUE;
    }
    start = p;
    for (;;) {
        while (*p && *p != ',') {
            p++;
        }
        len = p - start;
        strncpy(name, start, len);
        name[len] = 0;
        if (clibrary_name && !COS_stricmp(name, clibrary_name->name)) {
            return TRUE;
        }
        if (lexer_find_open_file(name)) {
            return TRUE;
        }
        if (!*p) {
            return FALSE;
        }
        start = ++p;
    }
}

// 0x490ED0: the type at *proto (moved past it); qual gets its qualifiers: c const, v volatile,
// /c const or not (0x40001). I int, L long, F float, D double, V void, C char, W wchar_t,
// S size_t, (R(args)) a function, 'name' a typedef; + unsigned, - signed, l long, s short;
// * a pointer to it
static Type* CLibrary_ParseType(const char** proto, UInt32* qual) {
    char name[256];
    char* p;
    short sign;
    short size;
    short token;
    Type* type;

    sign = 0;
    size = 0;
    token = 0;
    *qual = 0;
    for (;;) {
        switch (**proto) {
            case '+':
                (*proto)++;
                sign = 1;
                continue;
            case '-':
                sign = -1;
                (*proto)++;
                continue;
            case 'l':
                (*proto)++;
                size = 2;
                continue;
            case 's':
                (*proto)++;
                size = 1;
                continue;
        }
        break;
    }

    switch (**proto) {
        case 'I':
            token = TK_INT;
            goto basic;
        case 'L':
            if (!size) {
                size = 2;
            } else {
                size = 3;
            }
            goto basic;
        case 'F':
            token = TK_FLOAT;
            goto basic;
        case 'D':
            token = TK_DOUBLE;
            goto basic;
        case 'V':
            token = TK_VOID;
            goto basic;
        case 'C':
            token = TK_CHAR;
basic:
            (*proto)++;
            // b137 calls getthetype's worker (0x446F30) with its quiet flag: NULL for a token
            // it does not know
            switch (token) {
                case 0:
                case TK_INT:
                    if (sign == 1) {
                        switch (size) {
                            case 1:
                                type = TYPE(&stunsignedshort);
                                break;
                            case 2:
                                type = TYPE(&stunsignedlong);
                                break;
                            case 3:
                                type = TYPE(&stunsignedlonglong);
                                break;
                            default:
                                type = TYPE(&stunsignedint);
                                break;
                        }
                    } else {
                        switch (size) {
                            case 1:
                                type = TYPE(&stsignedshort);
                                break;
                            case 2:
                                type = TYPE(&stsignedlong);
                                break;
                            case 3:
                                type = TYPE(&stsignedlonglong);
                                break;
                            default:
                                type = TYPE(&stsignedint);
                                break;
                        }
                    }
                    break;
                case TK_CHAR:
                    switch (sign) {
                        case 1:
                            type = TYPE(&stunsignedchar);
                            break;
                        default:
                            type = TYPE(&stchar);
                            break;
                        case -1:
                            type = TYPE(&stsignedchar);
                            break;
                    }
                    break;
                case TK_DOUBLE:
                    switch (size) {
                        case 1:
                            type = TYPE(&stshortdouble);
                            break;
                        case 2:
                            type = TYPE(&stlongdouble);
                            break;
                        default:
                            type = TYPE(&stdouble);
                            break;
                    }
                    break;
                case TK_FLOAT:
                    type = TYPE(&stfloat);
                    break;
                case TK_VOID:
                    type = TYPE(&stvoid);
                    break;
                default:
                    type = NULL;
                    break;
            }
            break;
        case 'W':
            type = CParser_GetWCharType();
            (*proto)++;
            break;
        case 'S':
            type = CABI_GetSizeTType();
            (*proto)++;
            break;
        case '(':
            type = TYPE(CLibrary_ParseFuncType(proto, qual));
            break;
        case '?':
            CError_FATAL(880);
        case '.':
            CError_FATAL(881);
        case 'A':
            CError_FATAL(882);
        case '\'':
            (*proto)++;
            p = name;
            while (**proto != '\'') {
                if (!**proto) {
                    CError_FATAL(890);
                }
                *p++ = *(*proto)++;
            }
            *p = 0;
            (*proto)++;
            type = CScope_GetType(cscope_current, GetHashNameNode(name), qual);
            break;
        default:
            CError_FATAL(900);
            type = NULL;
            break;
    }

    if (!type) {
        return NULL;
    }
    for (;;) {
        switch (**proto) {
            case 'c':
                *qual |= Q_CONST;
                (*proto)++;
                continue;
            case 'v':
                *qual |= Q_VOLATILE;
                (*proto)++;
                continue;
            case '/':
                if ((*proto)[1] == 'c') {
                    *qual |= 0x40000 | Q_CONST;
                    *proto += 2;
                    continue;
                }
                CError_FATAL(918);
            case '*':
                type = CDecl_NewPointerType(type);
                (*proto)++;
                continue;
        }
        return type;
    }
}

// 0x490D80: a function type, (R(args)); ... is skipped
static TypeFunc* CLibrary_ParseFuncType(const char** proto, UInt32* qual) {
    FuncArg* args;
    FuncArg* last;
    FuncArg* arg;
    Type* rettype;
    TypeFunc* tfunc;

    args = NULL;
    last = NULL;
    CError_ASSERT(783, **proto == '(');
    (*proto)++;
    rettype = CLibrary_ParseType(proto, qual);
    CError_ASSERT(790, **proto == '(');
    (*proto)++;
    if (**proto == 'V' && (*proto)[1] == ')') {
        (*proto)++;
    } else {
        while (**proto != ')') {
            if (**proto == '.') {
                (*proto)++;
            } else {
                arg = lalloc(sizeof(FuncArg));
                memclrw(arg, sizeof(FuncArg));
                arg->type = CLibrary_ParseType(proto, &arg->qual);
                if (last) {
                    last->next = arg;
                    last = last->next;
                } else {
                    last = arg;
                    args = last;
                }
            }
            if (**proto == ',') {
                (*proto)++;
            }
        }
    }
    CError_ASSERT(821, **proto == ')');
    (*proto)++;
    tfunc = lalloc(sizeof(TypeFunc));
    memclrw(tfunc, sizeof(TypeFunc));
    tfunc->type = TYPEFUNC;
    tfunc->size = 0;
    tfunc->args = args;
    tfunc->functype = rettype;
    CError_ASSERT(832, **proto == ')');
    (*proto)++;
    return tfunc;
}

// 0x491150: the type at *proto (moved past it) is type, with the same const and volatile
// (only a pointer's count; /c takes either)
static Boolean CLibrary_MatchType(Type* type, UInt32 qual, const char** proto) {
    Boolean anyqual;
    Boolean result;
    UInt32 pqual;
    Type* ptype;

    anyqual = FALSE;
    if (!type) {
        return FALSE;
    }
    if (!(ptype = CLibrary_ParseType(proto, &pqual))) {
        return FALSE;
    }
    if (pqual & 0x40000) {
        pqual &= ~0x40000;
        anyqual = TRUE;
    }
    if (ptype->type != TYPEPOINTER && (qual & (Q_CONST | Q_VOLATILE))) {
        qual &= ~(Q_CONST | Q_VOLATILE);
    }
    result = FALSE;
    if (anyqual || (pqual & (Q_CONST | Q_VOLATILE)) == (qual & (Q_CONST | Q_VOLATILE))) {
        if (is_typeequal(ptype, type)) {
            result = TRUE;
        }
    }
    return result;
}

// 0x4911F0: the function's type is the entry's prototype; ? takes any argument, . the
// ellipsis, A an array argument
static Boolean CLibrary_MatchPrototype(Object* obj, CLibraryFunc* entry) {
    TypeFunc* tfunc;
    FuncArg* arg;
    const char* proto;

    tfunc = TYPE_FUNC(obj->type);
    proto = entry->proto;
    if (!CLibrary_MatchType(tfunc->functype, tfunc->qual, &proto)) {
        return FALSE;
    }
    if (*proto == '(') {
        proto++;
    }
    arg = tfunc->args;
    if (!arg && *proto == 'V') {
        proto++;
    }
    while (arg && *proto) {
        switch (*proto) {
            case '?':
                proto++;
                break;
            case '.':
                proto++;
                if (arg != &elipsis) {
                    return FALSE;
                }
                break;
            case 'A':
                proto++;
                if (!arg->is_array) {
                    return FALSE;
                }
                break;
            case ')':
                goto done;
            default:
                if (!CLibrary_MatchType(arg->type, arg->qual, &proto)) {
                    return FALSE;
                }
                break;
        }
        if (*proto == ',') {
            proto++;
        }
        arg = arg->next;
    }
done:
    if (*proto == ')') {
        proto++;
    }
    if (arg) {
        return FALSE;
    }
    if (*proto) {
        return FALSE;
    }
    return TRUE;
}

// 0x491310: a function object just declared (CDecl_GetFunctionObject) is marked when it is a
// library function. b137 also prints each step under #pragma debug_stdlibfuncchecking (with
// its message function, 0x44D550, not here yet)
Boolean CLibrary_CheckFunction(Object* obj) {
    TypeFunc* tfunc;
    CLibraryFunc* entry;

    tfunc = TYPE_FUNC(obj->type);
    if (obj->sclass != 0 && obj->sclass != TK_EXTERN) {
        return FALSE; // "stdlibfunccheck: function '%u' is not extern"
    }
    if (tfunc->qual & (Q_INLINE | Q_MANGLE_NAME)) {
        return FALSE; // "stdlibfunccheck: function '%u' is not C or is inline"
    }
    if (copts.cplusplus && !CScope_IsStdNameSpace(obj->nspace) && obj->nspace != cscope_root) {
        return FALSE; // "stdlibfunccheck: function '%u' is not in standard namespace"
    }
    if (!(entry = CLibrary_Find(obj->name->name))) {
        return FALSE;
    }
    if (!CLibrary_MatchPrototype(obj, entry)) {
        return FALSE; // "stdlibfunccheck: function '%u' does not match prototype (%u)"
    }
    if (!CLibrary_InHeader(obj, entry)) {
        return FALSE; // "stdlibfunccheck: function '%u' does not match header (%u)"
    }
    tfunc->flags |= FUNC_LIBRARY;
    tfunc->unk1C |= entry->flags;
    if (CMach_GetFunctionResultClass(tfunc)) {
        // "stdlibfunccheck: struct returned in memory; '%u' is not pure or const"
        tfunc->unk1C &= ~7;
    }
    return TRUE; // "stdlibfunccheck: recognized '%u'"
}

// 0x4914D0: #pragma implements_std_header("name"): the header's library functions are those
Boolean b137_func_004914D0(struct CPrepPragma* pragma) {
    if (!notendofline() || plex() != '(' || plex() != TK_STRING) {
        return FALSE;
    }
    clibrary_name = GetHashNameNode(tkstring);
    return plex() == ')';
}

// 0x491520: #pragma debug_stdlibfuncchecking
Boolean b137_func_00491520(struct CPrepPragma* pragma) {
    clibrary_checking++;
    return TRUE;
}

// 0x491530: a file starts (CPrep.c's preprocessor callback)
void CLibrary_Reset(void) {
    clibrary_name = NULL;
}
