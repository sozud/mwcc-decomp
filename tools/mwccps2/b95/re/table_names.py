#!/usr/bin/env python3
"""Name the addresses b95's generated tables refer to by aligning them with b119's.

    table_names.py            writes tables.txt (`name = 0xADDR; // file`)

src/native/ps2/b95/{parser_tables,exe_data}.c and their b119 twins are generated from the same
tables, object for object; where b95's has r_b95_func_/r_b95_data_XXXXXXXX and b119's has a
named reference at the same token, the name gets b95's address. A name b119 also left unnamed
(b119_func_...) teaches nothing. gen_config.py reads tables.txt with the placed names.
"""

import difflib
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
SRC = os.path.join(REPO, "src", "native", "ps2")
TOK = re.compile(r"r_\w+|\"(?:[^\"\\]|\\.)*\"|\w+|[^\s\w]")
UNNAMED95 = re.compile(r"^r_b95_(func|data)_([0-9A-F]{8})$")


def tokens(path):
    text = open(path).read()
    # the body only: from the first definition after the externs
    body = "\n".join(l for l in text.splitlines() if not l.startswith("extern "))
    # declarations name objects by their own (build-specific) addresses: p_5BE4A1 etc.
    body = re.sub(r"\b([pon])_[0-9A-F]{6}\b", r"\1_X", body)
    asm = dict(re.findall(r"extern [^;]*? (r_\w+)(?:\[\])?(?:\(void\))? __asm__\(SYM\(\"([^\"]+)\"\)\)", text))
    return TOK.findall(body), asm


def objects(toks):
    """Top-level statements (split at ';'), each as (signature with references masked, refs)."""
    out, cur = [], []
    for t in toks:
        cur.append(t)
        if t == ";":
            refs = [x for x in cur if x.startswith("r_")]
            sig = " ".join("R" if x.startswith("r_") else x for x in cur)
            out.append((sig, refs))
            cur = []
    return out


def main():
    out = {}
    old = os.path.join(HERE, "tables.txt")
    if os.path.exists(old):
        # names found by earlier runs (once named, a reference is no longer unnamed to align)
        for line in open(old):
            m = re.match(r"(\S+) = 0x([0-9A-F]{8}); // (\S+)", line)
            if m:
                out.setdefault(m.group(1), set()).add((int(m.group(2), 16), m.group(3)))
    for f in ("parser_tables.c", "exe_data.c"):
        t95, asm95 = tokens(os.path.join(SRC, "b95", f))
        t119, asm119 = tokens(os.path.join(SRC, "b119", f))
        o95, o119 = objects(t95), objects(t119)
        sm = difflib.SequenceMatcher(None, [s for s, _ in o119], [s for s, _ in o95], autojunk=False)
        for i, j, n in sm.get_matching_blocks():
            for k in range(n):
                for a, b in zip(o119[i + k][1], o95[j + k][1]):
                    m = UNNAMED95.match(b)
                    if not m:
                        continue
                    name = asm119.get(a, a[2:])
                    if name.startswith(("b119_func_", "b119_data_")):
                        continue
                    out.setdefault(name, set()).add((int(m.group(2), 16), f))
    with open(os.path.join(HERE, "tables.txt"), "w") as fh:
        fh.write("// b95 addresses named by aligning the generated tables with b119's (table_names.py)\n")
        n = 0
        for name, s in sorted(out.items()):
            if len({a for a, _ in s}) != 1:
                continue
            a, f = sorted(s)[0]
            fh.write(f"{name} = 0x{a:08X}; // {f}\n")
            n += 1
    print(f"{n} names")


if __name__ == "__main__":
    main()
