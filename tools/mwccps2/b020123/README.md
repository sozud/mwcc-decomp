# mwccps2 3.0.1 020123 (2002-01-23)

decomp.me `mwcps2-3.0.1-020123` (`get_orig.py`: the image's layer by digest). The exe has 011126's layout
(linker 2.50, the same sections) and was built with CodeWarrior Pro 6, as 011126 and b69 were: of b69's units
compiled with each host, 2,279 functions occur verbatim in 020123's `.text` with CW Pro 6, against 995 with Pro 5.3
and 122 with CW 8.3 (011126 itself: 2,263).

020123 is 011126's code two months on: 4,378 of the 4,406 functions in 011126's table are byte for byte in it
(relocations and call operands masked; 93.6% of the bytes, 98.4% of the functions by the survey's measure). The
native is the b69 sources with `-DMWCCPS2_B69=1 -DMWCCPS2_B020123=1` (`MWCC_OLD == OLD_020123`,
include/compiler/mwcc_core.h). 011126's differences from b69 are under `MWCC_OLD_011126_LINE`, which holds for both
builds; where 020123 has b69's code again they stay under `OLD_IS(OLD_011126)`.

| File | What |
| ---- | ---- |
| `match011126.csv` | 011126's functions and where each is in 020123 (`re/match.py`) |
| `match69.csv` | b69's functions and where each is in 020123 (`re/match.py --base b69`): the driver's names |
| `vamap.json` | 011126 → 020123 addresses: matched functions, call targets, pointers, the `.data` alignment (`re/vamap.py`) |
| `symbols*.txt`, `functions.csv`, `glue/`, `units.txt` | 011126's, every address translated, plus what 011126's map had dropped and 020123 has from b69 (`re/gen_from_b011126.py`); `dropped.txt` lists the rest |
| `exact_units.json` | b69's units with `-DMWCCPS2_B020123=1` |

`re/fdiff.py ADDR [--noreg]` diffs one 011126 function's x86 code against 020123's.

## Differences from 011126

Every changed range between matched functions was diffed against 011126 and b69. Most differ only in assert line
numbers or register allocation and need nothing for the native. The rest:

- b69's again (011126's port stays 011126-only): the whole driver (CLPlugins, CLFileOps, CLPluginRequests,
  CLCompilerLinkerDropin_V10, the `File` layout, the ELF importer's object flags), `GetLicense`, `CMach_InitIntMem`
  (a 16-byte constant), ObjGen's relocation target test, `b69_writeslive` (live-in and live-out), the `sqrtf`
  intrinsic, ExpandIR's sqrt intrinsic for a float-typed call, `InlineAsm_SyntaxError` and `func_0048AA50`'s errors, and
  the MIPS assembler's `0 n` register number form. CCompiler/FEInterface also sit where b69 links them.
- 020123's own: `gcc_mem_operand` (0x50B240) takes an indirection whatever it is (no double-indirection error),
  and `func_0049C250` (0x49BF77) has b69's tests of the extremes for `>` again, made before the constant check.

## Tests

`tools/mwccpsp/test.py --ps2`: 274 of 461 identical, the same cases as 011126's native (most of the others are
options or constructs 020123 itself rejects, as 011126 does; the rest are DWARF and `exceptions_templ.cpp`). Exact
(`tools/exact/exact.py b020123`, b69's units): 41.3% (2,602 of 4,432 functions). Most of b69's exact functions that
miss here read `copts` at 011126's offsets (its `copts` is 4 bytes smaller) or 011126's strings, which the b69 units
do not lay out.
