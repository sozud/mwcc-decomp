// mwccarm b137: the preprocessor's lexer (CPrepLexer.c, 0x4D3F80 .. 0x4DF5CF): keywords, macros,
// the include stack and the directives. Only its setup and its macro table are here yet.
#include "compiler/mwcc_core.h"
#include "arm/CPreprocessor.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CError.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#pragma pack(push, 2)
// a keyword (0x10 bytes), in lexer_keywords by its name's hash
typedef struct LexKeyword {
    struct LexKeyword* next;
    HashNameNode* name; // +4
    SInt16 token; // +8
    UInt8 flags; // +0xA
    const void* cond; // +0xC
} LexKeyword;

// an open file, string or macro expansion (0x32 bytes), lexer_cur's chain
typedef struct LexStream {
    PrepFile* file;
    PrepFile* string; // +4: a string read inside the file (its position says where)
    ScanState* sstate; // +8: the scanner's state while a stream above it is read
    ScanState* unkC; // +0xC: where a #line's file is read (the line it names)
    struct LexStream* prev; // +0x10
    struct LexMStream* mstream; // +0x14: the macro expansions being read
    SInt32 line; // +0x18: the last line counted (lexer_newline)
    SInt32 depth; // +0x1C
    SInt32 iflevel; // +0x20: lexer_iflevel when it was entered
    UInt8 sysinclude; // +0x24
    UInt8 unk25;
    UInt8 keepopen; // +0x26: the file's text stays when the stream ends
    UInt8 started; // +0x27
    UInt8 guardcheck; // +0x28
    UInt8 unk29; // inherited
    SInt32 guard; // +0x2A: where the include guard's text starts in lexer_glist_188
    SInt32 unk2E;
} LexStream;

// a token of a macro expansion
typedef struct LexMTok {
    struct LexMTok* next;
    char* text; // +4
    SInt16 type; // +8
    UInt8 flags; // +0xA: 1 white space before it, LEXMTOK_NOEXPAND
} LexMTok;

// LexMTok's flags (the encoded replacement's LEXENC_* flags are the same bits)
#define LEXMTOK_SPACE 1 // white space before it
#define LEXMTOK_PARAM 4 // a parameter (in a replacement)
#define LEXMTOK_STRINGIZE 8 // after # (in a replacement)
#define LEXMTOK_PASTEOP 0x10 // an operand of ## (in a replacement)
#define LEXMTOK_TEXT 0x20 // its text follows (in a replacement)
#define LEXMTOK_NOEXPAND 0x40
#define LEXMTOK_GNUCOMMA 0x80 // a ## between , and an empty __VA_ARGS__ (gcc)

// a list of expansion tokens (8 bytes)
typedef struct LexMList {
    LexMTok* first;
    LexMTok* last; // +4
} LexMList;

// where an expansion is read (0xC bytes)
typedef struct LexMCursor {
    LexMList* list;
    LexMTok* cur; // +4
    LexMTok* prev; // +8
} LexMCursor;

// a macro expansion being read (LexStream's mstream chain)
typedef struct LexMStream {
    struct LexMStream* next; // the one it is read in
    TStreamPos pos; // +4: where the macro was invoked
    SInt32 offset; // +0x10: the scanner's offset when it was pushed
    LexMCursor cursor; // +0x14
    PrepMacro* macro; // +0x20: PREPMACRO_ACTIVE while it is read
    SInt32 depth; // +0x24: the expansions it is read in
} LexMStream;

// a string literal's piece, while adjacent ones are joined (0x10 bytes; lalloc)
typedef struct LexStrPiece {
    char* text;
    SInt32 length; // +4
    UInt8 encoding; // +8: the scanner's when it was read
    SInt16 type; // +0xA
    struct LexStrPiece* next; // +0xC
} LexStrPiece;

// an open conditional (0x26 bytes); its position is where it started
typedef struct LexIf {
    PrepToken tok; // +0x00: the directive that opened it
    SInt16 state; // +0x1C: LEXIF_*
    SInt32 guardpos; // +0x1E: lexer_guardpos when it opened
    UInt8 notguard; // +0x22: it cannot be an include guard
    UInt8 guardok; // +0x23: nothing seen yet keeps it from being one
    UInt8 guardbroken; // +0x24: the conditional cannot be an include guard
    UInt8 unk25;
} LexIf;
#pragma pack(pop)

#define LEX_MAX_DEPTH 0x100
#define LEX_ERR_TOODEEP 0x90
#define LEX_ERR_UNTERMINATEDIF 0x14

#define LEX_HASH 0x800

static CWFileSpec* lexer_includer_spec(void);
extern CWFileSpec* (*b137_data_0063A824)(void); // the including file's spec (CError, the driver)
static char* lexer_macro_encode_text(const char* text, int encoding, SInt32* length);
void b137_func_004D5310(void* ref, int code, ...); // an error at ref
void b137_func_004D5240(TStreamPos* pos, int code, ...); // an error at pos
void b137_func_004D43C0(void); // a fatal error
char* lexer_spelltext(SInt16 type, const char* text, SInt32 length, Boolean escape);
static Boolean lexer_peek_lparen(LexMStream* stop, Boolean atstop); // a ( comes next
void lexer_directive(PrepToken* tok, Boolean skipping); // '#' at the start of a line
static void lexer_expand_macro(PrepMacro* macro, UInt8 flags, TStreamPos* pos, LexMList* list);
static void lexer_reparse_macro(TStreamPos* pos); // a macro expanded in assembler text
static short lexer_arg_token(LexMStream* stop, LexMTok** out);
static char* lexer_spell_mtok(LexMTok* mt, Boolean escape);
// a decimal and a hexadecimal floating constant's value (overflow, underflow), and where it ends
extern const char* CMach_ScanFloat(const char* text, Float* value, Boolean* overflow);
extern const char* CInt64_ScanHexFloat(
    const char* text, Float* value, Boolean* overflow, Boolean* underflow
);
void parselit(PrepToken* tok, TStreamElement* ts);
void b137_func_004D5370(void* ref, int code, ...); // a warning at ref
extern void lexer_number(PrepToken* tok, TStreamElement* ts, Boolean inasm);
extern void scanner_convert_string(
    SInt16 from, SInt16 to, UInt8 encoding, char** text, SInt32* length
);
static Boolean lexer_in_macro(void);
static void lexer_record(PrepToken* tok);
static void lexer_unrecord(PrepToken* tok);
char* lexer_spell(PrepToken* tok, Boolean escape);
static void lexer_addpiece(LexStrPiece** last, PrepToken* tok);
static void lexer_identifier(PrepToken* tok, TStreamElement* ts, Boolean keywords);
extern Boolean b137_func_004D55A0(TStreamPos* pos);
extern LexIf b137_data_00609B70[]; // the open conditionals

static LexKeyword* lexer_keywords[LEX_HASH]; // 0x60C170
static UInt8 lexer_guardoff; // 0x60E1AA: what is read does not break an include guard
static PrepMacro* lexer_macros[LEX_HASH]; // 0x6373E0
static char lexer_chars[256][2]; // 0x60E1BD: each character as a string
LexStream* lexer_cur; // 0x60E3CE: the stream being read
static GList lexer_glist_3BE; // 0x60E3BE: 0x4000
static GList lexer_glist_1AC; // 0x60E1AC
static GList lexer_glist_3D4; // 0x60E3D4
static GList lexer_glist_19A; // 0x60E19A
static GList lexer_glist_188; // 0x60E188: include guards
// 0x60E18C: where the current include guard's text ends: lexer_glist_188's size
#define lexer_guardpos lexer_glist_188.size
static UInt8 lexer_byte_3D2; // 0x60E3D2
static SInt32 lexer_lines; // 0x609B4A: lines read
static time_t lexer_now; // 0x609A68: __DATE__ and __TIME__
static SInt32 lexer_iflevel; // 0x609B6C
static void* lexer_word_9A64; // 0x609A64
static SInt32 lexer_mstreams; // 0x609B44: expansions open (their text is in aheap)
static UInt8 lexer_byte_9B48; // 0x609B48
static UInt8 lexer_byte_9B49; // 0x609B49
static UInt8 lexer_recording; // 0x60E1BC
static PrepFile* lexer_guardfile; // 0x60E184: "(include guard test)"
static SInt32 lexer_ahead_size; // 0x60E170
static SInt32 lexer_ahead_pos; // 0x60E174
static SInt32 lexer_ahead_count; // 0x60E178
static PrepToken* lexer_ahead; // 0x60E17C: the tokens read ahead (lexer_peek)
static PrepFile* lexer_word_E180; // 0x60E180: the first #line's string
static PrepMacro lexer_lineM; // 0x609B20
static PrepMacro lexer_fileM; // 0x609AFC
static PrepMacro lexer_dateM; // 0x609AD8
static PrepMacro lexer_timeM; // 0x609AB4
static PrepMacro lexer_trgtM; // 0x609A90
static PrepMacro lexer_envM; // 0x609A6C

// 0x4D3F80
void lexer_init(void) {
    int i;

    b137_data_0063A824 = lexer_includer_spec;
    for (i = 0; i < 256; i++) {
        lexer_chars[i][0] = i;
        lexer_chars[i][1] = 0;
    }
}

// 0x4D4070
void lexer_term(void) {}

// 0x4D4080
void lexer_setup(void) {
    lexer_cur = NULL;
    memclrw(lexer_keywords, sizeof(lexer_keywords));
    if (InitGList(&lexer_glist_3BE, 0x4000)) {
        b137_func_004D5310(NULL, 0x148);
    }
    if (InitGList(&lexer_glist_1AC, 0x400)) {
        b137_func_004D5310(NULL, 0x148);
    }
    if (InitGList(&lexer_glist_3D4, 0x400)) {
        b137_func_004D5310(NULL, 0x148);
    }
    lexer_byte_3D2 = 0;
    if (InitGList(&lexer_glist_19A, 0x100)) {
        b137_func_004D5310(NULL, 0x148);
    }
    lexer_lines = 0;
    lexer_now = time(NULL);
    lexer_iflevel = 0;
    lexer_word_9A64 = NULL;
    lexer_mstreams = 0;
    lexer_byte_9B48 = 0;
    lexer_byte_9B49 = 0;
    lexer_recording = 0;
    lexer_clear_macros();
    lexer_define_special_macros();
    if (InitGList(&lexer_glist_188, 0x100)) {
        b137_func_004D5310(NULL, 0x148);
    }
    lexer_guardfile = preprocessor_new_string(
        GetHashNameNode("(include guard test)"), PREPENC_PLAIN, "", 0, NULL
    );
    lexer_word_E180 = NULL;
    lexer_ahead = NULL;
    lexer_ahead_count = lexer_ahead_size = 0;
    lexer_ahead_pos = 0;
    lexer_option_changed(NULL);
}

// 0x4D4210
void lexer_cleanup(void) {
    FreeGList(&lexer_glist_19A);
    FreeGList(&lexer_glist_3D4);
    lexer_byte_3D2 = 0;
    FreeGList(&lexer_glist_188);
    lexer_cur = NULL;
    FreeGList(&lexer_glist_3BE);
}

// 0x4D4250
void lexer_option_changed(void* option) {}

// 0x4D4260
void lexer_define_special_macros(void) {
    lexer_define_special_macro(&lexer_lineM, "__LINE__", NULL);
    lexer_define_special_macro(&lexer_fileM, "__FILE__", NULL);
    lexer_define_special_macro(&lexer_dateM, "__DATE__", NULL);
    lexer_define_special_macro(&lexer_timeM, "__TIME__", NULL);
    lexer_define_special_macro(&lexer_trgtM, "__ide_target", NULL);
    lexer_define_special_macro(&lexer_envM, "__env_var", NULL);
}

// 0x4D42E0: after a precompiled header is read, the keywords' names again
void lexer_rehash_keywords(void) {
    int i;
    LexKeyword* kw;

    for (i = 0; i < LEX_HASH; i++) {
        for (kw = lexer_keywords[i]; kw; kw = kw->next) {
            kw->name = GetHashNameNode(kw->name->name);
        }
    }
}

// 0x4D4340
SInt32 lexer_getlines(void) {
    return lexer_lines;
}

// 0x4D4320
void lexer_clear_macros(void) {
    memclrw(lexer_macros, sizeof(lexer_macros));
}

// 0x4D5470: the file the text being read comes from
PrepFile* lexer_curfile(void) {
    PrepFile* file;

    if (!lexer_cur) {
        return NULL;
    }
    if (lexer_cur->string) {
        if (!(file = lexer_cur->string->u.s.from)) {
            file = lexer_cur->file;
        }
        return file;
    }
    return lexer_cur->file;
}

// 0x4D54B0
HashNameNode* lexer_curname(void) {
    if (!lexer_cur) {
        return NULL;
    }
    if (lexer_cur->string) {
        return lexer_cur->string->name;
    }
    return lexer_cur->file->name;
}

// 0x4D4350: how deep the text being read is included
SInt32 lexer_curdepth(void) {
    return lexer_cur ? lexer_cur->depth : 0;
}

// 0x4D4370: the text being read is a system header's
UInt8 lexer_cursysinclude(void) {
    return lexer_cur ? lexer_cur->sysinclude : 1;
}

// 0x4D54E0: the line the text being read is at
SInt32 lexer_curline(void) {
    TStreamPos pos;

    if (!lexer_cur) {
        return 0;
    }
    if (lexer_cur->string) {
        lexer_getpos(&pos);
        return pos.tokenline - lexer_cur->string->u.s.pos.tokenline + lexer_cur->string->unk26;
    }
    return lexer_scanline(NULL);
}

// 0x4D5700
// 0x4D55E0: a position inside a macro expansion or a string, moved to where the text came from
// (expand: a string's position into its file, through the scanner)
void lexer_flattensourceref(TStreamPos* pos, Boolean expand) {
    PrepFile* file;
    char state[0x18];
    SInt32 line;

    for (;;) {
        file = (PrepFile*)pos->tokenfile;
        if (!file) {
            return;
        }
        switch (file->kind) {
            case 0:
                return;
            case 1:
                if (expand && file->u.s.from && b137_func_004D4420(file->u.s.from, state)) {
                    line = pos->tokenline - file->u.s.pos.tokenline + file->unk26;
                    if (line < 0) {
                        preprocessor_assert(
                            1, NULL, "CPrepLexer.c", "lexer_flattensourceref", 1307
                        );
                    }
                    b137_func_00452D70(line);
                    b137_func_00453A30(0, pos);
                    pos->tokenfile = (struct CPrepFileInfo*)file->u.s.from;
                    b137_func_004D4500(state);
                    return;
                }
                pos->tokenfile = file->u.s.pos.tokenfile;
                break;
            case 2:
                if (!file->u.s.pos.tokenfile) {
                    return;
                }
                *pos = file->u.s.pos;
                break;
            case 3:
                *pos = file->u.s.pos;
                break;
            default:
                preprocessor_assert(1, NULL, "CPrepLexer.c", "lexer_flattensourceref", 1333);
                break;
        }
    }
}

void lexer_getpos(TStreamPos* pos) {
    scanner_getpos(0, pos);
    b137_func_004D55A0(pos);
}

// 0x4D5760: a new stream on top (stream: its record, or NULL for a new one)
void lexer_push_stream(LexStream* stream, UInt8 sysinclude, UInt8 unk25) {
    TStreamPos pos;

    if (lexer_cur && lexer_cur->depth >= LEX_MAX_DEPTH) {
        lexer_getpos(&pos);
        b137_func_004D5240(&pos, LEX_ERR_TOODEEP);
        b137_func_004D43C0();
        return;
    }
    if (lexer_cur && lexer_cur->sstate) {
        scanner_save_state(lexer_cur->sstate);
    }
    if (!stream) {
        stream = galloc(sizeof(LexStream));
        memclrw(stream, sizeof(LexStream));
    } else {
        memclrw(stream, sizeof(LexStream));
    }
    stream->prev = lexer_cur;
    lexer_cur = stream;
    stream->depth = stream->prev ? stream->prev->depth + 1 : 0;
    lexer_cur->sstate = galloc(sizeof(ScanState));
    lexer_cur->sysinclude = sysinclude;
    lexer_cur->unk25 = unk25;
    lexer_cur->iflevel = lexer_iflevel;
    lexer_cur->guardcheck = 0;
    lexer_guardoff = 0;
    lexer_cur->unk2E = 0;
    lexer_cur->guard = lexer_guardpos;
    lexer_cur->unk29 = lexer_cur->prev ? lexer_cur->prev->unk29 : 0;
}

// 0x4D5AE0: reads a file or a string next (out: the file, or NULL when it cannot be read)
Boolean lexer_push_file(PrepFile* file, UInt8 sysinclude, UInt8 unk25, PrepFile** out) {
    PREP_ASSERT_AT(file, "CPrepLexer.c", "lexer_push_file", 1570);
    lexer_push_stream(NULL, sysinclude, unk25);
    lexer_cur->file = file;
    if (file->kind == PREPFILE_FILE) {
        if (!preprocessor_load_file(file)) {
            if (out) {
                *out = NULL;
            }
            scanner_set_file(file);
            lexer_pop();
            return FALSE;
        }
        if (++file->include->unkC == 0) {
            file->include->unkC--;
        }
    } else {
        PREP_ASSERT_AT(file->text, "CPrepLexer.c", "lexer_push_file", 1588);
    }
    if (preprocessor_callbacks.enterfile) {
        preprocessor_callbacks.enterfile(file, lexer_cur->depth, sysinclude, TRUE);
    }
    if (preprocessor_callbacks.fileline) {
        preprocessor_callbacks.fileline(file, file->name, 1, lexer_cur->depth, sysinclude, FALSE);
    }
    scanner_set_file(file);
    lexer_cur->started = 1;
    if (out) {
        *out = file;
    }
    return TRUE;
}

// 0x4D5C10: reads text (of the given encoding) next, as a file of that name; notline: the text does
// not start a line, so a # in it is no directive (out: the file)
Boolean lexer_push_string(
    const char* name,
    const char* text,
    SInt32 length,
    UInt8 encoding,
    const TStreamPos* pos,
    UInt8 notline,
    UInt8 unk25,
    PrepFile** out
) {
    PrepFile* file;

    PREP_ASSERT_AT(name && text, "CPrepLexer.c", "lexer_push_string", 1627);
    file = preprocessor_new_string(GetHashNameNode(name), encoding, text, length, pos);
    lexer_push_stream(NULL, notline, unk25);
    lexer_cur->file = file;
    if (preprocessor_callbacks.enterfile) {
        preprocessor_callbacks.enterfile(file, lexer_cur->depth, notline, TRUE);
    }
    if (preprocessor_callbacks.fileline) {
        preprocessor_callbacks.fileline(file, file->name, 1, lexer_cur->depth, notline, FALSE);
    }
    scanner_set_file(file);
    scanner_state.pos.linestart = lexer_cur->started = !notline;
    if (out) {
        *out = file;
    }
    return TRUE;
}

// 0x4D5D00: the stream on top ends; FALSE when none is left to read
Boolean lexer_pop(void) {
    LexIf* lif;
    UInt8 sysinclude;
    PrepFile* file;

    if (!lexer_cur) {
        return FALSE;
    }
    if (preprocessor_callbacks.enterfile) {
        preprocessor_callbacks.enterfile(
            lexer_cur->file, lexer_cur->depth, lexer_cur->sysinclude, FALSE
        );
    }
    if (lexer_cur->iflevel != lexer_iflevel) {
        if (lexer_iflevel > 0) {
            lif = &b137_data_00609B70[lexer_iflevel - 1];
        } else {
            lif = &b137_data_00609B70[lexer_cur->iflevel];
        }
        b137_func_004D5310(lif, LEX_ERR_UNTERMINATEDIF);
        lexer_iflevel = lexer_cur->iflevel;
    }
    sysinclude = lexer_cur->sysinclude;
    lexer_guardoff = 0;
    file = lexer_cur->file;
    if (file->kind == PREPFILE_FILE &&
        !file->include->guard &&
        file->u.f.filedatatype != cwFileTypePrecompiledHeader) {
        if (lexer_cur->guardcheck) {
            lexer_guard_broken();
        }
        lexer_cur->file->include->guard = lexer_guard_name(&lexer_glist_188, lexer_cur->guard);
    }
    lexer_guardpos = lexer_cur->guard;
    if (!lexer_cur->keepopen) {
        scanner_release_decoder();
        file = lexer_cur->file;
        if (file && file->kind == PREPFILE_FILE && --file->include->unkC == 0) {
            preprocessor_release_text(lexer_cur->file);
        }
        if (lexer_cur->string) {
            preprocessor_release_text(lexer_cur->string);
        }
    }
    if (!(lexer_cur = lexer_cur->prev) || !lexer_cur->sstate) {
        return FALSE;
    }
    scanner_restore_state(lexer_cur->sstate);
    lexer_cur->unk2E = 0;
    if ((file = lexer_cur->file) &&
        (file->kind != PREPFILE_FILE || file->u.f.filedatatype != cwFileTypePrecompiledHeader)) {
        preprocessor_load_file(file);
    }
    if (lexer_cur->unkC) {
        preprocessor_load_file((PrepFile*)lexer_cur->string->u.s.pos.tokenfile);
    }
    if (preprocessor_callbacks.fileline && lexer_cur->file) {
        preprocessor_callbacks.fileline(
            lexer_curfile(), lexer_curname(), lexer_curline(), lexer_cur->depth, sysinclude, TRUE
        );
    }
    return TRUE;
}

// 0x4D5450: the line a scanner position is at (NULL: the current one)
SInt32 lexer_scanline(ScanPos* pos) {
    if (pos) {
        return pos->line;
    }
    return scanner_state.pos.line;
}

// 0x4D9590: what was read cannot be an include guard
void lexer_guard_broken(void) {
    if (lexer_guardpos == lexer_cur->guard || (*lexer_glist_188.data)[lexer_guardpos - 1] != '$') {
        AppendGListByte(&lexer_glist_188, '$');
    }
    if (lexer_iflevel > 0) {
        b137_data_00609B70[lexer_iflevel - 1].guardbroken = 1;
    }
}

// 0x4D95F0: the include guard's name from start ("" none, "$" not a guard)
char* lexer_guard_name(GList* gl, SInt32 start) {
    SInt32 end;
    char* name;

    end = gl->size;
    if (end == start) {
        return "";
    }
    if ((*gl->data)[start] == '$' || (*gl->data)[end - 1] == '$') {
        return "$";
    }
    AppendGListWord(gl, 0);
    name = galloc(gl->size - start);
    strcpy(name, *gl->data + start);
    return name;
}

// 0x4D63E0
void lexer_insert_macro(PrepMacro* macro) {
    macro->next = lexer_macros[macro->name->hashval];
    lexer_macros[macro->name->hashval] = macro;
}

// 0x4D6460: a macro the compiler defines (text: its replacement, NULL for one it expands itself)
void lexer_define_special_macro(PrepMacro* macro, const char* name, const char* text) {
    char* encoded;

    memclrw(macro, sizeof(PrepMacro));
    macro->name = GetHashNameNode(name);
    macro->flags |= PREPMACRO_SPECIAL;
    if (text) {
        encoded = lexer_macro_encode_text(text, PREPENC_PLAIN, &macro->length);
        macro->text = galloc(macro->length + 2);
        memcpy(macro->text, encoded, macro->length + 2);
    } else {
        macro->text = NULL;
        macro->length = 0;
    }
    lexer_init_params(&macro->pos);
    if (!lexer_find_macro(macro->name)) {
        lexer_insert_macro(macro);
    }
}

// 0x4D6500
void lexer_init_params(TStreamPos* pos) {
    memset(pos, 0, sizeof(TStreamPos));
}

// 0x4D6560: the macro of a name (prev: the one before it in its chain); a special macro the front
// end does not define now is none
PrepMacro* lexer_lookup_macro(HashNameNode* name, Boolean skiphidden, PrepMacro** prev) {
    PrepMacro* macro;

    *prev = NULL;
    for (macro = lexer_macros[name->hashval]; macro; macro = macro->next) {
        if (macro->name == name) {
            if ((macro->flags & PREPMACRO_HIDDEN) && skiphidden) {
                return NULL;
            }
            if ((macro->flags & PREPMACRO_SPECIAL) && preprocessor_callbacks.specialmacro) {
                return preprocessor_callbacks.specialmacro(macro);
            }
            return macro;
        }
        *prev = macro;
    }
    return NULL;
}

// 0x4D6630
PrepMacro* lexer_find_macro(HashNameNode* name) {
    PrepMacro* prev;

    return lexer_lookup_macro(name, TRUE, &prev);
}

// 0x4DDD60
void lexer_add_keywords(const PrepKeyword* keywords, int count) {
    HashNameNode* name;
    LexKeyword* kw;

    while (count--) {
        name = GetHashNameNode(keywords->name);
        kw = galloc(sizeof(LexKeyword));
        PREP_ASSERT_AT(
            (keywords->token & 0x3FFF) == ((SInt16)((keywords->token & 0x3FFF) << 2) >> 2),
            "CPrepLexer.c",
            "lexer_add_keywords",
            8165
        );
        kw->name = name;
        kw->token = keywords->token;
        kw->flags = keywords->flags;
        kw->cond = keywords->cond;
        kw->next = lexer_keywords[name->hashval];
        lexer_keywords[name->hashval] = kw;
        keywords++;
    }
}

// 0x4D3F70: a macro expansion is being read
static Boolean lexer_in_macro(void) {
    return lexer_cur->mstream != NULL;
}

// 0x4D55A0: a token read from a string is placed in the string (its file) when the shell is the
// IDE's, or when the stream says so
Boolean lexer_stringpos(TStreamPos* pos) {
    PrepFile* string;

    if (lexer_cur && (string = lexer_cur->string) && (cparamblkptr->ideLocal || lexer_cur->unkC)) {
        pos->tokenfile = (struct CPrepFileInfo*)string;
        return TRUE;
    }
    return FALSE;
}

// 0x4D6100: the next token of the text being read, as the scanner reads it
short lexer_scan(PrepToken* tok) {
    short t;

    t = scanner_scan(tok);
    lexer_stringpos(&tok->pos);
    if (lexer_recording) {
        lexer_record(tok);
    }
    lexer_cur->started = 0;
    return t;
}

// 0x4D6140: a token's spelling goes to the recorded text
static void lexer_record(PrepToken* tok) {
    if (tok->space && !tok->linestart) {
        AppendGListByte(&lexer_glist_1AC, ' ');
    }
    AppendGListName(&lexer_glist_1AC, lexer_spell(tok, 0));
}

// 0x4D61B0: the recorded token is taken back
static void lexer_unrecord(PrepToken* tok) {
    if (tok->space && !tok->linestart) {
        lexer_glist_1AC.size--;
    }
    lexer_glist_1AC.size -= strlen(lexer_spell(tok, 0));
}

// 0x4D61E0: an end of line was read (the lines count, the shell hears of it)
static void lexer_newline(void) {
    TStreamPos pos;
    SInt32 line;

    lexer_cur->started = 1;
    if (!lexer_cur->mstream) {
        scanner_getpos(NULL, &pos);
        line = pos.tokenline;
        if (line - lexer_cur->line > 0) {
            lexer_lines += line - lexer_cur->line;
        }
        lexer_cur->line = line;
        if (preprocessor_callbacks.unk14) {
            preprocessor_callbacks.unk14();
        }
    }
}

// 0x4D6720: a token of a macro expansion as a lexer token
static void lexer_mtok_token(PrepToken* tok, LexMTok* mt) {
    tok->type = mt->type;
    tok->text = mt->text;
    tok->length = tok->srclength = strlen(tok->text);
    tok->space = (mt->flags & 1) != 0;
    tok->linestart = 0;
}

// 0x4D6A70: where the expansion being read was invoked, or the scanner's position
static void lexer_mpos(TStreamPos* pos) {
    LexMStream* ms;

    if ((ms = lexer_cur->mstream)) {
        *pos = ms->pos;
    } else {
        scanner_getpos(NULL, pos);
    }
}

// 0x4D6C30: the cursor's next token
static LexMTok* lexer_mcursor_next(LexMCursor* cursor) {
    if (cursor->cur) {
        cursor->prev = cursor->cur;
        cursor->cur = cursor->cur->next;
    }
    return cursor->cur;
}

// 0x4D6C50
static LexMTok* lexer_mcursor_cur(LexMCursor* cursor) {
    return cursor->cur;
}

// 0x4D7880
char* lexer_spell(PrepToken* tok, Boolean escape) {
    return lexer_spelltext(tok->type, tok->text, tok->length, escape);
}

// 0x4D70A0: the next token from the expansions being read, then from the text (stop: the expansion
// whose end is not left; flags: the token's, 1 when white space was before it)
static short lexer_gettoken(LexMStream* stop, PrepToken* tok, UInt8* flags) {
    Boolean popped;
    LexStream* cur;
    LexMTok* mt;
    short t;

    popped = FALSE;
    for (;;) {
        if (lexer_in_macro()) {
            if (!(mt = lexer_mcursor_cur(&lexer_cur->mstream->cursor)) &&
                lexer_cur->mstream != stop) {
                popped = TRUE;
                lexer_pop_mstream();
                continue;
            }
            t = mt->type;
            lexer_mcursor_next(&lexer_cur->mstream->cursor);
            if (t == PREPTK_EOL) {
                continue;
            }
            *flags = mt->flags | popped;
            lexer_mtok_token(tok, mt);
            lexer_mpos(&tok->pos);
            if (lexer_recording) {
                lexer_record(tok);
            }
            return t;
        }
        cur = lexer_cur;
        while (!(t = lexer_scan(tok)) &&
               lexer_byte_3D2 &&
               lexer_cur->prev &&
               !lexer_cur->unk25 &&
               lexer_cur->file->kind == PREPFILE_STRING) {
            scanner_save_state(lexer_cur->sstate);
            lexer_cur = lexer_cur->prev;
            scanner_restore_state(lexer_cur->sstate);
        }
        if (popped || tok->space) {
            tok->space = 1;
            *flags = 1;
        } else {
            *flags = 0;
        }
        if (lexer_cur != cur) {
            scanner_save_state(lexer_cur->sstate);
            lexer_cur = cur;
            scanner_restore_state(cur->sstate);
        }
        return t;
    }
}

void lexer_skip_line(void);

// 0x4D7200: the next token is of this type; if not, error code and the rest of the line skipped
static Boolean lexer_expect(PrepToken* tok, short type, short code) {
    UInt8 flags;

    if (lexer_gettoken(NULL, tok, &flags) == type) {
        return TRUE;
    }
    if (tok->type == PREPTK_EOL) {
        b137_func_004D5310(tok, 0xD);
    } else {
        b137_func_004D5310(tok, code);
        lexer_skip_line();
    }
    return FALSE;
}

// 0x4DDBD0: lexer_expect, the token read without macro expansion
static Boolean lexer_expect_scan(PrepToken* tok, short type, short code) {
    if (lexer_scan(tok) == type) {
        return TRUE;
    }
    if (tok->type == PREPTK_EOL) {
        b137_func_004D5310(tok, 0xD);
    } else {
        b137_func_004D5310(tok, code);
        lexer_skip_line();
    }
    return FALSE;
}

// 0x4D9160: the expansion being read ends
void lexer_pop_mstream(void) {
    PREP_ASSERT_AT(lexer_cur->mstream, "CPrepLexer.c", "lexer_pop_mstream", 4713);
    if (lexer_cur->mstream->macro) {
        lexer_cur->mstream->macro->flags &= ~PREPMACRO_ACTIVE;
    }
    lexer_cur->mstream = lexer_cur->mstream->next;
    if (!lexer_cur->keepopen && !--lexer_mstreams) {
        freeaheap();
    }
}

// 0x4DD940: an expansion that has the asm keyword (it is read again as assembly)
static Boolean lexer_has_asm(LexMList* list) {
    LexMTok* mt;
    LexKeyword* kw;

    for (mt = list->first; mt; mt = mt->next) {
        if (mt->type == PREPTK_IDENTIFIER &&
            strstr(mt->text, "asm") &&
            (kw = lexer_find_keyword(GetHashNameNodeExport(mt->text))) &&
            kw->token == 0x143) {
            return TRUE;
        }
    }
    return FALSE;
}

// 0x4DD9A0: the next token with the macros expanded and the directives done
short lexer_next(PrepToken* tok) {
    UInt8 space;
    UInt8 flags;
    UInt8 recording;
    HashNameNode* name;
    PrepMacro* macro;
    LexMList* list;
    UInt8 save;
    short t;

    space = 0;
    for (;;) {
        if (!lexer_cur) {
            tok->type = 0;
            return tok->type;
        }
        t = lexer_gettoken(NULL, tok, &flags);
        tok->space |= space;
        space = 0;
        switch (t) {
            case PREPTK_COMMENT:
                return tok->type;
            case PREPTK_EOL:
                lexer_newline();
                return tok->type;
            case PREPTK_IDENTIFIER:
                if (!lexer_guardoff) {
                    lexer_cur->guardcheck = 1;
                }
                if (lexer_cur->unk2E || (flags & LEXMTOK_NOEXPAND)) {
                    return tok->type;
                }
                name = GetHashNameNode(tok->text);
                if (!(macro = lexer_find_macro(name)) || (macro->flags & PREPMACRO_ACTIVE)) {
                    return tok->type;
                }
                tok->text = name->name;
                if (macro->nparams && !lexer_peek_lparen(NULL, 0)) {
                    return tok->type;
                }
                recording = 0;
                if (lexer_recording) {
                    recording = 1;
                    lexer_unrecord(tok);
                    lexer_recording = 0;
                }
                list = aalloc(sizeof(LexMList));
                lexer_expand_macro(macro, flags, &tok->pos, list);
                if (in_assembler || lexer_has_asm(list)) {
                    save = lexer_byte_3D2;
                    lexer_byte_3D2 = 1;
                    lexer_reparse_macro(&tok->pos);
                    lexer_byte_3D2 = save;
                }
                space = tok->space;
                lexer_recording = recording;
                continue;
            case 0:
                if (lexer_cur->unk25 || !lexer_pop()) {
                    return tok->type;
                }
                continue;
            case '#':
                if (!lexer_in_macro() && tok->linestart) {
                    lexer_directive(tok, 0);
                    continue;
                }
                if (!lexer_guardoff) {
                    lexer_cur->guardcheck = 1;
                }
                return tok->type;
            default:
                if (!lexer_guardoff) {
                    lexer_cur->guardcheck = 1;
                }
                return tok->type;
        }
    }
}

// 0x4DDCB0: no macro expansion until lexer_macro_expansion_unlock
void lexer_macro_expansion_lock(void) {
    lexer_cur->unk2E++;
}

// 0x4DDCC0
void lexer_macro_expansion_unlock(void) {
    PREP_ASSERT_AT(lexer_cur->unk2E, "CPrepLexer.c", "lexer_macro_expansion_unlock", 8118);
    lexer_cur->unk2E--;
}

// 0x4DF050: a token read ahead keeps a copy of its text
static void lexer_copytoken(PrepToken* dst, PrepToken* src) {
    SInt32 length;
    char* text;

    *dst = *src;
    length = src->length;
    text = galloc(length + 1);
    memcpy(text, src->text, length + 1);
    dst->text = text;
}

// 0x4DF0B0: the token n after the next one (0 at the end)
static short lexer_peek(PrepToken* tok, SInt32 n) {
    PrepToken* ahead;

    while (lexer_ahead_count <= lexer_ahead_pos + n) {
        if (!lexer_next(tok)) {
            return 0;
        }
        if (lexer_ahead_count >= lexer_ahead_size) {
            lexer_ahead_size = lexer_ahead_size ? lexer_ahead_size * 2 : 0x40;
            ahead = galloc(lexer_ahead_size * sizeof(PrepToken));
            memcpy(ahead, lexer_ahead, lexer_ahead_count * sizeof(PrepToken));
            lexer_ahead = ahead;
        }
        lexer_copytoken(&lexer_ahead[lexer_ahead_count++], tok);
    }
    if (lexer_ahead_count > lexer_ahead_pos + n) {
        *tok = lexer_ahead[lexer_ahead_pos + n];
        return tok->type;
    }
    return 0;
}

// 0x4DF1D0: n tokens read ahead are taken
void lexer_skipahead(SInt32 n) {
    PREP_ASSERT_AT(lexer_ahead_count >= n, "CPrepLexer.c", "lexer_skipahead", 9088);
    if (n + lexer_ahead_pos < lexer_ahead_count) {
        lexer_ahead_pos += n;
    } else {
        lexer_ahead_pos = lexer_ahead_count = 0;
    }
}

// 0x4DF230: the next token, read ahead or new
static short lexer_get(PrepToken* tok) {
    if (lexer_ahead_pos >= lexer_ahead_count) {
        lexer_next(tok);
        return tok->type;
    }
    *tok = lexer_ahead[lexer_ahead_pos];
    lexer_skipahead(1);
    return tok->type;
}

// 0x4DF2A0: a lexer token as a stream element of the parser
short lexer_convert(PrepToken* tok, TStreamElement* ts, Boolean inasm, Boolean keywords) {
    ts->spaceskip = tok->space;
    ts->linestart = tok->linestart;
    ts->tokenfile = tok->pos.tokenfile;
    ts->tokenoffset = tok->pos.tokenoffset;
    ts->tokenline = tok->pos.tokenline;
    ts->subtype = 0;
    switch (tok->type) {
        case PREPTK_PASTE:
        case PREPTK_COMMENT:
        case PREPTK_HEADER_A:
        case PREPTK_HEADER_Q:
            ts->tokentype = TK_ILLEGAL;
            break;
        case PREPTK_STRING32:
        case PREPTK_STRING16:
        case PREPTK_STRING:
            parselit(tok, ts);
            break;
        case PREPTK_CHAR32:
        case PREPTK_CHAR16:
        case PREPTK_CHAR:
            parselit(tok, ts);
            break;
        case PREPTK_NUMBER:
            lexer_number(tok, ts, inasm);
            break;
        case PREPTK_IDENTIFIER:
            lexer_identifier(tok, ts, keywords);
            break;
        case PREPTK_EOL:
        case PREPTK_ILLEGAL:
        case 0:
        default:
            ts->tokentype = tok->type;
            break;
    }
    return ts->tokentype;
}

// 0x4DF330: the pieces of a string become strings of another kind
static void lexer_widen(LexStrPiece* piece, short type) {
    for (; piece; piece = piece->next) {
        scanner_convert_string(piece->type, type, piece->encoding, &piece->text, &piece->length);
        piece->type = type;
    }
}

// 0x4DF370: the joined text of string pieces (the lexer's separator between them)
static void lexer_concat(LexStrPiece* first, const char** text, SInt32* length) {
    LexStrPiece* piece;
    SInt32 n;
    char* p;

    if (!first->next) {
        *text = first->text;
        *length = first->length;
        return;
    }
    n = 0;
    for (piece = first; piece; piece = piece->next) {
        n += piece->length;
        if (piece->next) {
            n += 2;
        }
    }
    *length = n;
    *text = p = lalloc(n + 1);
    for (piece = first; piece; piece = piece->next) {
        memcpy(p, piece->text, piece->length);
        p += piece->length;
        if (piece->next) {
            memcpy(p, "\\\x01", 2);
            p += 2;
        }
    }
    *p = 0;
}

// 0x4DF410: adjacent string literals become one (a narrow one takes the wider kind)
static void lexer_join_strings(short type, PrepToken* tok) {
    PrepToken next;
    LexStrPiece* last;
    LexStrPiece* first;
    SInt32 n;

    last = NULL;
    first = last;
    lexer_addpiece(&first, tok);
    last = first;
    for (;;) {
        n = 0;
        do {
            if (!lexer_peek(&next, n)) {
                goto done;
            }
            n++;
        } while (next.type == PREPTK_EOL || next.type == PREPTK_COMMENT);
        if (next.type > PREPTK_STRING || next.type < PREPTK_STRING32) {
            break;
        }
        lexer_skipahead(n);
        if (type == PREPTK_STRING) {
            if (next.type != PREPTK_STRING) {
                type = next.type;
                lexer_widen(first, next.type);
            }
        } else if (type == PREPTK_STRING16 && next.type == PREPTK_STRING32) {
            type = next.type;
            lexer_widen(first, next.type);
        }
        lexer_addpiece(&last, &next);
    }
done:
    lexer_concat(first, &tok->text, &tok->length);
    tok->type = type;
}

// 0x4DF4F0: a string literal's piece (its text copied)
static void lexer_addpiece(LexStrPiece** last, PrepToken* tok) {
    LexStrPiece* piece;

    piece = lalloc(sizeof(LexStrPiece));
    piece->length = tok->length;
    piece->text = lalloc(piece->length + 1);
    memcpy(piece->text, tok->text, piece->length + 1);
    piece->encoding = scanner_state.encoding;
    piece->type = tok->type;
    piece->next = NULL;
    if (*last) {
        (*last)->next = piece;
    }
    *last = piece;
}

// 0x4DF560: the parser's next token (lex): ends of lines dropped unless asked for, comments always,
// adjacent strings joined
short lexer_lex(
    PrepToken* tok, TStreamElement* ts, Boolean eoltokens, Boolean inasm, Boolean keywords
) {
    short t;

    do {
        t = lexer_get(tok);
    } while ((t == PREPTK_EOL && !eoltokens) || t == PREPTK_COMMENT);
    if (t <= PREPTK_STRING && t >= PREPTK_STRING32) {
        lexer_join_strings(t, tok);
    }
    lexer_convert(tok, ts, inasm, keywords);
    return ts->tokentype;
}

// 0x4DDE40: a keyword is one now
Boolean kwcheck(HashNameNode* name, LexKeyword* kw, const void* cond) {
    switch (kw->flags) {
        case 0:
            return TRUE;
        case 1:
            return FALSE;
        case PREPKW_OPTION:
            return *(const UInt8*)cond != 0;
        case PREPKW_NOTOPTION:
            return *(const UInt8*)cond == 0;
        case PREPKW_FUNC:
            return ((Boolean (*)(const char*, SInt16))cond)(name->name, kw->token);
        default:
            preprocessor_assert(1, NULL, "CPrepLexer.c", "kwcheck", 8187);
            return FALSE;
    }
}

// 0x4DDE00: the keyword a name is now
LexKeyword* lexer_find_keyword(HashNameNode* name) {
    LexKeyword* kw;

    for (kw = lexer_keywords[name->hashval]; kw; kw = kw->next) {
        if (kw->name == name && kwcheck(name, kw, kw->cond)) {
            return kw;
        }
    }
    return NULL;
}

// 0x4DDEB0: an identifier, or the keyword it is (keywords: when they are looked for)
static void lexer_identifier(PrepToken* tok, TStreamElement* ts, Boolean keywords) {
    HashNameNode* name;
    LexKeyword* kw;

    name = GetHashNameNode(tok->text);
    if (keywords && (kw = lexer_find_keyword(name))) {
        ts->tokentype = kw->token;
        return;
    }
    ts->tokentype = TK_IDENTIFIER;
    ts->data.tkidentifier = name;
}

// 0x4DDEF0: a floating constant's suffix and type (the value is a long double's until then)
static void lexer_floatsuffix(PrepToken* tok, TStreamElement* ts, const char* p) {
    SInt16 type;

    switch (*p) {
        case 0:
            if (copts.float_constants) {
                type = 0xE;
                if (stfloat.size != stlongdouble.size) {
                    ts->data.tkfloatconst =
                        CMach_CalcFloatConvert((Type*)&stfloat, ts->data.tkfloatconst);
                }
            } else {
                type = 0x10;
                if (stdouble.size != stlongdouble.size) {
                    ts->data.tkfloatconst =
                        CMach_CalcFloatConvert((Type*)&stdouble, ts->data.tkfloatconst);
                }
            }
            break;
        case 'D':
        case 'd':
            if (copts.ANSIstrict) {
                break;
            }
            p++;
            type = 0x10;
            if (stdouble.size != stlongdouble.size) {
                ts->data.tkfloatconst =
                    CMach_CalcFloatConvert((Type*)&stdouble, ts->data.tkfloatconst);
            }
            break;
        case 'F':
        case 'f':
            p++;
            type = 0xE;
            if (stfloat.size != stlongdouble.size) {
                ts->data.tkfloatconst =
                    CMach_CalcFloatConvert((Type*)&stfloat, ts->data.tkfloatconst);
            }
            break;
        case 'L':
        case 'l':
            p++;
            type = 0x11;
            break;
    }
    if (*p) {
        b137_func_004D5310(tok, 0x158);
        type = 0x10;
    }
    ts->subtype = type;
}

// 0x4DE010: an integer constant's suffix and type (nondecimal: octal, hex or binary)
static void lexer_intsuffix(PrepToken* tok, TStreamElement* ts, const char* p, Boolean nondecimal) {
    Boolean islonglong;
    Boolean islong;
    Boolean isunsigned;

    islonglong = FALSE;
    islong = islonglong;
    isunsigned = islong;
    switch (*p) {
        case '+':
        case '-':
            b137_func_004D5310(tok, 0x18E, p);
            break;
        case 'U':
        case 'u':
            p++;
            isunsigned = TRUE;
            if (*p == 'l' || *p == 'L') {
                p++;
                islong = TRUE;
                if (copts.longlong && (*p == 'l' || *p == 'L')) {
                    p++;
                    islonglong = TRUE;
                }
            }
            break;
        case 'L':
        case 'l':
            p++;
            islong = TRUE;
            if (*p == 'u' || *p == 'U') {
                p++;
                isunsigned = TRUE;
            } else if (copts.longlong && (*p == 'l' || *p == 'L')) {
                p++;
                islonglong = TRUE;
                if (*p == 'u' || *p == 'U') {
                    p++;
                    isunsigned = TRUE;
                }
            }
            break;
        case 'I':
        case 'i':
            if (copts.cpp_extensions &&
                !copts.ANSIstrict &&
                copts.longlong &&
                *++p == '6' &&
                *++p == '4') {
                islonglong = TRUE;
                p++;
                islong = islonglong;
            }
            break;
    }
    if (CInt64_IsNegative(&ts->data.tkintconst)) {
        if (!islong && !isunsigned && !nondecimal && copts.c9x && copts.longlong) {
            if (copts.ANSIstrict) {
                goto overflow;
            }
            b137_func_004D5370(tok, 0x37);
        }
        isunsigned = TRUE;
    }
    if (*p) {
        b137_func_004D5310(tok, 0x157);
        ts->subtype = 7;
        return;
    }
    if (!islonglong) {
        if (!islong) {
            if (!isunsigned && CInt64_IsInRange(ts->data.tkintconst, stsignedint.size)) {
                ts->subtype = 7;
                return;
            }
            if ((nondecimal || isunsigned) &&
                CInt64_IsInURange(ts->data.tkintconst, stunsignedint.size)) {
                ts->subtype = 8;
                return;
            }
        }
        if (!isunsigned && CInt64_IsInRange(ts->data.tkintconst, stsignedlong.size)) {
            ts->subtype = 9;
            return;
        }
        if (!islong && !isunsigned && copts.c9x && copts.longlong) {
            if (CInt64_IsInRange(ts->data.tkintconst, stsignedlonglong.size)) {
                ts->subtype = 0xB;
                return;
            }
            goto overflow;
        }
        if (CInt64_IsInURange(ts->data.tkintconst, stunsignedlong.size)) {
            ts->subtype = 0xA;
            return;
        }
    }
    if (copts.longlong) {
        if (!isunsigned && CInt64_IsInRange(ts->data.tkintconst, stsignedlonglong.size)) {
            ts->subtype = 0xB;
            return;
        }
        if (CInt64_IsInURange(ts->data.tkintconst, stsignedlonglong.size)) {
            ts->subtype = 0xC;
            return;
        }
    }
overflow:
    b137_func_004D5310(tok, 0x37);
    ts->data.tkintconst = cint64_zero;
    ts->subtype = 7;
}

// 0x4DE3B0: a preprocessing number as the parser's constant (in assembly the back end's first)
void lexer_number(PrepToken* tok, TStreamElement* ts, Boolean inasm) {
    const char* text;
    const char* p;
    const char* (*asmnumber)(TStreamElement* ts, const char* text);
    const char* end;
    Boolean overflow;
    Boolean underflow;
    Boolean octal;
    Boolean fail;
    char c;

    text = tok->text;
    p = text;
    if (inasm &&
        (asmnumber = (const char* (*)(TStreamElement*, const char*))preprocessor_callbacks.unk50) &&
        (end = asmnumber(ts, text)) &&
        !*end) {
        return;
    }
    if (*text == '0') {
        c = *++p;
        if (c == 'x' || c == 'X') {
            for (; c; c = *++p) {
                if (c == 'p' || c == 'P') {
                    goto hexfloat;
                }
            }
            ts->tokentype = TK_INTCONST;
            end = CInt64_ScanHexString(&ts->data.tkintconst, (char*)tok->text + 2, &fail);
            lexer_intsuffix(tok, ts, end, TRUE);
            return;
        }
        if (!copts.ANSIstrict && (c == 'b' || c == 'B')) {
            ts->tokentype = TK_INTCONST;
            end = CInt64_ScanBinString(&ts->data.tkintconst, (char*)tok->text + 2, &fail);
            lexer_intsuffix(tok, ts, end, TRUE);
            return;
        }
        octal = TRUE;
    } else {
        octal = FALSE;
    }
    while (*p >= '0' && *p <= '9') {
        p++;
    }
    switch (*p) {
        case '.':
        case 'E':
        case 'F':
        case 'e':
        case 'f':
            ts->tokentype = TK_FLOATCONST;
            ts->subtype = 0;
            end = CMach_ScanFloat(tok->text, &ts->data.tkfloatconst, &overflow);
            if (overflow) {
                b137_func_004D5310(tok, 0x37);
            }
            lexer_floatsuffix(tok, ts, end);
            return;
    }
    ts->tokentype = TK_INTCONST;
    ts->subtype = 0;
    if (octal) {
        end = CInt64_ScanOctString(&ts->data.tkintconst, (char*)tok->text, &fail);
    } else {
        end = CInt64_ScanDecString(&ts->data.tkintconst, (char*)tok->text, &fail);
    }
    lexer_intsuffix(tok, ts, end, octal);
    return;

hexfloat:
    ts->tokentype = TK_FLOATCONST;
    ts->subtype = 0;
    end = CInt64_ScanHexFloat(tok->text, &ts->data.tkfloatconst, &overflow, &underflow);
    if (overflow) {
        b137_func_004D5310(tok, 0x37);
    } else if (underflow && copts.pedantic) {
        b137_func_004D5370(tok, 0x15F);
    }
    lexer_floatsuffix(tok, ts, end);
}

// 0x4DF5C0
void lexer_start(void) {}

extern UInt8 b137_data_0063D6F3; // copts +0x179: universal character names of basic characters
extern UInt8 b137_data_0063D6F5; // copts +0x17B: mpwc_newline (\n and \r swapped)
extern UInt8 b137_data_0063D70F; // copts +0x195: an unknown escape is an error
extern UInt8 b137_data_0063D73D; // copts +0x1C3: an unknown escape is warned about
extern UInt8 scanner_class[]; // the character classes (0x80: a basic character)
extern void* b137_data_0063A694; // a literal handler (never set)

// 0x4DE8C0: a hex digit's value, or -1
static SInt32 lexer_hexdigit(UInt32 c) {
    if (c < 0x100) {
        return scanner_hexdigit(c);
    }
    return -1;
}

// 0x4DE5E0: the escape sequence after a backslash at *pp
static UInt32 lexer_escape(PrepToken* tok, const char** pp) {
    SInt32 c;
    UInt32 value;
    SInt32 digit;
    SInt32 count;
    char str[2];

    c = *(*pp)++;
    value = 0;
    switch (c) {
        case 'a':
            return 7;
        case 'b':
            return 8;
        case 't':
            return 9;
        case 'v':
            return 0xB;
        case 'f':
            return 0xC;
        case 'n':
            return b137_data_0063D6F5 ? 0xD : 0xA;
        case 'r':
            return b137_data_0063D6F5 ? 0xA : 0xD;
        case 'e':
            return 0x1B;
        case 'x':
            count = 0;
            while ((digit = lexer_hexdigit(**pp)) != -1) {
                (*pp)++;
                value = (value << 4) + digit;
                count++;
            }
            if (!count) {
                b137_func_004D5310(tok, 1);
            }
            return value;
        case 'u':
        case 'U':
            digit = 0;
            for (count = 0; count < (c == 'u' ? 4 : 8); count++) {
                if ((digit = lexer_hexdigit(**pp)) == -1) {
                    break;
                }
                value = (value << 4) + digit;
                (*pp)++;
            }
            if (digit == -1) {
                b137_func_004D5310(tok, 1);
            }
            if (value <= 0x9F && (scanner_class[value] & 0x80) && b137_data_0063D6F3) {
                b137_func_004D5310(tok, 0x15B, value);
            }
            return value;
    }
    if (c >= '0' && c <= '7') {
        value = c - '0';
        for (count = 1; count < 3; count++) {
            c = **pp;
            if (c < '0' || c > '7') {
                break;
            }
            (*pp)++;
            value = value * 8 + c - '0';
        }
        return value;
    }
    if (c != '\\' && c != '\'' && c != '?' && c != '"') {
        str[0] = c;
        str[1] = 0;
        if (b137_data_0063D70F) {
            b137_func_004D5310(tok, 0x14D, str);
        } else if (b137_data_0063D73D) {
            b137_func_004D5370(tok, 0x14D, str);
        }
    }
    return c;
}

// 0x4DEF30: a character constant's value with one more character
static void lexer_accum(CInt64* value, SInt32 width, UInt32 c) {
    CInt64 shift;
    CInt64 bits;

    CInt64_SetULong(&shift, width * 8);
    CInt64_SetULong(&bits, c);
    *value = CInt64_Or(CInt64_Shl(*value, shift), bits);
}

// 0x4DEF80: a character of a string
static void lexer_store(char* p, SInt32 width, UInt32 c) {
    if (width == 1) {
        *p = c;
    } else if (width == 2) {
        *(UInt16*)p = c;
    } else {
        *(UInt32*)p = c;
    }
}

// 0x4DEFC0
static void lexer_accumbytes(CInt64* value, SInt32 width, const char* p, const char* end) {
    while (p < end) {
        lexer_accum(value, width, (UInt8)*p++);
    }
}

// 0x4DF000
static void lexer_storebytes(char* dst, SInt32 width, const char* p, const char* end) {
    while (p < end) {
        lexer_store(dst, width, (UInt8)*p++);
        dst += width;
    }
}

// 0x4DE8E0: a string or character literal as the parser's token: a string's characters (zero
// terminated, or with a length first for "\p"), a character constant's value
void parselit(PrepToken* tok, TStreamElement* ts) {
    LitScan scan;
    CInt64 value;
    Boolean isstring;
    Boolean wide;
    Boolean ispascal;
    Boolean ok;
    SInt32 width;
    UInt32 mask;
    SInt32 size;
    SInt32 n;
    UInt32 c;
    char* buffer;
    Type* littype;

    value = cint64_zero;
    isstring = tok->type >= PREPTK_STRING32 && tok->type <= PREPTK_STRING;
    switch (tok->type) {
        case PREPTK_STRING:
        case PREPTK_CHAR:
            width = 1;
            mask = 0xFF;
            wide = 0;
            break;
        case PREPTK_STRING16:
        case PREPTK_CHAR16:
            width = 2;
            mask = 0xFFFF;
            wide = 1;
            break;
        case PREPTK_STRING32:
        case PREPTK_CHAR32:
            width = 4;
            mask = 0xFFFFFFFF;
            wide = 1;
            break;
        default:
            preprocessor_assert(1, NULL, "CPrepLexer.c", "parselit", 0x21FE);
            break;
    }
    if (!isstring && tok->length == 0) {
        b137_func_004D5310(tok, 1);
    }

    litscan_init(&scan, tok);
    size = (scan.end - scan.cur + 1) * width;
    n = 0;
    buffer = galloc(size);
    ispascal = 0;
    if (isstring && scan.cur[0] == '\\' && scan.cur[1] == 'p') {
        n += width;
        ispascal = 1;
        scan.cur += 2;
    }
    while (!litscan_atend(&scan)) {
        if (n >= size) {
            preprocessor_assert(1, NULL, "CPrepLexer.c", "parselit", 0x2218);
        }
        if (litscan_get(&scan) == '\\') {
            // a multibyte character ending in a backslash byte: all but that byte
            if (scanner_state.multibyte && scan.next - scan.cur > 1) {
                if (isstring) {
                    lexer_storebytes(buffer + n, width, scan.cur, scan.next - 1);
                    n += (scan.next - 1 - scan.cur) * width;
                } else {
                    lexer_accumbytes(&value, width, scan.cur, scan.next - 1);
                }
            }
            litscan_advance(&scan);
            if (*scan.cur == 1) {
                scan.cur++;
            } else {
                c = lexer_escape(tok, &scan.cur);
                if (c & ~mask) {
                    b137_func_004D5370(tok, 0x159);
                }
                if (isstring) {
                    lexer_store(buffer + n, width, c);
                    n += width;
                } else {
                    lexer_accum(&value, width, c);
                    n++;
                }
            }
        } else {
            if (isstring) {
                lexer_storebytes(buffer + n, width, scan.cur, scan.next);
                n += (scan.next - scan.cur) * width;
            } else {
                lexer_accumbytes(&value, width, scan.cur, scan.next);
                n += scan.next - scan.cur;
            }
            litscan_advance(&scan);
        }
    }
    litscan_done(&scan);

    if (isstring) {
        if (!ispascal) {
            lexer_store(buffer + n, width, 0);
            n += width;
        } else {
            n -= width;
            c = n / width;
            if (c & ~mask) {
                b137_func_004D5310(tok, 7);
                c = mask;
            }
            lexer_store(buffer, width, c);
            n += width;
        }
        ts->tokentype = (tok->type == PREPTK_STRING) ? TK_STRING : TK_STRING_WIDE;
        if (preprocessor_callbacks.literaltype) {
            preprocessor_callbacks.literaltype(
                width, TRUE, ispascal, wide, &ts->subtype, &littype, &ok
            );
        } else {
            ts->subtype = ATOM_CHAR;
            littype = TYPE(&stchar);
        }
        ts->data.tkstring.data = buffer;
        ts->data.tkstring.size = (ts->data.tkstring.size & 0x80000000) | (n & 0x7FFFFFFF);
        ts->stringflags = (ts->stringflags & ~1) | (ispascal & 1);
        return;
    }

    if (n > 1) {
        if (n & (n - 1)) {
            b137_func_004D5310(tok, 1);
            n -= n & (n - 1);
        }
        width *= n;
        if (width > stsignedlonglong.size) {
            b137_func_004D5310(tok, 0x15A);
            width = 8;
        }
    }
    ts->tokentype = TK_INTCONST;
    if (preprocessor_callbacks.literaltype) {
        preprocessor_callbacks.literaltype(
            width, FALSE, ispascal, wide, &ts->subtype, &littype, &ok
        );
    } else {
        ts->subtype = ATOM_CHAR;
        littype = TYPE(&stchar);
        ok = 1;
    }
    if (ok) {
        switch (width) {
            case 1:
                CInt64_ConvertInt8(&value);
                break;
            case 2:
                CInt64_ConvertInt16(&value);
                break;
            case 4:
                CInt64_ConvertInt32(&value);
                break;
            case 8:
                break;
            default:
                preprocessor_assert(1, NULL, "CPrepLexer.c", "parselit", 0x228B);
                break;
        }
    }
    ts->data.tkintconst = value;
}

// ---------------------------------------------------------------------------------------------
// the directives (0x4DA610..0x4DBC50, 0x4DD3D0): the open conditionals (each with what an include
// guard test needs), skipping the groups not taken, and the dispatch on the directive's name.
// Each directive leaves a signature in lexer_glist_188 ('#', its letter, its text) that tells
// whether the file is wholly inside an include guard.

// a conditional's states
enum {
    LEXIF_TAKEN = 0, // its group is read
    LEXIF_LOOKING = 1, // not yet taken: a later #elif or #else may be
    LEXIF_ELSE = 2, // its #else is read
    LEXIF_DEAD = 3, // inside a group not read, or taken already: nothing more is read
    LEXIF_DONE = 4 // after an #else that is not read
};

static PrepToken lexer_dirtok; // 0x609826: the directive being done
static SInt32 lexer_ifguardpos; // 0x609B4E
static UInt8 lexer_ifnotguard; // 0x609B52: the conditional cannot be an include guard
static TStreamPos lexer_dirend; // 0x609B54: where the directive's text ends
static TStreamPos lexer_dirstart; // 0x609B60: and starts
static UInt8 lexer_skipping; // 0x60E198: the groups not taken are being skipped
// 0x60E1B0: where the recorded text ends: lexer_glist_1AC's size
#define lexer_recmark lexer_glist_1AC.size

static void lexer_prepdefine(void);
static void lexer_prepundef(void);
static void lexer_preppragma(PrepToken* ref, UInt8* checkend);
static void lexer_prepline(PrepToken* tok);
static void lexer_prepinclude(Boolean import);
void lexer_preperror(PrepToken* tok, int kind, int code); // #error, #warning
extern PrepToken b137_data_00609A46; // where the #if expression went wrong
extern SInt16 b137_data_00609A62; // and that it did
extern UInt8 b137_data_0064669E;

#define LEXIF_TOP() (&b137_data_00609B70[lexer_iflevel - 1])

// 0x4DD920
static void lexer_set_recmark(SInt32 mark) {
    lexer_recmark = mark;
}

// 0x4DD930
static SInt32 lexer_get_recmark(void) {
    return lexer_recmark;
}

// 0x4D6180: the token is read again
static void lexer_unscan(PrepToken* tok) {
    if (lexer_recording) {
        lexer_unrecord(tok);
    }
    lexer_cur->started = 0;
    scanner_unscan();
}

// 0x4D43F0: the expansions being read end
static void lexer_pop_mstreams(void) {
    while (lexer_cur->mstream) {
        lexer_pop_mstream();
    }
}

// 0x4D6250: the rest of the line is skipped
void lexer_skip_line(void) {
    PrepToken tok;

    if (lexer_recording) {
        while (lexer_in_macro()) {
            lexer_next(&tok);
        }
        do {
            lexer_scan(&tok);
        } while (tok.type != PREPTK_EOL && tok.type);
        lexer_unscan(&tok);
        return;
    }
    lexer_pop_mstreams();
    scanner_skipline();
}

// 0x4D6DE0: only white space (or comments) is left on the line
static Boolean lexer_line_empty(void) {
    LexMStream* ms;
    LexMCursor cursor;
    LexMTok* mt;
    ScanPos pos;
    PrepToken tok;
    short t;

    for (ms = lexer_cur->mstream; ms; ms = ms->next) {
        cursor = ms->cursor;
        for (mt = lexer_mcursor_cur(&cursor); mt; mt = lexer_mcursor_next(&cursor)) {
            if (mt->type != PREPTK_STRING16 &&
                mt->type != PREPTK_STRING32 &&
                mt->type != PREPTK_COMMENT) {
                return mt->type == PREPTK_EOL;
            }
        }
    }
    scanner_savepos(&pos);
    do {
        t = scanner_scan(&tok);
    } while (t == PREPTK_COMMENT);
    scanner_restorepos(&pos);
    return t == PREPTK_EOL || t == 0;
}

// 0x4DDD10: tokens after the directive (strict ANSI) are an error, then skipped
static Boolean lexer_check_line_end(void) {
    TStreamPos pos;
    PrepToken tok;
    Boolean empty;

    if ((empty = lexer_line_empty())) {
        return empty;
    }
    scanner_getpos(NULL, &pos);
    preprocessor_init_token(&pos, &tok);
    b137_func_004D5310(&tok, 0xE);
    lexer_skip_line();
    return empty;
}

// 0x4DB3D0: the signature cannot be read
static void lexer_guard_unknown(char code) {
    if (!LEXIF_TOP()->notguard) {
        AppendGListByte(&lexer_glist_188, '?');
    }
}

// 0x4DB2C0: the directive's text goes to the signature
static void lexer_guard_record(char code) {
    Boolean notguard;
    PrepFile* file;

    if (code == 'i') {
        notguard = lexer_ifnotguard;
    } else {
        notguard = LEXIF_TOP()->notguard;
    }
    if (notguard) {
        return;
    }
    if (lexer_dirstart.tokenfile != lexer_dirend.tokenfile ||
        (UInt32)lexer_dirstart.tokenoffset >= (UInt32)lexer_dirend.tokenoffset) {
        lexer_guard_unknown('i');
        return;
    }
    if (code == 'l') {
        if (lexer_cur->guardcheck) {
            lexer_guard_broken();
        } else if ((*lexer_glist_188.data)[lexer_guardpos - 1] != '$' && lexer_iflevel > 0) {
            LEXIF_TOP()->guardok = 0;
        }
    }
    AppendGListByte(&lexer_glist_188, '#');
    AppendGListByte(&lexer_glist_188, code);
    file = lexer_cur->file;
    scanner_append_text(
        &lexer_glist_188,
        file->text,
        file->encoding,
        lexer_dirstart.tokenoffset,
        lexer_dirend.tokenoffset
    );
    AppendGListByte(&lexer_glist_188, '\n');
}

// 0x4DB400: the line is skipped, its text recorded
static void lexer_guard_line(char code) {
    UInt8 saved = lexer_cur->guardcheck;

    scanner_getpos(NULL, &lexer_dirstart);
    lexer_skip_line();
    scanner_getpos(NULL, &lexer_dirend);
    lexer_cur->guardcheck = saved;
    lexer_guard_record(code);
}

// 0x4DB5E0: an #ifdef's name to the signature
static void lexer_guard_ifname(char code, PrepToken* tok) {
    char buf[16];

    if (lexer_ifnotguard) {
        return;
    }
    snprintf(buf, sizeof(buf), "%d", (int)strlen(tok->text));
    AppendGListByte(&lexer_glist_188, '#');
    AppendGListByte(&lexer_glist_188, code);
    AppendGListName(&lexer_glist_188, buf);
    AppendGListName(&lexer_glist_188, tok->text);
}

// 0x4DBAE0 (#else) and 0x4DBBE0 (#endif)
static void lexer_guard_mark(char code) {
    LexIf* lif;

    if (lexer_iflevel <= 0 || (lif = LEXIF_TOP())->notguard) {
        return;
    }
    if (lexer_cur->guardcheck) {
        lexer_guard_broken();
    } else if ((*lexer_glist_188.data)[lexer_guardpos - 1] != '$') {
        lif->guardok = 0;
    }
    AppendGListByte(&lexer_glist_188, '#');
    AppendGListByte(&lexer_glist_188, code);
}

// 0x4DA680: a conditional opens
static void lexer_push_if(SInt16 state) {
    LexIf* lif;

    if (lexer_iflevel >= LEX_MAX_DEPTH) {
        b137_func_004D5310(&lexer_dirtok, 0x74);
        b137_func_004D43C0();
        return;
    }
    lif = &b137_data_00609B70[lexer_iflevel];
    lif->state = state;
    lif->tok = lexer_dirtok;
    lif->guardpos = lexer_ifguardpos;
    lif->notguard = lexer_ifnotguard;
    lif->guardok = 1;
    lif->guardbroken = 0;
    lexer_iflevel++;
}

static void lexer_skip_groups(void);

// 0x4DA840
static void lexer_push_taken(void) {
    lexer_push_if(LEXIF_TAKEN);
}

// 0x4DA850: a conditional whose group is not read (dead: one inside a group not read)
static void lexer_push_skipped(Boolean looking) {
    if (looking) {
        lexer_push_if(LEXIF_LOOKING);
        lexer_skip_groups();
    } else {
        lexer_push_if(LEXIF_DEAD);
    }
}

static Boolean lexer_if_skipping(void) {
    switch (LEXIF_TOP()->state) {
        case LEXIF_LOOKING:
        case LEXIF_DEAD:
        case LEXIF_DONE:
            return 1;
    }
    return 0;
}

// 0x4DA870: the lines are skipped up to the directive that ends the group
static void lexer_skip_groups(void) {
    PrepToken tok;
    UInt8 savedE;
    UInt8 savedskip;
    short t;

    savedE = scanner_set_unkE(1);
    savedskip = lexer_skipping;
    lexer_skipping = 1;
    while (lexer_iflevel > 0 && lexer_if_skipping()) {
        lexer_pop_mstreams();
        for (;;) {
            t = lexer_scan(&tok);
            if (t == PREPTK_EOL) {
                lexer_newline();
                continue;
            }
            if (t == 0) {
                if (lexer_iflevel > 0) {
                    tok = LEXIF_TOP()->tok;
                    b137_func_004D5310(&tok, LEX_ERR_UNTERMINATEDIF);
                } else {
                    b137_func_004D5310(NULL, LEX_ERR_UNTERMINATEDIF);
                }
                if (!lexer_pop()) {
                    lexer_iflevel = 0;
                    b137_func_004D43C0();
                    goto done;
                }
                continue;
            }
            if (t == '#') {
                if (tok.linestart) {
                    lexer_directive(&tok, 1);
                    break;
                }
                continue;
            }
            lexer_guard_broken();
            lexer_skip_line();
        }
    }
done:
    scanner_set_unkE(savedE);
    lexer_skipping = savedskip;
}

// 0x4DA720: a conditional ends
static void lexer_pop_if(void) {
    LexIf* lif;

    if (lexer_iflevel <= 0) {
        b137_func_004D5310(&lexer_dirtok, 0x12);
        return;
    }
    lif = LEXIF_TOP();
    if (lif->state == LEXIF_TAKEN || lif->state == LEXIF_LOOKING || !lif->guardok) {
        if (lexer_iflevel > 1) {
            b137_data_00609B70[lexer_iflevel - 2].guardok = 0;
        }
    } else {
        lexer_guardpos = lif->guardpos;
        lexer_guard_broken();
    }
    lexer_cur->guardcheck = LEXIF_TOP()->notguard;
    switch (LEXIF_TOP()->state) {
        case LEXIF_LOOKING:
        case LEXIF_DEAD:
        case LEXIF_DONE:
            lexer_iflevel--;
            return;
    }
    lexer_iflevel--;
    if (lexer_iflevel > 0 && lexer_if_skipping()) {
        lexer_skip_groups();
    }
}

// the value of an #if expression (b137's copy of CPrep.c's PrepValue)
typedef struct LexValue {
    CInt64 val;
    char is_unsigned;
} LexValue;

static void lexer_unscan(PrepToken* tok);
void lexer_skip_line(void);
static LexValue lexer_eval_cond(void);

// 0x4D9C50: the type an #if expression is evaluated in (CPrep.c's CPrep_GetPrepType)
static Type* lexer_prep_type(LexValue* pv) {
    if (copts.longlong_prepeval || copts.c9x) {
        if (pv->is_unsigned) {
            return TYPE(&stunsignedlonglong);
        } else {
            return TYPE(&stsignedlonglong);
        }
    } else {
        if (pv->is_unsigned) {
            return TYPE(&stunsignedlong);
        } else {
            return TYPE(&stsignedlong);
        }
    }
}

// 0x4D9C90: a number of this integral type is unsigned in #if (2 is plain char)
static Boolean lexer_unsigned_type(short type) {
    Boolean isunsigned;

    isunsigned = type == 3 || type == 6 || type == 8 || type == 10 || type == 12;
    if (isunsigned || (type == 2 && copts.unsigned_char)) {
        return TRUE;
    }
    return FALSE;
}

// 0x4D9CE0: a unary expression of #if; the token after it is read into lexer_exprtok
static LexValue lexer_eval_unary(void) {
    TStreamElement ts;
    LexValue val;
    Boolean paren;
    UInt8 flags;

    lexer_next(&b137_data_00609A46);
    b137_data_00609A62 = lexer_convert(&b137_data_00609A46, &ts, 0, 1);
    switch (b137_data_00609A62) {
        case TK_EOL:
            b137_func_004D5310(&b137_data_00609A46, 0xD);
            val.val = cint64_zero;
            val.is_unsigned = FALSE;
            break;

        case '-':
            val = lexer_eval_unary();
            val.val = CMach_CalcIntMonadic(lexer_prep_type(&val), '-', val.val);
            return val;

        case '+':
            val = lexer_eval_unary();
            return val;

        case '!':
            val = lexer_eval_unary();
            CInt64_SetLong(&val.val, CInt64_IsZero(&val.val));
            return val;

        case '~':
            val = lexer_eval_unary();
            val.val = CMach_CalcIntMonadic(lexer_prep_type(&val), '~', val.val);
            return val;

        case '(':
            val = lexer_eval_cond();
            if (b137_data_00609A62 != ')') {
                b137_func_004D5310(&b137_data_00609A46, 0x10);
                return val;
            }
            break;

        case TK_INTCONST:
            val.val = ts.data.tkintconst;
            val.is_unsigned = lexer_unsigned_type(ts.subtype);
            break;

        case TK_IDENTIFIER:
            if (!strcmp(b137_data_00609A46.text, "true")) {
                val.val = cint64_one;
                val.is_unsigned = TRUE;
                break;
            }
            if (!strcmp(b137_data_00609A46.text, "false")) {
                val.val = cint64_zero;
                val.is_unsigned = TRUE;
                break;
            }
            val.val = cint64_zero;
            val.is_unsigned = FALSE;
            if (!strcmp(b137_data_00609A46.text, "defined")) {
                b137_data_00609A62 = lexer_gettoken(NULL, &b137_data_00609A46, &flags);
                paren = b137_data_00609A62 == '(';
                if (paren && !lexer_expect(&b137_data_00609A46, PREPTK_IDENTIFIER, 8)) {
                    break;
                }
                if (lexer_find_macro(GetHashNameNode(b137_data_00609A46.text))) {
                    val.val = cint64_one;
                }
                if (paren) {
                    lexer_expect(&b137_data_00609A46, ')', 0x10);
                }
            } else if (!b137_data_0064669E && copts.warn_undefmacro) {
                b137_func_004D5370(&b137_data_00609A46, 0x16B, b137_data_00609A46.text);
            }
            break;

        default:
            if (!strcmp(b137_data_00609A46.text, "true")) {
                val.val = cint64_one;
                val.is_unsigned = TRUE;
                break;
            }
            if (!strcmp(b137_data_00609A46.text, "false")) {
                val.val = cint64_zero;
                val.is_unsigned = TRUE;
                break;
            }
            b137_func_004D5310(&b137_data_00609A46, 0x155);
            val.val = cint64_zero;
            val.is_unsigned = TRUE;
            break;
    }
    if (lexer_next(&b137_data_00609A46) != PREPTK_EOL) {
        b137_data_00609A62 = lexer_convert(&b137_data_00609A46, &ts, 0, 1);
    } else {
        lexer_unscan(&b137_data_00609A46);
        b137_data_00609A62 = 0;
    }
    return val;
}

// 0x4DA160: a binary operator's precedence in #if (0: not one)
static short lexer_binary_prec(short t) {
    switch (t) {
        case '%':
        case '*':
        case '/':
            return 11;
        case '+':
        case '-':
            return 10;
        case TK_SHL:
        case TK_SHR:
            return 9;
        case '<':
        case '>':
        case TK_LESS_EQUAL:
        case TK_GREATER_EQUAL:
            return 8;
        case TK_LOGICAL_EQ:
        case TK_LOGICAL_NE:
            return 7;
        case '&':
            return 6;
        case '^':
            return 5;
        case '|':
            return 4;
        case TK_LOGICAL_AND:
            return 3;
        case TK_LOGICAL_OR:
            return 2;
        default:
            return 0;
    }
}

// 0x4DA220: a binary expression of #if whose operators bind tighter than limit (rhs: its first
// operand, read already)
static LexValue lexer_eval_binary(LexValue* rhs, short limit) {
    short (*getprec)(short);
    LexValue a;
    LexValue b;
    short op;
    short prec;
    short newprec;
    UInt8 saved;

    getprec = preprocessor_callbacks.getprec;
    if (!getprec) {
        getprec = lexer_binary_prec;
    }
    if (!rhs) {
        a = lexer_eval_unary();
    } else {
        a = *rhs;
    }

    while (1) {
        if (!(prec = getprec(op = b137_data_00609A62))) {
            return a;
        }
        if (b137_data_00609A46.type == PREPTK_EOL) {
            b137_func_004D5310(&b137_data_00609A46, 0xD);
            return a;
        }
        // the right operand of a decided && or || is not evaluated
        saved = b137_data_0064669E;
        if ((int)op == TK_LOGICAL_AND && CInt64_IsZero(&a.val)) {
            b137_data_0064669E = 1;
        }
        if ((int)op == TK_LOGICAL_OR && !CInt64_IsZero(&a.val)) {
            b137_data_0064669E = 1;
        }
        b = lexer_eval_unary();
        b137_data_0064669E = saved;
        while (1) {
            if (b137_data_00609A62 == ')' || b137_data_00609A46.type == PREPTK_EOL) {
                if (b.is_unsigned) {
                    a.is_unsigned = TRUE;
                }
                a.val = CMach_CalcIntDiadic(lexer_prep_type(&a), a.val, op, b.val);
                return a;
            }
            newprec = getprec(b137_data_00609A46.type);
            if (prec >= newprec || !newprec) {
                break;
            }
            b = lexer_eval_binary(&b, prec);
        }
        if (b.is_unsigned) {
            a.is_unsigned = TRUE;
        }
        a.val = CMach_CalcIntDiadic(lexer_prep_type(&a), a.val, op, b.val);
        // as CPrep.c's: the precedence of the precedence
        if (!newprec || getprec(newprec) <= limit) {
            return a;
        }
    }
}

// 0x4DA4C0: a conditional expression of #if
static LexValue lexer_eval_cond(void) {
    LexValue a;
    LexValue b;
    LexValue c;
    int saved;

    a = lexer_eval_binary(NULL, -1);
    if (b137_data_00609A62 == '?') {
        saved = b137_data_0064669E;
        if (CInt64_IsZero(&a.val)) {
            b137_data_0064669E = 1;
        }
        b = lexer_eval_cond();
        if (b137_data_00609A46.type == PREPTK_EOL) {
            b137_func_004D5310(&b137_data_00609A46, 0xD);
            return a;
        }
        if (b137_data_00609A62 != ':') {
            b137_func_004D5310(&b137_data_00609A46, 0x47);
            return a;
        }
        b137_data_0064669E = saved || !CInt64_IsZero(&a.val);
        c = lexer_eval_cond();
        a = !CInt64_IsZero(&a.val) ? b : c;
    }
    return a;
}

// 0x4DA610: the #if expression's value
static CInt64 lexer_if_value(void) {
    LexValue value;

    scanner_getpos(NULL, &lexer_dirstart);
    lexer_byte_9B49 = 1;
    b137_data_0064669E = 0;
    value = lexer_eval_cond();
    if (b137_data_00609A62) {
        b137_func_004D5310(&b137_data_00609A46, 0x155);
    }
    scanner_getpos(NULL, &lexer_dirend);
    lexer_byte_9B49 = 0;
    return value.val;
}

// the start of #if, #ifdef, #ifndef: whether it can be an include guard
static void lexer_if_start(PrepToken* tok) {
    lexer_ifnotguard =
        lexer_cur->guardcheck || (lexer_iflevel > lexer_cur->iflevel && LEXIF_TOP()->guardbroken);
    lexer_ifguardpos = lexer_guardpos;
    lexer_dirtok = *tok;
}

// 0x4DB1B0: #if
static void lexer_prepif(PrepToken* tok) {
    CInt64 value;

    lexer_if_start(tok);
    if (lexer_iflevel > 0 && lexer_if_skipping()) {
        lexer_guard_line('i');
        lexer_push_skipped(0);
        return;
    }
    value = lexer_if_value();
    lexer_guard_record('i');
    if (CInt64_IsZero(&value)) {
        lexer_push_skipped(1);
    } else {
        lexer_push_taken();
    }
}

// 0x4DB450 (#ifdef) and 0x4DB660 (#ifndef)
static void lexer_prepifdef(PrepToken* tok, Boolean ifndef) {
    PrepToken name;
    char code = ifndef ? 'n' : 'd';
    short t;
    Boolean defined;

    lexer_if_start(tok);
    if (lexer_iflevel > 0 && lexer_if_skipping()) {
        lexer_scan(&name);
        lexer_guard_ifname(code, &name);
        lexer_skip_line();
        lexer_push_skipped(0);
        return;
    }
    t = lexer_scan(&name);
    if (t == PREPTK_IDENTIFIER) {
        lexer_guard_ifname(code, &name);
        defined = lexer_find_macro(GetHashNameNode(name.text)) != NULL;
        lexer_skip_line();
        if (defined != ifndef) {
            lexer_push_taken();
        } else {
            lexer_push_skipped(1);
        }
        return;
    }
    lexer_guard_unknown(code);
    b137_func_004D5310(&name, t == PREPTK_EOL ? 0xD : 8);
    lexer_push_skipped(1);
}

// 0x4DB7F0: #elif
static void lexer_prepelif(PrepToken* tok) {
    CInt64 value;
    LexIf* lif;

    lexer_dirtok = *tok;
    if (lexer_iflevel <= 0 ||
        (lif = LEXIF_TOP())->state == LEXIF_ELSE ||
        lif->state == LEXIF_DONE) {
        lexer_guard_unknown('l');
        b137_func_004D5310(tok, 0x13);
        lexer_skip_line();
        return;
    }
    switch (lif->state) {
        case LEXIF_TAKEN:
            lexer_guard_line('l');
            lexer_cur->guardcheck = LEXIF_TOP()->notguard;
            LEXIF_TOP()->state = LEXIF_DEAD;
            lexer_skip_groups();
            break;
        case LEXIF_LOOKING:
            value = lexer_if_value();
            if (!CInt64_IsZero(&value)) {
                LEXIF_TOP()->state = LEXIF_TAKEN;
            }
            lexer_guard_record('l');
            lexer_cur->guardcheck = LEXIF_TOP()->notguard;
            break;
        case LEXIF_DEAD:
            lexer_guard_line('l');
            lexer_cur->guardcheck = LEXIF_TOP()->notguard;
            break;
        default:
            preprocessor_assert(1, NULL, "CPrepLexer.c", "lexer_prepelif", 6747);
            break;
    }
}

// 0x4DB9A0: #else
static void lexer_prepelse(PrepToken* tok) {
    LexIf* lif;

    lexer_dirtok = *tok;
    if (lexer_iflevel <= 0 ||
        (lif = LEXIF_TOP())->state == LEXIF_ELSE ||
        lif->state == LEXIF_DONE) {
        lexer_guard_unknown('e');
        b137_func_004D5310(tok, 0x13);
        lexer_skip_line();
        return;
    }
    if (!copts.ANSIstrict) {
        lexer_skip_line();
    } else {
        lexer_check_line_end();
    }
    lexer_guard_mark('e');
    lexer_cur->guardcheck = LEXIF_TOP()->notguard;
    lif = LEXIF_TOP();
    switch (lif->state) {
        case LEXIF_TAKEN:
            lif->state = LEXIF_DONE;
            lexer_skip_groups();
            break;
        case LEXIF_LOOKING:
            lif->state = LEXIF_ELSE;
            break;
        case LEXIF_DEAD:
            lif->state = LEXIF_DONE;
            break;
        default:
            preprocessor_assert(1, NULL, "CPrepLexer.c", "lexer_prepelse", 6788);
            break;
    }
}

// 0x4DBB50: #endif
static void lexer_prependif(PrepToken* tok) {
    lexer_dirtok = *tok;
    if (lexer_iflevel <= 0) {
        lexer_guard_unknown('f');
        b137_func_004D5310(tok, 0x13);
        lexer_skip_line();
        return;
    }
    if (!copts.ANSIstrict) {
        lexer_skip_line();
    } else {
        lexer_check_line_end();
    }
    lexer_guard_mark('f');
    lexer_pop_if();
}

// 0x4DD3D0: a directive ('#' at the start of a line; skipping: inside a group not read)
void lexer_directive(PrepToken* tok, Boolean skipping) {
    PrepToken name;
    UInt8 savedrec;
    UInt8 savedcomments;
    UInt8 savedwarn;
    UInt8 checkend;
    SInt32 mark;
    short t;
    const char* s;

    savedrec = lexer_recording;
    savedcomments = copts.keepcomments;
    checkend = !skipping;
    if (savedcomments) {
        copts.keepcomments = 0;
        preprocessor_option_changed(&copts.keepcomments);
    }
    lexer_guardoff = 1;
    mark = lexer_get_recmark();
    if (!skipping && preprocessor_callbacks.unk40 && preprocessor_callbacks.unk44) {
        lexer_recording = 1;
        if (!savedrec) {
            lexer_recmark = 0;
        }
        lexer_record(tok);
    }
#define LEX_UNRECORD_IF(name) \
    if (lexer_recording && !((Boolean (*)(const char*))preprocessor_callbacks.unk44)(name)) { \
        lexer_set_recmark(mark); \
        lexer_recording = 0; \
    }
    t = lexer_scan(&name);
    switch (t) {
        case PREPTK_EOL:
            LEX_UNRECORD_IF("");
            lexer_unscan(&name);
            break;
        case PREPTK_NUMBER:
            if (skipping) {
                lexer_cur->guardcheck = 1;
                lexer_skip_line();
            } else if (copts.ANSIstrict) {
                b137_func_004D5310(&name, 5, name.text);
            } else {
                LEX_UNRECORD_IF("line");
                lexer_prepline(&name);
                checkend = 0;
            }
            break;
        case PREPTK_IDENTIFIER:
            LEX_UNRECORD_IF(name.text);
            s = name.text;
            if (!strcmp(s, "if")) {
                lexer_prepif(tok);
            } else if (!strcmp(s, "ifdef")) {
                lexer_prepifdef(tok, 0);
            } else if (!strcmp(s, "ifndef")) {
                lexer_prepifdef(tok, 1);
            } else if (!strcmp(s, "elif")) {
                lexer_prepelif(tok);
            } else if (!strcmp(s, "else")) {
                lexer_prepelse(tok);
            } else if (!strcmp(s, "endif")) {
                lexer_prependif(tok);
            } else if (skipping) {
                lexer_cur->guardcheck = 1;
                lexer_skip_line();
            } else if (!strcmp(s, "define")) {
                lexer_prepdefine();
            } else if (!strcmp(s, "undef")) {
                lexer_prepundef();
            } else if (!strcmp(s, "pragma")) {
                lexer_preppragma(tok, &checkend);
            } else if (!strcmp(s, "line")) {
                lexer_prepline(NULL);
                checkend = 0;
            } else if (!strcmp(s, "include")) {
                lexer_prepinclude(0);
                checkend = 0;
            } else if (!strcmp(s, "error")) {
                lexer_preperror(tok, 2, 0xDB);
                lexer_cur->guardcheck = 1;
            } else if (!strcmp(s, "warning") && !copts.ANSIstrict) {
                lexer_cur->guardcheck = 1;
                savedwarn = copts.warningerrors;
                copts.warningerrors = 0;
                lexer_preperror(tok, 1, 0xEE);
                copts.warningerrors = savedwarn;
                lexer_cur->guardcheck = 1;
            } else if (preprocessor_callbacks.unk3C &&
                       ((Boolean (*)(PrepToken*))preprocessor_callbacks.unk3C)(&name)) {
            } else if (!strcmp(s, "import") && !copts.ANSIstrict) {
                lexer_cur->guardcheck = 1;
                lexer_prepinclude(1);
                checkend = 0;
            } else if (!strcmp(s, "ident")) {
                lexer_skip_line();
            } else {
                b137_func_004D5310(&name, 5, s);
                lexer_skip_line();
            }
            break;
        default:
            if (skipping) {
                lexer_cur->guardcheck = 1;
                lexer_skip_line();
            } else {
                b137_func_004D5310(&name, 5, name.text);
                lexer_skip_line();
            }
            break;
    }
#undef LEX_UNRECORD_IF
    if (checkend) {
        t = lexer_scan(&name);
        if (t != PREPTK_EOL && name.type) {
            b137_func_004D5310(&name, 0xE);
        } else {
            lexer_newline();
        }
    }
    if (lexer_recording && !savedrec) {
        ((void (*)(GList*))preprocessor_callbacks.unk40)(&lexer_glist_1AC);
    }
    if (!copts.keepcomments && savedcomments) {
        copts.keepcomments = savedcomments;
        preprocessor_option_changed(&copts.keepcomments);
    }
    lexer_recording = savedrec;
    lexer_guardoff = 0;
}

// 0x46BE70 (CPrec.c): the size of a macro with nparams (PrepMacro's)
static SInt32 lexer_macro_size(int nparams) {
    if (nparams) {
        return sizeof(PrepMacro) + (nparams - 2) * sizeof(HashNameNode*);
    }
    return sizeof(PrepMacro) - sizeof(HashNameNode*);
}

void b137_func_004D52D0(TStreamPos* pos, short code, ...); // a note at pos

// 0x4D62C0: tok redefines the macro old differently (reported once: warned)
static void lexer_macro_redefined(PrepToken* tok, PrepMacro* old, UInt8* warned) {
    Boolean report;
    Boolean iserror;
    UInt8 save;

    report = TRUE;
    iserror = TRUE;
    if (*warned) {
        return;
    }
    if ((copts.gcc_extensions && !copts.ANSIstrict) ||
        (copts.cpp_extensions && !copts.ANSIstrict)) {
        iserror = FALSE;
    }
    if (copts.allow_macro_redefs && !copts.cplusplus) {
        report = FALSE;
    }
    if (report) {
        if (iserror) {
            b137_func_004D5310(tok, 9, old->name->name);
            if (old->pos.tokenfile) {
                save = copts.show_error_filestack;
                copts.show_error_filestack = 0;
                CError_ResetErrorSkip();
                b137_func_004D52D0(&old->pos, 0x151);
                copts.show_error_filestack = save;
            }
        } else {
            b137_func_004D5370(tok, 9, old->name->name);
            if (old->pos.tokenfile) {
                save = copts.show_error_filestack;
                copts.show_error_filestack = 0;
                b137_func_004D52D0(&old->pos, 0x151);
                copts.show_error_filestack = save;
            }
        }
    }
    *warned = 1;
}

// 0x4D63A0: a new macro (not in the table yet)
static PrepMacro* lexer_new_macro(HashNameNode* name, int nparams) {
    SInt32 size;
    PrepMacro* macro;

    size = lexer_macro_size(nparams);
    macro = galloc(size);
    memclrw(macro, size);
    macro->name = name;
    macro->nparams = nparams;
    return macro;
}

// 0x4D6410: the macro leaves the table
static void lexer_remove_macro(PrepMacro* macro) {
    PrepMacro* m;
    PrepMacro* prev;

    prev = NULL;
    for (m = lexer_macros[macro->name->hashval]; m; m = m->next) {
        if (m == macro) {
            if (prev) {
                prev->next = m->next;
            } else {
                lexer_macros[macro->name->hashval] = m->next;
            }
            return;
        }
        prev = m;
    }
}

// a token of a macro's encoded replacement: its type (14 bits) with LEXENC_SPACE and LEXENC_FLAGS,
// then the LEXENC_* flags if any, then its text if LEXENC_TEXT
#define LEXENC_SPACE 0x4000
#define LEXENC_FLAGS 0x8000
#define LEXENC_SPACEFLAG 1 // white space before it
#define LEXENC_PARAM 4 // a parameter: the type is its number
#define LEXENC_STRINGIZE 8 // after #
#define LEXENC_PASTE 0x10 // an operand of ##: not expanded first
#define LEXENC_TEXT 0x20 // its text follows

// 0x4D7260: a token added to an encoded replacement (NULL: its end)
static void lexer_encode_token(GList* gl, PrepToken* tok, UInt8 flags) {
    UInt16 word;

    if (!tok) {
        AppendGListWord(gl, 0);
        return;
    }
    word = tok->type & 0x3FFF;
    if (!(flags & (LEXENC_PARAM | LEXENC_TEXT)) && !scanner_tokenhasfixedtext(tok)) {
        flags |= LEXENC_TEXT;
    }
    if (tok->space || (flags & LEXENC_SPACEFLAG)) {
        flags &= ~LEXENC_SPACEFLAG;
        word |= LEXENC_SPACE;
    }
    if (flags) {
        word |= LEXENC_FLAGS;
    }
    AppendGListByte(gl, (char)word);
    AppendGListByte(gl, (char)(word >> 8));
    if (flags) {
        AppendGListByte(gl, flags);
        if (flags & LEXENC_TEXT) {
            AppendGListID(gl, tok->text);
        }
    }
}

// 0x4D7330: the encoded token before ## is an operand of it
static void lexer_mark_paste(char* enc) {
    if (((UInt8)enc[1] & (LEXENC_FLAGS >> 8)) && ((UInt8)enc[2] & LEXENC_PARAM)) {
        enc[2] |= LEXENC_PASTE;
    }
}

// 0x4DDD00
Boolean lexer_rest_empty(void) {
    return lexer_line_empty();
}

// 0x4DC5A0: #define
static void lexer_prepdefine(void) {
    PrepToken tok;
    PrepToken nametok;
    PrepToken hashtok;
    HashNameNode* params[0x100];
    TStreamPos pos;
    HashNameNode* name;
    HashNameNode* pname;
    PrepMacro* old;
    PrepMacro* macro;
    HashNameNode** oldparams;
    LexKeyword* kw;
    char* text;
    SInt32 last;
    short t;
    short prevtype;
    int nparams;
    int i;
    UInt8 flags;
    UInt8 warned;
    UInt8 variadic;
    UInt8 vaflags;
    UInt8 paste;
    UInt8 c99;

    if (!lexer_expect_scan(&tok, PREPTK_IDENTIFIER, 8)) {
        return;
    }
    nametok = tok;
    pos = tok.pos;
    name = GetHashNameNode(tok.text);
    if (!strcmp(name->name, "defined")) {
        b137_func_004D5310(&tok, 0x17C, name->name);
    } else if (copts.cplusplus && (kw = lexer_find_keyword(name))) {
        // the alternative tokens (and, bitor, not_eq, ...)
        switch (kw->token) {
            case '!':
            case '&':
            case '^':
            case '|':
            case '~':
            case TK_AND_ASSIGN:
            case TK_XOR_ASSIGN:
            case TK_OR_ASSIGN:
            case TK_LOGICAL_AND:
            case TK_LOGICAL_NE:
                if (copts.ANSIstrict) {
                    b137_func_004D5310(&tok, 0x17B, name->name);
                } else {
                    b137_func_004D5370(&tok, 0x17B, name->name);
                }
                break;
        }
    }
    old = lexer_find_macro(name);
    warned = 0;
    variadic = 0;
    vaflags = 0;
    lexer_cur->guardcheck = 1;
    nparams = 0;
    t = lexer_scan(&tok);
    if (t == '(' && !tok.space) {
        nparams++;
        oldparams = old ? old->params : NULL;
        for (;;) {
            t = lexer_scan(&tok);
            if (t != PREPTK_IDENTIFIER && t != TK_ELLIPSIS) {
                break;
            }
            pname = GetHashNameNode(tok.text);
            c99 = copts.c9x;
            if (!c99 && copts.ANSIstrict && !strcmp(tok.text, "__VA_ARGS__")) {
                b137_func_004D5310(&tok, 0x10A, tok.text);
                lexer_skip_line();
                return;
            }
            if (t == TK_ELLIPSIS) {
                if (!c99 && copts.ANSIstrict) {
                    b137_func_004D5310(&tok, 0x10A, tok.text);
                }
                pname = GetHashNameNode("__VA_ARGS__");
                variadic = 1;
                vaflags |= PREPMACRO_VARARGS;
            }
            for (i = 1; i < nparams; i++) {
                if (pname == params[i - 1]) {
                    b137_func_004D5310(&tok, 0x10A, pname->name);
                    lexer_skip_line();
                    return;
                }
            }
            params[nparams - 1] = pname;
            if (old) {
                if (old->nparams < nparams) {
                    lexer_macro_redefined(&tok, old, &warned);
                }
                if (oldparams[nparams - 1] != pname && !copts.cpp_extensions) {
                    lexer_macro_redefined(&tok, old, &warned);
                }
            }
            if (nparams >= 0x100) {
                b137_func_004D5310(&tok, 0xB);
            }
            nparams++;
            t = lexer_scan(&tok);
            if (!variadic && t == ',') {
                continue;
            }
            if (!variadic && t == TK_ELLIPSIS) {
                // name... (gcc)
                if (!copts.gcc_extensions && copts.ANSIstrict) {
                    b137_func_004D5310(&tok, 0x10A, tok.text);
                }
                vaflags |= PREPMACRO_GNUVARARGS;
                lexer_scan(&tok);
                goto rparen;
            }
            break;
        }
        if (t == PREPTK_EOL) {
            b137_func_004D5310(&tok, 0xD);
            return;
        }
        if (t != ')') {
            b137_func_004D5310(&tok, 0xA);
            lexer_skip_line();
            return;
        }
rparen:
        t = lexer_scan(&tok);
    }
    tok.space = tok.linestart = 0;
    if (old && old->nparams != nparams) {
        // the token's text is kept over the message
        text = aalloc(tok.length + 1);
        memcpy(text, tok.text, tok.length + 1);
        tok.text = text;
        lexer_macro_redefined(&nametok, old, &warned);
    }
    macro = lexer_new_macro(name, nparams);
    macro->pos = pos;
    macro->flags = vaflags;
    for (i = 1; i < nparams; i++) {
        macro->params[i - 1] = params[i - 1];
    }

    last = 0;
    lexer_glist_3BE.size = 0;
    prevtype = 0;
    paste = 0;
    for (;;) {
        flags = 0;
        if (!lexer_glist_3BE.size) {
            tok.space = tok.linestart = 0;
        }
        switch (t) {
            case PREPTK_PASTE:
                if (!lexer_glist_3BE.size || lexer_rest_empty()) {
                    b137_func_004D5310(&tok, 0x12);
                    lexer_skip_line();
                    goto end;
                }
                macro->flags |= PREPMACRO_SUBST;
                lexer_mark_paste(*lexer_glist_3BE.data + last);
                paste = 1;
                break;
            case PREPTK_EOL:
            case 0:
                lexer_unscan(&tok);
                goto end;
            case PREPTK_IDENTIFIER:
                pname = GetHashNameNode(tok.text);
                for (i = 1; i < macro->nparams; i++) {
                    if (pname == macro->params[i - 1]) {
                        macro->flags |= PREPMACRO_SUBST;
                        flags |= LEXENC_PARAM;
                        if (paste) {
                            flags |= LEXENC_PASTE;
                        }
                        paste = 0;
                        tok.type = i;
                        break;
                    }
                }
                break;
            case '#':
                if (tok.space) {
                    flags |= LEXENC_SPACEFLAG;
                }
                hashtok = tok;
                if ((t = lexer_scan(&tok)) == PREPTK_IDENTIFIER) {
                    macro->flags |= PREPMACRO_SUBST;
                    tok.space = tok.linestart = 0;
                    flags |= LEXENC_STRINGIZE;
                    pname = GetHashNameNode(tok.text);
                    for (i = 1; i < macro->nparams; i++) {
                        if (pname == macro->params[i - 1]) {
                            flags |= LEXENC_PARAM;
                            tok.type = i;
                            break;
                        }
                    }
                    if (copts.ANSIstrict && nparams > 0 && !(flags & LEXENC_PARAM)) {
                        b137_func_004D5310(&tok, 0x1B3);
                    }
                    break;
                }
                if (copts.ANSIstrict &&
                    nparams > 0 &&
                    t != PREPTK_PASTE &&
                    prevtype != PREPTK_PASTE) {
                    b137_func_004D5310(&tok, 0x1B3);
                }
                lexer_unscan(&tok);
                tok = hashtok;
                tok.text = "#";
                tok.srclength = 1;
                tok.length = tok.srclength;
                break;
        }
        last = lexer_glist_3BE.size;
        lexer_encode_token(&lexer_glist_3BE, &tok, flags);
        prevtype = tok.type;
        t = lexer_scan(&tok);
    }

end:
    if (lexer_glist_3BE.size > 0) {
        macro->length = lexer_glist_3BE.size;
        lexer_encode_token(&lexer_glist_3BE, NULL, 0);
        if (lexer_glist_3BE.size > 0x100000) {
            b137_func_004D5310(&tok, 0xC);
            return;
        }
        if (old && (!old->text || memcmp(*lexer_glist_3BE.data, old->text, lexer_glist_3BE.size))) {
            lexer_macro_redefined(&nametok, old, &warned);
        }
        macro->text = galloc(lexer_glist_3BE.size);
        memcpy(macro->text, *lexer_glist_3BE.data, lexer_glist_3BE.size);
    } else {
        macro->text = NULL;
        macro->length = 0;
        if (old && old->text) {
            lexer_macro_redefined(&nametok, old, &warned);
        }
    }
    if (old && !warned) {
        // the same definition again
        return;
    }
    lexer_insert_macro(macro);
    if (warned) {
        lexer_remove_macro(old);
    }
    if (preprocessor_callbacks.definemacro) {
        preprocessor_callbacks.definemacro(lexer_cur->file, &nametok, &tok, macro);
    }
}

// 0x4DD090: #undef
static void lexer_prepundef(void) {
    PrepToken tok;
    HashNameNode* name;
    PrepMacro* macro;
    PrepMacro* prev;

    if (!lexer_expect_scan(&tok, PREPTK_IDENTIFIER, 8)) {
        return;
    }
    lexer_cur->guardcheck = 1;
    name = GetHashNameNode(tok.text);
    if ((macro = lexer_lookup_macro(name, TRUE, &prev))) {
        if (prev) {
            prev->next = macro->next;
        } else {
            lexer_macros[name->hashval] = macro->next;
        }
    }
}

// ---- macro expansion (0x4D6650 .. 0x4D9160)

#define PREPTK_PLACEMARKER -19 // an empty argument
#define PREPTK_VAEMPTY -20 // an empty variable argument

void b137_func_004D5290(TStreamPos* pos, short code, ...); // a warning at pos
static void lexer_mcursor_init(LexMCursor* cursor, LexMList* list);
extern const char* COS_GetFileName(const char* path);
extern const char* COS_GetEnv(const char* name);
extern CWResult __stdcall CWGetTargetName(CWPluginContext context, char* name, short maxLength);

// 0x4D6650: a token of the text as an expansion token
static void lexer_mtok_init_token(LexMTok* mt, PrepToken* tok, UInt8 flags) {
    mt->type = tok->type;
    mt->flags = flags;
    mt->text = aalloc(tok->length + 1);
    memcpy(mt->text, tok->text, tok->length + 1);
    mt->next = NULL;
}

// 0x4D66A0
static void lexer_mtok_init_type(LexMTok* mt, short type) {
    mt->type = type;
    mt->flags = 0;
    mt->text = "";
    mt->next = NULL;
}

// 0x4D66C0
static void lexer_mtok_init(LexMTok* mt, short type, char* text, UInt8 flags) {
    mt->type = type;
    mt->flags = flags;
    mt->text = text;
    mt->next = NULL;
}

// 0x4D66F0
static LexMTok* lexer_mtok_dup(LexMTok* mt) {
    LexMTok* copy;

    copy = aalloc(sizeof(LexMTok));
    *copy = *mt;
    copy->next = NULL;
    return copy;
}

// 0x4D6760 and 0x4D6970: checks of a list and a cursor (empty)
static void lexer_mlist_check(LexMList* list) {}
static void lexer_mcursor_check(LexMCursor* cursor) {}

// 0x4D6770
static void lexer_mlist_init(LexMList* list) {
    list->last = NULL;
    list->first = list->last;
}

// 0x4D6790
static void lexer_mlist_clear(LexMList* list) {
    list->last = NULL;
    list->first = list->last;
}

// 0x4D67B0
static void lexer_mlist_end(LexMList* list) {
    if (list->last) {
        list->last->next = NULL;
    }
}

// 0x4D67D0
static void lexer_mlist_append(LexMList* list, LexMTok* mt) {
    if (list->last) {
        list->last->next = mt;
        list->last = mt;
    } else {
        list->last = mt;
        list->first = list->last;
    }
}

// 0x4D67F0
static void lexer_mlist_append_type(LexMList* list, short type) {
    LexMTok* mt;

    mt = aalloc(sizeof(LexMTok));
    lexer_mtok_init_type(mt, type);
    lexer_mlist_append(list, mt);
}

// 0x4D6820: the token after mt (NULL: the first) leaves the list
static void lexer_mlist_delete_after(LexMList* list, LexMTok* mt) {
    if (mt) {
        if (mt->next) {
            mt->next = mt->next->next;
            if (!mt->next) {
                list->last = mt;
            }
        }
    } else {
        list->first = list->first->next;
        if (!list->first) {
            list->last = NULL;
        }
    }
    lexer_mlist_check(list);
}

// 0x4D6860: the tokens after mt (NULL: from the first) through thru (NULL: to the end) leave it
static void lexer_mlist_delete_after_thru(LexMList* list, LexMTok* mt, LexMTok* thru) {
    if (mt && mt->next != list->first) {
        if (thru) {
            mt->next = thru->next;
            if (!mt->next) {
                list->last = mt;
            }
        } else {
            mt->next = NULL;
            list->last = mt;
        }
    } else {
        if (mt) {
            mt->next = thru ? thru->next : NULL;
        }
        if (thru) {
            list->first = thru->next;
            if (!list->first) {
                list->last = NULL;
            }
        } else {
            list->last = NULL;
            list->first = list->last;
        }
    }
    lexer_mlist_check(list);
}

// 0x4D68E0: add goes after mt (NULL: first)
static void lexer_mlist_insert_after(LexMList* list, LexMTok* mt, LexMTok* add) {
    if (mt) {
        add->next = mt->next;
        if (!add->next) {
            list->last = add;
        }
        mt->next = add;
    } else {
        add->next = list->first;
        list->first = add;
        if (!list->last) {
            list->last = add;
        }
    }
    lexer_mlist_check(list);
}

// 0x4D6920: copies of src's tokens added to dst; the first copy
static LexMTok* lexer_mlist_copy(LexMList* dst, LexMList* src) {
    LexMTok* mt;
    LexMTok* copy;
    LexMTok* first;

    first = NULL;
    for (mt = src->first; mt; mt = mt->next) {
        copy = lexer_mtok_dup(mt);
        if (!first) {
            first = copy;
        }
        lexer_mlist_append(dst, copy);
    }
    lexer_mlist_check(dst);
    return first;
}

// 0x4D6980
static void lexer_mcursor_delete_after_thru(LexMCursor* cursor, LexMTok* mt, LexMTok* thru) {
    lexer_mlist_delete_after_thru(cursor->list, mt, thru);
    cursor->prev = mt;
    cursor->cur = thru ? thru->next : NULL;
}

// 0x4D69C0
static void mstate_delete_after_thru_keep_pos(
    LexMCursor* cursor, LexMTok* mt, LexMTok* thru, LexMTok* keep
) {
    PREP_ASSERT_AT(
        !keep || keep->next == mt, "CPrepLexer.c", "mstate_delete_after_thru_keep_pos", 2648
    );
    lexer_mlist_delete_after_thru(cursor->list, mt, thru);
    cursor->prev = keep;
    cursor->cur = mt;
}

// 0x4D6A10
static Boolean mstate_delete_after_keep_pos(LexMCursor* cursor, LexMTok* mt, LexMTok* keep) {
    PREP_ASSERT_AT(!keep || keep->next == mt, "CPrepLexer.c", "mstate_delete_after_keep_pos", 2660);
    lexer_mlist_delete_after(cursor->list, mt);
    cursor->prev = keep;
    if (mt) {
        cursor->cur = mt;
        return TRUE;
    }
    cursor->cur = cursor->list->first;
    return FALSE;
}

// 0x4D6AA0
static void lexer_getpos_any(TStreamPos* pos) {
    if (lexer_in_macro()) {
        lexer_mpos(pos);
    } else {
        lexer_getpos(pos);
    }
}

// 0x4D6C60
static void lexer_mcursor_copy(LexMCursor* dst, LexMCursor* src) {
    *dst = *src;
}

// 0x4D6D10: the next token, not read (stop: with atstop, the expansion whose end is not looked
// past; 0 there); line ends are skipped in expansions only with skipeol, always in the file
short lexer_peek_next(LexMStream* stop, PrepToken* tok, Boolean atstop, Boolean skipeol) {
    LexMStream* ms;
    LexMCursor cursor;
    LexMTok* mt;
    ScanPos spos;
    short t;

    for (ms = lexer_cur->mstream; ms; ms = ms->next) {
        lexer_mcursor_copy(&cursor, &ms->cursor);
        while ((mt = lexer_mcursor_cur(&cursor))) {
            t = mt->type;
            if ((skipeol && t == PREPTK_EOL) ||
                t == PREPTK_COMMENT ||
                (UInt16)(t - PREPTK_VAEMPTY) <= 1) {
                lexer_mcursor_next(&cursor);
                continue;
            }
            lexer_mtok_token(tok, mt);
            return t;
        }
        if (atstop && ms == stop) {
            return 0;
        }
    }
    scanner_savepos(&spos);
    do {
        t = scanner_scan(tok);
    } while (t == PREPTK_EOL || t == PREPTK_COMMENT);
    scanner_restorepos(&spos);
    return t;
}

// 0x4D6AD0: a ( comes next (stop: with atstop, the expansion whose end is not looked past)
static Boolean lexer_peek_lparen(LexMStream* stop, Boolean atstop) {
    LexMStream* ms;
    LexMCursor cursor;
    LexMTok* mt;
    LexStream* cur;
    ScanPos spos;
    PrepToken tok;
    UInt8 recording;
    short t;

    for (ms = lexer_cur->mstream; ms; ms = ms->next) {
        lexer_mcursor_copy(&cursor, &ms->cursor);
        while ((mt = lexer_mcursor_cur(&cursor))) {
            if (mt->type == PREPTK_EOL ||
                mt->type == PREPTK_COMMENT ||
                (UInt16)(mt->type - PREPTK_VAEMPTY) <= 1) {
                lexer_mcursor_next(&cursor);
                continue;
            }
            return mt->type == '(';
        }
        if (atstop && ms == stop) {
            return FALSE;
        }
    }
    cur = lexer_cur;
    scanner_savepos(&spos);
    recording = lexer_recording;
    lexer_recording = 0;
    for (;;) {
        t = lexer_scan(&tok);
        if (t == PREPTK_EOL || t == PREPTK_COMMENT) {
            continue;
        }
        if (!t &&
            lexer_cur->prev &&
            !lexer_cur->unk25 &&
            lexer_cur->file->kind == PREPFILE_STRING) {
            if (lexer_cur == cur) {
                scanner_save_state(lexer_cur->sstate);
            }
            lexer_cur = lexer_cur->prev;
            scanner_restore_state(lexer_cur->sstate);
            continue;
        }
        break;
    }
    if (lexer_cur != cur) {
        lexer_cur = cur;
        scanner_restore_state(cur->sstate);
    }
    scanner_restorepos(&spos);
    lexer_recording = recording;
    return t == '(';
}

// 0x4D6C80: a ( comes next in the expansions being read (to the first that is no macro's)
static Boolean lexer_mpeek_lparen(void) {
    LexMStream* ms;
    LexMCursor cursor;
    LexMTok* mt;

    for (ms = lexer_cur->mstream; ms; ms = ms->next) {
        lexer_mcursor_copy(&cursor, &ms->cursor);
        while ((mt = lexer_mcursor_cur(&cursor))) {
            if (mt->type == PREPTK_EOL ||
                mt->type == PREPTK_COMMENT ||
                (UInt16)(mt->type - PREPTK_VAEMPTY) <= 1) {
                lexer_mcursor_next(&cursor);
                continue;
            }
            return mt->type == '(';
        }
        if (!ms->macro) {
            return FALSE;
        }
    }
    return FALSE;
}

// 0x4D6EE0: the next token of a macro's arguments (from the expansions, then the text)
static short lexer_arg_token(LexMStream* stop, LexMTok** out) {
    LexStream* cur;
    PrepToken tok;
    UInt8 flags;
    short t;

    flags = 0;
    for (;;) {
        if (lexer_in_macro()) {
            if ((*out = lexer_mcursor_cur(&lexer_cur->mstream->cursor))) {
                t = (*out)->type;
                lexer_mcursor_next(&lexer_cur->mstream->cursor);
                if (t == PREPTK_EOL) {
                    continue;
                }
                if (*out) {
                    (*out)->flags |= flags;
                }
                return t;
            }
            if (lexer_cur->mstream == stop) {
                return 0;
            }
            flags = 1;
            lexer_pop_mstream();
            continue;
        }
        cur = lexer_cur;
        for (;;) {
            t = lexer_scan(&tok);
            if (!t &&
                lexer_byte_3D2 &&
                lexer_cur->prev &&
                !lexer_cur->unk25 &&
                lexer_cur->file->kind == PREPFILE_STRING) {
                scanner_save_state(lexer_cur->sstate);
                lexer_cur = lexer_cur->prev;
                scanner_restore_state(lexer_cur->sstate);
                continue;
            }
            break;
        }
        if (lexer_cur != cur) {
            scanner_save_state(lexer_cur->sstate);
            lexer_cur = cur;
            scanner_restore_state(cur->sstate);
        }
        if (tok.space) {
            flags |= 1;
        }
        *out = aalloc(sizeof(LexMTok));
        lexer_mtok_init_token(*out, &tok, flags);
        return t;
    }
}

// 0x4D7030: the next token of the expansions being read (to stop)
static LexMTok* lexer_mnext_token(LexMStream* stop) {
    LexMTok* mt;

    for (;;) {
        if (!lexer_cur->mstream) {
            return NULL;
        }
        if ((mt = lexer_mcursor_cur(&lexer_cur->mstream->cursor))) {
            lexer_mcursor_next(&lexer_cur->mstream->cursor);
            if (mt->type == PREPTK_EOL) {
                continue;
            }
            return mt;
        }
        if (lexer_cur->mstream == stop) {
            return NULL;
        }
        lexer_pop_mstream();
    }
}

// 0x4D74C0: the next token of an encoded replacement (0: its end)
static short lexer_decode_token(PrepMacro* macro, char** text, LexMTok** out) {
    UInt16 word;
    UInt8 flags;
    LexMTok* mt;

    word = (UInt8)(*text)[0] | ((UInt8)(*text)[1] << 8);
    if (!word) {
        *out = NULL;
        return 0;
    }
    flags = 0;
    *text += 2;
    mt = aalloc(sizeof(LexMTok));
    *out = mt;
    mt->type = (SInt16)(word << 2) >> 2;
    if (word & LEXENC_SPACE) {
        flags |= LEXMTOK_SPACE;
    }
    if (word & LEXENC_FLAGS) {
        flags |= **text;
        (*text)++;
    }
    mt->flags = flags;
    if (flags & LEXMTOK_TEXT) {
        mt->text = *text;
        *text += strlen(mt->text) + 1;
    } else if (flags & LEXMTOK_PARAM) {
        mt->text = macro ? macro->params[mt->type - 1]->name : "<arg>";
    } else if ((UInt32)mt->type < 0x100) {
        mt->text = lexer_chars[mt->type];
    } else {
        mt->text = (char*)scanner_tokentext(mt->type);
    }
    mt->next = NULL;
    return mt->type;
}

// 0x4D75D0: one argument of a macro (last: the variable one, which takes the commas); TRUE when
// the arguments end
static Boolean lexer_read_arg(Boolean last, LexMList* list) {
    LexMTok* mt;
    TStreamPos pos;
    int depth;
    short t;

    depth = 0;
    lexer_mlist_init(list);
    t = lexer_arg_token(NULL, &mt);
    for (;;) {
        if (!depth) {
            if (t == ')') {
                return TRUE;
            }
            if (!last && t == ',') {
                break;
            }
        }
        if (!t) {
            lexer_getpos_any(&pos);
            b137_func_004D5240(&pos, 3);
            break;
        }
        if (t != PREPTK_EOL) {
            lexer_mlist_append(list, lexer_in_macro() ? lexer_mtok_dup(mt) : mt);
            if (t == '(') {
                depth++;
            } else if (t == ')') {
                depth--;
            }
        }
        t = lexer_arg_token(NULL, &mt);
    }
    return !t || t == ')';
}

// 0x4D78A0
static char* lexer_spell_mtok(LexMTok* mt, Boolean escape) {
    return lexer_spelltext(mt->type, mt->text, strlen(mt->text), escape);
}

// 0x4D93F0: an expansion with asm in it is spelled out, the rest of it and the arguments of a
// macro call it ends with, and read again as text, "(asm macro expansion)" (pos: the invocation)
static void lexer_reparse_macro(TStreamPos* pos) {
    LexMStream* inner;
    LexMTok* mt;
    short t;
    short last;
    SInt32 depth;
    SInt32 length;
    char* text;

    lexer_glist_3D4.size = 0;
    t = 0;
    last = 0;
    for (inner = lexer_cur->mstream; inner && inner->next; inner = inner->next) {}
    if (!inner) {
        return;
    }
    while (lexer_in_macro()) {
        last = t;
        if (!(t = lexer_arg_token(inner, &mt))) {
            break;
        }
        if (mt->flags & LEXMTOK_SPACE) {
            AppendGListByte(&lexer_glist_3D4, ' ');
        }
        AppendGListName(&lexer_glist_3D4, lexer_spell_mtok(mt, 0));
    }
    if (last == PREPTK_IDENTIFIER && lexer_peek_lparen(NULL, 0)) {
        depth = 0;
        do {
            if (!(t = lexer_arg_token(NULL, &mt))) {
                break;
            }
            if (t == '(') {
                depth++;
            } else if (t == ')') {
                depth--;
            }
            if (mt->flags & LEXMTOK_SPACE) {
                AppendGListByte(&lexer_glist_3D4, ' ');
            }
            AppendGListName(&lexer_glist_3D4, lexer_spell_mtok(mt, 0));
        } while (depth > 0);
    }
    length = lexer_glist_3D4.size;
    text = galloc(length);
    memcpy(text, *lexer_glist_3D4.data, length);
    lexer_glist_3D4.size = 0;
    if (!lexer_push_string(
            "(asm macro expansion)", text, length, PREPENC_PLAIN, pos, TRUE, FALSE, NULL
        )) {
        preprocessor_assert(1, NULL, "CPrepLexer.c", "lexer_reparse_macro", 4880);
    }
}

// 0x4D78D0: the ## at the cursor done (prev: the token before its left operand); TRUE when the
// cursor is at the token to read next
static Boolean pastemacrotoken(LexMCursor* cursor, LexMTok* prev, PrepMacro* macro) {
    LexMTok* left;
    LexMTok* op;
    LexMTok* right;
    LexMTok* mt;
    PrepToken tok;
    TStreamPos pos;
    char buf[0x100];
    char* text;
    char* ltext;
    char* rtext;
    SInt32 llen;
    short lefttype;
    UInt8 save;

    left = cursor->prev;
    op = lexer_mcursor_cur(cursor);
    PREP_ASSERT_AT(op && op->type == PREPTK_PASTE, "CPrepLexer.c", "pastemacrotoken", 3492);
    while ((right = lexer_mcursor_next(cursor)) && right->type == PREPTK_PASTE) {
        mstate_delete_after_keep_pos(cursor, op, left);
    }
    if (right) {
        right->flags &= ~LEXMTOK_SPACE;
    }
    if (!left || (UInt16)(left->type - PREPTK_VAEMPTY) <= 1) {
        right->flags |= left->flags & LEXMTOK_SPACE;
        lexer_mcursor_delete_after_thru(cursor, prev, op);
        return TRUE;
    }
    lefttype = left->type;
    if (!right || right->type == PREPTK_PLACEMARKER) {
        mstate_delete_after_thru_keep_pos(cursor, left, right, prev);
        lexer_mcursor_check(cursor);
        return TRUE;
    }
    if (right->type == PREPTK_VAEMPTY) {
        if (left && lefttype == ',') {
            lexer_mcursor_delete_after_thru(cursor, prev, right);
            lexer_mcursor_check(cursor);
            return TRUE;
        }
        mstate_delete_after_thru_keep_pos(cursor, left, op, prev);
        lexer_mcursor_check(cursor);
        return TRUE;
    }
    if (lefttype <= PREPTK_STRING && lefttype >= PREPTK_STRING32 && lefttype == right->type) {
        goto keep;
    }
    ltext = lexer_spelltext(lefttype, left->text, strlen(left->text), 0);
    llen = strlen(ltext);
    rtext = lexer_spelltext(right->type, right->text, strlen(right->text), 0);
    text = (llen + strlen(rtext) < 0x100) ? buf : aalloc(llen + strlen(rtext) + 1);
    strcpy(text, ltext);
    strcpy(text + llen, rtext);
    if (scanner_rescan(&tok, text)) {
        mt = aalloc(sizeof(LexMTok));
        lexer_mtok_init_token(mt, &tok, left->flags & ~LEXMTOK_NOEXPAND);
        lexer_mlist_delete_after_thru(cursor->list, prev, right);
        lexer_mlist_insert_after(cursor->list, prev, mt);
        cursor->prev = prev;
        cursor->cur = mt;
        lexer_mcursor_check(cursor);
        return FALSE;
    }
    if (!(op->flags & LEXMTOK_GNUCOMMA) && copts.warn_illtokenpasting && !(macro->flags & 0x80)) {
        save = copts.warningerrors;
        if (save) {
            copts.warningerrors = 0;
            preprocessor_option_changed(&copts.warningerrors);
        }
        macro->flags |= 0x80;
        lexer_mpos(&pos);
        left->text = ltext;
        b137_func_004D5290(
            &pos, 0x154, lexer_spell_mtok(left, 0), lexer_spell_mtok(right, 0), macro->name->name
        );
        if (copts.warningerrors != save) {
            copts.warningerrors = save;
            preprocessor_option_changed(&copts.warningerrors);
        }
    }
keep:
    mstate_delete_after_keep_pos(cursor, left, prev);
    return FALSE;
}

// 0x4D76B0: a token's spelling (a character or string literal quoted, with its prefix; escape: as
// it is written inside a string literal)
char* lexer_spelltext(SInt16 type, const char* text, SInt32 length, Boolean escape) {
    const char* prefix;
    const char* s;
    char* out;
    char* p;
    SInt32 extra;
    Boolean ischar;
    Boolean isstr;

    extra = 0;
    prefix = "";
    ischar = type <= PREPTK_CHAR && type >= PREPTK_CHAR32;
    isstr = type <= PREPTK_STRING && type >= PREPTK_STRING32;
    if (!ischar && !isstr) {
        return (char*)text;
    }
    if (type == PREPTK_CHAR16 || type == PREPTK_STRING16) {
        prefix = "L";
    } else if (type == PREPTK_CHAR32 || type == PREPTK_STRING32) {
        prefix = "__L32";
    }
    if (escape) {
        for (s = text; *s; s++) {
            if (*s == '"' || *s == '\\') {
                extra++;
            }
        }
    }
    if (ischar) {
        length += 2;
    } else {
        length += escape ? 4 : 2;
    }
    out = aalloc(strlen(prefix) + strlen(text) + length + extra + 1);
    strcpy(out, prefix);
    p = out + strlen(prefix);
    if (ischar) {
        *p++ = '\'';
    } else {
        if (escape) {
            *p++ = '\\';
        }
        *p++ = '"';
    }
    for (s = text; *s; s++) {
        if (escape && (*s == '"' || *s == '\\')) {
            *p++ = '\\';
        }
        *p++ = *s;
    }
    if (ischar) {
        *p++ = '\'';
    } else {
        if (escape) {
            *p++ = '\\';
        }
        *p++ = '"';
    }
    *p = 0;
    return out;
}

// 0x4D7CE0: # of an argument: a string of its tokens' spellings
static short lexer_stringize(PrepMacro* macro, LexMList* arg, LexMTok* out) {
    LexMCursor cursor;
    LexMTok* mt;
    LexMTok* first;
    char* buf;
    char* p;
    char* s;
    SInt32 n;
    SInt32 cap;
    SInt32 len;

    first = NULL;
    buf = NULL;
    lexer_mcursor_init(&cursor, arg);
    p = NULL;
    cap = 0;
    len = 0;
    while ((mt = lexer_mcursor_cur(&cursor))) {
        s = lexer_spell_mtok(mt, 1);
        if (!first) {
            first = mt;
        }
        n = strlen(s);
        if (len + n + 2 >= cap) {
            cap = cap * 2 + len + n + 2;
            p = aalloc(cap);
            if (len) {
                memcpy(p, buf, len);
            }
            buf = p;
            p += len;
        }
        if (len > 0 && (mt->flags & LEXMTOK_SPACE)) {
            *p++ = ' ';
            len++;
        }
        memcpy(p, s, n);
        p += n;
        len += n;
        lexer_mcursor_next(&cursor);
    }
    if (!p) {
        p = aalloc(1);
        buf = p;
    }
    *p = 0;
    lexer_mtok_init(out, PREPTK_STRING, buf, first ? first->flags : 0);
    return PREPTK_STRING;
}

// 0x4D7E30
static void lexer_mcursor_init(LexMCursor* cursor, LexMList* list) {
    cursor->list = list;
    cursor->cur = list->first;
    cursor->prev = NULL;
}

// the encoded replacement in lexer_glist_3BE, copied (aalloc), and its length
static char* lexer_encoded_copy(SInt32* length) {
    char* p;

    *length = lexer_glist_3BE.size;
    lexer_encode_token(&lexer_glist_3BE, NULL, 0);
    p = aalloc(lexer_glist_3BE.size);
    memcpy(p, *lexer_glist_3BE.data, lexer_glist_3BE.size);
    return p;
}

// 0x4D7E50: a string literal's text ("...") as a replacement
static char* lexer_macro_encode_escaped_string(char* text, SInt32* length) {
    PrepToken tok;
    char* end;

    memset(&tok, 0, sizeof(tok));
    lexer_glist_3BE.size = 0;
    end = text + strlen(text) - 1;
    if (*text++ != '"' || *end != '"') {
        preprocessor_assert(1, NULL, "CPrepLexer.c", "lexer_macro_encode_escaped_string", 3748);
    }
    tok.type = PREPTK_STRING;
    tok.text = text;
    *end = 0;
    tok.length = end - 1 - text;
    tok.srclength = tok.length;
    lexer_encode_token(&lexer_glist_3BE, &tok, 0);
    return lexer_encoded_copy(length);
}

// 0x4D7F20: text as a string literal replacement (\ and " escaped)
static char* lexer_encode_string(const char* text, SInt32* length) {
    PrepToken tok;
    char* buf;
    char* p;

    memset(&tok, 0, sizeof(tok));
    lexer_glist_3BE.size = 0;
    buf = aalloc(strlen(text) * 2 + 1);
    p = buf;
    while (*text) {
        if (*text == '\\' || *text == '"') {
            *p++ = '\\';
        }
        *p++ = *text++;
    }
    *p = 0;
    tok.type = PREPTK_STRING;
    tok.text = buf;
    *p = 0;
    tok.length = p - buf;
    tok.srclength = tok.length;
    lexer_encode_token(&lexer_glist_3BE, &tok, 0);
    return lexer_encoded_copy(length);
}

// 0x4D7FF0: a number as a replacement (a - before it is a token of its own)
static char* lexer_encode_number(const char* text, SInt32* length) {
    PrepToken tok;

    memset(&tok, 0, sizeof(tok));
    lexer_glist_3BE.size = 0;
    if (*text == '-') {
        tok.length = 1;
        tok.srclength = tok.length;
        tok.type = '-';
        tok.text = "-";
        lexer_encode_token(&lexer_glist_3BE, &tok, 0);
        text++;
    }
    tok.type = PREPTK_NUMBER;
    tok.text = (char*)text;
    tok.length = strlen(text);
    tok.srclength = tok.length;
    lexer_encode_token(&lexer_glist_3BE, &tok, 0);
    return lexer_encoded_copy(length);
}

// 0x4D80C0: text (of the given encoding) as a replacement, its identifiers not expanded again
static char* lexer_macro_encode_text(const char* text, int encoding, SInt32* length) {
    PrepToken tok;
    TStreamPos pos;

    memset(&tok, 0, sizeof(tok));
    lexer_glist_3BE.size = 0;
    if (!strcmp(text, "0") || !strcmp(text, "1")) {
        tok.type = PREPTK_NUMBER;
        tok.text = (char*)text;
        tok.length = strlen(text);
        tok.srclength = tok.length;
        lexer_encode_token(&lexer_glist_3BE, &tok, 0);
    } else {
        lexer_getpos(&pos);
        if (!lexer_push_string(
                "(special compiler macro)", text, strlen(text), encoding, &pos, 1, 1, NULL
            )) {
            preprocessor_assert(1, NULL, "CPrepLexer.c", "lexer_macro_encode_text", 3892);
        }
        while (lexer_scan(&tok)) {
            lexer_encode_token(
                &lexer_glist_3BE, &tok, tok.type == PREPTK_IDENTIFIER ? LEXMTOK_NOEXPAND : 0
            );
        }
        lexer_pop();
    }
    return lexer_encoded_copy(length);
}

// 0x4D8210: an empty replacement
static char* lexer_encode_empty(SInt32* length) {
    PrepToken tok;

    memset(&tok, 0, sizeof(tok));
    lexer_glist_3BE.size = 0;
    return lexer_encoded_copy(length);
}

// 0x4DDC70: lexer_expect with the macros expanded (no line skipped)
Boolean lexer_expect_next(PrepToken* tok, short type, short code) {
    if (lexer_next(tok) == type) {
        return TRUE;
    }
    if (tok->type == PREPTK_EOL) {
        b137_func_004D5310(tok, 0xD);
    } else {
        b137_func_004D5310(tok, code);
    }
    return FALSE;
}

// 0x4D8280: __ide_target("name"): the IDE's target is name
static Boolean lexer_ide_target(void) {
    char name[0x100];
    PrepToken tok;
    Boolean same;

    if (!lexer_expect_next(&tok, '(', 0xF)) {
        return FALSE;
    }
    if (!lexer_expect_next(&tok, PREPTK_STRING, 0x14F)) {
        return FALSE;
    }
    same =
        CWGetTargetName(preprocessor_context, name, sizeof(name)) == 0 && !strcmp(name, tok.text);
    if (!lexer_expect_next(&tok, ')', 0x10)) {
        return FALSE;
    }
    return same;
}

// 0x4D8340: __env_var(name): the environment variable's value as a string
static char* lexer_expand_env(SInt32* length) {
    PrepToken tok;
    const char* value;

    if (!lexer_expect_next(&tok, '(', 0xF)) {
        return NULL;
    }
    if (!lexer_expect_next(&tok, PREPTK_IDENTIFIER, 8)) {
        return NULL;
    }
    if (!(value = COS_GetEnv(tok.text))) {
        value = "";
        CError_Warning(0x1C5, tok.text);
    }
    if (!lexer_expect_next(&tok, ')', 0x10)) {
        return NULL;
    }
    return lexer_encode_string(value, length);
}

// 0x4D83E0: a special macro's replacement
static char* lexer_expand_special_macro(PrepMacro* macro, SInt32* length) {
    char date[0x20];
    char buf[0x100];
    struct tm* tm;
    char* name;
    char* text;
    char* (*cb)(PrepMacro*);

    if (macro == &lexer_trgtM) {
        return lexer_encode_number(lexer_ide_target() ? "1" : "0", length);
    }
    if (macro == &lexer_lineM) {
        sprintf(buf, "%ld", (long)lexer_curline());
        return lexer_encode_number(buf, length);
    }
    if (macro == &lexer_fileM) {
        name = lexer_curname()->name;
        if (!copts.fullpath_file) {
            name = (char*)COS_GetFileName(name);
        }
        return lexer_encode_string(name, length);
    }
    if (macro == &lexer_dateM) {
        tm = localtime(&lexer_now);
        strftime(buf, 0x40, "\"%b ", tm);
        strftime(date, 0x20, "%d", tm);
        if (date[0] == '0') {
            date[0] = ' ';
        }
        strcat(buf, date);
        strftime(date, 0x20, " %Y\"", tm);
        strcat(buf, date);
        return lexer_macro_encode_escaped_string(buf, length);
    }
    if (macro == &lexer_timeM) {
        strftime(buf, 0x40, "\"%H:%M:%S\"", localtime(&lexer_now));
        return lexer_macro_encode_escaped_string(buf, length);
    }
    if (macro == &lexer_envM) {
        return lexer_expand_env(length);
    }
    if (!(cb = (char* (*)(PrepMacro*))preprocessor_callbacks.unk2C)) {
        preprocessor_assert(1, NULL, "CPrepLexer.c", "lexer_expand_special_macro", 4149);
        return lexer_encode_number("0", length);
    }
    if (macro->text) {
        *length = macro->length;
        return macro->text;
    }
    if ((text = cb(macro))) {
        return lexer_macro_encode_text(text, 2, length);
    }
    return lexer_encode_empty(length);
}

// 0x4D8830
static Boolean lexer_mlist_empty(LexMList* list) {
    return list->first == NULL;
}

// 0x4D8840
static void lexer_mtok_space(LexMTok* mt, UInt8 flags) {
    if (mt) {
        mt->flags |= flags & LEXMTOK_SPACE;
    }
}

// 0x4D8860: an encoded replacement as tokens
static void lexer_decode_macro(PrepMacro* macro, char* text, LexMList* out) {
    LexMTok* mt;

    lexer_mlist_init(out);
    while (lexer_decode_token(macro, &text, &mt)) {
        lexer_mlist_append(out, mt);
    }
}

static void lexer_expand_arg(LexMList* raw, LexMList* out, TStreamPos* pos);

// 0x4D8630: the replacement with the arguments substituted; TRUE when ## or empty arguments are
// left to do
static Boolean lexer_substitute(
    PrepMacro* macro,
    char* text,
    LexMList* rawargs,
    LexMList* expargs,
    TStreamPos* pos,
    LexMList* out
) {
    LexMTok* mt;
    LexMTok* prev;
    LexMTok* first;
    short i;
    UInt8 space;
    UInt8 pastes;

    pastes = 0;
    lexer_mlist_init(out);
    space = 0;
    prev = NULL;
    while (lexer_decode_token(macro, &text, &mt)) {
        if (mt->flags & LEXMTOK_PARAM) {
            i = mt->type - 1;
            if (prev &&
                prev->type == PREPTK_PASTE &&
                i + 1 == macro->nparams - 1 &&
                (macro->flags & PREPMACRO_GNUVARARGS)) {
                prev->flags |= LEXMTOK_GNUCOMMA;
            }
            if (mt->flags & LEXMTOK_STRINGIZE) {
                lexer_stringize(macro, &rawargs[i], mt);
                lexer_mlist_append(out, mt);
                lexer_mtok_space(mt, space | mt->flags);
            } else if (mt->flags & LEXMTOK_PASTEOP) {
                first = lexer_mlist_copy(out, &rawargs[i]);
                lexer_mtok_space(first, space | mt->flags);
            } else {
                if (lexer_mlist_empty(&expargs[i]) && !lexer_mlist_empty(&rawargs[i])) {
                    lexer_expand_arg(&rawargs[i], &expargs[i], pos);
                }
                first = lexer_mlist_copy(out, &expargs[i]);
                lexer_mtok_space(first, space | mt->flags);
            }
        } else {
            if ((UInt16)(mt->type - PREPTK_VAEMPTY) <= 2) {
                pastes = 1;
            }
            lexer_mtok_space(mt, space | mt->flags);
            lexer_mlist_append(out, mt);
            lexer_mtok_space(mt, space);
        }
        space = 0;
        prev = mt;
    }
    return pastes;
}

// 0x4D8DC0
static LexMTok* lexer_mlist_first(LexMList* list) {
    return list->first;
}

// 0x4D8DA0
static void lexer_mlist_space(LexMTok* first, UInt8 flags) {
    lexer_mtok_space(first, flags);
}

// 0x4D9080: an expansion to read (macro: PREPMACRO_ACTIVE while it is read, if active)
static void lexer_push_mstream(PrepMacro* macro, LexMList* list, Boolean active, TStreamPos* pos) {
    TStreamPos cur;
    LexMStream* ms;

    scanner_getpos(NULL, &cur);
    ms = aalloc(sizeof(LexMStream));
    ms->next = lexer_cur->mstream;
    if (pos) {
        ms->pos = *pos;
    } else if (ms->next) {
        ms->pos = ms->next->pos;
    } else {
        ms->pos = cur;
    }
    ms->macro = macro;
    if (macro && active) {
        macro->flags |= PREPMACRO_ACTIVE;
    }
    lexer_mcursor_init(&ms->cursor, list);
    ms->depth = ms->next ? ms->next->depth + 1 : 0;
    ms->offset = cur.tokenoffset;
    lexer_cur->mstream = ms;
    lexer_mstreams++;
}

// 0x4D8DD0: an argument with its macros expanded (before it is substituted)
static void lexer_expand_arg(LexMList* raw, LexMList* out, TStreamPos* pos) {
    LexMStream* stop;
    LexMCursor save;
    LexMTok* mt;
    LexMTok* nx;
    PrepMacro* macro;
    LexMList* list;

    lexer_push_mstream(NULL, raw, 0, pos);
    stop = lexer_cur->mstream;
    lexer_mlist_init(out);
    for (;;) {
        lexer_mcursor_check(&lexer_cur->mstream->cursor);
        if (!(mt = lexer_mnext_token(stop))) {
            if (lexer_cur->mstream == stop) {
                lexer_pop_mstream();
                return;
            }
            if (!lexer_cur->mstream) {
                return;
            }
            lexer_pop_mstream();
            continue;
        }
        if (mt->type == PREPTK_IDENTIFIER) {
            if (lexer_byte_9B49 && !strcmp(mt->text, "defined")) {
                // in #if: defined X and defined(X) are kept as they are
                lexer_mcursor_copy(&save, &lexer_cur->mstream->cursor);
                nx = lexer_mcursor_cur(&lexer_cur->mstream->cursor);
                if (nx && nx->type == PREPTK_IDENTIFIER) {
                    lexer_mlist_append(out, lexer_mtok_dup(mt));
                    lexer_mlist_append(out, lexer_mtok_dup(nx));
                    continue;
                }
                if (nx &&
                    nx->type == '(' &&
                    (nx = lexer_mcursor_next(&lexer_cur->mstream->cursor)) &&
                    nx->type == PREPTK_IDENTIFIER &&
                    (nx = lexer_mcursor_next(&lexer_cur->mstream->cursor)) &&
                    nx->type == ')') {
                    lexer_mcursor_next(&lexer_cur->mstream->cursor);
                    lexer_mlist_append(out, lexer_mtok_dup(mt));
                    lexer_mlist_append(out, lexer_mtok_dup(mt->next));
                    lexer_mlist_append(out, lexer_mtok_dup(mt->next->next));
                    lexer_mlist_append(out, lexer_mtok_dup(mt->next->next->next));
                    continue;
                }
                lexer_mcursor_copy(&lexer_cur->mstream->cursor, &save);
            }
            if (!(mt->flags & LEXMTOK_NOEXPAND) &&
                (macro = lexer_find_macro(GetHashNameNode(mt->text)))) {
                if (macro->flags & PREPMACRO_ACTIVE) {
                    mt->flags |= LEXMTOK_NOEXPAND;
                } else if (!macro->nparams || lexer_mpeek_lparen()) {
                    list = aalloc(sizeof(LexMList));
                    lexer_mcursor_check(&lexer_cur->mstream->cursor);
                    lexer_expand_macro(macro, mt->flags, &lexer_cur->mstream->pos, list);
                    continue;
                }
            }
        }
        lexer_mlist_append(out, lexer_mtok_dup(mt));
    }
}

// 0x4D88C0: a macro invocation expanded (its arguments read) and pushed to be read
static void lexer_expand_macro(PrepMacro* macro, UInt8 flags, TStreamPos* pos, LexMList* list) {
    LexMCursor cursor;
    TStreamPos epos;
    LexMList* rawargs;
    LexMList* expargs;
    LexMList* raw;
    LexMList* exp;
    LexMTok* mt;
    LexMTok* prev;
    char* text;
    SInt32 length;
    int i;
    short t;
    UInt8 savecomments;
    UInt8 pastes;
    UInt8 done;
    UInt8 variadic;
    UInt8 last;

    savecomments = copts.keepcomments;
    pastes = 0;
    if (savecomments) {
        copts.keepcomments = 0;
        preprocessor_option_changed(&copts.keepcomments);
    }
    lexer_mstreams++;
    rawargs = expargs = NULL;
    if (macro->flags & PREPMACRO_SPECIAL) {
        text = lexer_expand_special_macro(macro, &length);
        lexer_decode_macro(macro, text, list);
        goto pushed;
    }
    if (macro->nparams) {
        done = 0;
        PREP_ASSERT_AT(lexer_cur->unk2E >= 0, "CPrepLexer.c", "lexer_expand_macro", 4305);
        lexer_cur->unk2E++;
        do {
            t = lexer_arg_token(NULL, &mt);
        } while (t == PREPTK_EOL || t == PREPTK_VAEMPTY || t == PREPTK_PLACEMARKER);
        i = 0;
        if (macro->nparams <= 1) {
            done = lexer_arg_token(NULL, &mt) == ')';
        } else {
            variadic = (macro->flags & (PREPMACRO_VARARGS | PREPMACRO_GNUVARARGS)) != 0;
            rawargs = aalloc((macro->nparams - 1) * sizeof(LexMList));
            expargs = aalloc((macro->nparams - 1) * sizeof(LexMList));
            raw = rawargs;
            exp = expargs;
            while (!done && i < macro->nparams - 1) {
                last = variadic ? i + 1 == macro->nparams - 1 : 0;
                done = lexer_read_arg(last, raw);
                if (lexer_mlist_empty(raw)) {
                    if (last) {
                        lexer_mlist_append_type(raw, PREPTK_VAEMPTY);
                    } else {
                        lexer_mlist_append_type(raw, PREPTK_PLACEMARKER);
                    }
                    pastes = 1;
                }
                lexer_mlist_end(raw);
                lexer_mlist_init(exp);
                raw++;
                exp++;
                i++;
            }
            if (done && (macro->flags & PREPMACRO_GNUVARARGS) && i + 1 == macro->nparams - 1) {
                // name... with no argument
                raw = &rawargs[i];
                lexer_mlist_init(raw);
                lexer_mlist_append_type(raw, PREPTK_VAEMPTY);
                lexer_mlist_end(raw);
                lexer_mlist_init(&expargs[i]);
                pastes = 1;
                i++;
            }
        }
        if (!done) {
            lexer_getpos_any(&epos);
            b137_func_004D5240(&epos, 0x153, macro->name->name, macro->nparams - 1);
            lexer_mlist_clear(list);
            goto pushed;
        }
        if (i < macro->nparams - 1) {
            lexer_getpos_any(&epos);
            b137_func_004D5240(
                &epos,
                0x152,
                macro->name->name,
                i,
                (macro->flags & (PREPMACRO_VARARGS | PREPMACRO_GNUVARARGS)) ? ">=" : "",
                macro->nparams - 1
            );
            lexer_mlist_clear(list);
            goto pushed;
        }
        lexer_cur->unk2E--;
        PREP_ASSERT_AT(lexer_cur->unk2E >= 0, "CPrepLexer.c", "lexer_expand_macro", 4401);
    }
    if (!macro->text) {
        lexer_mlist_init(list);
        goto pushed;
    }
    if (!(macro->flags & PREPMACRO_SUBST)) {
        lexer_decode_macro(macro, macro->text, list);
    } else if ((pastes |= lexer_substitute(macro, macro->text, rawargs, expargs, pos, list))) {
        // the ## and the empty arguments
        lexer_mcursor_init(&cursor, list);
        prev = NULL;
        while ((mt = lexer_mcursor_cur(&cursor))) {
            switch (mt->type) {
                case PREPTK_PASTE:
                    if (pastemacrotoken(&cursor, prev, macro)) {
                        continue;
                    }
                    break;
                case PREPTK_PLACEMARKER:
                    if (mt->next && mt->next->type == PREPTK_PASTE) {
                        break;
                    }
                    if (!mstate_delete_after_keep_pos(&cursor, cursor.prev, prev)) {
                        continue;
                    }
                    break;
                case PREPTK_VAEMPTY:
                    if (!mstate_delete_after_keep_pos(&cursor, cursor.prev, prev)) {
                        continue;
                    }
                    break;
            }
            prev = cursor.prev;
            lexer_mcursor_next(&cursor);
        }
    }
    lexer_mlist_space(lexer_mlist_first(list), flags);
pushed:
    if (!lexer_mlist_empty(list)) {
        lexer_push_mstream(macro, list, 1, pos);
    }
    if (copts.keepcomments != savecomments) {
        copts.keepcomments = savecomments;
        preprocessor_option_changed(&copts.keepcomments);
    }
    lexer_mstreams--;
}

// ---- #include (0x4DC050 .. 0x4DC310) and the include guard test (0x4D9760 .. 0x4D9C50)

extern const char* COS_GetFileExtension(const char* name);
extern int COS_stricmp(const char* a, const char* b);
extern int COS_FileTest(const CWFileSpec* spec);
extern int COS_FileGetActualName(const CWFileSpec* spec);
extern char* func_004393A0(const CWFileSpec* spec); // the spec's file name

// the include guard test's states
enum {
    IGT_TAKING, // the group is read
    IGT_SEARCHING, // no group taken yet
    IGT_ELSE, // the #else group is read
    IGT_SKIPPING, // inside a group not read
    IGT_DONE // a group was taken; the rest are not read
};

static const char* lexer_igt_p; // 0x609842: where the guard's text is read
static SInt16 lexer_igt_depth; // 0x609410
static SInt16 lexer_igt_stack[0x100]; // 0x609846
static void igtdirective(void);

// 0x4D4390: unk29 set, its old value returned
static UInt8 lexer_set_unk29(UInt8 value) {
    UInt8 old;

    if (!lexer_cur) {
        return 0;
    }
    old = lexer_cur->unk29;
    lexer_cur->unk29 = value;
    return old;
}

// 0x4D96C0
static void igt_push(SInt16 state) {
    lexer_igt_stack[lexer_igt_depth++] = state;
}

#define IGT_TOP lexer_igt_stack[lexer_igt_depth - 1]

// 0x4D9B20: the groups not read are skipped
static void igt_skip(void) {
    SInt16 state;

    while (lexer_igt_depth > 0) {
        state = IGT_TOP;
        if (state != IGT_SEARCHING && state != IGT_SKIPPING && state != IGT_DONE) {
            return;
        }
        while (*lexer_igt_p++ != '#') {}
        igtdirective();
    }
}

// 0x4D9760
static void igt_taken(void) {
    igt_push(IGT_TAKING);
}

// 0x4D9770
static void igt_nottaken(Boolean skip) {
    if (skip) {
        igt_push(IGT_SEARCHING);
        igt_skip();
    } else {
        igt_push(IGT_SKIPPING);
    }
}

// 0x4D96E0: #endif
static void igt_endif(void) {
    SInt16 state;

    state = IGT_TOP;
    if (state == IGT_SEARCHING || state == IGT_SKIPPING || state == IGT_DONE) {
        lexer_igt_depth--;
        return;
    }
    lexer_igt_depth--;
    // the original looks at the lexer's open conditional here, not the test's (and past its
    // array's start when none is open)
    if (lexer_igt_depth > 0 && lexer_iflevel > 0) {
        state = LEXIF_TOP()->state;
        if (state == IGT_SEARCHING || state == IGT_SKIPPING || state == IGT_DONE) {
            igt_skip();
        }
    }
}

// 0x4D9790: an #if's expression read from the guard's text
static CInt64 igtevalconstexpr(void) {
    LexStream stream;
    CInt64 value;

    lexer_guardfile->text = lexer_igt_p;
    lexer_guardfile->length = strlen(lexer_igt_p) + 2;
    lexer_push_stream(&stream, 1, 1);
    stream.file = lexer_guardfile;
    scanner_set_file(lexer_guardfile);
    value = lexer_if_value();
    lexer_igt_p += lexer_dirend.tokenoffset - lexer_dirstart.tokenoffset;
    if (*lexer_igt_p != '\n') {
        preprocessor_assert(1, NULL, "CPrepLexer.c", "igtevalconstexpr", 5183);
    }
    lexer_igt_p++;
    lexer_pop();
    return value;
}

// 0x4D9840: #ifdef (want) or #ifndef: its length, then its name
static CInt64 igtevaldefinedmacro(Boolean want) {
    const char* start;
    char* name;
    SInt32 n;
    CInt64 value;

    start = lexer_igt_p;
    n = strtol(start, (char**)&lexer_igt_p, 10);
    if (start == lexer_igt_p || n < 0) {
        preprocessor_assert(1, NULL, "CPrepLexer.c", "igtevaldefinedmacro", 5205);
    }
    name = aalloc(n + 1);
    memcpy(name, lexer_igt_p, n);
    name[n] = 0;
    lexer_igt_p += n;
    CInt64_SetLong(&value, (lexer_find_macro(GetHashNameNode(name)) != NULL) == want);
    return value;
}

// 0x4D98E0: the rest of the line
static void igt_skipline(void) {
    while (*lexer_igt_p) {
        if (*lexer_igt_p == '\n') {
            lexer_igt_p++;
            return;
        }
        lexer_igt_p++;
    }
}

// 0x4D9920: one directive of the guard's text
static void igtdirective(void) {
    CInt64 value;
    char c;

    c = *lexer_igt_p++;
    switch (c) {
        case 'd':
        case 'n':
            value = igtevaldefinedmacro(c == 'd');
            break;
        case 'i':
            value = igtevalconstexpr();
            break;
        case 'e':
            switch (IGT_TOP) {
                case IGT_TAKING:
                    IGT_TOP = IGT_DONE;
                    igt_skip();
                    break;
                case IGT_SEARCHING:
                    IGT_TOP = IGT_ELSE;
                    break;
                case IGT_SKIPPING:
                    IGT_TOP = IGT_DONE;
                    break;
                default:
                    preprocessor_assert(1, NULL, "CPrepLexer.c", "igtdirective", 5269);
                    break;
            }
            return;
        case 'l':
            switch (IGT_TOP) {
                case IGT_TAKING:
                    igt_skipline();
                    igt_skip();
                    break;
                case IGT_SEARCHING:
                    value = igtevalconstexpr();
                    if (!CInt64_IsZero(&value)) {
                        IGT_TOP = IGT_TAKING;
                    }
                    break;
                case IGT_SKIPPING:
                    igt_skipline();
                    break;
                default:
                    preprocessor_assert(1, NULL, "CPrepLexer.c", "igtdirective", 5288);
                    break;
            }
            return;
        case 'f':
            igt_endif();
            return;
        default:
            preprocessor_assert(1, NULL, "CPrepLexer.c", "igtdirective", 5299);
            return;
    }
    if (lexer_igt_depth > 0 &&
        (IGT_TOP == IGT_SEARCHING || IGT_TOP == IGT_SKIPPING || IGT_TOP == IGT_DONE)) {
        igt_nottaken(0);
    } else if (CInt64_IsZero(&value)) {
        igt_nottaken(1);
    } else {
        igt_taken();
    }
}

// 0x4D9B90: the file's include guard keeps it from being read again
static Boolean ig_test(PrepFile* file) {
    char* guard;
    UInt8 save;
    Boolean skip;

    if (file->kind != PREPFILE_FILE || !(guard = file->include->guard)) {
        return FALSE;
    }
    save = lexer_set_unk29(1);
    lexer_igt_p = guard;
    lexer_igt_depth = 0;
    while (*lexer_igt_p && *lexer_igt_p != '$' && *lexer_igt_p != '?') {
        if (*lexer_igt_p++ != '#') {
            preprocessor_assert(1, NULL, "CPrepLexer.c", "ig_test", 5352);
        }
        igtdirective();
    }
    skip = *lexer_igt_p == 0;
    lexer_set_unk29(save);
    return skip;
}

// 0x4D5720: the file is read (not #import-ed already, nor guarded)
static Boolean lexer_should_read(PrepFile* file) {
    if (file->kind != PREPFILE_FILE) {
        return TRUE;
    }
    if (file->include->unkE) {
        return FALSE;
    }
    if (ig_test(file)) {
        return FALSE;
    }
    return TRUE;
}

// 0x4D5400: the file whose directory an #include searches first
static PrepFile* lexer_includer(void) {
    LexStream* s;
    PrepFile* file;

    for (s = lexer_cur; s; s = s->prev) {
        if (s->file && (file = scanner_file_of(s->file)) && file->kind == PREPFILE_FILE) {
            if (file->name->name[0] != '(' || !COS_FileTest(file->u.f.spec)) {
                return file;
            }
        }
    }
    return NULL;
}

// 0x4D5530: and its spec
static CWFileSpec* lexer_includer_spec(void) {
    PrepFile* file;

    if ((file = lexer_includer())) {
        return file->u.f.spec;
    }
    return NULL;
}

// 0x4D5550: the open file named name (its file name, any case), or NULL (CLibrary.c's header check)
PrepFile* lexer_find_open_file(const char* name) {
    LexStream* stream;

    for (stream = lexer_cur; stream; stream = stream->prev) {
        if (stream->file && !COS_stricmp(COS_GetFileName(stream->file->name->name), name)) {
            return stream->file;
        }
    }
    return NULL;
}

// 0x4D58B0: an included file read next (out: it, or NULL when it is not read); FALSE when it
// is not found or cannot be read
static Boolean lexer_push_include_file(
    const char* name, Boolean sysinclude, UInt8 streamsys, UInt8 unk25, PrepFile** out
) {
    const char* ext;
    PrepFile* file;
    PrepInclude* inc;
    Boolean mch;

    PREP_ASSERT_AT(name, "CPrepLexer.c", "lexer_push_include_file", 1444);
    ext = COS_GetFileExtension(name);
    mch = !*ext || !COS_stricmp(ext, ".mch");
    file =
        preprocessor_lookup_file(GetHashNameNode(name), sysinclude, lexer_includer(), TRUE, !mch);
    if (!file) {
        if (out) {
            *out = NULL;
        }
        return FALSE;
    }
    if (file->kind == PREPFILE_FILE &&
        copts.warn_filenamecaps &&
        (copts.warn_filenamecaps_system || !sysinclude)) {
        COS_FileGetActualName(file->u.f.spec);
        if (strcmp(func_004393A0(file->u.f.spec), COS_GetFileName(name))) {
            b137_func_004D5370(lexer_word_9A64, 0x138, name, func_004393A0(file->u.f.spec));
        }
    }
    if (!lexer_should_read(file)) {
        if (out) {
            *out = NULL;
        }
        return TRUE;
    }
    if (!preprocessor_load_file(file)) {
        if (out) {
            *out = NULL;
        }
        return FALSE;
    }
    lexer_push_stream(NULL, streamsys, unk25);
    lexer_cur->file = file;
    inc = file->include;
    if ((inc->unkE |= lexer_byte_9B48) && !copts.syspath_once) {
        file->include->sysinclude = 0;
    }
    if (++file->include->unkC == 0) {
        file->include->unkC--;
    }
    if (preprocessor_callbacks.include) {
        preprocessor_callbacks.include(lexer_word_9A64, file, sysinclude);
    }
    if (preprocessor_callbacks.enterfile) {
        preprocessor_callbacks.enterfile(file, lexer_cur->depth, streamsys, TRUE);
    }
    if (preprocessor_callbacks.fileline) {
        preprocessor_callbacks.fileline(file, file->name, 1, lexer_cur->depth, streamsys, FALSE);
    }
    scanner_set_file(file);
    lexer_cur->started = 1;
    if (out) {
        *out = file;
    }
    return TRUE;
}

// 0x4D6EA0: the scanner's next token (past comments) ends the line
static Boolean lexer_scan_at_eol(void) {
    ScanPos pos;
    PrepToken tok;
    short t;

    scanner_savepos(&pos);
    do {
        t = scanner_scan(&tok);
    } while (t == PREPTK_COMMENT);
    scanner_restorepos(&pos);
    return t == PREPTK_EOL;
}

// 0x4DC050: an #include's file name ("name", <name>, or macros that make one; raw: not expanded,
// NULL unless it is one of the first two)
static const char* lexer_include_name(PrepToken* tok, UInt8* sysinclude, Boolean raw) {
    char* s;
    char* p;
    const char* t;
    const char* name;
    HashNameNode* node;
    SInt32 len;
    SInt32 cap;
    SInt32 n;
    UInt8 save;
    UInt8 savewarn;

    len = 0;
    *sysinclude = 0;
    cap = 0;
    save = scanner_set_unkE(1);
    scanner_peek(tok);
    scanner_set_unkE(save);
    if (tok->type == '<') {
        *sysinclude = 1;
        scanner_set_space_chars(1);
        scanner_scan(tok);
        scanner_set_space_chars(0);
        s = (char*)tok->text;
    } else if (tok->type == PREPTK_STRING) {
        *sysinclude = 0;
        scanner_set_space_chars(1);
        scanner_scan(tok);
        scanner_set_space_chars(0);
        s = (char*)tok->text;
    } else {
        if (raw) {
            return NULL;
        }
        savewarn = copts.warn_illtokenpasting;
        if (savewarn) {
            copts.warn_illtokenpasting = 0;
            preprocessor_option_changed(&copts.warn_illtokenpasting);
        }
        if (raw) {
            scanner_scan(tok);
        } else {
            lexer_next(tok);
        }
        s = NULL;
        for (;;) {
            t = lexer_spell(tok, 0);
            n = strlen(t);
            if (n + len >= cap) {
                cap = (cap + n + len) * 2;
                p = aalloc(cap);
                if (s) {
                    strcpy(p, s);
                } else {
                    *p = 0;
                }
                s = p;
            }
            strcpy(s + len, t);
            len += n;
            if (raw) {
                if (lexer_scan_at_eol()) {
                    break;
                }
                scanner_scan(tok);
            } else {
                if (lexer_line_empty()) {
                    break;
                }
                lexer_next(tok);
            }
        }
        if (s[0] == '<' && s[len - 1] == '>') {
            s[len - 1] = 0;
            s++;
            *sysinclude = 1;
        } else if (s[0] == '"' && s[len - 1] == '"') {
            s[len - 1] = 0;
            s++;
            *sysinclude = 0;
        } else if (!raw) {
            b137_func_004D5310(tok, 0x12);
        }
        if (copts.warn_illtokenpasting != savewarn) {
            copts.warn_illtokenpasting = savewarn;
            preprocessor_option_changed(&copts.warn_illtokenpasting);
        }
    }
    node = GetHashNameNode(s);
    if (!raw && lexer_in_macro()) {
        if (!lexer_line_empty()) {
            b137_func_004D5310(tok, 0x12);
        }
        do {
            lexer_pop_mstream();
        } while (lexer_in_macro());
    }
    name = node->name;
    tok->text = (char*)name;
    if (copts.flat_include) {
        name = COS_GetFileName(name);
    }
    return name;
}

// 0x4DC310: #include and #import (import: the file is not read again)
static void lexer_prepinclude(Boolean import) {
    PrepToken tok;
    PrepFile* file;
    const char* name;
    UInt8 sysinclude;

    lexer_cur->guardcheck = 1;
    name = lexer_include_name(&tok, &sysinclude, 0);
    PREP_ASSERT_AT(name, "CPrepLexer.c", "lexer_prepinclude", 7177);
    lexer_word_9A64 = &tok;
    if (lexer_push_include_file(name, sysinclude, 0, 0, &file)) {
        if (import && file && file->kind == PREPFILE_FILE) {
            file->include->unkE = 1;
        }
    } else {
        b137_func_004D5310(&tok, 0x34, name);
        lexer_skip_line();
    }
    lexer_word_9A64 = NULL;
}

// ---- #pragma (0x4D9660, 0x4DAA00, 0x4DAAC0, 0x4DD110, 0x4DDC20)

static void b137_func_004D53C0(PrepToken* ref, const char* text); // a message at ref
extern Boolean b137_func_004528C0(const char* name); // CPrepScanner.cpp: the encoding by name
extern void b137_func_00452690(const char* name, UInt8 always); // and for every file

static const char* lexer_pragmaprefix = "(unknown) // "; // 0x5E5498

// 0x4DDC20: lexer_expect, the token read with macros expanded
static Boolean lexer_expect_expand(PrepToken* tok, short type, short code) {
    if (lexer_next(tok) == type) {
        return TRUE;
    }
    if (tok->type == PREPTK_EOL) {
        b137_func_004D5310(tok, 0xD);
    } else {
        b137_func_004D5310(tok, code);
        lexer_skip_line();
    }
    return FALSE;
}

// 0x4DAA00: #pragma once [on|off] (once) or notonce: the file is read once (on, off: every file
// is, from here)
static void lexer_pragma_once(Boolean once) {
    PrepToken tok;
    PrepFile* file;

    if (lexer_scan(&tok) == PREPTK_IDENTIFIER) {
        if (!once) {
            b137_func_004D5310(&tok, 0x57);
        } else if (!strcmp(tok.text, "on")) {
            lexer_byte_9B48 = 1;
        } else if (!strcmp(tok.text, "off")) {
            lexer_byte_9B48 = 0;
            lexer_cur->guardcheck = 1;
        }
        return;
    }
    lexer_unscan(&tok);
    file = lexer_cur->file;
    if (file && file->kind == PREPFILE_FILE) {
        file->include->unkE = once;
        if (!once) {
            lexer_cur->guardcheck = 1;
        }
    }
}

// 0x4DAAC0: #pragma message(tokens): their text as a message at ref
static void lexer_pragma_message(PrepToken* ref) {
    PrepToken tok;
    GList text;

    if (!lexer_expect_expand(&tok, '(', 0xF)) {
        return;
    }
    if (InitGList(&text, 0x80)) {
        return;
    }
    while (!lexer_line_empty() && lexer_next(&tok) != ')') {
        if (tok.space || tok.linestart) {
            AppendGListByte(&text, ' ');
        }
        AppendGListName(&text, tok.text);
    }
    if (!lexer_line_empty()) {
        lexer_next(&tok);
        b137_func_004D5370(&tok, 0xE);
        while (!lexer_line_empty()) {
            lexer_next(&tok);
        }
    }
    if (tok.type != ')') {
        b137_func_004D5370(&tok, 0x57);
    }
    AppendGListByte(&text, 0);
    LockGList(&text);
    b137_func_004D53C0(ref, *text.data);
    UnlockGList(&text);
    FreeGList(&text);
}

// 0x4D9660: #pragma mark: the rest of the line is skipped (guard: and anything there but a comment
// means the file has no include guard)
static void lexer_pragma_mark(Boolean guard) {
    PrepToken tok;
    short t;
    UInt8 save;

    if (guard) {
        t = scanner_peek(&tok);
        if (t != PREPTK_EOL && t != PREPTK_COMMENT) {
            lexer_guard_broken();
            lexer_cur->guardcheck = 1;
        }
        if (t != PREPTK_EOL) {
            lexer_skip_line();
        }
    } else {
        save = lexer_cur->guardcheck;
        lexer_skip_line();
        lexer_cur->guardcheck = save;
    }
}

// 0x4DABF0: #pragma text_encoding("name" [, global]) (or reset, unknown), or setlocale("name"):
// the text is read in that encoding from the next line (global: every file not read yet too)
static void lexer_pragma_text_encoding(Boolean setlocale) {
    PrepToken name;
    PrepToken tok;
    TStreamPos pos;
    HashNameNode* enc;
    LexStream* ls;
    Boolean global;
    short t;

    global = FALSE;
    if (!lexer_expect_expand(&name, '(', 0xF)) {
        return;
    }
    t = lexer_next(&name);
    enc = GetHashNameNode(name.text);
    if (lexer_next(&tok) == ',' && !setlocale) {
        if (lexer_next(&tok) != PREPTK_IDENTIFIER) {
            b137_func_004D5370(&tok, 8);
        } else if (strcmp(tok.text, "global")) {
            b137_func_004D5370(&tok, 0x57);
        } else {
            global = TRUE;
        }
        lexer_next(&tok);
    }
    if (tok.type != ')') {
        b137_func_004D5310(&tok, 0x10);
        return;
    }
    lexer_expect_expand(&tok, PREPTK_EOL, 0xE);
    lexer_newline();
    if (!setlocale && t == PREPTK_IDENTIFIER && !strcmp(enc->name, "reset")) {
        b137_func_004528C0(NULL);
        if (global) {
            b137_func_00452690(NULL, 0);
        }
    } else if (!setlocale && t == PREPTK_IDENTIFIER && !strcmp(enc->name, "unknown")) {
        b137_func_004528C0("unknown");
        if (global) {
            b137_func_00452690(NULL, 0);
        }
    } else if (t == PREPTK_STRING) {
        if (!b137_func_004528C0(enc->name)) {
            b137_func_004D5370(&name, 0x14B, enc->name, 0);
        } else if (global) {
            // the files that include this one, when nothing of theirs is read yet, too
            b137_func_00452690(enc->name, 1);
            scanner_save_state(lexer_cur->sstate);
            for (ls = lexer_cur->prev; ls; ls = ls->prev) {
                scanner_restore_state(ls->sstate);
                scanner_getpos(NULL, &pos);
                if (!pos.tokenoffset) {
                    b137_func_004528C0(enc->name);
                    scanner_save_state(ls->sstate);
                }
            }
            scanner_restore_state(lexer_cur->sstate);
        }
    } else {
        b137_func_004D5310(&name, 0x14F);
        lexer_skip_line();
    }
}

static GList lexer_dumptext; // 0x609816: a macro's definition, as text

// 0x4D65D0: func on each macro whose name starts with prefix
static void lexer_each_macro(HashNameNode* prefix, void (*func)(PrepMacro*)) {
    PrepMacro* m;
    size_t len;
    int i;

    len = strlen(prefix->name);
    for (i = 0; i < LEX_HASH; i++) {
        for (m = lexer_macros[i]; m; m = m->next) {
            if (!strncmp(m->name->name, prefix->name, len)) {
                func(m);
            }
        }
    }
}

// 0x4D7360: the next token of a macro's encoded replacement, as a token (flags: its LEXENC_*
// flags; 0: the end)
static short lexer_decode_preptoken(PrepMacro* macro, char** text, PrepToken* tok, UInt8* flags) {
    char* start;
    UInt16 word;
    UInt8 f;

    start = *text;
    word = (UInt8)start[0] | ((UInt8)start[1] << 8);
    if (!word) {
        *flags = 0;
        tok->type = 0;
        return tok->type;
    }
    *text += 2;
    tok->type = (SInt16)(word << 2) >> 2;
    f = 0;
    if (word & LEXENC_SPACE) {
        f |= LEXENC_SPACEFLAG;
    }
    if (word & LEXENC_FLAGS) {
        f |= **text;
        (*text)++;
    }
    *flags = f;
    tok->space = (f & LEXENC_SPACEFLAG) != 0;
    tok->linestart = 0;
    if (f & LEXENC_TEXT) {
        tok->text = *text;
        tok->length = strlen(tok->text);
        *text += tok->length + 1;
    } else if (f & LEXENC_PARAM) {
        tok->text = macro ? macro->params[tok->type - 1]->name : "<arg>";
        tok->length = strlen(tok->text);
    } else if ((UInt32)tok->type < 0x100) {
        tok->text = lexer_chars[tok->type];
        tok->length = 1;
    } else {
        tok->text = scanner_tokentext(tok->type);
        tok->length = strlen(tok->text);
    }
    tok->srclength = *text - start;
    return tok->type;
}

// 0x4DAE40: a macro's #define, into the output (the macros its replacement names first)
static void lexer_dump_macro(PrepMacro* macro) {
    PrepToken tok;
    PrepMacro* m;
    char* p;
    char* name;
    char* saved;
    SInt32 size;
    UInt8 flags;
    short t;
    int i;

    p = macro->text;
    lexer_dumptext.size = 0;
    AppendGListName(&lexer_dumptext, "#define ");
    AppendGListName(&lexer_dumptext, macro->name->name);
    if (macro->nparams) {
        AppendGListName(&lexer_dumptext, "(");
        for (i = 1; i < macro->nparams; i++) {
            name = macro->params[i - 1]->name;
            if (!strcmp(name, "__VA_ARGS__")) {
                AppendGListName(&lexer_dumptext, "...");
            } else {
                AppendGListName(&lexer_dumptext, name);
            }
            if (i + 1 < macro->nparams) {
                AppendGListName(&lexer_dumptext, ",");
            }
        }
        AppendGListName(&lexer_dumptext, ")");
    }
    AppendGListName(&lexer_dumptext, " ");
    while (p < macro->text + macro->length) {
        t = lexer_decode_preptoken(macro, &p, &tok, &flags);
        if (!t) {
            AppendGListName(&lexer_dumptext, "/*eof*/");
        }
        if (tok.space || tok.linestart) {
            AppendGListName(&lexer_dumptext, " ");
        }
        if (flags & LEXENC_STRINGIZE) {
            AppendGListName(&lexer_dumptext, "#");
        }
        if (flags & LEXENC_PARAM) {
            AppendGListName(&lexer_dumptext, macro->params[t - 1]->name);
        } else {
            AppendGListName(&lexer_dumptext, lexer_spell(&tok, FALSE));
        }
        if (t == PREPTK_IDENTIFIER && (m = lexer_find_macro(GetHashNameNode(tok.text)))) {
            size = lexer_dumptext.size;
            saved = aalloc(size);
            memcpy(saved, *lexer_dumptext.data, size);
            lexer_dump_macro(m);
            lexer_dumptext.size = 0;
            AppendGListData(&lexer_dumptext, saved, size);
        }
    }
    AppendGListName(&lexer_dumptext, "\n");
    AppendGListData(&lexer_glist_1AC, *lexer_dumptext.data, lexer_dumptext.size);
}

// 0x4DB0D0: #pragma dump_macro(prefix): in the -E output, a comment with the #define of each macro
// whose name starts with prefix
static void lexer_pragma_dump_macro(void) {
    PrepToken tok;
    HashNameNode* name;

    if (!lexer_expect_expand(&tok, '(', 0xF)) {
        return;
    }
    if (!lexer_expect_scan(&tok, PREPTK_IDENTIFIER, 8)) {
        return;
    }
    name = GetHashNameNode(tok.text);
    if (!lexer_expect_expand(&tok, ')', 0x10) || !lexer_recording) {
        return;
    }
    if (InitGList(&lexer_dumptext, 500)) {
        b137_func_004D5310(NULL, 0x148);
        return;
    }
    AppendGListName(&lexer_glist_1AC, "\n/*\n");
    lexer_each_macro(name, lexer_dump_macro);
    AppendGListName(&lexer_glist_1AC, "\n*/\n");
    FreeGList(&lexer_dumptext);
}

// 0x4DD110: #pragma (ref: the directive's name); the front end takes the pragmas the lexer does not
// (preprocessor_callbacks.unk38)
static void lexer_preppragma(PrepToken* ref, UInt8* checkend) {
    PrepToken tok;
    UInt8 savedcomments;
    UInt8 savedunk25;
    SInt32 mark;
    SInt32 len;

    savedcomments = copts.keepcomments;
    if (savedcomments) {
        copts.keepcomments = 0;
        preprocessor_option_changed(&copts.keepcomments);
    }
    savedunk25 = lexer_cur->unk25;
    lexer_cur->unk25 = 1;
    if (lexer_next(&tok) != PREPTK_IDENTIFIER) {
        if (tok.type == PREPTK_EOL) {
            lexer_unscan(&tok);
        } else {
            if (copts.warn_illpragma) {
                b137_func_004D5370(&tok, 0x57);
            }
            lexer_skip_line();
        }
    } else if (!strcmp(tok.text, "once")) {
        lexer_pragma_once(TRUE);
        lexer_check_line_end();
    } else if (!strcmp(tok.text, "notonce")) {
        lexer_pragma_once(FALSE);
        lexer_check_line_end();
    } else if (!strcmp(tok.text, "message")) {
        lexer_pragma_message(ref);
        lexer_check_line_end();
    } else if (!strcmp(tok.text, "mark")) {
        lexer_pragma_mark(FALSE);
    } else if (!strcmp(tok.text, "text_encoding") || !strcmp(tok.text, "setlocale")) {
        mark = lexer_glist_1AC.size;
        lexer_pragma_text_encoding(!strcmp(tok.text, "setlocale"));
        *checkend = 0;
        if (lexer_recording && scanner_state.unkD != 1) {
            // the directive is kept in the output as a comment
            len = strlen(lexer_pragmaprefix);
            AppendGListNoData(&lexer_glist_1AC, len);
            memmove(
                *lexer_glist_1AC.data + mark + len,
                *lexer_glist_1AC.data + mark,
                lexer_glist_1AC.size - mark - len
            );
            memcpy(*lexer_glist_1AC.data + mark, lexer_pragmaprefix, len);
        }
    } else if (!strcmp(tok.text, "dump_macro")) {
        lexer_pragma_dump_macro();
        lexer_check_line_end();
    } else if (preprocessor_callbacks.unk38 &&
               ((Boolean (*)(PrepToken*))preprocessor_callbacks.unk38)(&tok)) {
        lexer_cur->guardcheck = 1;
        lexer_check_line_end();
    } else {
        if (copts.warn_illpragma) {
            b137_func_004D5370(ref, 0x57);
        }
        lexer_skip_line();
    }
    lexer_cur->started = 1;
    lexer_cur->unk25 = savedunk25;
    lexer_pop_mstreams();
    preprocessor_option_changed(NULL);
    if (!copts.keepcomments && copts.keepcomments != savedcomments) {
        copts.keepcomments = savedcomments;
        preprocessor_option_changed(&copts.keepcomments);
    }
}

// ---- #line (0x4DBC50, 0x4DBE50, 0x4DBEE0)

// 0x4DBC50: the text from here is line `line` of name (file: the file it names, or NULL); a string
// stands for it (lexer_cur->string), read in the file itself when the file can be read
static void lexer_set_line(HashNameNode* name, SInt32 line, PrepFile* file) {
    TStreamPos cur;
    TStreamPos pos;
    PrepFile* str;

    scanner_getpos(NULL, &cur);
    if ((PrepFile*)cur.tokenfile == file && cur.tokenline == line) {
        lexer_cur->string = NULL;
        lexer_cur->unkC = NULL;
        if (preprocessor_callbacks.fileline) {
            preprocessor_callbacks.fileline(file, name, line, lexer_cur->depth, 0, 2);
        }
        return;
    }
    if ((str = lexer_cur->string) && file == str->u.s.from) {
        lexer_getpos(&pos);
        lexer_flattensourceref(&pos, TRUE);
        if (line == pos.tokenline) {
            return;
        }
    }
    str = galloc(sizeof(PrepFile));
    memclrw(str, sizeof(PrepFile));
    str->name = name;
    str->encoding = file ? file->encoding : 0;
    str->kind = PREPFILE_STRING;
    str->u.s.pos = cur;
    str->u.s.from = file;
    str->unk26 = line;
    lexer_cur->string = str;
    if (!lexer_word_E180) {
        lexer_word_E180 = str;
    }
    if (!cparamblkptr->ideLocal && file && !(file->kind == PREPFILE_FILE && file->notfound)) {
        lexer_cur->unkC = galloc(sizeof(ScanState));
        preprocessor_load_file(file);
        scanner_save_state(lexer_cur->sstate);
        scanner_set_file(file);
        b137_func_00452D70(line);
        scanner_getpos(NULL, &cur);
        *(SInt32*)&str->include = cur.tokenoffset; // a string's +0x2A: where it starts in the file
        str->unk26 = cur.tokenline;
        scanner_save_state(lexer_cur->unkC);
        scanner_restore_state(lexer_cur->sstate);
    } else {
        lexer_cur->unkC = NULL;
        str->include = NULL;
        str->unk26 = line;
    }
    if (preprocessor_callbacks.fileline) {
        preprocessor_callbacks.fileline(
            lexer_curfile(), lexer_curname(), lexer_curline(), lexer_cur->depth, 0, 2
        );
    }
}

// 0x4DBE50: a #line file name with its \\ and \" escapes undone (the text itself when it has none)
static const char* lexer_line_name(const char* text) {
    const char* p;
    char* out;
    char* q;
    SInt32 n;
    SInt32 len;

    n = len = 0;
    for (p = text; *p; p++, n++, len++) {
        if (p[0] == '\\' && (p[1] == '\\' || p[1] == '"')) {
            n--;
        }
    }
    if (n == len) {
        return text;
    }
#if MWCCPSP_NATIVE
    out = aalloc(len + 1); // b137 allocates n + 1, short when escapes overlap ("\\\\")
#else
    out = aalloc(n + 1);
#endif
    for (p = text, q = out; *p; p++) {
        if (p[0] == '\\' && (p[1] == '\\' || p[1] == '"')) {
            *q++ = p[1];
            p++;
        } else {
            *q++ = p[0];
        }
    }
    *q = 0;
    return out;
}

// 0x4DBEE0: #line number ["file"], or "# number "file" flags" (tok: its number; NULL for #line)
static void lexer_prepline(PrepToken* tok) {
    PrepToken buf;
    TStreamElement ts;
    SInt32 line;
    HashNameNode* name;
    PrepFile* file;

    if (!tok) {
        if (!lexer_expect_expand(&buf, PREPTK_NUMBER, 0x14E)) {
            return;
        }
        tok = &buf;
    }
    if (lexer_convert(tok, &ts, 0, TRUE) != TK_INTCONST ||
        (line = CInt64_GetULong(&ts.data.tkintconst)) <= 0) {
        b137_func_004D5310(tok, 0x14E);
        lexer_skip_line();
        return;
    }
    scanner_set_space_chars(TRUE);
    lexer_next(&buf);
    scanner_set_space_chars(FALSE);
    if (buf.type == PREPTK_EOL) {
        if ((file = lexer_cur->string)) {
            lexer_set_line(file->name, line, file->u.s.from);
        } else {
            file = lexer_cur->file;
            lexer_set_line(file->name, line, file);
        }
    } else if (buf.type == PREPTK_STRING || buf.type == PREPTK_HEADER_Q) {
        name = GetHashNameNode(lexer_line_name(buf.text));
        if (tok != &buf) {
            lexer_skip_line(); // the flags of "# 12 file flags"
        }
        if (lexer_scan(&buf) != PREPTK_EOL) {
            b137_func_004D5310(&buf, 0xE);
        }
        file = preprocessor_find_file(name, 0, 0);
        lexer_set_line(file->include->name, line, file);
    } else {
        b137_func_004D5310(&buf, 0x14F);
        lexer_skip_line();
        return;
    }
    lexer_newline();
}

// ---- messages (0x4D4420 .. 0x4D53C0, 0x4D5F20, 0x4D91D0): where a message is, as the shell shows
// it (the source line, the token marked), and the message reported through preprocessor_errors

extern char* msg_vformat(void* messages, char* buf, SInt32 size, const char* fmt, va_list ap);
extern void msg_free(void* messages, char* text);
extern void msg_abort(void* messages);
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
extern const char* msg_string_of(void* messages, SInt32 id);
extern SInt32 msg_number(void* messages, SInt32 id);
extern void* b137_func_00473F60(void* messages, void* filter);

extern const char* scanner_start(void);
extern SInt32 sourcetext_lineof(PrepFile* file, UInt32 offset);
extern SInt32 sourcetext_linestart(PrepFile* file, UInt32 line);

// where the lexer was, while another file is read (b137_func_004D4420)
typedef struct LexEnterState {
    LexStream* saved; // the stream that was read (NULL: none)
    ScanPos pos; // +4: and where
    PrepFile* pushed; // +0x14: lexer_push_file's (the file was not open)
} LexEnterState;

// 0x4D4420: the lexer reads file: the stream that has it open (as its file or as a #line's), or a
// new one
Boolean b137_func_004D4420(PrepFile* file, void* state) {
    LexEnterState* st = state;
    LexStream* s;
    Boolean found;

    st->pushed = NULL;
    st->saved = NULL;
    found = FALSE;
    for (s = lexer_cur; s; s = s->prev) {
        if (s->file == file) {
            scanner_save_state(lexer_cur->sstate);
            scanner_savepos(&st->pos);
            st->saved = lexer_cur;
            lexer_cur = s;
            scanner_restore_state(s->sstate);
            found = TRUE;
            break;
        }
        if (s->string && s->unkC && s->string->u.s.from == file) {
            scanner_save_state(lexer_cur->sstate);
            scanner_savepos(&st->pos);
            st->saved = lexer_cur;
            lexer_cur = s;
            scanner_restore_state(s->unkC);
            found = TRUE;
            break;
        }
    }
    if (found) {
        return found;
    }
    return lexer_push_file(file, 1, 1, &st->pushed);
}

// 0x4D4500: and back to where it was
void b137_func_004D4500(void* state) {
    LexEnterState* st = state;

    if (st->pushed) {
        lexer_pop();
    } else if (st->saved) {
        lexer_cur = st->saved;
        scanner_restore_state(lexer_cur->sstate);
        scanner_restorepos(&st->pos);
    }
}

// 0x4D4570: the same position (the same file and offset)
Boolean b137_func_004D4570(TStreamPos* a, TStreamPos* b) {
    if (a == b) {
        return TRUE;
    }
    if (a && b && a->tokenfile == b->tokenfile && a->tokenoffset == b->tokenoffset) {
        return TRUE;
    }
    return FALSE;
}

// 0x4D4540: pos is where the expansion being read was invoked
static Boolean lexer_pos_in_mstream(TStreamPos* pos) {
    if (lexer_cur && lexer_cur->mstream) {
        return b137_func_004D4570(pos, &lexer_cur->mstream->pos);
    }
    return FALSE;
}

// 0x4D45A0: the length of the token at offset in file (1 if the file cannot be read)
static SInt32 lexer_token_length(PrepFile* file, SInt32 offset) {
    PrepToken tok;
    LexEnterState st;
    ScanPos pos;
    UInt8 quiet;
    Boolean failed;
    UInt8 save;

    quiet = lexer_set_unk29(1);
    failed = !b137_func_004D4420(file, &st);
    lexer_set_unk29(quiet);
    if (failed) {
        return 1;
    }
    scanner_savepos(&pos);
    pos.p = file->text + offset;
    pos.line = sourcetext_lineof(scanner_state.file, offset);
    pos.hi = sourcetext_linestart(scanner_state.file, pos.line) + scanner_start();
    scanner_restorepos(&pos);
    save = scanner_set_unkE(1);
    scanner_scan(&tok);
    scanner_set_unkE(save);
    b137_func_004D4500(&st);
    return tok.srclength;
}

// 0x4D4670: a token's length (-1: none; 0: the one at offset in file)
static SInt32 lexer_toklen(SInt32 len, PrepFile* file, SInt32 offset) {
    if (len == -1) {
        return 0;
    }
    if (len) {
        return len;
    }
    return lexer_token_length(file, offset);
}

// a line piece of a message (aalloc), added to the list
static PrepSourceRef* lexer_add_piece(
    PrepSourceRef** head,
    PrepSourceRef* tail,
    SInt32 isstring,
    void* file,
    SInt32 offset,
    SInt32 length,
    Boolean mark
) {
    PrepSourceRef* piece;

    piece = aalloc(sizeof(PrepSourceRef));
    piece->isstring = isstring;
    piece->file = file;
    if (isstring) {
        piece->encoding = 2;
    }
    piece->offset = offset;
    piece->length = length;
    piece->mark = mark;
    piece->next = NULL;
    if (tail) {
        tail->next = piece;
    } else {
        *head = piece;
    }
    return piece;
}

// 0x4D91D0: the text of an expansion's tokens (start, end: around the one before cur)
static char* lexer_macro_text(
    PrepMacro* macro, LexMList* list, LexMTok* cur, char** start, char** end, SInt32* length
) {
    LexMCursor cursor;
    LexMTok* mt;
    char* saved;
    SInt32 savedsize;
    SInt32 before;
    SInt32 after;
    SInt32 prev;
    SInt32 s;
    SInt32 e;
    char* text;
    const char* name;

    prev = 0;
    savedsize = lexer_glist_3BE.size;
    saved = aalloc(savedsize);
    memcpy(saved, *lexer_glist_3BE.data, savedsize);
    lexer_glist_3BE.size = 0;
    lexer_mcursor_init(&cursor, list);
    s = e = -1;
    for (mt = lexer_mcursor_cur(&cursor); mt; mt = lexer_mcursor_cur(&cursor)) {
        before = lexer_glist_3BE.size;
        if (mt->flags & LEXMTOK_SPACE) {
            AppendGListByte(&lexer_glist_3BE, ' ');
        }
        after = lexer_glist_3BE.size;
        if (mt == cur) {
            s = prev;
        }
        if (mt->flags & LEXMTOK_PARAM) {
            if (mt->flags & LEXMTOK_STRINGIZE) {
                AppendGListByte(&lexer_glist_3BE, '#');
            }
            if (macro && mt->type - 1 < macro->nparams) {
                name = macro->params[mt->type - 1]->name;
            } else {
                name = "<arg>";
            }
            AppendGListName(&lexer_glist_3BE, name);
        } else {
            AppendGListName(&lexer_glist_3BE, lexer_spell_mtok(mt, 0));
        }
        if (mt == cur) {
            e = before;
        }
        prev = after;
        lexer_mcursor_next(&cursor);
    }
    if (s < 0) {
        s = lexer_glist_3BE.size;
    }
    if (e < 0) {
        e = lexer_glist_3BE.size;
    }
    text = aalloc(lexer_glist_3BE.size + 1);
    memcpy(text, *lexer_glist_3BE.data, lexer_glist_3BE.size);
    text[lexer_glist_3BE.size] = 0;
    *length = lexer_glist_3BE.size;
    *start = text + s;
    *end = text + e;
    lexer_glist_3BE.size = 0;
    AppendGListData(&lexer_glist_3BE, saved, savedsize);
    return text;
}

// 0x4D46A0: where a message is for the shell (ref) and its source line (line), from pos to pos2
// (len: pos2's token's length, 0 to find it); real: the line in the file a #line names
Boolean lexer_message_ref(
    CWMessageRef* ref,
    char* line,
    SInt32 size,
    TStreamPos* pos,
    TStreamPos* pos2,
    SInt32 len,
    Boolean real
) {
    char buf[0x100];
    TStreamPos posA;
    TStreamPos posB;
    TStreamPos posC;
    PrepSourceRef* head;
    PrepSourceRef* tail;
    PrepFile* file;
    PrepFile* src;
    PrepFile* from;
    char* mtext;
    char* mstart;
    char* mend;
    char* p;
    SInt32 mlen;
    SInt32 start;
    SInt32 end;
    SInt32 tokstart;
    SInt32 tokend;
    SInt32 toklen;
    Boolean isline;
    Boolean inmacro;
    LexMStream* ms;

    head = NULL;
    tail = NULL;
    memclrw(ref, sizeof(CWMessageRef));
    *line = 0;
    if (!pos) {
        return FALSE;
    }
    if (!pos2) {
        pos2 = pos;
    }
    if (pos->tokenfile != pos2->tokenfile) {
        pos = pos2;
    }
    file = (PrepFile*)pos2->tokenfile;
    if (!file) {
        return FALSE;
    }
    if (!real) {
        isline = FALSE;
        if (file->kind != PREPFILE_STRING || copts.msg_show_realref || !copts.msg_show_lineref) {
            goto normal;
        }
    } else if (!copts.msg_show_lineref || !copts.msg_show_realref) {
        return FALSE;
    }
    // the line in the file the #line string stands for
    if (file->kind != PREPFILE_STRING || !(from = file->u.s.from) || from->kind != PREPFILE_FILE) {
        return FALSE;
    }
    ref->sourcefile = *from->u.f.spec;
    posC = *pos;
    lexer_flattensourceref(&posC, TRUE);
    start = sourcetext_linestart(from, posC.tokenline);
    end = sourcetext_linestart(from, posC.tokenline + 1);
    ref->selectionoffset = start;
    ref->selectionlength = 0;
    ref->linenumber = posC.tokenline;
    head = lexer_add_piece(&head, NULL, 0, from, start, end - start, FALSE);
    goto done;

normal:
    inmacro = lexer_pos_in_mstream(pos2);
    if (inmacro && len > 0) {
        len = 0;
    }
    file = (PrepFile*)pos2->tokenfile;
    src = scanner_file_of(file);
    switch (file->kind) {
        case 1:
        case 3:
            posA = *pos;
            lexer_flattensourceref(&posA, FALSE);
            posB = *pos2;
            lexer_flattensourceref(&posB, FALSE);
            pos = &posA;
            pos2 = &posB;
            file = (PrepFile*)posA.tokenfile;
            break;
        case 2:
            src = NULL;
            from = (PrepFile*)file->u.s.pos.tokenfile;
            if (from && from->kind == PREPFILE_FILE) {
                ref->sourcefile = *from->u.f.spec;
                lexer_toklen(-1, from, file->u.s.pos.tokenoffset);
                ref->selectionoffset = file->u.s.pos.tokenoffset;
                ref->selectionlength = 1;
                ref->linenumber = file->u.s.pos.tokenline;
                isline = TRUE;
            }
            break;
    }
    if (src) {
        ref->sourcefile = *src->u.f.spec;
        toklen = lexer_toklen(len, (PrepFile*)pos2->tokenfile, pos2->tokenoffset);
        ref->selectionoffset = pos->tokenoffset;
        ref->selectionlength = pos2->tokenoffset - pos->tokenoffset + toklen;
        ref->linenumber = pos->tokenline;
    } else {
        // no text: the file's name and line
        if (!isline) {
            ref->linenumber = pos->tokenline;
        }
        snprintf(
            buf,
            sizeof(buf),
            isline ? "{%s:%d}   " : "%s line %d   ",
            file->name->name,
            pos->tokenline
        );
        tail = head = lexer_add_piece(&head, NULL, 1, buf, 0, strlen(buf), FALSE);
        toklen = 0;
    }
    start = sourcetext_linestart(file, pos->tokenline);
    end = sourcetext_linestart(file, pos2->tokenline + 1);
    tokstart = pos->tokenoffset;
    tokend = pos2->tokenoffset + toklen;
    if ((UInt32)start > (UInt32)tokstart || (UInt32)start > (UInt32)tokend) {
        start = sourcetext_linestart(file, sourcetext_lineof(file, tokstart));
        if ((UInt32)start > (UInt32)tokstart || (UInt32)start > (UInt32)tokend) {
            return FALSE;
        }
    }
    if ((UInt32)end < (UInt32)tokstart || (UInt32)end < (UInt32)tokend) {
        end = sourcetext_linestart(file, sourcetext_lineof(file, tokend) + 1);
        if ((UInt32)end < (UInt32)tokstart || (UInt32)end < (UInt32)tokend) {
            return FALSE;
        }
    }
    if (inmacro) {
        ms = lexer_cur->mstream;
        mtext = lexer_macro_text(ms->macro, ms->cursor.list, ms->cursor.cur, &mstart, &mend, &mlen);
        if (mtext) {
            // the expansion's text, the token marked in it
            p = mtext;
            if (mstart > mtext + 0x20) {
                p = mstart - 0x20;
            }
            if (p + mlen > mend + 0x40) {
                mlen = mend + 0x40 - p;
            }
            if ((UInt32)tokstart > (UInt32)lexer_cur->mstream->pos.tokenoffset) {
                tokstart = lexer_cur->mstream->pos.tokenoffset;
            }
            if ((UInt32)tokend < (UInt32)lexer_cur->mstream->offset) {
                tokend = lexer_cur->mstream->offset;
            }
            tail = lexer_add_piece(&head, tail, 0, file, start, tokstart - start, FALSE);
            tail = lexer_add_piece(&head, tail, 1, p, 0, mstart - p, FALSE);
            tail = lexer_add_piece(&head, tail, 1, p, mstart - p, mend - mstart, TRUE);
            tail = lexer_add_piece(&head, tail, 1, p, mend - p, mlen - (mend - p), FALSE);
            goto rest;
        }
    }
    if ((UInt32)tokstart > (UInt32)(start + 0x40)) {
        start = tokstart - 0x40;
    }
    if ((UInt32)(end - start) > (UInt32)size && (UInt32)(start + size) < (UInt32)end) {
        end = start + size;
    }
    tail = lexer_add_piece(&head, tail, 0, file, start, tokstart - start, FALSE);
    tail = lexer_add_piece(&head, tail, 0, file, tokstart, tokend - tokstart, TRUE);
rest:
    if ((UInt32)end > (UInt32)tokend) {
        tail = lexer_add_piece(&head, tail, 0, file, tokend, end - tokend, FALSE);
    }
done:
    preprocessor_flatten_line(head, line, size, (PrepSourceLine*)ref);
    return TRUE;
}

// 0x4D5040: a message reported at pos (len: its token's length), and the line a #line names
static void lexer_report(TStreamPos* pos, SInt32 len, SInt32 kind, SInt32 code, const char* text) {
    CWMessageRef ref;
    char line[0x100];
    Boolean ok;
    void* filter;

    if (lexer_cur && lexer_cur->unk29) {
        return;
    }
    ok = lexer_message_ref(&ref, line, sizeof(line), pos, NULL, len, FALSE);
    if (!msg_vreport(
            preprocessor_errors,
            kind,
            ok ? &ref : NULL,
            ok ? line : NULL,
            msg_number(preprocessor_errors, code),
            text,
            NULL
        )) {
        return;
    }
    if (copts.msg_show_lineref &&
        copts.msg_show_realref &&
        lexer_cur &&
        lexer_cur->file &&
        lexer_cur->string &&
        lexer_cur->file != lexer_cur->string) {
        filter = b137_func_00473F60(preprocessor_errors, NULL);
        if (lexer_message_ref(&ref, line, sizeof(line), pos, NULL, 0, TRUE)) {
            msg_report_id(preprocessor_errors, messagetypeInfo, &ref, line, 0x150);
        }
        b137_func_00473F60(preprocessor_errors, filter);
    }
}

// 0x4D51B0: message code at pos
static void lexer_vreport(TStreamPos* pos, SInt32 len, SInt32 kind, short code, va_list ap) {
    char buf[0x400];
    char* text;

    text = msg_vformat(
        preprocessor_errors, buf, sizeof(buf), msg_string_of(preprocessor_errors, code), ap
    );
    lexer_report(pos, len, kind, code, text);
    if (text != buf) {
        msg_free(preprocessor_errors, text);
    }
}

// 0x4D43C0: after a fatal error the compile ends
void b137_func_004D43C0(void) {
    lexer_iflevel = 0;
    if (lexer_cur) {
        lexer_pop_mstreams();
    }
    msg_abort(preprocessor_errors);
}

// 0x4D5240: an error at pos
void b137_func_004D5240(TStreamPos* pos, int code, ...) {
    va_list ap;

    va_start(ap, code);
    lexer_vreport(pos, 0, messagetypeError, code, ap);
    va_end(ap);
    if (code == 0x148) {
        b137_func_004D43C0();
    }
}

// 0x4D5290: a warning at pos
void b137_func_004D5290(TStreamPos* pos, short code, ...) {
    va_list ap;

    va_start(ap, code);
    lexer_vreport(pos, 0, messagetypeWarning, code, ap);
    va_end(ap);
}

// 0x4D52D0: a note at pos
void b137_func_004D52D0(TStreamPos* pos, short code, ...) {
    va_list ap;

    va_start(ap, code);
    lexer_vreport(pos, 0, messagetypeInfo, code, ap);
    va_end(ap);
}

// 0x4D5310: an error at a token
void b137_func_004D5310(void* ref, int code, ...) {
    PrepToken* tok = ref;
    va_list ap;

    va_start(ap, code);
    lexer_vreport(tok ? &tok->pos : NULL, tok ? tok->srclength : 0, messagetypeError, code, ap);
    va_end(ap);
    if (code == 0x148) {
        b137_func_004D43C0();
    }
}

// 0x4D5370: a warning at a token
void b137_func_004D5370(void* ref, int code, ...) {
    PrepToken* tok = ref;
    va_list ap;

    va_start(ap, code);
    lexer_vreport(tok ? &tok->pos : NULL, tok ? tok->srclength : 0, messagetypeWarning, code, ap);
    va_end(ap);
}

// 0x4D53C0: text, as information at a token (#pragma message)
static void b137_func_004D53C0(PrepToken* ref, const char* text) {
    lexer_report(ref ? &ref->pos : NULL, ref ? ref->srclength : 0, messagetypeInfo, 0, text);
}

// 0x4D5F20: the files (and expansions: macros) the text being read is included from, a line each
// (NULL when not included, unless all)
char* lexer_include_chain(Boolean all, Boolean macros) {
    char buf[0x108];
    LexMStream* ms;
    LexStream* s;
    PrepFile* file;
    const char* name;
    char* out;

    if (!lexer_cur) {
        return NULL;
    }
    if (!all && lexer_cur->depth <= 2) {
        return NULL;
    }
    lexer_glist_19A.size = 0;
    if (macros) {
        for (ms = lexer_cur->mstream; ms; ms = ms->next) {
            if (ms->macro) {
                snprintf(buf, sizeof(buf), "\texpanding macro '%s'\n", ms->macro->name->name);
                AppendGListName(&lexer_glist_19A, buf);
            }
        }
    }
    scanner_save_state(lexer_cur->sstate);
    for (s = lexer_cur->prev; s; s = s->prev) {
        if (!(file = scanner_file_of(s->file))) {
            file = s->file;
        }
        if (s->sstate) {
            scanner_restore_state(s->sstate);
            if (!copts.filestack_show_fullpath && file->kind == PREPFILE_FILE) {
                if (file->include && file->include->name) {
                    name = file->include->name->name;
                } else {
                    name = COS_GetFileName(file->name->name);
                }
            } else {
                name = file->name->name;
            }
            snprintf(buf, sizeof(buf), "\t%s:%d\n", name, lexer_scanline(NULL));
            AppendGListName(&lexer_glist_19A, buf);
        }
    }
    scanner_restore_state(lexer_cur->sstate);
    if (!lexer_glist_19A.size) {
        return NULL;
    }
    lexer_glist_19A.size--;
    AppendGListByte(&lexer_glist_19A, 0);
    out = galloc(lexer_glist_19A.size);
    memcpy(out, *lexer_glist_19A.data, lexer_glist_19A.size);
    return out;
}

// 0x4DC3D0: #error, #warning: message code of kind, the directive's line its text (comments kept,
// the scanner's own messages off while the rest of the line is read)
void lexer_preperror(PrepToken* tok, int kind, int code) {
    CWMessageRef ref;
    PrepToken end;
    char line[0x100];
    void* filter;
    UInt8 savedcomments;
    UInt8 savedE;

    savedcomments = copts.keepcomments;
    if (savedcomments != 1) {
        copts.keepcomments = 1;
        preprocessor_option_changed(&copts.keepcomments);
    }
    savedE = scanner_set_unkE(1);
    while (lexer_scan(&end) != PREPTK_EOL && end.type != 0) {}
    scanner_set_unkE(savedE);
    if (end.type == PREPTK_EOL) {
        lexer_unscan(&end);
    }
    lexer_message_ref(&ref, line, sizeof(line), &tok->pos, &end.pos, 0, FALSE);
    ref.tokenlength = 0;
    ref.selectionlength = 0;
    if (msg_report_id(preprocessor_errors, (short)kind, &ref, line, (short)code) &&
        lexer_cur->file &&
        lexer_cur->string &&
        lexer_cur->file != lexer_cur->string) {
        filter = b137_func_00473F60(preprocessor_errors, NULL);
        if (lexer_message_ref(&ref, line, sizeof(line), &tok->pos, NULL, 0, TRUE)) {
            ref.tokenlength = 0;
            msg_report_id(preprocessor_errors, (short)kind, &ref, line, 0x150);
        }
        b137_func_00473F60(preprocessor_errors, filter);
    }
    if (copts.keepcomments != savedcomments) {
        copts.keepcomments = savedcomments;
        preprocessor_option_changed(&copts.keepcomments);
    }
}
