#!/usr/bin/env python3
"""Put a CError_PSP_SHIFT around the functions pspre.py asserts lists.

    pspre.py asserts | apply_assert_shifts.py

Each `UNIT NAME shifts [N]` line (one shift only) gets
`#undef CError_PSP_SHIFT / #define CError_PSP_SHIFT N // b219 asserts` before the function's
definition and the reset to 0 after its closing brace (a function found by `NAME(` at the start
of a definition line and the next `}` in column 0).
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def main():
    done = 0
    for line in sys.stdin:
        m = re.match(r"(\S+) (\S+) shifts \[(-?\d+)\](?: size \d+)?$", line.strip())
        if not m:
            continue
        unit, name, shift = m.group(1), m.group(2), int(m.group(3))
        path = os.path.join(REPO, unit)
        lines = open(path).read().split("\n")
        defs = [
            i
            for i, l in enumerate(lines)
            if re.match(rf"^(static |inline |extern )*[A-Za-z_][\w \*]*\b{re.escape(name)}\(", l)
            and not l.rstrip().endswith(";")
        ]
        if len(defs) != 1:
            print(f"{unit} {name}: {len(defs)} definitions, skipped", file=sys.stderr)
            continue
        start = defs[0]
        end = next(i for i in range(start, len(lines)) if lines[i] == "}")
        lines.insert(end + 1, "#undef CError_PSP_SHIFT\n#define CError_PSP_SHIFT 0")
        lines.insert(start, f"#undef CError_PSP_SHIFT\n#define CError_PSP_SHIFT {shift} // b219 asserts")
        open(path, "w").write("\n".join(lines))
        done += 1
    print(f"{done} functions")


if __name__ == "__main__":
    main()
