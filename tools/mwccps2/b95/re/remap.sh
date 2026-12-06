#!/bin/sh
# remap.sh [--no-compile]: rebuild b95's name map and generated data from scratch.
# discover (compile with CW 8.3, place by bytes) -> fuzzy -> gen_config -> harvest -> gen_config -> native data ->
# table_names -> gen_config -> native data again. Run from the repository root.
set -e
PY=${PY:-.venv/bin/python}
$PY tools/mwccps2/b95/re/discover.py -j ${JOBS:-10} "$@" 2>build/discover.err | tail -1
grep "compiled without\|compile failed" build/discover.err || true
$PY tools/mwccps2/b95/re/fuzzy.py | tail -1
$PY tools/mwccps2/b95/re/gen_config.py | tail -1
$PY tools/mwccps2/b95/re/harvest.py
$PY tools/mwccps2/b95/re/gen_config.py | tail -1
MWCCPS2_BUILD=95 $PY tools/mwccps2/native_ps2.py --gen-only >/dev/null
$PY tools/mwccps2/b95/re/table_names.py
$PY tools/mwccps2/b95/re/gen_config.py | tail -1
MWCCPS2_BUILD=95 $PY tools/mwccps2/native_ps2.py --gen-only | tail -4
