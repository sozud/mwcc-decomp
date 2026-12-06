#include "compiler/mwcc_core.h"
// POSIX versions of the Win32 calls the 3.0.1 driver makes (native build
// only). Only what a command-line compile needs is real: files,
// directories, the current directory, times and memory. Processes,
// resources and version info report failure.
//
// File handles are small integers (fd + HANDLE_BASE) because the driver keeps
// them in an int (MsDos.c: *ref = (int)CreateFileA(...)).

#define __declspec(x)
#include "compiler/common.h"
#include "compiler/win32.h"
#if MWCCPSP
#include "compiler/winreg.h"
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef __APPLE__
#define st_atimespec st_atim
#define st_mtimespec st_mtim
#define st_ctimespec st_ctim
#endif

#define HANDLE_BASE 0x100
#define FD_OF(h) ((int)(intptr_t)(h) - HANDLE_BASE)
#define HANDLE_OF(fd) ((HANDLE)(intptr_t)((fd) + HANDLE_BASE))

static DWORD last_error;

static DWORD win32_error(int e) {
    switch (e) {
#if MWCC_OLD
        case 0:
            return 0;
        case ENOENT:
            return 2; // ERROR_FILE_NOT_FOUND
        case ENOTDIR:
            return 3; // ERROR_PATH_NOT_FOUND
        case EMFILE:
            return 4; // ERROR_TOO_MANY_OPEN_FILES
#else
        case 0:
            return 0;
        case ENOENT:
            return 2; // ERROR_FILE_NOT_FOUND
        case ENOTDIR:
            return 3; // ERROR_PATH_NOT_FOUND
        case EMFILE:
            return 4; // ERROR_TOO_MANY_OPEN_FILES
#endif
        case EACCES:
#if MWCC_OLD
        case EPERM:
            return 5; // ERROR_ACCESS_DENIED
        case EBADF:
            return 6; // ERROR_INVALID_HANDLE
        case ENOMEM:
            return 8; // ERROR_NOT_ENOUGH_MEMORY
        case EEXIST:
            return 80; // ERROR_FILE_EXISTS
        case ENOSPC:
            return 112; // ERROR_DISK_FULL
        case ENAMETOOLONG:
            return 206;
        default:
            return 31; // ERROR_GEN_FAILURE
#else
        case EPERM:
            return 5; // ERROR_ACCESS_DENIED
        case EBADF:
            return 6; // ERROR_INVALID_HANDLE
        case ENOMEM:
            return 8; // ERROR_NOT_ENOUGH_MEMORY
        case EEXIST:
            return 80; // ERROR_FILE_EXISTS
        case ENOSPC:
            return 112; // ERROR_DISK_FULL
        case ENAMETOOLONG:
            return 206;
        default:
            return 31; // ERROR_GEN_FAILURE
#endif
    }
}

static BOOL fail(void) {
    last_error = win32_error(errno);
    return FALSE;
}

// Windows paths (backslashes, drive letters) as POSIX paths
static const char* posix_path(const char* path, char* buf) {
    size_t i;

    if (((path[0] | 0x20) >= 'a' && (path[0] | 0x20) <= 'z') && path[1] == ':') {
        path += 2; // a drive letter from the Windows-style driver code
    }
    for (i = 0; path[i] && i < PATH_MAX - 1; i++) {
        buf[i] = path[i] == '\\' ? '/' : path[i];
    }
    buf[i] = 0;
    return buf;
}

// POSIX paths back to the driver's Windows style
// fopen for code that opens a path built with Windows separators (CLIO.c)
FILE* win32_fopen(const char* path, const char* mode) {
    char buf[PATH_MAX];
    return fopen(posix_path(path, buf), mode);
}

static void windows_path(char* p) {
    for (; *p; p++) {
        if (*p == '/') {
            *p = '\\';
        }
    }
}

// MWCC_DRIVE=Z: absolute paths carry that drive letter, as the original sees
// them under wibo (Z:\...); objects name their source files by such paths.
// b52 takes Z: by default (MWCC_DRIVE= for none): its tests compare against
// the original under wibo
static void windows_absolute_path(char* p, size_t size) {
    const char* drive = getenv("MWCC_DRIVE");
    size_t n;

#if MWCC_OLD_LATE
    if (!drive) {
        drive = "Z";
    }
#endif

    windows_path(p);
    if (drive && drive[0] && p[0] == '\\' && (n = strlen(p)) + 3 <= size) {
        memmove(p + 2, p, n + 1);
        p[0] = drive[0];
        p[1] = ':';
    }
}

// the MSL assertion handler (3.0.1's four-argument form)
#if MWCC_OLD
void __assertion_failed(
    char const* condition, char const* filename, char const* funcname, int lineno
) {
#else
void __assertion_failed(
    char const* condition, char const* filename, char const* funcname, int lineno
) {
#endif
    fprintf(stderr, "Assertion (%s) failed in \"%s\" on line %d\n", condition, filename, lineno);
    abort();
}

DWORD __stdcall GetLastError(void) {
    return last_error;
}

// the Win32 environment block: "NAME=value\0" strings ending in an empty one
extern char** environ;

LPSTR __stdcall GetEnvironmentStrings(void) {
    size_t size;
    char** e;
    char* block;
    char* p;

    size = 1;
    for (e = environ; *e; e++) {
        size += strlen(*e) + 1;
    }
    block = malloc(size);
    if (!block) {
        return NULL;
    }
    p = block;
    for (e = environ; *e; e++) {
        strcpy(p, *e);
        p += strlen(*e) + 1;
    }
    *p = 0;
    return block;
}

BOOL __stdcall FreeEnvironmentStringsA(LPSTR lpszEnvironmentBlock) {
    free(lpszEnvironmentBlock);
    return TRUE;
}

HANDLE __stdcall CreateFileA(
#if MWCC_OLD
    LPCSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile
#else
    LPCSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile
#endif
) {
    char buf[PATH_MAX];
    int flags;
    int fd;

    if ((dwDesiredAccess & GENERIC_READ) && (dwDesiredAccess & GENERIC_WRITE)) {
        flags = O_RDWR;
    } else if (dwDesiredAccess & GENERIC_WRITE) {
        flags = O_WRONLY;
    } else {
        flags = O_RDONLY;
    }
    switch (dwCreationDisposition) {
#if MWCC_OLD
        case 1:
            flags |= O_CREAT | O_EXCL;
            break; // CREATE_NEW
        case 2:
            flags |= O_CREAT | O_TRUNC;
            break; // CREATE_ALWAYS
        case 4:
            flags |= O_CREAT;
            break; // OPEN_ALWAYS
        case 5:
            flags |= O_TRUNC;
            break; // TRUNCATE_EXISTING
        default:
            break; // OPEN_EXISTING
#else
        case 1:
            flags |= O_CREAT | O_EXCL;
            break; // CREATE_NEW
        case 2:
            flags |= O_CREAT | O_TRUNC;
            break; // CREATE_ALWAYS
        case 4:
            flags |= O_CREAT;
            break; // OPEN_ALWAYS
        case 5:
            flags |= O_TRUNC;
            break; // TRUNCATE_EXISTING
        default:
            break; // OPEN_EXISTING
#endif
    }
    fd = open(posix_path(lpFileName, buf), flags, 0666);
    if (fd < 0) {
        fail();
        return INVALID_HANDLE_VALUE;
    }
    last_error = 0;
    return HANDLE_OF(fd);
}

// a file mapping is a handle of its own on the file (CloseHandle closes it); its views are mmap'd
typedef struct MappedView {
    struct MappedView* next;
    void* addr;
    size_t size;
} MappedView;
static MappedView* mapped_views;

HANDLE __stdcall CreateFileMappingA(
    HANDLE hFile,
    LPSECURITY_ATTRIBUTES lpFileMappingAttributes,
    DWORD flProtect,
    DWORD dwMaximumSizeHigh,
    DWORD dwMaximumSizeLow,
    LPCSTR lpName
) {
    int fd = dup(FD_OF(hFile));

    if (fd < 0) {
        fail();
        return NULL;
    }
    last_error = 0;
    return HANDLE_OF(fd);
}

LPVOID __stdcall MapViewOfFile(
    HANDLE hFileMappingObject,
    DWORD dwDesiredAccess,
    DWORD dwFileOffsetHigh,
    DWORD dwFileOffsetLow,
    DWORD dwNumberOfBytesToMap
) {
    MappedView* view;
    struct stat st;
    size_t size;
    void* p;

    size = dwNumberOfBytesToMap;
    if (!size) {
        if (fstat(FD_OF(hFileMappingObject), &st) < 0) {
            fail();
            return NULL;
        }
        size = st.st_size - dwFileOffsetLow;
    }
    // FILE_MAP_WRITE (2) maps the file shared and writable
    p = mmap(
        NULL,
        size ? size : 1,
        (dwDesiredAccess & 2) ? PROT_READ | PROT_WRITE : PROT_READ,
        (dwDesiredAccess & 2) ? MAP_SHARED : MAP_PRIVATE,
        FD_OF(hFileMappingObject),
        dwFileOffsetLow
    );
    if (p == MAP_FAILED || !(view = malloc(sizeof(MappedView)))) {
        if (p != MAP_FAILED) {
            munmap(p, size ? size : 1);
        }
        fail();
        return NULL;
    }
    view->addr = p;
    view->size = size ? size : 1;
    view->next = mapped_views;
    mapped_views = view;
    last_error = 0;
    return p;
}

BOOL __stdcall UnmapViewOfFile(LPCVOID lpBaseAddress) {
    MappedView** link;
    MappedView* view;

    for (link = &mapped_views; (view = *link); link = &view->next) {
        if (view->addr == lpBaseAddress) {
            *link = view->next;
            munmap(view->addr, view->size);
            free(view);
            return TRUE;
        }
    }
    last_error = ERROR_INVALID_PARAMETER;
    return FALSE;
}

BOOL __stdcall CloseHandle(HANDLE hObject) {
    if (close(FD_OF(hObject)) < 0) {
        return fail();
    }
    return TRUE;
}

BOOL __stdcall ReadFile(
#if MWCC_OLD
    HANDLE hFile,
    LPVOID lpBuffer,
    DWORD nNumberOfBytesToRead,
    LPDWORD lpNumberOfBytesRead,
    LPOVERLAPPED lpOverlapped
#else
    HANDLE hFile,
    LPVOID lpBuffer,
    DWORD nNumberOfBytesToRead,
    LPDWORD lpNumberOfBytesRead,
    LPOVERLAPPED lpOverlapped
#endif
) {
    ssize_t n = read(FD_OF(hFile), lpBuffer, nNumberOfBytesToRead);
    if (n < 0) {
        if (lpNumberOfBytesRead) {
            *lpNumberOfBytesRead = 0;
        }
        return fail();
    }
    if (lpNumberOfBytesRead) {
        *lpNumberOfBytesRead = (DWORD)n;
    }
    return TRUE;
}

BOOL __stdcall WriteFile(
#if MWCC_OLD
    HANDLE hFile,
    LPCVOID lpBuffer,
    DWORD nNumberOfBytesToWrite,
    LPDWORD lpNumberOfBytesWritten,
#else
    HANDLE hFile,
    LPCVOID lpBuffer,
    DWORD nNumberOfBytesToWrite,
    LPDWORD lpNumberOfBytesWritten,
#endif
    LPOVERLAPPED lpOverlapped
) {
    ssize_t n = write(FD_OF(hFile), lpBuffer, nNumberOfBytesToWrite);
    if (n < 0) {
        if (lpNumberOfBytesWritten) {
            *lpNumberOfBytesWritten = 0;
        }
        return fail();
    }
    if (lpNumberOfBytesWritten) {
        *lpNumberOfBytesWritten = (DWORD)n;
    }
    return TRUE;
}

DWORD __stdcall GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh) {
    struct stat st;

    if (fstat(FD_OF(hFile), &st) < 0) {
        fail();
        return 0xFFFFFFFF;
    }
    if (lpFileSizeHigh) {
        *lpFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
    }
    return (DWORD)st.st_size;
}

#if MWCC_OLD
DWORD __stdcall SetFilePointer(
    HANDLE hFile, LONG lDistanceToMove, PLONG lpDistanceToMoveHigh, DWORD dwMoveMethod
) {
#else
DWORD __stdcall SetFilePointer(
    HANDLE hFile, LONG lDistanceToMove, PLONG lpDistanceToMoveHigh, DWORD dwMoveMethod
) {
#endif
    off_t off = lDistanceToMove;
    off_t r;

    if (lpDistanceToMoveHigh) {
        off = ((off_t)*lpDistanceToMoveHigh << 32) | (UInt32)lDistanceToMove;
    }
#if MWCC_OLD
    r = lseek(
        FD_OF(hFile),
        off,
        dwMoveMethod == 0       ? SEEK_SET
            : dwMoveMethod == 1 ? SEEK_CUR
                                : SEEK_END
    );
#else
    r = lseek(
        FD_OF(hFile),
        off,
        dwMoveMethod == 0       ? SEEK_SET
            : dwMoveMethod == 1 ? SEEK_CUR
                                : SEEK_END
    );
#endif
    if (r < 0) {
        fail();
        return 0xFFFFFFFF;
    }
    if (lpDistanceToMoveHigh) {
        *lpDistanceToMoveHigh = (LONG)(r >> 32);
    }
    return (DWORD)r;
}

BOOL __stdcall SetEndOfFile(HANDLE hFile) {
    off_t here = lseek(FD_OF(hFile), 0, SEEK_CUR);
    if (here < 0 || ftruncate(FD_OF(hFile), here) < 0) {
        return fail();
    }
    return TRUE;
}

// FILETIME: 100 ns units since 1601-01-01
#define EPOCH_DIFF 116444736000000000ULL

static void to_filetime(time_t t, long nsec, FILETIME* ft) {
    uint64_t v = (uint64_t)t * 10000000ULL + (uint64_t)nsec / 100 + EPOCH_DIFF;
    ft->dwLowDateTime = (DWORD)v;
    ft->dwHighDateTime = (DWORD)(v >> 32);
}

BOOL __stdcall GetFileTime(
    HANDLE hFile, LPFILETIME lpCreationTime, LPFILETIME lpLastAccessTime, LPFILETIME lpLastWriteTime
) {
    struct stat st;

    if (fstat(FD_OF(hFile), &st) < 0) {
        return fail();
    }
    if (lpCreationTime) {
        to_filetime(st.st_ctimespec.tv_sec, st.st_ctimespec.tv_nsec, lpCreationTime);
    }
    if (lpLastAccessTime) {
        to_filetime(st.st_atimespec.tv_sec, st.st_atimespec.tv_nsec, lpLastAccessTime);
    }
    if (lpLastWriteTime) {
        to_filetime(st.st_mtimespec.tv_sec, st.st_mtimespec.tv_nsec, lpLastWriteTime);
    }
    return TRUE;
}

BOOL __stdcall SetFileTime(
#if MWCC_OLD
    HANDLE hFile,
    const FILETIME* lpCreationTime,
    const FILETIME* lpLastAccessTime,
    const FILETIME* lpLastWriteTime
#else
    HANDLE hFile,
    const FILETIME* lpCreationTime,
    const FILETIME* lpLastAccessTime,
    const FILETIME* lpLastWriteTime
#endif
) {
    return TRUE; // modification times are not part of the output
}

DWORD __stdcall GetFileAttributesA(LPCSTR lpFileName) {
    char buf[PATH_MAX];
    struct stat st;

    if (stat(posix_path(lpFileName, buf), &st) < 0) {
        fail();
        return 0xFFFFFFFF;
    }
    return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

BOOL __stdcall SetFileAttributesA(LPCSTR lpFileName, DWORD dwFileAttributes) {
    return TRUE;
}

BOOL __stdcall DeleteFileA(LPCSTR lpFileName) {
    char buf[PATH_MAX];
    return unlink(posix_path(lpFileName, buf)) < 0 ? fail() : TRUE;
}

BOOL __stdcall MoveFileA(LPCSTR lpExistingFileName, LPCSTR lpNewFileName) {
    char from[PATH_MAX];
    char to[PATH_MAX];
    struct stat st;

    posix_path(lpExistingFileName, from);
    posix_path(lpNewFileName, to);
    if (stat(to, &st) == 0) { // MoveFile fails when the target exists
        errno = EEXIST;
        return fail();
    }
    return rename(from, to) < 0 ? fail() : TRUE;
}

BOOL __stdcall CreateDirectoryA(LPCSTR lpPathName, LPSECURITY_ATTRIBUTES lpSecurityAttributes) {
    char buf[PATH_MAX];
    return mkdir(posix_path(lpPathName, buf), 0777) < 0 ? fail() : TRUE;
}

BOOL __stdcall RemoveDirectoryA(LPCSTR lpPathName) {
    char buf[PATH_MAX];
    return rmdir(posix_path(lpPathName, buf)) < 0 ? fail() : TRUE;
}

DWORD __stdcall GetCurrentDirectoryA(DWORD nBufferLength, LPSTR lpBuffer) {
    char buf[PATH_MAX];
    size_t n;

    if (!getcwd(buf, sizeof(buf) - 2)) {
        fail();
        return 0;
    }
    windows_absolute_path(buf, sizeof(buf));
    n = strlen(buf);
    if (n + 1 > nBufferLength) {
        return (DWORD)(n + 1);
    }
    memcpy(lpBuffer, buf, n + 1);
    return (DWORD)n;
}

// an absolute POSIX path without "." and ".." components (as Windows'
// GetFullPathName gives them)
static void collapse_dots(char* path) {
    char* parts[PATH_MAX / 2];
    int n = 0;
    char* p = path + 1;
    char* q;
    char out[PATH_MAX * 2];
    size_t len = 0;
    int i;

    while (*p) {
        q = strchr(p, '/');
        if (q) {
            *q = 0;
        }
        if (!strcmp(p, "..")) {
            if (n) {
                n--;
            }
        } else if (*p && strcmp(p, ".")) {
            parts[n++] = p;
        }
        if (!q) {
            break;
        }
        p = q + 1;
    }
    out[0] = 0;
    for (i = 0; i < n; i++) {
        len += snprintf(out + len, sizeof(out) - len, "/%s", parts[i]);
    }
    if (!n) {
        strcpy(out, "/");
    }
    strcpy(path, out);
}

#if MWCC_OLD
DWORD __stdcall GetFullPathNameA(
    LPCSTR lpFileName, DWORD nBufferLength, LPSTR lpBuffer, LPSTR* lpFilePart
) {
#else
DWORD __stdcall GetFullPathNameA(
    LPCSTR lpFileName, DWORD nBufferLength, LPSTR lpBuffer, LPSTR* lpFilePart
) {
#endif
    char in[PATH_MAX];
    char out[PATH_MAX * 2];
    char* slash;
    size_t n;

    posix_path(lpFileName, in);
    if (in[0] == '/') {
        snprintf(out, sizeof(out), "%s", in);
    } else {
        if (!getcwd(out, PATH_MAX)) {
            fail();
            return 0;
        }
        n = strlen(out);
        snprintf(out + n, sizeof(out) - n, "/%s", in);
    }
    collapse_dots(out);
    windows_absolute_path(out, sizeof(out));
    n = strlen(out);
    if (n + 1 > nBufferLength) {
        return (DWORD)(n + 1);
    }
    memcpy(lpBuffer, out, n + 1);
    if (lpFilePart) {
        slash = strrchr(lpBuffer, '\\');
        *lpFilePart = slash ? slash + 1 : lpBuffer;
    }
    return (DWORD)n;
}

DWORD __stdcall GetShortPathNameA(LPCSTR lpszLongPath, LPSTR lpszShortPath, DWORD cchBuffer) {
    size_t n = strlen(lpszLongPath);
    if (n + 1 > cchBuffer) {
        return (DWORD)(n + 1);
    }
    memcpy(lpszShortPath, lpszLongPath, n + 1);
    return (DWORD)n;
}

// directory searches: "dir/pattern"
typedef struct FindState {
    DIR* dir;
    char dirpath[PATH_MAX];
    char pattern[PATH_MAX];
} FindState;

static BOOL find_next(FindState* fs, LPWIN32_FIND_DATAA data) {
    struct dirent* de;
    struct stat st;
    char full[PATH_MAX * 2];

    while ((de = readdir(fs->dir))) {
        if (fnmatch(fs->pattern, de->d_name, 0) != 0) {
            continue;
        }
        memset(data, 0, sizeof(*data));
        snprintf(full, sizeof(full), "%s/%s", fs->dirpath, de->d_name);
        if (stat(full, &st) == 0) {
#if MWCC_OLD
            data->dwFileAttributes =
                S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
#else
            data->dwFileAttributes =
                S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
#endif
            data->nFileSizeLow = (DWORD)st.st_size;
            data->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
            to_filetime(st.st_mtimespec.tv_sec, st.st_mtimespec.tv_nsec, &data->ftLastWriteTime);
        }
        snprintf(data->cFileName, sizeof(data->cFileName), "%s", de->d_name);
        return TRUE;
    }
    last_error = 18; // ERROR_NO_MORE_FILES
    return FALSE;
}

HANDLE __stdcall FindFirstFileA(LPCSTR lpFileName, LPWIN32_FIND_DATAA lpFindFileData) {
    char buf[PATH_MAX];
    FindState* fs;
    char* slash;

    fs = calloc(1, sizeof(FindState));
    posix_path(lpFileName, buf);
    slash = strrchr(buf, '/');
    if (slash) {
        *slash = 0;
        snprintf(fs->dirpath, sizeof(fs->dirpath), "%s", buf[0] ? buf : "/");
        snprintf(fs->pattern, sizeof(fs->pattern), "%s", slash + 1);
    } else {
        snprintf(fs->dirpath, sizeof(fs->dirpath), ".");
        snprintf(fs->pattern, sizeof(fs->pattern), "%s", buf);
    }
    if (!strcmp(fs->pattern, "*.*")) {
        strcpy(fs->pattern, "*");
    }
    fs->dir = opendir(fs->dirpath);
    if (!fs->dir) {
        fail();
        free(fs);
        return INVALID_HANDLE_VALUE;
    }
    if (!find_next(fs, lpFindFileData)) {
        closedir(fs->dir);
        free(fs);
        return INVALID_HANDLE_VALUE;
    }
    return (HANDLE)fs;
}

BOOL __stdcall FindNextFileA(HANDLE hFindFile, LPWIN32_FIND_DATAA lpFindFileData) {
    return find_next((FindState*)hFindFile, lpFindFileData);
}

BOOL __stdcall FindClose(HANDLE hFindFile) {
    FindState* fs = (FindState*)hFindFile;
    closedir(fs->dir);
    free(fs);
    return TRUE;
}

// standard handles
static HANDLE std_handles[3] = {HANDLE_OF(0), HANDLE_OF(1), HANDLE_OF(2)};

HANDLE __stdcall GetStdHandle(DWORD nStdHandle) {
    switch ((int)nStdHandle) {
#if MWCC_OLD
        case -10:
            return std_handles[0];
        case -11:
            return std_handles[1];
        case -12:
            return std_handles[2];
        default:
            return INVALID_HANDLE_VALUE;
#else
        case -10:
            return std_handles[0];
        case -11:
            return std_handles[1];
        case -12:
            return std_handles[2];
        default:
            return INVALID_HANDLE_VALUE;
#endif
    }
}

BOOL __stdcall SetStdHandle(DWORD nStdHandle, HANDLE hHandle) {
    int which = -10 - (int)nStdHandle;
    if (which < 0 || which > 2) {
        return FALSE;
    }
    // the driver redirects output to a file this way
    if (dup2(FD_OF(hHandle), which) < 0) {
        return fail();
    }
    return TRUE;
}

#if MWCC_OLD
BOOL __stdcall GetConsoleScreenBufferInfo(
    HANDLE hConsoleOutput, PCONSOLE_SCREEN_BUFFER_INFO lpConsoleScreenBufferInfo
) {
#else
BOOL __stdcall GetConsoleScreenBufferInfo(
    HANDLE hConsoleOutput, PCONSOLE_SCREEN_BUFFER_INFO lpConsoleScreenBufferInfo
) {
#endif
    return FALSE; // not a console: no line wrapping
}

BOOL __stdcall SetConsoleCtrlHandler(PHANDLER_ROUTINE HandlerRoutine, BOOL Add) {
    return TRUE;
}

// times
DWORD __stdcall GetTickCount(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (DWORD)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
}

void __stdcall GetSystemTime(LPSYSTEMTIME lpSystemTime) {
    struct timeval tv;
    struct tm tm;

    gettimeofday(&tv, NULL);
    gmtime_r(&tv.tv_sec, &tm);
    lpSystemTime->wYear = tm.tm_year + 1900;
    lpSystemTime->wMonth = tm.tm_mon + 1;
    lpSystemTime->wDayOfWeek = tm.tm_wday;
    lpSystemTime->wDay = tm.tm_mday;
    lpSystemTime->wHour = tm.tm_hour;
    lpSystemTime->wMinute = tm.tm_min;
    lpSystemTime->wSecond = tm.tm_sec;
    lpSystemTime->wMilliseconds = tv.tv_usec / 1000;
}

BOOL __stdcall SystemTimeToFileTime(const SYSTEMTIME* lpSystemTime, LPFILETIME lpFileTime) {
    struct tm tm;
    time_t t;

    memset(&tm, 0, sizeof(tm));
    tm.tm_year = lpSystemTime->wYear - 1900;
    tm.tm_mon = lpSystemTime->wMonth - 1;
    tm.tm_mday = lpSystemTime->wDay;
    tm.tm_hour = lpSystemTime->wHour;
    tm.tm_min = lpSystemTime->wMinute;
    tm.tm_sec = lpSystemTime->wSecond;
    t = timegm(&tm);
    to_filetime(t, lpSystemTime->wMilliseconds * 1000000L, lpFileTime);
    return TRUE;
}

BOOL __stdcall FileTimeToSystemTime(const FILETIME* lpFileTime, LPSYSTEMTIME lpSystemTime) {
    uint64_t v = ((uint64_t)lpFileTime->dwHighDateTime << 32) | lpFileTime->dwLowDateTime;
    time_t t = (time_t)((v - EPOCH_DIFF) / 10000000ULL);
    struct tm tm;

    gmtime_r(&t, &tm);
    lpSystemTime->wYear = tm.tm_year + 1900;
    lpSystemTime->wMonth = tm.tm_mon + 1;
    lpSystemTime->wDayOfWeek = tm.tm_wday;
    lpSystemTime->wDay = tm.tm_mday;
    lpSystemTime->wHour = tm.tm_hour;
    lpSystemTime->wMinute = tm.tm_min;
    lpSystemTime->wSecond = tm.tm_sec;
    lpSystemTime->wMilliseconds = (WORD)((v - EPOCH_DIFF) / 10000ULL % 1000);
    return TRUE;
}

// memory: GMEM_FIXED blocks are plain pointers (MsDos.c's OS handles)
#if MWCC_ARM
// mwccarm's xmalloc and xcalloc (MemUtils.c) and OS handles take zero-filled blocks
// (GMEM_ZEROINIT), and a grown block's new bytes are zero too; the size is kept before the block
HGLOBAL __stdcall GlobalAlloc(UINT uFlags, SIZE_T dwBytes) {
    size_t* p = calloc(1, sizeof(size_t) * 2 + (dwBytes ? dwBytes : 1));
    if (!p) {
        last_error = 8;
        return NULL;
    }
    p[0] = dwBytes;
    return p + 2;
}

HGLOBAL __stdcall GlobalReAlloc(HGLOBAL hMem, SIZE_T dwBytes, UINT uFlags) {
    size_t* p = (size_t*)hMem - 2;
    size_t old = p[0];

    p = realloc(p, sizeof(size_t) * 2 + (dwBytes ? dwBytes : 1));
    if (!p) {
        last_error = 8;
        return NULL;
    }
    if (dwBytes > old) {
        memset((char*)(p + 2) + old, 0, dwBytes - old);
    }
    p[0] = dwBytes;
    return p + 2;
}
#else
HGLOBAL __stdcall GlobalAlloc(UINT uFlags, SIZE_T dwBytes) {
    void* p = malloc(dwBytes ? dwBytes : 1);
    if (!p) {
        last_error = 8;
    }
    return p;
}

HGLOBAL __stdcall GlobalReAlloc(HGLOBAL hMem, SIZE_T dwBytes, UINT uFlags) {
    void* p = realloc(hMem, dwBytes ? dwBytes : 1);
    if (!p) {
        last_error = 8;
    }
    return p;
}
#endif

UINT __stdcall GlobalFlags(HGLOBAL hMem) {
    return hMem ? 0 : GMEM_INVALID_HANDLE;
}

HGLOBAL __stdcall GlobalFree(HGLOBAL hMem) {
#if MWCC_ARM
    if (hMem) {
        free((size_t*)hMem - 2);
    }
#else
    free(hMem);
#endif
    return NULL;
}

// processes, resources, version info and messages: not available natively
BOOL __stdcall CreateProcessA(
#if MWCC_OLD
    LPCSTR lpApplicationName,
    LPSTR lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes,
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles,
    DWORD dwCreationFlags,
    LPVOID lpEnvironment,
    LPCSTR lpCurrentDirectory,
    LPSTARTUPINFOA lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation
#else
    LPCSTR lpApplicationName,
    LPSTR lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes,
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles,
    DWORD dwCreationFlags,
    LPVOID lpEnvironment,
    LPCSTR lpCurrentDirectory,
    LPSTARTUPINFOA lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation
#endif
) {
    last_error = 2;
    return FALSE;
}

DWORD __stdcall WaitForSingleObject(HANDLE hHandle, DWORD dwMilliseconds) {
    return 0xFFFFFFFF;
}

BOOL __stdcall GetExitCodeProcess(HANDLE hProcess, LPDWORD lpExitCode) {
    return FALSE;
}

HMODULE __stdcall GetModuleHandleA(LPCSTR lpModuleName) {
    return NULL;
}

HRSRC __stdcall FindResourceA(HMODULE hModule, LPCSTR lpName, LPCSTR lpType) {
    last_error = 1813; // ERROR_RESOURCE_TYPE_NOT_FOUND
    return NULL;
}

HGLOBAL __stdcall LoadResource(HMODULE hModule, HRSRC hResInfo) {
    return NULL;
}

LPVOID __stdcall LockResource(HGLOBAL hResData) {
    return NULL;
}

DWORD __stdcall SizeofResource(HMODULE hModule, HRSRC hResInfo) {
    return 0;
}

// the exe's string table resources (src/native/strings.c)
typedef struct NativeString {
    unsigned int id;
    const char* text;
} NativeString;
extern const unsigned int native_string_count;
extern const NativeString native_strings[];

int __stdcall LoadStringA(HINSTANCE hInstance, UINT uID, LPSTR lpBuffer, int cchBufferMax) {
    unsigned int lo = 0, hi = native_string_count;
    int n;

    if (cchBufferMax <= 0) {
        return 0;
    }
    lpBuffer[0] = 0;
    while (lo < hi) {
        unsigned int mid = (lo + hi) / 2;
        if (native_strings[mid].id < uID) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == native_string_count || native_strings[lo].id != uID) {
        return 0;
    }
    n = (int)strlen(native_strings[lo].text);
    if (n > cchBufferMax - 1) {
        n = cchBufferMax - 1;
    }
    memcpy(lpBuffer, native_strings[lo].text, n);
    lpBuffer[n] = 0;
    return n;
}

#if MWCC_ARM
// mwccarm: the exe's version resource (VS_FIXEDFILEINFO and its first string table), generated
// into gen/version.c by tools/mwccarm/native_build.py, for GetToolVersionInfo (CLPlugins.c)
typedef struct NativeVersionString {
    const char* key;
    const char* value;
} NativeVersionString;
extern const unsigned int native_version_fixed[13];
extern const NativeVersionString native_version_strings[];
extern const unsigned int native_version_string_count;

DWORD __stdcall GetFileVersionInfoSizeA(LPCSTR lptstrFilename, LPDWORD lpdwHandle) {
    *lpdwHandle = 0;
    return 16;
}

BOOL __stdcall GetFileVersionInfoA(
    LPCSTR lptstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData
) {
    return TRUE;
}

BOOL __stdcall VerQueryValueA(LPCVOID pBlock, LPCSTR lpSubBlock, LPVOID* lplpBuffer, UINT* puLen) {
    static const char prefix[] = "\\StringFileInfo\\040904B0\\";
    unsigned int i;

    if (!strcmp(lpSubBlock, "\\")) {
        *lplpBuffer = (LPVOID)native_version_fixed;
        *puLen = sizeof(native_version_fixed);
        return TRUE;
    }
    if (strncmp(lpSubBlock, prefix, sizeof(prefix) - 1)) {
        return FALSE;
    }
    for (i = 0; i < native_version_string_count; i++) {
        if (!strcmp(lpSubBlock + sizeof(prefix) - 1, native_version_strings[i].key)) {
            *lplpBuffer = (LPVOID)native_version_strings[i].value;
            *puLen = (UINT)strlen(native_version_strings[i].value) + 1;
            return TRUE;
        }
    }
    return FALSE;
}
#else
DWORD __stdcall GetFileVersionInfoSizeA(LPCSTR lptstrFilename, LPDWORD lpdwHandle) {
    return 0;
}

#if MWCC_OLD
BOOL __stdcall GetFileVersionInfoA(
    LPCSTR lptstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData
) {
#else
BOOL __stdcall GetFileVersionInfoA(
    LPCSTR lptstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData
) {
#endif
    return FALSE;
}

BOOL __stdcall VerQueryValueA(LPCVOID pBlock, LPCSTR lpSubBlock, LPVOID* lplpBuffer, UINT* puLen) {
    return FALSE;
}
#endif

DWORD __stdcall FormatMessageA(
#if MWCC_OLD
    DWORD dwFlags,
    LPCVOID lpSource,
    DWORD dwMessageId,
    DWORD dwLanguageId,
    LPSTR lpBuffer,
    DWORD nSize,
    va_list* Arguments
#else
    DWORD dwFlags,
    LPCVOID lpSource,
    DWORD dwMessageId,
    DWORD dwLanguageId,
    LPSTR lpBuffer,
    DWORD nSize,
    va_list* Arguments
#endif
) {
    const char* msg = strerror(EIO);
    size_t n;

    if (!lpBuffer || !nSize) {
        return 0;
    }
    snprintf(lpBuffer, nSize, "error %u (%s)", (unsigned)dwMessageId, msg);
    n = strlen(lpBuffer);
    return (DWORD)n;
}

UINT __stdcall GetSystemDirectoryA(LPSTR lpBuffer, UINT uSize) {
    return (UINT)snprintf(lpBuffer, uSize, "/");
}

UINT __stdcall GetWindowsDirectoryA(LPSTR lpBuffer, UINT uSize) {
    return (UINT)snprintf(lpBuffer, uSize, "/");
}

#if MWCCPSP
LONG __stdcall RegOpenKeyExA(
    HKEY hKey, LPCSTR lpSubKey, DWORD ulOptions, REGSAM samDesired, HKEY* phkResult
) {
    return ERROR_FILE_NOT_FOUND;
}

LONG __stdcall RegQueryValueExA(
    HKEY hKey,
    LPCSTR lpValueName,
    LPDWORD lpReserved,
    LPDWORD lpType,
    LPBYTE lpData,
    LPDWORD lpcbData
) {
    return ERROR_FILE_NOT_FOUND;
}

LONG __stdcall RegCloseKey(HKEY hKey) {
    return ERROR_SUCCESS;
}
#endif

// the Win32 calls src/host/ShiftJIS.c (the native sjiswrap: MWCC_SJIS=1) makes
LPVOID __stdcall VirtualAlloc(
    LPVOID lpAddress, SIZE_T dwSize, DWORD flAllocationType, DWORD flProtect
) {
    return calloc(1, dwSize);
}

void __stdcall SetLastError(DWORD dwErrCode) {
    last_error = dwErrCode;
}

void __stdcall ExitProcess(UINT uExitCode) {
    exit((int)uExitCode);
}

BOOL __stdcall IsDBCSLeadByte(BYTE TestChar) {
    return FALSE; // the driver's code page has no lead bytes unless MWCC_SJIS is set
}

#if MWCCPS2 || MWCC_ARM
// b210's (and mwccarm's) RegisterResource (ClientGlue.c) loads the exe as a library to read
// its string table (LoadStringA above serves it from src/native/ps2/strings.c)
DWORD __stdcall GetModuleFileNameA(HMODULE hModule, LPSTR lpFilename, DWORD nSize) {
#if MWCC_ARM
    return (DWORD)snprintf(lpFilename, nSize, "mwccarm.exe");
#else
    return (DWORD)snprintf(lpFilename, nSize, "mwccps2.exe");
#endif
}

HMODULE __stdcall LoadLibraryA(LPCSTR lpLibFileName) {
    return (HMODULE)(intptr_t)1;
}

BOOL __stdcall FreeLibrary(HMODULE hLibModule) {
    return TRUE;
}

// GetLicense (CCompilerPSP.c): not a Japanese system
int __stdcall GetSystemDefaultLangID(void) {
    return 0x409;
}
#endif
