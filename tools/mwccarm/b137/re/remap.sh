#!/bin/sh
# remap.sh [-j N]: rebuild config/ARM_3_0_b137 from scratch after source changes (a header can
# renumber the compiler's local statics, name$N): discover.py, near.py, gen_config.py, then
# exact.py arm137 and harvest.py until the names settle (six rounds), and a last exact.py.
set -e
cd "$(dirname "$0")/../../../.."
J=${2:-2}
PY=${PYTHON:-.venv/bin/python}
RE=tools/mwccarm/b137/re
$PY $RE/discover.py -j "$J" | grep -v '^ '
$PY $RE/near.py
rm -f $RE/harvest.txt
$PY $RE/gen_config.py
for _ in 1 2 3 4 5 6; do
    $PY tools/exact/exact.py -j "$J" arm137 >/dev/null 2>&1 || true
    $PY $RE/harvest.py
    $PY $RE/gen_config.py
done
$PY tools/exact/exact.py -j "$J" arm137
