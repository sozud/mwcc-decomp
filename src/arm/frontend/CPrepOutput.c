// mwccarm b137: preprocess only (-E, -EP, -P): the text the lexer gives, written to pplist (0x4F3170
// .. 0x4F3B9F, a unit with no name). Line markers say where the text comes from (line_prepdump: as
// #line, or else in comments), the white space of the source is kept (space_prepdump), and
// #pragma, #define and #undef lines are kept when the options say so.
#include "compiler/mwcc_core.h"
#include "arm/CPreprocessor.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CError.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

extern GList pplist; // 0x639B00: the output (CPrep.c)
extern UInt8 scanner_pairs[]; // CPrepScanner.cpp: pairs of characters that make one token
extern const char* COS_GetFileName(const char* path);
extern SInt32 sourcetext_linestart(PrepFile* file, UInt32 line);
extern char* lexer_spell(PrepToken* tok, Boolean escape);
extern SInt32 lexer_curdepth(void);
extern UInt8 lexer_cursysinclude(void);
extern Boolean CPrep_SetInAssembler(Boolean on);

static char pp_lastpunct; // 0x614460: the last character written, when it is punctuation
static TStreamPos pp_spacepos; // 0x614462: where the source text last written ends
static GList pp_spacetext; // 0x61446E: the source's white space, decoded
static PrepFile* pp_lastfile; // 0x61447E: the file the last line marker names
static UInt32 pp_line; // 0x614486: the line being written
static SInt32 pp_unk48A; // 0x61448A
static Boolean pp_linestart; // 0x61448E: nothing written on the line yet

// 0x4F3170: a line end (force: even with nothing on the line)
static void pp_newline(Boolean force) {
    if (!pplist.data) {
        return;
    }
    if (force || !pp_linestart) {
        AppendGListData(&pplist, "\r\n", 2);
        pp_linestart = TRUE;
        pp_lastpunct = 0;
        pp_line++;
    }
}

// 0x4F31C0: the name with each \ and " escaped
static char* pp_escape(char* name) {
    char* p;
    char* out;
    char* q;
    SInt32 n;
    SInt32 len;

    n = 0;
    len = 0;
    for (p = name; *p; p++) {
        if (*p == '\\' || *p == '"') {
            len++;
        }
        n++;
        len++;
    }
    if (n == len) {
        return name;
    }
    out = aalloc(len + 1);
    for (p = name, q = out; *p; p++) {
        if (*p == '\\' || *p == '"') {
            *q++ = '\\';
        }
        *q++ = *p;
    }
    *q = 0;
    return out;
}

// 0x4F3240: the text from here is line `line` of file (name: its name; pos, when given, says where
// instead); a line marker when the file changes, and with line_prepdump the lines up to it
static void pp_fileline(
    TStreamPos* pos, PrepFile* file, HashNameNode* name, SInt32 line, SInt32 depth, UInt8 notline
) {
    char buf[0x200];
    TStreamPos p;
    PrepFile* f;
    char* s;
    int n;

    if (notline || copts.simple_prepdump) {
        return;
    }
    if (pos) {
        p = *pos;
    } else {
        p.tokenfile = (CPrepFileInfo*)file;
        p.tokenline = line;
        p.tokenoffset = 0;
    }
    lexer_flattensourceref(&p, TRUE);
    f = (PrepFile*)p.tokenfile;
    line = p.tokenline;
    if (f && f->kind == PREPFILE_FILE && f->u.f.filedatatype == 2) {
        return;
    }
    if (pp_lastfile != f) {
        pp_newline(FALSE);
        pp_line = line;
        pp_lastfile = f;
        n = snprintf(
            buf,
            sizeof(buf),
            copts.line_prepdump ? "#line %ld \"" : "/* #line %ld \"",
            (long)(SInt32)line
        );
        AppendGListData(&pplist, buf, n);
        s = pp_escape(copts.fullpath_prepdump ? name->name : (char*)COS_GetFileName(name->name));
        AppendGListData(&pplist, s, strlen(s));
        n = snprintf(
            buf,
            sizeof(buf),
            "\"%s\t/* stack depth %ld */\r\n",
            copts.line_prepdump ? "" : " */",
            (long)(SInt32)depth
        );
        AppendGListData(&pplist, buf, n);
    }
    if (copts.line_prepdump) {
        if (pp_line <= (UInt32)line && (UInt32)line - pp_line < 8) {
            while (pp_line < (UInt32)line) {
                pp_newline(TRUE);
            }
        } else {
            pp_newline(FALSE);
            snprintf(buf, sizeof(buf), "#line %ld\r\n", (long)(SInt32)line);
            AppendGListData(&pplist, buf, strlen(buf));
            pp_line = line;
        }
    } else {
        pp_line = line;
    }
}

// 0x4F3490: a line was read (CPrep.c's callback)
void b137_func_004F3490(void) {
    pp_newline(FALSE);
}

// 0x4F34A0: the output brought to where the lexer is
static void pp_sync(void) {
    pp_fileline(
        NULL,
        lexer_curfile(),
        lexer_curname(),
        lexer_curline(),
        lexer_curdepth(),
        lexer_cursysinclude()
    );
}

// 0x4F3590: the lexer is at a line of a file (CPrep.c's callback)
void b137_func_004F3590(
    PrepFile* file, HashNameNode* name, SInt32 line, SInt32 depth, UInt8 notline
) {
    if (pplist.data) {
        pp_fileline(NULL, file, name, line, depth, notline);
    }
}

// 0x4F35C0: a directive kept (text: its line); #define and #undef go in a comment, #pragma is
// dropped without pragma_prepdump
void b137_func_004F35C0(GList* text) {
    Boolean comment;
    char* p;
    char c;
    SInt32 i;

    comment = FALSE;
    if (!preprocessing_only) {
        return;
    }
    if ((p = strchr(*text->data, '#'))) {
        p++;
        while (strchr(" \t\v", *p)) {
            p++;
        }
        if (!strncmp(p, "pragma", 6)) {
            if (!copts.pragma_prepdump) {
                pp_newline(copts.line_prepdump);
                return;
            }
        } else if (!strncmp(p, "define", 6) || !strncmp(p, "undef", 5)) {
            AppendGListByte(&pplist, '/');
            AppendGListByte(&pplist, '*');
            comment = TRUE;
        }
    }
    pp_sync();
    pp_newline(FALSE);
    p = *text->data;
    for (i = 0; i < text->size; i++) {
        c = *p++;
        if (c == '\r' && *p == '\n') {
            p++;
            i++;
        } else if (c != '\r' && c != '\n') {
            AppendGListByte(&pplist, c);
            pp_linestart = FALSE;
            continue;
        }
        if (comment) {
            AppendGListByte(&pplist, '*');
            AppendGListByte(&pplist, '/');
            comment = FALSE;
        }
        pp_newline(TRUE);
    }
    if (comment) {
        AppendGListByte(&pplist, '*');
        AppendGListByte(&pplist, '/');
    }
    if (!copts.line_prepdump) {
        pp_newline(FALSE);
    }
}

// 0x4F37C0: whether a directive is kept in the output (name: its name)
Boolean b137_func_004F37C0(const char* name) {
    if (!preprocessing_only) {
        return FALSE;
    }
    if (copts.pragma_prepdump && !strcmp(name, "pragma")) {
        return TRUE;
    }
    if (copts.macro_prepdump && (!strcmp(name, "define") || !strcmp(name, "undef"))) {
        return TRUE;
    }
    return FALSE;
}

// 0x4F3830: the output set up
void b137_func_004F3830(void) {
    if (InitGList(&pplist, 10000)) {
        CError_NoMem();
    }
    if (InitGList(&pp_spacetext, 100)) {
        CError_NoMem();
    }
    pp_linestart = TRUE;
    pp_lastpunct = 0;
    pp_lastfile = NULL;
    pp_line = 0;
    pp_unk48A = 0;
    memclrw(&pp_spacepos, sizeof(pp_spacepos));
}

// 0x4F38B0: a token written (its text returned); a space before it when the source had one, or
// when it would otherwise make one token with the last
static char* pp_token(PrepToken* tok) {
    char* text;
    PrepFile* file;
    SInt32 mark;
    char* start;
    char* end;
    char* p;
    Boolean spaced;
    int n;
    int c;
    int h;

    text = lexer_spell(tok, FALSE);
    if (tok->type == PREPTK_EOL) {
        if (!copts.line_prepdump) {
            pp_newline(FALSE);
        }
        return text;
    }
    if (copts.line_prepdump && pp_line != (UInt32)tok->pos.tokenline) {
        pp_sync();
    }
    if (copts.space_prepdump && pp_spacepos.tokenline != tok->pos.tokenline) {
        pp_spacepos = tok->pos;
        pp_spacepos.tokenoffset =
            sourcetext_linestart((PrepFile*)pp_spacepos.tokenfile, pp_spacepos.tokenline);
    }
    if (copts.space_prepdump) {
        spaced = FALSE;
        file = (PrepFile*)tok->pos.tokenfile;
        if ((UInt32)pp_spacepos.tokenoffset < (UInt32)tok->pos.tokenoffset && file->text) {
            mark = pp_spacetext.size;
            scanner_append_text(
                &pp_spacetext,
                file->text,
                file->encoding,
                pp_spacepos.tokenoffset,
                tok->pos.tokenoffset
            );
            start = *pp_spacetext.data + mark;
            end = *pp_spacetext.data + pp_spacetext.size;
            for (p = start; p < end && isspace(*p); p++) {}
            if (p != start) {
                LockGList(&pp_spacetext);
                AppendGListData(&pplist, start, p - start);
                UnlockGList(&pp_spacetext);
            } else {
                AppendGListByte(&pplist, ' ');
            }
            pp_spacetext.size = mark;
            spaced = TRUE;
        }
        pp_spacepos = tok->pos;
        pp_spacepos.tokenoffset += tok->srclength;
        if (spaced) {
            goto write;
        }
    }
    if (tok->space && !pp_linestart) {
        AppendGListByte(&pplist, ' ');
    } else if (pp_lastpunct && ispunct(text[0])) {
        c = text[0];
        h = ((pp_lastpunct << 4) ^ c) % 312;
        if (scanner_pairs[h] & (1 << ((pp_lastpunct - c) & 7))) {
            AppendGListByte(&pplist, ' ');
        }
    }
write:
    n = strlen(text);
    if (n > 0) {
        AppendGListData(&pplist, text, n);
        pp_linestart = FALSE;
        c = text[n - 1];
        pp_lastpunct = ispunct(c) ? c : 0;
    }
    return text;
}

// 0x4F3B20: the text preprocessed, token by token; asm blocks and statements are read as the
// compiler would (in_assembler), so their comments and line ends are its
void b137_func_004F3B20(void) {
    PrepToken tok;
    char* text;
    int depth;
    short open;
    short close;
    Boolean inasm;

    open = 0;
    close = 0;
    depth = 0;
    inasm = in_assembler;
    pp_sync();
    if (!lexer_next(&tok)) {
        goto done;
    }
    do {
        text = pp_token(&tok);
        switch (tok.type) {
            case PREPTK_IDENTIFIER:
                if (strcmp(text, "asm") && strcmp(text, "__asm") && strcmp(text, "__asm__")) {
                    break;
                }
                while (lexer_next(&tok) == PREPTK_EOL) {
                    pp_token(&tok);
                }
                if (tok.type == PREPTK_IDENTIFIER &&
                    (!strcmp(tok.text, "volatile") ||
                     !strcmp(tok.text, "__volatile__") ||
                     !strcmp(tok.text, "__volatile"))) {
                    pp_token(&tok);
                    lexer_next(&tok);
                }
                pp_token(&tok);
                if (tok.type == '(') {
                    open = '(';
                    close = ')';
                } else if (tok.type == '{') {
                    open = '{';
                    close = '}';
                } else {
                    close = PREPTK_EOL;
                }
                if (in_assembler) {
                    depth++;
                } else {
                    depth = 1;
                    CPrep_SetInAssembler(TRUE);
                    if (close == PREPTK_EOL) {
                        scanner_set_comment_char(';', 0);
                    }
                }
                break;
            case '(':
                if (in_assembler && open == '(') {
                    depth++;
                }
                break;
            case ')':
                if (depth && close == ')' && !--depth) {
                    CPrep_SetInAssembler(inasm);
                }
                break;
            case PREPTK_EOL:
                if (depth && close == PREPTK_EOL && !--depth) {
                    CPrep_SetInAssembler(inasm);
                }
                break;
            case '{':
                if (in_assembler && open == '{') {
                    depth++;
                }
                break;
            case '}':
                if (depth && close == '}' && !--depth) {
                    CPrep_SetInAssembler(inasm);
                }
                break;
        }
    } while (lexer_next(&tok));
done:
    pp_newline(FALSE);
    ShrinkGList(&pplist);
    FreeGList(&pp_spacetext);
}
