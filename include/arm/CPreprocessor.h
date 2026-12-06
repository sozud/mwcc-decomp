#ifndef ARM_CPREPROCESSOR_H
#define ARM_CPREPROCESSOR_H

// mwccarm 3.0's preprocessor library (CPreprocessor.c, CPrepLexer.c, CPrepScanner.cpp): the files
// it reads, their precompiled forms and the callbacks the front end (CPrep.c) gives it
#include "compiler/common.h"
#include "compiler/tokens.h"
#include "driver/COSToolsCLT.h"
#include "driver/CWPlugins.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)

struct PrepFile;

// how a file was asked for (0x12 bytes): the name as written in the #include
typedef struct PrepInclude {
    struct PrepFile*
        includer; // the file whose directory was searched first (NULL: the access paths)
    HashNameNode* name; // +4: the name as written
    char* guard; // +8: its include guard ("" none, "$" not one; lexer_guard_name)
    SInt16 unkC; // +0xC: nonzero: the text is not the preprocessor's to release
    Boolean unkE; // +0xE
    Boolean sysinclude; // +0xF: <name>
    Boolean unk10; // +0x10: set by the lexer; such records are matched by their file name
} PrepInclude;

// a file or a string the preprocessor reads (0x34 bytes; galloc)
typedef struct PrepFile {
    HashNameNode* name; // the full path (a file) or a name (a string)
    struct PrepFile* next; // +4: preprocessor_files
    UInt8 kind; // +8: PREPFILE_FILE, PREPFILE_STRING
    UInt8 encoding; // +9: the text's character set (PREPENC_PLAIN: no decoding)
    const char* text; // +0xA
    SInt32 length; // +0xE
    GList* lines; // +0x12: each line's offset (SourceText.c); freed with the text
    union {
        struct {
            CWFileSpec* spec; // +0x16
            SInt16 fileID; // +0x1A
            SInt16 filedatatype; // +0x1C: cwFileTypeText, or cwFileTypePrecompiledHeader once read
            COSFileTime moddate; // +0x1E
        } f;
        struct {
            TStreamPos pos; // +0x16: a string's position in the source
            struct PrepFile* from; // +0x22: the file it was read in
        } s;
    } u;
    SInt32 unk26; // +0x26
    PrepInclude* include; // +0x2A
    CWMemHandle handle; // +0x2E: the text, when CWPluginCallbackC0 gave it in a handle
    UInt8 recordbrowseinfo : 1; // +0x32
    UInt8 mainfile : 1;
    UInt8 textowned : 1; // the text is the shell's, to be released
    UInt8 notfound
        : 1; // not found, or a file that is not read (a full path, or an IDE-local build)
} PrepFile;

enum {
    PREPFILE_FILE = 0,
    PREPFILE_STRING = 2
};

#define PREPENC_PLAIN 2

// a precompiled header read in this session (0x118 bytes; CWAllocateMemory)
typedef struct PrepPCH {
    CWFileSpec spec;
    COSFileTime moddate; // +0x104
    void* data; // +0x10C
    SInt32 size; // +0x110
    struct PrepPCH* next; // +0x114
} PrepPCH;

// the front end's callbacks and parameters (0x54 bytes on the original; CPrep.c fills them)
typedef Boolean (*PrepPCHTestFunc)(PrepFile* file, void* unused, const char* text, SInt32 length);
typedef void (*PrepPCHLoadFunc)(PrepFile* file, void* unused, const char* text, SInt32 length);
typedef void (*PrepPCHMakeFunc)(
    PrepFile* file, void* unused, const char* text, SInt32 length, GList* out
);
typedef void (*PrepCallbackFunc)(void); // not known yet
// a literal's type: its width in bytes, whether it is a string, a "\p" string, wide (L, u, U);
// sets the token's subtype (an ATOM_ kind), its type and whether a character's value is
// sign-extended (0x469BD0)
typedef void (*PrepLiteralTypeFunc)(
    SInt32 width,
    Boolean isstring,
    Boolean ispascal,
    Boolean wide,
    SInt16* subtype,
    struct Type** type,
    Boolean* signext
);
struct PrepToken;

typedef struct PrepCallbacks {
    PrepCallbackFunc unk0;
    PrepCallbackFunc unk4;
    void (*include)(void* x, PrepFile* file, UInt8 sysinclude); // +8
    // +0xC: a file is entered or left
    void (*enterfile)(PrepFile* file, SInt32 depth, UInt8 sysinclude, Boolean entering);
    // +0x10: where the text goes on (the preprocessed text's line markers)
    void (*fileline)(
        PrepFile* file,
        HashNameNode* name,
        SInt32 line,
        SInt32 depth,
        UInt8 sysinclude,
        Boolean back
    );
    PrepCallbackFunc unk14;
    PrepPCHTestFunc ispch; // +0x18: the text is a precompiled header
    PrepPCHLoadFunc loadpch; // +0x1C: read a precompiled header
    PrepPCHTestFunc canprecompile; // +0x20: the text is to be precompiled here
    PrepPCHMakeFunc precompile; // +0x24: precompile the text into out
    struct PrepMacro* (*specialmacro)(
        struct PrepMacro* macro
    ); // +0x28: a special macro, if defined now
    PrepCallbackFunc unk2C;
    // +0x30: a macro is defined (the browser)
    void (*definemacro)(
        PrepFile* file, struct PrepToken* name, struct PrepToken* tok, struct PrepMacro* macro
    );
    short (*getprec)(short t); // +0x34: an operator's precedence in #if (never set)
    PrepCallbackFunc unk38;
    PrepCallbackFunc unk3C;
    PrepCallbackFunc unk40; // preprocessing only
    PrepCallbackFunc unk44; // preprocessing only
    PrepLiteralTypeFunc literaltype; // +0x48: a literal's type
    PrepCallbackFunc unk4C;
    PrepCallbackFunc unk50;
} PrepCallbacks;

// a piece of a source line (lexer_flattensourceref): a file's or a string's text
typedef struct PrepSourceRef {
    SInt32 isstring; // 0: file is a PrepFile
    void* file; // +4: a PrepFile, or the text
    UInt8 encoding; // +8: a text's character set
    SInt32 offset; // +0xA
    SInt32 length; // +0xE
    Boolean mark; // +0x12: the piece the message is about
    struct PrepSourceRef* next; // +0x14
} PrepSourceRef;

// where the marked piece starts in a flattened line
typedef struct PrepSourceLine {
    char unk0[0x108];
    SInt16 markstart; // +0x108
    SInt16 marklength; // +0x10A
} PrepSourceLine;

// a token of the lexer (0x1C bytes)
typedef struct PrepToken {
    SInt16 type; // PREPTK_*, or a punctuator: its character or its token
    UInt8 space; // +2: white space before it
    UInt8 linestart; // +3: the first on its line
    const char* text; // +4
    SInt32 length; // +8
    TStreamPos pos; // +0xC
    SInt32 srclength; // +0x18: its length in the source
} PrepToken;

// the lexer's token types (lexer_convert makes them the parser's)
#define PREPTK_IDENTIFIER -3
#define PREPTK_ILLEGAL -6
#define PREPTK_EOL -7
#define PREPTK_NUMBER -8 // a preprocessing number
#define PREPTK_CHAR -9
#define PREPTK_CHAR16 -10 // L'x' (__L16)
#define PREPTK_CHAR32 -11 // __L32
#define PREPTK_STRING -12
#define PREPTK_STRING16 -13
#define PREPTK_STRING32 -14
#define PREPTK_HEADER_Q -15 // "name" in an #include
#define PREPTK_HEADER_A -16 // <name>
#define PREPTK_COMMENT -17 // a comment kept (copts.keepcomments)
#define PREPTK_PASTE -18 // ## or %:%:

// a keyword (0xC bytes; the front end's table, lexer_add_keywords)
typedef struct PrepKeyword {
    const char* name;
    SInt16 token; // +4
    UInt8 flags; // +6: PREPKW_OPTION, PREPKW_FUNC
    const void* cond; // +8: the option (a byte of copts) or the function (Boolean (*)(void))
} PrepKeyword;

#define PREPKW_OPTION 2
#define PREPKW_NOTOPTION 3
#define PREPKW_FUNC 4

// a macro's parameters (0xC bytes; lexer_init_params)
// a macro of the lexer (0x24 bytes)
typedef struct PrepMacro {
    struct PrepMacro* next; // the hash chain
    HashNameNode* name; // +4
    char* text; // +8: the encoded replacement
    SInt32 length; // +0xC
    TStreamPos pos; // +0x10: where it is defined
    UInt16 nparams; // +0x1C: 1 + its parameters, 0 for an object-like macro
    UInt16 flags; // +0x1E: PREPMACRO_*
    HashNameNode* params[1]; // +0x20: its parameters' names (nparams - 1 of them)
} PrepMacro;

#define PREPMACRO_VARARGS 1 // ... (__VA_ARGS__)
#define PREPMACRO_GNUVARARGS 2 // name... (gcc_extensions)
#define PREPMACRO_ACTIVE 4 // being expanded
#define PREPMACRO_SPECIAL 8 // the compiler's (__LINE__, __STDC__, ...)
#define PREPMACRO_HIDDEN 0x10
#define PREPMACRO_SUBST 0x20 // has parameters, # or ## in its replacement

// where the scanner is (0x10 bytes)
typedef struct ScanPos {
    const char* p;
    UInt8 atlinestart; // +4
    UInt8 space; // +5: white space was read
    UInt8 linestart; // +6: nothing but white space was read on the line
    const char* hi; // +8: the furthest point scanned
    SInt32 line; // +0xC
} ScanPos;

// the scanner's state for one file (0x50 bytes on the original; a stream keeps a copy of it
// while it reads another)
typedef struct ScanState {
    PrepFile* file;
    const char* start; // +4
    const char* end; // +8
    UInt8 encoding; // +0xC
    UInt8 unkD; // the decoder's v4
    UInt8 unkE;
    UInt8 unkF;
    void* decoder; // +0x10: a C++ decoder object (ScanDecoder)
    UInt8 multibyte; // +0x14: the decoder's
    char unk15[3];
    void* scanfn[4]; // +0x18: the decoder's scanning routines
    char unk28[4];
    ScanPos pos; // +0x2C
    ScanPos mark; // +0x3C
    SInt32 unk4C;
} ScanState;

#pragma pack(pop)

#define PREP_ASSERT_AT(cond, file, func, line) \
    if (!(cond)) \
    preprocessor_assert(1, NULL, file, func, line)

extern PrepFile* preprocessor_files;
extern PrepFile* preprocessor_mainfile;
extern PrepPCH* preprocessor_pchs;
extern GList preprocessor_textbuf;
extern CWPluginContext preprocessor_context;
extern void* preprocessor_errors;
extern PrepCallbacks preprocessor_callbacks;

extern PrepPCH* pch_find(PrepFile* file);
extern void preprocessor_init(void);
extern void preprocessor_term(void);
extern void preprocessor_setup(
    CWPluginContext context, void* errors, const PrepCallbacks* callbacks
);
extern void preprocessor_cleanup(void);
extern void preprocessor_option_changed(void* option);
extern void preprocessor_rehash_files(void);
extern void preprocessor_assert(
    int fatal, const char* msg, const char* file, const char* func, int line
);
extern PrepFile* preprocessor_new_string(
    HashNameNode* name, UInt8 encoding, const char* text, SInt32 length, const TStreamPos* pos
);
extern PrepFile* preprocessor_new_file(
    HashNameNode* name,
    void* unused,
    const CWFileSpec* spec,
    SInt16 filedatatype,
    COSFileTime moddate,
    SInt16 fileID,
    Boolean recordbrowseinfo,
    SInt32 unk26,
    PrepFile* includer,
    HashNameNode* incname,
    Boolean sysinclude
);
extern PrepFile* preprocessor_lookup_file(
    HashNameNode* name, Boolean sysinclude, PrepFile* includer, Boolean dependency, Boolean unused
);
extern PrepFile* preprocessor_find_file(HashNameNode* name, Boolean dependency, Boolean unused);
extern PrepFile* preprocessor_get_mainfile(void);
extern void preprocessor_handle_pch(PrepFile* file, Boolean precompile);
extern Boolean preprocessor_load_file(PrepFile* file);
extern void preprocessor_release_text(PrepFile* file);
extern void preprocessor_free_file(PrepFile* file);
extern void preprocessor_init_token(const TStreamPos* pos, PrepToken* token);
extern Boolean preprocessor_add_file(PrepFile* file);
extern void preprocessor_relink_file(PrepFile* file);
extern char* preprocessor_decode_line(const char* text, UInt8 encoding, SInt32 length);
extern void preprocessor_flatten_line(
    PrepSourceRef* ref, char* buf, SInt32 bufsize, PrepSourceLine* line
);

// a special macro's definition (CPrep.c's setupprep passes the lexer's; params: the compile's)
typedef void (*PrepSpecialMacroFunc)(
    struct CompilerLinkerParamBlk* params, PrepMacro* macro, const char* name, const char* text
);
// BackEndMacros.c
extern void BackEnd_DefineSpecialMacros(
    struct CompilerLinkerParamBlk* params, PrepSpecialMacroFunc func
);

extern void BackEnd_ResetMacros(void);

// CPrepScanner.cpp
extern void scanner_setup(void);
extern void scanner_cleanup(void);
extern void scanner_option_changed(void* option);
extern void scanner_set_comment_char(int c, int on);
extern void scanner_set_space_chars(Boolean on);
extern void scanner_rehash(void);
extern void scanner_setup_decoders(void);
extern ScanState scanner_state;
extern void scanner_set_file(PrepFile* file);
extern void scanner_newline(const char* p);
extern UInt32 sourcetext_linecount(PrepFile* file);
extern void sourcetext_define_line(PrepFile* file, SInt32 line, SInt32 offset);
extern void scanner_choose_decoder(void);
extern void scanner_init_decoder(UInt8 encoding);
extern void scanner_release_decoder(void);
extern void scanner_save_state(ScanState* state);

// a literal's text scanned through a decoder, the scanner's own state kept (0x452DC0..0x453200)
typedef struct LitScan {
    ScanState saved; // +0x00
    UInt8 savedflag; // +0x50: scanner_state.unkE
    const char* cur; // +0x52
    const char* end; // +0x56
    const char* next; // +0x5A: past the character at cur
} LitScan;

extern void litscan_init(LitScan* scan, PrepToken* tok);
extern void litscan_done(LitScan* scan);
extern UInt32 litscan_get(LitScan* scan);
extern Boolean litscan_atend(LitScan* scan);
extern void litscan_advance(LitScan* scan);
extern SInt32 scanner_hexdigit(UInt32 c);
extern void scanner_restore_state(ScanState* state);
extern void scanner_append_text(
    GList* out, const char* text, UInt8 encoding, SInt32 start, SInt32 end
);
extern void scanner_savepos(ScanPos* pos);
extern void scanner_restorepos(ScanPos* pos);
extern void scanner_unscan(void);
extern void scanner_skipline(void);
extern UInt8 scanner_set_unkE(UInt8 value);
extern short scanner_scan(PrepToken* tok);
extern void scanner_getpos(ScanPos* pos, TStreamPos* out);
extern void scanner_init(void);
extern void scanner_term(void);

// CPrepLexer.c
extern struct LexStream* lexer_cur;
extern void lexer_init(void);
extern void lexer_term(void);
extern void lexer_setup(void);
extern void lexer_cleanup(void);
extern void lexer_option_changed(void* option);
extern void lexer_define_special_macros(void);
extern void lexer_rehash_keywords(void);
extern void lexer_clear_macros(void);
extern SInt32 lexer_getlines(void);
extern PrepFile* lexer_curfile(void);
extern HashNameNode* lexer_curname(void);
extern SInt32 lexer_curline(void);
extern void lexer_getpos(TStreamPos* pos);
extern void lexer_flattensourceref(TStreamPos* pos, Boolean expand);
// not written yet (lexer_flattensourceref's string case)
extern Boolean b137_func_004D4420(struct PrepFile* file, void* state);
extern void b137_func_004D4500(void* state);
extern void b137_func_00452D70(SInt32 line);
extern void b137_func_00453A30(int a, TStreamPos* pos);
extern void lexer_push_stream(struct LexStream* stream, UInt8 sysinclude, UInt8 unk25);
extern Boolean lexer_push_file(PrepFile* file, UInt8 sysinclude, UInt8 unk25, PrepFile** out);
extern Boolean lexer_pop(void);
extern void lexer_guard_broken(void);
extern char* lexer_guard_name(GList* gl, SInt32 start);
extern SInt32 lexer_scanline(ScanPos* pos);
extern void lexer_insert_macro(PrepMacro* macro);
extern void lexer_define_special_macro(PrepMacro* macro, const char* name, const char* text);
extern void lexer_init_params(TStreamPos* pos);
extern PrepMacro* lexer_lookup_macro(HashNameNode* name, Boolean skiphidden, PrepMacro** prev);
extern PrepMacro* lexer_find_macro(HashNameNode* name);
extern void lexer_add_keywords(const PrepKeyword* keywords, int count);
extern void lexer_start(void);
extern Boolean lexer_stringpos(TStreamPos* pos);
extern short lexer_scan(PrepToken* tok);
extern Boolean scanner_tokenhasfixedtext(PrepToken* tok);
extern const char* scanner_tokentext(short type);
extern Boolean scanner_rescan(PrepToken* tok, const char* text);
extern short scanner_peek(PrepToken* tok);
extern PrepFile* scanner_file_of(PrepFile* file);
extern void lexer_pop_mstream(void);
extern short lexer_next(PrepToken* tok);
extern void lexer_macro_expansion_lock(void);
extern void lexer_macro_expansion_unlock(void);
extern void lexer_skipahead(SInt32 n);
extern short lexer_convert(PrepToken* tok, TStreamElement* ts, Boolean inasm, Boolean keywords);
extern short lexer_lex(
    PrepToken* tok, TStreamElement* ts, Boolean eoltokens, Boolean inasm, Boolean keywords
);
extern struct LexKeyword* lexer_find_keyword(HashNameNode* name);
extern Boolean kwcheck(HashNameNode* name, struct LexKeyword* kw, const void* cond);

#ifdef __cplusplus
}
#endif

#endif
