#!/usr/bin/env python3
"""Read b137 addresses of names from functions that are placed but not byte-identical.

    harvest.py [--min-votes 2] [--share 0.8]

tools/mwccps2/b95/re/harvest.py with b137's map: for every function of ours with a b137 address
(config/ARM_3_0_b137/symbols.txt), our instructions (build/exact/arm137/obj: run exact.py arm137
first) and the original's are aligned by their mnemonics, and each relocation slot of ours that
lines up with an instruction of the same length votes for its target's b137 address. Most such
names are what our sources keep in statics (a function's local static, a file's tables) and
the MSL calls the driver makes.

Writes harvest.txt (`name = 0xADDR; // votes/total`); gen_config.py reads it below refs.txt.
"""

import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))

_spec = importlib.util.spec_from_file_location(
    "b95_harvest", os.path.join(REPO, "tools", "mwccps2", "b95", "re", "harvest.py")
)
harvest = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(harvest)
harvest.HERE = HERE
harvest.CFG = os.path.join(REPO, "config", "ARM_3_0_b137")
harvest.EXE = os.path.join(REPO, "orig", "ARM_3_0_b137", "mwccarm.exe")
harvest.OBJ = os.path.join(REPO, "build", "exact", "arm137", "obj")
harvest.__doc__ = __doc__

if __name__ == "__main__":
    sys.exit(harvest.main())
