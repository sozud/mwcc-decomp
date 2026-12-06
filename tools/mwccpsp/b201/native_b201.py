#!/usr/bin/env python3
"""Build the native mwccpsp 3.0.1 build 201: build/PSP_3_0_1_b201/native/<arch>/mwccpsp.

    native_b201.py [-j N] [--arch x86_64|arm64] [--asan] [--only UNIT] [-o OUT] [--gen]

tools/mwccpsp/b210/native_b210.py for build 201: the same sources compiled with
-DMWCCPSP_BUILD=201 (it has 205's code, under MWCCPSP_B210 and MWCCPSP_B205; where it differs
from 205 the code tests MWCCPSP_B201). Needs the original (get_orig.py). Names come from
config/PSP_3_0_1b201/native (tools/mwccpsp/b210/re/align.py --build 201); --gen regenerates
src/native/psp/b201/.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "b210"))
import native_b210  # noqa: E402

if __name__ == "__main__":
    native_b210.main(201)
