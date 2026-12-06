#!/usr/bin/env python3
"""Match another build's functions to mwccps2 3.0.1 build 95's code.

    match.py [--ref b119] [-o OUT.csv]

Reads the reference build's function table (config/PS2_3_0_1b<REF>/native/functions.csv, or
config/PS2_3_0_1/functions.csv for b210) and looks for each function in b95's .text. Bytes are
compared with relocated dwords and call/jmp rel32 operands masked (as the b011126 tools do).
Functions are 16-byte aligned, so candidates are the 16-byte aligned offsets: first at the
running delta, then anywhere with the same masked bytes (unique hits only).

Writes ref_start,ref_size,b95_start,status (same: at the running delta; moved: elsewhere,
unique; none).
"""

import argparse
import csv
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
from pe import PE  # noqa: E402

EXES = {
    "b95": "orig/PS2_3_0_1_b95/mwccps2.exe",
    "b119": "orig/PS2_3_0_1_b119/mwccps2.exe",
    "b145": "orig/PS2_3_0_1_b145/mwccps2.exe",
    "b198": "orig/PS2_3_0_1_b198/mwccps2.exe",
    "b210": "orig/PS2_3_0_1/mwccps2.exe",
}


def functions_csv(build):
    if build == "b210":
        return os.path.join(REPO, "config", "PS2_3_0_1", "functions.csv")
    return os.path.join(REPO, "config", f"PS2_3_0_1{build}", "native", "functions.csv")


class Text:
    def __init__(self, path):
        pe = PE(path)
        data = open(path, "rb").read()
        _, va, vsize, raw, _ = next(s for s in pe.sections if s[0] == ".text")
        self.start = pe.base + va
        self.code = bytes(data[raw : raw + vsize])
        mask = bytearray(len(self.code))
        for r in pe.relocations():
            o = r - self.start
            if 0 <= o < len(self.code):
                mask[o : o + 4] = b"\1\1\1\1"
        self.mask = bytes(mask)
        self._norm = None

    def normalized(self):
        """The whole .text with relocated dwords and call/jmp rel32 operands zeroed."""
        if self._norm is None:
            b = bytearray(self.code)
            m = self.mask
            for i in range(len(b)):
                if m[i]:
                    b[i] = 0
            i = 0
            n = len(b)
            while i < n - 4:
                if b[i] in (0xE8, 0xE9) and not m[i]:
                    b[i + 1 : i + 5] = b"\0\0\0\0"
                    i += 5
                else:
                    i += 1
            self._norm = bytes(b)
        return self._norm

    def norm(self, va, size):
        o = va - self.start
        if o < 0 or o + size > len(self.code):
            return None
        return self.normalized()[o : o + size]


def load_functions(build):
    return [(int(r["start"], 16), int(r["size"])) for r in csv.DictReader(open(functions_csv(build)))]


def match(ref, funcs, new, key_len=48):
    """[(ref_start, size, new_start or None, status)]"""
    nn = new.normalized()
    index = {}
    for o in range(0, len(nn) - key_len, 16):
        index.setdefault(hashlib.blake2b(nn[o : o + key_len], digest_size=8).digest(), []).append(o)
    delta = new.start - ref.start
    rows = []
    for st, sz in funcs:
        want = ref.norm(st, sz)
        got, status = None, "none"
        if want is not None and new.norm(st + delta, sz) == want:
            got, status = st + delta, "same"
        elif want is not None and sz >= key_len:
            k = hashlib.blake2b(want[:key_len], digest_size=8).digest()
            hits = [o for o in index.get(k, ()) if nn[o : o + sz] == want]
            if len(hits) == 1:
                got, status = new.start + hits[0], "moved"
            elif hits:
                # several identical copies: the one nearest the running delta
                o = min(hits, key=lambda h: abs(new.start + h - (st + delta)))
                got, status = new.start + o, "moved"
        elif want is not None:
            # short functions: only near the running delta
            for d in range(16, 0x2000, 16):
                for c in (st + delta - d, st + delta + d):
                    if new.norm(c, sz) == want:
                        got, status = c, "moved"
                        break
                if got:
                    break
        if got is not None:
            delta = got - st
        rows.append((st, sz, got, status))
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ref", default="b119")
    ap.add_argument("-o")
    a = ap.parse_args()
    ref = Text(os.path.join(REPO, EXES[a.ref]))
    new = Text(os.path.join(REPO, EXES["b95"]))
    rows = match(ref, load_functions(a.ref), new)
    out = a.o or os.path.join(HERE, f"match_{a.ref}.csv")
    counts = {}
    nbytes = {}
    with open(out, "w") as f:
        f.write(f"{a.ref}_start,{a.ref}_size,b95_start,status\n")
        for st, sz, n, s in rows:
            counts[s] = counts.get(s, 0) + 1
            nbytes[s] = nbytes.get(s, 0) + sz
            f.write(f"{st:08x},{sz},{'' if n is None else f'{n:08x}'},{s}\n")
    print(a.ref, counts, {k: v // 1024 for k, v in nbytes.items()}, "KB ->", out)


if __name__ == "__main__":
    main()
