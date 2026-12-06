// mwccarm b137: the source text's line table (SourceText.c): each file's line offsets, as the
// scanner meets the lines (0x4EFCC0).
#include "compiler/mwcc_core.h"
#include "arm/CPreprocessor.h"
#include "compiler/CompilerTools.h"
#include "compiler/tokens.h"

extern void scanner_getlinetable(PrepFile* file);

// 0x4EFCC0: line starts at offset (the lines are defined in order)
void sourcetext_define_line(PrepFile* file, SInt32 line, SInt32 offset) {
    if (!file->lines || !file->lines->data) {
        file->lines = galloc(sizeof(GList));
        if (InitGList(file->lines, file->length / 16 + 4)) {
            return;
        }
    }
    if (file->lines->size + 4 == line * 4) {
        AppendGListLong(file->lines, offset);
    } else {
        preprocessor_assert(1, NULL, "SourceText.c", "sourcetext_define_line", 117);
    }
}

// 0x4EFBA0: all of a file's line table
static void sourcetext_load(PrepFile* file) {
    if (file && (file->text || preprocessor_load_file(file))) {
        scanner_getlinetable(file);
    }
}

// 0x4EFBD0: where a line starts (past the last line: the file's end)
SInt32 sourcetext_linestart(PrepFile* file, UInt32 line) {
    GList* gl;

    if (!file) {
        return 0;
    }
    if (!(gl = file->lines) || !gl->data || line > (UInt32)gl->size >> 2) {
        sourcetext_load(file);
        if (!(gl = file->lines) || !gl->data) {
            return 0;
        }
    }
    if (line > (UInt32)gl->size >> 2) {
        return file->length;
    }
    if (line < 1) {
        line = 1;
    }
    return (*(SInt32**)gl->data)[line - 1];
}

// 0x4EFC40: the line an offset is on
SInt32 sourcetext_lineof(PrepFile* file, UInt32 offset) {
    GList* gl;
    SInt32 lo;
    SInt32 hi;
    SInt32 mid;
    UInt32* lines;

    if (!file) {
        return 0;
    }
    if (!(gl = file->lines) || !gl->data || offset > *(UInt32*)(*gl->data + gl->size - 4)) {
        sourcetext_load(file);
        if (!(gl = file->lines) || !gl->data) {
            return 0;
        }
    }
    if (offset > (UInt32)file->length) {
        offset = file->length;
    }
    hi = (UInt32)gl->size >> 2;
    lo = 0;
    lines = *(UInt32**)gl->data;
    if (hi > 1) {
        do {
            mid = (lo + hi) >> 1;
            if (lines[mid] > offset) {
                hi = mid;
            } else {
                lo = mid;
            }
        } while (lo + 1 < hi);
    }
    return lo + 1;
}

// 0x4EFD40: a source position at a line of a file (no file: only the file is set)
void sourcetext_setpos(TStreamPos* pos, PrepFile* file, SInt32 line) {
    pos->tokenfile = (struct CPrepFileInfo*)file;
    if (file) {
        pos->tokenline = line;
        pos->tokenoffset = sourcetext_linestart(file, line);
    }
}
