#!/usr/bin/env python3
"""Build the native mwccpsp 3.0.1 build 205: build/PSP_3_0_1_b205/native/<arch>/mwccpsp.

    native_b205.py [-j N] [--arch x86_64|arm64] [--asan] [--only UNIT] [-o OUT] [--gen]

tools/mwccpsp/b210/native_b210.py for build 205: the same sources compiled with
-DMWCCPSP_BUILD=205 (where 205 has 210's code it tests MWCCPSP_B210, where it differs from 210
MWCCPSP_B205). Needs the original (get_orig.py). Names come from config/PSP_3_0_1b205/native
(tools/mwccpsp/b210/re/align.py --build 205); --gen regenerates src/native/psp/b205/.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "b210"))
import native_b210  # noqa: E402

if __name__ == "__main__":
    native_b210.main(205)
