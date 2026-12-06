#!/usr/bin/env python3
"""Show or diff one mwccarm b137 function: the original's x86 code against ours.

    fn.py NAME|0xADDR [--orig] [-n N]

tools/mwccps2/b95/re/fn.py with b137's map (config/ARM_3_0_b137; func_XXXXXXXX names, PSP 219
addresses, move through its address map). Ours is read from the objects exact.py compiled
(build/exact/arm137/obj: run `exact.py arm137 --unit Unit.c` after editing a unit).
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2", "b95", "re"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2"))
import fn  # noqa: E402
import ps2_map  # noqa: E402

CFG = os.path.join(REPO, "config", "ARM_3_0_b137")
fn.CFG["b95"] = ("orig/ARM_3_0_b137/mwccarm.exe", "config/ARM_3_0_b137")


class Syms(dict):
    """names, and func_/data_XXXXXXXX (219 addresses) through the address map"""

    amap = None

    def get(self, k, default=None):
        if k in self:
            return self[k]
        m = re.search(r"(?:func|data)_([0-9A-Fa-f]{8})$", k)
        if m and self.amap:
            v = self.amap(int(m.group(1), 16))
            if v is not None:
                return v
        return default


class BuildArm(fn.Build):
    def __init__(self, key):
        super().__init__(key)
        _, amap = ps2_map.ps2_address_map(CFG)
        s = Syms(self.syms)
        s.amap = amap
        self.syms = s


fn.Build = BuildArm

if __name__ == "__main__":
    argv = [a for a in sys.argv[1:] if a != "--b119"]
    if not any(a.startswith("--obj") for a in argv):
        argv += ["--obj", os.path.join(REPO, "build", "exact", "arm137", "obj")]
    sys.argv = [sys.argv[0], *argv]
    fn.main()
