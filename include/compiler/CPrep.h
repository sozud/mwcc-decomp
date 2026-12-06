#include "compiler/mwcc_core.h"
#ifndef COMPILER_CPREP_H
#define COMPILER_CPREP_H

#include "compiler/common.h"
#include "compiler/tokens.h"
#include "driver/CWPlugins.h"
#include "driver/DropInCompilerLinker.h"
#include "driver/Files.h"
#if !MWCC_OLD
#if MWCCPSP
#include "driver/COSToolsCLT.h"
#endif
#endif
#include <stddef.h>

#if MWCC_OLD
#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)
extern SInt16 tk;
extern GList pplist;
#else
#ifdef __cplusplus
extern "C" {
#endif

#if !MWCCPSP || MWCC_ARM // 3.0.1: natural alignment (is_nextchar, poptokenseq)
#pragma pack(push, 2)
#endif
extern SInt16 tk;
extern GList pplist;
#endif
#define OPT_OFFSET(optname) ((short)offsetof(CompilerLinkerOptions, optname))
#define OPT_OFFSET_MASK 0x1FFF
enum {
    TK_MACRO_ARG_EXPANDED = 1,
    TK_MACRO_ARG_PASTED = 2,
    TK_MACRO_ARG_HASH = 3,
    TK_MACRO_NOEXPAND = 4,
    TK_MACRO_BOUNDARY = 5
};
#define OPT_FLAG_LIST 0x2000
#define OPT_FLAG_NOPRAGMA 0x4000
#define OPT_FLAG_RECONFIGURE 0x8000
#if MWCC_ARM
#pragma pack(push, 2)
// a dependency the compile adds (b137_func_004322F0 appends them to object.dependencies)
typedef struct CompilerDependencyLink {
    SInt32 fileIndex;
    CWFileSpec fileSpec;
    short dependencyType;
    short dependencyTag; // 0x10C bytes: one of object.dependencies
    struct CompilerDependencyLink* next; // +0x10C
} CompilerDependencyLink;
#pragma pack(pop)
// mwccarm b137 (0x30E bytes): its setup_param_block (b137_func_00431FB0) clears 0x30E bytes and
// fills request at +0x38, precompile at +0x258, the target name inline at +0x27C and its own
// fields from +0x2FC; ObjGen_Finish fills object (+4)
struct CompilerLinkerParamBlk {
    struct CWPluginPrivateContext* context;
    CWObjectData object; // +0x04: the driver's packed record (dependencies at +0x2A)
    struct CompilerDependencyLink* extradependencies; // +0x34: added to object's at the end
    SInt32 request; // +0x38
    SInt32 version;
    CWFileSpec targetfile; // +0x40
    SInt32 numfiles; // +0x144
    SInt32 whichfile;
    CWFileSpec sourcefile; // +0x14C
    const char* sourcetext; // +0x250
    SInt32 sourcetextsize;
    Boolean precompile; // +0x258
    Boolean autoprecompile;
    Boolean preprocess; // +0x25A
    Boolean noStage; // +0x25B: the context's noStage (0x442D40); set when preprocessing or
    // precompiling is 2
    Boolean SYMinfo; // +0x25C
    Boolean caching_includes;
    CWBrowseOptions browseoptions; // +0x25E
    Boolean recordbrowseinfo; // +0x26E
    SInt16 browserfileID; // +0x270
    SInt16 linkType; // +0x272
    SInt32 targetOS; // +0x274
    SInt32 targetCPU; // +0x278
    char idetargetname[0x80]; // +0x27C
    CWMemHandle prefixtext; // +0x2FC: the preprocessor panel's prefix text; freed after a compile
    void* options; // +0x300: copts
    void* unk304; // the IR object writer (b137_func_00433120)
    Boolean main; // +0x308: setup_param_block's last argument
    Boolean srcrelincludes; // +0x309: -cwd include (0x442D80): copts.srcrelincludes
    Boolean ideLocal; // +0x30A (0x41FA60)
    Boolean stage10; // +0x30B (0x443670): with preprocess, every dump option is on
    Boolean flag6C5; // +0x30C (0x4436B0)
};
#else
struct CompilerLinkerParamBlk {
    struct CWPluginPrivateContext* context;
    CWObjectData object;
    Handle objectdata;
    Handle browsedata;
    SInt32 request;
    SInt32 version;
    CWFileSpec targetfile;
    SInt32 numfiles;
    SInt32 whichfile;
    CWFileSpec sourcefile;
    const char* sourcetext;
    SInt32 sourcetextsize;
    Boolean precompile;
    Boolean autoprecompile;
    Boolean preprocess;
    Boolean SYMinfo;
    Boolean caching_includes;
    CWBrowseOptions browseoptions;
    Boolean recordbrowseinfo;
    SInt16 browserfileID;
    SInt32 targetOS;
    SInt32 targetCPU;
    char* idetargetname;
};
#endif
struct Macro {
#if MWCC_OLD
    struct Macro* next;
    struct HashNameNode* name;
    char* text;
    UInt16 nargs;
    Boolean is_special;
    UInt8 isExpanding;
#else
    struct Macro* next;
    struct HashNameNode* name;
    char* text;
    UInt16 nargs;
#if MWCCPSP
    // 3.0.1 swaps these (CPrep_InsertSpecialMacro sets +0xF, insertmacro
    // clears +0xE)
    UInt8 isExpanding;
    Boolean is_special;
#else
    Boolean is_special;
    UInt8 isExpanding;
#endif
#endif
    struct HashNameNode* names[1];
};
struct TokenStack {
    char* pos;
    char* macrostart;
    struct Macro* macro;
#if MWCC_OLD
    Boolean macrocheck;
};
struct CPrepFileInfo {
    CWFileSpec textfile;
#if !OLD_IS(OLD_233)
    struct HashNameNode* nameNode;
    SInt32 fileModDate;
#endif
#else
    Boolean macrocheck;
};
struct CPrepFileInfo {
    CWFileSpec textfile;
#if MWCCPSP
    char* nameNode; // 3.0.1: the path (CTool_GetPathName)
#else
    struct HashNameNode* nameNode;
#endif
#if MWCCPSP
    struct COSFileTime fileModDate; // 3.0.1: no linedelta
#else
    SInt32 fileModDate;
    SInt32 linedelta;
#endif
#endif
    char* textbuffer;
    SInt32 textlength;
    SInt32 linenumber;
    SInt32 pos;
    Boolean hasprepline;
    SInt16 fileID;
    Boolean recordbrowseinfo;
    Boolean unkfield123;
    Boolean unkfield124;
    Boolean unkfield125;
#if MWCC_OLD
    Boolean isSystemInclude;
#if OLD_IS(OLD_233)
    // 2.3.3: fileID at +0x58, recordbrowseinfo at +0x5A (CBrowse_NewEnumConstant
    // 0x4D5F30; b69 +0x60/+0x62): 8 bytes fewer after textfile; which fields are
    // missing is unverified, these two are ours alone
    struct HashNameNode* nameNode;
    SInt32 fileModDate;
#endif
};
#pragma pack(pop)
#else
    Boolean isSystemInclude;
};
#if !MWCCPSP || MWCC_ARM
#pragma pack(pop)
#endif
#endif
extern CompilerLinkerParamBlk* cparamblkptr;
extern CInt64 tkintconst;
extern struct Float tkfloatconst;
extern char* tkstring;
extern struct HashNameNode* tkidentifier;
extern SInt32 tksize;
extern short ispascalstring;
extern SInt16 nlflag;
extern SInt32 lines;
extern UInt8 spaceskip;
extern struct Macro** macrohashtable;
extern UInt8 cprep_nomem_exit;
#if MWCC_OLD
extern UInt8 cprep_nostring;
extern UInt8 cprep_eoltokens;
extern TokenStack tokenstack[128];
#else
extern UInt8 cprep_nostring;
extern UInt8 cprep_eoltokens;
#if V301_SINCE(219)
extern TokenStack tokenstack[256]; // 3.0.1 nests macros 256 deep
#else
extern TokenStack tokenstack[128];
#endif
#endif
extern SInt16 tokenstacklevel;
extern char* pos;
extern char* macropos;
extern char* nextcharpos;
extern unsigned char CPrep_SkipNewCommentChar;
extern UInt8 preprocessing_only;
extern Handle stringmem;
extern SInt32 maxstringsize;
extern UInt8 cprep_idarray[256];
extern UInt8 was_escchar;
extern UInt8 macrocheck;
extern UInt8 widestring;
extern unsigned char at_linestart;
extern char* prep_file_start;
extern char* prep_file_end;
extern UInt8 cprep_strconcat;
extern struct CPrepFileInfo* prep_file;
extern short filesp;
extern SInt32 linenumber;
extern struct TStreamElement* ts_last;
extern struct TStreamElement* ts_current;
#if MWCC_ARM
extern void CPrep_FlattenSourcePos(TStreamPos* pos);
extern void CPrep_GetSourcePos(TStreamPos* pos, struct TStreamElement* ts);
extern void CPrep_GetSourcePos2(TStreamPos* pos, TStreamPos* flat);
extern Boolean CParser_IsPosSet(TStreamPos* pos);
#endif
extern SInt32 ts_preread_elements;

extern void CPrep_InsertSpecialMacro(Macro* macro, const char* name);
extern void CPrep_InsertSpecialMacros(void);
extern void CPrep_RemoveSpecialMacros(void);
extern void CPrep_TSBufferGrow(SInt32 amount);
extern void CPrep_TokenStreamGetState(SInt32* state);
extern void CPrep_TokenStreamSetState(SInt32* state);
extern void CPrep_UnLex(void);
extern void CPrep_TokenStreamSetCurState(SInt32* state);
typedef void (*CPrepStreamFuncPtr)(TStreamElement*);
extern void CPrep_StreamGetBlock(TokenStream* stream, CPrepStreamFuncPtr func, int unused);
extern void CPrep_StreamGetSemicolon(TokenStream* stream, CPrepStreamFuncPtr func);
extern void CPrep_StreamInsert(TokenStream* stream, SInt32* state);
extern void CPrep_StreamRemove(TokenStream* stream, SInt32* state);
extern void CPrep_TokenStreamFlush(void);
extern TStreamElement* CPrep_CurStreamElement(void);
extern void CPrep_Error(short code);
extern void CPrep_ErrorName(short code, const char* name);
extern void CPrep_Warning(short code);
extern void popfile(void);
extern void CPrep_SetSourceFile(FileOffsetInfo* foi);
extern void CPrep_NewFileOffsetInfo(FileOffsetInfo* foi, TStreamElement* ts);
extern SInt32 CPrep_GetFileOffsetInfo(FileOffsetInfo* foi);
extern void CPrep_GetFileOffsetInfo2(FileOffsetInfo* foi, SInt32* pLine, HashNameNode** pName);
extern void CPrep_ResetFileInfo(CPrepFileInfo* file);
extern void CPrep_GetPrepPos(CPrepFileInfo** file, SInt32* ppos);
extern UInt8 C_Compiler(CompilerLinkerParamBlk* param);
extern void poptokenseq(void);
extern void foundnl(void);
extern void newline(void);
extern short notendofline(void);
extern char* CPrep_GetFileName(char* buffer, Boolean mainFile, Boolean quoted);
extern Boolean macrotest(void);
extern short CPrep_PragmaLex(Boolean no_err);
extern void CPrep_PushOption(SInt32 id, char value);
extern void CPrep_PopOption(SInt32 id);
extern void preprocessor(void);
extern SInt32 CPrep_BrowserTokenOffset(FileOffsetInfo* foi);
extern SInt32 CPrep_BrowserFileOffset(void);
extern void CPrep_BrowserFilePosition(CPrepFileInfo** fileinfo, SInt32* offset);
extern CPrepFileInfo* CPrep_BrowserCurrentFile(void);
extern void CPrep_GetTokenContext(
    TStreamElement* token,
    CPrepFileInfo** file,
    SInt32* position,
    short* column,
    SInt32* line,
    char* text,
    short* textpos,
    short* textcol,
    char* context,
    short* contextpos
);

#ifdef __cplusplus
}
#endif

// whether a file records browse information: on ARM the files are b137's PrepFiles
// (arm/CPreprocessor.h), and a file is NULL when nothing is recorded
#if MWCC_ARM
extern Boolean CPrep_FileRecordsBrowseInfo(CPrepFileInfo* file);
#define CPREP_RECORDSBROWSEINFO(file) CPrep_FileRecordsBrowseInfo(file)
#else
#define CPREP_RECORDSBROWSEINFO(file) file->recordbrowseinfo
#endif

#endif
