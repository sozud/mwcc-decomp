#ifndef DRIVER_ARMHEAP_H
#define DRIVER_ARMHEAP_H

// mwccarm b137's driver allocates from the Win32 heap (MemUtils.c): where 3.0.1's driver calls
// MSL's malloc, calloc and free, b137 calls xglobalalloc (zero-filled GlobalAlloc) and xfree.
// A driver unit that calls them includes this last, under MWCC_ARM.
#include "driver/MemUtils.h"
#include <stdlib.h>

#define malloc(size) xglobalalloc(size)
#define calloc(count, size) xglobalalloc((count) * (size))
#define free(ptr) xfree(ptr)

#endif
