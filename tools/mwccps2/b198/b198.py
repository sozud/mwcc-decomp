"""PS2 3.0.1 build 198 as a matching build: where its configuration, build and original are, and its units.

The matching build (tools/mwccps2/b198/configure.py) checks this tree's b198 code against the original as a whole:
the original is split into one object per original source file along config/PS2_3_0_1b198/splits.txt, each unit this
tree has is compiled with the command line tools/exact gives it (config/PS2_3_0_1b198/native/exact_units.json) and
compared with objdiff, its relocations are checked, and the units listed in config/PS2_3_0_1b198/matching.txt are
linked back into the original, which has to come out identical.
"""

from __future__ import annotations

import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from mw import project  # noqa: E402
from mw.pe import PEFile  # noqa: E402

NAME = "PS2_3_0_1b198"
CONFIG = project.ROOT / "config" / NAME
BUILD = project.ROOT / "build" / NAME
LINK = BUILD / "link"
# tools/mwccps2/b198/get_orig.py
ORIGINAL = project.ROOT / "orig" / "PS2_3_0_1_b198" / "mwccps2.exe"
SHA1 = "266d5488c2860364e1cf600350ea982cbc1d9b96"
UNITS = CONFIG / "native" / "exact_units.json"
MATCHING = CONFIG / "matching.txt"


def original() -> PEFile:
    """The original, checked against its SHA-1."""
    if not ORIGINAL.exists():
        raise project.Error(f"{project.relative(ORIGINAL)} does not exist: python3 tools/mwccps2/b198/get_orig.py")
    if hashlib.sha1(ORIGINAL.read_bytes()).hexdigest() != SHA1:
        raise project.Error(f"{project.relative(ORIGINAL)}: the SHA-1 is not {SHA1}")
    return PEFile(ORIGINAL)


def matching() -> set[str]:
    """The sources whose units are linked from their compiled objects (config/PS2_3_0_1b198/matching.txt)."""
    lines = MATCHING.read_text().splitlines() if MATCHING.exists() else []
    return {line.split("#")[0].strip() for line in lines} - {""}


def sources() -> dict[str, dict]:
    """Each source this tree has for a unit of splits.txt: its compiler arguments, and its status."""
    args = {u["path"]: u["args"] for u in json.loads(UNITS.read_text())}
    listed = matching()
    out = {}
    for name in units():
        if name in args:
            out[name] = {"args": args[name], "status": "Matching" if name in listed else None}
    unknown = listed - set(out)
    if unknown:
        raise project.Error(
            f"{project.relative(MATCHING)}: not a compiled unit of splits.txt: {', '.join(sorted(unknown))}"
        )
    return out


def units() -> list[str]:
    """The units of config/PS2_3_0_1b198/splits.txt, by source path, in its order."""
    return re.findall(r"^(\S+):$", (CONFIG / "splits.txt").read_text(), re.M)


def unit_name(source: str) -> str:
    """A unit's name as objdiff reports it: its source path without src/ and the extension."""
    return source.removeprefix("src/").rsplit(".", 1)[0]
