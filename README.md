# Native Metrowerks compilers for PSP and PS2

Decompiled Metrowerks CodeWarrior C/C++ compilers for PlayStation Portable and PlayStation 2, built as native 64-bit
programs (x86-64 or arm64, macOS or Linux) that produce the same object files as the originals. Decompilation projects
can use them instead of running the Windows executables under wibo or Wine.

| Compiler | Version | Used by | Release tag | Exact |
| -------- | ------- | ------- | ----------- | ----- |
| `mwccpsp` | PSP 3.0.1 build 219 | [Castlevania: Symphony of the Night](https://github.com/Xeeynamo/sotn-decomp) | `mwccpsp-*` | ![mwccpsp](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccpsp.json) |
| `mwccpsp` b210 | PSP 3.0.1 build 210 | | `mwccpsp-b210-*` | ![mwccpsp b210](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccpsp-b210.json) |
| `mwccpsp` b205 | PSP 3.0.1 build 205 | | `mwccpsp-b205-*` | ![mwccpsp b205](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccpsp-b205.json) |
| `mwccpsp` b201 | PSP 3.0.1 build 201 | | `mwccpsp-b201-*` | ![mwccpsp b201](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccpsp-b201.json) |
| `mwccpsp` b192 | PSP 3.0.1 build 192 | | `mwccpsp-b192-*` | ![mwccpsp b192](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccpsp-b192.json) |
| `mwccps2` | PS2 3.0.1 build 210 | Persona 4 | `mwccps2-*` | ![mwccps2 b210](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2.json) |
| `mwccps2` b52 | PS2 3.0 build 52 | [Monster Hunter](https://github.com/itsbigcforme67/mh1-xbox) | `mwccps2-b52-*` | ![mwccps2 b52](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b52.json) |
| `mwccps2` b69 | PS2 build 69 (version string 3.0.3) | Silent Hill 3 | `mwccps2-b69-*` | ![mwccps2 b69](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b69.json) |
| `mwccps2` 2.3.3 | PS2 2.3.3 | Yu-Gi-Oh! Duelists of the Roses | | ![mwccps2 2.3.3](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b233.json) |
| `mwccps2` b198 | PS2 3.0.1 build 198 | | `mwccps2-b198-*` | ![mwccps2 b198](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b198.json) |
| `mwccps2` b205 | PS2 3.0.1 build 205 | | `mwccps2-b205-*` | ![mwccps2 b205](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b205.json) |
| `mwccps2` b151 | PS2 3.0.1 build 151 | | `mwccps2-b151-*` | ![mwccps2 b151](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b151.json) |
| `mwccps2` b119 | PS2 3.0.1 build 119 | [Persona 3 FES](https://github.com/snaku/Persona3-FES-Decompilation) (RenderWare) | `mwccps2-b119-*` | ![mwccps2 b119](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b119.json) |
| `mwccps2` 011126 | PS2 3.0 011126 | [Persona 3 FES](https://github.com/snaku/Persona3-FES-Decompilation) (game code) | `mwccps2-011126-*` | |
| `mwccps2` b103 | PS2 3.0.1 build 103 | | `mwccps2-b103-*` | ![mwccps2 b103](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b103.json) |
| `mwccps2` 020123 | PS2 3.0.1 020123 | | `mwccps2-b020123-*` | ![mwccps2 020123](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b020123.json) |
| `mwccps2` b95 | PS2 3.0.1 build 95 | [Mega Man X Collection](https://github.com/sozud/mmx4) (MMX4) | `mwccps2-b95-*` | ![mwccps2 b95](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b95.json) |
| `mwccps2` b87 | PS2 3.0.1 build 87 | | `mwccps2-b87-*` | ![mwccps2 b87](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/sozud/mwcc-info/main/mwccps2-b87.json) |

Each release has `<compiler>-native64-<os>-<arch>.tar.gz` for linux-amd64, darwin-amd64 and darwin-arm64.

"Exact" is the share of the original executable's function bytes that our source reproduces byte for byte (from
[sozud/mwcc-info](https://github.com/sozud/mwcc-info)). The natives match the originals' output on everything their
corpora reach well beyond that: functions that aren't byte-exact are still written to behave identically, which the
corpora below check.

## How they are built

All of them come from one set of sources (`src/`, `include/`), a fork of [doldecomp/mweppc](https://github.com/doldecomp/mweppc),
the decompilation of CodeWarrior for GameCube. Where the builds differ, the code tests one version axis
(`include/compiler/mwcc_core.h`):

- The 3.0.1 line, PS2 and PSP on one build counter: `MWCC_VER` is the build number (0 in an older build), tested
  with `V301_SINCE(n)`, `V301_BEFORE(n)` and `V301_IS(n)`, or `PS2_SINCE/PS2_BEFORE/PSP_SINCE/PSP_BEFORE(n)` where
  only one target has the difference; `MWCC_PS2` and `MWCC_PSP` name the target. A PS2 build passes `-DMWCCPS2=1
  -DMWCCPS2_BUILD=<n>`, a PSP build `-DMWCCPSP_BUILD=<n>` (none for 219); every unit of the 3.0.1 tree gets `MWCCPSP`.
  `MWCC_PS2_SHARED` is the code PSP builds share with PS2 b210 (every PS2 build, and PSP from `PSP_SHARED_FIRST`,
  192, on). The PSP compiler's changes to the shared front end and optimizer are under `MWCCPSP`; its MIPS back end, driver
  and the optimizer passes 3.0.1 rewrote are in `src/psp/`.
- The ARM compilers continue the 3.0.1 line above every PS2 and PSP build: `MWCC_VER` is 1000 plus the ARM build
  (b137: 1137), so `V301_SINCE(n)` and `MWCC_PS2_SHARED` take ARM into the 3.0.1 code it keeps, while `PS2_*`,
  `PSP_*` and `MWCC_PSP` leave it out. `MWCC_ARM` names the target, and `ARM_SINCE/ARM_BEFORE(n)` (n an ARM build
  number) split ARM builds. An ARM build passes `-DMWCCPSP=1 -DMWCCARM=1 -DMWCCARM_BUILD=<n>`.
- The old line, 2.3.3 to 3.0 b52: `MWCC_OLD` is the build's date as YYYYMMDD (0 in a 3.0.1 build), tested with
  `OLD_IS`, `OLD_BEFORE` and `OLD_SINCE` (`OLD_233`, `OLD_011126`, `OLD_020123`, `OLD_B69`, `OLD_B52`, and places
  for b22, b38 and b50), or `MWCC_OLD_LATE` (b52's code, from `OLD_LATE_FIRST` on) and `MWCC_OLD_EARLY` (b69's
  and older). Their back end is the 3.0.1 tree's (`MWCCPS2 && MWCC_OLD`); a build selects its place with
  `-DMWCCPS2_B69=1` plus its own `-DMWCCPS2_B<x>=1`.
- Assert lines: each build whose asserts name other lines than the sources' sets its `CError_*_SHIFT` around the
  functions concerned (`CError_P210_SHIFT` for PSP 210, `CError_B198_SHIFT` for PS2 198, ...), stacked on the
  shifts of the builds it descends from (`include/compiler/CError.h`).

`tools/check_guards.py` (run in CI) rejects a guard that compares `MWCC_VER` or `MWCC_OLD` directly, or uses the build
inputs or the retired per-build names (`MWCCPS2_BUILD`, `MWCCPSP_BUILD`, `MWCCARM`, `MWCCARM_BUILD`, `MWCC_CORE`,
`MWCCPSP_B210`, `MWCCPS2_B87`, ...), so that no 3.0.1 range can catch an older build by accident.

The native build compiles the units with clang (`-fwrapv -fno-strict-aliasing -fsigned-char -fshort-enums`, LP64
paths under `MWCCPSP_NATIVE`), and takes what the sources don't define (parser tables, strings, data tables) from the
original executable at build time, using the symbol files' addresses. What no test reaches may still be missing: the
program stops with "not implemented" at the first function without source.

## mwccpsp (PSP 3.0.1 build 219)

```sh
mkdir -p orig/PSP_3_0_1 && cp /path/to/mwccpsp.exe orig/PSP_3_0_1/
python3 tools/mwccpsp/native_build.py -o build/PSP_3_0_1/mwccpsp
```

or in Docker, which downloads the original itself:

```sh
docker build -f tools/mwccpsp/Dockerfile -t mwccpsp .
docker run --rm -v "$PWD/build:/out" mwccpsp
```

The data tables' addresses are in `config/PSP_3_0_1/symbols*.txt`. Everything the Symphony of the Night PSP build
reaches gives identical objects at every optimization level.

## mwccpsp build 210 (PSP 3.0.1 build 210, 2006-03-08)

```sh
python3 tools/mwccpsp/b210/get_orig.py      # orig/PSP_3_0_1_b210/, from decomp.me's public image, checked by digest
python3 tools/mwccpsp/b210/native_b210.py -o build/PSP_3_0_1_b210/mwccpsp
```

or `docker build -f tools/mwccpsp/b210/Dockerfile -t mwccpsp-b210 .`. The same sources as 219 with
`-DMWCCPSP_BUILD=210`; `native_b210.py --gen` regenerates its data tables in `src/native/psp/b210/`, and the build maps
names through `config/PSP_3_0_1b210/native/`.

b210 was linked the same day as the PS2 compiler's build 210, with the same host as 219 (CodeWarrior for Windows 9.2,
linker 3.2): 2,186 functions of our sources compiled with 9.2 occur verbatim in it, 541 with 8.3
(`tools/mwccpsp/b210/re/discover.py --host`). `tools/mwccpsp/b210/re/align.py` aligns it with 219 function by function
(4,113 each, 4,056 identical once relocated operands are masked) and writes the address map, the function table and
219's names moved to b210. Its data is laid out as 219's but for a 0x800 byte shorter `.bss` (the macro token stack).
Where the other 57 functions differ, b210 mostly has the PS2 b210 code:

- no `\u`/`\U` escapes; characters in a short (`tquot`); macros nest 128 deep and expand to 128 KB (219: 256, 1 MB)
- `CodeGen_CheckExpr` passes assignments and casts; the asm operand parser has no parenthesized form; GCC asm's `o`
  constraint is its own kind; an asm function does not restore `cplusplus`/`asmpoundcomment`
- `wchar_t` is an unsigned short to the back end (loads, stores, DWARF, the value of an assignment)
- a byte load after a word store of the same address is classed as the halfword case; logical operations do not clear
  their operands first
- assert lines (`tools/mwccpsp/b210/re/assert_shifts.py` finds and places the shifts; `re/objdiff.py` checks them
  against our 219 objects)

The tests give identical objects except where 219's native fails too; `escapes.c` uses `\U`, which b210's original
rejects with the same errors as the native (`tests/known-failures-psp210.txt`).

## mwccpsp build 205 (PSP 3.0.1 build 205, 2005-12-27)

```sh
python3 tools/mwccpsp/b205/get_orig.py      # orig/PSP_3_0_1_b205/, from decomp.me's public image, checked by digest
python3 tools/mwccpsp/b205/native_b205.py -o build/PSP_3_0_1_b205/mwccpsp
```

or `docker build -f tools/mwccpsp/b205/Dockerfile -t mwccpsp-b205 .`. The same sources as 219 with
`-DMWCCPSP_BUILD=205`; `native_b205.py --gen` regenerates its data tables in `src/native/psp/b205/`, and the build maps
names through `config/PSP_3_0_1b205/native/` (`tools/mwccpsp/b210/re/align.py --build 205`: 219's names moved to 205).

b205 was linked two minutes after the PS2 compiler's build 205, with the same host (CodeWarrior for Windows 9.2,
linker 3.2): 2,193 functions of our sources compiled with 9.2 occur verbatim in it, 543 with 8.3 and 55 with Pro 6
(`tools/mwccpsp/b210/re/discover.py --build 205 --host`). It has 4,112 functions to 210's 4,113 and the same data but
for a 4 byte shorter `.bss`. It has b210's code everywhere b210 differs from 219 (the code b210 shares with the
PS2 compiler is `MWCC_PS2_SHARED`: every such function is byte-identical in 192, 201, 205 and 210), and where 26 functions differ from
210 it mostly has the older PS2 builds' (b145's) code, under `PSP_BEFORE(210)`:

- C declarations mix with statements only in C++ (not in C99); `.start` is expanded inline and `.end` records the frame
  (no `func_0048EE70`); unreachable blocks are always deleted (210 keeps them when an asm statement is a
  `jr`/`jalr`, `data_0062525C`); a relocation has no `unk38 == 2` case
- the asm operand parser declares no label for an unknown identifier; no `l` operands; `U` operands are offsets, never
  labels; the binary encoder writes no label word for `A`/`U` and has no second `BE_EncodeFinal` case
- the branch delay slot filler keeps an instruction marked 5 (not 6) out of a slot, tested before a branch-likely move
- assert lines (`tools/mwccpsp/b210/re/assert_shifts.py --build 205 --newer 210`)

The tests give the same results as b210's (`tests/known-failures-psp205.txt`; `escapes.c` uses `\U`, which b205's
original rejects too).

## mwccpsp build 201 (PSP 3.0.1 build 201, 2005-11-01)

```sh
python3 tools/mwccpsp/b201/get_orig.py      # orig/PSP_3_0_1_b201/, from decomp.me's public image, checked by digest
python3 tools/mwccpsp/b201/native_b201.py -o build/PSP_3_0_1_b201/mwccpsp
```

or `docker build -f tools/mwccpsp/b201/Dockerfile -t mwccpsp-b201 .`. The same sources as 219 with
`-DMWCCPSP_BUILD=201`; `native_b201.py --gen` regenerates its data tables in `src/native/psp/b201/`, and the build maps
names through `config/PSP_3_0_1b201/native/` (`tools/mwccpsp/b210/re/align.py --build 201`).

b201 has the same host as 205 (CodeWarrior for Windows 9.2, linker 3.2): 2,199 functions of our sources compiled with
9.2 occur verbatim in it, 543 with 8.3 and 55 with Pro 6 (`tools/mwccpsp/b210/re/discover.py --build 201 --host`). It
has 205's 4,112 functions, 4,082 of them identical; its `.data` is 8 bytes shorter (no `"fabsf"`). Where 30 functions
differ from 205 it mostly has the PS2 builds' b145/b198 code, under `PSP_BEFORE(205)`:

- a number's `b`/`f` suffix is accepted only in GCC-style asm (205: also when preprocessing); the asm statement
  scanner does not refresh the source position inside a GCC-style string; there is no `fabsf` intrinsic
- a `;` does not end a VFPU prefix operand (`vpfxs`, `vpfxt`, `vpfxd`)
- a byte or halfword load of what a store of its size wrote is a plain copy (`func_0048FFA0`), and the store's value is
  sign-extended by the store's size (`func_00548510`); `func_0054A5F0` tests the operand as is; the copy propagation
  test checks 0x8 on every operand (`func_00545170`)
- assert lines (`assert_shifts.py --build 201 --newer 205`): `CPrec_GetTypeTemplDepPatch` does not test a qualified
  template's arguments for null, and every later assert in `CPrec.c` is 3 lines up

The tests give the same results as b205's (`tests/known-failures-psp201.txt`).

## mwccpsp build 192 (PSP 3.0.1 build 192, 2005-08-21)

```sh
python3 tools/mwccpsp/b192/get_orig.py      # orig/PSP_3_0_1_b192/, from decomp.me's public image, checked by digest
python3 tools/mwccpsp/b192/native_b192.py -o build/PSP_3_0_1_b192/mwccpsp
```

or `docker build -f tools/mwccpsp/b192/Dockerfile -t mwccpsp-b192 .`. The same sources as 219 with
`-DMWCCPSP_BUILD=192`; `native_b192.py --gen` regenerates its data tables in `src/native/psp/b192/`, and the build maps
names through `config/PSP_3_0_1b192/native/` (`tools/mwccpsp/b210/re/align.py --build 192`).

b192 has the same host as 201 (CodeWarrior for Windows 9.2, linker 3.2): 2,197 functions of our sources compiled with
9.2 occur verbatim in it, 542 with 8.3 and 55 with Pro 6 (`tools/mwccpsp/b210/re/discover.py --build 192 --host`). It
has 4,111 functions to 201's 4,112 (no `func_00488D60`); its `.data` is 56 bytes longer (three more pragmas). It has
the code b210 shares with the PS2 compiler, and where it differs from 201 it is under `PSP_BEFORE(201)`:

- `#pragma usefloatacc`, `padloop` and `dividefix` set three of the MIPS panel's bytes (`mips_option3C`, `3D`, `3B`)
- a number's `b`/`B` suffix does not look at the next character (as b145); an inline asm instruction does not move
  other-class register variables through a temporary (there is no `func_00488D60`)
- only a float can take a floating-point argument register (`func_00438A90`: a struct of one float is passed as
  integers), and a float that is neither hard nor soft asserts
- an int widened to an unsigned long long always takes a zero high word (`func_00495500`); a long long compared with
  a constant subtracts its halves with `sub` (`addi`), not `subu` (`func_00492050`)
- a local static's stores are deleted with its loads (`func_00545DA0`); `mfhi` and `mflo` have opcode flag 0x4000
- assert lines (`assert_shifts.py --build 192 --newer 201`): most of `CodeGen.c` is 7 lines down, `lex` 58 up,
  `mips.c` 4 up and `InlineAsmMIPS.c` 65 or 66 up (`assert_shifts.py` also counts `func_00492050`'s opcode as a shift)

The tests give the same results as b201's (`tests/known-failures-psp192.txt`).

## mwccps2 (PS2 3.0.1 build 210)

```sh
python3 tools/mwccps2/get_orig.py      # orig/PS2_3_0_1/mwccps2.exe, from decomp.me's public image, checked by digest
python3 tools/mwccpsp/native_build.py --ps2 -o build/PS2_3_0_1/mwccps2
```

or `docker build -f tools/mwccps2/Dockerfile -t mwccps2 .`. `tools/mwccps2/native_ps2.py` regenerates the PS2 data
tables in `src/native/ps2/` (CI checks they come out as committed); the sources name PSP addresses, so the build maps
names through `config/PS2_3_0_1/symbols.txt` and `config/PS2_3_0_1/addrmap.csv` (`tools/mwccps2/ps2_map.py`).

Every unit of the Persona 4 decompilation (1,008 C files, RenderWare at `-O4,p`) gives identical objects except
`g_data.c`, which the original itself doesn't reproduce from its captured inputs.

## mwccps2 build 198 (PS2 3.0.1 build 198, 2005-10-11: Sonic Riders: Zero Gravity)

```sh
python3 tools/mwccps2/b198/get_orig.py      # orig/PS2_3_0_1_b198/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b198/native_b198.py -o build/PS2_3_0_1_b198/mwccps2
```

or `docker build -f tools/mwccps2/b198/Dockerfile -t mwccps2-b198 .`. The same sources as b210 with
`-DMWCCPS2_BUILD=198`; `native_b198.py --gen` regenerates its data tables in `src/native/ps2/b198/`, and the build maps
names through `config/PS2_3_0_1b198/native/` (generated from the research tree's b198 name map).

Sonic Riders: Zero Gravity (PS2) was built with b198. Its corpus is every PS2 corpus above replayed through the original b198 (7,499 cases: Persona 4, Persona 3 FES,
Yakuza, Monster Hunter, Silent Hill 3, Yu-Gi-Oh! Duelists of the Roses). The native gives identical objects for 6,614.
The other 885 depend on b198 reading memory it never initialised: 40 the original itself doesn't reproduce from one work
directory to another, and 845 follow an operand's rclass/flags left over on the stack (`func_004C3C60` never writes
them; copy propagation tests `flags & 8`). Replaying the words the original reads there into the native makes all 845
match (`tools/mwccps2/b198/residue/` and `tools/mwccps2/b198/corpus-ub.txt`).

## mwccps2 build 205 (PS2 3.0.1 build 205, 2005-12-27)

```sh
python3 tools/mwccps2/b205/get_orig.py      # orig/PS2_3_0_1_b205/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b205/native_b205.py -o build/PS2_3_0_1_b205/mwccps2
```

or `docker build -f tools/mwccps2/b205/Dockerfile -t mwccps2-b205 .`. The same sources as b210 with
`-DMWCCPS2_BUILD=205`; `native_b205.py --gen` regenerates its data tables in `src/native/ps2/b205/`. b205 sits between
b198 and b210 and was built the same way (CodeWarrior 9.2, linker 3.2, the same section layout): 3,813 of b198's
4,065 functions and 3,841 of b210's 4,067 occur in it byte for byte once absolute addresses and calls are masked, and
compiled with 9.2 our units match 3,106 of its functions (with CodeWarrior 8.3, 875; with Pro 6, 134). So its name map,
`config/PS2_3_0_1b205/native/`, is b198's and b210's moved over by aligning the executables
(`tools/mwccps2/b205/gen_config.py`: identical functions, the addresses their relocation slots and calls agree on,
then order, call targets and instruction similarity for the functions that changed; `pairs.csv` lists each b205
function's b198 and b210 counterpart). `tools/mwccps2/b205/fn.py NAME` diffs one function against ours.

Where b198 and b210 differ, b205 has b210's code in the tokenizer's `intsuffix` and `tzero`, the inline assembler's
statement scanner and operand counting, the fabsf intrinsic, the peephole pass, the 64-bit high-word clear, the
store/load pairs and copy propagation, and b198's elsewhere (statements, the directive scanner, the binary encoder,
the scheduler's slot copy). Its CodeGen.c asserts are 7 lines before b198's. The test suite gives b210's result.

## mwccps2 build 151 (PS2 3.0.1 build 151, 2005-03-17)

```sh
python3 tools/mwccps2/b151/get_orig.py      # orig/PS2_3_0_1_b151/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b151/native_b151.py -o build/PS2_3_0_1_b151/mwccps2
```

or `docker build -f tools/mwccps2/b151/Dockerfile -t mwccps2-b151 .`. The same sources as b210 with
`-DMWCCPS2_BUILD=151`; `native_b151.py --gen` regenerates its data tables in `src/native/ps2/b151/`. b151 sits between
b119 and b198, a month after b145, and was built the same way (CodeWarrior 9.2, linker 3.2, the same section layout as
b145 and b198): 3,665 of b198's 4,065 functions and 3,508 of b119's 4,171 occur in it byte for byte once absolute
addresses and calls are masked, and compiled with 9.2 our units match 3,219 of its 4,204 functions (with CodeWarrior
8.3, 954; with Pro 6, 141). Its name map, `config/PS2_3_0_1b151/native/`, is b198's and b119's moved over by aligning
the executables (`tools/mwccps2/b151/gen_config.py`, as b205's; `pairs.csv` lists each b151 function's b198 and b119
counterpart). `tools/mwccps2/b151/fn.py NAME` diffs one function against ours. It links b198's MSL and runtime.

Where the sources tell b145 from b198, b151 mostly has b145's code (the functions checked, the delay slot filler, the
latency model and the opcode table among them, are b145's byte for byte), with these of b198's: `mwabi_bitfields`
(and one byte fewer after `asmpoundcomment`), the GCC asm constraints, attributes after an initializer, the unroller's
count, an IroLoop cast, three inline assembler functions and `pipeline1`, and the operand residue (`VReg.c`). The
scheduler takes b119's latencies in b151's opcode numbers, and the delay slot filler copies no instruction into a
branch-likely slot. The test suite gives 400 of 461 (27 cases are ones the original rejects).


## mwccps2 build 103 (PS2 3.0.1 build 103, 2004-05-28)

```sh
python3 tools/mwccps2/b103/get_orig.py      # orig/PS2_3_0_1_b103/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b103/native_b103.py -o build/PS2_3_0_1_b103/mwccps2
```

or `docker build -f tools/mwccps2/b103/Dockerfile -t mwccps2-b103 .`. The same sources as b210 with
`-DMWCCPS2_BUILD=103`; `native_b103.py --gen` regenerates its data tables in `src/native/ps2/b103/`. b103 sits
between b95 and b119 and, like b119, was built with CodeWarrior 9.2 (linker 3.2; b95 has 8.3's 3.0): compiled with 9.2
our units match 2,627 of its functions (658 KB; with 8.3, 595 small ones; with Pro 6, 62). So its name map,
`config/PS2_3_0_1b103/native/`, is b119's moved over by aligning the executables (3,777 of b119's 4,171 functions
occur in it byte for byte once absolute addresses and calls are masked), with the names only b95's map has where their
placement is sure (`tools/mwccps2/b103/gen_config.py`; `pairs.csv` lists each b103 function's b119 and b95
counterpart). `tools/mwccps2/b103/fn.py NAME` diffs one function against ours.

b103 has b95's options (no `cse_hard_reg_*` pragmas, so b95's copts layout and front-end hook) and most of b95's
back end (loops, scheduling and delay slots, stack arguments, ranges, the operand residue), but b119's opcode
numbering (0x409 opcodes), alias rules, `strengthreductionstrict`, `c ? 0 : 1`, labels after asm statements and VU0
move flags. Its own: an opcode table whose VU0 multiply-add formats have no accumulator operand
(`OpcodeTablePS2B103.c`, `gen_opcode_table.py`), construction loops that test `!=`, and inline functions' back-end
options saved field by field as in b52 (b95's original does both of these too). Its asserts are b119's, with
`CError_B103_SHIFT` where they differ (`assertlines.py`). The test suite gives 381 of 461 identical objects (b119 368, b95 361);
the rest are tests the original rejects or that fail for b119 too.

## mwccps2 build 87 (PS2 3.0.1 build 87, 2003-12-08)

```sh
python3 tools/mwccps2/b87/get_orig.py      # orig/PS2_3_0_1_b87/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b87/native_b87.py -o build/PS2_3_0_1_b87/mwccps2
```

or `docker build -f tools/mwccps2/b87/Dockerfile -t mwccps2-b87 .`. The build before b95, made the same way
(CodeWarrior for Windows 8.3, a 3.0 linker, the same section layout): 3,751 of b95's 4,219 functions occur in it byte
for byte once absolute addresses and calls are masked, and compiled with 8.3 our units match 2,331 of its functions
(with 9.2, 565; with Pro 6, 11 of a 646-function sample where 8.3 gives 343). So its name map,
`config/PS2_3_0_1b87/native/`, is b95's moved over by aligning the executables (`tools/mwccps2/b87/gen_config.py`, as
b205's); `fn.py NAME` diffs one function against ours (`--vs-b95` against b95's original), `assertlines.py` finds and
sets its assert lines, `opnames.py` compares the opcode numbering and `gen_opcode_table.py` writes its opcode table.
`exact.py b87` needs CodeWarrior 8.3's `mwcc.exe` as `cw83/` in the host compilers.

Where b87 differs from b95 (under `PS2_BEFORE(95)`): no `memoryrewrite`, `mips_option47` or `mips_option3D` options
(`COPTS_B95_FIELDS`); 0x36 fewer opcodes (b95's empty slots 0x125..0x14C, madd .. wait and the slots after them:
`PS2_OP_B95`, `src/psp/backend/OpcodeTablePS2B87.c`) and 40 fewer intrinsics; an HI operand does not make its
instruction noreorder (so the scheduler pairs a multiply as b87 does); b119's pointer-parameter alias and no
worst-case part rule; a read-only class object is writable only with a destructor; a bitfield's self-assignment
propagates; a range whose bounds cross stays known; no narrowing after a fast float to char/short conversion; the inline
assembler's noreorder clears only the 0x4000 flag (as b69). The test suite gives b95's result.

## mwccps2 build 95 (PS2 3.0.1 build 95, 2004-03-09: Mega Man X Collection)

```sh
python3 tools/mwccps2/b95/get_orig.py      # orig/PS2_3_0_1_b95/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b95/native_b95.py -o build/PS2_3_0_1_b95/mwccps2
```

or `docker build -f tools/mwccps2/b95/Dockerfile -t mwccps2-b95 .`. The same sources as b210 with
`-DMWCCPS2_BUILD=95`; where b95 differs from b119 the code is under `PS2_BEFORE(119)` (b119's own differences
are under `PS2_BEFORE(120)`, so b95 shares them). b95 was built with CodeWarrior for Windows 8.3, not 9.2, so its
name map (`config/PS2_3_0_1b95/native/`) was made from our sources compiled with 8.3 (`tools/mwccps2/b95/re/`); the
differences ported (options, opcode numbering, pointer-parameter aliases, loop counts, delay slots) are listed in
`tools/mwccps2/b95/README.md`. `exact.py b95` needs CodeWarrior 8.3's `mwcc.exe` as `cw83/` in the host compilers.

Its corpus is every C file of the [mmx4 decompilation](https://github.com/sozud/mmx4)'s PS2 code compiled by the
original b95 with eight flag sets (3,672 cases: the project flags, -O0 to -O4,s, no inlining, small data) plus every
other PS2 corpus's inputs replayed through it (6,491: Persona 4, Persona 3 FES, Yakuza, Monster Hunter, Silent Hill 3,
Duelists of the Roses), 10,163 cases (`tools/mwccps2/b95/corpus/`). The native gives identical objects for 8,889
(MMX4 3,499 of 3,672; -O0 and -O1 all). All 1,274 others depend on b95 reading memory it never initialised, an
operand's flags left over on the stack as in b119: with the original's own words replayed (recorded by a copy that
leaves the stack alone) the native matches 1,270 of them, and the rest change with the original's environment
(`tools/mwccps2/b95/residue/` and `tools/mwccps2/b95/corpus-ub.txt`).

## mwccps2 build 119 (PS2 3.0.1 build 119, 2004-09-14: Persona 3 FES)

```sh
python3 tools/mwccps2/b119/get_orig.py      # orig/PS2_3_0_1_b119/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b119/native_b119.py -o build/PS2_3_0_1_b119/mwccps2
```

or `docker build -f tools/mwccps2/b119/Dockerfile -t mwccps2-b119 .`. The same sources as b210 with `-DMWCCPS2_BUILD=119`. b119 is older than b145 and shares its paths where the sources
test `PS2_BEFORE(198)` or `PS2_BEFORE(210)`; where it differs from both, the code is under `V301_IS(119)`. The largest
difference is the opcode table: b119 has no `nop.bl` (b145/b210 0xBB), so every opcode above it is one lower, which
the sources write as `PS2_OP(n)` (include/psp/BE.h). `native_b119.py --gen` regenerates its data tables in
`src/native/ps2/b119/`, and the build maps names through `config/PS2_3_0_1b119/native/` (generated from the research
tree's b119 name map).

Its corpus is the Persona 4 corpus replayed through the original b119 (1,007 cases; the P4 project builds its
RenderWare block with b119) plus every C unit of the [Persona 3 FES decompilation](https://github.com/snaku/Persona3-FES-Decompilation)
compiled by b119 (111). The native gives identical objects for 884 of 1,118. The other 234 depend on b119 reading
memory it never initialised, mostly an operand's flags left over on the stack, as in b198
(`tools/mwccps2/b119/residue/` and `tools/mwccps2/b119/corpus-ub.txt`).

## mwccps2 3.0 011126 (2001-11-26: Persona 3 FES's game code)

```sh
python3 tools/mwccps2/b011126/get_orig.py   # orig/PS2_3_0_011126/ and orig/PS2_3_0_1_b145/, checked by digest
python3 tools/mwccps2/b011126/native_b011126.py -o build/PS2_3_0_011126/mwccps2
```

or `docker build -f tools/mwccps2/b011126/Dockerfile -t mwccps2-b011126 .`. Persona 3 FES builds its game code with
011126 and its RenderWare units with b119. 011126 is b69's code with its own differences, built from the b69 sources
with `OLD_IS(OLD_011126)` (see `tools/mwccps2/b011126/README.md`). Its corpus is every PS2 corpus's inputs replayed
through the original (6,245 cases); the native gives identical objects for 6,067, Persona 3 FES 110 of 111. The other
178 depend on b69's arena residue, a constant's `hascall` byte left over from an earlier allocation
(`tools/mwccps2/b011126/corpus-ub.txt`).

## mwccps2 3.0.1 020123 (2002-01-23)

```sh
python3 tools/mwccps2/b020123/get_orig.py   # orig/PS2_3_0_1_020123/ and orig/PS2_3_0_1_b145/, checked by digest
python3 tools/mwccps2/b020123/native_b020123.py -o build/PS2_3_0_1_020123/mwccps2
```

or `docker build -f tools/mwccps2/b020123/Dockerfile -t mwccps2-b020123 .`. 020123 is 011126's code two months on
(4,378 of 011126's 4,406 functions byte for byte), built like 011126 with CodeWarrior Pro 6. It has b69's driver and a
few of b69's functions back, and two changes of its own. It builds from the b69 sources with `OLD_IS(OLD_020123)`:
011126's differences are under `MWCC_OLD_011126_LINE`, which covers both builds (see
`tools/mwccps2/b020123/README.md`). The exact build compiles b69's units, and the name map and function table are
011126's, moved by alignment. The native gives identical objects for 274 of the 461 test cases, as 011126's does.

## mwccps2 2.3.3 (2000-09-06: Yu-Gi-Oh! Duelists of the Roses)

```sh
python3 tools/mwccps2/b233/get_orig.py      # orig/PS2_2_3_3/, from decomp.me's public image, checked by digest
python3 tools/mwccps2/b233/native_b233.py -o build/PS2_2_3_3/mwccps2
```

The oldest PS2 line: b69's code (the GameCube 2.x front end and optimizer with the MIPS back end) with 2.3.3's own
differences under `OLD_IS(OLD_233)` (include/compiler/mwcc_core.h; it builds with `-DMWCCPS2_B69=1
-DMWCCPS2_B233=1`, so every b69 path applies to it too). Its opcode numbers come from `src/psp/backend/OpMap233.c`;
the native reads one operand layout throughout (`MWCCPS2_B233_OPS301`). The exact build compiles b69's units with
CW Pro 5.3 at 2.3.3's level (`-opt level=4,speed`), and the name map and function table come from the research
tree's 2.3.3 work (`tools/mwccps2/b233/`).

Its corpus is the Duelists of the Roses decompilation plus the other PS2 corpora replayed through 2.3.3 (1,637
cases). The cases the native can't match depend on memory 2.3.3 never initialises (`tools/mwccps2/b233/corpus-ub.txt`,
`tools/mwccps2/b233/residue/`).

The matching build checks b198's code against the original as a whole, the way the GameCube versions are checked:

```sh
python3 tools/mwccps2/b198/configure.py   # build.ninja and objdiff.json, in place of configure.py's
ninja
```

It splits the original into one object per original source file (`config/PS2_3_0_1b198/splits.txt` and
`symbols.txt`, with delink), compiles each unit this tree has with the command line `tools/exact` gives it, compares
each with objdiff and checks where every relocation and case table points (`build/PS2_3_0_1b198/report.json`), then
links the original back together, the units in `config/PS2_3_0_1b198/matching.txt` from their compiled objects, and
checks it against its SHA-1. `tools/mwccps2/b198/names.py --write`, after `tools/exact/exact.py b198`, gives
`symbols.txt` the names the sources use and the exact functions' lengths.

b198's C library units (`src/msl/`) compile CodeWarrior 9.2's own library sources, as the GameCube versions compile
their discs' library. The matching build fetches them; before running `tools/exact/exact.py b198` on its own, fetch
them with `python3 tools/download_tool.py msl92 build/msl92/ok`.

## mwccps2 builds 69 and 52 (Silent Hill 3, Monster Hunter)

```sh
python3 tools/mwccps2/b69/get_orig.py   # orig/PS2_3_0_3_b69/, orig/PS2_3_0_1_b145/: decomp.me's images, checked by digest
python3 tools/mwccps2/b69/native_b69.py -o build/PS2_3_0_3_b69/mwccps2
python3 tools/mwccps2/b52/get_orig.py   # orig/PS2_3_0_b52/, orig/PS2_3_0_1_b145/
python3 tools/mwccps2/b52/native_b52.py -o build/PS2_3_0_b52/mwccps2
```

or `docker build -f tools/mwccps2/b69/Dockerfile -t mwccps2-b69 .` (or `b52`). Build 69 is the GameCube 2.x front end
and optimizer with mwccps2's MIPS back end; build 52 is build 69's code plus 3.0.1's IRO optimizer (with eight passes
not there yet), C99 designated initializers and GCC statement expressions. `tools/mwccps2/native_core.py` builds
either from `tools/mwccps2/<build>/units.txt` (each unit with its defines: no `MWCCPSP` for the GameCube-era units,
`MWCCPSP MWCCPS2` for the back end, `MWCCPSP` for b52's IRO optimizer). Units only these builds have
are in `src/native/b69/` or excluded from the PSP build in `config/PSP_3_0_1/psp-exclude.txt`. What the units leave
undefined is resolved from each build's `glue/` and `symbols*.txt`: parser tables and strings from its own exe, the
copied back end's data tables from b145.

- b52: every unit of the Monster Hunter corpus (4,607 cases: the mh1-xbox decompilation's PS2 units for each
  version, and the Persona 4 units replayed through b52) gives identical objects, and so does mh1-xbox's own build;
  18,430 of 18,434 of those cases recompiled at `-O0` to `-O4,p` (the 4 left are `g_data.c`), and 3,836 of 3,838
  cases recaptured with b52 from Silent Hill 3, Persona 4, Yu-Gi-Oh! Duelists of the Roses and Persona 3 FES.
- b69: 1,029 of the 1,084 Persona 4 units compiled by b69 give identical objects. The other 55 depend on b69 reading
  memory it never initialised (a constant node's `hascall` byte left over from earlier allocations, and an operand's
  class byte on the stack), so no rebuild can reproduce them deterministically; `tools/mwccps2/b69/corpus-ub.txt`
  lists them with the evidence (replaying the bytes b69 read makes all 55 match).
- C++ is largely untested on both.

## mwccarm (Nintendo DS ARM 3.0 build 137, 2008-01-26: Pokemon HeartGold/SoulSilver)

Work in progress. The native is a skeleton: the driver and option parser of b137, with the
compiler not yet plugged in (`python3 tools/mwccarm/native_build.py`).

```sh
python3 tools/mwccarm/b137/get_orig.py      # orig/ARM_3_0_b137/, from decomp.me's public image, checked by digest
python3 tools/exact/exact.py arm137
```

- **Sources:** the same as PSP 219, with `-DMWCCARM=1 -DMWCCARM_BUILD=137` (host CodeWarrior 9.2).
  ARM's changes to shared code are under `MWCC_ARM`. Files only ARM has go in `src/arm/`.
- **Name map:** `config/ARM_3_0_b137`, written by `tools/mwccarm/b137/re`. `remap.sh` rebuilds it
  (byte search, code-shape pairing within the assert-string source files, harvested relocations).
- **What carries over:** the driver and CodeWarrior 9.2's MSL largely verbatim. The front end and
  optimizer are reworked from ours. The back end, the middle layer and DWARF 2 are new.
- **Plan:** the per-file inventory and the work streams are in `tools/mwccarm/b137/INVENTORY.md`.
- **Tests:** `tools/mwccpsp/test.py --arm` runs the corpus with ARM flags.

## mwccarm builds 131, 136, 138 and 139 (Nintendo DS ARM 3.0, next to b137)

| build | date | community name | user |
|---|---|---|---|
| 131 | 2007-04-03 | 2.0sp1p5 | Sonic Rush Adventure |
| 136 | 2007-10-01 | 2.0sp2 | |
| 138 | 2008-04-07 | 2.0sp2p3 | |
| 139 | 2009-05-29 | 2.0sp2p4 | |

Each is b137 plus its differences: b137's units with `-DMWCCARM_BUILD=<n>`, code only some builds have
under `ARM_SINCE(n)` / `ARM_BEFORE(n)`, and b137's name map moved to the build's exe.

```sh
python3 tools/mwccarm/builds/get_orig.py 131 136 138 139    # orig/ARM_3_0_b<n>/, from decomp.me's public images, checked by digest
python3 tools/mwccarm/builds/gen_config.py 131 136 138 139  # config/ARM_3_0_b<n>, moved from b137's map: rerun after every b137 remap
python3 tools/mwccarm/builds/delta.py 131 136 138 139       # tools/mwccarm/builds/b<n>/DELTA.md: what differs from b137
python3 tools/exact/exact.py arm131 arm136 arm138 arm139
python3 tools/mwccarm/native_build.py --build 131 --compiler # build/ARM_3_0_b131/native/<arch>/mwccarm
```

## Testing

`tools/mwccpsp/test.py` compiles the files in `tools/mwccpsp/tests/` with a native build and the original and
compares the objects (`tests/known-failures-<psp|ps2>.txt` lists what isn't reproduced yet):

```sh
python3 tools/mwccpsp/test.py --cc build/PSP_3_0_1/mwccpsp --orig "wibo orig/PSP_3_0_1/mwccpsp.exe"
python3 tools/mwccpsp/test.py --ps2 --cc build/PS2_3_0_1/mwccps2 --orig "wibo orig/PS2_3_0_1/mwccps2.exe"
python3 tools/mwccpsp/test.py --cc build/PSP_3_0_1_b210/mwccpsp --orig "wibo orig/PSP_3_0_1_b210/mwccpsp.exe" \
    --known tools/mwccpsp/tests/known-failures-psp210.txt
python3 tools/mwccpsp/test.py --cc build/PSP_3_0_1_b205/mwccpsp --orig "wibo orig/PSP_3_0_1_b205/mwccpsp.exe" \
    --known tools/mwccpsp/tests/known-failures-psp205.txt
python3 tools/mwccpsp/test.py --cc build/PSP_3_0_1_b201/mwccpsp --orig "wibo orig/PSP_3_0_1_b201/mwccpsp.exe" \
    --known tools/mwccpsp/tests/known-failures-psp201.txt
python3 tools/mwccpsp/test.py --cc build/PSP_3_0_1_b192/mwccpsp --orig "wibo orig/PSP_3_0_1_b192/mwccpsp.exe" \
    --known tools/mwccpsp/tests/known-failures-psp192.txt
```

The "Exact" badges come from `tools/exact/exact.py`: it compiles each compiler's units for Windows x86 with the
CodeWarrior version and flags the original was built with (CW 9.2 for b219, b210, b205, b201 and b192; Pro 6, 5.3 and 5 for b69 and
b52, under wibo), compares every function placed at an original address with the original's bytes (relocation slots
masked, every relocation checked to point at the right target), and counts the bytes of the original's function table
(`functions.csv`) that match. The units and flags are in each compiler's `exact_units.json`; the host compilers come
from the `compilers` branch of [sozud/mwcc-info](https://github.com/sozud/mwcc-info/tree/compilers):

```sh
git clone -b compilers https://github.com/sozud/mwcc-info build/mwcc-compilers
python3 tools/exact/exact.py --json-out build/exact/badges          # or: exact.py b69 mwccpsp ...
```

On every push to `mwccpsp`, `.github/workflows/exact.yml` runs it and commits the badges (`mwccpsp.json`,
`mwccps2.json`, `mwccps2-b52.json`, `mwccps2-b69.json`) to mwcc-info's main branch when they change.

Pushing a release tag (table above) builds that compiler for each platform in GitHub Actions and attaches the
binaries to a release (`.github/workflows/<compiler>-release.yml`).

## Where the code comes from

The compilers are matched function by function against the original executables in the
[Castlevania: Symphony of the Night decompilation](https://github.com/Xeeynamo/sotn-decomp) (branches
`mwccpsp-decomp` and `mwccps2-decomp`, under `tools/mwccpsp/` and `tools/mwccps2/`), which started from mweppc at
`919828d`. `tools/mwccpsp/sync_sotn.py` brings that tree over: changes to files mweppc has go behind `#if MWCCPSP`
with the original lines in the `#else`, new files are copied, and the result is clang-formatted.

| sotn-decomp `tools/mwccpsp/`                                        | here                                          |
| ------------------------------------------------------------------- | --------------------------------------------- |
| `src/**`, `include/**`                                              | `src/**`, `include/**` (guarded as above)     |
| `re/symbols.txt`, `re/symbols.manual.txt`, `config/psp-exclude.txt` | `config/PSP_3_0_1/`                           |
| `harness/{native,native_build,native_glue,pe,lint64}.py`            | `tools/mwccpsp/` (paths rewritten)            |
| `re/gen_{cc_psp,native_data,native_strings,opcode_table,parser_psp}.py` | `tools/mwccpsp/`                          |
| `../mwccps2/harness/native_ps2.py`                                  | `tools/mwccps2/native_ps2.py`                 |
| `../mwccps2/re/addrmap.csv`                                         | `config/PS2_3_0_1/addrmap.csv`                |

```sh
python3 tools/mwccpsp/sync_sotn.py ../sotn-decomp --rev <commit> [--ps2]
```

Builds 69 and 52 come from the same tree's `tools/mwccps2/b69/` (one source tree for both, b52 adding to b69), merged
here under the `MWCC_OLD` guards with each build's view checked against that tree's. See
[docs/mwccps2-regression.md](docs/mwccps2-regression.md) for how the PSP compiler was checked across the PS2 work.

## Contributing

- Format C with `clang-format -i`, and Python with `ruff format` and `ruff check` (the venv's pinned versions); CI
  checks both and builds every version with clang.
- Braces on every `if`, `else`, `for`, `while` and `do` body; flags are `TRUE` and `FALSE`.
- Keep each change behind the guard of the builds it belongs to, and check the others still compile what they did:
  the natives' code sections should not change for a build a change doesn't target.

## Credits

- [doldecomp/mweppc](https://github.com/doldecomp/mweppc), the CodeWarrior for GameCube decompilation this is a fork
  of, and through it Ninji's decompilation of the CodeWarrior Pro 7 Mac OS X compiler,
  [rayanht/mwcc](https://github.com/rayanht/mwcc) and
  [henriquegemignani/mwcc](https://github.com/henriquegemignani/mwcc).
- [decomp.me](https://decomp.me)'s compiler images (the originals the builds read their data from),
  [wibo](https://github.com/decompals/wibo) and [objdiff](https://github.com/encounter/objdiff).

## License

This decompilation is dedicated to the public domain (CC0, `LICENSE`).
