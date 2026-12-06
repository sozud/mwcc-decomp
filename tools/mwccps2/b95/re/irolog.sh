#!/bin/sh
# irolog.sh CASE_DIR [PRAGMA_LINE]: the IR optimizer's per-phase dumps of a corpus case from the
# original b95 (a copy patched to set IRO_Log, which normal builds never set: patchexe.py) and
# from the native (MWCCPS2_IROLOG=2), with #pragma opt_alwaysdumpopts on prepended to the input;
# prints the first lines where the normalized logs differ. Run from the repository root.
set -e
case_dir=$1
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
py=${PY:-$root/.venv/bin/python}
[ -x "$root/build/patch-irolog/mwccps2.exe" ] || "$py" "$here/patchexe.py" "$root/build/patch-irolog" 0x55ee27=c605906462000190 0x55ee2e=909090909090
tmp=$(mktemp -d "${TMPDIR:-/tmp}/irolog-XXXXXX")
cp -R "$case_dir" "$tmp/case"
{ echo "#pragma opt_alwaysdumpopts on"; cat "$case_dir/input.c"; } > "$tmp/case/input.c"
o=$("$root/tools/mwccps2/corpus/one_case.sh" "$tmp/case" "$root/build/tools/wibo" "$root/build/patch-irolog/mwccps2.exe" | sed -n 1p)
n=$(MWCCPS2_IROLOG=2 "$root/tools/mwccps2/corpus/one_case.sh" "$tmp/case" "$root/build/PS2_3_0_1_b95/native/x86_64/mwccps2" | sed -n 1p)
norm() { tr -d '\r' | sed -E 's/First ?= ?([0-9]+), Last ?= ?([0-9]+)/First=\1, Last=\2/; s/^MustReach.*/MustReach/; s/\(tick [0-9]+\)//'; }
cat "$o"/.in/*.log | norm > "$tmp/orig.log"
cat "$n"/*.log 2>/dev/null | norm > "$tmp/native.log" || true
echo "logs: $tmp/orig.log $tmp/native.log ($(wc -l < "$tmp/orig.log") / $(wc -l < "$tmp/native.log") lines)"
diff "$tmp/orig.log" "$tmp/native.log" | head -${LINES_SHOWN:-40} || true
