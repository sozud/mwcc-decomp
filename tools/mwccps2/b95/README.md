# mwccps2 3.0.1 build 95 (Mega Man X Collection: MMX4)

decomp.me `mwcps2-3.0.1b95-040309` (`get_orig.py`: the image's layer by digest; `mwccps2.exe` of
2004-03-09). The PS2 port of Mega Man X4 in Mega Man X Collection (`MMX4.BIN`, SLUS-21370) was
compiled with it; the [mmx4 decompilation](https://github.com/sozud/mmx4)'s PS2 branches build it with the
original under wibo (`tools/ps2/build.py`: `-O4,p -inline auto -sdatathreshold 0 ...`).

The native is b210's sources with `-DMWCCPS2_BUILD=95` (`native_b95.py`). b95 is the oldest build of
the 3.0.1 line here: where it differs from b119 the code is under `MWCCPS2_BUILD < 119` (b119's own
differences from b145/b210 are under `MWCCPS2_BUILD <= 119`, so b95 shares them).

## The host compiler: CodeWarrior 8.3

b95 was linked with a 3.0 linker (b119 and later: 3.2) and compiled with **CodeWarrior for Windows
8.3** (mwcc 3.0.3 build 343), not 9.2: functions of our sources compiled with 8.3 occur verbatim in
it (1,130 of a 3,654-function sample; with 9.2, 2). `config/PS2_3_0_1b95/native/exact_units.json` is
b119's unit list with that host (`cw83`, the 8.3 patch's `clt_patch_files/mwcc.exe`) and
`-DMWCCPS2_BUILD=95`. So the name map could not come from byte comparison with b119 (whose code 9.2
made); it comes from our own objects compiled with 8.3.

## The name map (`re/`)

`re/remap.sh` rebuilds `config/PS2_3_0_1b95/native/` and `src/native/ps2/b95/` from scratch:

| Step | What |
| ---- | ---- |
| `discover.py` | compiles every unit with CW 8.3 (`build/exact/b95/obj`) and places each function whose bytes (relocation slots and assert line operands masked) occur exactly once in b95's .text (`found.txt`); the relocations of placed functions give their targets' addresses (`refs.txt`, majority vote; `conflicts.txt`) |
| `fuzzy.py` | places more functions by what they refer to (Jaccard over known targets, mutual best, sizes within 2x; `fuzzy.txt`) |
| `harvest.py` | aligns our instructions with the original's for every placed function and reads the addresses of still unnamed targets from the aligned slots (`harvest.txt`) |
| `table_names.py` | aligns the generated parser/exe tables with b119's object by object and names the function pointers b95's tables hold (`tables.txt`) |
| `manual.txt` | addresses found by hand (tables b95's 8.3 build laid out differently, the macro opcode tables, the intrinsic opcode table) |
| `gen_config.py` | merges them (manual > found > tables > refs > harvest > fuzzy; a weaker source may not put a second name at an address b119 keeps apart, and in data a name
b119 lacks never shares an address with one it has: refs.txt names the generic back end's
`scratch_registers`/`reg_state`/`n_*_registers`, which the native also compiles with PPC sizes, and
an alias to them overflowed natively), pairs b119's functions with b95's (found anchors, then order between them), moves b119's other names (data through a content alignment of .rdata/.data and a content search per item) and writes `symbols.txt`, `addrmap.csv` (PSP -> b95) and `functions.csv` |

`gapcheck.py` flags native storage the map makes smaller than b119's (a name placed inside a table
shrinks the table's glue storage); `status.py` writes `build/b95-status.csv` (each placed function:
same / differs by N lines / unplaced).

## Finding what b95 does differently

The sources were exact for b119 in many places, but a byte diff against b95 is mostly the 8.3/9.2
difference, so most ports were found by behaviour:

- `re/irolog.sh CASE`: the IR optimizer's per-phase dump from the original (a copy patched to set
  `IRO_Log`, which nothing sets in a release build; `#pragma opt_alwaysdumpopts on`) and from the
  native (`MWCCPS2_IROLOG=2`), normalized and diffed. `re/irclassify.py` does it for a list of cases.
- `re/hook.py`: a copy of the original that calls b95's own printf on entry to chosen functions (or
  at any instruction) with arguments, globals or stack words; with the native's `MWCCPS2_NUMTRACE`
  (each IR phase and the linear count) and `MWCCPS2_NUMWATCH` (src/native/ps2/trace.c: where the
  count moves) this finds which call allocates differently.
- `re/patchexe.py`: a copy with bytes changed (a trap, a jump removed) to test a hypothesis.
- `re/fn.py NAME`: our function (CW 8.3, relocated into b95's address space with the map) against
  the original's, as a diff; `re/opnames.py` the opcode numbering; `re/copts_layout.py` our copts
  layout for a build (clang, i386); `re/gen_opcode_table.py` b95's opcode table initializer.

## Differences ported

- Options: no `cse_hard_reg_gpr/fpr/special/vu0` (`COPTS_B119_FIELDS`, include/compiler/CParser.h;
  copts 3 bytes shorter from b119 0x037, 4 from 0x043); the IRO hook is `func_004C3EC0` itself.
- Opcodes: 0x16 fewer real opcodes than b119 (`BE_NUM_OPCODES` 0x3F3, `BE_NUM_OPDEFS` 0x498); b95's
  0x3E5..0x3EE are madd .. wait where b119 has empty slots, so `PS2_OP` maps b119's 0x3E5..0x408
  outside the range and moves everything from 0x409 down 0x16 (include/psp/BE.h); the table is
  `src/psp/backend/OpcodeTablePS2B95.c` (generated).
- Aliases: a pointer that is neither restrict nor to const data still gets a distinct virtual alias,
  as a member of the worst case (0x492030), and a part of a virtual object may alias any whole object
  of the worst case (0x4913B0): a store through one pointer parameter keeps loads through another.
- Loops: the trip count numerator steps down with a -1 constant (0x589ED0); no range check or
  conversion of the limit (0x5897D0, as b52); the unroller's temporaries are not constant-evaluated
  first (0x5661D0); `CanRemoveRedundantLoop` tests 0x24401A (0x597220).
- Delay slots: b52/b69's filler for conditional branches, with the later builds' handling of an
  instruction of the block (0x4C3070).
- Scheduling: the latency function (0x4BF210) names the macro opcodes 0x453..0x456, b119's
  0x469..0x46C (`PS2_OP_B119`; a b119 literal under `MWCCPS2_BUILD <= 119` that b95 also compiles
  needs it from 0x409 on).
- Unsigned division by a constant shifts with `srl` (`PS2_OP(0xDA)`: the b198 path's literal was
  b210's number, `srlv` in b119 and b95).
- Inline asm: a partial `.xyzw` mask before a VU0 register clears the instruction's move flags and
  only `vmove` makes its register use+def (0x4930E4, b69's rule; b119 does it for every `&`
  format); `.set reorder`/`noreorder` clear and set `volatileasm` itself, b95 having no separate
  noreorder flag (0x4923C0, `ASM_NOREORDER`).
- Stack arguments: the code that loads an argument passed on the stack into its register clears
  `vi->reg` and then loads into and restores `vi->reg` itself (0x435841), so the load goes to `$zero`
  and the argument stays in memory, every use loading it again (`func_00437330`).
- Range propagation: a remainder's bounds are the operand bounds' remainders, as its division's
  (0x592A64), so a later `& 0xFFFF` of `(k * 176) % 65363` goes.
- `c ? 0 : 1`: made boolean first, then negated, as b52 (`!x ? 0 : 1` is `x` itself, unnormalized).
- Asm statements: a label after an asm statement ends the block's flags too (0x432DDD), so a GCC
  asm string's numeric label ends its `.set noreorder`.
- Opcode intrinsics: ids 0xB2..0x496 (0x455995; b210's generator tested 0xC6..0x4AB, so `__I_*`
  below 0xC6 reached the builtin switch's default).
- Inline functions: `CMach_Get/SetBackEndOptions` (0x4721F0/0x472000) copy b69's copts fields and
  four more (0x38 bytes; fastmath saved, not restored), not all of copts: a `#pragma inline_depth`
  at the end of the file reaches an inline function generated there.
- `CFunc_GenerateLoop` (0x47A33B): the element loop of a class array without a destructor runs
  while the cursor is not the bound (`ST_IFNGOTO` of `==`, `bne`), not while it is below it.
- Array declarators: the size is the 32-bit product, unchecked (0x4CCA55; no "size of type is too
  large").
- Kills: a call to `__clear` (a local array's zero fill) kills what any call does (0x571430 has
  no buffer-only case), so an address-taken local is loaded again after it.
- Diagnostics: the ambiguous-call message is never terminated (b119 and b210 too); natively the
  buffer starts zeroed, as the original's stack was in every case seen.
- Assert lines: `CError_B95_SHIFT` around the functions whose asserts moved
  (`re/assertlines.py` finds them, `re/apply_assert_shifts.py` writes the shifts;
  `re/assertmap.py [--write]` works from the raw bytes and puts each shift around the function the
  assert is written in, also an inlined callee's).
- Assert file names: CodeWarrior 8.3 keeps `__FILE__` at the real file across a `#line`, so beside
  each `#line` that names another file b95 sets `CError_FILE` (the file the asserts name).
- Opcode parameters: mips.c's instruction makers take the opcode as int (`MipsOp`), vformatpcode
  as a signed short (`FormatOp`); fp_library saves with sdc1 (b119: sdc2); the 64-bit to float
  conversions add with add.s/add.d and zero-extend with macro 0x82.
- Value numbering: `isCSEload` refuses flag 0x100 only (b119: 0x180).
- Precompiled headers: one more word before the sizes, the name table at 0xC8 (b119: 0xE8).
- CInt64.inc: b69's word loops (`CINT64_OLD`).
- The opcode table initializer (`OpcodeTablePS2B95.c`, generated) compiles to b95's bytes: the
  original parses 23 encodings from binary strings at run time (`bits("0100...")`), and chooses
  l.d's and s.d's macro opcodes in the argument.
- CMachine: a member's alignment tests the pointer type before the member pointer type.

`MWCCPS2_SCHEDDUMP=1` makes a PS2 native print each scheduled block's dependence graph (latency,
height, latest, operands, register pressure) and the order it takes instructions in.

Smaller failing cases: `re/reduce.py CASE` shrinks a case's input while the native still differs
with the original's residue replayed (so never to a residue-only case).

## Corpus (`corpus/`)

`corpus/capture_mmx4.py` compiles every C file of the mmx4 checkout's `src/main` (but psxsdk) and
`src/ps2` (459) with the original, once per flag variant (project, -O0, -O1, -O2, -O3, -O4,s,
-O4,p without inlining, the project flags with the default small-data threshold);
`corpus/capture_replay.py` replays every other PS2 corpus's inputs (the b198 corpus: Persona 4,
Persona 3 FES, Yakuza, Monster Hunter, Silent Hill 3, Duelists of the Roses) through b95. Both run
the original with an empty environment and compile each case a second time from a much longer path
(`nondeterministic.txt`). `../corpus/run_corpus.py` replays the corpus through a compiler.

b95 has the operand residue b119 has (func_004C3C60, 0x4CDDBF and 0x4CDDF4: a memory or immediate
operand's class and flags are an earlier call's stack data, often a heap pointer's high half;
copy propagation tests `flags & 8`), and the same in the two constant-operand makers
(func_004C3D50 0x4CDEC0 and func_004C3D90 0x4CDF20 write the kind byte alone; the recorder's kinds 5
and 6): an `and` of a signed division by a power of two whose immediate has bit 8 keeps a copy. No constant reproduces it; the native takes 0 (the most cases).
`residue/replay.py` records the original's residue for each failing case (a hooked copy) and replays
it into the native (`MWCCPS2_B119_RESIDUE`, src/psp/backend/VReg.c): a case that then matches fails
only because of the residue (`corpus-ub.txt`).
