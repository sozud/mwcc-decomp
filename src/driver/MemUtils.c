#include "driver/MemUtils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if MWCC_ARM
// mwccarm allocates from the Win32 heap: zero-filled GlobalAlloc blocks, GlobalReAlloc and
// GlobalFree in place of MSL's malloc, realloc and free
#include "compiler/win32.h"

void* __stdcall xmalloc(const char* what, int size) {
    void* ret;

    ret = GlobalAlloc(GMEM_ZEROINIT, size);
    if (!ret) {
        fprintf(
            stderr,
            "*** Out of memory when allocating %d bytes%s%s",
            size,
            what ? " for " : "",
            what ? what : ""
        );
        exit(-23);
        return NULL;
    }

    return ret;
}

// the block is zero-filled already
void* __stdcall xcalloc(const char* what, int size) {
    void* ret;

    ret = GlobalAlloc(GMEM_ZEROINIT, size);
    if (!ret) {
        fprintf(
            stderr,
            "*** Out of memory when allocating %d bytes%s%s",
            size,
            what ? " for " : "",
            what ? what : ""
        );
        exit(-23);
        return NULL;
    }

    return ret;
}

// a zero-filled block without the out-of-memory check; b137 has two identical copies, the
// first called by Memory.c's handles (names not known)
void* __stdcall xglobalalloc(int size) {
    return GlobalAlloc(GMEM_ZEROINIT, size);
}

void* __stdcall xglobalalloc2(int size) {
    return GlobalAlloc(GMEM_ZEROINIT, size);
}

void* __stdcall xrealloc(const char* what, void* old, int size) {
    void* ret;

    if (old) {
        ret = GlobalReAlloc(old, size, GMEM_MOVEABLE);
    } else {
        ret = GlobalAlloc(GMEM_ZEROINIT, size);
    }
    if (!ret) {
        fprintf(
            stderr,
            "*** Out of memory when resizing buffer to %d bytes%s%s",
            size,
            what ? " for " : "",
            what ? what : ""
        );
        exit(-23);
        return NULL;
    }

    return ret;
}

char* __stdcall xstrdup(const char* str) {
    return strcpy(xmalloc(NULL, strlen(str) + 1), str);
}

void __stdcall xfree(void* ptr) {
    if (ptr) {
        GlobalFree(ptr);
    }
}
#else

#if OLD_IS(OLD_233)
void* MEMUTILS_CC xmalloc(const char* what, int size) {
#else
void* __stdcall xmalloc(const char* what, int size) {
#endif
    void* ret;

    ret = malloc(size ? size : 1);
    if (!ret) {
        fprintf(
            stderr,
            "*** Out of memory when allocating %d bytes%s%s",
            size,
            what ? " for " : "",
            what ? what : ""
        );
        exit(-23);
        return NULL;
    }

    return ret;
}

#if OLD_IS(OLD_233)
void* MEMUTILS_CC xcalloc(const char* what, int size) {
#else
void* __stdcall xcalloc(const char* what, int size) {
#endif
    void* ret;

    ret = xmalloc(what, size);
    memset(ret, 0, size);
    return ret;
}

#if OLD_IS(OLD_233)
void* MEMUTILS_CC xrealloc(const char* what, void* old, int size) {
#else
void* __stdcall xrealloc(const char* what, void* old, int size) {
#endif
    void* ret;

    ret = realloc(old, size ? size : 1);
    if (!ret) {
        fprintf(
            stderr,
            "*** Out of memory when resizing buffer to %d bytes%s%s",
            size,
            what ? " for " : "",
            what ? what : ""
        );
        exit(-23);
        return NULL;
    }

    return ret;
}

#if OLD_IS(OLD_233)
char* MEMUTILS_CC xstrdup(const char* str) {
#else
char* __stdcall xstrdup(const char* str) {
#endif
    return strcpy(xmalloc(NULL, strlen(str) + 1), str);
}

#if OLD_IS(OLD_233)
void MEMUTILS_CC xfree(void* ptr) {
#else
void __stdcall xfree(void* ptr) {
#endif
    if (ptr) {
        free(ptr);
    }
}
#endif
