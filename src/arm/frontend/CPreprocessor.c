// mwccarm b137: the preprocessor's files (CPreprocessor.c, 0x472910 .. 0x473DFF). It keeps every file
// and string it reads as a PrepFile, finds and loads the files through the plug-in shell, and caches
// the precompiled headers it reads. CPrep.c sets it up with its callbacks (preprocessor_setup).
#include "compiler/mwcc_core.h"
#include "arm/CPreprocessor.h"
#include "compiler/CParser.h"
#include "compiler/CPrep.h"
#include "compiler/CompilerTools.h"
#include "driver/COSToolsCLT.h"
#include "driver/CWPluginsPrivate.h"
#include "driver/DropInCompilerLinker.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

// COSToolsCLT.c (b137 has no names for these)
extern const char* COS_GetFileName(const char* path);
extern Boolean COS_IsFullPath(const char* path);
extern char* COS_FileGetPath(const CWFileSpec* spec);
extern int COS_FileTest(const CWFileSpec* spec);
extern Boolean COS_EqualFileNames(const CWFileSpec* a, const CWFileSpec* b);
extern int COS_CompareFileTimes(COSFileTime a, COSFileTime b);
extern int COS_stricmp(const char* a, const char* b);
// the current time (a FILETIME, returned as COSToolsCLT.c's unsigned long long is)
extern COSFileTime func_00439CF0(void);
// CWPluginsPrivate.cpp: a file's text in a memory handle, and its release
extern CW_CALLBACK CWPluginCallbackC0(
    CWPluginContext context,
    const CWFileSpec* spec,
    const char** text,
    SInt32* length,
    Boolean* handled,
    CWMemHandle* handle
);
extern CW_CALLBACK CWPluginCallbackC4(CWPluginContext context, CWMemHandle handle);
extern CW_CALLBACK CWFreeMemory(CWPluginContext context, void* ptr, Boolean isPermanent);
// the preprocessor's error reports (0x473FB0 .. 0x474850)
extern void msg_internal(void* errors, int fatal, const char* fmt, ...);
extern void b137_func_00474790(void* errors, int level, int code, ...);
// CPrepScanner.cpp
// CPrepLexer.c
extern void b137_func_004D5310(void* ref, int code, ...);

#define PREP_ERR_NOMEM 0x148 // out of memory
#define PREP_ERR_NOFILE 0x34 // the file cannot be opened
#define PREP_ERR_NOMAINFILE 0x149 // the main file cannot be opened

#define PREP_ASSERT(cond, func, line) \
    if (!(cond)) \
    preprocessor_assert(1, NULL, "CPreprocessor.c", func, line)

PrepPCH* preprocessor_pchs; // 0x607A30
PrepFile* preprocessor_mainfile; // 0x607A34
GList preprocessor_textbuf; // 0x607A38: decoded lines
PrepFile* preprocessor_files; // 0x63A150
PrepCallbacks preprocessor_callbacks; // 0x63A64C
CWPluginContext preprocessor_context; // 0x63A6BC
void* preprocessor_errors; // 0x63A800

// 0x472910
static PrepPCH* pch_add(PrepFile* file, const void* data, SInt32 size) {
    PrepPCH* pch;

    if (CWAllocateMemory(preprocessor_context, sizeof(PrepPCH), TRUE, (void**)&pch)) {
        b137_func_00474790(preprocessor_errors, 2, PREP_ERR_NOMEM);
        return NULL;
    }
    memset(pch, 0, sizeof(PrepPCH));
    if (CWAllocateMemory(preprocessor_context, size, TRUE, &pch->data)) {
        b137_func_00474790(preprocessor_errors, 2, PREP_ERR_NOMEM);
        CWFreeMemory(preprocessor_context, pch, TRUE);
        return NULL;
    }
    pch->size = size;
    memcpy(pch->data, data, size);
    pch->spec = *file->u.f.spec;
    pch->moddate = file->u.f.moddate;
    pch->next = preprocessor_pchs;
    preprocessor_pchs = pch;
    return pch;
}

// 0x472A50
static void pch_free(PrepPCH* pch, PrepPCH* prev) {
    if (pch) {
        if (prev) {
            prev->next = pch->next;
        } else {
            preprocessor_pchs = pch->next;
        }
        if (pch->data) {
            CWFreeMemory(preprocessor_context, pch->data, TRUE);
        }
        CWFreeMemory(preprocessor_context, pch, TRUE);
    }
}

// 0x472AB0
static void pch_free_all(void) {
    PrepPCH* pch;
    PrepPCH* next;
    PrepPCH* prev;

    pch = preprocessor_pchs;
    prev = NULL;
    while (pch) {
        next = pch->next;
        pch_free(pch, prev);
#if MWCCPSP_NATIVE
        // b137 passes the record it has just freed as the next one's predecessor
#else
        prev = pch;
#endif
        pch = next;
    }
    preprocessor_pchs = NULL;
}

// 0x472AF0: the precompiled form of a file read before, if the file has not changed since
PrepPCH* pch_find(PrepFile* file) {
    PrepPCH* pch;
    PrepPCH* prev;

    PREP_ASSERT(file->kind == PREPFILE_FILE && file->u.f.spec, "pch_find", 136);
    prev = NULL;
    for (pch = preprocessor_pchs; pch; pch = pch->next) {
        if (COS_EqualFileNames(&pch->spec, file->u.f.spec)) {
            if (COS_CompareFileTimes(pch->moddate, file->u.f.moddate)) {
                pch_free(pch, prev);
                return NULL;
            }
            return pch;
        }
        prev = pch;
    }
    return NULL;
}

// 0x472B90
void preprocessor_init(void) {
    preprocessor_pchs = NULL;
    scanner_init();
    lexer_init();
}

// 0x472BB0
void preprocessor_term(void) {
    lexer_term();
    scanner_term();
    pch_free_all();
}

// 0x472BC0
void preprocessor_setup(CWPluginContext context, void* errors, const PrepCallbacks* callbacks) {
    preprocessor_context = context;
    preprocessor_errors = errors;
    preprocessor_files = NULL;
    preprocessor_mainfile = NULL;
    preprocessor_callbacks = *callbacks;
    PREP_ASSERT(InitGList(&preprocessor_textbuf, 500) == 0, "preprocessor_setup", 247);
    scanner_setup();
    lexer_clear_macros();
    lexer_setup();
}

// 0x472C70
void preprocessor_cleanup(void) {
    FreeGList(&preprocessor_textbuf);
    lexer_cleanup();
    scanner_cleanup();
    while (preprocessor_files) {
        preprocessor_free_file(preprocessor_files);
        preprocessor_files = preprocessor_files->next;
    }
    preprocessor_mainfile = NULL;
    preprocessor_errors = NULL;
}

// 0x472CD0: an option (a field of copts) has changed
void preprocessor_option_changed(void* option) {
    lexer_option_changed(option);
    scanner_option_changed(option);
}

// 0x472CF0: after a precompiled header is read, the files' names from their specs again
void preprocessor_rehash_files(void) {
    PrepFile* file;

    for (file = preprocessor_files; file; file = file->next) {
        if (file->kind == PREPFILE_FILE && !file->include->unk10) {
            file->name = GetHashNameNode(COS_FileGetPath(file->u.f.spec));
        }
    }
    scanner_rehash();
    lexer_rehash_keywords();
}

// 0x472D40
void preprocessor_assert(int fatal, const char* msg, const char* file, const char* func, int line) {
    char buf[0x200];

    if (CWUserBreak(preprocessor_context)) {
        return;
    }
    snprintf(buf, sizeof(buf), "while executing in file %s, line %d\n", file, line);
    msg_internal(preprocessor_errors, fatal, msg, buf);
}

// 0x472DB0
PrepFile* preprocessor_new_string(
    HashNameNode* name, UInt8 encoding, const char* text, SInt32 length, const TStreamPos* pos
) {
    PrepFile* file;

    file = galloc(sizeof(PrepFile));
    memclrw(file, sizeof(PrepFile));
    file->name = name;
    file->kind = PREPFILE_STRING;
    file->encoding = encoding;
    file->text = text;
    file->length = length;
    if (pos) {
        file->u.s.pos = *pos;
    }
    return file;
}

// 0x472E10
PrepFile* preprocessor_new_file(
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
) {
    PrepFile* file;

    file = galloc(sizeof(PrepFile));
    memclrw(file, sizeof(PrepFile));
    file->include = galloc(sizeof(PrepInclude));
    memclrw(file->include, sizeof(PrepInclude));
    file->name = name;
    file->encoding = 0;
    file->kind = PREPFILE_FILE;
    file->u.f.spec = galloc(sizeof(CWFileSpec));
    *file->u.f.spec = *spec;
    file->u.f.moddate = moddate;
    file->u.f.filedatatype = filedatatype;
    file->u.f.fileID = fileID;
    file->recordbrowseinfo = recordbrowseinfo;
    file->unk26 = unk26;
    file->include->includer = includer;
    file->include->name = incname;
    file->include->sysinclude = sysinclude;
    file->next = preprocessor_files;
    preprocessor_files = file;
    return file;
}

// 0x472F00
static Boolean preprocessor_find_relative(
    PrepFile* includer, const char* name, CWFileInfo* fileinfo
) {
    if (CWFindAndLoadFile(preprocessor_context, name, fileinfo)) {
        return FALSE;
    }
    return TRUE;
}

// 0x472F30
static Boolean preprocessor_find(
    PrepFile* includer, const char* name, CWFileInfo* fileinfo, Boolean* relative
) {
    *relative = FALSE;
    if (copts.srcrelincludes && preprocessor_find_relative(includer, name, fileinfo)) {
        *relative = TRUE;
        return TRUE;
    }
    if (!CWFindAndLoadFile(preprocessor_context, name, fileinfo)) {
        return TRUE;
    }
    return FALSE;
}

// 0x472F90: the file an #include names, from the files read before or through the shell
PrepFile* preprocessor_lookup_file(
    HashNameNode* name, Boolean sysinclude, PrepFile* includer, Boolean dependency, Boolean unused
) {
    Boolean relative;
    char path[0x104];
    const char* filename;
    HashNameNode* fullname;
    COSFileTime moddate;
    CWFileSpec* spec;
    CWFileInfo fileinfo;
    PrepFile* file;
    PrepFile* prev;
    PrepInclude* include;
    const char* text;
    Boolean found;

    moddate.lo = 0;
    moddate.hi = 0;
    PREP_ASSERT(!includer || includer->kind == PREPFILE_FILE, "preprocessor_lookup_file", 572);
    filename = COS_GetFileName(name->name);
    found = FALSE;
    prev = NULL;
    for (file = preprocessor_files; file; file = file->next) {
        include = file->include;
        if (!include->unk10 &&
            include->name == name &&
            include->sysinclude == sysinclude &&
            (!include->includer || !includer || includer == include->includer)) {
            if (prev) {
                prev->next = file->next;
                file->next = preprocessor_files;
                preprocessor_files = file;
            }
            return file;
        }
        if (!found) {
            found = include->name != NULL;
            if (found) {
                found = !COS_stricmp(filename, COS_GetFileName(include->name->name));
            }
        }
        prev = file;
    }

    memclrw(&fileinfo, sizeof(CWFileInfo));
    fileinfo.fullsearch = !sysinclude;
    fileinfo.dependencyType = dependency ? cwNormalDependency : cwNoDependency;
    fileinfo.isdependentoffile = kCurrentCompiledFile;
    fileinfo.suppressload = TRUE;
    if (!preprocessor_find(includer, name->name, &fileinfo, &relative)) {
        return NULL;
    }

    spec = &fileinfo.filespec;
    COS_FileGetPathName(path, spec, &moddate);
    fullname = GetHashNameNode(path);
    if (found) {
        prev = NULL;
        for (file = preprocessor_files; file; file = file->next) {
            if (file->name == fullname && COS_EqualFileNames(file->u.f.spec, spec)) {
                if (prev) {
                    prev->next = file->next;
                    file->next = preprocessor_files;
                    preprocessor_files = file;
                }
                goto have_file;
            }
            if (file->include->unk10 &&
                file->include->sysinclude == sysinclude &&
                file->include->name &&
                !COS_stricmp(filename, COS_GetFileName(file->include->name->name))) {
                include = file->include;
                if (include->unkE && (!include || !include->guard || include->guard[0] == '$')) {
                    goto have_file;
                }
            }
            prev = file;
        }
    }

    if (!relative) {
        includer = NULL;
    }
    file = preprocessor_new_file(
        fullname,
        NULL,
        &fileinfo.filespec,
        fileinfo.filedatatype,
        moddate,
        fileinfo.fileID,
        fileinfo.recordbrowseinfo,
        0,
        includer,
        name,
        sysinclude
    );

have_file:
    text = fileinfo.filedata;
    if (text) {
        if (!fileinfo.suppressload) {
            if (!file->text) {
                file->text = text;
                file->length = fileinfo.filedatalength;
                file->textowned = TRUE;
            } else if (text != file->text) {
                if (file->textowned && !file->include->unkC) {
                    CWReleaseFileText(preprocessor_context, file->text);
                }
                file->text = fileinfo.filedata;
                file->length = fileinfo.filedatalength;
                file->textowned = TRUE;
            }
            file->u.f.filedatatype = fileinfo.filedatatype;
        } else if (text != file->text) {
            CWReleaseFileText(preprocessor_context, text);
        }
    }
    return file;
}

// 0x473330: the file a name gives, without the include context (a full path is taken as it is)
PrepFile* preprocessor_find_file(HashNameNode* name, Boolean dependency, Boolean unused) {
    const char* filename;
    const char* p;
    PrepFile* file;
    PrepFile* prev;
    CWFileSpec* spec;

    filename = COS_GetFileName(name->name);
    prev = NULL;
    for (file = preprocessor_files; file; file = file->next) {
        if (file->notfound && file->include->name == name) {
            if (prev) {
                prev->next = file->next;
                file->next = preprocessor_files;
                preprocessor_files = file;
            }
            return file;
        }
        prev = file;
    }

    if (COS_IsFullPath(name->name) ||
        name->name[0] == '/' ||
        (isalpha(name->name[0]) &&
         name->name[1] == ':' &&
         (name->name[2] == '\\' || name->name[2] == '/'))) {
        spec = galloc(sizeof(CWFileSpec));
        COS_FileMakeSpec(spec, name->name);
        file = preprocessor_new_file(
            name, NULL, spec, 0, func_00439CF0(), 0, FALSE, 0, NULL, name, FALSE
        );
        file->notfound = cparamblkptr->ideLocal || COS_FileTest(spec);
        return file;
    }

    if ((file = preprocessor_lookup_file(name, FALSE, NULL, dependency, unused))) {
        return file;
    }
    if (filename != name->name &&
        (file = preprocessor_lookup_file(
             GetHashNameNode(filename), FALSE, NULL, dependency, unused
         ))) {
        return file;
    }
    p = strrchr(name->name, '/');
    if (p &&
        p + 1 != filename &&
        (file =
             preprocessor_lookup_file(GetHashNameNode(p + 1), FALSE, NULL, dependency, unused))) {
        return file;
    }
    p = strrchr(name->name, '\\');
    if (p &&
        p + 1 != filename &&
        (file =
             preprocessor_lookup_file(GetHashNameNode(p + 1), FALSE, NULL, dependency, unused))) {
        return file;
    }

    spec = galloc(sizeof(CWFileSpec));
    COS_FileMakeSpec(spec, name->name);
    file =
        preprocessor_new_file(name, NULL, spec, 0, func_00439CF0(), 0, FALSE, 0, NULL, name, FALSE);
    file->notfound = TRUE;
    return file;
}

// 0x473590: the file being compiled
PrepFile* preprocessor_get_mainfile(void) {
    PrepFile* file;
    HashNameNode* name;
    Boolean isPreprocessing;
    struct {
        CWFileSpec spec;
        COSFileTime moddate; // +0x104
        char unk10C[0x110];
        short fileID; // +0x21C
        Boolean recordbrowseinfo; // +0x21E
    } info;

    for (file = preprocessor_files; file; file = file->next) {
        if (file->kind == PREPFILE_FILE && file->mainfile && file == preprocessor_mainfile) {
            return file;
        }
    }
    for (file = preprocessor_files; file; file = file->next) {
        if (file->kind == PREPFILE_FILE && file->mainfile) {
            return preprocessor_mainfile = file;
        }
    }

    if (CWGetMainFileSpec(preprocessor_context, &info.spec)) {
        return NULL;
    }
    CWGetMainFileID(preprocessor_context, &info.fileID);
    COS_FileGetModDate(&info.spec, &info.moddate);
    if (CWIsPreprocessing(preprocessor_context, &isPreprocessing)) {
        info.recordbrowseinfo = FALSE;
    } else {
        info.recordbrowseinfo = !isPreprocessing;
    }
    name = GetHashNameNode(COS_FileGetPath(&info.spec));
    file = preprocessor_new_file(
        name,
        NULL,
        &info.spec,
        cwFileTypeText,
        info.moddate,
        info.fileID,
        info.recordbrowseinfo,
        0,
        NULL,
        GetHashNameNode(COS_GetFileName(name->name)),
        FALSE
    );
    file->mainfile = TRUE;
    return file;
}

// 0x4736F0: reads a precompiled header (precompile: makes it from the file's text first, or takes
// the one made before)
void preprocessor_handle_pch(PrepFile* file, Boolean precompile) {
    const char* text;
    SInt32 length;
    PrepPCH* pch;
    PrepPCH* newpch;
    GList gl;

    PREP_ASSERT(file->text, "preprocessor_handle_pch", 978);
    text = file->text;
    length = file->length;
    if (precompile) {
        if ((pch = pch_find(file))) {
            text = pch->data;
            length = pch->size;
        } else {
            if (InitGList(&gl, length)) {
                b137_func_00474790(preprocessor_errors, 2, PREP_ERR_NOMEM);
                return;
            }
            preprocessor_callbacks.precompile(file, NULL, text, length, &gl);
            if (!(newpch = pch_add(file, *gl.data, gl.size))) {
                text = *gl.data;
                length = gl.size;
            } else {
                FreeGList(&gl);
                text = newpch->data;
                length = newpch->size;
            }
        }
    }
    preprocessor_callbacks.loadpch(file, NULL, text, length);
    preprocessor_release_text(file);
    file->text = "";
    file->length = 0;
    file->textowned = FALSE;
    file->u.f.filedatatype = cwFileTypePrecompiledHeader;
}

// 0x473810: a file's text is a precompiled header (or one to make): reads it
static Boolean preprocessor_check_pch(PrepFile* file) {
    if (file->kind != PREPFILE_FILE || !file->u.f.spec) {
        return FALSE;
    }
    if (!preprocessor_callbacks.ispch || !preprocessor_callbacks.loadpch) {
        return FALSE;
    }
    if (preprocessor_callbacks.canprecompile &&
        preprocessor_callbacks.precompile &&
        preprocessor_callbacks.canprecompile(file, NULL, file->text, file->length)) {
        preprocessor_handle_pch(file, TRUE);
        return TRUE;
    }
    if (!preprocessor_callbacks.ispch(file, NULL, file->text, file->length)) {
        return FALSE;
    }
    preprocessor_handle_pch(file, FALSE);
    return TRUE;
}

// 0x4738A0: a file's text, from the shell
Boolean preprocessor_load_file(PrepFile* file) {
    Boolean handled;

    if (file->text &&
        (file->kind != PREPFILE_FILE || file->u.f.filedatatype != cwFileTypePrecompiledHeader)) {
        return TRUE;
    }
    if (file->kind != PREPFILE_FILE) {
        return FALSE;
    }
    if (!file->notfound) {
        if (file->mainfile &&
            !CWGetMainFileText(preprocessor_context, &file->text, &file->length) &&
            file->text) {
            file->u.f.filedatatype = cwFileTypeText;
            file->textowned = FALSE;
            return TRUE;
        }
        file->textowned = TRUE;
        if (!CWPluginCallbackC0(
                preprocessor_context,
                file->u.f.spec,
                &file->text,
                &file->length,
                &handled,
                &file->handle
            )) {
            file->u.f.filedatatype = cwFileTypeText;
            if (handled) {
                return TRUE;
            }
            preprocessor_check_pch(file);
            return TRUE;
        }
        if (!CWGetFileText(
                preprocessor_context,
                file->u.f.spec,
                &file->text,
                &file->length,
                &file->u.f.filedatatype
            )) {
            if (file->u.f.filedatatype == cwFileTypeText) {
                return TRUE;
            }
            preprocessor_check_pch(file);
            return TRUE;
        }
        b137_func_004D5310(
            NULL, file->mainfile ? PREP_ERR_NOMAINFILE : PREP_ERR_NOFILE, file->name->name
        );
    }
    file->text = "";
    file->length = 0;
    file->u.f.filedatatype = cwFileTypeText;
    file->textowned = FALSE;
    file->notfound = TRUE;
    return FALSE;
}

// 0x473A10
void preprocessor_release_text(PrepFile* file) {
    if (file && file->text && file->kind == PREPFILE_FILE && file->textowned) {
        if (file->handle) {
            CWPluginCallbackC4(preprocessor_context, file->handle);
            file->handle = NULL;
        } else {
            CWReleaseFileText(preprocessor_context, file->text);
        }
        file->text = NULL;
    }
}

// 0x473A70
void preprocessor_free_file(PrepFile* file) {
    preprocessor_release_text(file);
    if (file->lines) {
        UnlockGList(file->lines);
        FreeGList(file->lines);
        file->lines = NULL;
    }
}

// 0x473AA0
void preprocessor_init_token(const TStreamPos* pos, PrepToken* token) {
    memset(token, 0, sizeof(PrepToken));
    token->text = "";
    token->pos = *pos;
}

// 0x473AE0: adds a file read from a precompiled header, unless it is known already
Boolean preprocessor_add_file(PrepFile* file) {
    PrepFile* scan;

    if (file->kind != PREPFILE_FILE) {
        return FALSE;
    }
    for (scan = preprocessor_files; scan; scan = scan->next) {
        if (scan == file) {
            return FALSE;
        }
        if (scan->name == file->name) {
            return FALSE;
        }
        if (scan->u.f.spec &&
            file->u.f.spec &&
            COS_EqualFileNames(scan->u.f.spec, file->u.f.spec)) {
            return FALSE;
        }
        if (scan->include->guard &&
            file->include->guard &&
            !strcmp(scan->include->guard, file->include->guard) &&
            !COS_stricmp(COS_GetFileName(scan->name->name), COS_GetFileName(file->name->name))) {
            return FALSE;
        }
    }
    file->next = preprocessor_files;
    preprocessor_files = file;
    return TRUE;
}

// 0x473BD0
void preprocessor_relink_file(PrepFile* file) {
    if (file->kind != PREPFILE_FILE) {
        return;
    }
    file->next = preprocessor_files;
    preprocessor_files = file;
}

// 0x473BF0: a piece of text as one line of plain characters (aalloc)
char* preprocessor_decode_line(const char* text, UInt8 encoding, SInt32 length) {
    char* buf;
    SInt32 i;
    SInt32 size;
    char c;

    if (encoding != PREPENC_PLAIN) {
        size = preprocessor_textbuf.size;
        scanner_append_text(&preprocessor_textbuf, text, encoding, 0, length);
        text = *preprocessor_textbuf.data + size;
        length = preprocessor_textbuf.size - size;
        preprocessor_textbuf.size = size;
    }
    buf = aalloc(length + 1);
    for (i = 0; i < length; i++) {
        c = *text++;
        if (c == '\r' || c == '\n') {
            c = ' ';
        }
        buf[i] = c;
    }
    buf[i] = 0;
    return buf;
}

// 0x473C80: the pieces of a source line as one line, with where the marked piece starts
void preprocessor_flatten_line(
    PrepSourceRef* ref, char* buf, SInt32 bufsize, PrepSourceLine* line
) {
    const char* text;
    SInt32 i;
    size_t n;
    Boolean marked;

    marked = FALSE;
    i = 0;
    while (ref && i < bufsize - 1) {
        if (ref->isstring == 0) {
            if (ref->file) {
                preprocessor_load_file(ref->file);
                text = preprocessor_decode_line(
                    ((PrepFile*)ref->file)->text + ref->offset,
                    ((PrepFile*)ref->file)->encoding,
                    ref->length
                );
            } else {
                text = "";
            }
        } else if (ref->file) {
            text = preprocessor_decode_line(
                (char*)ref->file + ref->offset, ref->encoding, ref->length
            );
        } else {
            text = "";
        }
        n = strlen(text);
        if (i + (SInt32)n >= bufsize) {
            n = bufsize - i - 1;
        }
        if (ref->mark && !marked) {
            marked = TRUE;
            line->markstart = i;
            line->marklength = n;
            if (line->marklength == 0) {
                line->marklength++;
            }
        }
        while (n--) {
            if (*text == '\r' || *text == '\n') {
                buf[i++] = ' ';
            } else {
                buf[i++] = *text;
            }
            text++;
        }
        ref = ref->next;
    }
    buf[i] = 0;
    if (!marked) {
        line->markstart = line->marklength = 0;
    }
}
