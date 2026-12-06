#!/usr/bin/env python3
"""Build the native mwccpsp 3.0.1 build 192: build/PSP_3_0_1_b192/native/<arch>/mwccpsp.

    native_b192.py [-j N] [--arch x86_64|arm64] [--asan] [--only UNIT] [-o OUT] [--gen]

tools/mwccpsp/b210/native_b210.py for build 192: the same sources compiled with
-DMWCCPSP_BUILD=192 (it has 201's code, under MWCCPSP_B210, MWCCPSP_B205 and MWCCPSP_B201; where
it differs from 201 the code tests MWCCPSP_B192). Needs the original (get_orig.py). Names come from
config/PSP_3_0_1b192/native (tools/mwccpsp/b210/re/align.py --build 192); --gen regenerates
src/native/psp/b192/.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "b210"))
import native_b210  # noqa: E402

if __name__ == "__main__":
    native_b210.main(192)
