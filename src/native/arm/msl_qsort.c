#include "compiler/mwcc_core.h"
// Native only (tools/mwccarm/native_build.py --compiler): b137 links MSL's qsort (qsort_g.c,
// 0x53BF30), a heapsort; the host's qsort orders equal keys differently (ObjGen's deferred data
// of one size, Switch.c's cases), so the native sorts as MSL does.
#if MWCC_ARM && MWCCPSP_NATIVE
#include <stddef.h>

static void msl_swap(char* a, char* b, size_t size) {
    char tmp;

    while (size--) {
        tmp = *a;
        *a++ = *b;
        *b++ = tmp;
    }
}

// Knuth's heapsort (TAOCP 5.2.3, algorithm H) over the 1-based elements of base
void qsort(void* base, size_t count, size_t size, int (*compare)(const void*, const void*)) {
    size_t l;
    size_t r;
    size_t j;
    char* lp;
    char* rp;
    char* ip;
    char* jp;
    char* kp;

#define ELEMENT(i) ((char*)base + size * ((i) - 1))
    if (count < 2) {
        return;
    }
    r = count;
    l = r / 2 + 1;
    lp = ELEMENT(l);
    rp = ELEMENT(r);
    for (;;) {
        if (l > 1) {
            l--;
            lp -= size;
        } else {
            msl_swap(lp, rp, size);
            if (--r == 1) {
                return;
            }
            rp -= size;
        }
        j = l;
        jp = ELEMENT(j);
        while (j * 2 <= r) {
            j *= 2;
            ip = jp;
            jp = ELEMENT(j);
            if (j < r) {
                kp = jp + size;
                if (compare(jp, kp) < 0) {
                    j++;
                    jp = kp;
                }
            }
            if (compare(ip, jp) < 0) {
                msl_swap(ip, jp, size);
            } else {
                break;
            }
        }
    }
#undef ELEMENT
}
#endif
