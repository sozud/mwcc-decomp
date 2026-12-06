// mwccarm b137 0x473E00..0x474960: the compiler's message table, a 0x30-byte record MWC_main makes
// for each compile (string list 10000, 463 messages numbered from 10100) and hands CError's
// formatter (0x44C210); its messages go to the shell (CWReportMessage). The functions carry no
// assert, so b137's file name is not known; they sit between CPreprocessor.c and CLoadAndCache.c in
// b137. Functions are in link order.
#include "compiler/mwcc_core.h"
#include "driver/COSToolsCLT.h"
#include "driver/CWPlugins.h"
#include "driver/CWPluginsPrivate.h"
#include "compiler/CParser.h"
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern CW_CALLBACK CWFreeMemory(CWPluginContext context, void* ptr, Boolean isPermanent);

// formats a message (fmt NULL: frees buf)
typedef char* (*ARMMessageHandler)(char* buf, SInt32 size, const char* fmt, va_list ap);
// FALSE: the message is not reported
typedef Boolean (*ARMMessageFilter)(SInt32 kind, SInt32 id, const CWMessageRef* ref);

// a message turned off (#pragma warning off)
typedef struct ARMMessageOff {
    SInt32 index;
    struct ARMMessageOff* next; // +4
} ARMMessageOff;

typedef struct ARMMessages {
    CWPluginContext context;
    void* unk4; // jmp_buf*: where a fatal message returns to
    void* handler; // +0x08: ARMMessageHandler
    void* unkC; // ARMMessageFilter
    SInt32 base; // +0x10: 10000, the string list
    SInt32 unk14; // 100: message 1's string in it, less 1
    SInt32 unk18; // 10099: message 1's number, less 1
    SInt32 first; // +0x1C: 1
    SInt32 count; // +0x20: 463
    SInt32 unk24; // the fatal error's message (its text heads an internal error)
    SInt32 unk28; // too many errors
    ARMMessageOff* unk2C; // the messages turned off
} ARMMessages; // 0x30

SInt32 b137_data_0063A120;

// 0x473E00
void b137_func_00473E00(void) {
    b137_data_0063A120 = 0;
}

// 0x473E20
void* b137_func_00473E20(
    CWPluginContext context,
    SInt32 base,
    SInt32 first,
    SInt32 count,
    SInt32 unk14,
    SInt32 unk18,
    SInt32 extra,
    SInt32 unk24,
    SInt32 unk28
) {
    ARMMessages* m;

    if (!context) {
        return NULL;
    }
    if (CWAllocateMemory(context, sizeof(ARMMessages), 0, (void**)&m)) {
        return NULL;
    }
    m->context = context;
    m->unk4 = NULL;
    m->handler = NULL;
    m->unkC = NULL;
    m->base = base;
    m->unk14 = unk14;
    m->unk18 = unk18;
    m->first = first;
    m->count = count;
    m->unk24 = unk24;
    m->unk28 = unk28;
    m->unk2C = NULL;
    copts.unk05A += extra;
    return m;
}

// 0x473EE0
void b137_func_00473EE0(void* messages, void* value) {
    if (!messages) {
        return;
    }
    ((ARMMessages*)messages)->unk4 = value;
}

// 0x473F00
void b137_func_00473F00(void* messages) {
    if (!messages) {
        return;
    }
    ((ARMMessages*)messages)->unk4 = NULL;
}

// 0x473F20
void* b137_func_00473F20(void* messages, void* value) {
    void* old;

    if (messages) {
        old = ((ARMMessages*)messages)->unk4;
        ((ARMMessages*)messages)->unk4 = value;
        return old;
    }
    return NULL;
}

// 0x473F40: the message handler
void* b137_func_00473F40(void* messages, void* handler) {
    void* old;

    if (messages) {
        old = ((ARMMessages*)messages)->handler;
        ((ARMMessages*)messages)->handler = handler;
        return old;
    }
    return NULL;
}

// 0x473F60
void* b137_func_00473F60(void* messages, void* value) {
    void* old;

    if (messages) {
        old = ((ARMMessages*)messages)->unkC;
        ((ARMMessages*)messages)->unkC = value;
        return old;
    }
    return NULL;
}

// 0x473F80
void b137_func_00473F80(void** messages) {
    ARMMessages* m;

    if (!messages || !(m = *messages)) {
        return;
    }
    CWFreeMemory(m->context, m, 0);
    *messages = NULL;
}

static char msg_string[0x100]; // 0x607A48

SInt32 msg_index(void* messages, SInt32 number);
SInt32 msg_number(void* messages, SInt32 id);
Boolean msg_is_off(void* messages, SInt32 index);

// 0x473FB0: message id's text
const char* msg_string_of(void* messages, SInt32 id) {
    ARMMessages* m = messages;

    if (!m) {
        msg_string[0] = 0;
    } else if (id < m->first || id >= m->count) {
        sprintf(msg_string, "*** Internal error:  message %d out of range", id);
    } else {
        COS_GetString(msg_string, m->base, m->unk14 + id);
    }
    return msg_string;
}

// 0x474020: fmt in buf with each %m the text of the message the next argument names
static char* msg_expand(void* messages, char* buf, UInt32 size, const char* fmt, va_list* ap) {
    char* p;
    const char* text;
    UInt32 n;

    if (!messages) {
        return "";
    }
    strcpy(buf, fmt);
    for (p = strstr(buf, "%m"); p; p = strstr(buf, "%m")) {
        text = msg_string_of(messages, va_arg(*ap, SInt32));
        n = strlen(text);
        if (strlen(buf) + n - 2 > size) {
            n = size - strlen(buf) + 2;
        }
        memmove(p + n, p + 2, strlen(p + 2) + 1);
        memcpy(p, text, n);
    }
    return buf;
}

// 0x474110: a message formatted, in buf if it fits (else allocated: msg_free)
char* msg_vformat(void* messages, char* buf, SInt32 size, const char* fmt, va_list ap) {
    ARMMessages* m = messages;
    char fmtbuf[0x400];
    char* out;
    int n;
#if MWCCPSP_NATIVE
    va_list args;
    va_list tmp;
#endif

    if (!m) {
        return "";
    }
    if (!fmt) {
        return NULL;
    }
#if MWCCPSP_NATIVE
    va_copy(args, ap);
    fmt = msg_expand(m, fmtbuf, sizeof(fmtbuf), fmt, &args);
    if (m->handler) {
        out = ((ARMMessageHandler)m->handler)(buf, size, fmt, args);
        va_end(args);
        return out;
    }
#else
    fmt = msg_expand(m, fmtbuf, sizeof(fmtbuf), fmt, &ap);
    if (m->handler) {
        return ((ARMMessageHandler)m->handler)(buf, size, fmt, ap);
    }
#endif
    out = NULL;
    for (;;) {
#if MWCCPSP_NATIVE
        va_copy(tmp, args);
        n = vsnprintf(buf, size, fmt, tmp);
        va_end(tmp);
#else
        n = vsnprintf(buf, size, fmt, ap);
#endif
        if (n != -1 && n <= size) {
            break;
        }
        size = n == -1 ? size * 2 : n + 1;
        buf = out = realloc(out, size);
    }
#if MWCCPSP_NATIVE
    va_end(args);
#endif
    return buf;
}

// 0x4741F0
char* msg_format(void* messages, char* buf, SInt32 size, const char* fmt, ...) {
    va_list ap;
    char* out;

    va_start(ap, fmt);
    out = msg_vformat(messages, buf, size, fmt, ap);
    va_end(ap);
    return out;
}

// 0x474230: a text msg_vformat allocated freed
void msg_free(void* messages, char* text) {
    ARMMessages* m = messages;

    if (m && text) {
        if (m->handler) {
            ((ARMMessageHandler)m->handler)(text, 0, NULL, NULL);
        } else {
            free(text);
        }
    }
}

// 0x474260: the compile ends (a fatal message)
void msg_abort(void* messages) {
    ARMMessages* m = messages;

    if (m && m->unk4) {
        longjmp(*(jmp_buf*)m->unk4, -1);
    }
}

// 0x474280: an internal error (fatal: reported, after the fatal error's text, and the compile ends);
// its first argument is the message's second line
void msg_internal(void* messages, int fatal, const char* fmt, ...) {
    ARMMessages* m = messages;
    char text[0x1000];
    char extra[0x1000];
    va_list ap;
    const char* line2;

    if (!m) {
        return;
    }
    va_start(ap, fmt);
    if (fmt) {
        extra[0] = '\n';
        vsnprintf(extra + 1, sizeof(extra) - 1, fmt, ap);
    } else {
        extra[0] = 0;
    }
    va_end(ap);
    if (fatal) {
        strcpy(text, msg_string_of(m, m->unk24));
    } else {
        text[0] = 0;
    }
    strncat(text, extra, sizeof(text) - strlen(extra));
    if (fatal) {
        va_start(ap, fmt);
        line2 = va_arg(ap, const char*);
        va_end(ap);
        CWReportMessage(
            m->context,
            NULL,
            text,
            line2,
            fatal ? messagetypeError : messagetypeInfo,
            msg_number(m, m->unk24)
        );
    }
    if (fatal) {
        msg_abort(m);
    }
}

// 0x4743C0: another error may be reported (at the maximum: too many errors, and the compile ends)
static Boolean msg_counterror(ARMMessages* m) {
    if (!m) {
        return TRUE;
    }
    if (copts.unk05A && b137_data_0063A120 == copts.unk05A) {
        CWReportMessage(
            m->context,
            NULL,
            msg_string_of(m, m->unk28),
            NULL,
            messagetypeError,
            msg_number(m, m->unk28)
        );
        if (m->unk4) {
            b137_data_0063A120 = 0;
            longjmp(*(jmp_buf*)m->unk4, 1);
        }
    }
    return !(copts.unk05A && b137_data_0063A120 >= copts.unk05A);
}

// 0x474440: a message reported (kind: 0 information, 1 warning, 2 error; id: its message, its
// number when ap is NULL); FALSE when it is not
Boolean msg_vreport(
    void* messages,
    SInt32 kind,
    const CWMessageRef* ref,
    const char* line2,
    SInt32 id,
    const char* fmt,
    va_list ap
) {
    ARMMessages* m = messages;
    char numbered[0x100];
    char buf[0x100];
    const char* text;
    char* msg;
    SInt32 number;
    CWResult result;
    ARMMessageHandler handler;

    if (!m) {
        return FALSE;
    }
    if (kind == messagetypeWarning && copts.supress_warnings) {
        return FALSE;
    }
    number = ap ? msg_number(m, id) : id;
    if (kind == messagetypeWarning && msg_is_off(m, msg_index(m, number))) {
        return FALSE;
    }
    if (kind == messagetypeWarning && copts.warningerrors) {
        kind = messagetypeError;
    }
    if (m->unkC && !((ARMMessageFilter)m->unkC)(kind, id, ref)) {
        return FALSE;
    }
    if (kind == messagetypeError) {
        if (!msg_counterror(m)) {
            return FALSE;
        }
        b137_data_0063A120++;
    }
    if (copts.showmessagenumber && id) {
        handler = (ARMMessageHandler)b137_func_00473F40(m, NULL);
        text = msg_format(m, numbered, sizeof(numbered), "(%5d) %s", number, fmt);
        b137_func_00473F40(m, (void*)handler);
    } else {
        text = fmt;
    }
    msg = ap ? msg_vformat(m, buf, sizeof(buf), text, ap) : (char*)text;
    result = CWReportMessage(m->context, ref, msg, line2, kind, number);
    if (msg != fmt && msg != buf) {
        msg_free(m, msg);
    }
    if (text != fmt && text != numbered) {
        msg_free(m, (char*)text);
    }
    if (result) {
        if (id != m->unk24) {
            msg_abort(m);
        }
        return FALSE;
    }
    return TRUE;
}

// 0x474690
Boolean msg_vreport2(
    void* messages,
    SInt32 kind,
    const CWMessageRef* ref,
    const char* line2,
    SInt32 id,
    const char* fmt,
    va_list ap
) {
    return msg_vreport(messages, kind, ref, line2, id, fmt, ap);
}

// 0x4746C0: message id, its text the format
Boolean msg_vreport_id(
    void* messages, SInt32 kind, const CWMessageRef* ref, const char* line2, SInt32 id, va_list ap
) {
    return msg_vreport(messages, kind, ref, line2, id, msg_string_of(messages, id), ap);
}

// 0x474700: a message of no place
Boolean b137_func_00474700(void* messages, SInt32 kind, SInt32 id, const char* fmt, ...) {
    va_list ap;
    Boolean result;

    va_start(ap, fmt);
    result = msg_vreport(messages, kind, NULL, NULL, id, fmt, ap);
    va_end(ap);
    return result;
}

// 0x474740: message id at ref
Boolean msg_report_id(
    void* messages, SInt32 kind, const CWMessageRef* ref, const char* line2, SInt32 id, ...
) {
    va_list ap;
    Boolean result;

    va_start(ap, id);
    result = msg_vreport(messages, kind, ref, line2, id, msg_string_of(messages, id), ap);
    va_end(ap);
    return result;
}

// 0x474790: message id of no place
Boolean b137_func_00474790(void* messages, SInt32 kind, SInt32 id, ...) {
    va_list ap;
    Boolean result;

    va_start(ap, id);
    result = msg_vreport(messages, kind, NULL, NULL, id, msg_string_of(messages, id), ap);
    va_end(ap);
    return result;
}

// 0x4747E0: a message's number as its index (-1: not one of the table's)
SInt32 msg_index(void* messages, SInt32 number) {
    ARMMessages* m = messages;

    if (!m) {
        return -1;
    }
    if (number < m->unk18 + m->first || number > m->unk18 + m->count) {
        return -1;
    }
    return number - m->unk18;
}

// 0x474820: and a message's index as its number
SInt32 msg_number(void* messages, SInt32 id) {
    ARMMessages* m = messages;

    if (!m) {
        return -1;
    }
    if (id < m->first || id > m->count) {
        return -1;
    }
    return id + m->unk18;
}

// 0x474850: a message turned off (off) or on again; TRUE when it was found
Boolean msg_set_off(void* messages, SInt32 index, Boolean off) {
    ARMMessages* m = messages;
    ARMMessageOff* prev;
    ARMMessageOff* scan;
    ARMMessageOff* next;

    if (!m || index < m->first || index > m->count) {
        return FALSE;
    }
    prev = NULL;
    for (scan = m->unk2C; scan; prev = scan, scan = scan->next) {
        if (scan->index == index) {
            if (off) {
                return TRUE;
            }
            next = scan->next;
            CWFreeMemory(m->context, scan, 0);
            if (prev) {
                prev->next = next;
            } else {
                m->unk2C = next;
            }
            return TRUE;
        }
    }
    if (off && !CWAllocateMemory(m->context, sizeof(ARMMessageOff), 0, (void**)&scan)) {
        scan->index = index;
        scan->next = m->unk2C;
        m->unk2C = scan;
    }
    return FALSE;
}

// 0x474920: the message is turned off
Boolean msg_is_off(void* messages, SInt32 index) {
    ARMMessages* m = messages;
    ARMMessageOff* scan;

    if (!m || index < m->first || index > m->count) {
        return FALSE;
    }
    for (scan = m->unk2C; scan; scan = scan->next) {
        if (scan->index == index) {
            return TRUE;
        }
    }
    return FALSE;
}
