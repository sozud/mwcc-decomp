#!/usr/bin/env python3
"""Compile a few small programs with the native b95 and the original under wibo and compare.

    smoke.py [--native build/PS2_3_0_1_b95/native/x86_64/mwccps2]

The programs cover what the b95 ports touch: pointer parameters and stores (b95's distinct
aliases for pointer parameters, 0x492030/0x4913B0), loops with constant trip counts (the -1
step and unevaluated counts, 0x589ED0/0x5661D0) and delay-slot filling (0x4C3070), at -O0, -O2,
-O3 and -O4,p, with and without small data. Exit 1 if any object differs. (The full corpus is
local only: tools/mwccps2/b95/corpus.)
"""

import argparse
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
ORIG = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
WIBO = os.environ.get("WIBO", os.path.join(REPO, "build", "tools", "wibo"))

PROGRAMS = {
    "alias.c": """
struct S { char a, b, c, d; short e, f; int g; };
extern int G;
int same_ptr_other_field(struct S* p) { int x = p->a; p->b = 1; return x + p->a; }
int other_ptr(struct S* p, struct S* q) { int x = p->a; q->b = 1; return x + p->a; }
int global_store(struct S* p) { int x = p->a; G = 1; return x + p->a; }
int arr(int* p) { int x = p[1]; p[2] = 5; return x + p[1]; }
""",
    "loops.c": """
extern void g(void);
int sum(int* a) { int i, s = 0; for (i = 0; i < 16; i++) s += a[i]; return s; }
void fill(char* p, int n) { int i; for (i = 0; i < n; i++) p[i] = (char)i; }
int down(int x) { int s = 0; while (x > 3) { s += x; x -= 2; } return s; }
void calls(int* p) { int* b = p + 1; int* a = p; do { g(); a += 2; } while (*b + *a); }
""",
    "branches.c": """
extern int h(int);
int sel(int c, int a, int b) { if (c > 0) return a + 1; else if (c == 0) return b; return a * b; }
float fl(float a, float b) { return a < b ? a * 2.0f : b - 1.0f; }
long long ll(long long a, long long b) { return a / b + (a % b); }
int sw(int x) { switch (x) { case 1: return h(1); case 2: return h(4); case 7: return 3; default: return x; } }
""",
}
FLAGS = [["-O0"], ["-O2"], ["-O3"], ["-O4,p"], ["-O4,p", "-sdatathreshold", "0"], ["-O4,p", "-inline", "auto"]]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--native", default=os.path.join(REPO, "build", "PS2_3_0_1_b95", "native", "x86_64", "mwccps2"))
    a = ap.parse_args()
    work = tempfile.mkdtemp(prefix="b95-smoke-")
    bad = 0
    total = 0
    for name, text in PROGRAMS.items():
        open(os.path.join(work, name), "w").write(text)
        for flags in FLAGS:
            total += 1
            outs = []
            for cc in ([os.path.abspath(a.native)], [WIBO, ORIG]):
                out = os.path.join(work, "out.o")
                if os.path.exists(out):
                    os.remove(out)
                subprocess.run([*cc, "-c", *flags, name, "-o", "out.o"], cwd=work, capture_output=True, env={})
                outs.append(open(out, "rb").read() if os.path.exists(out) else None)
            if outs[0] is None or outs[0] != outs[1]:
                bad += 1
                print(f"differs: {name} {' '.join(flags)}")
    print(f"{total - bad}/{total} identical")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
