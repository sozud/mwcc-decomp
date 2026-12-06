#include "compiler/mwcc_core.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CError.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/InlineAsmPPC.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include "driver/COSToolsCLT.h"
#include "driver/oslib.h"
#include <string.h>

static Boolean prepnextstringchar_foundnl;

StringPtr CPrep_SkipNewComment(StringPtr str);

#if MWCCPSP

// 3.0.1: '#' comments in assembler run to a quote, a newline or a literal
// "\n"; '%:' is '#' in C99 too; backslash escapes in assembler are spaces
short prepskipnextchar(void) {
    short c;
    StringPtr start;
    StringPtr p;

    start = (StringPtr)pos;
    p = (StringPtr)pos;

loop:
    switch ((c = *p)) {
        case 0:
            if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                nextcharpos = pos = (char*)p;
                return c;
            }
            pos = (char*)p;
            nextcharpos = (char*)p + 1;
            return c;
        case TK_MACRO_NOEXPAND:
        case TK_MACRO_BOUNDARY:
            p++;
            goto loop;
        case ' ':
        case '\t':
        case LF:
        case '\v':
        case '\f':
            p++;
            spaceskip = TRUE;
            goto loop;
        case ';':
            pos = (char*)p;
            if (tokenstacklevel <= 0 && in_assembler && copts.asmsemicolcomment) {
                spaceskip = TRUE;
                nextcharpos = (char*)CPrep_SkipNewComment(p + 1);
                return CPrep_SkipNewCommentChar;
            }
            nextcharpos = (char*)p + 1;
            return c;
        case '#':
            pos = (char*)p++;
            if (tokenstacklevel <= 0 && in_assembler && copts.asmpoundcomment) {
                spaceskip = TRUE;
                if (*p != CR && *p != LF) {
                    p++;
                }
                for (;;) {
                    if (!(c = *(p++))) {
                        if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                            CPrep_Error(ERR_UNTERMINATED_COMMENT);
                            nextcharpos = (char*)p - 1;
                            return c;
                        }
                        p[-1] = ' ';
                    }
                    if (c == '\\') {
                        if (copts.multibyteaware) {
                            while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                                foundnl();
                                if (p[2] == LF) {
                                    p += 3;
                                } else {
                                    p += 2;
                                }
                            }
                        } else {
                            while (p[0] == '\\' && p[1] == CR) {
                                foundnl();
                                if (p[2] == LF) {
                                    p += 3;
                                } else {
                                    p += 2;
                                }
                            }
                        }
                        if (*p == 'n') {
                            p--;
                            goto loop;
                        }
                    }
                    if (c == '"' || c == CR || c == LF) {
                        p--;
                        goto loop;
                    }
                }
            }
            nextcharpos = (char*)p;
            return c;
        case '/':
            pos = (char*)p++;
            if (copts.multibyteaware) {
                while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                    foundnl();
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                }
            } else {
                while (p[0] == '\\' && p[1] == CR) {
                    foundnl();
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                }
            }
            if (tokenstacklevel <= 0) {
                if (p[0] == '/' && (!copts.ANSIstrict || copts.cplusplus || copts.c9x)) {
                    spaceskip = TRUE;
                    nextcharpos = (char*)CPrep_SkipNewComment(p + 1);
                    return CPrep_SkipNewCommentChar;
                } else if (p[0] == '*') {
                    spaceskip = TRUE;
                    p++;
                    for (;;) {
                        if (!(c = *(p++))) {
                            if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                                CPrep_Error(ERR_UNTERMINATED_COMMENT);
                                nextcharpos = (char*)p - 1;
                                return c;
                            }
                            p[-1] = ' ';
                        }
                        if (c == '*') {
                            if (copts.multibyteaware) {
                                while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                                    foundnl();
                                    if (p[2] == LF) {
                                        p += 3;
                                    } else {
                                        p += 2;
                                    }
                                }
                            } else {
                                while (p[0] == '\\' && p[1] == CR) {
                                    foundnl();
                                    if (p[2] == LF) {
                                        p += 3;
                                    } else {
                                        p += 2;
                                    }
                                }
                            }
                            if (*p == '/') {
                                p++;
                                goto loop;
                            }
                        }
                        if (c == CR) {
                            foundnl();
                        }
                    }
                }
            }
            nextcharpos = (char*)p;
            return c;
        case '%':
            pos = (char*)p;
            if (p[1] == ':' && (copts.cplusplus || copts.c9x)) {
                nextcharpos = (char*)p + 2;
                return '#';
            }
            nextcharpos = (char*)p + 1;
            return c;
        case '\\':
            pos = (char*)p++;
mid_backslash:
            if (*p == CR) {
                if (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1)) {
                    foundnl();
                    if (p[1] == LF) {
                        p += 2;
                    } else {
                        p += 1;
                    }
                    goto loop;
                }
            }
            if (cprep_nostring && in_assembler) {
                switch (*p) {
                    case 'n':
                    case 'r':
                    case 't':
                    case 'v':
                        p++;
                        spaceskip = TRUE;
                        goto loop;
                    default:
                        nextcharpos = (char*)p;
                        return c;
                }
            }
            nextcharpos = (char*)p;
            return c;
        case '?':
            pos = (char*)p;
            if (copts.trigraphs && p[1] == '?') {
                switch (p[2]) {
                    case '=':
                        nextcharpos = (char*)p + 3;
                        return '#';
                    case '/':
                        p += 3;
                        c = '\\';
                        goto mid_backslash;
                    case '\'':
                        nextcharpos = (char*)p + 3;
                        return '^';
                    case '(':
                        nextcharpos = (char*)p + 3;
                        return '[';
                    case ')':
                        nextcharpos = (char*)p + 3;
                        return ']';
                    case '!':
                        nextcharpos = (char*)p + 3;
                        return '|';
                    case '<':
                        nextcharpos = (char*)p + 3;
                        return '{';
                    case '>':
                        nextcharpos = (char*)p + 3;
                        return '}';
                    case '-':
                        nextcharpos = (char*)p + 3;
                        return '~';
                }
            }
            nextcharpos = (char*)p + 1;
            return c;
        default:
            pos = (char*)p;
            nextcharpos = (char*)p + 1;
            return c;
    }
}
#else
short prepskipnextchar(void) {
    short c;
    StringPtr start;
    StringPtr p;

    start = (StringPtr)pos;
    p = (StringPtr)pos;

loop:
    switch ((c = *p)) {
        case 0:
            if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                nextcharpos = pos = (char*)p;
                return c;
            } else {
                pos = (char*)p++;
                nextcharpos = (char*)p;
                return c;
            }
        case TK_MACRO_NOEXPAND:
        case TK_MACRO_BOUNDARY:
            p++;
            goto loop;
        case ' ':
        case '\t':
        case LF:
        case '\v':
        case '\f':
            p++;
            spaceskip = TRUE;
            goto loop;
        case ';':
            pos = (char*)p++;
            if (tokenstacklevel <= 0 && in_assembler && copts.asmsemicolcomment) {
                spaceskip = TRUE;
                nextcharpos = (char*)CPrep_SkipNewComment(p);
                return CPrep_SkipNewCommentChar;
            }
            nextcharpos = (char*)p;
            return c;
        case '#':
            pos = (char*)p++;
            if (tokenstacklevel <= 0 && in_assembler && copts.asmpoundcomment) {
                spaceskip = TRUE;
#if MWCC_OLD && !MWCC_OLD_011126_LINE
                // (not 011126: its prepskipnextchar 0x477C60 skips a '#'
                // comment with CPrep_SkipNewComment, as ';')
                // b69 0x477AF1: the block comment loop reused (the character
                // after '#' is skipped like the '*' of a block comment); the
                // comment ends before a NUL at the end of the text, '"', CR,
                // LF or an escaped "\n" (all left for the next token)
                p++;
                for (;;) {
                    if (!(c = *(p++))) {
                        if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                            CPrep_Error(ERR_UNTERMINATED_COMMENT);
                            nextcharpos = (char*)p - 1;
                            return c;
#else
                nextcharpos = (char*)CPrep_SkipNewComment(p);
                return CPrep_SkipNewCommentChar;
#endif
                        }
#if MWCC_OLD && !MWCC_OLD_011126_LINE
                        p[-1] = ' ';
                    }
                    if (c == '\\') {
                        if (copts.multibyteaware) {
                            while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                                foundnl();
                                if (p[2] == LF) {
                                    p += 3;
                                } else {
                                    p += 2;
                                }
                            }
                        } else {
                            while (p[0] == '\\' && p[1] == CR) {
                                foundnl();
                                if (p[2] == LF) {
                                    p += 3;
                                } else {
                                    p += 2;
                                }
                            }
                        }
                        if (*p == 'n') {
                            p--;
                            goto loop;
                        }
                    }
                    if (c == '"' || c == '\r' || c == '\n') {
                        p--;
                        goto loop;
                    }
                }
            }
#endif
            nextcharpos = (char*)p;
            return c;
        case '/':
            pos = (char*)p++;
            if (copts.multibyteaware) {
                while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                    foundnl();
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                }
            } else {
                while (p[0] == '\\' && p[1] == CR) {
                    foundnl();
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                }
            }
            if (tokenstacklevel <= 0) {
                if (p[0] == '/' && (!copts.ANSIstrict || copts.cplusplus || copts.c9x)) {
                    spaceskip = TRUE;
                    nextcharpos = (char*)CPrep_SkipNewComment(p + 1);
                    return CPrep_SkipNewCommentChar;
                } else if (p[0] == '*') {
                    spaceskip = TRUE;
                    p++;
                    for (;;) {
                        if (!(c = *(p++))) {
                            if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                                CPrep_Error(ERR_UNTERMINATED_COMMENT);
                                nextcharpos = (char*)p - 1;
                                return c;
                            }
                            p[-1] = ' ';
                        }
                        if (c == '*') {
                            if (copts.multibyteaware) {
                                while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                                    foundnl();
                                    if (p[2] == LF) {
                                        p += 3;
                                    } else {
                                        p += 2;
                                    }
                                }
                            } else {
                                while (p[0] == '\\' && p[1] == CR) {
                                    foundnl();
                                    if (p[2] == LF) {
                                        p += 3;
                                    } else {
                                        p += 2;
                                    }
                                }
                            }
                            if (*p == '/') {
                                p++;
                                goto loop;
                            }
                        }
                        if (c == CR) {
                            foundnl();
                        }
                    }
                }
            }
            nextcharpos = (char*)p;
            return c;
        case '%':
            pos = (char*)p++;
            if (*p == ':' && copts.cplusplus) {
                nextcharpos = (char*)p + 1;
                return '#';
            }
            nextcharpos = (char*)p;
            return c;
        case '\\':
            pos = (char*)p++;
mid_backslash:
            if (*p == CR) {
                if (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1)) {
                    foundnl();
                    if (p[1] == LF) {
                        p += 2;
                    } else {
                        p += 1;
                    }
                    goto loop;
                }
            }
#if MWCC_OLD && !MWCC_OLD_011126_LINE
            // (not 011126, 0x477F85)
            // b69 (0x477DB6): in a GCC asm string (the assembler lexing with
            // cprep_nostring) the \n, \r, \t and \v escapes are white space
            if (cprep_nostring && in_assembler) {
                switch (*p) {
                    case 'n':
                    case 'r':
                    case 't':
                    case 'v':
                        p++;
                        spaceskip = TRUE;
                        goto loop;
                }
#endif
                nextcharpos = (char*)p;
                return c;
#if MWCC_OLD && !MWCC_OLD_011126_LINE
            }
            nextcharpos = (char*)p;
            return c;
#endif
        case '?':
            pos = (char*)p++;
            if (copts.trigraphs && p[0] == '?') {
                switch (p[1]) {
                    case '=':
                        nextcharpos = (char*)p + 2;
                        return '#';
                    case '/':
                        c = '\\';
                        p += 2;
                        goto mid_backslash;
                    case '\'':
                        nextcharpos = (char*)p + 2;
                        return '^';
                    case '(':
                        nextcharpos = (char*)p + 2;
                        return '[';
                    case ')':
                        nextcharpos = (char*)p + 2;
                        return ']';
                    case '!':
                        nextcharpos = (char*)p + 2;
                        return '|';
                    case '<':
                        nextcharpos = (char*)p + 2;
                        return '{';
                    case '>':
                        nextcharpos = (char*)p + 2;
                        return '}';
                    case '-':
                        nextcharpos = (char*)p + 2;
                        return '~';
                }
            }
            nextcharpos = (char*)p;
            return c;
        default:
            pos = (char*)p++;
            nextcharpos = (char*)p;
            return c;
    }
}
#endif
#if MWCCPSP

#endif
#if MWCCPSP
// New in 3.0.1 (0x460F20; the original name is not known): the next
// significant character, without consuming it. Comments read as ' ',
// backslash-newline is skipped and trigraphs are decoded. The token
// scanners peek with this and then consume with prepnextchar.
short prepcurchar(void) {
    StringPtr start;
    StringPtr p;
    short c;

    start = (StringPtr)pos;
    p = (StringPtr)pos;

loop:
    switch ((c = *(p++))) {
        case '/':
            if (p[0] == '/' && (!copts.ANSIstrict || copts.cplusplus)) {
                return ' ';
            }
            if (p[0] == '*') {
                return ' ';
            }
            return '/';
        case '\\':
backslash:
            if (*p == CR && (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1))) {
                if (p[1] == LF) {
                    p += 2;
                } else {
                    p += 1;
                }
                goto loop;
            }
            return c;
        case '?':
            if (*p == '?' && copts.trigraphs) {
                switch (p[1]) {
                    case '=':
                        return '#';
                    case '/':
                        p += 2;
                        c = '\\';
                        goto backslash;
                    case '\'':
                        return '^';
                    case '(':
                        return '[';
                    case ')':
                        return ']';
                    case '!':
                        return '|';
                    case '<':
                        return '{';
                    case '>':
                        return '}';
                    case '-':
                        return '~';
                }
            }
            return c;
        default:
            return c;
    }
}
#endif

short prepnextchar(void) {
    short c;
    StringPtr start;
    StringPtr p;

    start = (StringPtr)pos;
    p = (StringPtr)pos;

loop:
    switch ((c = *(p++))) {
        case 0:
            pos = (char*)p - 1;
            return c;
        case '/':
            if (copts.multibyteaware) {
                while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                    foundnl();
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                }
            } else {
                while (p[0] == '\\' && p[1] == CR) {
                    foundnl();
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                }
            }
#if MWCC_PS2_SHARED // b210: // comments in strict C99 too
            if (p[0] == '/' && (!copts.ANSIstrict || copts.cplusplus || copts.c9x)) {
#else
            if (p[0] == '/' && (!copts.ANSIstrict || copts.cplusplus)) {
#endif
                spaceskip = TRUE;
                pos = (char*)CPrep_SkipNewComment(p + 1);
                return CPrep_SkipNewCommentChar;
            } else if (p[0] == '*') {
                spaceskip = TRUE;
                p++;
                for (;;) {
                    if (!(c = *(p++))) {
                        if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                            pos = (char*)p - 1;
                            CPrep_Error(ERR_UNTERMINATED_COMMENT);
                            return c;
                        }
                        p[-1] = ' ';
                    }
                    if (c == '*') {
                        if (copts.multibyteaware) {
                            while (p[0] == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                                foundnl();
                                if (p[2] == LF) {
                                    p += 3;
                                } else {
                                    p += 2;
                                }
                            }
                        } else {
                            while (p[0] == '\\' && p[1] == CR) {
                                foundnl();
                                if (p[2] == LF) {
                                    p += 3;
                                } else {
                                    p += 2;
                                }
                            }
                        }
                        if (*p == '/') {
                            break;
                        }
                    }
                    if (c == CR) {
                        foundnl();
                    }
                }
                pos = (char*)p + 1;
                return ' ';
            } else {
                pos = (char*)p;
                return c;
            }
        case '\\':
backslash:
            if (*p == CR) {
                if (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1)) {
                    foundnl();
                    if (p[1] == LF) {
                        p += 2;
                    } else {
                        p += 1;
                    }
                    goto loop;
                }
            }
            pos = (char*)p;
            return c;
        case '%':
#if MWCC_PS2_SHARED // b210: the %: digraph in C99 too
            if (*p == ':' && (copts.cplusplus || copts.c9x)) {
#else
            if (*p == ':' && copts.cplusplus) {
#endif
                pos = (char*)p + 1;
                return '#';
            }
            pos = (char*)p;
            return c;
        case '?':
            if (copts.trigraphs && p[0] == '?') {
                switch (p[1]) {
                    case '=':
                        pos = (char*)p + 2;
                        return '#';
                    case '/':
                        c = '\\';
                        p += 2;
                        goto backslash;
                    case '\'':
                        pos = (char*)p + 2;
                        return '^';
                    case '(':
                        pos = (char*)p + 2;
                        return '[';
                    case ')':
                        pos = (char*)p + 2;
                        return ']';
                    case '!':
                        pos = (char*)p + 2;
                        return '|';
                    case '<':
                        pos = (char*)p + 2;
                        return '{';
                    case '>':
                        pos = (char*)p + 2;
                        return '}';
                    case '-':
                        pos = (char*)p + 2;
                        return '~';
                }
            }
            pos = (char*)p;
            return c;
        default:
            pos = (char*)p;
            return c;
    }
}

short prepnextstringchar(StringPtr str, Boolean countNewlines) {
    StringPtr p;
    short c;

    p = (StringPtr)pos;

loop:
    switch ((c = *(p++))) {
        case 0:
            pos = (char*)p - 1;
            return c;
        case '\\':
backslash:
            if (p[0] == CR && (!copts.multibyteaware || !COS_IsMultiByte(str, p - 1))) {
                if (countNewlines) {
                    foundnl();
                } else {
                    prepnextstringchar_foundnl = TRUE;
                }
                if (p[1] == LF) {
                    p += 2;
                } else {
                    p += 1;
                }
                goto loop;
            }
            pos = (char*)p;
            return c;
        case '?':
            if (copts.trigraphs && p[0] == '?') {
                switch (p[1]) {
                    case '=':
                        pos = (char*)p + 2;
                        return '#';
                    case '/':
                        c = '\\';
                        p += 2;
                        goto backslash;
                    case '\'':
                        pos = (char*)p + 2;
                        return '^';
                    case '(':
                        pos = (char*)p + 2;
                        return '[';
                    case ')':
                        pos = (char*)p + 2;
                        return ']';
                    case '!':
                        pos = (char*)p + 2;
                        return '|';
                    case '<':
                        pos = (char*)p + 2;
                        return '{';
                    case '>':
                        pos = (char*)p + 2;
                        return '}';
                    case '-':
                        pos = (char*)p + 2;
                        return '~';
                }
            }
            pos = (char*)p;
            return c;
        default:
            pos = (char*)p;
            return c;
    }
}

void CPrep_MatchChar(char ch, Boolean countNewlines) {
    char* p;
    char* start;
    char c;
    Boolean haveBackslash;

    p = start = pos;
    haveBackslash = FALSE;

loop:
    if (!(c = *(p++))) {
        if (tokenstacklevel > 0 || p >= prep_file_end) {
            CPrep_Error(ERR_UNEXPECTED_END_FILE);
        } else if (ch == '"') {
            CPrep_Error(ERR_ILLEGAL_STRING_CONSTANT);
        } else if (ch == '\'') {
            CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
        }
        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
        pos = p - 1;
        return;
    }

    if (c == CR) {
        if (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1)) {
            if (countNewlines) {
                foundnl();
            }
            if (*p == LF) {
                p++;
            }
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
            pos = p;
            return;
        }
        haveBackslash = FALSE;
        goto loop;
    }

    if (c == '?' && p[0] == '?' && copts.trigraphs) {
        switch (p[1]) {
            case '!':
            case '\'':
            case '(':
            case ')':
            case '-':
            case '<':
            case '=':
            case '>':
                p += 2;
                haveBackslash = FALSE;
                goto loop;
            case '/':
                p += 2;
                goto backslash;
        }
    }

    if (c == '\\' && !haveBackslash && (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1))) {
backslash:
        if (*p == CR) {
            if (countNewlines) {
                foundnl();
            }
            if (*(++p) == LF) {
                p++;
            }
            haveBackslash = FALSE;
        } else {
            haveBackslash = TRUE;
        }
        goto loop;
    }

    if (c == ch && !haveBackslash) {
        pos = p;
        return;
    }
    haveBackslash = FALSE;
    goto loop;
}

char* CPrep_MatchChar2(char* start, char ch, Boolean countNewlines) {
    char* p;
    char c;
    Boolean haveBackslash;

    p = start;
    haveBackslash = FALSE;

loop:
    if (!(c = *(p++))) {
        if (tokenstacklevel > 0 || p >= prep_file_end) {
            CPrep_Error(ERR_UNEXPECTED_END_FILE);
        } else if (ch == '"') {
            CPrep_Error(ERR_ILLEGAL_STRING_CONSTANT);
        } else if (ch == '\'') {
            CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
        }
        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
        return p - 1;
    }

    if (c == CR) {
        if (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1)) {
            if (countNewlines) {
                foundnl();
            }
            if (*p == LF) {
                p++;
            }
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
            return p;
        }
        haveBackslash = FALSE;
        goto loop;
    }

    if (c == '?' && p[0] == '?' && copts.trigraphs) {
        switch (p[1]) {
            case '!':
            case '\'':
            case '(':
            case ')':
            case '-':
            case '<':
            case '=':
            case '>':
                p += 2;
                haveBackslash = FALSE;
                goto loop;
            case '/':
                p += 2;
                goto backslash;
        }
    }

    if (c == '\\' && !haveBackslash && (!copts.multibyteaware || !COS_IsMultiByte(start, p - 1))) {
backslash:
        if (*p == CR) {
            if (countNewlines) {
                foundnl();
            }
            if (*(++p) == LF) {
                p++;
            }
            haveBackslash = FALSE;
        } else {
            haveBackslash = TRUE;
        }
        goto loop;
    }

    if (c == ch && !haveBackslash) {
        return p;
    } else {
        haveBackslash = FALSE;
        goto loop;
    }
}

#if !MWCCPSP
short prepcurchar(void) {
    char* save_pos;
    short t;

    save_pos = pos;
    t = prepnextchar();
    nextcharpos = pos;
    pos = save_pos;

    return t;
}
#endif

static short prepcurstringchar(StringPtr str) {
    char* save_pos;
    short t;

    save_pos = pos;
    prepnextstringchar_foundnl = FALSE;
    t = prepnextstringchar(str, FALSE);
    nextcharpos = pos;
    pos = save_pos;

    return t;
}

static void prepcurstringchar_skip(void) {
    pos = nextcharpos;
    if (prepnextstringchar_foundnl) {
        foundnl();
    }
}

#if MWCCPSP
// 3.0.1: no length limit; the buffer grows 1 KB at a time.
char* ReadIdentifier(const char* p) {
    char buf[0x400];
    unsigned int c;
    const char* start;
    int cap;
    char* dst;
    char* grown;
    int len;

    start = p;
    cap = sizeof(buf) - 1;
    dst = buf;
    len = 0;
    for (;;) {
        c = (unsigned char)*p;
        if (cprep_idarray[(unsigned char)c]) {
            if (len >= cap) {
                grown = lalloc(cap + 0x400);
                memcpy(grown, dst, cap);
                cap += 0x400;
                dst = grown;
            }
            dst[len++] = c;
            p++;
        } else if ((unsigned char)c == '\\' &&
                   p[1] == CR &&
                   (!copts.multibyteaware || !COS_IsMultiByte(start, p))) {
            if (p[2] == LF) {
                p += 3;
            } else {
                p += 2;
            }
            foundnl();
        } else {
            break;
        }
    }

    dst[len] = 0;
    tkidentifier = GetHashNameNodeExport(dst);
    return (char*)p;
}
#else
char* ReadIdentifier(const char* p) {
    unsigned char buf[256];
    const char* start;
    int len;

    start = p;
    len = 0;
    for (;;) {
        if (cprep_idarray[(unsigned char)*p]) {
            if (len < 255) {
                buf[len++] = *p;
            }
            p++;
        } else {
            if (copts.multibyteaware) {
                if ((unsigned char)*p == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                    foundnl();
                } else {
                    break;
                }
            } else {
                if ((unsigned char)*p == '\\' && p[1] == CR) {
                    if (p[2] == LF) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                    foundnl();
                } else {
                    break;
                }
            }
        }
    }

    buf[len] = 0;
    tkidentifier = GetHashNameNodeExport((char*)buf);
    return (char*)p;
}
#endif

#if MWCCPSP
// 3.0.1: consume the character prepcurchar() just returned (it was line 623
// of the original file; the name is not known). Inlined at every use in
// this file; CPrep_Define calls it.
void skipcurchar(short c) {
    if (prepnextchar() != c) {
        CError_FATAL(623);
    }
}
#define SKIP_PEEKED(c) skipcurchar(c)

#endif
#if MWCCPSP
// 3.0.1 reads the suffix itself, returns the literal kind (ATOM_*) and
// falls back to the 128-bit type before giving up
static short intsuffix(Boolean allowUnsigned) {
    Boolean is_unsigned;
    Boolean is_long;
    Boolean is_longlong;
    int t;

    is_unsigned = is_long = is_longlong = FALSE;
    t = prepcurchar();
    switch (t) {
        case 'u':
        case 'U':
            SKIP_PEEKED(t);
            is_unsigned = TRUE;
            t = prepcurchar();
            if (t == 'l' || t == 'L') {
                SKIP_PEEKED(t);
                is_long = TRUE;
                t = prepcurchar();
                if (copts.longlong && (t == 'l' || t == 'L')) {
                    SKIP_PEEKED(t);
                    is_longlong = TRUE;
                    t = prepcurchar();
                }
            }
            break;
        case 'l':
        case 'L':
            SKIP_PEEKED(t);
            is_long = TRUE;
            t = prepcurchar();
            if (t == 'u' || t == 'U') {
                SKIP_PEEKED(t);
                is_unsigned = TRUE;
                t = prepcurchar();
            } else if (copts.longlong && (t == 'l' || t == 'L')) {
                SKIP_PEEKED(t);
                is_longlong = TRUE;
                t = prepcurchar();
                if (t == 'u' || t == 'U') {
                    SKIP_PEEKED(t);
                    is_unsigned = TRUE;
                    t = prepcurchar();
                }
            }
            break;
        case 'i':
        case 'I':
            if (copts.cpp_extensions && !copts.ANSIstrict && copts.longlong) {
                SKIP_PEEKED(t);
                t = prepcurchar();
                if (t != '6') {
                    CPrep_Error(ERR_ILLEGAL_TOKEN);
                } else {
                    SKIP_PEEKED(t);
                    t = prepcurchar();
                    if (t != '4') {
                        CPrep_Error(ERR_ILLEGAL_TOKEN);
                    } else {
                        SKIP_PEEKED(t);
                        t = prepcurchar();
                        is_long = is_longlong = TRUE;
                    }
                }
            }
            break;
        case 'b':
        case 'B':
        case 'f':
        case 'F':
#if MWCCPS2 // b210 (0x46BF20): also the VU0 field letters
        case 'w':
        case 'W':
        case 'x':
        case 'X':
        case 'y':
        case 'Y':
        case 'z':
        case 'Z':
#endif
#if V301_BEFORE(205) // b145, b198, PSP b201
            if (InlineAsm_gccmode) {
#else
            if (preprocessing_only || InlineAsm_gccmode) {
#endif
                return ATOM_INT;
            }
            break;
    }

#if MWCCPS2
    // b210: a trailing letter is only reported when preprocessing, and not
    // for the field/label letters
    if ((t >= 'a' && t <= 'z') || (t >= 'A' && t <= 'Z') || (t == '_') || (t >= '0' && t <= '9')) {
        if (preprocessing_only &&
            t != 'x' &&
            t != 'X' &&
            t != 'y' &&
            t != 'Y' &&
            t != 'z' &&
            t != 'Z' &&
            t != 'w' &&
            t != 'W' &&
            t != 'b' &&
            t != 'B' &&
            t != 'f' &&
            t != 'F') {
            CPrep_Error(ERR_ILLEGAL_TOKEN);
        }
    }
#else
    if ((t >= 'a' && t <= 'z') || (t >= 'A' && t <= 'Z') || (t == '_') || (t >= '0' && t <= '9')) {
        CPrep_Error(ERR_ILLEGAL_TOKEN);
    }
#endif

    if (!is_longlong && !is_long) {
        if (!is_unsigned && CInt64_IsInRange(tkintconst, stsignedint.size)) {
            return ATOM_INT;
        }
        if ((allowUnsigned || is_unsigned) && CInt64_IsInURange(tkintconst, stunsignedint.size)) {
            return ATOM_UINT;
        }
    }
    if (!is_longlong) {
        if (!is_unsigned && CInt64_IsInRange(tkintconst, stsignedlong.size)) {
            return ATOM_LONG;
        }
        if (CInt64_IsInURange(tkintconst, stunsignedlong.size)) {
            return ATOM_ULONG;
        }
    }
    if (copts.longlong) {
        if (!is_unsigned && CInt64_IsInRange(tkintconst, stsignedlonglong.size)) {
            return ATOM_LONGLONG;
        }
        if (CInt64_IsInURange(tkintconst, stsignedlonglong.size)) {
            return ATOM_ULONGLONG;
        }
    }
    if (CInt64_IsInRange(tkintconst, stint128.size)) {
        return ATOM_INT128;
    }
    CError_Error(ERR_NUMBER_OUT_RANGE);
    tkintconst = cint64_zero;
    return ATOM_INT;
}
#else
static short intsuffix(short t, Boolean allowUnsigned) {
    Boolean is_unsigned;
    Boolean is_long;
    Boolean is_longlong;

    is_unsigned = is_long = is_longlong = FALSE;
    switch (t) {
        case 'u':
        case 'U':
            is_unsigned = TRUE;
            pos = nextcharpos;
            t = prepcurchar();
            if (t == 'l' || t == 'L') {
                is_long = TRUE;
                pos = nextcharpos;
                t = *pos;
                if (copts.longlong) {
                    pos = nextcharpos;
                    t = prepcurchar();
                    if (t == 'l' || t == 'L') {
                        is_longlong = TRUE;
                        pos = nextcharpos;
                        t = *pos;
                    }
                }
            }
            break;
        case 'l':
        case 'L':
            is_long = TRUE;
            pos = nextcharpos;
            t = prepcurchar();
            if (t == 'u' || t == 'U') {
                is_unsigned = TRUE;
                pos = nextcharpos;
                t = *pos;
            } else if (copts.longlong && (t == 'l' || t == 'L')) {
                is_longlong = TRUE;
                pos = nextcharpos;
                t = prepcurchar();
                if (t == 'u' || t == 'U') {
                    is_unsigned = TRUE;
                    pos = nextcharpos;
                    t = *pos;
                }
            }
            break;
        case 'i':
        case 'I':
            if (copts.cpp_extensions && !copts.ANSIstrict && copts.longlong) {
                pos = nextcharpos;
                t = prepcurchar();
                if (t == '6') {
                    pos = nextcharpos;
                    t = prepcurchar();
                    if (t == '4') {
                        is_long = is_longlong = TRUE;
                        pos = nextcharpos;
                        t = *pos;
                    }
                }
            }
            break;
        case 'b':
        case 'B':
        case 'f':
        case 'F':
            if (InlineAsm_gccmode) {
                return IT_INT;
            }
            break;
    }

#if MWCC_OLD
    // b69 (0x4789A0): a letter after the number is only an error when
    // preprocessing, and not w..z (VU field letters); the compiler takes it as
    // the next token (an asm `1f`)
    if ((
            (t >= 'a' && t <= 'z') || (t >= 'A' && t <= 'Z') || (t == '_') || (t >= '0' && t <= '9')
        ) &&
        preprocessing_only &&
        (UInt16)(t - 'w') > 3 &&
        (UInt16)(t - 'W') > 3) {
#else
    if ((t >= 'a' && t <= 'z') || (t >= 'A' && t <= 'Z') || (t == '_') || (t >= '0' && t <= '9')) {
#endif
        CPrep_Error(ERR_ILLEGAL_TOKEN);
    }

    if (!is_longlong && !is_long) {
        if (!is_unsigned && CInt64_IsInRange(tkintconst, stsignedint.size)) {
            return IT_INT;
        }
        if ((allowUnsigned || is_unsigned) && CInt64_IsInURange(tkintconst, stunsignedint.size)) {
            return IT_UINT;
        }
    }
    if (!is_longlong) {
        if (!is_unsigned && CInt64_IsInRange(tkintconst, stsignedlong.size)) {
            return IT_LONG;
        }
        if (CInt64_IsInURange(tkintconst, stunsignedlong.size)) {
            return IT_ULONG;
        }
    }
    if (copts.longlong) {
        if (!is_unsigned && CInt64_IsInRange(tkintconst, stsignedlonglong.size)) {
            return IT_LONGLONG;
        }
        if (CInt64_IsInURange(tkintconst, stsignedlonglong.size)) {
            return IT_ULONGLONG;
        }
    }
#if MWCC_OLD
    // b69 0x478B80: then the 16-byte integer (atom 13)
    if (CInt64_IsInRange(tkintconst, stint128.size)) {
        return ATOM_INT128;
    }
#endif
    CError_Error(ERR_NUMBER_OUT_RANGE);
    tkintconst = cint64_zero;
    return IT_INT;
}
#endif
#if MWCCPSP

#define FLOATSUFFIX() floatsuffix()
#endif

#if MWCC_OLD
// b69 0x478BE0: the float atoms follow ATOM_INT128 (14, 16, 17)
#define F_FLOAT ATOM_FLOAT
#define F_DOUBLE ATOM_DOUBLE
#define F_LONGDOUBLE ATOM_LONGDOUBLE
#endif
#if MWCCPSP
// 3.0.1 reads the suffix itself and returns the literal kind (ATOM_*)
static short floatsuffix(void) {
    short token;
    short whichtype;

    token = prepcurchar();
    switch (token) {
        case 'f':
        case 'F':
            SKIP_PEEKED(token);
            token = prepcurchar();
            whichtype = ATOM_FLOAT;
            if (stfloat.size != stlongdouble.size) {
                tkfloatconst = CMach_CalcFloatConvert(TYPE(&stfloat), tkfloatconst);
            }
            break;
        case 'l':
        case 'L':
            SKIP_PEEKED(token);
            token = prepcurchar();
            whichtype = ATOM_LONGDOUBLE;
            break;
        case 'd':
        case 'D':
            if (!copts.ANSIstrict) {
                SKIP_PEEKED(token);
                token = prepcurchar();
                whichtype = ATOM_DOUBLE;
                if (stdouble.size != stlongdouble.size) {
                    tkfloatconst = CMach_CalcFloatConvert(TYPE(&stdouble), tkfloatconst);
                }
            }
            break;
        default:
            if (copts.float_constants) {
                whichtype = ATOM_FLOAT;
                if (stfloat.size != stlongdouble.size) {
                    tkfloatconst = CMach_CalcFloatConvert(TYPE(&stfloat), tkfloatconst);
                }
            } else {
                whichtype = ATOM_DOUBLE;
                if (stdouble.size != stlongdouble.size) {
                    tkfloatconst = CMach_CalcFloatConvert(TYPE(&stdouble), tkfloatconst);
                }
            }
    }

    if ((token >= 'a' && token <= 'z') ||
        (token >= 'A' && token <= 'Z') ||
        (token == '_') ||
        (token >= '0' && token <= '9')) {
        CPrep_Error(ERR_ILLEGAL_TOKEN);
        whichtype = ATOM_DOUBLE;
    }

    return whichtype;
}
#else
static short floatsuffix(short token) {
    short whichtype;

    switch (token) {
        case 'f':
        case 'F':
            pos = nextcharpos;
            token = *pos;
#if MWCC_OLD
            whichtype = F_FLOAT;
#else
            whichtype = IT_FLOAT;
#endif
            if (stfloat.size != stlongdouble.size) {
                tkfloatconst = CMach_CalcFloatConvert(TYPE(&stfloat), tkfloatconst);
            }
            break;
        case 'l':
        case 'L':
            pos = nextcharpos;
            token = *pos;
#if MWCC_OLD
            whichtype = F_LONGDOUBLE;
#else
            whichtype = IT_LONGDOUBLE;
#endif
            break;
        case 'd':
        case 'D':
            if (!copts.ANSIstrict) {
                pos = nextcharpos;
                token = *pos;
#if MWCC_OLD
                whichtype = F_DOUBLE;
#else
                whichtype = IT_DOUBLE;
#endif
                if (stdouble.size != stlongdouble.size) {
                    tkfloatconst = CMach_CalcFloatConvert(TYPE(&stdouble), tkfloatconst);
                }
            }
            break;
        default:
            if (copts.float_constants) {
#if MWCC_OLD
                whichtype = F_FLOAT;
#else
                whichtype = IT_FLOAT;
#endif
                if (stfloat.size != stlongdouble.size) {
                    tkfloatconst = CMach_CalcFloatConvert(TYPE(&stfloat), tkfloatconst);
                }
            } else {
#if MWCC_OLD
                whichtype = F_DOUBLE;
#else
                whichtype = IT_DOUBLE;
#endif
                if (stdouble.size != stlongdouble.size) {
                    tkfloatconst = CMach_CalcFloatConvert(TYPE(&stdouble), tkfloatconst);
                }
            }
    }

    if ((token >= 'a' && token <= 'z') ||
        (token >= 'A' && token <= 'Z') ||
        (token == '_') ||
        (token >= '0' && token <= '9')) {
        CPrep_Error(ERR_ILLEGAL_TOKEN);
#if MWCC_OLD
        whichtype = F_DOUBLE;
#else
        whichtype = IT_DOUBLE;
#endif
    }

    return whichtype;
}
#endif

static short tohex(short token) {
    if (token >= '0' && token <= '9') {
        return token - '0';
    }
    if (token >= 'a' && token <= 'f') {
        return token - 'a' + 10;
    }
    if (token >= 'A' && token <= 'F') {
        return token - 'A' + 10;
    }
    return -1;
}

#if MWCCPSP
// 3.0.1 (0x4600C0): \u and \U universal character names; C99 mode rejects
// unknown escapes
static SInt32 nextchar(StringPtr str) {
    short tmpchr;
    SInt32 chr_max;
    Boolean out_of_bounds;
    SInt32 chr;
    short i;
    short t;

    chr_max = 0xFF;
    if (widestring) {
        chr_max = 0xFFFF;
    }

    was_escchar = FALSE;
    t = prepnextstringchar(str, TRUE);

    if (t != '\\' || (copts.multibyteaware && COS_IsMultiByte(str, pos - 1))) {
        chr = t;
    } else {
        was_escchar = TRUE;
        switch ((t = prepnextstringchar(str, TRUE))) {
            case 'a':
                return 7;
            case 'b':
                return 8;
            case 't':
                return 9;
            case 'v':
                return 11;
            case 'f':
                return 12;
            case 'n':
                if (copts.mpwc_newline) {
                    return CR;
                } else {
                    return LF;
                }
            case 'r':
                if (copts.mpwc_newline) {
                    return LF;
                } else {
                    return CR;
                }
            case 'e':
                return 27;
            case 'x':
                chr = tohex(prepnextstringchar(str, TRUE));
                if (chr == -1) {
                    CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                    return ' ';
                }
                out_of_bounds = FALSE;
                while (tohex((tmpchr = prepcurstringchar(str))) != -1) {
                    chr = (chr << 4) + tohex(tmpchr);
                    prepcurstringchar_skip();
                    if (chr & ~chr_max) {
                        out_of_bounds = TRUE;
                    }
                }
                if (out_of_bounds) {
                    CError_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                }
                break;
#if V301_SINCE(219) // b210 (PS2 and PSP) has no universal character names
            case 'u':
                chr_max = 0xFFFF;
                chr = tohex(prepnextstringchar(str, TRUE));
                if (chr == -1) {
                    CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                    return ' ';
                }
                out_of_bounds = FALSE;
                while (tohex((tmpchr = prepcurstringchar(str))) != -1) {
                    chr = (chr << 4) + tohex(tmpchr);
                    prepcurstringchar_skip();
                    if (chr & ~chr_max) {
                        out_of_bounds = TRUE;
                    }
                }
                if (out_of_bounds) {
                    CError_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                }
                break;
            case 'U':
                chr_max = 0xFFFFFFFF;
                chr = tohex(prepnextstringchar(str, TRUE));
                if (chr == -1) {
                    CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                    return ' ';
                }
                out_of_bounds = FALSE;
                while (tohex((tmpchr = prepcurstringchar(str))) != -1) {
                    chr = (chr << 4) + tohex(tmpchr);
                    prepcurstringchar_skip();
                    if (chr & ~chr_max) {
                        out_of_bounds = TRUE;
                    }
                }
                if (out_of_bounds) {
                    CError_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                }
                break;
#endif
            default:
                if (t >= '0' && t <= '7') {
                    out_of_bounds = FALSE;
                    i = 1;
                    chr = t - '0';
                    while (i < 3 && (tmpchr = prepcurstringchar(str)) >= '0' && tmpchr <= '7') {
                        chr = (chr << 3) + tmpchr - '0';
                        prepcurstringchar_skip();
                        if (chr & ~chr_max) {
                            out_of_bounds = TRUE;
                        }
                        i++;
                    }
                    if (out_of_bounds) {
                        CError_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                    }
                } else {
                    if (copts.c9x && t != '\\' && t != '\'' && t != '?' && t != '"') {
                        CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                    }
                    chr = t;
                }
        }
    }

    if (chr_max == 0xFF) {
        return (char)(chr & chr_max);
    } else {
        return (chr & chr_max);
    }
}
#else
static SInt32 nextchar(StringPtr str) {
    short tmpchr;
    SInt32 chr_max;
    Boolean out_of_bounds;
    SInt32 chr;
    short i;
    short t;

    chr_max = 0xFF;
    if (widestring) {
        chr_max = 0xFFFF;
    }

    was_escchar = FALSE;
    t = prepnextstringchar(str, TRUE);

    if (t == '\\' && (!copts.multibyteaware || !COS_IsMultiByte(str, pos - 1))) {
        was_escchar = TRUE;
        switch ((t = prepnextstringchar(str, TRUE))) {
            case 'a':
                return 7;
            case 'b':
                return 8;
            case 't':
                return 9;
            case 'v':
                return 11;
            case 'f':
                return 12;
            case 'n':
                if (copts.mpwc_newline) {
                    return CR;
                } else {
                    return LF;
                }
            case 'r':
                if (copts.mpwc_newline) {
                    return LF;
                } else {
                    return CR;
                }
            case 'e':
                return 27;
            case 'x':
                chr = tohex(prepnextstringchar(str, TRUE));
                if (chr == -1) {
                    CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                    return ' ';
                }
                out_of_bounds = FALSE;
                while (tohex((tmpchr = prepcurstringchar(str))) != -1) {
                    chr = (chr << 4) + tohex(tmpchr);
                    prepcurstringchar_skip();
                    if (chr & ~chr_max) {
                        out_of_bounds = TRUE;
                    }
                }
                if (out_of_bounds) {
                    CError_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                }
                break;
            default:
                if (t >= '0' && t <= '7') {
                    out_of_bounds = FALSE;
                    i = 1;
                    chr = t - '0';
                    while (i < 3 && (tmpchr = prepcurstringchar(str)) >= '0' && tmpchr <= '7') {
                        chr = (chr << 3) + tmpchr - '0';
                        prepcurstringchar_skip();
                        if (chr & ~chr_max) {
                            out_of_bounds = TRUE;
                        }
                        i++;
                    }
                    if (out_of_bounds) {
                        CError_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                    }
                } else {
                    chr = t;
                }
        }
    } else {
        chr = t;
    }

    if (chr_max == 0xFF) {
        return (char)(chr & chr_max);
    } else {
        return (chr & chr_max);
    }
}
#endif

StringPtr CPrep_SkipNewComment(StringPtr str) {
    StringPtr p;

    p = str;
    while (1) {
        switch (*(p++)) {
            case 0:
                if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                    CPrep_SkipNewCommentChar = 0;
                    return p - 1;
                }
                p[-1] = ' ';
                continue;

            case CR:
                CPrep_SkipNewCommentChar = CR;
                return p;

            case '\\':
                if (copts.multibyteaware && COS_IsMultiByte(str, p - 1)) {
                    continue;
                }
#if MWCC_OLD && !MWCC_OLD_011126_LINE
                if (InlineAsm_gccmode && *p == 'n') {
                    CPrep_SkipNewCommentChar = *++p;
                    return p;
                }
#endif

                if (*p == CR) {
                    ++p;
                    foundnl();
                }

                if (*p == LF) {
                    p++;
                }
                continue;

#if MWCC_OLD && !MWCC_OLD_011126_LINE
            // (neither this nor the \n escape in 011126, 0x4791A0)
            // b69 (0x479010): in a GCC asm string a comment ends at a line
            // feed, the string's end or a \n escape (whose next character
            // becomes the skip character)
            case LF:
                if (InlineAsm_gccmode) {
                    CPrep_SkipNewCommentChar = CR;
                    return p - 1;
                }
                continue;
#endif
#if !MWCCPSP // no GCC asm string check in 3.0.1
            case '"':
                if (InlineAsm_gccmode) {
                    CPrep_SkipNewCommentChar = CR;
                    return p - 1;
                }
                continue;
#endif
        }
    }
}

Boolean skipendoflinematch(StringPtr str, short token) {
    StringPtr start;

    start = str - 1;
    pos = (char*)start;

    while (1) {
        switch (*(str++)) {
            case 0:
            case CR:
                pos = (char*)str - 1;
                return FALSE;

            case '"':
                if (token == '"') {
                    pos = (char*)str;
                    return TRUE;
                }
                break;

            case '\'':
                if (token == '\'') {
                    pos = (char*)str;
                    return TRUE;
                }
                break;

            case '\\':
                if (copts.multibyteaware && COS_IsMultiByte(start, str - 1)) {
                    continue;
                }

                switch (*(str++)) {
                    case 0:
                        pos = (char*)str - 1;
                        return FALSE;

                    case CR:
                        foundnl();
                        if (*str == LF) {
                            str++;
                        }
                        break;
                }
                break;

            case '?':
                if (copts.trigraphs && str[0] == '?' && str[1] == '/' && str[2] == CR) {
                    foundnl();
                    str += 3;
                }
                break;
        }
    }
}

#if !MWCC_ARM // b137: CPrep.c (0x466DC0)
void skipendofline(void) {
    StringPtr start;
    StringPtr p;
    short ch;

    start = (StringPtr)pos;
    p = (StringPtr)pos;

    while (1) {
        switch (*(p++)) {
            case 0:
            case CR:
                pos = (char*)p - 1;
                return;

            case '"':
                if (!skipendoflinematch(p, '"')) {
                    return;
                }
                p = (StringPtr)pos;
                break;

            case '\'':
                if (!skipendoflinematch(p, '\'')) {
                    return;
                }
                p = (StringPtr)pos;
                break;

            case '/':
                if (copts.multibyteaware) {
                    while (*p == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                        foundnl();
                        if (p[2] == LF) {
                            p += 3;
                        } else {
                            p += 2;
                        }
                    }
                } else {
                    while (*p == '\\' && p[1] == CR) {
                        foundnl();
                        if (p[2] == LF) {
                            p += 3;
                        } else {
                            p += 2;
                        }
                    }
                }

#if MWCCPSP // 3.0.1: // comments in strict C99 too
                if (*p == '/' && (!copts.ANSIstrict || copts.cplusplus || copts.c9x)) {
#else
                if (*p == '/' && (!copts.ANSIstrict || copts.cplusplus)) {
#endif
                    pos = (char*)CPrep_SkipNewComment(p + 1);
                    if (CPrep_SkipNewCommentChar == CR) {
                        pos--;
                    }
                    return;
                }

                if (*p == '*') {
                    pos = (char*)p - 1;
                    spaceskip = TRUE;
                    p++;
                    while (1) {
                        if ((ch = *(p++)) == 0) {
                            if (tokenstacklevel > 0 || p >= (StringPtr)prep_file_end) {
                                pos = (char*)p - 1;
                                CPrep_Error(ERR_UNTERMINATED_COMMENT);
                                return;
                            }
                            p[-1] = ' ';
                        }

                        if (ch == '*') {
                            if (copts.multibyteaware) {
                                while (*p == '\\' && !COS_IsMultiByte(start, p) && p[1] == CR) {
                                    foundnl();
                                    if (p[2] == LF) {
                                        p += 3;
                                    } else {
                                        p += 2;
                                    }
                                }
                            } else {
                                while (*p == '\\' && p[1] == CR) {
                                    foundnl();
                                    if (p[2] == LF) {
                                        p += 3;
                                    } else {
                                        p += 2;
                                    }
                                }
                            }

                            if (*p == '/') {
                                p++;
                                break;
                            }
                        }

                        if (ch == CR) {
                            foundnl();
                        }
                    }
                }
                break;

            case '\\':
                if (copts.multibyteaware && COS_IsMultiByte(start, p - 1)) {
                    continue;
                }

                if (*p == CR) {
                    foundnl();
                    if (p[1] == LF) {
                        p += 2;
                    } else {
                        p += 1;
                    }
                }
                break;

            case '?':
                if (copts.trigraphs && p[0] == '?' && p[1] == '/' && p[2] == CR) {
                    foundnl();
                    p += 3;
                }
                break;
        }
    }
}
#endif

void CPrep_SkipAsmComment(void) {
    Boolean save_macrocheck = macrocheck;
    skipendofline();
    macrocheck = save_macrocheck;
}

static short tille(void) {
    return TK_ILLEGAL;
}

static short tcret(void) {
    newline();
    if (cprep_eoltokens) {
        return TK_EOL;
    } else {
        return 0;
    }
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (55)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (38)
#endif
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -2 // b145 asserts
#endif
#undef CError_P210_SHIFT
#define CError_P210_SHIFT -28 // b210 asserts
#undef CError_P201_SHIFT
#define CError_P201_SHIFT -2 // b201 asserts
static short tapos(short _t) {
    SInt32 t;
    int t2;
    int i;
    StringPtr start;
    UInt32 maxvalue;
    int bytecount;
    CInt64 newBits;
    CInt64 val;

    start = (StringPtr)pos;
    t = nextchar((StringPtr)pos);
    if ((t == '\'' || t == 0 || t == CR) && !was_escchar) {
        CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
        tkintconst = cint64_zero;
        tksize = IT_INT;
        return TK_INTCONST;
    }

    t2 = nextchar(start);
    if (t2 == '\'' && !was_escchar) {
        if (widestring) {
            switch (stwchar.size) {
                case 1:
                    CInt64_SetULong(&tkintconst, t & 0xFF);
                    tksize = copts.cplusplus ? IT_SCHAR : IT_INT;
                    break;
                case 2:
                    CInt64_SetULong(&tkintconst, t & 0xFFFF);
                    tksize = IT_UINT;
                    break;
                case 4:
                    CInt64_SetULong(&tkintconst, (UInt32)t);
                    tksize = IT_UINT;
                    break;
                default:
#if MWCCPS2
                    CError_FATAL(1488);
#elif MWCCPSP
                    CError_FATAL(1516);
#else
                        CError_FATAL(1393);
#endif
            }
        } else {
            if (copts.unsigned_char) {
                t &= 0xFF;
            }
            CInt64_SetLong(&tkintconst, t);
            tksize = copts.cplusplus ? IT_SCHAR : IT_INT;
        }
    } else {
        if (widestring) {
            switch (stwchar.size) {
                case 1:
                    CInt64_SetULong(&val, 8);
                    maxvalue = 0xFF;
                    bytecount = 1;
                    break;
                case 2:
                    CInt64_SetULong(&val, 16);
                    maxvalue = 0xFFFF;
                    bytecount = 2;
                    break;
                case 4:
                    CInt64_SetULong(&val, 32);
                    maxvalue = 0xFFFFFFFF;
                    bytecount = 4;
                    break;
                default:
#if MWCCPS2
                    CError_FATAL(1526);
#elif MWCCPSP
                    CError_FATAL(1554);
#else
                        CError_FATAL(1431);
#endif
            }
        } else {
            CInt64_SetULong(&val, 8);
            maxvalue = 0xFF;
            bytecount = 1;
        }

        CInt64_SetULong(&tkintconst, t & maxvalue);
        i = bytecount;

        while (1) {
            if ((t2 == 0 || t2 == CR) && !was_escchar) {
                CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                break;
            }

            CInt64_SetULong(&newBits, t2 & maxvalue);
            tkintconst = CInt64_Or(CInt64_Shl(tkintconst, val), newBits);
            i += bytecount;

            t2 = nextchar(start);
            if (t2 == '\'' && !was_escchar) {
                break;
            }

#if OLD_IS(OLD_233)
            // 2.3.3 keeps a multi-character constant to an int's four bytes (011126 on: a long long's)
            if (i >= stunsignedint.size) {
#else
            if (i >= stunsignedlonglong.size) {
#endif
                CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                break;
            }
        }

        if (i <= stunsignedint.size && stunsignedint.size < stunsignedlong.size) {
            tksize = IT_UINT;
        } else if (i <= stunsignedlong.size) {
            tksize = IT_ULONG;
        } else {
            tksize = IT_ULONGLONG;
        }
    }

    return TK_INTCONST;
}
#undef CError_P201_SHIFT
#define CError_P201_SHIFT 0
#undef CError_P210_SHIFT
#define CError_P210_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0

#endif

static short tquot(short t) {
    Type* type;
    char* string_ptr;
#if V301_SINCE(219) // b210 (PS2 and PSP) keeps the character in a short
    SInt32 c;
#else
    short c;
#endif
    StringPtr save_pos;
    SInt32 size;
    StringPtr start_pos;
    CInt64 ch64;

    start_pos = (StringPtr)pos;
    at_linestart = FALSE;
    if (cprep_nostring) {
        return '"';
    }

    string_ptr = *stringmem;
    ispascalstring = FALSE;
    size = 0;
    if (widestring) {
        type = TYPE(&stwchar);
    } else {
        type = TYPE(&stchar);
    }

    if (prepcurstringchar(start_pos) == '\\') {
        save_pos = (StringPtr)pos;
        prepcurstringchar_skip();
        if (prepcurstringchar(start_pos) == 'p') {
            prepcurstringchar_skip();
            ispascalstring = TRUE;
            string_ptr += type->size;
        } else {
            pos = (char*)save_pos;
        }
    }

    while (1) {
        c = nextchar(start_pos);
        if ((c == '"' || c == CR || c == 0) && !was_escchar) {
            if (c == 0 && (tokenstacklevel > 0 || pos >= prep_file_end)) {
                CPrep_Error(ERR_UNEXPECTED_END_FILE);
            } else if (c != '"') {
                CPrep_Error(ERR_ILLEGAL_STRING_CONSTANT);
            }
            break;
        }
        if ((size + type->size) >= maxstringsize) {
            SInt32 offset = string_ptr - *stringmem;
            if (!COS_ResizeHandle(stringmem, maxstringsize += 256)) {
                CError_NoMem();
            }
            string_ptr = *stringmem + offset;
        }
        if (type->size != 1) {
            CInt64_SetLong(&ch64, c);
            CMach_InitIntMem(type, ch64, string_ptr);
            string_ptr += type->size;
            size += type->size;
        } else {
            *string_ptr = c;
            string_ptr++;
            size++;
        }
    }

    if (ispascalstring) {
        if (size > 255 && type->size == 1) {
            CPrep_Error(ERR_STRING_TOO_LONG);
            size = 255;
        }
        CInt64_SetLong(&ch64, size / type->size);
        CMach_InitIntMem(type, ch64, *stringmem);
        size += type->size;
    } else {
        if ((size + 1) >= maxstringsize) {
            if (!COS_ResizeHandle(stringmem, maxstringsize += 256)) {
                CError_NoMem();
            }
        }
        CMach_InitIntMem(type, cint64_zero, *stringmem + size);
        size += type->size;
    }

    tksize = size;
    tkstring = galloc(size);
    memcpy(tkstring, *stringmem, tksize);

    if (widestring) {
        c = TK_STRING_WIDE;
    } else {
        c = TK_STRING;
    }
    return (short)c;
}

static short thash(void) {
    if (at_linestart) {
        preprocessor();
        return 0;
    }
    return '#';
}

static short tmult(void) {
    at_linestart = FALSE;
    if (prepcurchar() == '=') {
#if MWCCPSP
        SKIP_PEEKED('=');
#else
        pos = nextcharpos;
#endif
        return TK_MULT_ASSIGN;
    }
    return '*';
}

#if MWCCPSP
static short tcolo(void) {
    char t2;
    at_linestart = FALSE;
    if (!copts.cplusplus && !copts.c9x) {
        return ':';
    }
    t2 = prepcurchar();
    if (t2 == ':') {
        if (copts.cplusplus) {
            SKIP_PEEKED(t2);
            return TK_COLON_COLON;
        }
    } else if (t2 == '>' && !preprocessing_only) {
        SKIP_PEEKED(t2);
        return ']';
    }
    return ':';
}
#else
static short tcolo(void) {
    char t2;
    at_linestart = FALSE;
    if (copts.cplusplus) {
        t2 = prepcurchar();
        if (t2 == ':') {
            pos = nextcharpos;
            return TK_COLON_COLON;
        }
        if (t2 == '>' && !preprocessing_only) {
            pos = nextcharpos;
            return ']';
        }
    }
    return ':';
}
#endif

#if MWCCPSP
static short tless(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
        SKIP_PEEKED(t);
        return TK_LESS_EQUAL;
    }
    if (t == '<') {
        SKIP_PEEKED(t);
        if (prepcurchar() == '=') {
            SKIP_PEEKED('=');
            return TK_SHL_ASSIGN;
        } else {
            return TK_SHL;
        }
    }
    if (t == '%' && (copts.cplusplus || copts.c9x) && !preprocessing_only) {
        SKIP_PEEKED(t);
        return '{';
    }
    if (t == ':' && (copts.cplusplus || copts.c9x) && !preprocessing_only) {
        SKIP_PEEKED(t);
        return '[';
    }
    if (t == '?' && copts.gcc_extensions) {
        SKIP_PEEKED(t);
        return TK_LESS_QUESTION;
    }
    return '<';
}
#else
static short tless(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
        pos = nextcharpos;
        return TK_LESS_EQUAL;
    }
    if (t == '<') {
        pos = nextcharpos;
        if (prepcurchar() == '=') {
            pos = nextcharpos;
            return TK_SHL_ASSIGN;
        } else {
            return TK_SHL;
        }
    }
    if (t == '%' && copts.cplusplus && !preprocessing_only) {
        pos = nextcharpos;
        return '{';
    }
    if (t == ':' && copts.cplusplus && !preprocessing_only) {
        pos = nextcharpos;
        return '[';
    }
#if MWCC_OLD_LATE
    // GCC's <? (minimum) under #pragma gcc_extensions (b52 0x480ED2)
    if (t == '?' && copts.gcc_extensions) {
        pos = nextcharpos;
        return TK_LESS_QUESTION;
    }
#endif
    return '<';
}
#endif

static short tequa(short t) {
    at_linestart = FALSE;
    if (prepcurchar() == '=') {
#if MWCCPSP
        SKIP_PEEKED('=');
#else
        pos = nextcharpos;
#endif
        return TK_LOGICAL_EQ;
    }
    return '=';
}

#if MWCCPSP
static short tgrea(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
        SKIP_PEEKED(t);
        return TK_GREATER_EQUAL;
    }
    if (t == '>') {
        SKIP_PEEKED(t);
        if (prepcurchar() == '=') {
            SKIP_PEEKED('=');
            return TK_SHR_ASSIGN;
        } else {
            return TK_SHR;
        }
    }
    if (t == '?' && copts.gcc_extensions) {
        SKIP_PEEKED(t);
        return TK_GREATER_QUESTION;
    }
    return '>';
}
#else
static short tgrea(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
        pos = nextcharpos;
        return TK_GREATER_EQUAL;
    }
    if (t == '>') {
        pos = nextcharpos;
        if (prepcurchar() == '=') {
            pos = nextcharpos;
            return TK_SHR_ASSIGN;
        } else {
            return TK_SHR;
        }
    }
#if MWCC_OLD_LATE
    // GCC's >? (maximum) under #pragma gcc_extensions (b52 0x480F9C)
    if (t == '?' && copts.gcc_extensions) {
        pos = nextcharpos;
        return TK_GREATER_QUESTION;
    }
#endif
    return '>';
}
#endif

static short tatsg(short t) {
    char save_idarray;
    char* start_pos = pos;

    at_linestart = FALSE;

#if MWCCPSP || MWCC_OLD_LATE
    if (in_assembler) {
#else
#if MWCC_OLD
    if (COPTS_X.objective_c || in_assembler) {
#else
    if (copts.objective_c || in_assembler) {
#endif
#endif
        save_idarray = cprep_idarray['@'];
        cprep_idarray['@'] = 1;
        pos = ReadIdentifier(pos - 1);
        cprep_idarray['@'] = save_idarray;

#if MWCC_OLD_EARLY
#if MWCC_OLD
        if (COPTS_X.objective_c) {
#else
        if (copts.objective_c) {
#endif
            if (!strcmp("@interface", tkidentifier->name)) {
                return TK_AT_INTERFACE;
            }
            if (!strcmp("@implementation", tkidentifier->name)) {
                return TK_AT_IMPLEMENTATION;
            }
            if (!strcmp("@protocol", tkidentifier->name)) {
                return TK_AT_PROTOCOL;
            }
            if (!strcmp("@end", tkidentifier->name)) {
                return TK_AT_END;
            }
            if (!strcmp("@private", tkidentifier->name)) {
                return TK_AT_PRIVATE;
            }
            if (!strcmp("@protected", tkidentifier->name)) {
                return TK_AT_PROTECTED;
            }
            if (!strcmp("@public", tkidentifier->name)) {
                return TK_AT_PUBLIC;
            }
            if (!strcmp("@class", tkidentifier->name)) {
                return TK_AT_CLASS;
            }
            if (!strcmp("@selector", tkidentifier->name)) {
                return TK_AT_SELECTOR;
            }
            if (!strcmp("@encode", tkidentifier->name)) {
                return TK_AT_ENCODE;
            }
            if (!strcmp("@defs", tkidentifier->name)) {
                return TK_AT_DEFS;
            }
        }
#endif

        if (in_assembler) {
            return TK_IDENTIFIER;
        }

        pos = start_pos;
    }

    return '@';
}

static short tperc(short t) {
    char t2;
    at_linestart = FALSE;
    t2 = prepcurchar();
    if (t2 == '=') {
#if MWCCPSP
        SKIP_PEEKED(t2);
#else
        pos = nextcharpos;
#endif
        return TK_MOD_ASSIGN;
    }
#if MWCCPSP
    if (t2 == '>' && (copts.cplusplus || copts.c9x) && !preprocessing_only) {
#else
    if (t2 == '>' && copts.cplusplus && !preprocessing_only) {
#endif
#if MWCCPSP
        SKIP_PEEKED(t2);
#else
        pos = nextcharpos;
#endif
        return '}';
    }
    return '%';
}

static short texcl(void) {
    at_linestart = FALSE;
    if (prepcurchar() == '=') {
#if MWCCPSP
        SKIP_PEEKED('=');
#else
        pos = nextcharpos;
#endif
        return TK_LOGICAL_NE;
    }
    return '!';
}

static short tplus(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_ADD_ASSIGN;
    }
    if (t == '+') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_INCREMENT;
    }
    return '+';
}

static short tminu(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_SUB_ASSIGN;
    }
    if (t == '-') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_DECREMENT;
    }
    if (t == '>') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        if (copts.cplusplus && prepcurchar() == '*') {
#if MWCCPSP
            SKIP_PEEKED('*');
#else
            pos = nextcharpos;
#endif
            return TK_ARROW_STAR;
        }
        return TK_ARROW;
    }
    return '-';
}

static short torrr(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_OR_ASSIGN;
    }
    if (t == '|') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_LOGICAL_OR;
    }
    return '|';
}

static short tampe(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_AND_ASSIGN;
    }
    if (t == '&') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_LOGICAL_AND;
    }
    return '&';
}

static short tpowe(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_XOR_ASSIGN;
    }
    return '^';
}

static short tdivi(short t) {
    at_linestart = FALSE;
    if ((t = prepcurchar()) == '=') {
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        return TK_DIV_ASSIGN;
    }
    return '/';
}

static short tnumb(short t);

#if MWCCPSP
// 3.0.1: peek, then consume what was peeked
static short tzero(short t) {
    char* p;
    Boolean failed;
    Boolean floatFailed;

    if (InlineAsm_gccmode && InlineAsm_labelref) {
        return tnumb(t);
    }

    at_linestart = FALSE;

    p = pos - 1;
    t = prepcurchar();
    if (t == 'x' || t == 'X') {
        SKIP_PEEKED(t);
        p = CInt64_ScanHexString(&tkintconst, pos, &failed);
#if MWCCPS2 // b210 (0x46A3D0): no error while only preprocessing or in GCC inline asm
        if (!preprocessing_only && !InlineAsm_gccmode && pos == p) {
#else
        if (pos == p) {
#endif
            CError_Error(ERR_ILLEGAL_TOKEN);
        }
#if PSP_BEFORE(201) || PS2_BEFORE(205) // b145 and PSP b192 do not look past the 'b'
    } else if (!copts.ANSIstrict && (t == 'b' || t == 'B')) {
#else
    } else if (!copts.ANSIstrict && (t == 'b' || t == 'B') && (unsigned int)(pos[1] - '0') < 2) {
#endif
        SKIP_PEEKED(t);
        p = CInt64_ScanBinString(&tkintconst, pos, &failed);
        if (pos == p && !in_assembler) {
            CError_Error(ERR_ILLEGAL_TOKEN);
        }
    } else {
        while (t >= '0' && t <= '9') {
            SKIP_PEEKED(t);
            t = prepcurchar();
        }

        if (t == '.' || t == 'E' || t == 'e') {
            pos = CMach_FloatScan(p, &tkfloatconst, &floatFailed);
            if (floatFailed) {
                CPrep_Error(ERR_NUMBER_OUT_RANGE);
            }
            tksize = FLOATSUFFIX();
            return TK_FLOATCONST;
        }

        p = CInt64_ScanOctString(&tkintconst, p, &failed);
    }
    pos = p;

    if (failed) {
        CPrep_Error(ERR_NUMBER_OUT_RANGE);
        tkintconst = cint64_zero;
    }

    tksize = intsuffix(TRUE);
    return TK_INTCONST;
}

static short tpoin(short t) {
    char* save;
    char* p;
    Boolean failed;

    save = pos;
    at_linestart = FALSE;

    p = pos - 1;
    t = prepcurchar();

    if (t >= '0' && t <= '9') {
        pos = CMach_FloatScan(p, &tkfloatconst, &failed);
        if (failed) {
            CPrep_Error(ERR_NUMBER_OUT_RANGE);
        }
        tksize = FLOATSUFFIX();
        return TK_FLOATCONST;
    }

    if (t == '*' && copts.cplusplus) {
        SKIP_PEEKED(t);
        return TK_DOT_STAR;
    }

    if (t == '.') {
        SKIP_PEEKED(t);
        if (prepcurchar() == '.') {
            SKIP_PEEKED('.');
            return TK_ELLIPSIS;
        }
    }

    pos = save;
    return '.';
}
#else
static short tzero(short t) {
    char* p;
    Boolean failed;
    Boolean floatFailed;

    if (InlineAsm_gccmode && InlineAsm_labelref) {
        return tnumb(t);
    }

    at_linestart = FALSE;

    p = pos - 1;
    t = prepnextchar();
    if (t == 'x' || t == 'X') {
        p = CInt64_ScanHexString(&tkintconst, pos, &failed);
        if (pos == p) {
            CError_Error(ERR_ILLEGAL_TOKEN);
        }
        pos = p;
    } else if (!copts.ANSIstrict && (t == 'b' || t == 'B')) {
        p = CInt64_ScanBinString(&tkintconst, pos, &failed);
        if (pos == p) {
            CError_Error(ERR_ILLEGAL_TOKEN);
        }
        pos = p;
    } else {
        while (t >= '0' && t <= '9') {
            t = prepnextchar();
        }

        switch (t) {
            case '.':
            case 'E':
            case 'e':
                pos = CMach_FloatScan(p, &tkfloatconst, &floatFailed);
                if (floatFailed) {
                    CPrep_Error(ERR_NUMBER_OUT_RANGE);
                }
                tksize = floatsuffix(prepcurchar());
                return TK_FLOATCONST;
        }

        pos = CInt64_ScanOctString(&tkintconst, p, &failed);
    }

    if (failed) {
        CPrep_Error(ERR_NUMBER_OUT_RANGE);
        tkintconst = cint64_zero;
    }

    tksize = intsuffix(prepcurchar(), TRUE);
    return TK_INTCONST;
}

static short tpoin(short t) {
    char* p;
    Boolean failed;

    at_linestart = FALSE;

    p = pos - 1;
    t = prepnextchar();

    if (t >= '0' && t <= '9') {
        pos = CMach_FloatScan(p, &tkfloatconst, &failed);
        if (failed) {
            CPrep_Error(ERR_NUMBER_OUT_RANGE);
        }
        tksize = floatsuffix(prepcurchar());
        return TK_FLOATCONST;
    }

    if (copts.cplusplus && t == '*') {
        return TK_DOT_STAR;
    }

    if (t == '.' && prepnextchar() == '.') {
        return TK_ELLIPSIS;
    }

    pos = p + 1;
    return '.';
}
#endif

static short tnumb(short t) {
    char* p;
    Boolean failed;
    Boolean floatFailed;

    at_linestart = FALSE;

    p = pos - 1;
    pos = CInt64_ScanDecString(&tkintconst, p, &failed);

    t = prepcurchar();
    if (t == '.' || t == 'e' || t == 'E') {
        pos = CMach_FloatScan(p, &tkfloatconst, &floatFailed);
        if (floatFailed) {
            CPrep_Error(ERR_NUMBER_OUT_RANGE);
        }
#if MWCCPSP
        tksize = FLOATSUFFIX();
#else
        tksize = floatsuffix(prepcurchar());
#endif
        return TK_FLOATCONST;
    }

    if (failed) {
        CPrep_Error(ERR_NUMBER_OUT_RANGE);
        tkintconst = cint64_zero;
    }

#if MWCCPSP
    tksize = intsuffix(FALSE);
#else
    tksize = intsuffix(prepcurchar(), FALSE);
#endif
    return TK_INTCONST;
}

static short tiden(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    } else {
        return TK_IDENTIFIER;
    }
}

static short tchrL(short t) {
    at_linestart = FALSE;

    if ((t = prepcurchar()) == '\'') {
        widestring = TRUE;
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        t = tapos(t);
        widestring = FALSE;

#if MWCC_PS2_SHARED
        // b210 (0x46A080): L'x' is an int unless #pragma ushort_wchar_t
        tksize = (copts.wchar_type && copts.cplusplus)
            ? IT_WCHAR_T
            : (copts.ushort_wchar_t ? IT_USHORT : IT_INT);
#else
        tksize = (copts.wchar_type && copts.cplusplus) ? IT_WCHAR_T : IT_USHORT;
#endif
        return t;
    }

    if (t == '"') {
        widestring = TRUE;
#if MWCCPSP
        SKIP_PEEKED(t);
#else
        pos = nextcharpos;
#endif
        t = tquot(t);
        widestring = FALSE;
        return t;
    }

    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }

    return TK_IDENTIFIER;
}

static short tchra(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("auto", tkidentifier->name)) {
        return TK_AUTO;
    }
    if ((copts.cplusplus || !copts.onlystdkeywords) && !strcmp("asm", tkidentifier->name)) {
        return TK_ASM;
    }
    if (copts.cplusplus && !in_assembler && !preprocessing_only) {
        if (!strcmp("and", tkidentifier->name)) {
            return TK_LOGICAL_AND;
        }
        if (!strcmp("and_eq", tkidentifier->name)) {
            return TK_AND_ASSIGN;
        }
    }
    return TK_IDENTIFIER;
}

static short tchrb(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("break", tkidentifier->name)) {
        return TK_BREAK;
    }
    if (copts.cplusplus) {
        if (copts.booltruefalse && !strcmp("bool", tkidentifier->name)) {
            return TK_BOOL;
        }
        if (!in_assembler && !preprocessing_only) {
            if (!strcmp("bitand", tkidentifier->name)) {
                return '&';
            }
            if (!strcmp("bitor", tkidentifier->name)) {
                return '|';
            }
        }
    }
#if !MWCCPSP
#if MWCC_OLD
    if (COPTS_X.objective_c) {
#else
    if (copts.objective_c) {
#endif
        if (!strcmp("bycopy", tkidentifier->name)) {
            return TK_BYCOPY;
        }
        if (!strcmp("byref", tkidentifier->name)) {
            return TK_BYREF;
        }
    }
#endif
    return TK_IDENTIFIER;
}

static short tchrc(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("case", tkidentifier->name)) {
        return TK_CASE;
    }
    if (!strcmp("char", tkidentifier->name)) {
        return TK_CHAR;
    }
    if (!strcmp("const", tkidentifier->name)) {
        return TK_CONST;
    }
    if (!strcmp("continue", tkidentifier->name)) {
        return TK_CONTINUE;
    }
    if (copts.cplusplus) {
        if (!strcmp("const_cast", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_CONST_CAST;
        }
        if (!strcmp("catch", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_CATCH;
        }
        if (!strcmp("class", tkidentifier->name)) {
            return TK_CLASS;
        }
        if (!in_assembler && !preprocessing_only) {
            if (!strcmp("compl", tkidentifier->name)) {
                return '~';
            }
        }
    }
    return TK_IDENTIFIER;
}

static short tchrd(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("default", tkidentifier->name)) {
        return TK_DEFAULT;
    }
    if (!strcmp("do", tkidentifier->name)) {
        return TK_DO;
    }
    if (!strcmp("double", tkidentifier->name)) {
        return TK_DOUBLE;
    }
    if (copts.cplusplus) {
        if (!strcmp("delete", tkidentifier->name)) {
            return TK_DELETE;
        }
        if (!strcmp("dynamic_cast", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_DYNAMIC_CAST;
        }
    }
    return TK_IDENTIFIER;
}

static short tchre(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("else", tkidentifier->name)) {
        return TK_ELSE;
    }
    if (!strcmp("enum", tkidentifier->name)) {
        return TK_ENUM;
    }
    if (!strcmp("extern", tkidentifier->name)) {
        return TK_EXTERN;
    }
    if (copts.cplusplus) {
        if (!strcmp("explicit", tkidentifier->name)) {
            return TK_EXPLICIT;
        }
        if (!strcmp("export", tkidentifier->name) && !copts.ecplusplus) {
            return TK_EXPORT;
        }
    }
    return TK_IDENTIFIER;
}

static short tchrf(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("float", tkidentifier->name)) {
        return TK_FLOAT;
    }
    if (!strcmp("for", tkidentifier->name)) {
        return TK_FOR;
    }
    if (copts.cplusplus) {
        if (!strcmp("friend", tkidentifier->name)) {
            return TK_FRIEND;
        }
        if (copts.booltruefalse && !strcmp("false", tkidentifier->name)) {
            return TK_FALSE;
        }
    }
    return TK_IDENTIFIER;
}

static short tchrg(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("goto", tkidentifier->name)) {
        return TK_GOTO;
    }
    return TK_IDENTIFIER;
}

static short tchri(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("if", tkidentifier->name)) {
        return TK_IF;
    }
    if (!strcmp("int", tkidentifier->name)) {
        return TK_INT;
    }
    if (copts.cplusplus || copts.c9x) {
        if (!strcmp("inline", tkidentifier->name)) {
            return TK_INLINE;
        }
    } else if (!copts.onlystdkeywords) {
        if (!strcmp("inline", tkidentifier->name)) {
            return TK_INLINE;
        }
    }
#if !MWCCPSP
#if MWCC_OLD
    if (COPTS_X.objective_c) {
#else
    if (copts.objective_c) {
#endif
        if (!strcmp("in", tkidentifier->name)) {
            return TK_IN;
        }
        if (!strcmp("inout", tkidentifier->name)) {
            return TK_INOUT;
        }
    }
#endif
    return TK_IDENTIFIER;
}

static short tchrl(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("long", tkidentifier->name)) {
        return TK_LONG;
    }
    return TK_IDENTIFIER;
}

static short tchrm(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (copts.cplusplus && !strcmp("mutable", tkidentifier->name)) {
        if (copts.ecplusplus) {
            CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
        }
        return TK_MUTABLE;
    }
    return TK_IDENTIFIER;
}

static short tchrn(short t) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (copts.cplusplus && t == 'n') {
        if (!strcmp("new", tkidentifier->name)) {
            return TK_NEW;
        }
        if (!strcmp("namespace", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_NAMESPACE;
        }
        if (!in_assembler && !preprocessing_only) {
            if (!strcmp("not", tkidentifier->name)) {
                return '!';
            }
            if (!strcmp("not_eq", tkidentifier->name)) {
                return TK_LOGICAL_NE;
            }
        }
    }
    return TK_IDENTIFIER;
}

static short tchro(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (copts.cplusplus) {
        if (!strcmp("operator", tkidentifier->name)) {
            return TK_OPERATOR;
        }
        if (!in_assembler && !preprocessing_only) {
            if (!strcmp("or", tkidentifier->name)) {
                return TK_LOGICAL_OR;
            }
            if (!strcmp("or_eq", tkidentifier->name)) {
                return TK_OR_ASSIGN;
            }
        }
    }
#if !MWCCPSP
#if MWCC_OLD
    if (COPTS_X.objective_c) {
#else
    if (copts.objective_c) {
#endif
        if (!strcmp("out", tkidentifier->name)) {
            return TK_OUT;
        }
        if (!strcmp("oneway", tkidentifier->name)) {
            return TK_ONEWAY;
        }
    }
#endif
    return TK_IDENTIFIER;
}

static short tchrp(short t) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!copts.onlystdkeywords && !strcmp("pascal", tkidentifier->name)) {
        return TK_PASCAL;
    }
    if (copts.cplusplus && t == 'p') {
        if (!strcmp("private", tkidentifier->name)) {
            return TK_PRIVATE;
        }
        if (!strcmp("protected", tkidentifier->name)) {
            return TK_PROTECTED;
        }
        if (!strcmp("public", tkidentifier->name)) {
            return TK_PUBLIC;
        }
    }
    return TK_IDENTIFIER;
}

static short tchrr(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("register", tkidentifier->name)) {
        return TK_REGISTER;
    }
    if (!strcmp("return", tkidentifier->name)) {
        return TK_RETURN;
    }
    if (copts.cplusplus && !strcmp("reinterpret_cast", tkidentifier->name)) {
        if (copts.ecplusplus) {
            CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
        }
        return TK_REINTERPRET_CAST;
    }
    if (copts.c9x && !strcmp("restrict", tkidentifier->name)) {
        return TK_RESTRICT;
    }
    return TK_IDENTIFIER;
}

static short tchrs(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("short", tkidentifier->name)) {
        return TK_SHORT;
    }
    if (!strcmp("signed", tkidentifier->name)) {
        return TK_SIGNED;
    }
    if (!strcmp("sizeof", tkidentifier->name)) {
        return TK_SIZEOF;
    }
    if (!strcmp("static", tkidentifier->name)) {
        return TK_STATIC;
    }
    if (!strcmp("struct", tkidentifier->name)) {
        return TK_STRUCT;
    }
    if (!strcmp("switch", tkidentifier->name)) {
        return TK_SWITCH;
    }
    if (copts.cplusplus && !strcmp("static_cast", tkidentifier->name)) {
        if (copts.ecplusplus) {
            CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
        }
        return TK_STATIC_CAST;
    }
    return TK_IDENTIFIER;
}

static short tchrt(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("typedef", tkidentifier->name)) {
        return TK_TYPEDEF;
    }
    if (copts.gcc_extensions && !strcmp("typeof", tkidentifier->name)) {
        return TK_UU_TYPEOF_UU;
    }
    if (copts.cplusplus) {
        if (!strcmp("this", tkidentifier->name)) {
            return TK_THIS;
        }
        if (copts.booltruefalse && !strcmp("true", tkidentifier->name)) {
            return TK_TRUE;
        }
        if (!strcmp("template", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_TEMPLATE;
        }
        if (!strcmp("try", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_TRY;
        }
        if (!strcmp("throw", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_THROW;
        }
        if (!strcmp("typeid", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_TYPEID;
        }
        if (!strcmp("typename", tkidentifier->name)) {
            if (copts.ecplusplus) {
                CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
            }
            return TK_TYPENAME;
        }
    }
    return TK_IDENTIFIER;
}

static short tchru(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("union", tkidentifier->name)) {
        return TK_UNION;
    }
    if (!strcmp("unsigned", tkidentifier->name)) {
        return TK_UNSIGNED;
    }
    if (copts.cplusplus && !strcmp("using", tkidentifier->name)) {
        if (copts.ecplusplus) {
            CPrep_Warning(ERR_ILLEGAL_USE_C_FEATURE_EC);
        }
        return TK_USING;
    }
    return TK_IDENTIFIER;
}

static short tchrv(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("void", tkidentifier->name)) {
        return TK_VOID;
    }
    if (!strcmp("volatile", tkidentifier->name)) {
        return TK_VOLATILE;
    }
    if (copts.cplusplus && !strcmp("virtual", tkidentifier->name)) {
        return TK_VIRTUAL;
    }
    return TK_IDENTIFIER;
}

static short tchrw(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }
    if (!strcmp("while", tkidentifier->name)) {
        return TK_WHILE;
    }
    if (copts.cplusplus && copts.wchar_type && !strcmp("wchar_t", tkidentifier->name)) {
        return TK_WCHAR_T;
    }
    return TK_IDENTIFIER;
}

static short tchrx(short t) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }

    if (copts.cplusplus && t == 'x' && !in_assembler && !preprocessing_only) {
        if (!strcmp("xor", tkidentifier->name)) {
            return '^';
        }
        if (!strcmp("xor_eq", tkidentifier->name)) {
            return TK_XOR_ASSIGN;
        }
    }

    return TK_IDENTIFIER;
}

#if MWCCPSP
// 3.0.1's keyword set (more calling conventions, __const/__volatile, the
// TX_VEC_S, __int128 and __fixed__8x8 types; no vector keywords)
static short tchr_(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }

    if (!strcmp("__stdcall", tkidentifier->name)) {
        return TK_UU_STDCALL;
    }
    if (!strcmp("__cdecl", tkidentifier->name)) {
        return TK_UU_CDECL;
    }
    if (!strcmp("__fastcall", tkidentifier->name)) {
        return TK_UU_FASTCALL;
    }
    if (!strcmp("__3dcall", tkidentifier->name)) {
        return TK_UU_3DCALL;
    }
    if (!strcmp("__ssecall", tkidentifier->name)) {
        return TK_UU_SSECALL;
    }
    if (!strcmp("__sse2call", tkidentifier->name)) {
        return TK_UU_SSE2CALL;
    }
    if (!strcmp("__declspec", tkidentifier->name)) {
        return TK_UU_DECLSPEC;
    }
    if (!strcmp("__asm", tkidentifier->name)) {
        return TK_ASM;
    }
    if (!strcmp("__asm__", tkidentifier->name)) {
        return TK_ASM;
    }
    if (!strcmp("__const", tkidentifier->name)) {
        return TK_CONST;
    }
    if (!strcmp("__const__", tkidentifier->name)) {
        return TK_CONST;
    }
    if (!strcmp("__volatile", tkidentifier->name)) {
        return TK_VOLATILE;
    }
    if (!strcmp("__volatile__", tkidentifier->name)) {
        return TK_VOLATILE;
    }
    if (!strcmp("__inline", tkidentifier->name)) {
        return TK_INLINE;
    }
    if (!strcmp("__inline__", tkidentifier->name)) {
        return TK_INLINE;
    }
    if (!strcmp("__restrict", tkidentifier->name)) {
        return TK_RESTRICT;
    }
    if (!strcmp("__restrict__", tkidentifier->name)) {
        return TK_RESTRICT;
    }
    if (!strcmp("__attribute__", tkidentifier->name)) {
        return TK_UU_ATTRIBUTE_UU;
    }
    if (!strcmp("__attribute", tkidentifier->name)) {
        return TK_UU_ATTRIBUTE_UU;
    }
    if (!strcmp("__far", tkidentifier->name)) {
        return TK_UU_FAR;
    }
    if (!strcmp("__alignof__", tkidentifier->name)) {
        return TK_UU_ALIGNOF_UU;
    }
    if (!strcmp("__typeof__", tkidentifier->name)) {
        return TK_UU_TYPEOF_UU;
    }
    if (copts.c9x) {
        if (!strcmp("_Bool", tkidentifier->name)) {
            return TK_BOOL;
        }
        if (!strcmp("_Complex", tkidentifier->name)) {
            return TK_U_COMPLEX;
        }
        if (!strcmp("_Imaginary", tkidentifier->name)) {
            return TK_U_IMAGINARY;
        }
    }
#if MWCCPS2
    // b210: no TX_VEC_S; __fixed__8x8 is its first custom type token
    if (!strcmp("__fixed__8x8", tkidentifier->name)) {
        return TK_CUSTOM_TYPE_113;
    }
    if (!strcmp("__int128", tkidentifier->name)) {
        return TK_CUSTOM_TYPE_114;
    }
#else
    if (!strcmp("TX_VEC_S", tkidentifier->name)) {
        return TK_CUSTOM_TYPE_113;
    }
    if (!strcmp("__int128", tkidentifier->name)) {
        return TK_CUSTOM_TYPE_114;
    }
    if (!strcmp("__fixed__8x8", tkidentifier->name)) {
        return TK_UU_FIXED_8X8_UU;
    }
#endif
    return TK_IDENTIFIER;
}
#else
static short tchr_(void) {
    at_linestart = FALSE;
    pos = ReadIdentifier(pos - 1);
    if (macrocheck && macrotest()) {
        return 0;
    }

    if (!strcmp("__stdcall", tkidentifier->name)) {
        return TK_UU_STDCALL;
    }
    if (!strcmp("__cdecl", tkidentifier->name)) {
        return TK_UU_CDECL;
    }
    if (!strcmp("__fastcall", tkidentifier->name)) {
        return TK_UU_FASTCALL;
    }
    if (!strcmp("__declspec", tkidentifier->name)) {
        return TK_UU_DECLSPEC;
    }
    if (!strcmp("__asm", tkidentifier->name)) {
        return TK_ASM;
    }
    if (!strcmp("__asm__", tkidentifier->name)) {
        return TK_ASM;
    }
#if MWCC_OLD
    if (!strcmp("__const", tkidentifier->name)) {
        return TK_CONST;
    }
    if (!strcmp("__const__", tkidentifier->name)) {
        return TK_CONST;
    }
    if (!strcmp("__volatile", tkidentifier->name)) {
        return TK_VOLATILE;
    }
    if (!strcmp("__volatile__", tkidentifier->name)) {
        return TK_VOLATILE;
    }
#endif
    if (!strcmp("__inline", tkidentifier->name)) {
        return TK_INLINE;
    }
    if (!strcmp("__inline__", tkidentifier->name)) {
        return TK_INLINE;
    }
    if (!strcmp("__restrict", tkidentifier->name)) {
        return TK_RESTRICT;
    }
    if (!strcmp("__restrict__", tkidentifier->name)) {
        return TK_RESTRICT;
    }
    if (!strcmp("__attribute__", tkidentifier->name)) {
        return TK_UU_ATTRIBUTE_UU;
    }
    if (!strcmp("__far", tkidentifier->name)) {
        return TK_UU_FAR;
    }
    if (!strcmp("__alignof__", tkidentifier->name)) {
        return TK_UU_ALIGNOF_UU;
    }
    if (!strcmp("__typeof__", tkidentifier->name)) {
        return TK_UU_TYPEOF_UU;
    }
    if (copts.c9x) {
        if (!strcmp("_Bool", tkidentifier->name)) {
            return TK_BOOL;
        }
        if (!strcmp("_Complex", tkidentifier->name)) {
            return TK_U_COMPLEX;
        }
        if (!strcmp("_Imaginary", tkidentifier->name)) {
            return TK_U_IMAGINARY;
        }
    }
#if MWCC_OLD
    // b69 0x47B786: the PS2 types (custom type tokens 0x113/0x114); no
    // __vec2x32float__ or __vector
    if (!strcmp("__fixed__8x8", tkidentifier->name)) {
        return TK_CUSTOM_TYPE_113;
#else
    if (!strcmp("__vec2x32float__", tkidentifier->name)) {
        return TK_UU_VEC2X32FLOAT_UU;
#endif
    }
#if MWCC_OLD
    if (!strcmp("__int128", tkidentifier->name)) {
        return TK_CUSTOM_TYPE_114;
#else
    if (copts.altivec_model && !strcmp("__vector", tkidentifier->name)) {
        return TK_UU_VECTOR;
#endif
    }
    return TK_IDENTIFIER;
}
#endif

static short token(short t) {
    at_linestart = FALSE;
    return t;
}

static short tdoll(short t) {
    at_linestart = FALSE;
    return t;
}

static short tisid(void) {
    if (!tokenstacklevel) {
        CError_Error(ERR_ILLEGAL_TOKEN);
    }
    return 0;
}

static short tnull(short t) {
    if (tokenstacklevel > 0 || pos >= prep_file_end) {
        at_linestart = FALSE;
        return t;
    } else {
        pos[-1] = -64;
        return TK_ILLEGAL;
    }
}

static short t0x1a(void) {
    if (*pos == 0) {
        return 0;
    } else {
        return TK_ILLEGAL;
    }
}

typedef short (*TokenizePtr)(short);
#define F(func) ((TokenizePtr)(&func))

// clang-format off
static TokenizePtr cprep_tokenize[256] = {
        F(tnull), F(tille), F(tille), F(tille), F(tisid), F(tisid), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tcret), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(t0x1a), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(texcl), F(tquot), F(thash), F(tdoll), F(tperc), F(tampe), F(tapos),
        F(token), F(token), F(tmult), F(tplus), F(token), F(tminu), F(tpoin), F(tdivi),
        F(tzero), F(tnumb), F(tnumb), F(tnumb), F(tnumb), F(tnumb), F(tnumb), F(tnumb),
        F(tnumb), F(tnumb), F(tcolo), F(token), F(tless), F(tequa), F(tgrea), F(token),
        F(tatsg), F(tiden), F(tiden), F(tiden), F(tiden), F(tiden), F(tiden), F(tiden),
        F(tiden), F(tiden), F(tiden), F(tiden), F(tchrL), F(tiden), F(tchrn), F(tiden),
        F(tchrp), F(tiden), F(tiden), F(tiden), F(tiden), F(tiden), F(tiden), F(tiden),
        F(tchrx), F(tiden), F(tiden), F(token), F(token), F(token), F(tpowe), F(tchr_),
        F(token), F(tchra), F(tchrb), F(tchrc), F(tchrd), F(tchre), F(tchrf), F(tchrg),
        F(tiden), F(tchri), F(tiden), F(tiden), F(tchrl), F(tchrm), F(tchrn), F(tchro),
        F(tchrp), F(tiden), F(tchrr), F(tchrs), F(tchrt), F(tchru), F(tchrv), F(tchrw),
        F(tchrx), F(tiden), F(tiden), F(token), F(torrr), F(token), F(token), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille),
        F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille), F(tille)
};
// clang-format on

short lookahead(void) {
    SInt32 state;
    short t;

    CPrep_TokenStreamGetState(&state);
    t = lex();
    CPrep_TokenStreamSetState(&state);

    return t;
}

short lookahead_noeol(void) {
    SInt32 state;
    short t;

    CPrep_TokenStreamGetState(&state);
    do {
        t = lex();
    } while (t == TK_EOL);
    CPrep_TokenStreamSetState(&state);

    return t;
}

typedef struct StringChunk {
    struct StringChunk* next;
    char* data;
    SInt32 offset;
    SInt32 size;
} StringChunk;

static void CPrep_StringConCat(Boolean isWide) {
#if MWCC_OLD
    SInt32 b69_dead;
#endif
    StringChunk* chunks;
    StringChunk* chunk;
    char* buffer;
    char* saveString;
    SInt32 saveSize;
    SInt32 offset;
    Boolean savePascalString;
    TStreamElement* elem;
    short ch;

    saveString = tkstring;
    saveSize = tksize;
    savePascalString = ispascalstring;

    cprep_strconcat = TRUE;

    chunks = NULL;
#if MWCC_OLD
    b69_dead = offset = tksize;
#else
    offset = tksize;
#endif

    while (1) {
        ch = lookahead_noeol();
        if (ch != TK_STRING && ch != TK_STRING_WIDE) {
            ispascalstring = savePascalString;
            if (chunks) {
                buffer = galloc(tksize = offset);
                tkstring = (char*)buffer;

                memcpy(buffer, saveString, saveSize);
                for (chunk = chunks; chunk; chunk = chunk->next) {
                    memcpy(buffer + chunk->offset, chunk->data, chunk->size);
                }

                if (savePascalString) {
                    if (offset > 256) {
                        CError_Error(ERR_STRING_TOO_LONG);
                        offset = 256;
                    }
                    buffer[0] = offset - 1;
                } else if (isWide) {
                    CMach_InitIntMem(TYPE(&stwchar), cint64_zero, buffer + offset - stwchar.size);
                } else {
                    CMach_InitIntMem(TYPE(&stchar), cint64_zero, buffer + offset - stchar.size);
                }

                elem = ts_current - 1;
                elem->data.tkstring.data = buffer;
                elem->data.tkstring.size = offset;
                elem->subtype = ispascalstring;
                cprep_strconcat = FALSE;
                return;
            }
            tkstring = saveString;
            tksize = saveSize;
            cprep_strconcat = FALSE;
            return;
        }

        do {
            ch = lex();
            ts_current--;
            memmove(ts_current, ts_current + 1, sizeof(TStreamElement) * ts_preread_elements);
        } while (ch == TK_EOL);

        chunk = lalloc(sizeof(StringChunk));
        chunk->next = chunks;
        chunk->data = tkstring;
        chunk->size = tksize - 1;
        chunk->offset = offset - 1;
        chunks = chunk;

        if (ispascalstring) {
            chunk->data++;
        }
        if (savePascalString) {
            chunk->offset++;
        }

#if MWCCPS2 // b210 drops the whole wide terminator (stwchar.size bytes)
        if (ch == TK_STRING_WIDE) {
            chunk->size = chunk->size + 1 - stwchar.size;
        }
        if (isWide) {
            chunk->offset = chunk->offset + 1 - stwchar.size;
        }
#else
        if (ch == TK_STRING_WIDE) {
            chunk->size--;
        }
        if (isWide) {
            chunk->offset--;
        }
#endif

        offset += chunk->size;
    }
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (55)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (171)
#endif
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -88 // b145 asserts
#undef CError_B198_SHIFT
#define CError_B198_SHIFT -88
#if MWCC_PS2 && V301_IS(205)
#undef CError_B205_SHIFT
#define CError_B205_SHIFT 60 // b205 asserts
#endif
#endif
#undef CError_P210_SHIFT
#define CError_P210_SHIFT -28 // b210 asserts
#undef CError_P201_SHIFT
#define CError_P201_SHIFT -2 // b201 asserts
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -3 // b95 asserts
#undef CError_P192_SHIFT
#define CError_P192_SHIFT -58 // b192 asserts
short lex(void) {
    short t;

    while (1) {
        if (ts_preread_elements <= 0) {
            break;
        }

        t = ts_current->tokentype;
        if (t < 0) {
            switch (t) {
                case TK_INTCONST:
                    tkintconst = ts_current->data.tkintconst;
                    tksize = ts_current->subtype;
                    break;
                case TK_FLOATCONST:
                    tkfloatconst = ts_current->data.tkfloatconst;
                    tksize = ts_current->subtype;
                    break;
                case TK_IDENTIFIER:
                    tkidentifier = ts_current->data.tkidentifier;
                    break;
                case TK_STRING:
                case TK_STRING_WIDE:
                    tkstring = ts_current->data.tkstring.data;
                    tksize = ts_current->data.tkstring.size;
                    ispascalstring = ts_current->subtype;
                    break;
                case TK_EOL:
                    nlflag = TRUE;
                    if (!cprep_eoltokens) {
                        ts_current++;
                        ts_preread_elements--;
                        continue;
                    }
                    break;
                default:
#if MWCCPSP
                    CError_FATAL(3339);
#else
                    CError_FATAL(3022);
#endif
            }
        }

        ts_current++;
        ts_preread_elements--;
        return t;
    }

    while (1) {
        t = prepskipnextchar();

        ts_current->tokenfile = prep_file;
        if (tokenstacklevel > 0) {
            ts_current->tokenoffset = tokenstack[0].pos - prep_file_start;
            macropos = pos;
        } else {
            ts_current->tokenoffset = pos - prep_file_start;
        }
        ts_current->tokenline = linenumber;
        pos = nextcharpos;

        t = cprep_tokenize[t](t);
        if (t != 0) {
            if (ts_current >= ts_last) {
                CPrep_TSBufferGrow(1024);
            }
            ts_current->tokentype = t;

            if ((t = ts_current->tokentype) < 0) {
                switch (t) {
                    case TK_INTCONST:
                        ts_current->data.tkintconst = tkintconst;
                        ts_current->subtype = tksize;
                        break;
                    case TK_FLOATCONST:
                        ts_current->data.tkfloatconst = tkfloatconst;
                        ts_current->subtype = tksize;
                        break;
                    case TK_IDENTIFIER:
                        ts_current->data.tkidentifier = tkidentifier;
                        break;
                    case TK_STRING:
                    case TK_STRING_WIDE:
                        ts_current->data.tkstring.data = tkstring;
                        ts_current->data.tkstring.size = tksize;
                        ts_current->subtype = ispascalstring;
                        if (!cprep_strconcat) {
                            ts_current++;
                            CPrep_StringConCat(t == TK_STRING_WIDE);
                            return t;
                        }
                        break;
                    case TK_ILLEGAL:
                        ts_current++;
                        CError_Error(ERR_ILLEGAL_TOKEN);
                        ts_current--;
                        goto skipped;
                }
            }

            ts_current++;
            return t;
        }

skipped:
        if (*pos == 0) {
            if (tokenstacklevel > 0) {
                poptokenseq();
            } else if (tokenstacklevel > 0 || pos >= prep_file_end) {
                if (filesp > 0) {
                    popfile();
                } else {
                    return 0;
                }
            } else {
                ts_current++;
                CError_ErrorTerm(ERR_ILLEGAL_TOKEN);
            }
        }
    }
}
#undef CError_P192_SHIFT
#define CError_P192_SHIFT 0
#undef CError_P201_SHIFT
#define CError_P201_SHIFT 0
#undef CError_P210_SHIFT
#define CError_P210_SHIFT 0
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B198_SHIFT
#define CError_B198_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#undef CError_B205_SHIFT
#define CError_B205_SHIFT 0
#endif

short plex(void) {
    short t;

    while (1) {
        t = prepskipnextchar();
        pos = nextcharpos;
        if ((t = cprep_tokenize[t](t))) {
            return t;
        }

        if (!*pos) {
            if (tokenstacklevel > 0) {
                poptokenseq();
            } else if (filesp > 0) {
                popfile();
            } else {
                break;
            }
        }
    }

    return 0;
}

short lexidentifier(void) {
    short t;
    char* save_pos;

    t = prepskipnextchar();
    pos = nextcharpos;
    at_linestart = FALSE;
    if ((t >= 'a' && t <= 'z') || (t >= 'A' && t <= 'Z') || (t == '_')) {
        pos = ReadIdentifier(pos - 1);
        return TK_IDENTIFIER;
    } else if (t == '.') {
        save_pos = pos;
        if (prepnextchar() == '.' && prepnextchar() == '.') {
            return TK_ELLIPSIS;
        } else {
            pos = save_pos;
        }
    }
    return t;
}
