// mwccarm b137's BackEndErrors.c (0x521C10..0x521D5F): the back end's messages, whose texts are the
// "ARM Compiler Errors" strings (resource 11000, numbered from 1000).
#include "compiler/CError.h"
#include "compiler/CPrep.h"
#include "compiler/CompilerTools.h"
#include "compiler/tokens.h"
#include "driver/COSToolsCLT.h"
#include "arm/CPreprocessor.h"
#include <stdarg.h>

// 0x521C10: message code's text (1..31)
static void backend_error_string(char* buf, short code) {
    if (code < 1 || code >= 0x20) {
        CError_Internal("BackEndErrors.c", 60);
    }
    COS_GetString(buf, 11000, code + 1000);
}

// 0x521C60: the message; attoken: it is placed at the token being read (the lexer's position)
static void backend_message(Boolean attoken, Boolean warning, short code, va_list list) {
    char format[256];
    TStreamPos pos;
    TStreamElement token; // b137's CError copies the position; the native's keeps the token

    backend_error_string(format, code);
    if (attoken) {
        lexer_getpos(&pos);
        memclrw(&token, sizeof(token));
        token.tokenfile = pos.tokenfile;
        token.tokenoffset = pos.tokenoffset;
        token.tokenline = pos.tokenline;
        CError_SetErrorToken(&token);
    }
    CError_ErrorMessageVA(code, format, list, FALSE, warning);
}

// 0x521CD0: a warning at the token being read (the back end's #pragma handlers)
void b137_func_00521CD0(int code, ...) {
    va_list list;

    va_start(list, code);
    backend_message(TRUE, TRUE, code, list);
    va_end(list);
}

// 0x521D00: an error
void b137_func_00521D00(int code, ...) {
    va_list list;

    va_start(list, code);
    backend_message(FALSE, FALSE, code, list);
    va_end(list);
}

// 0x521D30: a warning
void b137_func_00521D30(int code, ...) {
    va_list list;

    va_start(list, code);
    backend_message(FALSE, TRUE, code, list);
    va_end(list);
}
