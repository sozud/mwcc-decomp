// mwccarm b137: the preprocessor's scanner (CPrepScanner.cpp, 0x451540 .. 0x4539DF, C++): the
// character classes, the punctuators and the character-set decoders. Only its setup is here yet.
#include "compiler/mwcc_core.h"
#include "arm/CPreprocessor.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include <stdlib.h>
#include <string.h>

#include <stdarg.h>
#include <stdio.h>
extern "C" {

#pragma pack(push, 2)
// a punctuator of the front end's tables (6 bytes)
typedef struct ScanPunc {
    const char* text;
    SInt16 token; // +4
} ScanPunc;

// a prefix of a punctuator (0xE bytes), in scanner_punctab by its hash
typedef struct ScanPuncNode {
    struct ScanPuncNode* next;
    char* text; // +4
    SInt16 token; // +8: SCAN_TOKEN_PREFIX for a prefix that is no punctuator of its own
    SInt32 longer; // +0xA: a longer punctuator starts with it
} ScanPuncNode;
#pragma pack(pop)

static void add_punc_token(ScanPunc* punc, const char* text);
static void add_punc_tokens(ScanPunc* puncs, int count);

static Boolean scanner_utf8_char(const char* p, const char* end, const char** next);
UInt8 scanner_detect_encoding(const char* p, const char* end, UInt8 multibyte);
Boolean scanner_utf16_le(const char** p, const char* end);
Boolean scanner_utf32_le(const char** p, const char* end);
// each byte's role in EUC-JP (1 first, 2 second) and Shift-JIS (4 first, 8 second); scanner_init
// fills it
static UInt8 scanner_mbclass[0x100]; // 0x606ECE

#define SCAN_TOKEN_PREFIX -6
#define SCAN_PUNC_HASH 255
#define SCAN_PAIR_BITS 312
#define SCAN_MAGIC 12345

// the class bits of every character (scanner_tables; bit 3 is cleared by scanner_setup)
UInt8 scanner_class[0x10000]; // 0x5C6000
UInt8 scanner_commentchars[0x100]; // 0x5D6000: by token,: it starts a line comment (an assembler's)
UInt8 scanner_pairbits
    [0x4000]; // 0x5D7000: 1, 2, 4: a pair of characters (SCAN_PAIR) needs the slow scan
// the character ranges of scanner_tables (pairs, ended by 0)
extern const UInt16 scanner_idranges[];
extern const UInt16 scanner_ucnranges[];
extern const UInt16 scanner_digitranges[];
extern const UInt16 scanner_c99ranges[];
extern SInt32 b137_data_00606FCE;
extern SInt32 b137_data_00606FE6;
extern SInt32 b137_data_00606FEA;
extern SInt32 b137_data_00607084;
extern void scanner_getlinetable(PrepFile* file);
extern SInt32 sourcetext_linestart(PrepFile* file, UInt32 line);
extern SInt32 sourcetext_lineof(PrepFile* file, UInt32 offset);
// the front end's punctuators: the digraphs and the rest
// 0x5DB010: the preprocessor's own punctuators
ScanPunc b137_data_005DB010[] = {
    {"#", '#'}, {"##", PREPTK_PASTE}, {"/*", PREPTK_COMMENT}, {"//", PREPTK_COMMENT}, {NULL, -1}
};
// 0x5C4DA8: C's and C++'s, digraphs too (scanner_setup adds 0x37)
ScanPunc b137_data_005C4DA8[0x37] = {
    {"{", 123},   {"}", 125},   {"[", 91},   {"]", 93},     {"(", 40},   {")", 41},    {";", 59},
    {":", 58},    {"::", 385},  {".", 46},   {"...", 382},  {".*", 383}, {"?", 63},    {"+", 43},
    {"-", 45},    {"*", 42},    {"/", 47},   {"%", 37},     {"^", 94},   {"&", 38},    {"|", 124},
    {"~", 126},   {"!", 33},    {"=", 61},   {"<", 60},     {">", 62},   {"<%", 123},  {"%>", 125},
    {"<:", 91},   {":>", 93},   {"%:", 35},  {"%:%:", -18}, {"+=", 364}, {"-=", 365},  {"*=", 361},
    {"/=", 362},  {"%=", 363},  {"^=", 369}, {"&=", 368},   {"|=", 370}, {"<<", 377},  {">>", 378},
    {"<<=", 366}, {">>=", 367}, {"==", 373}, {"!=", 374},   {"<=", 375}, {">=", 376},  {"&&", 372},
    {"||", 371},  {"++", 379},  {"--", 380}, {",", 44},     {"->", 381}, {"->*", 384},
};
// the scanner's error and warning, from start to end of the text
void scanner_error(const char* start, const char* end, SInt32 line, SInt16 code, ...);
void scanner_warning(const char* start, const char* end, SInt32 line, SInt16 code, ...);
extern "C" void b137_func_00452690(const char* name, UInt8 always);
void scanner_resume_decoder(void);
// a UTF-8 character at p (0xFFFF: none), and where the next one starts
UInt32 b137_func_00450C80(
    const unsigned char* p, const unsigned char* end, const unsigned char** next, int warn
);
extern void* b137_func_00452070(UInt8 encoding); // the code page decoders
extern "C" Boolean b137_func_004528C0(const char* name);
// a decoder's routines (ScanState's scanfn): its character at p, the logical character, the scan
typedef UInt32 (*ScanGetFunc)(const char* p, const char* end, const char** next);
typedef UInt32 (*ScanGetcFunc)(const char* p, const char* end, const char** next, Boolean instring);
UInt32 scanner_plain_get(const char* p, const char* end, const char** next);
UInt32 scanner_utf16le_get(const char* p, const char* end, const char** next);
UInt32 scanner_utf16be_get(const char* p, const char* end, const char** next);
UInt32 scanner_plain_getc(const char* p, const char* end, const char** next, Boolean instring);
short scanner_plain_scan(PrepToken* tok);
short scanner_plain_scanslow(PrepToken* tok);
Boolean scanner_plain_skipline(void);
const char* b137_data_006068BC; // 0x6068BC: the encoding #pragma text_encoding(..., global) forces
UInt8 b137_data_006068C0; // 0x6068C0: even on files whose encoding is known

static SInt32 scanner_magic = SCAN_MAGIC; // 0x6068B0
static ScanPuncNode* scanner_punctab[SCAN_PUNC_HASH]; // 0x6068C2
static GList scanner_punctexts; // 0x606CBE: the text of each punctuator token (>= 0x100)
UInt8 scanner_pairs[SCAN_PAIR_BITS]; // 0x630C40: pairs of characters that occur in one
ScanState scanner_state; // 0x630F50: the file being scanned

// the encodings (scanner_init_decoder): 1 not text, 2 plain, 3 UTF-8, 4 UTF-16, 5/6 UTF-16 LE/BE,
// 7 UTF-32, 8/9 UTF-32 LE/BE, 10 ISO-2022-JP, 11 Shift-JIS, 12 EUC-JP
static const unsigned char scanner_bom16le[2] = {0xFF, 0xFE}; // 0x5DB034
static const unsigned char scanner_bom16be[2] = {0xFE, 0xFF}; // 0x5DB036
static const unsigned char scanner_bom32le[4] = {0xFF, 0xFE, 0, 0}; // 0x5DB038
static const unsigned char scanner_bom32be[4] = {0, 0, 0xFE, 0xFF}; // 0x5DB03C
static const unsigned char scanner_le16[2] = {0xFF, 0xFE}; // 0x5DB048
static const unsigned char scanner_be16[2] = {0xFE, 0xFF}; // 0x5DB04A
static const unsigned char scanner_le32[4] = {0xFF, 0xFE, 0, 0}; // 0x5DB04C
static const unsigned char scanner_be32[4] = {0, 0, 0xFE, 0xFF}; // 0x5DB050
static const unsigned char scanner_bom8[3] = {0xEF, 0xBB, 0xBF}; // 0x5DB054

// 0x4501C0: a byte-order mark, or the zero bytes of UTF-16 or UTF-32 text
static Boolean scanner_detect_wide(const char** p, const char* end, UInt8* encoding) {
    SInt32 zeros4[4] = {0};
    SInt32 zeros2[2] = {0};
    const char* s;
    const char* start;
    SInt32 nzero;
    SInt32 n;

    s = *p;
    nzero = 0;
    n = 0;
    start = s;
    if (s + 4 <= end) {
        if (!memcmp(s, scanner_bom32be, 4)) {
            *p += 4;
            *encoding = 9;
            return TRUE;
        }
        if (!memcmp(s, scanner_bom32le, 4)) {
            *p += 4;
            *encoding = 8;
            return TRUE;
        }
    }
    if (s + 2 <= end) {
        if (!memcmp(s, scanner_bom16be, 2)) {
            *p += 2;
            *encoding = 6;
            return TRUE;
        }
        if (!memcmp(s, scanner_bom16le, 2)) {
            *p += 2;
            *encoding = 5;
            return TRUE;
        }
    }
    for (; s < end && n < 0x100; s++, n++) {
        if (!*s) {
            nzero++;
            zeros4[(s - start) & 3]++;
            zeros2[(s - start) & 1]++;
        }
    }
    if (n <= 1 || nzero <= 1) {
        return FALSE;
    }
    if ((double)nzero / n > 0.5) {
        *encoding = zeros4[0] > zeros4[3] ? 9 : 8;
    } else {
        *encoding = zeros2[0] > zeros2[1] ? 6 : 5;
    }
    return TRUE;
}

// 0x450380: UTF-16 is little-endian (a byte-order mark is skipped)
Boolean scanner_utf16_le(const char** p, const char* end) {
    const char* s;

    s = *p;
    if (s + 2 >= end) {
        return FALSE;
    }
    if (!memcmp(s, scanner_be16, 2)) {
        *p += 2;
        return FALSE;
    }
    if (!memcmp(s, scanner_le16, 2)) {
        *p += 2;
        return TRUE;
    }
    if (!*s) {
        return FALSE;
    }
    return TRUE;
}

// 0x4503E0: UTF-32 is little-endian (a byte-order mark is skipped)
Boolean scanner_utf32_le(const char** p, const char* end) {
    const char* s;

    s = *p;
    if (s + 4 >= end) {
        return FALSE;
    }
    if (!memcmp(s, scanner_be32, 4)) {
        *p += 4;
        return FALSE;
    }
    if (!memcmp(s, scanner_le32, 4)) {
        *p += 4;
        return TRUE;
    }
    if (!s[0] && !s[1] && !s[2]) {
        return FALSE;
    }
    return TRUE;
}

// 0x450450: a UTF-8 byte-order mark (skipped)
static Boolean scanner_utf8_bom(const char** p, const char* end) {
    if (*p + 3 >= end) {
        return FALSE;
    }
    if (memcmp(*p, scanner_bom8, 3)) {
        return FALSE;
    }
    *p += 3;
    return TRUE;
}

// 0x4509B0: the encoding a text is in (multibyte: copts.multibyteaware, else it is plain)
UInt8 scanner_detect_encoding(const char* p, const char* end, UInt8 multibyte) {
    SInt32 euc;
    SInt32 utf8;
    const char* next;
    SInt32 bad;
    UInt8 encoding;
    SInt32 sjis;
    const char* q;
    unsigned char c;
    unsigned char d;

    utf8 = 0;
    euc = 0;
    bad = 0;
    sjis = 0;
    if (scanner_detect_wide(&p, end, &encoding)) {
        return encoding;
    }
    if (scanner_utf8_bom(&p, end)) {
        return 3;
    }
    if (!multibyte) {
        return 2;
    }
    while (p < end) {
        c = *p;
        q = p + 1;
        if (p + 1 < end) {
            d = p[1];
            if ((scanner_mbclass[c] & 1) && (scanner_mbclass[d] & 2)) {
                euc += 2;
                if (euc >= 8) {
                    return 12;
                }
                q = p + 2;
            }
            if ((scanner_mbclass[c] & 4) && (scanner_mbclass[d] & 8)) {
                sjis += 2;
                if (sjis >= 8) {
                    return 11;
                }
                q = p + 2;
            }
            if (c == 0x1B && d == '$' && p + 2 < end) {
                if (p[2] == '@' || p[2] == 'B') {
                    return 10;
                }
                q = p + 3;
            }
        }
        if (c >= 0x80) {
            next = p;
            if (scanner_utf8_char(p, end, &next)) {
                utf8 += next - p;
                if (utf8 >= 8) {
                    return 3;
                }
                q = next;
            } else {
                if (++bad >= 8 && !(sjis | euc | utf8) && multibyte) {
                    return 1;
                }
                q = p + 1;
            }
        }
        p = q;
    }
    if (bad > (utf8 | sjis | euc)) {
        return 1;
    }
    if (utf8 > (sjis | euc)) {
        return 3;
    }
    if (euc > sjis) {
        return 12;
    }
    return sjis ? 11 : 2;
}

static const unsigned char* scanner_utf8_warned; // 0x630F9C: where the last bad UTF-8 warning ended

// 0x450C80: the UTF-8 character at p, and where the next one starts. Sequences of 2 to 6 bytes; an
// overlong one or a UTF-16 surrogate is 0xFFFF, a bad lead or continuation byte is itself (with
// warn, both warn 0x162 once for each place)
UInt32 b137_func_00450C80(
    const unsigned char* p, const unsigned char* end, const unsigned char** next, int warn
) {
    static const UInt8 leadmask[5] = {0xE0, 0xF0, 0xF8, 0xFC, 0xFE};
    static const UInt8 leadbits[5] = {0xC0, 0xE0, 0xF0, 0xF8, 0xFC};
    static const UInt32 least[5] = {0x80, 0x800, 0x10000, 0x200000, 0x4000000};
    const unsigned char* q;
    UInt32 c;
    UInt32 b;
    int n;
    int i;

    q = p;
    if (p >= end) {
        *next = q;
        return 0;
    }
    c = *q++;
    if (c < 0x80) {
        *next = q;
        return c;
    }
    for (n = 0; n < 5; n++) {
        if ((c & leadmask[n]) == leadbits[n] && p + n + 1 < end) {
            break;
        }
    }
    if (n == 5) {
        goto bad;
    }
    c &= (UInt8)~leadmask[n];
    for (i = 0; i <= n; i++) {
        b = *q++;
        if ((b & 0xC0) != 0x80) {
            goto bad;
        }
        c = (c << 6) | (b & 0x3F);
    }
    if (c < least[n] || (n == 1 && c >= 0xD800 && c < 0xE000)) {
        *next = q;
        if (warn && q > scanner_utf8_warned) {
            scanner_utf8_warned = q;
            scanner_warning((const char*)p, (const char*)q, -1, 0x162);
        }
        return 0xFFFF;
    }
    *next = q;
    return c;

bad:
    *next = p + 1;
    if (warn && q > scanner_utf8_warned) {
        scanner_utf8_warned = q;
        scanner_warning((const char*)p, (const char*)q, -1, 0x162);
    }
    return *p;
}

// 0x450C50: a UTF-8 character of more than one byte at p
static Boolean scanner_utf8_char(const char* p, const char* end, const char** next) {
    return b137_func_00450C80(
               (const unsigned char*)p, (const unsigned char*)end, (const unsigned char**)next, 0
           ) != 0xFFFF &&
        *next > p + 1;
}

// the character-set decoders (0x10 bytes of vtable each; the base's is 0x5DBD72)
class ScanDecoder {
  public:
    ScanDecoder() {}
    ~ScanDecoder() {}
    virtual Boolean ismultibyte() {
        return FALSE;
    }
    virtual void reset() {}
    virtual void v2(void* a, void* b) {}
    virtual void init(const char** p, const char* end) {}
    virtual SInt32 v4() {
        return 1;
    }
    virtual void* scanfn0() {
        return (void*)scanner_plain_get;
    }
    virtual void* scanfn1() {
        return (void*)scanner_plain_getc;
    }
    virtual void* scanfn2() {
        return (void*)scanner_plain_scan;
    }
    virtual void* scanfn3() {
        return (void*)scanner_plain_skipline;
    }
    // the character at p, and where the next one starts
    virtual UInt32 decode(
        const unsigned char* p, const unsigned char* end, const unsigned char** next
    ) {
        if (p >= end) {
            return 0;
        }
        *next = p + 1;
        return *p;
    }
    virtual void v10() {}
};

// one byte, one character (vtable 0x5DBD3E)
class ScanDecoderPlain : public ScanDecoder {};
// the multibyte decoders (vtables 0x5DBC32 .. 0x5DBB62); defined after the scanner routines
class ScanDecoder3;
class ScanDecoder5;
class ScanDecoder6;
class ScanDecoder8;
class ScanDecoder9;

static ScanDecoderPlain* scanner_defaultdecoder; // 0x6068B8

#define SCAN_DECODER() ((ScanDecoder*)scanner_state.decoder)
// 0x450920: a line starts at p
void scanner_newline(const char* p) {
    SInt32 line;

    if (p > scanner_state.pos.hi) {
        scanner_state.pos.hi = p;
        line = ++scanner_state.pos.line;
        if (line > sourcetext_linecount(scanner_state.file)) {
            sourcetext_define_line(scanner_state.file, line, p - scanner_state.start);
        }
    }
    scanner_state.pos.linestart = 1;
    scanner_state.pos.space = 1;
    scanner_state.pos.p = p;
}

// 0x450990: the lines of a file known so far
UInt32 sourcetext_linecount(PrepFile* file) {
    if (file->lines) {
        return file->lines->size / sizeof(SInt32);
    }
    return 0;
}

// 0x452690: the encoding every file is read in from here (NULL: none; always: even a file whose
// encoding is known)
void b137_func_00452690(const char* name, UInt8 always) {
    b137_data_006068BC = name;
    b137_data_006068C0 = always;
}

// the encodings #pragma text_encoding knows by name (0x5C506A, 6 bytes each)
typedef struct ScanEncodingName {
    const char* name;
    UInt8 encoding;
} ScanEncodingName;

static const ScanEncodingName scanner_encodingnames[] = {
    {"system", 1},         {"US-ASCII", 2},     {"ASCII", 2},      {"ANSI_X3.4-1968", 2},
    {"ANSI_X3.4-1968", 2}, {"ANSI_X3.4", 2},    {"UTF-8", 3},      {"UTF8", 3},
    {"ISO-2022-JP", 10},   {"CSISO2022JP", 10}, {"ISO2022JP", 10}, {"CSSHIFTJIS", 11},
    {"SHIFT-JIS", 11},     {"SHIFT_JIS", 11},   {"SJIS", 11},      {"EUC-JP", 12},
    {"EUCJP", 12},         {"UCS-2", 4},        {"UCS-2BE", 6},    {"UCS-2LE", 5},
    {"UCS2", 4},           {"UCS2BE", 6},       {"UCS2LE", 5},     {"UTF-16", 4},
    {"UTF-16BE", 6},       {"UTF-16LE", 5},     {"UTF16", 4},      {"UTF16BE", 6},
    {"UTF16LE", 5},        {"UCS-4", 7},        {"UCS-4BE", 9},    {"UCS-4LE", 8},
    {"UCS4", 7},           {"UCS4BE", 9},       {"UCS4LE", 8},     {"10646-1:1993", 0},
    {"ISO-10646-1", 0},    {"ISO-10646", 0},    {"unicode", 0},    {NULL, 0},
};

extern "C" int COS_stricmp(const char* a, const char* b);
extern "C" void b137_func_004525F0(void* decoder); // the decoder made the scanner's

// 0x4529B0: a decoder for an encoding the system's MLang converter knows by name (0x450540 starts
// it through COM). The native has no MLang: none, as b137 finds under wibo, where COM fails
static void* scanner_mlang_decoder(const char* name, int unused) {
    return NULL;
}

// 0x4528C0: the text is read in the named encoding from here (NULL: the file's own); FALSE when it
// is not known
Boolean b137_func_004528C0(const char* name) {
    const ScanEncodingName* e;
    void* decoder;

    if (!name) {
        scanner_init_decoder(scanner_state.file ? scanner_state.file->encoding : 0);
        return TRUE;
    }
    if (!strcmp(name, "unknown")) {
        scanner_init_decoder(0);
        return TRUE;
    }
    if (!strcmp(name, "system")) {
        scanner_init_decoder(1);
        return TRUE;
    }
    for (e = scanner_encodingnames; e->name; e++) {
        if (!COS_stricmp(name, e->name)) {
            scanner_init_decoder(e->encoding);
            return TRUE;
        }
    }
    if (!(decoder = scanner_mlang_decoder(name, 0))) {
        return FALSE;
    }
    b137_func_004525F0(decoder);
    return TRUE;
}

// 0x4526B0: the decoder for the file being scanned
void scanner_choose_decoder(void) {
    UInt8 encoding;

    if (b137_data_006068BC && (b137_data_006068C0 || !scanner_state.file->encoding)) {
        if (!b137_data_006068C0 &&
            (encoding = scanner_detect_encoding(scanner_state.pos.p, scanner_state.end, 0)) >= 4 &&
            encoding <= 9) {
            scanner_init_decoder(encoding);
        } else {
            b137_func_004528C0(b137_data_006068BC);
        }
    } else if (scanner_state.file->encoding) {
        scanner_init_decoder(scanner_state.file->encoding);
        return;
    } else {
        scanner_init_decoder(0);
    }
    if (scanner_state.encoding != 1) {
        scanner_state.file->encoding = scanner_state.encoding;
    }
}

// 0x451880
void scanner_setup(void) {
    UInt32 i;

    if (scanner_magic != SCAN_MAGIC) {
        preprocessor_assert(1, NULL, "CPrepScanner.cpp", "scanner_setup", 3968);
    }
    memclrw(&scanner_state, sizeof(scanner_state));
    memclrw(scanner_punctab, sizeof(scanner_punctab));
    memclrw(scanner_pairs, sizeof(scanner_pairs));
    if (InitGList(&scanner_punctexts, 0x400)) {
        scanner_error(NULL, NULL, -1, 0x148);
    }
    add_punc_tokens(b137_data_005DB010, 4);
    add_punc_tokens(b137_data_005C4DA8, 0x37);
    for (i = 0; i < 0x10000; i++) {
        scanner_class[i] &= ~8;
    }
    scanner_option_changed(NULL);
}

// 0x451970
void scanner_cleanup(void) {
    memclrw(&scanner_state, sizeof(scanner_state));
    FreeGList(&scanner_punctexts);
}

// 0x451990: '$' is an identifier character with dollar_identifiers; trigraphs
void scanner_option_changed(void* option) {
    if (!option || option == &copts.dollar_identifiers) {
        if (copts.dollar_identifiers) {
            scanner_class['$'] |= 1;
        } else {
            scanner_class['$'] &= ~1;
        }
    }
    if (!option || option == &copts.trigraphs) {
        if (copts.trigraphs) {
            scanner_class['?'] |= 0x40;
            scanner_pairbits[(('?' << 7) ^ '?') & 0x3FFF] |= 7;
        } else {
            scanner_class['?'] &= ~0x40;
            scanner_pairbits[(('?' << 7) ^ '?') & 0x3FFF] = 0;
        }
    }
}

// 0x451A00
void scanner_set_comment_char(int c, int on) {
    scanner_commentchars[(UInt8)c] = on;
}

// 0x451A20
void scanner_set_space_chars(Boolean on) {
    scanner_class['<'] &= ~0x20;
    scanner_class['"'] &= ~0x20;
    if (on) {
        scanner_class['<'] |= 0x20;
        scanner_class['"'] |= 0x20;
    }
}

// 0x451A50
void scanner_rehash(void) {}

// 0x451A60
static void add_punc_token(ScanPunc* punc, const char* text) {
    UInt32 hash;
    UInt32 index;
    SInt32 i;
    int c;
    int prev;
    ScanPuncNode* node;
    char* s;
    char** slot;

    hash = 0;
    i = 0;
    c = text[0];
    while (c) {
        if (i > 0) {
            prev = text[i - 1];
            scanner_pairs[((prev << 4) ^ c) % SCAN_PAIR_BITS] |= 1 << ((char)(prev - c) & 7);
        }
        hash = ((hash >> 24) + c - ' ') ^ (hash << 5);
        index = hash % SCAN_PUNC_HASH;
        for (node = scanner_punctab[index]; node; node = node->next) {
            if (!strncmp(node->text, text, i + 1)) {
                if (text[i + 1]) {
                    node->longer = 1;
                } else if (punc->token == node->token || node->token == SCAN_TOKEN_PREFIX) {
                    node->token = punc->token;
                } else {
                    preprocessor_assert(1, NULL, "CPrepScanner.cpp", "add_punc_token", 4135);
                }
                break;
            }
        }
        if (!node) {
            node = (ScanPuncNode*)galloc(sizeof(ScanPuncNode));
            if (text[i + 1]) {
                s = (char*)galloc(i + 2);
                memcpy(s, text, i + 1);
                s[i + 1] = 0;
                node->text = s;
                node->token = SCAN_TOKEN_PREFIX;
                node->longer = 1;
            } else {
                s = (char*)galloc(i + 2);
                memcpy(s, text, i + 1);
                s[i + 1] = 0;
                node->text = s;
                node->token = punc->token;
                node->longer = 0;
            }
            node->next = scanner_punctab[index];
            scanner_punctab[index] = node;
        }
        i++;
        c = text[i];
    }
    if (punc->token >= 0x100) {
        while ((UInt32)scanner_punctexts.size <= punc->token * sizeof(char*)) {
            AppendGListLong(&scanner_punctexts, 0);
        }
        slot = (char**)*scanner_punctexts.data + punc->token;
        if (!*slot) {
            s = (char*)galloc(strlen(text) + 1);
            strcpy(s, text);
            *slot = s;
        }
    }
}

// 0x451CE0
static void add_punc_tokens(ScanPunc* puncs, int count) {
    while (count-- && puncs->text) {
        add_punc_token(puncs, puncs->text);
        puncs++;
    }
}

// 0x454590
static void scanner_decoders_setup(void) {}

// 0x4545A0: the character-set decoders, for a compile (setupprep)
void scanner_setup_decoders(void) {
    scanner_decoders_setup();
}

// 0x452760: scanning starts at the start of a file's text
void scanner_set_file(PrepFile* file) {
    memset(&scanner_state, 0, sizeof(scanner_state));
    scanner_state.file = file;
    scanner_state.start = file->text;
    scanner_state.end = scanner_state.start + file->length;
    memclrw(&scanner_state.pos, sizeof(scanner_state.pos));
    scanner_state.pos.p = scanner_state.start;
    scanner_state.pos.atlinestart = 1;
    scanner_state.pos.space = 0;
    scanner_state.pos.linestart = 1;
    scanner_newline(scanner_state.start);
    scanner_state.mark = scanner_state.pos;
    scanner_choose_decoder();
}

// 0x452810: the file's decoder goes; the default one again
void scanner_release_decoder(void) {
    if ((ScanDecoderPlain*)scanner_state.decoder != scanner_defaultdecoder) {
        delete (ScanDecoderPlain*)scanner_state.decoder;
    }
    scanner_state.decoder = scanner_defaultdecoder;
}

// the scanner's text buffer (CPrepScanner.cpp's own class): a token's text is built in it, in its
// own 0x100 bytes until it needs more (then in memory of its own, grown through its grow member)
class ScanBuffer {
  public:
    char* data;
    SInt32 size; // +4: room in data
    SInt32 length; // +8
    char local[0x100]; // +0xC
    char* heap; // +0x10C
    SInt32 heapsize; // +0x110
    void (ScanBuffer::*grow)(SInt32 length); // +0x114

    ScanBuffer();
    ~ScanBuffer();
    void growheap(SInt32 length);
    const char* text() {
        return data;
    }
    SInt32 len() {
        return length;
    }
    void terminate() {
        data[length] = 0;
    }
    void reserve(SInt32 n) {
        if (length + n >= size) {
            (this->*grow)(length + n);
        }
    }
    void put(char c) {
        data[length++] = c;
    }
    void append(const char* p, SInt32 n) {
        reserve(n);
        while (n--) {
            data[length++] = *p++;
        }
    }
    void setlength(SInt32 n) {
        length = n;
    }
    void putucn(UInt32 c);
};

static void (ScanBuffer::* const scanner_growheap)(SInt32) = &ScanBuffer::growheap; // 0x5DB028

// 0x4535E0
ScanBuffer::ScanBuffer() {
    heap = NULL;
    heapsize = 0;
    data = local;
    size = 0xFF;
    length = 0;
    grow = scanner_growheap;
}

// 0x4535C0
ScanBuffer::~ScanBuffer() {
    free(heap);
    heap = NULL;
}

// 0x450150
void ScanBuffer::growheap(SInt32 n) {
    heapsize = n * 2 + 1;
    heap = (char*)realloc(heap, heapsize);
    if (data == local) {
        memcpy(heap, data, length);
    }
    size = heapsize;
    data = heap;
}

static const char scanner_hexdigits[] = "0123456789ABCDEF"; // 0x5C4CB6

// 0x4533F0: a character as a universal character name (or itself)
void ScanBuffer::putucn(UInt32 c) {
    char ucn[10];

    if (c < 0x100) {
        reserve(1);
        put(c);
    } else if (c < 0x10000) {
        ucn[0] = '\\';
        ucn[1] = 'u';
        ucn[2] = scanner_hexdigits[(c >> 12) & 15];
        ucn[3] = scanner_hexdigits[(c >> 8) & 15];
        ucn[4] = scanner_hexdigits[(c >> 4) & 15];
        ucn[5] = scanner_hexdigits[c & 15];
        append(ucn, 6);
    } else {
        ucn[0] = '\\';
        ucn[1] = 'U';
        ucn[2] = scanner_hexdigits[(c >> 28) & 15];
        ucn[3] = scanner_hexdigits[(c >> 24) & 15];
        ucn[4] = scanner_hexdigits[(c >> 20) & 15];
        ucn[5] = scanner_hexdigits[(c >> 16) & 15];
        ucn[6] = scanner_hexdigits[(c >> 12) & 15];
        ucn[7] = scanner_hexdigits[(c >> 8) & 15];
        ucn[8] = scanner_hexdigits[(c >> 4) & 15];
        ucn[9] = scanner_hexdigits[c & 15];
        append(ucn, 10);
    }
}

static ScanBuffer scanner_buf; // 0x607096: the token's text
static ScanBuffer scanner_cbuf; // 0x6071C2

static signed char scanner_hexval[0x100]; // 0x630DE0: a hex digit's value, -1 for none
static char scanner_char[2]; // 0x63D414: a one-character token's text
static void* scanner_word_68B4; // 0x6068B4

#define SCAN_CLASS(c) (scanner_class[c])
#define SCAN_PAIR(a, b) scanner_pairbits[(((a) << 7) ^ (b)) & 0x3FFF]

// 0x451030: the character classes (1 starts an identifier, 2 a universal character name that may,
// 4 one C99 allows, 0x10 a digit, 0x20 a header name's quote, 0x40 ends the plain scan, 0x80 not
// in a universal character name) and the pairs that need the slow scan
static void scanner_tables(void) {
    int i;
    const UInt16* r;

    memclrw(scanner_class, 0x10000);
    scanner_class['\r'] |= 0x40;
    scanner_class['\n'] |= 0x40;
    scanner_class['\\'] |= 0x40;
    scanner_class[0xFFFF] |= 0x40;
    scanner_class[0x1B] |= 0x40;
    memclrw(scanner_pairbits, 0x4000);
    SCAN_PAIR(0x1B, '(') |= 6;
    SCAN_PAIR(0x1B, '$') |= 6;
    SCAN_PAIR('\\', '\r') |= 7;
    SCAN_PAIR('\\', '\n') |= 7;
    SCAN_PAIR('\\', 'u') |= 6;
    SCAN_PAIR('\\', 'U') |= 6;
    for (i = 1; i < 0x80; i++) {
        SCAN_PAIR('\r', i) |= 4;
        SCAN_PAIR('\n', i) |= 4;
    }
    for (i = '0'; i <= '9'; i++) {
        scanner_class[i] |= 0x10;
    }
    for (r = scanner_idranges; r[0]; r += 2) {
        for (i = r[0]; i <= r[1]; i++) {
            scanner_class[i] |= 1;
        }
    }
    for (r = scanner_ucnranges; r[0]; r += 2) {
        for (i = r[0]; i <= r[1]; i++) {
            if (!(scanner_class[i] & 1)) {
                scanner_class[i] |= 3;
            }
        }
    }
    for (r = scanner_digitranges; r[0]; r += 2) {
        for (i = r[0]; i <= r[1]; i++) {
            if (!(scanner_class[i] & 0x10)) {
                scanner_class[i] |= 0x12;
            }
        }
    }
    for (r = scanner_c99ranges; r[0]; r += 2) {
        for (i = r[0]; i <= r[1]; i++) {
            if (!(scanner_class[i] & 1)) {
                scanner_class[i] |= 3;
            }
            scanner_class[i] |= 4;
        }
    }
    for (i = 0; i < 0x9F; i++) {
        if (i != '$' && i != '@' && i != '`') {
            scanner_class[i] |= 0x80;
        }
    }
    for (i = 0xD800; i <= 0xDFFF; i++) {
        scanner_class[i] |= 0x80;
    }
}

// 0x451700: the ISO-2022-JP decoder's state
static void scanner_jis_reset(void) {
    b137_data_00606FCE = 0;
    b137_data_00606FEA = 0;
    b137_data_00606FE6 = 0;
    b137_data_00607084 = -1;
}

// 0x453C20
static void scanner_init2(void) {}

// 0x451540: the scanner, for the plug-in's life (preprocessor_init)
void scanner_init(void) {
    int i;

    b137_func_00452690(NULL, 0);
    scanner_state.decoder = scanner_defaultdecoder = new ScanDecoderPlain;
    memset(scanner_hexval, -1, sizeof(scanner_hexval));
    for (i = '0'; i <= '9'; i++) {
        scanner_hexval[i] = i - '0';
    }
    scanner_hexval['A'] = 10;
    scanner_hexval['a'] = 10;
    scanner_hexval['B'] = 11;
    scanner_hexval['b'] = 11;
    scanner_hexval['C'] = 12;
    scanner_hexval['c'] = 12;
    scanner_hexval['D'] = 13;
    scanner_hexval['d'] = 13;
    scanner_hexval['E'] = 14;
    scanner_hexval['e'] = 14;
    scanner_hexval['F'] = 15;
    scanner_hexval['f'] = 15;
    for (i = 0; i < 0x100; i++) {
        scanner_mbclass[i] = 0;
        if (i >= 0xA1 && i <= 0xFE) {
            scanner_mbclass[i] |= 1;
        }
        if (i >= 0xA1 && i <= 0xFE) {
            scanner_mbclass[i] |= 2;
        }
        if (i == 0x8E) {
            scanner_mbclass[i] |= 0x10;
        }
        if ((i >= 0x81 && i <= 0x9F) || (i >= 0xE0 && i <= 0xEF)) {
            scanner_mbclass[i] |= 4;
        }
        if ((i >= 0x40 && i <= 0x7E) || (i >= 0x80 && i <= 0xFC)) {
            scanner_mbclass[i] |= 8;
        }
        if (i >= 0xA1 && i <= 0xDF) {
            scanner_mbclass[i] |= 0x20;
        }
    }
    scanner_tables();
    memset(scanner_commentchars, 0, 0x100);
    scanner_word_68B4 = NULL;
    scanner_jis_reset();
    scanner_init2();
}

// 0x452C40: the next token, through the decoder's scanner
short scanner_scan(PrepToken* tok) {
    return ((short (*)(PrepToken*))scanner_state.scanfn[2])(tok);
}

// 0x453A30: a scanner position (NULL: the current one) as a stream position
void scanner_getpos(ScanPos* pos, TStreamPos* out) {
    if (!pos) {
        pos = &scanner_state.pos;
    }
    out->tokenfile = (struct CPrepFileInfo*)scanner_state.file;
    out->tokenoffset = pos->p - scanner_state.start;
    out->tokenline = pos->line;
}

// 0x453C40: past the line continuations at p (the decoder's characters)
static void scanner_skipcont(const char* p, const char* end, const char** out) {
    const char* q;
    const char* r;
    UInt32 c;

    for (;;) {
        c = ((ScanGetFunc)scanner_state.scanfn[0])(p, end, &q);
        if (c == '\\') {
            c = ((ScanGetFunc)scanner_state.scanfn[0])(q, end, &r);
            if (c == '\r' || c == '\n') {
                p = r;
                if (c == '\r' && ((ScanGetFunc)scanner_state.scanfn[0])(p, end, &q) == '\n') {
                    p = q;
                }
                scanner_newline(p);
                continue;
            }
        }
        break;
    }
    *out = p;
}

// 0x453CC0: after a rescan, the line of the position from the line table
static void scanner_updateline(void) {
    if (scanner_state.pos.p < scanner_state.pos.hi) {
        scanner_state.pos.line =
            sourcetext_lineof(scanner_state.file, scanner_state.pos.p - scanner_state.start);
        scanner_state.pos.hi =
            sourcetext_linestart(scanner_state.file, scanner_state.pos.line) + scanner_state.start;
    }
}

// 0x453D10: the rest of an identifier (c: its first character; universal character names kept
// as such in its text)
static void scanner_ident(const char** pp, const char* end, const char** pq, UInt32* pc) {
    const char* p;
    UInt32 c;
    const char* prev;
    const char* q;

    p = *pp;
    c = *pc;
    prev = scanner_state.mark.p;
    if (c < 0x10000 && (scanner_class[c] & 0xC) == 4 && copts.pedantic) {
        scanner_class[c] |= 8;
        scanner_warning(prev, p, scanner_state.mark.line, 0x16C);
    }
    for (;;) {
        if (c >= 0x10000 || (scanner_class[c] & 0xA) == 2) {
            if (c < 0x10000) {
                scanner_class[c] |= 8;
            }
            if (copts.ANSIstrict) {
                scanner_error(prev, p, scanner_state.pos.line, 0x16D);
            } else if (copts.pedantic) {
                scanner_warning(prev, p, scanner_state.pos.line, 0x16D);
            }
        }
        if (c < 0x80) {
            scanner_buf.reserve(1);
            scanner_buf.put(c);
        } else if (c >= 0x10000 || c >= 0x100 || !(scanner_class[c] & 0x80)) {
            scanner_buf.putucn(c);
        } else {
            scanner_buf.reserve(1);
            scanner_buf.put(c);
        }
        c = ((ScanGetcFunc)scanner_state.scanfn[1])(p, end, &q, 0);
        if (c >= 0x10000 || (scanner_class[c] & 0x11)) {
            prev = p;
            p = q;
            continue;
        }
        break;
    }
    *pp = p;
    *pq = q;
    *pc = c;
}

// 0x454030: the rest of a narrow string or character literal (its source text kept, but a
// trigraph's character)
static void scanner_narrow(UInt32 quote, const char** pp, const char* end) {
    Boolean warned;
    const char* p;
    const char* q;
    UInt32 c;

    warned = FALSE;
    p = *pp;
    for (;;) {
        scanner_skipcont(p, end, &p);
        if (scanner_state.unkD == 1 && scanner_state.multibyte) {
            q = p;
            SCAN_DECODER()->v2(&q, (void*)end);
            scanner_buf.append(p, q - p);
            p = q;
            scanner_skipcont(q, end, &p);
        }
        c = ((ScanGetcFunc)scanner_state.scanfn[1])(p, end, &q, 1);
        if (c == quote) {
            p = q;
            break;
        }
        if (c == '\n' && quote == '"' && !copts.ANSIstrict) {
            if (!warned) {
                scanner_warning(scanner_state.mark.p, p, scanner_state.mark.line, 0x15E);
                warned = TRUE;
            }
        } else if (c == 0 || c == '\n') {
            scanner_error(scanner_state.mark.p, scanner_state.pos.p, scanner_state.mark.line, 0xD);
            break;
        }
        if (c == '\\') {
            if (copts.trigraphs &&
                q - p >= 3 &&
                p[0] == '?' &&
                p[1] == '?' &&
                c != '?' &&
                c < 0x80) {
                scanner_buf.reserve(1);
                scanner_buf.put(c);
            } else {
                scanner_buf.append(p, q - p);
            }
            p = q;
            c = ((ScanGetcFunc)scanner_state.scanfn[1])(p, end, &q, 1);
        }
        if (copts.trigraphs && q - p >= 3 && p[0] == '?' && p[1] == '?' && c != '?' && c < 0x80) {
            scanner_buf.reserve(1);
            scanner_buf.put(c);
        } else {
            scanner_buf.append(p, q - p);
        }
        p = q;
    }
    *pp = p;
}

// 0x4542B0: the rest of a wide string or character literal (its characters, those past a byte as
// universal character names)
static void scanner_wide(UInt32 quote, const char** pp, const char* end) {
    Boolean warned;
    const char* p;
    const char* q;
    UInt32 c;

    warned = FALSE;
    p = *pp;
    for (;;) {
        c = ((ScanGetcFunc)scanner_state.scanfn[1])(p, end, &q, 1);
        if (c == quote) {
            break;
        }
        if (c == '\n' && quote == '"' && !copts.ANSIstrict) {
            if (!warned) {
                scanner_warning(scanner_state.mark.p, p, scanner_state.mark.line, 0x15E);
                warned = TRUE;
            }
        } else if (c == 0 || c == '\n') {
            scanner_error(scanner_state.mark.p, scanner_state.pos.p, scanner_state.mark.line, 0xD);
            break;
        }
        if (c == '\\') {
            scanner_buf.reserve(1);
            scanner_buf.put('\\');
            c = ((ScanGetcFunc)scanner_state.scanfn[1])(q, end, &q, 1);
        }
        p = q;
        if (c < 0x100) {
            if (c == 1) {
                scanner_buf.append("\\x01", 4);
            } else {
                scanner_buf.reserve(1);
                scanner_buf.put(c);
            }
        } else {
            scanner_buf.putucn(c);
        }
    }
    *pp = q;
}

// 0x452B40: a string literal's prefix (L, _L16, __L32)
static short scanner_string_prefix(const char* s) {
    if ((s[0] == 'l' || s[0] == 'L') && !s[1]) {
        return PREPTK_STRING16;
    }
    if (s[0] == '_' && s[1] == '_' && s[2] == 'L' && s[3] == '1' && s[4] == '6' && !s[5]) {
        return PREPTK_STRING16;
    }
    if (s[0] == '_' && s[1] == '_' && s[2] == 'L' && s[3] == '3' && s[4] == '2' && !s[5]) {
        return PREPTK_STRING32;
    }
    return 0;
}

// 0x452BC0: a character literal's prefix
static short scanner_char_prefix(const char* s) {
    if ((s[0] == 'l' || s[0] == 'L') && !s[1]) {
        return PREPTK_CHAR16;
    }
    if (s[0] == '_' && s[1] == '_' && s[2] == 'L' && s[3] == '1' && s[4] == '6' && !s[5]) {
        return PREPTK_CHAR16;
    }
    if (s[0] == '_' && s[1] == '_' && s[2] == 'L' && s[3] == '3' && s[4] == '2' && !s[5]) {
        return PREPTK_CHAR32;
    }
    return 0;
}

// the plain decoder's routines (scanfn): one byte is one character
// 0x4568A0: the character at p
UInt32 scanner_plain_get(const char* p, const char* end, const char** next) {
    if (p >= end) {
        *next = end;
        return 0;
    }
    *next = p + 1;
    return (unsigned char)*p;
}

// 0x4583A0: a line continuation's end of line after the backslash at *pp
static Boolean scanner_plain_skipnl(const char** pp, const char* end) {
    const char* q;
    UInt32 c;

    c = scanner_plain_get(*pp, end, &q);
    if (c != '\r' && c != '\n') {
        return FALSE;
    }
    *pp = q;
    if (c == '\r' && scanner_plain_get(*pp, end, &q) == '\n') {
        *pp = q;
    }
    scanner_newline(*pp);
    return TRUE;
}

extern "C++" { // the templates (the file is extern "C")

// a hex digit's value, -1 for none (a wide decoder's characters past the table are none)
static inline int scanner_hexvalof(UInt32 c) {
    return c < 0x100 ? scanner_hexval[c] : -1;
}

// the same for the other decoders (b137 0x459F30 ..: an instance for each)
template <ScanGetFunc GET> static Boolean scanner_skipnl_t(const char** pp, const char* end) {
    const char* q;
    UInt32 c;

    c = GET(*pp, end, &q);
    if (c != '\r' && c != '\n') {
        return FALSE;
    }
    *pp = q;
    if (c == '\r' && GET(*pp, end, &q) == '\n') {
        *pp = q;
    }
    scanner_newline(*pp);
    return TRUE;
}

#define SCAN_SKIPNL(pp, end) \
    (GET == scanner_plain_get ? scanner_plain_skipnl(pp, end) : scanner_skipnl_t<GET>(pp, end))

// 0x4564A0: the logical character at p: ends of lines as '\n', line continuations skipped,
// trigraphs and universal character names translated (not in a literal: instring)
template <ScanGetFunc GET>
static UInt32 scanner_getc_t(const char* p, const char* end, const char** next, Boolean instring) {
    UInt32 c;
    UInt32 d;
    const char* q;
    const char* r;
    const char* s;
    int n;
    int h;

top:
    if (scanner_state.multibyte) {
        SCAN_DECODER()->v2(&p, (void*)end);
        if (scanner_state.pos.atlinestart > 1) {
            c = SCAN_DECODER()->decode(
                (const unsigned char*)p, (const unsigned char*)end, (const unsigned char**)&p
            );
            if (c >= 0x80) {
                *next = p;
                return c;
            }
            goto have;
        }
    }
    c = GET(p, end, &p);
have:
    if (c == '\r' || c == '\n') {
        if (c == '\r' && GET(p, end, &q) == '\n') {
            p = q;
        }
        scanner_newline(p);
        *next = p;
        return '\n';
    }
    if (c == '\\') {
        d = GET(p, end, &q);
        if (d == '\r' || d == '\n') {
            p = q;
            if (d == '\r' && GET(p, end, &q) == '\n') {
                p = q;
            }
            scanner_newline(p);
            goto top;
        }
        if (instring) {
            *next = p;
            return '\\';
        }
        if (d == 'u') {
            n = 4;
        } else if (d == 'U') {
            n = 8;
        } else {
            *next = p;
            return '\\';
        }
        s = p;
        p = q;
        c = 0;
        while (n) {
            h = scanner_hexvalof(GET(p, end, &p));
            if (h < 0) {
                break;
            }
            c = (c << 4) | h;
            n--;
        }
        if (n) {
            scanner_error(q - 1, p - 1, scanner_state.pos.line, 0x161);
            p = s;
            c = '\\';
        } else if (c < 0x10000 && (scanner_class[c] & 0x80) && copts.ANSIstrict) {
            scanner_error(s - 1, p - 1, scanner_state.pos.line, 0x15B, c);
        }
        *next = p;
        return c;
    }
    if (c == '?' && copts.trigraphs && GET(p, end, &r) == '?') {
        switch (GET(r, end, &q)) {
            case '=':
                c = '#';
                p = q;
                break;
            case '/':
                c = '\\';
                p = q;
                goto have;
            case '\'':
                c = '^';
                p = q;
                break;
            case '(':
                c = '[';
                p = q;
                break;
            case ')':
                c = ']';
                p = q;
                break;
            case '!':
                c = '|';
                p = q;
                break;
            case '<':
                c = '{';
                p = q;
                break;
            case '>':
                c = '}';
                p = q;
                break;
            case '-':
                c = '~';
                p = q;
                break;
        }
    } else if (GET == scanner_plain_get && c >= 0x80) {
        c = SCAN_DECODER()->decode(
            (const unsigned char*)p - 1, (const unsigned char*)end, (const unsigned char**)&p
        );
    } else if ((GET == scanner_utf16le_get || GET == scanner_utf16be_get) &&
               !instring &&
               c >= 0xD800 &&
               c <= 0xDBFF) {
        // b137 (0x456170): a surrogate pair outside a literal is one character (a literal keeps
        // its two units); a unit of UTF-32 is always one
        c = SCAN_DECODER()->decode(
            (const unsigned char*)p - 2, (const unsigned char*)end, (const unsigned char**)&p
        );
    }
    *next = p;
    return c;
}

#define SCAN_GETC(p, q, instring) scanner_getc_t<GET>(p, end, &q, instring)
// a one-character token, unless the character starts a line comment (an assembler's)
#define SCAN_PUNC(t) \
    do { \
        if (scanner_commentchars[t]) { \
            goto linecomment; \
        } \
        scanner_state.pos.p = p; \
        tok->type = t; \
        goto single; \
    } while (0)
#define SCAN_TOKEN(t, s, n) \
    do { \
        p = q; \
        scanner_state.pos.p = p; \
        tok->type = t; \
        tok->text = s; \
        tok->length = n; \
        goto done; \
    } while (0)
#define SCAN_TEXT(t) \
    do { \
        scanner_state.pos.p = p; \
        tok->type = t; \
        scanner_buf.terminate(); \
        tok->text = scanner_buf.text(); \
        tok->length = scanner_buf.len(); \
        goto done; \
    } while (0)

// 0x45F2A0: the next token, every character through getc (the plain scan's fallback)
template <ScanGetFunc GET> static short scanner_scanslow_t(PrepToken* tok) {
    const char* p;
    const char* q;
    const char* r;
    const char* end;
    const char* s;
    UInt32 c;
    UInt32 d;
    UInt32 prev;
    UInt32 quote;
    UInt8 save;

    p = scanner_state.pos.p;
    end = scanner_state.end;
    tok->text = NULL;
    for (;;) {
        while (p < end) {
            c = GET(p, end, &q);
            if (c == '\t' || c == 11 || c == 12 || c == 26 || c == ' ') {
                p = q;
                scanner_state.pos.space = 1;
                continue;
            }
            if (c == '\\') {
                c = GET(q, end, &r);
                if (c == '\r' || c == '\n') {
                    p = r;
                    if (c == '\r' && GET(p, end, &q) == '\n') {
                        p = q;
                    }
                    scanner_newline(p);
                    continue;
                }
            }
            break;
        }
        scanner_state.pos.p = p;
        scanner_state.mark = scanner_state.pos;
        scanner_getpos(&scanner_state.mark, &tok->pos);
        tok->space = scanner_state.pos.space;
        tok->linestart = scanner_state.pos.linestart;
        scanner_state.pos.space = 0;
        scanner_state.pos.linestart = 0;
        scanner_buf.setlength(0);
        s = p;
        c = SCAN_GETC(p, p, 0);
        if (!c) {
            SCAN_PUNC(0);
        }
        if (in_assembler && c < 0x10000) {
            if (scanner_class[c] & 1) {
                goto ident;
            }
            if (scanner_class[c] & 0x10) {
                goto number;
            }
            if (scanner_commentchars[c]) {
                goto nextc;
            }
        }
dispatch:
        switch (c) {
            case 0:
                SCAN_PUNC(0);
            case '\\':
                SCAN_PUNC('\\');
            case '\n':
            case '\r':
                scanner_newline(p);
                scanner_state.pos.p = p;
                tok->type = PREPTK_EOL;
                tok->text = "\n";
                tok->length = 1;
                goto done;
            case '?':
                SCAN_PUNC(c);
            case '(':
            case ')':
            case ',':
            case ';':
            case '[':
            case ']':
            case '{':
            case '}':
            case '~':
                SCAN_PUNC(c);
            case ':':
                c = SCAN_GETC(p, q, 0);
                if (copts.cplusplus && c == ':') {
                    SCAN_TOKEN(0x181, "::", 2);
                }
                if (c == '>' && (copts.cplusplus || copts.c9x)) {
                    SCAN_TOKEN(']', ":>", 2);
                }
                SCAN_PUNC(':');
            case '<':
                if (scanner_class['<'] & 0x20) {
                    goto header;
                }
                c = SCAN_GETC(p, q, 0);
                if (c == '=') {
                    SCAN_TOKEN(0x177, "<=", 2);
                }
                if (c == '<') {
                    if (SCAN_GETC(q, r, 0) == '=') {
                        q = r;
                        SCAN_TOKEN(0x16E, "<<=", 3);
                    }
                    SCAN_TOKEN(0x179, "<<", 2);
                }
                if (c == '%' && (copts.cplusplus || copts.c9x)) {
                    SCAN_TOKEN('{', "<%", 2);
                }
                if (c == ':' && (copts.cplusplus || copts.c9x)) {
                    SCAN_TOKEN('[', "<:", 2);
                }
                SCAN_PUNC('<');
            case '>':
                c = SCAN_GETC(p, q, 0);
                if (c == '=') {
                    SCAN_TOKEN(0x178, ">=", 2);
                }
                if (c == '>') {
                    if (SCAN_GETC(q, r, 0) == '=') {
                        q = r;
                        SCAN_TOKEN(0x16F, ">>=", 3);
                    }
                    SCAN_TOKEN(0x17A, ">>", 2);
                }
                SCAN_PUNC('>');
            case '%':
                c = SCAN_GETC(p, q, 0);
                if (c == '=') {
                    SCAN_TOKEN(0x16B, "%=", 2);
                }
                if (c == ':' && (copts.cplusplus || copts.c9x)) {
                    p = q;
                    if (SCAN_GETC(p, q, 0) == '%' && SCAN_GETC(q, r, 0) == ':') {
                        q = r;
                        SCAN_TOKEN(PREPTK_PASTE, "%:%:", 4);
                    }
                    scanner_state.pos.p = p;
                    tok->type = '#';
                    tok->text = "%:";
                    tok->length = 2;
                    goto done;
                }
                if (c == '>' && (copts.cplusplus || copts.c9x)) {
                    SCAN_TOKEN('}', "%>", 2);
                }
                SCAN_PUNC('%');
            case '.':
                c = SCAN_GETC(p, q, 0);
                if (c == '.') {
                    if (SCAN_GETC(q, r, 0) == '.') {
                        q = r;
                        SCAN_TOKEN(0x17E, "...", 3);
                    }
                } else if (copts.cplusplus && c == '*') {
                    SCAN_TOKEN(0x17F, ".*", 2);
                } else if (c < 0x10000 && (scanner_class[c] & 0x10)) {
                    c = '.';
                    goto number;
                }
                SCAN_PUNC('.');
            case '+':
                c = SCAN_GETC(p, q, 0);
                if (c == '+') {
                    SCAN_TOKEN(0x17B, "++", 2);
                }
                if (c == '=') {
                    SCAN_TOKEN(0x16C, "+=", 2);
                }
                SCAN_PUNC('+');
            case '-':
                c = SCAN_GETC(p, q, 0);
                if (c == '>') {
                    c = SCAN_GETC(q, r, 0);
                    if (copts.cplusplus && c == '*') {
                        q = r;
                        SCAN_TOKEN(0x180, "->*", 3);
                    }
                    SCAN_TOKEN(0x17D, "->", 2);
                }
                if (c == '-') {
                    SCAN_TOKEN(0x17C, "--", 2);
                }
                if (c == '=') {
                    SCAN_TOKEN(0x16D, "-=", 2);
                }
                SCAN_PUNC('-');
            case '*':
                c = SCAN_GETC(p, q, 0);
                if (c == '=') {
                    SCAN_TOKEN(0x169, "*=", 2);
                }
                SCAN_PUNC('*');
            case '#':
                c = SCAN_GETC(p, q, 0);
                if (c == '#') {
                    SCAN_TOKEN(PREPTK_PASTE, "##", 2);
                }
                SCAN_PUNC('#');
            case '/':
                scanner_cbuf.setlength(0);
                c = SCAN_GETC(p, q, 0);
                if (c == '/') {
                    if (copts.cplusplus || copts.c9x || !copts.ANSIstrict) {
                        goto nextc;
                    }
                } else if (c == '*') {
                    goto blockcomment;
                } else if (c == '=') {
                    SCAN_TOKEN(0x16A, "/=", 2);
                }
                SCAN_PUNC('/');
            case '=':
                c = SCAN_GETC(p, q, 0);
                if (c == '=') {
                    SCAN_TOKEN(0x175, "==", 2);
                }
                SCAN_PUNC('=');
            case '^':
                c = SCAN_GETC(p, q, 0);
                if (c == '=') {
                    SCAN_TOKEN(0x171, "^=", 2);
                }
                SCAN_PUNC('^');
            case '&':
                c = SCAN_GETC(p, q, 0);
                if (c == '&') {
                    SCAN_TOKEN(0x174, "&&", 2);
                }
                if (c == '=') {
                    SCAN_TOKEN(0x170, "&=", 2);
                }
                SCAN_PUNC('&');
            case '|':
                c = SCAN_GETC(p, q, 0);
                if (c == '|') {
                    SCAN_TOKEN(0x173, "||", 2);
                }
                if (c == '=') {
                    SCAN_TOKEN(0x172, "|=", 2);
                }
                SCAN_PUNC('|');
            case '!':
                c = SCAN_GETC(p, q, 0);
                if (c == '=') {
                    SCAN_TOKEN(0x176, "!=", 2);
                }
                SCAN_PUNC('!');
            case '"':
                if (scanner_class['"'] & 0x20) {
                    goto header;
                }
            case '\'':
                tok->type = c == '\'' ? PREPTK_CHAR : PREPTK_STRING;
                goto literal;
            case '@':
                if (in_assembler) {
                    save = scanner_class['@'];
                    scanner_class['@'] |= 1;
                    scanner_ident(&p, end, &q, &c);
                    scanner_class['@'] = save;
                    SCAN_TEXT(PREPTK_IDENTIFIER);
                }
                SCAN_PUNC('@');
            case '0':
            case '1':
            case '2':
            case '3':
            case '4':
            case '5':
            case '6':
            case '7':
            case '8':
            case '9':
                goto number;
            default:
                if (c >= 0x10000 || (scanner_class[c] & 1)) {
                    goto ident;
                }
                if (scanner_class[c] & 0x10) {
                    goto number;
                }
                if (c >= 0x100) {
                    SCAN_PUNC(PREPTK_ILLEGAL);
                }
                SCAN_PUNC(c);
        }

ident:
        scanner_ident(&p, end, &q, &c);
        scanner_buf.terminate();
        if (c == '\'') {
            if ((tok->type = scanner_char_prefix(scanner_buf.text()))) {
                p = q;
                scanner_buf.setlength(0);
                goto literal;
            }
        } else if (c == '"') {
            if ((tok->type = scanner_string_prefix(scanner_buf.text()))) {
                p = q;
                scanner_buf.setlength(0);
                goto literal;
            }
        }
        SCAN_TEXT(PREPTK_IDENTIFIER);

literal:
        // a narrow literal keeps its source text, which only a decoder of bytes has (b137's UTF-16
        // and UTF-32 scans, 0x464800 .., read every literal's characters)
        if (GET == scanner_plain_get && (tok->type == PREPTK_STRING || tok->type == PREPTK_CHAR)) {
            scanner_narrow(c, &p, end);
        } else {
            scanner_wide(c, &p, end);
        }
        SCAN_TEXT(tok->type);

number:
        prev = c;
        scanner_buf.reserve(1);
        scanner_buf.put(c);
        c = SCAN_GETC(p, q, 0);
        while (c < 0x80 &&
               ((scanner_class[c] & 0x11) ||
                ((c == '+' || c == '-') &&
                 (prev == 'E' || prev == 'e' || prev == 'P' || prev == 'p')) ||
                c == '.')) {
            p = q;
            prev = c;
            scanner_buf.reserve(1);
            scanner_buf.put(c);
            c = SCAN_GETC(p, q, 0);
        }
        if (in_assembler &&
            scanner_buf.len() == 1 &&
            !(prev >= '0' && prev <= '9') &&
            prev < 0x10000 &&
            (scanner_class[prev] & 0x10)) {
            c = prev;
            goto dispatch;
        }
        SCAN_TEXT(PREPTK_NUMBER);

header:
        quote = c == '<' ? '>' : '"';
        for (;;) {
            if (p < end) {
                c = SCAN_GETC(p, q, 1);
            } else {
                c = 0;
            }
            if (c == quote) {
                break;
            }
            if (c == 0 || c == '\r' || c == '\n') {
                scanner_error(
                    scanner_state.mark.p, scanner_state.pos.p, scanner_state.mark.line, 0xD
                );
                break;
            }
            p = q;
            scanner_buf.reserve(1);
            scanner_buf.put(c);
        }
        p = q;
        SCAN_TEXT(quote == '>' ? PREPTK_HEADER_A : PREPTK_HEADER_Q);

linecomment:
        for (;;) {
            if (copts.keepcomments) {
                scanner_buf.append(s, p - s);
                s = p;
            }
nextc:
            c = SCAN_GETC(p, q, 1);
            if (c == '\r' || c == '\n' || c == 0) {
                break;
            }
            p = q;
            if (c == '\\' && SCAN_SKIPNL(&p, end)) {
                goto nextc;
            }
        }
        scanner_state.pos.space = 1;
        if (!copts.keepcomments) {
            scanner_state.pos.p = p;
            continue;
        }
        SCAN_TEXT(PREPTK_COMMENT);

blockcomment:
        p = q;
        prev = 0;
        for (;;) {
            c = GET(p, end, &p);
            if (c == '/' && prev == '*') {
                break;
            }
            if (c == 0) {
                scanner_error(
                    scanner_state.mark.p, scanner_state.mark.p + 2, scanner_state.mark.line, 0x14C
                );
                break;
            }
            if (c == '\r' || c == '\n') {
                if (c == '\r' && GET(p, end, &q) == '\n') {
                    p = q;
                }
                scanner_newline(p);
                c = '\n';
            } else if (c == '\\' && SCAN_SKIPNL(&p, end)) {
                continue;
            }
            prev = c;
            if (copts.keepcomments) {
                scanner_buf.append(s, p - s);
                s = p;
            }
        }
        scanner_state.pos.space = 1;
        if (!copts.keepcomments) {
            scanner_state.pos.p = p;
            scanner_state.pos.linestart = tok->linestart;
            continue;
        }
        if (c == '/') {
            scanner_buf.reserve(1);
            scanner_buf.put('/');
        }
        SCAN_TEXT(PREPTK_COMMENT);
    }

done:
    scanner_updateline();
    tok->srclength = scanner_state.pos.p - scanner_state.mark.p;
    return tok->type;

single:
    scanner_updateline();
    scanner_char[0] = tok->type;
    tok->text = scanner_char;
    tok->length = 1;
    tok->srclength = scanner_state.pos.p - scanner_state.mark.p;
    return tok->type;
}

// 0x4556E0: the rest of the line skipped, through its literals and comments (the plain decoder's
// scanfn3); the position is left at the end of the line. FALSE at the end of the text
template <ScanGetFunc GET> static Boolean scanner_skipline_t(void) {
    const char* end;
    const char* p;
    const char* start;
    UInt32 c;
    PrepToken tok;
    const char* q;
    const char* r;

    end = scanner_state.end;
    p = scanner_state.pos.p;
    for (;;) {
        c = scanner_getc_t<GET>(p, end, &q, 0);
        if (c == '\n') {
            scanner_state.pos.p = p;
            return TRUE;
        }
        if (!c) {
            scanner_state.pos.p = p;
            return FALSE;
        }
        if (c == '"' || c == '\'') {
            scanner_state.pos.p = p;
            if (scanner_scanslow_t<GET>(&tok)) {
                p = scanner_state.pos.p;
            } else {
                p = q;
            }
            continue;
        }
        if (c == '/' && scanner_getc_t<GET>(q, end, &r, 0) == '/') {
            p = r;
            for (;;) {
                c = scanner_getc_t<GET>(p, end, &q, 1);
                if (c == '\n' || !c) {
                    break;
                }
                p = q;
            }
            continue;
        }
        if (c == '/' && scanner_getc_t<GET>(q, end, &r, 0) == '*') {
            p = r;
            start = p;
            for (;;) {
                c = scanner_getc_t<GET>(p, end, &q, 1);
                if (c == '*' && scanner_getc_t<GET>(q, end, &r, 0) == '/') {
                    p = r;
                    break;
                }
                if (!c) {
                    scanner_error(start, start + 2, scanner_state.pos.line, 0x14C);
                    return FALSE;
                }
                p = q;
            }
            continue;
        }
        p = q;
    }
}

// 0x4568D0: the next token (the plain scan; TEMPORARY: always the slow scan, which it falls back to)
template <ScanGetFunc GET> static short scanner_scan_t(PrepToken* tok) {
    return scanner_scanslow_t<GET>(tok);
}

} // extern "C++"

// the plain decoder's routines: the templates over one byte, one character
UInt32 scanner_plain_getc(const char* p, const char* end, const char** next, Boolean instring) {
    return scanner_getc_t<scanner_plain_get>(p, end, next, instring);
}

short scanner_plain_scanslow(PrepToken* tok) {
    return scanner_scanslow_t<scanner_plain_get>(tok);
}

Boolean scanner_plain_skipline(void) {
    return scanner_skipline_t<scanner_plain_get>();
}

short scanner_plain_scan(PrepToken* tok) {
    return scanner_scan_t<scanner_plain_get>(tok);
}

// the UTF-16 and UTF-32 decoders' get (b137 0x456870, 0x456840, 0x456820, 0x4567F0): one code
// unit, swapped for big-endian text (surrogates are left to decode)
static UInt32 scanner_unit16(const char* p, Boolean big) {
    const unsigned char* u = (const unsigned char*)p;
    return big ? (u[0] << 8) | u[1] : u[0] | (u[1] << 8);
}

static UInt32 scanner_unit32(const char* p, Boolean big) {
    const unsigned char* u = (const unsigned char*)p;
    return big ? ((UInt32)u[0] << 24) | (u[1] << 16) | (u[2] << 8) | u[3]
               : u[0] | (u[1] << 8) | (u[2] << 16) | ((UInt32)u[3] << 24);
}

#define SCAN_UNIT_GET(name, size, unit, big) \
    UInt32 name(const char* p, const char* end, const char** next) { \
        if (p >= end) { \
            *next = end; \
            return 0; \
        } \
        *next = p + size; \
        return unit(p, big); \
    }
SCAN_UNIT_GET(scanner_utf16le_get, 2, scanner_unit16, FALSE)
SCAN_UNIT_GET(scanner_utf16be_get, 2, scanner_unit16, TRUE)
SCAN_UNIT_GET(scanner_utf32le_get, 4, scanner_unit32, FALSE)
SCAN_UNIT_GET(scanner_utf32be_get, 4, scanner_unit32, TRUE)

// the UTF-16 decoders' decode (0x454970, 0x454A70): a surrogate pair is one character; a code
// unit cut off by the end is 0xFFFF
static UInt32 scanner_utf16_decode(
    const unsigned char* p, const unsigned char* end, const unsigned char** next, Boolean big
) {
    UInt32 c;
    UInt32 d;

    c = 0;
    if (p + 2 > end) {
        if (end != p) {
            p = end;
            c = 0xFFFF;
        }
    } else {
        c = scanner_unit16((const char*)p, big);
        if (c >= 0xD800 && c <= 0xDBFF && p + 4 <= end) {
            d = scanner_unit16((const char*)p + 2, big);
            if (d >= 0xDC00 && d <= 0xDFFF) {
                c = (c << 10) + d - 0x35FDC00;
                p += 2;
            }
        }
        p += 2;
    }
    *next = p;
    return c;
}

// the UTF-32 decoders' decode (0x454B90, 0x454C40)
static UInt32 scanner_utf32_decode(
    const unsigned char* p, const unsigned char* end, const unsigned char** next, Boolean big
) {
    UInt32 c;

    c = 0;
    if (p + 4 > end) {
        if (end != p) {
            p = end;
            c = 0xFFFF;
        }
    } else {
        c = scanner_unit32((const char*)p, big);
        p += 4;
    }
    *next = p;
    return c;
}

// UTF-8 (vtable 0x5DBC32): the plain routines, a byte order mark skipped (0x4548C0) and
// characters decoded (0x4548E0)
class ScanDecoder3 : public ScanDecoder {
  public:
    virtual void init(const char** p, const char* end) {
        scanner_utf8_bom(p, end);
    }
    virtual UInt32 decode(
        const unsigned char* p, const unsigned char* end, const unsigned char** next
    ) {
        return b137_func_00450C80(p, end, next, 1);
    }
};

// UTF-16 and UTF-32, little- and big-endian (vtables 0x5DBBFE, 0x5DBBCA, 0x5DBB96, 0x5DBB62):
// the scanner routines over code units of 2 or 4 bytes
#define SCAN_UNIT_DECODER(cls, size, get, bom, dec, big) \
    class cls : public ScanDecoder { \
      public: \
        virtual void init(const char** p, const char* end) { \
            bom(p, end); \
        } \
        virtual SInt32 v4() { \
            return size; \
        } \
        virtual void* scanfn0() { \
            return (void*)get; \
        } \
        virtual void* scanfn1() { \
            ScanGetcFunc f = scanner_getc_t<get>; \
            return (void*)f; \
        } \
        virtual void* scanfn2() { \
            short (*f)(PrepToken*) = scanner_scan_t<get>; \
            return (void*)f; \
        } \
        virtual void* scanfn3() { \
            Boolean (*f)(void) = scanner_skipline_t<get>; \
            return (void*)f; \
        } \
        virtual UInt32 decode( \
            const unsigned char* p, const unsigned char* end, const unsigned char** next \
        ) { \
            return dec(p, end, next, big); \
        } \
    };
SCAN_UNIT_DECODER(
    ScanDecoder5, 2, scanner_utf16le_get, scanner_utf16_le, scanner_utf16_decode, FALSE
)
SCAN_UNIT_DECODER(
    ScanDecoder6, 2, scanner_utf16be_get, scanner_utf16_le, scanner_utf16_decode, TRUE
)
SCAN_UNIT_DECODER(
    ScanDecoder8, 4, scanner_utf32le_get, scanner_utf32_le, scanner_utf32_decode, FALSE
)
SCAN_UNIT_DECODER(
    ScanDecoder9, 4, scanner_utf32be_get, scanner_utf32_le, scanner_utf32_decode, TRUE
)

// 0x451D20: the decoder for an encoding (0: from the text itself)
void scanner_init_decoder(UInt8 encoding) {
    const char* p;
    const char* end;

    p = scanner_state.pos.p;
    end = scanner_state.end;
    if (encoding >= 13) {
        preprocessor_assert(1, NULL, "CPrepScanner.cpp", "scanner_init_decoder", 4210);
    }
    if (!encoding) {
        encoding = scanner_detect_encoding(p, end, copts.multibyteaware);
    }
    scanner_state.encoding = encoding;
    if ((ScanDecoderPlain*)scanner_state.decoder != scanner_defaultdecoder) {
        delete (ScanDecoderPlain*)scanner_state.decoder;
    }
    switch (encoding) {
        case 2:
            scanner_state.decoder = new ScanDecoderPlain;
            break;
        case 3:
            scanner_state.decoder = new ScanDecoder3;
            break;
        case 4:
            if (scanner_utf16_le(&p, end)) {
                scanner_state.decoder = new ScanDecoder5;
            } else {
                scanner_state.decoder = new ScanDecoder6;
            }
            break;
        case 5:
            scanner_state.decoder = new ScanDecoder5;
            break;
        case 6:
            scanner_state.decoder = new ScanDecoder6;
            break;
        case 7:
            if (scanner_utf32_le(&p, end)) {
                scanner_state.decoder = new ScanDecoder8;
            } else {
                scanner_state.decoder = new ScanDecoder9;
            }
            break;
        case 8:
            scanner_state.decoder = new ScanDecoder8;
            break;
        case 9:
            scanner_state.decoder = new ScanDecoder9;
            break;
        case 1:
        case 10:
        case 11:
        case 12:
            scanner_state.decoder = b137_func_00452070(encoding);
            break;
        default:
            preprocessor_assert(1, NULL, "CPrepScanner.cpp", "scanner_init_decoder", 4267);
            break;
    }
    if (!scanner_state.decoder) {
        scanner_state.decoder = new ScanDecoderPlain;
    }
    scanner_state.scanfn[0] = SCAN_DECODER()->scanfn0();
    scanner_state.scanfn[1] = SCAN_DECODER()->scanfn1();
    scanner_state.scanfn[2] = SCAN_DECODER()->scanfn2();
    scanner_state.scanfn[3] = SCAN_DECODER()->scanfn3();
    scanner_state.unkD = SCAN_DECODER()->v4();
    scanner_state.multibyte = SCAN_DECODER()->ismultibyte();
    SCAN_DECODER()->init(&p, scanner_state.end);
    scanner_state.pos.p = p;
}

// 0x452A00: the token's text is the one its type always has (a macro need not keep it)
Boolean scanner_tokenhasfixedtext(PrepToken* tok) {
    char* text;

    if (tok->type < 0) {
        switch (tok->type) {
            case -20:
            case -19:
            case PREPTK_PASTE:
            case PREPTK_EOL:
                return TRUE;
            case PREPTK_COMMENT:
            case PREPTK_HEADER_A:
            case PREPTK_HEADER_Q:
            case PREPTK_STRING32:
            case PREPTK_STRING16:
            case PREPTK_STRING:
            case PREPTK_CHAR32:
            case PREPTK_CHAR16:
            case PREPTK_CHAR:
            case PREPTK_NUMBER:
            case PREPTK_ILLEGAL:
            case PREPTK_IDENTIFIER:
                return FALSE;
            default:
                preprocessor_assert(1, NULL, "CPrepScanner.cpp", "scanner_tokenhasfixedtext", 4500);
                return FALSE;
        }
    }
    if (tok->type < 0x100) {
        return tok->text[0] == tok->type;
    }
    if (tok->type >= 0x100 && (UInt32)tok->type < scanner_punctexts.size / sizeof(char*)) {
        text = ((char**)*scanner_punctexts.data)[tok->type];
        if (!text) {
            preprocessor_assert(1, NULL, "CPrepScanner.cpp", "scanner_tokenhasfixedtext", 4514);
        }
        return !strcmp(tok->text, text);
    }
    return FALSE;
}

// 0x452870
static void scanner_copypos(ScanPos* dst, ScanPos* src) {
    memcpy(dst, src, sizeof(ScanPos));
}

// 0x454E40: the lines of the file found, to its end
static void scanner_scan_lines(Boolean unused) {
    ScanPos save;
    const char* end;
    const char* p;
    const char* q;
    UInt32 count;
    UInt32 c;

    count = sourcetext_linecount(scanner_state.file);
    end = scanner_state.end;
    scanner_copypos(&save, &scanner_state.pos);
    if (count) {
        scanner_state.pos.p = scanner_state.pos.hi =
            sourcetext_linestart(scanner_state.file, count) + scanner_state.start;
        scanner_state.pos.line = count;
    } else {
        scanner_state.pos.p = scanner_state.pos.hi = scanner_state.start;
        scanner_state.pos.line = 1;
        sourcetext_define_line(scanner_state.file, scanner_state.pos.line, 0);
    }
    for (;;) {
        c = ((ScanGetFunc)scanner_state.scanfn[0])(scanner_state.pos.p, end, &q);
        if (c == '\r' || c == '\n') {
            p = q;
            if (c == '\r' && ((ScanGetFunc)scanner_state.scanfn[0])(p, end, &q) == '\n') {
                p = q;
            }
            scanner_state.pos.p = p;
            scanner_newline(p);
        } else if (!c) {
            break;
        } else {
            scanner_state.pos.p = q;
        }
    }
    scanner_copypos(&scanner_state.pos, &save);
}

// 0x454F60: the lines of the file up to line found (the text read for its line breaks; past its
// end the lines are empty)
static void scanner_scan_to_line(UInt32 line) {
    ScanPos save;
    const char* end;
    const char* p;
    const char* q;
    UInt32 count;
    UInt32 c;

    count = sourcetext_linecount(scanner_state.file);
    if (line <= count) {
        return;
    }
    end = scanner_state.end;
    scanner_copypos(&save, &scanner_state.pos);
    if (count) {
        scanner_state.pos.p = scanner_state.pos.hi =
            sourcetext_linestart(scanner_state.file, count) + scanner_state.start;
        scanner_state.pos.line = count;
    } else {
        scanner_state.pos.p = scanner_state.pos.hi = scanner_state.start;
        scanner_state.pos.line = 1;
        sourcetext_define_line(scanner_state.file, scanner_state.pos.line, 0);
    }
    while ((UInt32)scanner_state.pos.line < line) {
        c = ((ScanGetFunc)scanner_state.scanfn[0])(scanner_state.pos.p, end, &q);
        if (c == '\r' || c == '\n') {
            p = q;
            if (c == '\r' && ((ScanGetFunc)scanner_state.scanfn[0])(p, end, &q) == '\n') {
                p = q;
            }
            scanner_state.pos.p = p;
            scanner_newline(p);
        } else if (!c) {
            break;
        } else {
            scanner_state.pos.p = q;
        }
    }
    while ((UInt32)scanner_state.pos.line < line) {
        scanner_state.pos.line++;
        sourcetext_define_line(
            scanner_state.file, scanner_state.pos.line, scanner_state.pos.hi - scanner_state.start
        );
    }
    scanner_copypos(&scanner_state.pos, &save);
}

// 0x452D70: the scanner at the start of the line
void b137_func_00452D70(SInt32 line) {
    if ((UInt32)line > sourcetext_linecount(scanner_state.file)) {
        scanner_scan_to_line(line);
    }
    scanner_state.pos.p = scanner_state.pos.hi =
        sourcetext_linestart(scanner_state.file, line) + scanner_state.start;
    scanner_state.pos.line = line;
}

// 0x452DE0
void scanner_save_state(ScanState* state) {
    memcpy(state, &scanner_state, sizeof(scanner_state));
}

// 0x452E20
void scanner_restore_state(ScanState* state) {
    memcpy(&scanner_state, state, sizeof(scanner_state));
    scanner_resume_decoder();
}

// 0x452F60: the file's line table, the whole text scanned for it (the scanner left as it was)
void scanner_getlinetable(PrepFile* file) {
    ScanState save;

    save = scanner_state;
    if (!file || !file->text) {
        preprocessor_assert(1, NULL, "CPrepScanner.cpp", "scanner_getlinetable", 4849);
    }
    scanner_set_file(file);
    scanner_scan_lines(0);
    scanner_release_decoder();
    scanner_state = save;
}

// 0x453080: the decoder starts again (its state reset)
void scanner_resume_decoder(void) {
    if (SCAN_DECODER()) {
        SCAN_DECODER()->reset();
    }
}

// 0x453C00: unkE set, its old value returned
UInt8 scanner_set_unkE(UInt8 value) {
    UInt8 old = scanner_state.unkE;

    scanner_state.unkE = value;
    return old;
}

// 0x452DC0
static void litscan_save(LitScan* scan) {
    scan->savedflag = scanner_set_unkE(1);
    scanner_save_state(&scan->saved);
}

// 0x452E00
static void litscan_restore(LitScan* scan) {
    scanner_restore_state(&scan->saved);
    scanner_set_unkE(scan->savedflag);
}

// 0x452E40: text scanned through the decoder of an encoding
static void litscan_start(LitScan* scan, const char* text, SInt32 length, UInt8 encoding) {
    litscan_save(scan);
    scanner_state.start = text;
    scanner_state.pos.p = text;
    scanner_state.end = text + length;
    scanner_state.decoder = NULL;
    scanner_init_decoder(encoding);
    scan->cur = scanner_state.pos.p;
    scan->end = scanner_state.end;
    scan->next = scan->cur;
}

// 0x452EA0: a literal token's text: a narrow one in the file's encoding (but the multibyte
// encodings 4..9 as 2), the others as 2
void litscan_init(LitScan* scan, PrepToken* tok) {
    UInt8 encoding = 2;

    if (tok->type == PREPTK_STRING || tok->type == PREPTK_CHAR) {
        encoding = scanner_state.encoding;
        if (encoding >= 4 && encoding <= 9) {
            encoding = 2;
        }
    }
    litscan_start(scan, tok->text, tok->length, encoding);
}

// 0x452EF0
void litscan_done(LitScan* scan) {
    litscan_restore(scan);
}

// 0x452F40: the character at cur
UInt32 litscan_get(LitScan* scan) {
    return SCAN_DECODER()->decode(
        (const unsigned char*)scan->cur,
        (const unsigned char*)scan->end,
        (const unsigned char**)&scan->next
    );
}

// 0x4531E0
Boolean litscan_atend(LitScan* scan) {
    return scan->cur >= scan->end;
}

// 0x453200
void litscan_advance(LitScan* scan) {
    scan->cur = scan->next;
}

// 0x452F00: where the character at cur ends (FALSE at the end)
static Boolean litscan_step(LitScan* scan) {
    scan->next = scan->cur;
    SCAN_DECODER()->v2(&scan->next, (void*)scan->end);
    return scan->next > scan->cur;
}

// 0x4530B0: text[start..end) appended to out, decoded (a character beyond a byte as \u or \U)
void scanner_append_text(GList* out, const char* text, UInt8 encoding, SInt32 start, SInt32 end) {
    LitScan scan;
    UInt32 c;
    char buf[12];

    if (!text || start >= end) {
        return;
    }
    if (encoding == 2) {
        AppendGListData(out, text + start, end - start);
        return;
    }
    litscan_start(&scan, text + start, end - start, encoding);
    while (!litscan_atend(&scan)) {
        litscan_step(&scan);
        if ((c = litscan_get(&scan))) {
            if (c < 0x100) {
                AppendGListByte(out, (char)c);
            } else if (c < 0x10000) {
                sprintf(buf, "\\u%04X", c);
                AppendGListName(out, buf);
            } else {
                sprintf(buf, "\\U%08X", c);
                AppendGListName(out, buf);
            }
        }
        litscan_advance(&scan);
    }
    litscan_done(&scan);
}

// 0x452830: the start of the text being scanned
const char* scanner_start(void) {
    return scanner_state.start;
}

// 0x452840: where the scanner is, kept
void scanner_savepos(ScanPos* pos) {
    *pos = scanner_state.pos;
}

// 0x452890: and gone back to
void scanner_restorepos(ScanPos* pos) {
    scanner_state.pos = *pos;
}

// 0x452AD0: the text a token of the type always has ("" if none)
const char* scanner_tokentext(short type) {
    static char one[2]; // 0x607088

    if (type == PREPTK_EOL) {
        return "\n";
    }
    if (type >= 0 && type < 0x100) {
        one[0] = type;
        return one;
    }
    if (type >= 0x100 && (UInt32)type < (UInt32)scanner_punctexts.size / sizeof(char*)) {
        return ((char**)*scanner_punctexts.data)[type];
    }
    if (type == PREPTK_PASTE) {
        return "##";
    }
    return "";
}

// 0x452CA0: text scanned as one token (## made it); TRUE when it is all of it
Boolean scanner_rescan(PrepToken* tok, const char* text) {
    ScanPos save;
    const char* start;
    const char* end;
    Boolean whole;

    save = scanner_state.pos;
    start = scanner_state.start;
    end = scanner_state.end;
    scanner_state.start = text;
    scanner_state.end = text + strlen(text);
    scanner_state.pos.p = text;
    scanner_state.pos.atlinestart = 1;
    scanner_state.pos.space = tok->space;
    scanner_state.pos.linestart = tok->linestart;
    scanner_state.pos.hi = text;
    scanner_state.pos.line = 0;
    scanner_plain_scanslow(tok);
    whole = scanner_state.pos.p == scanner_state.end;
    scanner_state.pos = save;
    scanner_state.start = start;
    scanner_state.end = end;
    return whole;
}

// 0x452C50: the next token's type (it is read again next)
short scanner_peek(PrepToken* tok) {
    PrepToken local;

    if (!tok) {
        tok = &local;
    }
    scanner_scan(tok);
    scanner_unscan();
    return tok->type;
}

// 0x453A60: the file a string was read in (the file itself for one)
PrepFile* scanner_file_of(PrepFile* file) {
    while (file) {
        switch (file->kind) {
            case 0:
                return file;
            case 1:
            case 2:
            case 3:
                file = (PrepFile*)file->u.s.pos.tokenfile;
                break;
            default:
                return NULL;
        }
    }
    return NULL;
}

// 0x452C80: the last token scanned is read again
void scanner_unscan(void) {
    scanner_state.pos = scanner_state.mark;
}

// 0x4529F0: the rest of the line skipped (the decoder's routine)
void scanner_skipline(void) {
    ((void (*)(void))scanner_state.scanfn[3])();
}

extern Boolean msg_vreport_id(
    void* messages, SInt32 kind, const CWMessageRef* ref, const char* line2, SInt32 id, va_list ap
);
extern void msg_abort(void* messages);

// a scanner line piece of a message (aalloc), added to the list
static PrepSourceRef* scanner_add_piece(
    PrepSourceRef** head,
    PrepSourceRef* tail,
    void* text,
    UInt8 encoding,
    SInt32 offset,
    SInt32 length,
    Boolean mark
) {
    PrepSourceRef* piece;

    piece = (PrepSourceRef*)aalloc(sizeof(PrepSourceRef));
    piece->isstring = 1;
    piece->file = text;
    piece->encoding = encoding;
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

// 0x453630: where a scanner message is for the shell (ref), its source line (line), the text from
// start to end marked (NULL: where the scanner is; lineno < 0: the line found)
static Boolean scanner_setupref(
    CWMessageRef* ref, char* line, SInt32 size, const char* start, const char* end, SInt32 lineno
) {
    char buf[0x50];
    PrepSourceRef* head;
    PrepSourceRef* tail;
    PrepFile* file;
    ScanPos pos;
    TStreamPos tpos;
    SInt32 s;
    SInt32 e;
    SInt32 l;
    SInt32 ls;
    SInt32 le;

    head = NULL;
    tail = NULL;
    memclrw(ref, sizeof(CWMessageRef));
    if (!start) {
        start = scanner_state.pos.p;
    }
    if (!end) {
        end = scanner_state.pos.p;
    }
    if (start > end) {
        start = end;
    }
    file = scanner_file_of(scanner_state.file);
    if (!scanner_state.start) {
        return FALSE;
    }
    s = start - scanner_state.start;
    e = end - scanner_state.start;
    if (lineno < 0) {
        lineno = sourcetext_lineof(file, s);
    }
    l = lineno;
    ls = sourcetext_linestart(file, lineno);
    le = sourcetext_linestart(file, lineno + 1);
    if ((UInt32)ls > (UInt32)s || (UInt32)ls > (UInt32)e) {
        lineno = l = sourcetext_lineof(file, s);
        ls = sourcetext_linestart(file, lineno);
        if ((UInt32)ls > (UInt32)s || (UInt32)ls > (UInt32)e) {
            preprocessor_assert(1, NULL, "CPrepScanner.cpp", "scanner_setupref", 5093);
        }
    }
    if (!file && scanner_state.file) {
        snprintf(buf, sizeof(buf), "%s line %d   ", scanner_state.file->name->name, lineno);
        tail = head = scanner_add_piece(&head, NULL, buf, 2, 0, strlen(buf), FALSE);
    }
    tail = scanner_add_piece(
        &head, tail, (void*)scanner_state.start, scanner_state.encoding, ls, s - ls, FALSE
    );
    tail = scanner_add_piece(
        &head, tail, (void*)scanner_state.start, scanner_state.encoding, s, e - s, TRUE
    );
    tail = scanner_add_piece(
        &head, tail, (void*)scanner_state.start, scanner_state.encoding, e, le - e, FALSE
    );
    ref->linenumber = lineno;
    if (file) {
        memset(&pos, 0, sizeof(pos));
        pos.p = start;
        pos.line = l;
        scanner_getpos(&pos, &tpos);
        ref->sourcefile = *file->u.f.spec;
        ref->selectionoffset = tpos.tokenoffset;
        pos.p = end;
        pos.line = l;
        scanner_getpos(&pos, &tpos);
        ref->selectionlength = tpos.tokenoffset - ref->selectionoffset;
    }
    preprocessor_flatten_line(head, line, size, (PrepSourceLine*)ref);
    return TRUE;
}

// 0x453A90: a warning about the text from start to end
void scanner_warning(const char* start, const char* end, SInt32 line, SInt16 code, ...) {
    CWMessageRef ref;
    CWMessageRef* refp;
    char text[0x80];
    va_list ap;

    if (scanner_state.unkE) {
        return;
    }
    refp = &ref;
    if (!scanner_setupref(&ref, text, sizeof(text), start, end, line)) {
        refp = NULL;
    }
    va_start(ap, code);
    msg_vreport_id(preprocessor_errors, 1, refp, text, code, ap);
    va_end(ap);
}

// 0x453B30: and an error (0x148: fatal, the compile ends)
void scanner_error(const char* start, const char* end, SInt32 line, SInt16 code, ...) {
    CWMessageRef ref;
    CWMessageRef* refp;
    char text[0x80];
    va_list ap;

    if (!scanner_state.unkE) {
        refp = &ref;
        if (!scanner_setupref(&ref, text, sizeof(text), start, end, line)) {
            refp = NULL;
        }
        va_start(ap, code);
        msg_vreport_id(preprocessor_errors, 2, refp, text, code, ap);
        va_end(ap);
    }
    if (code == 0x148) {
        msg_abort(preprocessor_errors);
    }
}
}

// the hex digit table (CPrepLexer.c's 0x4DE8C0 reads it)
SInt32 scanner_hexdigit(UInt32 c) {
    return scanner_hexval[c];
}
