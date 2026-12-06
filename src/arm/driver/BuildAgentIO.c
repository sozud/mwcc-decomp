// mwccarm b137 0x42A870..0x42C4B0: the build agent's message encoders, dump helpers and socket and
// file-mapping I/O, linked after CLFileOps.c. No assert names the file (BuildAgentCommon.c and
// BuildAgentClient.c, whose asserts b137 has, sit at 0x41FEA0 and 0x422B70), so the file name is
// ours. Only its copy of the system error text is here so far.
#include "compiler/mwcc_core.h"
#include "compiler/win32.h"
#include <string.h>

// 0x42BE70: the system's text for an error, on one line; the same code as COSToolsCLT.c's
// COS_GetErrorText (0x441630), compiled here with the string intrinsics
const char* BA_GetErrorText(int err) {
    static char text[256];
    char* p;

    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM, NULL, err, 0, text, sizeof(text), NULL);
    p = &text[strlen(text) - 2];
    if (p > text && p[0] == '\r' && p[1] == '\n') {
        *p = 0;
    }
    //! @matching_workaround the original walks the text with a pointer
    for (p = text; *p; p++) {
        if (p[0] == '\r' && p[1] == '\n') {
            *p = ' ';
        }
    }
    return text;
}
