#!/usr/bin/env python3
"""Show or diff one mwccpsp b210 function: the original's x86 code against ours.

    fn.py [--build 210] NAME|0xADDR [--orig] [--b219] [-n N]

tools/mwccps2/b95/re/fn.py with b210's map (config/PSP_3_0_1b210/native; func_XXXXXXXX names,
219 addresses, move through its address map). Ours is read from the objects exact.py compiled
(build/exact/psp210/obj: run `exact.py psp210 --unit Unit.c` after editing a unit). --b219 prints
219's function of the same name (219's names: config/PSP_3_0_1). --build N (first) shows build N
instead (config/PSP_3_0_1bN/native, build/exact/pspN/obj).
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

BUILD = 210
if sys.argv[1:2] == ["--build"]:
    BUILD = int(sys.argv[2])
    del sys.argv[1:3]
fn.CFG["b95"] = (f"orig/PSP_3_0_1_b{BUILD}/mwccpsp.exe", f"config/PSP_3_0_1b{BUILD}/native")
fn.CFG["b119"] = ("orig/PSP_3_0_1/mwccpsp.exe", "config/PSP_3_0_1")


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


Build = fn.Build


class Build210(Build):
    def __init__(self, key):
        super().__init__(key)
        if key == "b95":
            _, amap = ps2_map.ps2_address_map(os.path.join(REPO, "config", f"PSP_3_0_1b{BUILD}", "native"))
            s = Syms(self.syms)
            s.amap = amap
            self.syms = s
        else:
            # 219: symbols.manual.txt wins over symbols.txt
            s = fn.load_symbols(os.path.join(REPO, "config", "PSP_3_0_1", "symbols.txt"))
            s.update(fn.load_symbols(os.path.join(REPO, "config", "PSP_3_0_1", "symbols.manual.txt")))
            self.syms = Syms(s)


fn.Build = Build210

if __name__ == "__main__":
    argv = [a.replace("--b219", "--b119") for a in sys.argv[1:]]
    if not any(a.startswith("--obj") for a in argv):
        argv += ["--obj", os.path.join(REPO, "build", "exact", f"psp{BUILD}", "obj")]
    sys.argv = [sys.argv[0], *argv]
    fn.main()
