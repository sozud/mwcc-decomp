// mwccarm b137: the switch statement's code (0x585EE0..0x586270 and 0x5992D0..0x599780). The cases
// are sorted and grouped into clusters dense enough for a jump table (at least 0.4 cases per
// value); a switch of three cases or fewer is a chain of compares, a bigger one a binary tree of
// compares over the clusters, each cluster a jump table (PC_SWITCH and its PC_CASE entries) or
// compares. Only each case's low value is used (no case ranges).
#include "arm/Opcodes.h"
#include "arm/PCode.h"
#include "arm/PCodeInfo.h"
#include "compiler/CInt64.h"
#include "compiler/CParser.h"
#include "compiler/CompilerTools.h"
#include "compiler/CFunc.h"
#include "compiler/Switch.h"

typedef struct SwitchEntry {
    UInt32 value;
    PCodeLabel* label;
} SwitchEntry;

extern SInt32 used_virtual_registers[RegClassMax];
extern void branch_always(PCodeLabel* label); // CodeGenStmts.c
extern void branch_cond_imm(SInt32 reg, UInt8 cond, SInt32 value, PCodeLabel* label);
extern void qsort(
    void* base, unsigned long n, unsigned long size, int (*cmp)(const void*, const void*)
);

static Boolean switch_sortunsigned; // 0x62F968
static PCodeLabel* switch_default; // 0x62F96A
static Boolean switch_unsigned; // 0x62F96E
static SInt32 switch_reg; // 0x62F970
static SInt32 switch_count; // 0x62F974
static SInt32* switch_clusters; // 0x62F978: each cluster's first entry, then the count
static SwitchEntry* switch_entries; // 0x62F97C: by value
static SwitchCase** switch_cases; // 0x62F980

// 0x5992D0: a branch to label when reg is above (kind 1), below (kind 2) or equal to (kind 3) value;
// none above the largest or below the smallest value there is
static void switch_branch(
    SInt32 reg, Boolean isunsigned, SInt32 value, int kind, PCodeLabel* label
) {
    switch (kind) {
        case 1:
            if (isunsigned) {
                if (value != -1) {
                    branch_cond_imm(reg, COND_HI, value, label);
                }
            } else if (value != 0x7FFFFFFF) {
                branch_cond_imm(reg, COND_GT, value, label);
            }
            break;
        case 2:
            if (isunsigned) {
                if (value != 0) {
                    branch_cond_imm(reg, COND_LO, value, label);
                }
            } else if (value != (SInt32)0x80000000) {
                branch_cond_imm(reg, COND_LT, value, label);
            }
            break;
        default:
            branch_cond_imm(reg, COND_EQ, value, label);
            break;
    }
}

// 0x599360: a few cases: the range checks (in a tree), a compare per case, then the default
static void switch_compares(
    SInt32 reg,
    Boolean isunsigned,
    SwitchEntry* entries,
    SInt32 n,
    PCodeLabel* below,
    PCodeLabel* above,
    PCodeLabel* deflt,
    Boolean ranged
) {
    SInt32 i;

    if (ranged) {
        switch_branch(reg, isunsigned, entries[n - 1].value, 1, above);
        switch_branch(reg, isunsigned, entries[0].value, 2, below);
    }
    for (i = 0; i < n; i++) {
        switch_branch(reg, isunsigned, entries[i].value, 3, entries[i].label);
    }
    branch_always(deflt);
}

// 0x5993F0: one case
static void switch_one(
    SInt32 reg,
    Boolean isunsigned,
    SwitchEntry* entries,
    PCodeLabel* below,
    PCodeLabel* above,
    PCodeLabel* deflt
) {
    SInt32 value;
    Boolean checkedabove;
    Boolean checkedbelow;

    value = entries[0].value;
    checkedbelow = 0;
    checkedabove = 0;
    if (above != deflt) {
        checkedabove = 1;
        switch_branch(reg, isunsigned, value, 1, above);
    }
    if (below != deflt) {
        checkedbelow = 1;
        switch_branch(reg, isunsigned, value, 2, below);
    }
    if (checkedabove && checkedbelow) {
        branch_always(entries[0].label);
    } else {
        switch_branch(reg, isunsigned, value, 3, entries[0].label);
        branch_always(deflt);
    }
}

// 0x599490: a jump table over the values from the first (0 when it is small) to the last; values
// too far from the first are compared first
static void switch_table(
    SInt32 reg,
    Boolean isunsigned,
    SwitchEntry* entries,
    SInt32 n,
    PCodeLabel* below,
    PCodeLabel* above,
    PCodeLabel* deflt
) {
    UInt32 last;
    UInt32 limit;
    SInt32 base;
    SInt32 i;
    SInt32 j;
    SInt32 k;
    SInt32 tmp;
    PCodeLabel* label;

    last = entries[n - 1].value;
    limit = copts.thumb ? 0x3FFFFFFF : 0x1FFFFFFF;
    base = entries[0].value;
    if (base > 0 && base <= (copts.optimizesize ? 3 : 7)) {
        base = 0;
    }
    for (i = 0; i < n; i++) {
        if ((UInt32)(entries[i].value - base) >= limit) {
            for (j = i; j < n; j++) {
                branch_cond_imm(reg, COND_EQ, entries[j].value, entries[j].label);
            }
            n = i;
            last = entries[i - 1].value;
            break;
        }
    }

    if (below != above) {
        switch_branch(reg, isunsigned, last, 1, above);
        if (base) {
            tmp = used_virtual_registers[0]++;
            emitpcode(PC_ISUBI, tmp, reg, base);
            reg = tmp;
        }
        if (!isunsigned || base) {
            branch_cond_imm(reg, COND_LT, 0, below);
        }
    } else {
        if (base) {
            tmp = used_virtual_registers[0]++;
            emitpcode(PC_ISUBI, tmp, reg, base);
            reg = tmp;
        }
        branch_cond_imm(reg, COND_HI, last - base, above);
    }

    pcnewlabelhere();
    emitpcode(PC_SWITCH, reg);
    pclastblock->flags |= 0x10;
    k = 0;
    for (i = 0; i < n; i++, base++) {
        while (base < (SInt32)entries[i].value) {
            label = (base < (SInt32)entries[0].value) ? below : deflt;
            emitpcode(PC_CASE, label, k++);
            base++;
        }
        emitpcode(PC_CASE, entries[i].label, k++);
    }
    for (i = 0; i < n; i++) {
        pcbranch(pclastblock, entries[i].label, 0);
    }
    pcbranch(pclastblock, deflt, 0);
    pcnewlabelhere();
}

// 0x599700: a cluster: a jump table past three cases, else compares
static void switch_cluster(
    SInt32 reg,
    Boolean isunsigned,
    SwitchEntry* entries,
    SInt32 n,
    PCodeLabel* below,
    PCodeLabel* above,
    PCodeLabel* deflt,
    Boolean ranged
) {
    if (n > 3) {
        switch_table(reg, isunsigned, entries, n, below, above, deflt);
    } else if (n > 1) {
        switch_compares(reg, isunsigned, entries, n, below, above, deflt, ranged);
    } else {
        switch_one(reg, isunsigned, entries, below, above, deflt);
    }
}

// 0x585EE0: the clusters lo..hi: the middle one, then the halves below and above it
static void switch_tree(SInt32 lo, SInt32 hi) {
    SInt32 mid;
    PCodeLabel* below;
    PCodeLabel* above;

    mid = (lo + hi) / 2;
    if (mid > lo && mid < hi) {
        below = makepclabel();
        above = makepclabel();
    } else if (mid > lo) {
        below = makepclabel();
        above = switch_default;
    } else if (mid < hi) {
        below = switch_default;
        above = makepclabel();
    } else {
        below = above = switch_default;
    }
    switch_cluster(
        switch_reg,
        switch_unsigned,
        &switch_entries[switch_clusters[mid]],
        switch_clusters[mid + 1] - switch_clusters[mid],
        below,
        above,
        switch_default,
        1
    );
    if (mid > lo) {
        pclabelhere(below);
        switch_tree(lo, mid - 1);
    }
    if (mid < hi) {
        pclabelhere(above);
        switch_tree(mid + 1, hi);
    }
}

// 0x585FD0: the cases by value
static int switch_comparecases(const void* a, const void* b) {
    UInt32 va;
    UInt32 vb;

    va = CInt64_GetULong(&(*(SwitchCase**)a)->min);
    vb = CInt64_GetULong(&(*(SwitchCase**)b)->min);
    if (!switch_sortunsigned) {
        if ((SInt32)va < (SInt32)vb) {
            return -1;
        }
        return (SInt32)va > (SInt32)vb;
    }
    if (va < vb) {
        return -1;
    }
    return va > vb;
}

// 0x586040: the switch on reg (switchstatement, CodeGenStmts.c)
void switch_code(SInt32 reg, Boolean isunsigned, SwitchInfo* info) {
    SwitchCase* swcase;
    SwitchCase** p;
    SwitchEntry* entry;
    SInt32 i;
    SInt32 n;

    switch_count = 0;
    for (swcase = info->cases; swcase; swcase = swcase->next) {
        if (!swcase->label->pclabel) {
            swcase->label->pclabel = makepclabel();
        }
        switch_count++;
    }
    if (!info->defaultlabel->pclabel) {
        info->defaultlabel->pclabel = makepclabel();
    }
    switch_default = info->defaultlabel->pclabel;
    switch_reg = reg;
    switch_unsigned = isunsigned;

    switch_cases = lalloc(switch_count * sizeof(SwitchCase*));
    for (swcase = info->cases, p = switch_cases; swcase; swcase = swcase->next) {
        *p++ = swcase;
    }
    switch_sortunsigned = isunsigned;
    qsort(switch_cases, switch_count, sizeof(SwitchCase*), switch_comparecases);

    switch_entries = lalloc((switch_count + 1) * sizeof(SwitchEntry));
    for (i = 0, entry = switch_entries; i < switch_count; i++, entry++) {
        entry->value = CInt64_GetULong(&switch_cases[i]->min);
        entry->label = switch_cases[i]->label->pclabel;
    }

    // clusters: one per case, merged with the ones before while dense enough
    switch_clusters = lalloc((switch_count + 1) * sizeof(SInt32));
    n = 0;
    for (i = 0; i < switch_count; i++, n++) {
        switch_clusters[n] = i;
        while (
            n > 0 &&
            (double)(i - (n - 2)) /
                    (double)(SInt32)(switch_entries[i].value - switch_entries[n - 1].value + 1) >=
                0.4) {
            n--;
        }
    }
    switch_clusters[n] = switch_count;

    if (switch_count <= 3) {
        switch_cluster(
            switch_reg,
            isunsigned,
            switch_entries,
            switch_count,
            switch_default,
            switch_default,
            switch_default,
            0
        );
    } else {
        switch_tree(0, n - 1);
    }
}
