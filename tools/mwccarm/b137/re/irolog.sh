#!/bin/sh
# irolog.sh FILE.c [FLAGS...]: the IR optimizer's per-phase dumps of FILE from the original b137 (a
# copy patched to set IRO_Log at IRO_SetupDump 0x560607, with #pragma opt_alwaysdumpopts on
# prepended) and from the native (MWCCPS2_IROLOG=2); prints where the logs first differ.
# Run from the repository root.
set -e
src=$1; shift
root=$(pwd)
py=${PY:-$root/.venv/bin/python}
patched=$root/build/patch-irolog-arm
if [ ! -x "$patched/mwccarm.exe" ]; then
  mkdir -p "$patched" && cp "$root"/orig/ARM_3_0_b137/* "$patched"/
  "$py" - "$patched/mwccarm.exe" <<'PYEOF'
import sys
sys.path.insert(0, "tools/mwccpsp")
from pe import PE
p = sys.argv[1]
pe = PE(p)
data = bytearray(open(p, "rb").read())
va = 0x560607  # cmp byte ptr [IRO_Log], 0; je -> mov byte ptr [IRO_Log], 1; nop; nop
for n, v, vs, o, rs in pe.sections:
    if pe.base + v <= va < pe.base + v + vs:
        off = o + va - pe.base - v
        assert data[off:off + 2] == bytes.fromhex("803d")
        data[off:off + 9] = bytes.fromhex("c60520646400019090")
open(p, "wb").write(data)
PYEOF
fi
tmp=$(mktemp -d "${TMPDIR:-/tmp}/irolog-XXXXXX")
mkdir "$tmp/o" "$tmp/n"
{ echo "#pragma opt_alwaysdumpopts on"; cat "$src"; } > "$tmp/o/in.c"
cp "$src" "$tmp/n/in.c"
(cd "$tmp/o" && "$root/build/tools/wibo" "$patched/mwccarm.exe" -c in.c -o in.o "$@" > /dev/null 2>&1) || true
(cd "$tmp/n" && MWCCPS2_IROLOG=2 "$root/build/ARM_3_0_b137/native/x86_64/mwccarm" -c in.c -o in.o "$@" > /dev/null 2>&1) || true
norm() { tr -d '\r' | sed -E 's/\(tick [0-9]+\)//'; }
cat "$tmp"/o/*.log | norm > "$tmp/orig.log"
cat "$tmp"/n/*.log 2>/dev/null | norm > "$tmp/native.log" || true
echo "logs: $tmp/orig.log $tmp/native.log ($(wc -l < "$tmp/orig.log") / $(wc -l < "$tmp/native.log") lines)"
diff "$tmp/orig.log" "$tmp/native.log" | head -${LINES_SHOWN:-40} || true
