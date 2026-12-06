#!/bin/sh
# one_case.sh CASE_DIR CC... : set a corpus case up in a scratch directory (as run_corpus.py does)
# and run CC on it there, leaving the directory for inspection; prints its path.
# Example: one_case.sh build/mwccps2-b95-corpus/01ea30332cb8... build/PS2_3_0_1_b95/native/x86_64/mwccps2
set -e
case_dir=$(cd "$1" && pwd); shift
work=$(mktemp -d "${TMPDIR:-/tmp}/one-case-XXXXXX")
[ -d "$case_dir/root" ] && cp -R "$case_dir/root/." "$work/"
name=$(python3 -c "import json,sys; print(json.load(open(sys.argv[1])).get('input_name','input.c'))" "$case_dir/args.json")
mkdir -p "$work/.in" "$work/.out"
cp "$case_dir/input.c" "$work/.in/$name"
args=$(python3 -c "
import json,sys,shlex
m=json.load(open(sys.argv[1]))
print(' '.join(shlex.quote(a.replace('{input}', sys.argv[2]).replace('{output}', sys.argv[3])) for a in m['argv'][1:]))
" "$case_dir/args.json" "$work/.in/$name" "$work/.out/result.o")
echo "$work"
cd "$work" && eval "\"\$@\" $args"; rc=$?
echo "exit $rc"
[ -f .out/result.o ] && cmp .out/result.o "$case_dir/expected.o" && echo identical
exit 0
