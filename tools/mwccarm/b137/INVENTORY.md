# mwccarm 3.0 build 137: inventory and work plan

mwccarm 3.0 build 137 is the Nintendo DS ARM compiler (2008-01-26) that Pokemon HeartGold/SoulSilver
uses; the community calls it "2.0sp2p2". This file covers what is in it, how close our sources are,
and how to split the work. The tables at the end come from `re/inventory.py --write`.

## How an ARM build is set up

- **Original:** `tools/mwccarm/b137/get_orig.py` downloads it to `orig/ARM_3_0_b137/` (`mwccarm.exe`,
  `LMGR8C.dll`, `license.dat`), checked by layer digest and SHA-256. It runs under wibo.
- **Host:** CodeWarrior for Windows 9.2 (`cw92`), linker 3.02. That is the host of PS2 b103 and later
  and of every PSP build.
- **Defines:** an ARM build compiles the 3.0.1 PSP tree (`-DMWCCPSP=1`) plus
  `-DMWCCARM=1 -DMWCCARM_BUILD=137`. Those are build inputs only: the code tests the version axis
  (`include/compiler/mwcc_core.h`), where an ARM build is `MWCC_ARM` and sits above every PS2 and
  PSP build at `MWCC_VER` 1000 + its build (b137: 1137).
  - It gets the 3.0.1 code it shares with PSP b219 through `V301_SINCE(n)` and `MWCC_PS2_SHARED`.
    `PS2_*`, `PSP_*` and `MWCC_PSP` leave it out.
  - Code that ARM changes goes under `#if MWCC_ARM`. Its `#else` keeps the existing code byte for
    byte. Code that a PSP build has from some build on and ARM keeps tests `V301_SINCE(n)` (not
    `PSP_SINCE(n)`, which leaves ARM out).
  - `tools/check_guards.py` rejects `MWCCARM` and `MWCCARM_BUILD` outside `mwcc_core.h`. No PS2 or
    PSP config defines them. Check every change with `/srv/mwcc/int/scratch/q/ppcmp.py`: every
    existing config must preprocess token-identically.
  - b131 (Sonic Rush Adventure) will become `MWCCARM_BUILD=131`, and b137's own differences from it
    will test `ARM_SINCE(137)`.
- **Source layout:**
  - Shared files stay where they are and take guarded edits: the driver in `src/driver`, the front
    end in `src/compiler/frontend`, the optimizer in `src/compiler/optimizer` and `src/psp/optimizer`.
  - Files that only b137 has go under `src/arm/<driver|frontend|middle|backend|obj>/`, with their
    headers in `include/arm/`. A file there is named after b137's own file (from its assert string).
  - `re/gen_config.py` adds every unit under `src/arm/` to `config/ARM_3_0_b137/exact_units.json` by
    itself (`arm_units`: PSP 219's flags plus the ARM defines). Change the flags there if a file needs others.
- **Name map** (`config/ARM_3_0_b137/`):
  - Files: `functions.csv` (start, size and b137 source file), `symbols.txt` (name = address, with
    its evidence), and `addrmap.csv` (PSP 219 to b137 for our `func_`/`data_XXXXXXXX` names).
  - `re/remap.sh` rebuilds all of it:
    - `discover.py`: our functions compiled with cw92 (PSP 219, PS2 b210 and the CW 9.2 MSL), found
      byte for byte, with the names their relocations point at;
    - `near.py`: functions paired by the shape of their code inside the same source file;
    - `harvest.py`: names read from the aligned instructions of placed functions;
    - `manual.txt`: names placed by hand, which win over everything.
  - Rerun `remap.sh` after any header change. A header can renumber the compiler's local statics
    (`name$N`), and that loses their names.
- **Measuring:** run `tools/exact/exact.py arm137` (add `--unit File.c` for one file).
  `re/fn.py NAME` diffs one function, theirs against ours.

## What is in b137

- **Size:** 6,704 functions (1,634 KB of `.text`).
- **Source files:** 156 file names in assert strings. With our files placed in it, 4,898 functions
  (1,222 KB, 75%) have a source file.
- **Names:** 2,168 functions (490 KB, 30%) have a name of ours, and 964 functions (125 KB, 7.7%)
  are byte-exact today.
- **Unattributed:** 1,806 functions (411 KB) have no source file yet. They are mostly runs of
  functions without asserts, between files of different names (`re/best.csv`). Next to a back-end
  file, `re/attribute.py` gives a run's call-graph parts to the neighbour they share a static link with.

Per stream:

- **Driver (A):** carries over. Of 164 KB, 69 KB is verbatim and 114 KB is similar.
  - The rest is struct layout changes and a few reworked files: `CLMain.c`, `CLFileOps.c`,
    `COSToolsCLT.c`, and the new `BuildAgent*.c`, `CLibrary.c` and `DumpUtils.c`.
  - The CodeWarrior 9.2 MSL and runtime (A library) are verbatim: 43 of 47 KB are exact.
- **Front end (B):** our lineage, heavily reworked. Of 454 KB, only 10 KB is verbatim and 47 KB is
  similar at near.py's strict threshold. Several pieces are new:
  - `CPrepLexer.c`, `CPreprocessor.c` and `CPrepScanner.cpp` replace `CPrepTokenizer`/`CPreprocess`;
  - `CManglerIA64.c` replaces `CMangler`;
  - `CException.cpp` and `CFunc.cpp` are now C++;
  - `CMemberPointer.c`, `CTemplateFuncInst.c` and `CLibrary.c` are new;
  - there is no `CSOM`.
- **Middle layer and optimizer (C):** 329 KB, with 9 KB verbatim and 41 KB similar.
  - New: `CMiddleLayer`, `CIRStream*`, `CCallGraph`, `CExprGen`, `CExprTools`, `CTypeTools`,
    `CleanUpIR`, `IRFlowgraph`, `IroType`, `IroLifetime`, `IroDependenceAnalysis`, `IroCounterLoop`.
  - The `Iro*` files are ours, reworked.
- **ARM back end (D):** new. Of 202 KB, about 11 KB is similar, in `CMachine`, `Scheduler`, `Registers`,
  `Liveness` and `RegClasses`.
- **Object file and debug info (E):** new. `ObjGen.c`, `ELFgen.c`, `DWARF2.c`, `Exceptions.c` and
  `SourceText.c` total 24 KB that are attributed, and more sit in the unattributed runs.

## Work streams

The five streams can run in parallel. Each owns its files, and the shared headers are the only
coordination point.

- **Struct layouts:** an ARM struct change goes in the shared header under `#if MWCC_ARM`. The stream
  that needs it first makes it, and the others rebase.
- **Map:** after a header change, rerun `re/remap.sh`. Commit `config/ARM_3_0_b137` with the code
  that changed it.

### A. Driver, utilities and the native skeleton

- **Files:** the `src/driver/` units (`CL*`, `Option`, `Parameter`, `MsDos`, `Files`, `Resources`,
  `CW*Private.cpp` and so on), `src/frontend/CompilerTools.c`, and the PSP driver glue that ARM keeps:
  `src/psp/driver/cc-psp.c`, `CCompilerPSP.c`, `CLPluginAPI.c`, `ELFImportGlue.c`.
- **New files:** `BuildAgentClient.c`, `BuildAgentCommon.c`, `CLibrary.c`, `DumpUtils.c` and
  `cobraError.c`, under `src/arm/driver/`. The ARM option tables and target glue go there too,
  as `cc-arm.c` and a `CCompilerARM.c`.
- **Dependencies:** none. This stream comes first, and the native build needs it.
- **Order:**
  1. **Struct layouts that many functions share.** Each fixes a family of functions:
     - Target: 0x1440 bytes (PSP: 0x1dc), with `next` at 0x143c. `targetName` is 256 bytes, and
       `Files` is 12 bytes. `Target_New` copies `outputDirectory` into a second path and calls two
       new helpers, init at 0x4267b0 and term at 0x4267d0. `Target_Free` also frees `targetinfo`;
     - the plugin contexts: CWParserContext is done (`reservedARM[3]`). CWCompilerLinkerContext
       is 8 bytes longer before `callbacks` (0xe2a, PSP: 0xe22). Its PluginTargetInfo is 0x103a
       bytes (PSP: 0xe22). `CWCompilerLinkerContext::init` shows both;
     - File: `Files_FindFile` uses 0x21f (PSP: 0x21e);
     - the plugin record (`Plugin_Free` frees more fields), clState, and the special options
       (`Main_PassSpecialArgs` has 9, PSP 4).
  2. **Small behaviour changes:**
     - `CLFatalError` also writes to a log file;
     - `Prefs_Terminate` clears `panellist`;
     - `OS_MacToTime`/`OS_TimeToMac` use another epoch constant;
     - `License_*` differs.
  3. **The reworked files:** `CLMain.c`, `CLFileOps.c`, `COSToolsCLT.c`, `CLDropinCallbacks_V10.cpp`,
     `CLCompilerLinkerDropin_V10.cpp`, `CLPluginRequests.cpp`.
  4. **The new files.**
  5. **The native skeleton** (see below).
- **Entry points:**
  - `re/fn.py` on the "differs" rows of `build/exact/arm137/match.csv` whose object is `src_driver_*`.
  - Driver asserts name the PSP line plus `OS_ARM_SHIFT`, which a file sets before the functions
    concerned (`include/driver/oslib.h`).

### B. Front end: preprocessor, parser, C++

- **Files:** `src/compiler/frontend/C*.c`, guarded where ARM keeps our code. The new files go under
  `src/arm/frontend/`: `CPrepLexer.c`, `CPreprocessor.c`, `CPrepScanner.cpp`, `CManglerIA64.c`,
  `CMemberPointer.c`, `CTemplateFuncInst.c`, `CException.cpp`, `CFunc.cpp`.
- **Dependencies:**
  - The front end's structures (Type, Object, ENode, the token stream) are shared with C.
  - The two `.cpp` files need cw92's C++ (`-lang c++`): make sure exact.py's flags compile them.
  - Error messages are UTF-16 resources in 3.0. `CError.c` reads them differently, so do it early.
- **Order:**
  1. Small leaf files: `CInt64`, `CError`, `CMangler`/`CManglerIA64`.
  2. The preprocessor: `CPrepLexer`, `CPreprocessor`, `CPrepScanner`, then `CPrep`. This is
     self-contained; the 2.0-line exes (`/srv/mwcc/arm-survey/orig/mwcc_20_*`) still carry
     `CPrepTokenizer` and help bridge it.
  3. `CScope`, `CClass`, `CDecl`, `CParser`.
  4. `CExpr`, `CExpr2`, `CExprConvMatch`, `CInit`, `CInline`.
  5. The templates, RTTI, `CException.cpp` and `CFunc.cpp`.
- **Entry points:**
  - The `B front end` table below (nearest file of ours per b137 file).
  - The near-verbatim functions named in `re/near.txt`.
- **Established:**
  - The front end is compiled with `-inline off` (`re/gen_config.py`, `FRONTEND`): b137 calls its
    header inline functions, emitted out of line, and calls functions of the same file.
  - It is PSP 3.0.1's code with GameCube-line data: wherever a guard's `#else` is the GameCube path,
    check that side first. Taken so far under `MWCC_ARM`:
    - 2-byte packing (types, objects, tokens, CPrep, CInit, CInline, CExpr, templates, CABI, CClass,
      ExceptionAction, ImplicitConv), but StandardConv stays naturally aligned;
    - size_t and ptrdiff_t are unsigned long and long;
    - `CInt64.c` is the GameCube one, calling the header helpers (all of it is exact).
  - TypeClass is 0x32 bytes with 32-bit flags at +0x22; ClassList has access at +0x14; TypeFunc has
    4 more bytes after flags; NameResult is 0x30 bytes (the fields filling these are unknown yet).
  - ENode is 0x36 bytes: rtype at +2, 32-bit flags at +6, operands at +0x18. Its kinds follow the
    optimizer's name table (0x548E70). Qualifiers (0x1F200003) go through `ENode_GetQuals` and
    `ENode_SetQuals`, which are header inline functions.
  - Object is 0x4C bytes (u at +0x2C, register info again at +0x40); VarInfo is 0x20 bytes, with a
    12-byte source position where 3.0.1 has a stream element (b137's TStreamElement is 0x1C bytes).
  - copts is at 0x63D57A, laid out by `re/gen_copts.py` from b137's compileroptions table: the
    preprocessor options first, cplusplus at 0x172. Fields with no b137 pragma are not placed yet.
  - DeclInfo is 0x94 bytes (CDecl_UnpackDeclInfo); NameSpace is packed, 0x22 bytes; Object flags are
    16 bits. Tokens follow b137's keyword table (0x5DED8E): asm .. __alignof__ are 11 higher than
    3.0.1's.
  - Exception actions: three more kinds before EAT_UNK19 (EAT_ARM19..21). CException.c's asserts
    name CException.cpp (CError_FILE); CFunc.c's functions are split between CFunc.c and CFunc.cpp.
  - TStreamElement is 0x1C bytes: the token data at +4, string flags at +0xC, the source position
    (the 12 bytes VarDefLoc copies) at +0xE, a flag at +0x1A (`lex`, 0x466DD0). Statement is 0x22
    bytes with a word after sourcefilepath (set from the global after it: `sourceline`, provisional).
    CLabel (0x1C), VTable (0x22) and VClassList (0x20) have their sizes, with the new fields not
    placed yet. TYPE_UNSIGNED_OFFSET is unsigned long (size_t).
  - The front end compiles with `-opt nointrinsics`: b137 calls strcmp and strlen.
  - `src/arm/frontend/CManglerIA64.c` replaces CMangler.c (0x488670 .. 0x48B920; `REPLACED` in
    gen_config.py). It is an Itanium C++ ABI mangler (`_Z` encodings, substitutions, `St`/`Sa`/`Ss`,
    template arguments, dependent expressions, `_ZTV`/`_ZTT`/`_ZTI`/`_ZTS`, thunks `_ZTh`/`_ZTv`,
    `_ZZ`/`_ZGV`). The front end's special names are "!!xx": operators (`!!pl`, `!!aS`, ...) and the
    constructor/destructor variants `!!C1`, `!!C2`, `!!D0`, `!!D1`, `!!D2` (globals of their own).
    51 of its 61 functions are exact; the rest differ in register choice or block order. CABI.c still
    asks for the layered destructors by function: CMangler.h maps them to the variants provisionally.
  - TemplateFunction is 0x42 bytes (templates.h): its definition point is a 12-byte position
    (`TStreamPos`, which VarDefLoc now is too) and its function object is at +0x2E.
  - For the native (stream A): a 12-byte position is read as a stream element through
    `TSTREAM_POS_TOKEN` (tokens.h: the position minus offsetof(TStreamElement, tokenfile)), because
    CError keeps a TStreamElement pointer; only the position fields may be read through it. That
    replaces the casts CFunc.c had, which read past the position. The padding fields placed by size
    only (CLabel, VTable, VClassList, ImplicitConv, Statement's `sourceline`, TStreamElement's
    `unk1A`) assume 4-byte pointers, but nothing reads them by offset. CMangler.h maps CABI.c's
    three layered destructors to D1/D0/D2 provisionally: check the names a native emits.
  - The new preprocessor (`include/arm/CPreprocessor.h`; decompiling) is a library of its own behind
    a callback table, with
    its own error path (0x472D40: `CWUserBreak`, then snprintf of a function name and a line). Its
    asserts name their functions, so `manual.txt` pins 36 of them by b137's names.
    - `CPreprocessor.c` (0x4728E0 .. 0x473A9F with the unattributed functions around it):
      `preprocessor_setup` copies a 0x54-byte block of callbacks and parameters to 0x63A64C (the PCH
      callbacks at +0x18..+0x24), sets up a GList at 0x607A38 and calls `scanner_setup` (0x451880)
      and two lexer setups (0x4D4320, 0x4D4080). Globals: the plug-in context 0x63A6BC, the error
      context 0x63A800, the file list 0x63A150, the main file 0x607A34, the PCH list 0x607A30.
    - The file record (0x34, packed): +0 name, +4 next, +8 kind (0 a file, 2 a string), +9 a byte,
      +0xA text, +0xE length, +0x12 a GList (freed with it), +0x16 the CWFileSpec pointer (a string
      record: a 12-byte position there), +0x1A and +0x1C shorts (+0x1C: 1 loaded, 2 a PCH),
      +0x1E/+0x22 the modification date, +0x26 a word, +0x2A a 0x12-byte include record (+4 the name
      as written, +0xF system include, +0x10 a flag), +0x2E a memory handle, +0x32 flag bits (1 main
      file, 2 text owned, 3 not found or system). Constructors 0x472E10 (a file, 12 arguments) and
      0x472DB0 (a string); loading 0x4738A0 (CWGetMainFileText or CWGetFileText, then the PCH
      callbacks through 0x473810 and `preprocessor_handle_pch`); release 0x473A10, free 0x473A70.
    - PCH records (0x118, CWAllocateMemory): +0 a copy of the file spec (0x104), +0x104/+0x108 the
      date, +0x10C data, +0x110 size, +0x114 next (`pch_find`; add 0x472910, free 0x472A50/0x472AB0).
    - The file lookup (0x472F30, `preprocessor_lookup_file`, 0x473330) goes through
      CWFindAndLoadFile with b137's CWFileInfo (cleared as 0x12A bytes, larger than ours), then
      tries the name without its directory. Its callees in COSToolsCLT.c (0x440BD0, 0x440DE0,
      0x441740, 0x441840, 0x441950 ...) and CWPluginsPrivate.cpp (0x41F180, 0x41F2B0, 0x41F6E0) have
      no names yet (stream A).
    - `CPrepLexer.c` (0x4D55E0 .. 0x4DF1D0): `lexer_push_file`, `lexer_push_include_file`,
      `lexer_expand_macro`, the directives (`lexer_prepinclude`, `lexer_prepelif`, `igtdirective`,
      ...), `kwcheck`, `parselit`. `lex` (CPrep.c) gets each token from 0x4DF560 into a stack
      TStreamElement, with the lexer state at `oStack`+0x60 (the current position at +0x6C..+0x74).
    - `CPrepScanner.cpp` (0x451880 .. 0x453630, C++): `scanner_setup`, the character-set decoders
      (Shift-JIS, EUC-JP, ISO-2022-JP, code pages), `scanner_getlinetable`.
  - Preprocessor status (stream B, round 3):
    - `src/arm/frontend/CPreprocessor.c`: all 28 functions (0x472910 .. 0x473DFF), 22 exact. Its
      records: PrepFile (0x34; a string's +0x16 is a TStreamPos and +0x22 the file it was read
      in, so b137's tokenfile is a PrepFile), PrepInclude (0x12; +0xC counts the open streams),
      PrepPCH, PrepCallbacks (+8 include, +0xC enterfile, +0x10 fileline, +0x14 a line was read,
      +0x18..+0x24 PCH, +0x28 specialmacro).
    - `CPrep.c` (`#if MWCC_ARM`): b137's setupprep (the callbacks, the keyword table as source,
      `CPrep_SetInAssembler`, the special macros through a callback) and cleanupprep (exact), the
      keyword predicates, the five callbacks at 0x468F00 .. 0x468FE0.
    - `src/arm/frontend/CPrepLexer.c`: setup and cleanup, the macro table (PrepMacro, 0x24),
      lexer_add_keywords, the stream record (LexStream, 0x32), lexer_push_stream,
      lexer_push_file (exact), lexer_pop, the current file/name/line.
    - `src/arm/frontend/CPrepScanner.cpp` (C++; types.h names the TypeType enum's tag
      TypeTypeEnum under C++): scanner_setup, add_punc_token, the options, scanner_set_file with
      ScanState (0x50) and ScanPos (0x10, its operator= emitted out of line at 0x4527E0).
    - `src/arm/backend/BackEndMacros.c`: BackEnd_DefineSpecialMacros (0x4EFEA0, exact).
    - The scanner's decoders are C++ classes (`ScanDecoder`, vtables of 11 entries; the code's
      vptr is the vtable symbol + 8): v0 multibyte, v1 reset, v3 init(&p, end), v4, v5..v8 the
      scanning routines the state keeps at +0x18 (0x4568A0, 0x4564A0, 0x4568D0, 0x4556E0 for every
      single-byte decoder), v9 decode. scanner_init_decoder, scanner_choose_decoder,
      scanner_release_decoder, scanner_newline and SourceText.c's line table are written.
    - The token path (stream B, round 4): b137's preprocessor is the native's only one now
      (`native_build.py --compiler`; the 3.0.1 fallback and its flag are gone, and
      `src/native/arm/PrepFallback.c` keeps only weak no-ops for the 3.0.1 back end hooks).
      `CPrepTokenizer.c` and `CPreprocess.c` are `REPLACED`; `lookahead`/`lookahead_noeol` are in
      CPrep.c (b137 has them there).
      - CPrep.c's lex layer (all exact but CPrep_TokenGlobals and CPrep_Lex): `lex` is
        `CPrep_Lex(TRUE)`; `CPrep_TokenGlobals` (0x466DD0) sets tkintconst & co and
        `tkliteralsize` (0x63D564, read by primary_expression) from a stream element; `plex`,
        `CPrep_PLexLine` (0x466F10), `CPrep_LexRaw` (0x467060), `CPrep_ReLex` (0x4670C0). The
        lexer's token is `cprep_lextoken` (0x63A098, a PrepToken); `cprep_expandmacros` (0x6466A0).
      - PrepToken (0x1C): type, space, linestart, text, length, pos, srclength. Its types are
        `PREPTK_*` (CPreprocessor.h): -3 identifier, -7 end of line, -8 pp-number, -9..-11
        characters, -12..-14 strings (narrow, L/__L16, __L32), -15/-16 header names, -17 a kept
        comment, -18 `##`. TStreamElement +0x1A is `spaceskip`, +0x1B `linestart`.
      - CPrepLexer.c: `lexer_lex` (0x4DF560: ends of lines and comments skipped, adjacent strings
        joined with a backslash and 0x01 between them, `lexer_convert`), `lexer_next` (0x4DD9A0: macros,
        `#` at a line start to `lexer_directive` 0x4DD3D0, end of stream to `lexer_pop`),
        `lexer_gettoken` (0x4D70A0: the macro expansions' tokens, LexMStream/LexMTok), the
        read-ahead tokens (`lexer_peek`, `lexer_skipahead`), `kwcheck`, `lexer_find_keyword`,
        `lexer_identifier`, and `lexer_number` with its suffixes (CInt64_Scan*, the C99 long long
        rules). Missing on this path: `parselit` (0x4DE8E0, strings and characters: a reader over
        the token text, the escapes 0x4DE5E0, CPrep.c's literal type callback 0x469BD0),
        `lexer_spelltext` (0x4D76B0), `lexer_peek_lparen` (0x4D6AD0, function-like macros),
        `lexer_expand_macro`, `lexer_directive`, `CMach_ScanFloat` (0x477880) and
        `CInt64_ScanHexFloat` (0x4D3820), `scanner_convert_string` (0x453210).
      - CPrepScanner.cpp: `scanner_init` (0x451540: the class bits `scanner_class`, the pairs
        `scanner_pairbits` that need the slow scan, the hex values, the multibyte classes), the
        plain decoder's routines: `scanner_plain_get` (0x4568A0), `scanner_plain_getc` (0x4564A0:
        line continuations, trigraphs, universal character names), `scanner_plain_scanslow`
        (0x45F2A0, every token) and `scanner_plain_scan` (0x4568D0; it calls the slow scan for now:
        the fast scan reads raw bytes, checks `scanner_pairbits` and falls back near the end of the
        text, `p + 3 >= end`). Helpers: ScanBuffer (a C++ class: 0x100 bytes inline, then grown
        through a member pointer, `__ptmf_scall`), `scanner_ident`, `scanner_narrow`,
        `scanner_wide`, `scanner_skipcont`, `scanner_updateline`. The other decoders (UTF-8,
        UTF-16/32, the Japanese ones) have instances of the same routines (0x454E40 .. 0x458340
        and 0x458470 .. 0x465D50): templates over the decoder's get, still to write.
      - SourceText.c: `sourcetext_linestart` and `sourcetext_lineof` (the line table's lookups).
      - CPrep.c's 3.0.1 FileOffsetInfo functions take the lexer's position under `MWCC_ARM` (b137's
        CFunc.cpp keeps TStreamPos positions: 0x467300, 0x467360).
      - The native (`int f(int a,int b){return a+b;}`, comments, `?:`, numbers) tokenizes and
        parses through b137's code into the middle layer: it stops in 0x4EB880 (and
        `CodeGen_CheckExpr` for constants), with the other streams' setup callees and
        `CodeGen_GetNewVarInfo` stubbed (uncommitted).
  - ENode (0x36): pointsTo at +0xA (BuildExpr), `burs_state` at +0xE (the back end's tree
    matcher), `reg`/`regHi` at +0x10/+0x14 (the code generator), no ignored/hascall bytes.
    DeclInfo: file/file2/sourceoffset at +0x80/+0x84/+0x88 (CBrowse_BeginClass), bytes at +0x73/+0x74
    and a word at +0x7C that CDecl_ParseDirectFuncDecl copies into the function type (flags
    0x20000, 0x80000, TypeFunc +0x1C); C++ function types not extern "C" carry 0x40000000, and an
    old-style parameter list 0x2000000. TypeStruct (0x12): align at +0xE, stype at +0x10, a flag
    byte at +0x11.
  - The end of the file is the middle layer's: `cparser` (0x44A190) ends with
    `CMiddleLayer_FinishFile`, `CParser_ParseDeclaration` (0x44A010) with
    `CMiddleLayer_GenerateSFuncs`, `CParser_Setup` calls `CMiddleLayer_Init`, and CClass.c's thunks
    are `CMiddleLayer_ThunkObject`'s (CClass_GenThunks is gone). Still to place in them: 0x449A50,
    0x490C00 and 0x4B4670, and copts.optimizationlevel at copts+0x1FB.
  - Still open: the new fields of VTable and VClassList (CLabel's: stream C placed +0x10 and pclabel at +0x14); b137's TemplateFunction
    (its function object at +0x2E); the copts fields without a pragma.
  - `re/drop.txt` lists names the byte search places wrongly.
  - Messages: `COS_GetString(buf, 10000, code + 100)`, a string table as 3.0.1's, with 463 messages
    (33 inserted before 3.0.1's instrumentation messages; `ERR_MAX` and the moved codes are in
    `CError.h`).
  - Assert lines take `CError_ARM_SHIFT`; `re/assert_shifts.py --apply` places it around the
    functions that differ only by their lines (rerun `exact.py arm137` between rounds).

### C. Middle layer and optimizer

- **Files:** `src/compiler/optimizer/Iro*.c`, `src/psp/optimizer/*.c` and `IrOptimizer.c`, guarded.
  The new files go under `src/arm/middle/`: `CMiddleLayer.c`, `CIRStream*.c`, `CCallGraph.c`,
  `CExprGen.c`, `CExprTools.c`, `CTypeTools.c`, `CleanUpIR.c`, `IRFlowgraph.c`, `IroType.c`,
  `IroLifetime.c`, `IroDependenceAnalysis.c`, `IroCounterLoop.c`.
- **Dependencies:** ENode and IR node layouts, shared with B. `CIRStream*` is the interface to D's
  `ExpandIR*`.
- **Order:**
  1. The leaf utilities: `IroMalloc`, `IroBitVect`, `BitVectors`, `IroUtil`, `IroFlowgraph`.
  2. `IroLinearForm`, `IroVars`, `IroLoop`.
  3. The analyses (`IroPointerAnalysis`, `IroDependenceAnalysis`).
  4. `CMiddleLayer`/`CIRStream`, which define what D consumes.
- **How close the optimizer is (measured):** `cont.py`-style containment of x86 instruction 8-grams. Our
  777 optimizer functions are the ones PSP 219 has. The calibrated set is the 391 functions (98 KB) that
  score R >= 0.95 against PSP 219 itself. Over that set:

  | target | R >= .95 (operands masked) | M >= .95 (mnemonics) | M >= .8 | M >= .5 |
  |---|---:|---:|---:|---:|
  | PS2 b210 | 348 (80 KB) | 366 (88 KB) | 383 (96 KB) | 391 (98 KB) |
  | ARM 2.0 b87 | 163 (18 KB) | 186 (24 KB) | 223 (37 KB) | 322 (77 KB) |
  | ARM 3.0 b137 | 157 (15 KB) | 178 (21 KB) | 222 (37 KB) | 325 (76 KB) |

  - The small functions are near-verbatim. Most of the large ones are reworked, as they already are in
    ARM 2.0.
  - Offsets alone explain about 90 functions (9 KB) beyond the exact ones. They come from the layouts
    below and from B's ENode/Type/Object layouts and ENodeType numbering.
- **Layouts (b137 = PSP 3.0.1's fields with 2-byte packing, as the GameCube line):** every IR header
  packs to 2 under `MWCC_ARM` (the b52 whole-header packs, plus the PSP natural-alignment guards).
  - `IROLinear`, 0x42 bytes, with a 32-bit `nodeflags`:
    - type +0, nodetype +1, flags +2, nodeflags +6, index +0xA;
    - stmt +0xE, rtype +0x12, unk18 +0x16, expr +0x1A, pointsToFunction +0x1E, x24 +0x22, range +0x26;
    - u +0x2A, next +0x3E.
    - DependsOn (0x55EE00) masks nodeflags with ENODE_FLAG_QUALS = 0x1F200003.
  - `IROLinearType`: a new kind at 6, `IROLinearInfo`, between Scope and Funccall: an EINFO node
    that LinearizeExpr (0x5471A0) keeps when no optimization runs, with the node's kind byte at u
    (+0x2A) and its linearized operand at +0x2C. Every later kind moves up by one: Funccall 7,
    Goto 8, If 10, Label 13, Asm 20.
  - `IRONode` (0x40), `IROExpr` (0x30), `VarRecord`, `IRONaturalLoop` (0x6E), `IROLoopInd301` and
    `IROLinearState`: PSP's fields, packed to 2.
- **Inlining:** the optimizer units compile with `-inline off`; Bv_Clear calls memset, Bv_AllocVector
  calls Bv_Clear. `IroLoop.c`, `IroAggregateAssignment.c` and `IROUseDef301.c` still expand their
  `static inline` helpers, so they keep 219's setting (`re/gen_config.py`, `optimizer_args`).
- **The IR stream (`CIRStream*`):**
  - The middle layer serializes a function's statements, expressions, types and scopes into one GList,
    `CIRStream_Buffer` (0x6302D8), and reads them back.
  - The primitives are in `src/arm/middle/CIRStreamType.c` (0x5410E0..0x5413C0), declared in
    `include/arm/CIRStream.h`:
    - byte: 1 byte;
    - 16-bit: 2 raw bytes;
    - SInt32: one signed byte for -127..127, else 0x80 and 4 bytes;
    - UInt32: one byte below 0xFF, else 0xFF and 4 bytes;
    - string: its length plus one as a UInt32 (0 is NULL), then the characters;
    - name: a HashNameNode's string.
    - Every reader takes and returns the read pointer.
  - Scopes are written as a tag byte: 0 NULL, 1 the root, 2 a known namespace, 4 a named one
    (0x541500, 0x5415D0).
  - Expressions (decompiled, exact): `CIRStream_WriteExpr` (0x4B60A0) and `CIRStream_ReadExpr`
    (0x4B6450).
    - Each node is a header (0x4B63D0): the kind, the cost and the 32-bit flags (`ENode_GetFlags`,
      `ENode_AddFlags`), then the type.
    - The kind's high bit says the type is the one the caller passes, and the type is then not written.
    - NULL is `CIRSTREAM_END` (0x51).
    - Template-dependent nodes (`ETEMPLDEP`) write their subtype (the byte at +0x34) and switch over 28
      subtypes (0x4B5AC0, 0x4B5D70).
    - The operands that `enode.h` does not name yet go through the `CIRStreamENodeData` overlay in
      `include/arm/CIRStream.h`.
  - Not decompiled yet:
    - exception actions, kind 1..22 with 0x17 for NULL (0x4B6830, 0x4B6BF0);
    - an action list (0x4B6FD0, 0x4B7010);
    - switch info (0x4B7050, 0x4B70F0);
    - the source position (0x4B7200);
    - statements, ending with 0x14 (0x4B72A0, 0x4B7430);
    - argument and local lists (0x4B76C0, 0x4B7780);
    - the whole function: 0x4B7880 writes it, 0x4B78F0 reads it and calls `CIRStream_CheckRead`.
  - The stream's statement is 0x22 bytes: `dobjstack` at +0x12, then a 0xC-byte file offset at +0x16,
    where `CFunc.h` has `sourceoffset` and `sourcefilepath`. `Statement` is not changed yet.
  - CIRStream.c keeps a label table (count and array at `ctempl_scanfuncparams+0x50/+0x54` in today's
    map) and asserts on stream consistency.
- **Handoff: front end to optimizer and back end (b137).** b137's equivalent of 3.0.1's
  `CInline_GenFunc` lives in CMiddleLayer.c, and the back end takes one function record.
  - **The function record** is stream D's `CodeGenFunction` (`include/arm/CodeGen.h`; 0x36 bytes;
    `CFunc.cpp` builds it, `CIRStream` 0x4B7880/0x4B78F0 serializes it):
    - +0x00 `Statement*` first statement;
    - +0x04 `Object*` the function;
    - +0x08 `oldStyleParameters`;
    - +0x09 `callOnModuleBind`: the file's static initializer (`__sinit_<file>`);
    - +0x0A arguments and +0x0E locals (`ObjectList*`). The middle layer swaps these into the globals
      `arguments` (0x63A864) and `locals` (0x63CD44) around its statement walks and writes them back;
    - +0x12, +0x1E, +0x2A: three `FileOffsetInfo` (0xC bytes each: file, line, offset). The first is
      the function's position (`CPrep_SetSourceFile` 0x467390 when `copts.filesyminfo`).
  - **Entry from the front end:** `CFunc.cpp` (0x4A98A0, 0x4AAC40, 0x4AAD30) calls 0x44E2E0
    (`CMiddleLayer_GenFunc`, decompiled; one assert's block is placed differently). It:
    1. sets `cscope_currentfunc` (0x63CCCC) and the function type's `FUNC_DEFINED`, then walks the
       statements (`CExpr_SearchStatementExprs` with 0x44DC20, which folds `EMFPOINTER`, `EOBJACCESS`
       and E80 nodes);
    2. asks 0x4A0550 (CInline.c: can and should it be inlined?). If yes, it runs
       `COpt_SimpleOptimizer`, 0x4A1B30, and 0x4A1D60, which writes the record into an IR stream
       (0x4B7880) and fills a `CMiddleLayerFuncData` (0xE8 bytes). `CMiddleLayer_SetFuncData` then
       hangs that off `func->u.func.u`;
    3. registers the objects the statements use (0x44DE30 `CMiddleLayer_CheckDependencies`:
       `CMiddleLayer_RegisterStatementObjects`,
       and the template and default-function actions 0x44DCE0 queues on `CMiddleLayer_Actions`
       0x6068A6);
    4. for a function that must be generated (`OBJECT_REFERENCED` / not inline only) sets
       `OBJECT_DEFINED`. Then:
       - it calls `CMiddleLayer_DeferFunc` (0x44E270, exact) when actions are pending, in whole-program
         mode (`cmiddlelayer_wholeprogram` 0x646427), or with deferred code generation (0x63D6FF);
       - otherwise it calls 0x4A39F0 (CInline: inline expansion), then 0x444590 (CParser: should it
         be emitted?), then 0x44E130.
  - **Generating code:** 0x44E130 (`CMiddleLayer_GenerateCode(record)`, decompiled; one loop's
    block is placed differently):
    1. refuses during precompilation (errors 0x195/0x51);
    2. walks the statements with 0x44E080, which references objects, warns on non-virtual calls and
       flags `ELABEL` uses (0x606895, then 0x44DFD0 fixes them up);
    3. registers each statement's `dobjstack` (0x4E5C60, CException.cpp);
    4. sets the source file;
    5. calls **`CodeGen_Generator(record)` (0x4718C0, CodeGen.c, one argument)**.
  - **Inside `CodeGen_Generator`** (stream D):
    - it takes `stmts = record->stmts` and `func = record->func`, initializes the back end, and calls
      **0x4EA340** (`COptimizer.c`'s neighbour, unattributed) with `(func, stmts)`;
    - 0x4EA340 runs `IRO_Optimizer(func, stmts)` (0x4F4110), with `copts` byte 0x63D775 cleared when the
      optimizer is off (0x63D768 == 0), then `COpt_Optimize(func, stmts)` and 0x4EA0A0 (local usage
      per statement);
    - it then expands the statements to PCode (0x4FB530/0x4FB540 around it, `initpcode`,
      `makepclabel`...).
    - For a minimal native path:
      - D can call `CodeGen_Generator` with a record built from the front end's statements and skip the
        stream: a non-inline, non-deferred function never touches it;
      - 0x4EA340 can begin as `IRO_Optimizer` plus `COpt_Optimize`, as 3.0.1's `CodeGen_Generator` does.
  - **CInline.c's 3.0.1 paths** (out-of-line inline functions, the static initializer) call
    `CMiddleLayer_GenerateStatements` under `MWCC_ARM`. It is not b137's: it builds a record and
    calls `CMiddleLayer_GenerateCode`.
  - **Deferred functions:** `CMiddleLayer_DeferFunc` pushes the function on `CMiddleLayer_Deferred`
    (0x6068A2). In whole-program mode it adds a call-graph node instead (`CCallGraph_NewNode`) and
    references the objects of its stream (0x44E210).
  - **End of the file:** `CParser.c` (0x44A190) calls 0x4500F0 (not decompiled), which runs these
    until nothing changes:
    - 0x44E970 and 0x44E9E0 (data: `declaredata`);
    - 0x450090/0x450000 (pending actions, `CInline_CanFreeLHeap`, 0x44FF90);
    - 0x44EE50 (the deferred list):
      - each function goes through 0x44EA70: `CMiddleLayer_GetFuncData`, scope setup, then 0x4A19F0
        reads the stream back (0x4B78F0) into a record;
      - then 0x4A3C90, 0x449860, 0x4A39F0, 0x444590, 0x44E130, `CMiddleLayer_FreeFuncData`;
    - 0x44F060 (static initializers: `CInline_InitTemplateData` and a generated function through
      0x44E130);
    - 0x44E500.
  - **Written (round 4):** the static initializer (`CInline_Finish` 0x44F060, `CInline_InitTemplateData`);
    the data (`declaredata` 0x44E7C0 with a sixth argument, `defer`; `CInit_DeferData` keeps a
    `CMiddleLayerDataInit` in `Object u.data.mlinit`; `CInit_AddTentative`,
    `CInit_DefineTentativeData`, `CInit_DeclareDeferredData`); all of CCallGraph.c; the namespaces of
    the stream (0x541500, 0x5415D0); whole-program mode except 0x44F6B0 and 0x44FC40 (the `.irobj`
    files: CW plugin and COS file calls, still extern). CInit.c and CInline.c guard their copies.
  - **For stream B:** b137's front end calls `CMiddleLayer_AddInlineFuncAction(obj, tclass,
    fileoffset, isTemplate, stream)` (0x44EC40, argument order differs from 3.0.1's),
    `CMiddleLayer_AddClassAction` (0x44ED10, from CTemplateClass.c) and the empty
    `CMiddleLayer_AddTemplateFuncAction` (0x44ED50); CInline.c's 3.0.1 adders are still what our
    call sites use. `InitExpr` has b137's file offset (+0xC), which `InitExpr_Register` must fill.
  - **Near misses:** `CInit_DeferData` (b137 inlines a helper for the copy), `CCallGraph_Build`
    (registers), `CCallGraph_IsRoot`, `CMiddleLayer_GenerateNodeFunc`, `CMiddleLayer_MergeInits`,
    `CMiddleLayer_LinkProgram`, `CIRStream_WriteScope` (block layout). `CIRStream_ReadScope` runs
    past the map's boundary at 0x5416C0 (a jump-table target), so only its first 240 bytes compare.
  - **Whole-program mode (`-ipa program`):**
    - 0x44FE70 orders the call graph (0x4E4B70, 0x4E4E80);
    - 0x44FC40 saves `CIRStream_Buffer` to the object data;
    - 0x44FBE0/0x44F6B0 read every file's stream back;
    - 0x44F5F0 walks the call graph, and 0x44F490 generates each node: a function through 0x44F2F0
      (stream read by `CCallGraph` 0x4E4A80, then 0x44E130), data through `declaredata`.

### D. ARM back end

- **Files:** all new, under `src/arm/backend/`:
  - IR expansion: `ExpandIR`, `ExpandIR1`, `ExpandIR2`, `ExpandIR3`;
  - code generation: `CodeGen`, `CodeGenCalls`, `CodeGenExprs`, `CodeGenStmts`, `CodeGenStructs`,
    `CodeGenUtils`;
  - PCode and assembly: `PCode`, `PCodeInfo`, `PCodeAssembly`, `PCodeExpandARM`, `PCodeExpandThumb`,
    `InlineAsmARM`, `InlineAsm`;
  - scheduling: `Scheduler`, `SchedulerARM7`, `SchedulerARM9`, `SchedulerArm11`;
  - registers: `Registers`, `RegisterInfo`, `RegClasses`, `LiveRegisters`, `Liveness`, `Coloring`,
    `InterferenceGraph`, `xSpill`;
  - the frame and literals: `StackFrame`, `ConstantPools`;
  - ARM optimizations: `AddressModePropagation`, `ShifterOperandPropagation`,
    `AliasPropagationARM`, `DivideOpt`, `NintendoByteAccess`;
  - the rest: `TranslatorUtils`, `EnodeInfoHandler`, `Runtime`, `BackEndMacros`,
    `BackEndErrors`, `CMachine`.
  - Our MIPS back end (`src/psp/backend`) is the model for the shapes: `CMachine`, `Scheduler`,
    `Registers` and `Liveness` are near-verbatim.
- **Dependencies:** C's IR interface (`CIRStream`), and E for object output. At the byte level,
  each unit compiles on its own, so the work can start at once.
- **Order:**
  1. `CMachine`, `Registers`/`RegisterInfo`/`RegClasses`, `PCode`/`PCodeInfo` (the opcode tables
     are data in the exe).
  2. `PCodeAssembly`.
  3. `ExpandIR*` and `CodeGen*`.
  4. `PCodeExpandARM`/`Thumb`, the scheduler and the register allocator.
  5. The peephole-style propagation passes.
- **The minimal path for plain integer C, ARM mode** (b137 addresses; written ones in bold):
  1. **Handoff:** CMiddleLayer.c 0x44E130 reads the function's data back and fills a
     `CodeGenFunction` (`include/arm/CodeGen.h`): statements +0, function +4, the static-init flag
     +9, arguments +0xA, locals +0xE, then three 12-byte records for the object writer (+0x12), the
     prologue (+0x1E) and the epilogue (+0x2A). It calls 0x467390 on +0x12, then:
  2. **`CodeGen_Generator`** (0x4718C0, `src/arm/backend/CodeGen.c`). It runs, in order:
     - the IR: 0x4EA340 (COpt_Optimizer: IRO_Optimizer, COpt_Optimize), then 0x4FB540 (ExpandIR.c),
       which calls ExpandIR1 (0x581CA0), ExpandIR2 (0x582AD0) and ExpandIR3 (0x583280). These are
       ENode tree rewrites over the statements (lowering for the code generator);
     - `initpcode`, the prologue and entry blocks, 0x4FC760 (the frame objects
       `<base-of-local-variables>`, `<base-of-incoming-args>`), `init_registers`, 0x471820, the
       scheduler model (0x4FFA20), then the arguments: 0x4FB630 with the assigner 0x4F3DC0 and
       0x4F3EA0, or 0x4FBD10;
     - **instruction selection:** `assign_labels`, then 0x500460 (CodeGenStmts.c), the statement
       loop. Expressions go through CodeGenExprs.c (0x4F6770, 0x4F6F30, ...), calls through
       CodeGenCalls.c, structs through CodeGenStructs.c, all of it generic PCode (`iADD`, `iLDW`,
       `iBCOND`, `CALL`, ...: opcodes 0..0x6A, flag 0x1000). The xref tool misses the jump-table
       dispatch, so the expression entry points are still to be traced from 0x4FFF10;
     - with optimization only: loops, local CSE (0x505280), loop invariants (0x509E30), dead code
       (0x509E80), the target-independent peephole (0x50BB60);
     - `coalesce_all_classes`, the load/store expansion 0x50BEC0, then **the expansion of generic
       PCode into ARM instructions**: `PCodeExpandARM` 0x5111A0 (Thumb: `PCodeExpandThumb`
       0x50E620, also after coloring);
     - the stack-relative loads and stores (0x4FCFF0), `BE_ColorRegisters` (0x513DC0; spilling
       in xSpill.c, `insertspillcode` 0x593260, from the coloring loop);
     - the frame sizes (0x4FD4F0), the prologue 0x4FDB50 and epilogue 0x4FE270 (StackFrame.c,
       skipped without optimization when 0x6464A5 is set), the branch optimizations
       (0x503D70, 0x503D90), the used registers (0x4FE7D0);
     - if 0x63D59B is clear, 0x514310 keeps the PCode for later; else the constant pools
       (0x515860, ConstantPools.c: `ldr Rd, =x` into pc-relative loads and pools), `assignpcodeoffsets`,
       the exception tables (0x4FACB0), the function alignment from its blocks (0x472840) and:
  3. **`assemblefunction`** (0x517390, `src/arm/backend/PCodeAssembly.c`): **`expand_calls`**
     (`call` into `bl`, `call [Rm]` into `mov lr, pc` and `bx Rm` or `mov pc, Rm`), then
     **`BE_EncodeInstruction`** (0x515B90) per instruction, with relocations (R_ARM_PC24, ABS32,
     REL32, SBREL32, LDR_SBREL_11_0) and the `$a`/`$t`/`$d` mapping symbols, into a buffer.
  4. **Object writer:** 0x4EBA40 (ObjGen.c, stream E) takes (function, the +0x12 record, code, size,
     relocations, mapping symbols).
- **Instruction selection (CodeGenStmts.c, CodeGenExprs.c, CodeGenUtils.c):**
  - `CodeGen_GenStatements` (0x500460) switches over the statement kinds: expression, if/ifn-goto,
    goto, label, return, switch, the catch statements and asm. `ST_ENTRY`, `ST_EXIT`, `ST_OVF` and
    `ST_GOTOEXPR` are internal errors (ExpandIR has removed them).
  - Expressions dispatch through `gen_expr_handlers` (0x63CD50, 0x75 entries, filled by
    `CodeGen_InitExprHandlers` 0x4F78A0; the default is an internal error). Only these kinds reach
    the code generator: EINTCONST, EFLOATCONST, EOBJREF (iLDA), EINDIRECT (loads), EASS (stores),
    ETYPCON, EMONMIN, EBINNOT, EADD, ESUB, EMUL, EDIV, EMODULO, EAND, EOR, EXOR, ESHL, ESHR,
    EFUNCCALL, and the EVEC* kinds (64-bit values in register pairs). ExpandIR lowers everything
    else; comparisons only appear as the condition of an if-goto.
  - A handler leaves its value in `ENode.reg` (+0x10) and `ENode.regHi` (+0x14).
  - A conditional branch is `iBCOND`/`iBCONDI` (`lBCOND`/`lBCONDI` for 64 bits) with an ARM
    condition: signedness from `is_unsigned` (0x446150), negated by `cond ^ 1`, and swapped
    (`swapped_cond`, 0x5EB7CC) when the constant is on the left.
  - Written: the statement loop and its statements; the handler table; EINTCONST, EOBJREF,
    EINDIRECT (loads, register variables), EASS (stores), ETYPCON, EMONMIN, EBINNOT, EADD, ESUB, EMUL
    (with smulbb for halfwords on v5TE), EAND, EOR, EXOR, ESHL and ESHR; and the CodeGenUtils
    helpers: the location record (`CGLocation`: object + offset, register + offset, register +
    index), `gen_address`, `loc_add`, `loc_add_offset`, `loc_flatten`, `gen_load`, `gen_store`,
    `gen_unary_op`, `gen_binary_op`, `gen_extend`, their 64-bit forms (`gen_unary_op64`,
    `gen_binary_op64`, `gen_extend64`, `gen_store64`), `loc_to_register`; EDIV and EMODULO
    (iDIV/iREM: ARM has no divide, the expansion pass makes them calls); and the calls
    (CodeGenCalls.c: `gen_args` places the arguments in r0-r3 and the outgoing area,
    `gen_register_arg`, `gen_stack_arg`, `gen_funccall`; CodeGenStmts.c `branch_subroutine` builds
    CALL/CALLX with the scratch registers as operands). Still extern: the 64-bit load (0x538EA0),
    unaligned loads (0x538430), arguments split between registers and stack (0x53BB10), virtual
    calls (0x53BC80), calls of runtime routines (Runtime.c 0x4882A0/0x4885A0) and the block moves
    (CodeGenStructs.c 0x53A770, 0x53A8C0, 0x5393E0). Next: ExpandIR1..3, then PCodeExpandARM
    0x5111A0.
- **ExpandIR (ExpandIR.c, ExpandIR1..3.c):** `ExpandIR` (0x4FB540) makes the statement list start
  with a NOP and runs ExpandIR1 (0x581CA0), ExpandIR2 (0x582AD0) and ExpandIR3 (0x583280). Each pass
  walks the statements and matches each expression under a root node (kind 0x72 for an
  expression statement, 0x73 for a returned or switched-on value or a call argument, 0x74 for a
  condition; `expand_root`, an ExpandIR.h inline that each pass has a copy of).
  - The matchers are BURS code generated from rules, one per pass:
    - a labeler (ExpandIR1: 0x582370) gives each ENode a state, `ENode.burs_state` (+0x0E). It
      uses an operator map indexed by the ENode kind (0x5F1866) and transition tables indexed
      by the states of the operands, the right operand labelled first (from 0x5F18DB);
    - a reducer (0x5826A0) walks the tree from a goal, looks up the rule for each state and goal
      (0x5F1B8C, 7 bytes per state), and runs the action of the rule (0x581D20..0x5822E0, small
      functions that rebuild nodes);
    - `gen_expandir_tables.py PASS` writes each pass's tables from the exe. A transition table
      has a dimension per operand (`trans[kid0][kid1]`) and the rule table `rules[state][goal]`:
      b137 indexes them so (`[ebx + edx*2 + table]`), which is what makes the labelers and
      reducers match;
    - ExpandIR1 also patches two type pointers in the node templates of its rules (0x5F16AC
      `stsignedint`, 0x5F16E2 `void_ptr`).
  - **ExpandIR1** (0x581C10..0x582A40): conditional expressions, truth values and calls. `?:`
    becomes a temporary both arms assign; a value used as a condition becomes `e != 0`, a truth
    used as a value `e ? 1 : 0`; `x ?: y` keeps x in a temporary; `x++` takes the old value from
    a temporary; a call of a function whose address must be loaded first loads it into a
    temporary; a call that returns in memory has its hidden first argument as its value; unused
    values are dropped unless volatile. Its node helpers (`expand_copy_node`,
    `expand_comma_value`, `expand_dup_lvalue`, `expand_test`, `include/arm/ExpandIR.h`) are
    global: ExpandIR3 calls them.
  - **ExpandIR2** (0x582A40..0x583210): control flow out of expressions. An expression statement
    becomes the statements of its parts (commas become a sequence of statements); `!`, `&&` and
    `||` in a condition become chains of if-gotos to new labels; an unused `a && b`/`a || b`
    becomes an if-goto past b, and an unused `?:` if-goto, goto and labels; an EINFO statement
    goes to EnodeInfoHandler.c (0x4F9320). New statements take the position of the one they
    precede.
  - **ExpandIR3** (0x5831F0..0x585EE0): the ARM lowering. The matcher (labeler 0x585540, reducer
    0x5858B0, 32 states, 7 goals) rewrites the side effects:
    - `x op= y` becomes `x = x op y` with the usual arithmetic conversions as casts (ESHL/ESHR
      only promote the left), and x's address goes to a temporary unless it is an object's
      (`expand_opassign`); the vector forms become EVECASS;
    - `++x`/`--x` become `x += 1` (the target's size for a pointer, 1.0 for a float), and
      `x++`/`x--` `(x = (t = x) + 1, t)`;
    - a bitfield read `*(bitfield)p` becomes shifts of the word (left to the field's top bit,
      right by 32 minus its width, big-endian aware); a write `*p = (*p & ~(m << s)) | ((y & m)
      << s)` (a constant y folded), its value y sign-extended from the field's width;
    - an assignment whose value is used becomes `(x = (t = y), t)`, a struct one `*(x = y, &x)`;
    - an object's address gets flag 0x200 and offset 0, and `&obj + n` folds into its offset;
      `(char)(x & 0xFF)`, `(short)(x & 0xFFFF)` and a cast to int under a shift that keeps its
      signedness drop.
    Then `expand_types` (0x5844F0) walks each statement's tree with the width its use needs
    (0 for an expression statement, 4 for a condition or switch, the type's size for a return):
    - a runtime call (`runtime_call`, Runtime.c's `b137_func_00488280(id)`, the value through a
      temporary) for float add 5/14, sub 6/15 (and `-x` as `0.0 - x`), mul 8/17, div 9/18
      (float/double); float compares `==` 0x34/0x3D, `!=` 0x35/0x3E, `>=` 0x36/0x3F, `>` 0x37/0x40,
      `<=` 0x38/0x41, `<` 0x39/0x42, then `!= 0`; conversions double to float 0x17, float to double
      0x18, int to float/double 0x19/0x1B (unsigned 0x1A/0x1C), long long 0x25/0x27 (0x26/0x28),
      float/double to int 0x1D/0x21 (unsigned 0x1F/0x23), to long long 0x29/0x2D (0x2B/0x2F);
      long long mul 0x4D/0x4E (Thumb only), div 0x4F/0x50, rem 0x51/0x52, shifts by a variable
      in Thumb 0x55/0x56 (`<<`), 0x53/0x54 (`>>`); int div 0x57/0x58 and rem 0x59/0x5A unless by
      a constant (ARM mode, not optimizing for size) or a power of two;
    - library calls, when not optimizing for size: `strcpy(p, "lit")` becomes runtime 1 with the
      literal's size; `memcpy` with n < 32 or between word-aligned objects runtime 1; `memset(p,
      0, n)` (n < 32 or word-aligned) and `__clear` runtime 2; with `#pragma stack_alloc_vla`,
      `__vla_alloc`/`__vla_free` runtime 3/4. A call of anything but a runtime routine clears
      0x6464A5 (the function is not a leaf); a runtime routine with no id, or 3/4 with stack
      VLAs, sets 0x6464A7, as a statement under a catch block or exception specification does
      (with 0x63A6EC). A direct call of a virtual function gets a DFUNC copy of its object;
    - an absolute object's address becomes a constant, a string constant goes to
      `CInit_RewriteString`, a comma's left becomes a statement before its statement, a cast
      between pointers or ints of the same signedness drops, a shift by 0 drops;
    - a value narrower than its use gets a cast to the int of that width (`int_type`).
    Inline asm register operands mark their variables (VarInfo flags 0x40).
  - Status: all three written. Byte-exact: ExpandIR1 10 of 20 functions (its `reduce` and
    `expand_root` now too; `label` is close), ExpandIR2 14 of 15 (not `insert_statement`: b137
    copies the source position as one 12-byte struct), ExpandIR3 23 of 38 (4.3 of 11.3 KB; the
    rest is register allocation, `is_unsigned` placed at its optimizer wrapper, and the same
    position copy). ExpandIR3.c builds with `-opt nointrinsics` (b137 calls strcmp) and
    `#pragma dont_inline on` (it calls CInt64's header functions out of line).
  - `CInline.c` still calls the PowerPC `CodeGen_Generator(stmts, func, oldStyleParameters,
    callOnModuleBind)` with four arguments; b137 takes the record, so those calls must go to
    CMiddleLayer under `MWCC_ARM` (until then `compiler/CodeGen.h` keeps the four-argument
    declaration and `src/arm/backend/CodeGen.c` does not include it).
- **Encoding (PCodeAssembly.c):** table driven, as vformatpcode builds the operands: each
  format letter ORs its field into `OpcodeInfo.insn`, with the condition at bit 28. The shifter
  operand's kind is `PCode.unk2B` (1 immediate, 2 register, 3/5/7/9 lsl/lsr/asr/ror by an
  immediate, 4/6/8/10 by a register, 11 rrx); the addressing modes number 0x0C.. (offset),
  0x19.. (pre-indexed) and 0x26.. (post-indexed), each `#imm`, `±Rm`, `±Rm, shift #n` and rrx.
  Their bits are the tables `mode2_bits` (0x5ED080) and `mode3_bits` (0x5ED150). A local's
  offset is `0x63CF8C - 0x10 + offset` in the incoming arguments (0x4F9680), else
  `0x63A278 (+ 0x63A17C unless VarInfo.flags & 0x80) + offset`. The Thumb, VFP and coprocessor
  formats are not written yet.
- **PCode expansion (PCodeExpandARM.c 0x50E690..0x5111F0, PCodeExpandThumb.c 0x50BF90..0x50E690),
  written:**
  - `PCodeExpandARM` (0x5111A0) walks each block from `lastPCode` backwards and calls
    `expand_pcode` (0x50FDE0) on every instruction with flag 0x1000 (the generic opcodes 0..0x6A).
    Going backwards, it also expands what an expansion emits: generic iLDC, iADD, iSHLI, lBCOND ...
    are emitted before the instruction and come next. `expand_pcode` is a switch over 0..0x6A
    (jump table 0x5A70B6) that emits with `emitpcodebefore` and then deletes the instruction. CALL
    and CALLX are changed in place (`expand_call`: `call`, or `blx` with ARMv5T). iDIV, iREM (the
    register forms), lSTD* and opcodes without flag 0x1000 are internal errors (line 1412).
  - Immediates: `is_rotated_imm8`, then the negation (add/sub, cmp) or the complement (and/bic,
    mov/mvn), `low_rotated_imm8` (iADDI: two adds), else iLDC into a new register and the register
    form. iLDC itself (`expand_ldc` 0x50EEC0) is `ldconst` with optimization, else mov, mvn,
    mov+rsb or ldconst.
  - Loads and stores: `expand_mem` (0x50E990, an object: a local from `frame_pointer` with
    `arg_offset_adjust` for sub-word arguments, else `objgen_sbreg`); `expand_memd` (0x50EAE0,
    register + displacement: reach 0xFFF, or 0xFF for ldrh/ldrsh/ldrsb/strh/ldrd; beyond it one or
    two adds/subs of the high bits, else ldconst into an index register, modes 0x0D/0x0E); the
    indexed forms are mode 0x0D, iLDWS/iSTWS mode 0x0F (lsl #2); iLDM/iSTM are ldmia/stmia (one
    register: ldr). `b137_func_005015A0` (PCodeInfo.c) copies the memory flags and the alias onto
    the new instruction, and byte accesses go to NintendoByteAccess.c (0x591280).
  - Branches: iBCOND is `cmp` (flag 0x800, sets the codes) and `b<cond>` (cond, flag 0x400);
    lBCOND (`expand_lbcond` 0x50FC20, its own jump table 0x5A707E) compares the high words then
    `cmpeq` the low ones for eq/ne/hs/lo/hi/ls, `subs`+`sbcs` for ge/lt, and swaps the pairs
    (`swapped_cond`, now global in CodeGenStmts.c) for gt/le. SWITCH is `add pc, pc, rn lsl #2; nop`.
  - Multiplication and division by constants: `ispowerof2` (0x537700, CodeGenUtils.c),
    `expand_imuli` (shifts, add/rsb with a shifted operand, `mul_by_shifted_imm` 0x50F020 for
    (2^n + 1) << s), signed and unsigned division and remainder by 2^n (`expand_idivi` ...
    `expand_iremui`), else DivideOpt.c (0x58FB80, 0x58FF70, 0x590140, 0x590420, below).
    iMUL goes through a temporary before ARMv6.
  - 64 bits (pairs, the high register first): adds/adc, subs/sbc, rsbs/rsc, the logical pairs,
    umull + two mla (lMUL), smull/umull/smlal/umlal (lMUL32, lMLA), shifts by registers and by
    immediates (`expand_lshl` ... `expand_lshrai`), the immediate forms through `expand_long_imm`.
  - Processor features (copts+0x10): ARMv6 0x8000000 (sxtb/uxtb/sxth/uxth, mul), v5TE 0x20000000
    (smulbb for iMUL16, asserted), v5T 0x40000000 (blx). The flags2 bits of a generic instruction:
    0x2000000 signed (gen_load now sets it in flags2, as b137), 0x400000/0x200000 the halfword and
    byte vectors (sadd16/uadd16, sadd8/uadd8, ssub*/usub*, iPACKINTVEC).
  - `PCodeExpandThumb` (0x50E620) is the same walk with `compute_liveness`, `init_live_registers`
    and `update_live_registers` (for instructions still in a block), and `freeoheap`; CodeGen runs
    it before and after coloring. `expand_pcode_thumb` (0x50D650, jump table 0x5A6EE6) keeps iAND,
    iOR, iXOR, iMUL and the register shifts (no delete) while `coloring` is set; otherwise they
    become a copy and the two-operand form (`expand_two_address` 0x50C6F0, the copy from
    `b137_func_00501620`: mov, cpy or the copyq pseudo-instructions). Immediates are 8 bits (3 with
    three registers); sp-relative words reach 0x3FF; high registers only mov/add/cmp; 64-bit
    operations use the carry with generic 32-bit ones; SWITCH is a halfword (or, copts+0x31, a
    word: dsd4) table read and `add pc`.
  - Exact: 16 of the 54 functions (both entries, the alloca/vlaalloc/lda expansions, idivui,
    the Thumb mem/addi/mul/ext/two-address/iremui), plus `ispowerof2`, `b137_func_005015A0` and
    `b137_func_00501620`. Most others differ by register allocation or block order only; the order
    of the local declarations moves MW's registers.
- **DivideOpt.c (0x58F4F0..0x590700) and NintendoByteAccess.c (0x590700..0x591390), written:**
  - DivideOpt.c: the four entries (signed and unsigned `/` and `%`, `(pc, value, src, dst)`,
    returning whether they emitted) branch to Thumb twins on `copts.thumb`. 0 is refused, 1 and -1
    are a copy, a negation or a zero; a power of two is a shift sequence (b137 gives `mov` two of
    its three operands there, and ands a power of two with itself for `%`: dead code, the
    expansions take powers of two first); else, unless `copts.optimizesize`, smull/umull by a
    magic number and shifts, the remainder `src - q * value`. The Thumb magic-number paths are
    internal errors in b137 (lines 168, 284, 362). The magic numbers are `b137_func_00599780`
    (signed, returned in edx:eax) and `b137_func_00599860` (unsigned: magic, add, shift), written
    in `src/arm/backend/DIVbyCnst.c` (mwccpsp's name: b137's file is not known; Hacker's Delight
    10-1 and 10-2 as mwccpsp's, without the asserts). Exact: 10 of 12, and both magic-number
    functions; `arm_udiv_magic` and `thumb_udiv_magic` differ by register choice.
  - NintendoByteAccess.c: `b137_func_00591280`, called on every ldrb/ldrsb/strb (ARM and Thumb)
    the expansions emit, reads copts+0x29..0x2F (on; 1 stores or 2 loads and stores; keep locals;
    keep other objects; report; a warning 1 or an error 2, BackEndErrors.c message 16 with the
    function's link name; report only). An access is rewritten unless its object (memory
    operand, else alias) has qual 0x40000000 (0x80000000 forces it) or the keep flags apply
    (arguments always go). ARM loads become `ldr` from the same address (the ARM9 rotates the
    byte down) and `and #0xFF` or lsl/asr 24; ARM stores `swpb` (mode 1; alias `worst_case_ptr`,
    0x63BB8C, when none) or ldr, bic, orr of the byte rotated by `(4 - (addr & 3)) * 8`, str
    (mode 2); Thumb splits the address into the aligned word and the bit offset. Exact: 7 of 9;
    `nba_arm_store` differs by registers, `nba_needed` because b137's `Alias` (0x32 bytes, an
    extra link at +4) has `object` at +0x14 where our shared `Alias.h` has +0x10.
- **The peephole (Peephole.c 0x50B800..0x50BC40, PeepholePatterns.c 0x586410..0x58F4F0),
  written:** CodeGen_Generator runs `peephole` (0x50BB60) at optimization level > 0 three times:
  after coalescing (on generic PCode), after the expansion into ARM/Thumb, and after coloring. The
  framework is mwccpsp 3.0.1's (src/psp/backend/Peephole.c) over b137's PCode:
  - `peephole` 0x50BB60: Alias.c 0x559C30 (the alias information: 0x599050 then 0x559A70, still
    extern), `init_defining_instructions` 0x50B800 (per register class, and `peephole_nodef`, a
    nop standing for "defined before the block"), clears `patterns[OPCODE_MAX]` (0x6274B0),
    `install_peephole_patterns` 0x58E6F0, `compute_liveness`, then for every block with code
    outside the prologue/epilogue (flags 0x180): `do find_defining_instructions(block)` 0x50B850
    (each register use learns its defining instruction, DEFPCODE at operand +6) `while
    (peephole_block(block))` 0x50BAA0; then `freeoheap`.
  - `peephole_block`: `init_live_registers`, then from the last instruction back: `dead_pcode`
    (0x4F8160, LiveRegisters.c: no side effects 0x14098D, no live result, or a block without
    predecessors) deletes it, else the patterns of `patterns[pc->op]` run (`install_pattern`
    0x50BB30 pushes on the list) until none returns 1 (restarting the list after a change), then
    `update_live_registers`.
  - Helpers the patterns call: `defined_between` 0x50B980, `used_between` 0x50B9F0,
    `prev_flag_setter` 0x50BA70 (the nearest earlier instruction with flag 0x200).
  - `install_peephole_patterns` installs 104 patterns on 217 (pattern, opcode) pairs: generic
    ones (extensions of loads, masks, address arithmetic: iLDxD/iSTxD/iLDWX ...), ARM ones
    (shifter operands, scaled indexes, pre/post-indexed addresses, cmp #0 into the S forms,
    tst/teq, mla, extend-and-add, ldrd/strd and ldm/stm pairs, store-to-load forwarding, dead
    stores, ldconst into mov/mvn), Thumb ones (not ARM-mode generic ones when b137_data_0063D594),
    ARMv5TE (smulbb/smlabb) and ARMv6 (pkhbt, sadd16/ssub16, smlad, sxtab) ones; then
    `sink_increments` 0x587720 moves `add rn, #k` after a copy down past the next use.
  - Exact: Peephole.c 6 of 8 (`find_defining_instructions` and `peephole` differ only by register
    allocation / the extern Alias.c call), `dead_pcode` not; PeepholePatterns.c 86 of 105
    (install_peephole_patterns and 85 patterns). Kept quirks of the original are commented in the
    file; two of its loops never run because MW folds `n = argCount - 2; n--` into `add -3; jb`
    with the carry test reversed, and the source leaves them out so the native build does the same.
  - Still extern at -O4: Alias.c 0x559C30, 0x559820 (an alias for two), 0x559DC0 (may alias).
 (`int f(int a, int b) { return a + b; }`):
  - `-O0`: `stmdb sp!, {r0-r3}; ldr r1, [sp]; ldr r0, [sp, #4]; add r0, r1, r0; add sp, sp, #16;
    mov pc, lr`;
  - `-O4`: `add r0, r0, r1; mov pc, lr`.
- **Native status:** the back end runs the whole `-O0` path for `f` and the native's object is
  byte-identical to the original's (see "Where the native stops today" for the other streams' stops
  stubbed in that test). Written for it (stream D, `mwccarm-b137-native`):
  - RegisterInfo.c (0x526550..0x527440): `init_target_registers` (the reserved, nonvolatile and
    scratch registers), the register class of a type, the explicit register variables;
  - RegClasses.c (`src/arm/backend`, replacing the shared PSP unit in the ARM build): one register
    class; `func_00461DF0` (0x4FE7D0) records the registers a function writes, `func_00461D60`
    (0x4FE820) reads them back for its callers;
  - the arguments and locals (0x4FB5A0..0x4FBD50, at the head of StackFrame.c for now: no assert
    names the run): the incoming-argument offsets, registers for the candidates (all with
    optimization; the `@` temporaries, register variables and the most used words without), the
    locals in memory by size, the moves of the argument registers;
  - CodeGen.c: `CodeGen_GetNewVarInfo`, `assign_labels`, the plugin's initialize and terminate
    (0x471680: `CodeGen_InitExprHandlers`), the registers live at exit (0x471820), the function's
    alignment (0x4725C0, 0x4726C0, 0x472840);
  - PCode.c 0x4F9090 (the source position of new instructions), Liveness.c 0x4F7A00 and 0x4F8260,
    PCodeInfo.c `is_location_independent`, 0x5015F0 and 0x501610, Coloring.c 0x513F30, ExpandIR.c's
    setups, and BitVectors.c 0x581970 (`MWCC_ARM`: the union that reports a change).
  - Still stubbed on the `-O0` path in the back end's area: the loops (0x506320, 0x507A20; run for
    every function), the spill statistics (0x4F0F40) and the listing cleanup (0x505320).

### E. Object file, DWARF 2 and exceptions

- **Files:** under `src/arm/obj/`: `ObjGen.c`, `ELFgen.c`, `DWARF2.c`, `Exceptions.c`, `SourceText.c`.
  Our `src/psp/backend/ELFgen.c` and `ObjGen.c` (ELF for MIPS) and `DWARF1.c` are the nearest models.
- **Dependencies:** D's PCode and section structures, and the front end's Object.
- **Order:** `ELFgen`, `ObjGen`, `DWARF2`, `Exceptions`.
- **Status:**
  - `src/arm/obj/ELFgen.c`: 28 of 31 functions exact.
  - `src/arm/obj/ObjGen.c` (0x4EA3B0..0x4EC1A0, `include/arm/ObjGen.h`): all 34 functions, 28 exact.
    - The section table: up to 100 `ObjSectionInfo` of 0x3A bytes, each with a relocation kind
      (abs32, far_abs, pcrel32, sbrel32, sbrel12), access flags (R 2, RW 3, RX 6, RWX 7) and
      four parts (sect, bss, ro, `.rela`).
    - With `-pic`/`-pid` an object's relocations also get `.pic_`/`.pid_` tables in
      `.picdynrel`/`.piddynrel`.
    - Data is deferred until `ObjGen_Finish` and written smallest first.
    - Not exact yet: `ObjGen_GetSectionRelative` (block order), `ObjGen_EmitData` and
      `ObjGen_EmitPICPID` (register choice), `ObjGen_DeclareReadOnlyData`,
      `ObjGen_DeclareExceptionTables`.
  - For stream D: `ObjGen_EmitCode(func, funcinfo, code, size, relocs, aliases)` takes
    `ObjCodeReloc` (+0x10: the R_ARM type byte). `ObjGen_GetObjectAddress` gives a base register,
    offset and relocation type. `objgen_framereg` (0x63A704) and `objgen_sbreg` (0x63A318) are
    defined in ObjGen.c for now.
  - b137's `CMach_GetTypeAlign` takes `(type, qual)`; ObjGen.c casts until `CMachine.h` changes.
  - The callees without source are named `b137_func_XXXXXXXX` in `re/manual.txt`: the DWARF 2
    entry points (0x5587E0 data, 0x558340 function, 0x558950 setup, 0x558D00 finish) and the
    back end setup and cleanup.
  - `src/arm/obj/Exceptions.c` (0x4F9390..0x4FAFD0, 20 functions): all written, 16 exact. PSP
    3.0.1's file reworked: the PS2-shared `makeEAnode` and `int` flags; b137's three action kinds
    (records 0x10..0x12, which add a flag byte for their second local) and a separate record 0x13
    for `EAT_DELETELOCALPOINTER`; registers through 0x4F3FA0 (-1 for none) and the sp offsets of
    `local_offset` (StackFrame.c's); the frame description written by `StackFrame_WriteFrameInfo`;
    the tables declared through `ObjGen_DeclareExceptionTables`. `is_register_variable` is global
    in b137 (0x4F6770). Not exact: `allocateactioninfo` (0x4F96B0, register choice of the flags
    copy), `countexceptionactionregisters` (b137 shares one tail call), `dumpexceptiontables` and
    0x4FAEB0 (registers).
  - `src/arm/obj/DWARF2.c` (0x554BC0..0x559090, about 90 functions), in link order:
    - the interned source positions (997 buckets at 0x6282D0, hashed by the offset):
      `DWARF2_InitPositions` and the hash exact, `DWARF2_InternPosition` differs in block order;
    - entries (`DWARF2Die`, 0x68 bytes, the tag at +0x14, the attributes after it by tag), made
      in the current scope (`DWARF2Scope`, 0x12 bytes: the compile unit, a function);
      `DWARF2_NewDie` (0x554D30, differs in registers), `DWARF2_NewScope`;
    - the types the entries name, each once with the types it names (`DWARF2_GetType`, differs
      in registers), a type's mangled name, the global objects of a name (a callback over the
      root namespace), the typedef entry. 7 of 11 exact.
    - The entry points: the setup `DWARF2_Setup` (0x558950: the sections, their symbols, the
      compile unit) and a global variable's entry `DWARF2_DeclareData` (0x5587E0), both exact.
    - A function's entry `DWARF2_DeclareFunction` (0x558340: DW_TAG_subprogram, its parameters,
      its locals by lexical scope or all of them, the lexical blocks, its static locals, then its
      line table 0x557CF0), with its helpers 0x557FC0..0x5582C0. Exact: the local lookup, the
      register-pair test, the code offset of a position, the locals list; the entry itself, the
      local's entry and the blocks differ in register choice. `local_offset` is a header inline
      that b137 also emits out of line (0x598BB0), and DWARF2.c calls that copy.
    - Still to do: the line table (0x557CF0 with 0x557C40/0x557CB0), the finish 0x558D00 and
      what it calls to write the sections (0x555700, 0x556230..0x557ef0: the abbreviations, the
      entries, pubnames, aranges, the line program), and the type builders 0x555040..0x555DB0.

## Native skeleton

**The compile path**, in the order a compile runs it:

1. `MWC_main`, `setup_param_block`, `GetLicense` and `ReleaseLicense` (`src/arm/driver/CCompilerARM.c`).
   - The parameter block is b137's 0x30E bytes (`CompilerLinkerParamBlk` under `MWCC_ARM` in
     `CPrep.h`).
   - It reads the compiler context's b137 flags (+0x6C2..0x6C5) and the plugin context's +0x444
     through five callbacks (`DropInCompilerLinkerPrivate.cpp`, `CWPluginsPrivate.cpp`).
     `SendCompilerRequest` and `SetupPluginContext` set them (`CLPluginRequests.cpp`).
2. The message table (`src/arm/driver/Messages.c`, 0x473E00..0x473FB0).
3. The panels:
   - `initialize_compiler_options` and its helpers: "C/C++ Preprocessor", "C/C++ Compiler",
     "C/C++ Warnings" and "ARM Global Optimizer". The prefix text goes to
     `CompilerLinkerParamBlk.prefixtext`.
   - "ARM CodeGen" and "Nintendo CodeGen" (`src/arm/driver/ARMCodeGenPanels.c`). Both fill copts
     fields that are now placed (`CParser.h`).
4. The compiler, `b137_func_0046AB60`, with its helpers 0x46A230..0x46AB00: one `MWCC_ARM` block at
   the end of `CPrep.c`.
   - Setup and cleanup, the main file pushed through the new lexer, the parse, the outputs
     (object, precompiled header, preprocessed text, IR object) and `-compilestats`.

Everything above is exact, except `initialize_compiler_options` (register choice) and four of the
`CPrep.c` helpers.

`native_build.py --compiler` also links the compiler: every non-driver unit of `exact_units.json`,
plus `COMPILER_EXTRA`. A callee without source becomes a stub that aborts and names itself. The
exceptions are `NOOP_STUBS`, which return 0:

- the plugin's init and terminate callees;
- the source encoding setter;
- the IR-object check.

**The preprocessor (TEMPORARY):** `native_build.py --compiler` defines `ARM_NATIVE_PREP_FALLBACK`
(never an exact build): 3.0.1's preprocessor reads the source and `cparser` parses it, with b137's
predefined macros (`src/native/arm/PrepFallback.c`, values taken from the original's `-E`). The
`ARM_NATIVE_PREP_FALLBACK` blocks are at the end of `CPrep.c` (the main file's text, which b137's
driver no longer passes, the parse, `-E`, the line count). `--b137-prep` builds b137's own
preprocessor instead (stream B). Remove the fallback once that path gets further: in stream B's
tree its `setupprep` no longer sets up 3.0.1's file stack, so the fallback only runs where
`setupprep` is still 3.0.1's. `PrepFallback.c` also holds weak no-op versions of the 3.0.1 back end
hooks the shared front end still calls (`CodeGen_ParsePragma`, `CSOM_Setup`, the runtime objects,
...): a stream's own definition replaces each.

**Where the native stops today** (`int f(int a, int b) { return a + b; }`, `-c`, with the
fallback, on `mwccarm-b137-native` after merging the driver (A3), middle (C3 `3ab89e0`), back end
(D5 `95e9ca2`) and opt (D9 `b2eb9f7`) branches): with the stops below stubbed in a scratch build, the
native compiles `f` at `-O0` to an object **byte-identical to the original's** (all 496 bytes:
`stmdb sp!, {r0-r3}; ldr r1, [sp]; ldr r0, [sp, #4]; add r0, r1, r0; add sp, sp, #16; mov pc, lr`).
The back end runs the whole `-O0` path: ExpandIR, the arguments and locals (0x4FBD10), instruction
selection, the PCode expansion, the load/store expansion, coloring, the frame, the constant pools,
`assemblefunction` and `ObjGen_EmitCode`.

- **copts fields by address:** the back end reads options by address (`b137_data_0063D594` is
  `copts.thumb`, `b137_data_0063D59B` `copts.dead_stripping`, `b137_data_0063D775` the
  optimization level, ...). On Linux the glue now links such names as `copts` plus their offset
  (`COPTS_SHARED` in `native_build.py`; the native layout has b137's offsets up to `texttype`,
  +0x262). Before this every one read zeros natively: dead stripping off (each function's PCode was
  deferred, 0x514310), ARM mode, `-O0`.
- **Pointer varargs:** `vformatpcode` read operand objects with `va_arg(args, int)`, which truncates a
  native pointer; it now uses `VA_PTR` (the exact build is unchanged).
- `CodeGen_InitExprHandlers` runs from b137's 0x471680 (the plugin's initialize request), now written;
  it was a `NOOP_STUBS` no-op, so the expression handlers were all null.

The stops that remain, in the order the compile meets them (each is a scratch stub in the test, with
what the stub did):

| address | function | stream | scratch |
|---|---|---|---|
| 0x4E46B0 | clears the call graph (`CMiddleLayer_Init`) | C | no-op |
| 0x558950 | DWARF 2 setup; returns at once without `-g` | E (A) | no-op |
| 0x4F0160 | clears three globals (setup) | B | no-op |
| 0x491530 | clears a mangler global (`setupprep`) | B | no-op |
| 0x4EFD40 | a pool's setup (`DWARF2_InitPositions`; size 0 only stores the 0) | A/E | no-op |
| (none) | `CodeGen_CheckExpr`: b137 has none, `CExpr.c` still calls it | B | the identity (0 breaks the parse) |
| 0x44FC30 | CMiddleLayer.c: answers 0 | C | no-op |
| 0x467300, 0x4672D0 | CPrep.c: a stream element's source position, its flattening | B | no-op (no positions) |
| 0x449950 | CParser.c: the position is set (`pos && *pos`) | B | 0 |
| 0x4D4570 | CPrepLexer region: two positions are the same | B | 0 |
| CWFreeMemory | 0x41F6E0: missing from `CWPluginsPrivate.cpp` | A | no-op |
| 0x4FA460 | Exceptions.c: clears the function's actions | E (A) | no-op |
| 0x4F4E90 | IRO_Setup (the optimizer's hooks) | C | no-op |
| 0x444C30 | front end region: `a == b` | B | its body |
| 0x506320, 0x507A20 | LoopDetection.c: the loops (run for every function, also at `-O0`) | D (loops agent) | no loops |
| 0x4F9680 | Exceptions.c: the local is in the incoming arguments (VarInfo flag 1) | E (A) | its body |
| 0x446CB0 | CParser.c: a const type | B | 0 |
| 0x4F0F40 | the spill statistics per class (0x63E268, `-compilestats`) | D (unattributed) | no-op |
| 0x558340, 0x558D00 | DWARF 2: the function, the finish; return at once without `-g` | E (A) | no-op |
| 0x47DDC0 | clears a list (0x607D32) after the function (CMiddleLayer) | C | no-op |
| 0x49A2F0 | CClass.c: the classes at the end (none in C) | B | no-op |
| 0x4EDA20 | template instantiation (none in C) | B | no-op |
| 0x497070 | CInit.c: the static initializers at `ObjGen_Finish` (none) | B | no-op |
| func_004234E0 | 0x433470: the browse data to the driver (`CBrowse_Finish`) | A | no-op |
| 0x505320 | closes the PCode listing (0x4F13D0 acts only with copts+6) | D (unattributed) | no-op |
| 0x4322F0 | CCompilerARM.c: stores the object (1264 bytes; the PSP `store_compile_results` is its core) | A | `CWStoreObjectData`, and the object bytes written by the stub |

After the store, the driver shell fails in `ShellHandles_Free` (`CLPluginRequests.cpp`, from
`SendCompilerRequest`): it hands `GlobalFree` a pointer 32 bytes past a handle that `ELF_NewSection`
allocated (`InitGList`), which the ARM handle emulation (`win32_posix.c`, a 16-byte header before each
block) cannot free (stream A). The object above was written by the scratch stub of 0x4322F0 before
that.

`-O4` stops at 0x502420, the first optimizing pass after instruction selection (the `-O4` agent's).

With `--b137-prep` (stream B's tree) the compile stops earlier, in the scanner (0x450920,
`CPrepScanner.cpp`), and `-E` stops in 0x4F3830 (the preprocessed text's lists).

`tools/mwccarm/native_build.py` builds `build/ARM_3_0_b137/native/<arch>/mwccarm` (`--asan` for
ASan/UBSan). It runs b137's driver and parser: `-help` (all 547 lines) and option errors match the
original for 85 of 87 argument sets tried (`-w all` and `-w off` differ: `TargetSetWarningFlags`
still has 3.0.1's warning panel). A compile request reports that the compiler is not implemented
(`src/arm/driver/CCompilerARM.c`): streams B to E add their units to `UNITS` there and replace its
`reqCompile` case. The plan it followed:


The PSP and PS2 natives (`tools/mwccpsp/native_build.py`, `native.py`, `native_glue.py`) take what
the sources lack (parser tables, strings, data tables) from the original at build time, through the
name map. An ARM native follows the same plan:

1. **Build script:** `tools/mwccarm/native_build.py`, a thin `native.py` configuration (like `--ps2`):
   - units: the `src/driver` units, `CompilerTools.c` and the ARM driver glue, with
     `-DMWCCARM=1 -DMWCCPSP_NATIVE=1`;
   - addresses for the glue: `config/ARM_3_0_b137/symbols.txt`;
   - strings and data: `orig/ARM_3_0_b137/mwccarm.exe`.
2. **The ARM option tables** (`-proc`, `-thumb`, `-interworking`, `-fp`, ...) are data in the exe.
   `-help` prints them through `Help.c`/`Option.c`, which are verbatim. They need the option table
   addresses in the map: they hang off the parser plugin's `cc-arm` glue (the PSP
   `ParserGlue-psp.c` is the model).
3. **The compile path:** stub it. The plugin's compile entry (`CCompilerPSP.c`'s counterpart) returns
   "not implemented" until B to E land.

The driver is the stream that needs the most structure work first (step 1 of stream A). Expect the
skeleton to run `-help` once the Target and plugin context layouts match.

## Test harness

`tools/mwccpsp/test.py --arm` runs the corpus with `ARM_FLAGS`:

- ARM code: `-O4,p`, `-O4,s` and `-O0 -proc arm946e`;
- Thumb: `-thumb`, and `-thumb -interworking`;
- an HGSS-like set: `-fp soft -inline on,noauto -enum int`;
- with `ARM_COMMON` (`-c -char unsigned`) and `ARM_DEBUG_FLAGS` (`-g`).

It compares the objects (ARM ELF) byte for byte. Known failures go in
`tools/mwccpsp/tests/known-failures-arm.txt`. `--orig-only` compiles every case with the original
alone and lists what it rejects:

```sh
.venv/bin/python tools/mwccpsp/test.py --arm --orig-only --orig "build/tools/wibo orig/ARM_3_0_b137/mwccarm.exe"
.venv/bin/python tools/mwccpsp/test.py --arm --cc build/ARM_3_0_b137/mwccarm --orig "build/tools/wibo orig/ARM_3_0_b137/mwccarm.exe"
```

b137 compiles 244 of the corpus's 286 cases. It rejects 7 files under every flag set:

- `attributes.c`: `__attribute__((unused, noreturn))` and `((const))` are "illegal or unsupported".
- `initializers.c`: non-constant aggregate initializers. They compile with `-lang c99`.
- `inlineasm.c`, `inlineasm2.c`: MIPS assembly.
- `int32.c`, `minmax.c`: GCC's `<?`/`>?` operators. The ARM front end has none.
- `switches.c`: case ranges (`case 1 ... 5`), even with `-gccext on`.

Under `--arm`, a case the original rejects passes when ours fails alike, so these need no
known-failures entries. The corpus is MIPS-oriented, so an ARM corpus should follow:

- `tests/arm/` with Thumb/ARM interworking, ARM inline asm and `asm` functions, `-constpool`,
  long long and the soft float calls;
- the DS SDK's idioms (`__declspec(section)`, `#pragma thumb`), and a sample of HGSS files.

## Tables

<!-- inventory -->
b137: 6704 functions, 1634 KB. Named 489 KB, verbatim 136 KB, similar 282 KB, exact 126 KB. 256 source files.

| stream | files | functions | KB | verbatim KB | similar KB | exact KB |
|---|---:|---:|---:|---:|---:|---:|
| (none) | 1 | 1806 | 411 | 0 | 21 | 0 |
| A driver | 69 | 951 | 164 | 69 | 114 | 67 |
| A library | 38 | 227 | 47 | 43 | 44 | 43 |
| B front end | 32 | 1820 | 454 | 10 | 47 | 6 |
| C middle layer and optimizer | 63 | 1152 | 329 | 9 | 41 | 7 |
| D ARM back end | 49 | 619 | 202 | 1 | 11 | 0 |
| E object file and debug info | 5 | 129 | 24 | 0 | 1 | 0 |

### (none)

| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |
|---|---:|---:|---:|---:|---:|---|---|
| (no source file) | 1806 | 421367 | 0% | 5% | 0% | IroUnrollLoop301.c |  |

### A driver

| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |
|---|---:|---:|---:|---:|---:|---|---|
| CLDropinCallbacks_V10.cpp | 54 | 13440 | 17% | 44% | 17% | CLDropinCallbacks_V10.cpp | near-verbatim |
| CLFileOps.c | 22 | 11504 | 0% | 31% | 0% | CLFileOps.c | reworked |
| Resources.c | 24 | 8896 | 17% | 93% | 17% | Resources.c | near-verbatim |
| CLPlugins.c | 43 | 8752 | 32% | 83% | 32% | CLPlugins.c | near-verbatim |
| MsDos.c | 64 | 8576 | 57% | 69% | 46% | MsDos.c | verbatim |
| CLIO.c | 41 | 7792 | 38% | 80% | 38% | CLIO.c | near-verbatim |
| CLMain.c | 37 | 7696 | 4% | 18% | 4% | CLMain.c | reworked |
| Option.c | 38 | 7692 | 93% | 96% | 93% | Option.c | verbatim |
| CLCompilerLinkerDropin_V10.cpp | 30 | 7632 | 9% | 58% | 9% | CLCompilerLinkerDropin_V10.cpp | near-verbatim |
| Parameter.c | 26 | 6274 | 85% | 98% | 85% | Parameter.c | verbatim |
| Help.c | 18 | 4800 | 100% | 100% | 100% | Help.c | verbatim |
| CompilerTools.c | 52 | 4416 | 34% | 49% | 33% | CompilerTools.c | near-verbatim |
| CWPluginsPrivate.cpp | 45 | 4368 | 72% | 78% | 72% | CWPluginsPrivate.cpp | verbatim |
| CLPluginRequests.cpp | 19 | 4224 | 13% | 45% | 13% | CLPluginRequests.cpp | near-verbatim |
| Files.c | 17 | 3904 | 49% | 91% | 49% | Files.c | near-verbatim |
| COSToolsCLT.c | 43 | 3616 | 32% | 37% | 32% | COSToolsCLT.c | reworked |
| Arguments.c | 26 | 3562 | 45% | 85% | 45% | Arguments.c | near-verbatim |
| Generic.c | 13 | 3520 | 48% | 87% | 48% | Generic.c | near-verbatim |
| CLDependencies.c | 20 | 3216 | 22% | 62% | 22% | CLDependencies.c | near-verbatim |
| DropInCompilerLinkerPrivate.cpp | 27 | 3136 | 46% | 82% | 46% | DropInCompilerLinkerPrivate.cpp | near-verbatim |
| CLToolExec.c | 7 | 2912 | 8% | 51% | 8% | CLToolExec.c | near-verbatim |
| ParserHelpers.c | 7 | 2718 | 49% | 62% | 49% | ParserHelpers.c | near-verbatim |
| CLAccessPaths.c | 22 | 2464 | 31% | 72% | 31% | CLAccessPaths.c | near-verbatim |
| BuildAgentCommon.c | 2 | 2096 | 0% | 0% | 0% |  | new |
| ELFImportGlue.c | 18 | 2048 | 81% | 100% | 81% | ELFImportGlue.c | verbatim |
| MacSpecs.c | 11 | 1904 | 51% | 100% | 51% | MacSpecs.c | verbatim |
| CLOverlays.c | 17 | 1888 | 100% | 100% | 94% | CLOverlays.c | verbatim |
| ParserFace.c | 9 | 1512 | 53% | 90% | 53% | ParserFace.c | verbatim |
| OptimizerHelpers.c | 3 | 1408 | 100% | 100% | 100% | OptimizerHelpers.c | verbatim |
| CLBrowser.c | 9 | 1392 | 100% | 100% | 100% | CLBrowser.c | verbatim |
| CWParserPluginsPrivate.cpp | 16 | 1296 | 100% | 100% | 100% | CWParserPluginsPrivate.cpp | verbatim |
| Projects.c | 7 | 1196 | 60% | 100% | 60% | Projects.c | verbatim |
| CLFiles.c | 13 | 1072 | 38% | 50% | 38% | CLFiles.c | near-verbatim |
| Utils.c | 7 | 988 | 100% | 100% | 100% | Utils.c | verbatim |
| CLibrary.c | 2 | 976 | 0% | 0% | 0% |  | new |
| ParserHelpers-cc.c | 3 | 926 | 100% | 100% | 33% | ParserHelpers-cc.c | verbatim |
| Memory.c | 13 | 912 | 100% | 98% | 100% | Memory.c | verbatim |
| CLIncludeFileCache.c | 8 | 912 | 26% | 78% | 26% | CLIncludeFileCache.c | near-verbatim |
| CLParserCallbacks_v1.cpp | 7 | 864 | 90% | 100% | 90% | CLParserCallbacks_v1.cpp | verbatim |
| FileHandles.c | 5 | 752 | 100% | 100% | 100% | FileHandles.c | verbatim |
| CLSegs.c | 8 | 720 | 100% | 100% | 100% | CLSegs.c | verbatim |
| ParserErrors.c | 11 | 664 | 100% | 100% | 100% | ParserErrors.c | verbatim |
| cobraError.c | 6 | 608 | 0% | 26% | 0% | MIPSError.c | reworked |
| ToolHelpers.c | 3 | 596 | 100% | 100% | 100% | ToolHelpers.c | verbatim |
| StringUtils.c | 6 | 560 | 57% | 57% | 57% | StringUtils.c | verbatim |
| IO.c | 2 | 551 | 12% | 100% | 12% | IO.c | near-verbatim |
| TextUtils.c | 3 | 544 | 100% | 100% | 100% | TextUtils.c | verbatim |
| CLLoadAndCache.c | 3 | 544 | 35% | 100% | 35% | CLLoadAndCache.c | near-verbatim |
| ClientGlue.c | 8 | 528 | 66% | 96% | 12% | ClientGlue.c | verbatim |
| MacFileTypes.c | 4 | 528 | 78% | 78% | 78% | MacFileTypes.c | verbatim |
| CLPrefs.c | 7 | 512 | 50% | 59% | 50% | CLPrefs.c | verbatim |
| WarningHelpers.c | 2 | 504 | 100% | 100% | 100% | WarningHelpers.c | verbatim |
| CLLicenses.c | 4 | 448 | 42% | 82% | 42% | CLLicenses.c | near-verbatim |
| ResourceStrings.c | 2 | 416 | 100% | 100% | 100% | ResourceStrings.c | verbatim |
| Targets.c | 4 | 395 | 56% | 100% | 56% | Targets.c | verbatim |
| StringExtras.c | 4 | 352 | 77% | 100% | 77% | StringExtras.c | verbatim |
| BuildAgentClient.c | 1 | 336 | 0% | 0% | 0% |  | new |
| CLPluginAPI.c | 3 | 324 | 100% | 100% | 100% | CLPluginAPI.c | verbatim |
| CLErrors.c | 5 | 320 | 60% | 100% | 60% | CLErrors.c | verbatim |
| CWSecretPluginCallbacks.cpp | 4 | 240 | 100% | 100% | 100% | CWPluginsPrivate.cpp | verbatim |
| DumpUtils.c | 1 | 240 | 0% | 0% | 0% |  | new |
| CLWriteObjectFile.c | 1 | 208 | 0% | 100% | 0% | CLWriteObjectFile.c | near-verbatim |
| MemUtils.c | 3 | 192 | 91% | 100% | 91% | MemUtils.c | verbatim |
| cc-psp.c | 5 | 176 | 54% | 72% | 54% | cc-psp.c | verbatim |
| ToolHelpers-cc.c | 1 | 151 | 100% | 100% | 100% | ToolHelpers-cc.c | verbatim |
| CLTarg.c | 2 | 96 | 0% | 100% | 0% | CLTarg.c | near-verbatim |
| CLProj.c | 1 | 48 | 100% | 100% | 100% | CLProj.c | verbatim |
| ELF_Lib_Import.c | 1 | 32 | 0% | 100% | 0% | ELF_Lib_Import.c | near-verbatim |
| CCompilerPSP.c | 1 | 32 | 100% | 100% | 100% | CCompilerPSP.c | verbatim |

### A library

| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |
|---|---:|---:|---:|---:|---:|---|---|
| printf_g.c | 16 | 8496 | 100% | 100% | 100% | printf_g.c | verbatim |
| ExceptionX86.cpp | 22 | 5040 | 34% | 34% | 34% | ExceptionX86.cpp | reworked |
| time_g.c | 17 | 4912 | 100% | 100% | 100% | time_g.c | verbatim |
| scanf.c | 5 | 4048 | 100% | 100% | 100% | scanf.c | verbatim |
| alloc_g.c | 30 | 3792 | 100% | 100% | 100% | alloc_g.c | verbatim |
| strtoul.c | 4 | 2576 | 100% | 100% | 100% | strtoul.c | verbatim |
| string.c | 14 | 1930 | 100% | 100% | 100% | string.c | verbatim |
| file_io_win32_g.c | 13 | 1872 | 100% | 100% | 100% | file_io_win32_g.c | verbatim |
| direct_io_g.c | 4 | 1776 | 100% | 100% | 100% | direct_io_g.c | verbatim |
| setupargs.c | 3 | 1392 | 45% | 100% | 45% | setupargs.c | near-verbatim |
| mbstring.c | 8 | 1376 | 100% | 100% | 100% | mbstring.c | verbatim |
| startup_win32.c | 7 | 1152 | 94% | 94% | 94% | startup_win32.c | verbatim |
| sysenv_win32.c | 7 | 1104 | 88% | 88% | 88% | sysenv_win32.c | verbatim |
| file_io.c | 5 | 976 | 100% | 100% | 100% | file_io.c | verbatim |
| excrtl.cpp | 4 | 912 | 75% | 100% | 75% | excrtl.cpp | verbatim |
| ThreadLocalData.c | 6 | 880 | 100% | 100% | 100% | ThreadLocalData.c | verbatim |
| buffer_io_g.c | 4 | 752 | 100% | 100% | 100% | buffer_io_g.c | verbatim |
| ansifp_x86.c | 3 | 752 | 100% | 100% | 100% | ansifp_x86.c | verbatim |
| file_pos_g.c | 4 | 640 | 100% | 100% | 100% | file_pos_g.c | verbatim |
| ansi_files.c | 5 | 576 | 100% | 100% | 100% | ansi_files.c | verbatim |
| time_win32.c | 4 | 464 | 100% | 100% | 100% | time_win32.c | verbatim |
| ctype.c | 8 | 432 | 100% | 100% | 100% | ctype.c | verbatim |
| qsort_g.c | 1 | 416 | 100% | 100% | 100% | qsort_g.c | verbatim |
| mem.c | 5 | 384 | 100% | 100% | 100% | mem.c | verbatim |
| arith.c | 3 | 384 | 100% | 100% | 100% | arith.c | verbatim |
| signal_win32.c | 3 | 256 | 100% | 100% | 100% | signal_win32.c | verbatim |
| abort_exit.c | 4 | 240 | 100% | 100% | 100% | abort_exit.c | verbatim |
| LongLongx86.c | 2 | 240 | 100% | 100% | 100% | LongLongx86.c | verbatim |
| bsearch.c | 1 | 224 | 100% | 100% | 100% | bsearch.c | verbatim |
| assert.c | 2 | 192 | 100% | 100% | 100% | assert.c | verbatim |
| runinit.c | 2 | 160 | 100% | 100% | 100% | runinit.c | verbatim |
| globdest.c | 3 | 160 | 100% | 100% | 100% | globdest.c | verbatim |
| exchand.cpp | 2 | 128 | 100% | 100% | 100% | exchand.cpp | verbatim |
| signal.c | 1 | 128 | 100% | 100% | 100% | signal.c | verbatim |
| wchar_io.c | 1 | 105 | 100% | 100% | 100% | wchar_io.c | verbatim |
| setjmp_x86.c | 2 | 64 | 100% | 100% | 100% | setjmp_x86.c | verbatim |
| pool_alloc_win32_g.c | 1 | 64 | 100% | 100% | 100% | pool_alloc_win32_g.c | verbatim |
| stackall.c | 1 | 64 | 100% | 100% | 100% | stackall.c | verbatim |

### B front end

| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |
|---|---:|---:|---:|---:|---:|---|---|
| CDecl.c | 94 | 41792 | 2% | 8% | 0% | CDecl.c | new |
| CPrepLexer.c | 148 | 32944 | 0% | 0% | 0% | time_g.c | new |
| CInline.c | 111 | 28651 | 0% | 5% | 0% | CInline.c | new |
| CParser.c | 112 | 24592 | 3% | 18% | 2% | CParser.c | reworked |
| CTemplateTools.c | 84 | 24464 | 3% | 11% | 0% | CTemplateTools.c | new |
| CPrec.c | 116 | 23616 | 2% | 9% | 2% | CPrec.c | new |
| CInit.c | 93 | 23136 | 2% | 9% | 1% | CInit.c | new |
| CExprConvMatch.c | 47 | 22688 | 3% | 7% | 1% | CExprConvMatch.c | reworked |
| CFunc.cpp | 57 | 22528 | 0% | 0% | 0% | CFunc.c | new |
| CExpr.c | 69 | 22192 | 2% | 16% | 1% | CExpr.c | reworked |
| CABI.c | 84 | 20976 | 0% | 4% | 0% | CABI.c | new |
| CScope.c | 81 | 19856 | 8% | 19% | 4% | CScope.c | reworked |
| CPrep.c | 86 | 15888 | 1% | 5% | 0% | CPrep.c | new |
| CClass.c | 74 | 15056 | 5% | 27% | 2% | CClass.c | reworked |
| CExpr2.c | 53 | 14080 | 1% | 6% | 1% | CExpr2.c | new |
| CTemplateNew.c | 34 | 13776 | 3% | 5% | 1% | CTemplateNew.c | new |
| CTemplateClass.c | 44 | 13216 | 0% | 2% | 0% | CTemplateClass.c | reworked |
| CTemplateFunc.c | 37 | 12640 | 0% | 21% | 0% | CTemplateFunc.c | reworked |
| CError.c | 63 | 11824 | 2% | 5% | 2% | CError.c | new |
| CException.cpp | 47 | 11568 | 0% | 45% | 0% | CException.c | near-verbatim |
| CPrepScanner.cpp | 83 | 8544 | 0% | 8% | 0% | excrtl.cpp | new |
| CManglerIA64.c | 35 | 8416 | 0% | 0% | 0% | CMangler.c | new |
| CTemplateFuncInst.c | 17 | 5952 | 0% | 0% | 0% |  | new |
| CBrowse.c | 26 | 5312 | 10% | 26% | 2% | CBrowse.c | reworked |
| CRTTI.c | 18 | 4880 | 1% | 2% | 1% | CRTTI.c | new |
| CMemberPointer.c | 11 | 4720 | 0% | 0% | 0% | CExpr.c | new |
| CFunc.c | 36 | 3712 | 13% | 31% | 13% | CFunc.c | reworked |
| CPreprocessor.c | 16 | 3360 | 0% | 0% | 0% | MsDos.c | new |
| CMangler.c | 3 | 2240 | 0% | 54% | 0% | CMangler.c | near-verbatim |
| CInt64.c | 29 | 1840 | 20% | 20% | 18% | CInt64.c | reworked |
| CException.c | 10 | 832 | 23% | 90% | 23% | CException.c | near-verbatim |
| CPrepTokenizer.c | 2 | 96 | 100% | 100% | 100% | CPrepTokenizer.c | verbatim |

### C middle layer and optimizer

| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |
|---|---:|---:|---:|---:|---:|---|---|
| IroPointerAnalysis.c | 196 | 37536 | 2% | 6% | 2% | IroPointerAnalysis.c | new |
| IroLoop.c | 64 | 24848 | 3% | 6% | 3% | IroLoop.c | reworked |
| CExprGen.c | 59 | 22768 | 0% | 2% | 0% | CExpr.c | reworked |
| IroLinearForm.c | 59 | 18304 | 1% | 24% | 1% | IroLinearForm.c | reworked |
| IroExprRegeneration.c | 45 | 16400 | 3% | 5% | 0% | IroExprRegeneration.c | new |
| IroUtil.c | 78 | 14272 | 4% | 32% | 4% | IroUtil.c | reworked |
| IroTransform.c | 32 | 13472 | 0% | 12% | 0% | IroLogicalSelection.c | reworked |
| CIRStream.c | 53 | 11744 | 0% | 0% | 0% | IroPropagate.c | new |
| IROUseDef301.c | 18 | 11408 | 0% | 2% | 0% | IROUseDef301.c | reworked |
| IroAggregateAssignment.c | 37 | 10240 | 2% | 6% | 2% | IroAggregateAssignment.c | reworked |
| IroDependenceAnalysis.c | 11 | 9280 | 6% | 11% | 0% | IroDependenceAnalysis.c | reworked |
| CMiddleLayer.c | 40 | 9216 | 0% | 0% | 0% | FunctionCalls.c | new |
| IroLoopVector.c | 19 | 8784 | 0% | 3% | 0% | IroLoopVector.c | new |
| CodeMotion.c | 19 | 8336 | 0% | 14% | 0% | CodeMotion.c | reworked |
| CIRStreamCallGraph.c | 20 | 7728 | 0% | 0% | 0% | extras.c | new |
| IroEval.c | 15 | 7328 | 0% | 1% | 0% | IroEval.c | new |
| CIRStreamType.c | 23 | 7168 | 0% | 0% | 0% |  | new |
| IroPropagate.c | 8 | 6896 | 0% | 6% | 0% | IroPropagate.c | new |
| CleanUpIR.c | 24 | 6896 | 0% | 3% | 0% | IroLinearForm.c | reworked |
| IroUnrollLoop.c | 5 | 6064 | 0% | 25% | 0% | IroUnrollLoop301.c | reworked |
| IroType.c | 19 | 5744 | 0% | 4% | 0% | IroUtil.c | new |
| IroDependsKills.c | 6 | 4768 | 0% | 18% | 0% | IroCSE.c | reworked |
| IroUnrollLoop301.c | 10 | 4736 | 0% | 38% | 0% | IroUnrollLoop301.c | reworked |
| IroStrengthReduction.c | 4 | 4576 | 0% | 0% | 0% | IroStrengthReduction.c | new |
| IrOptimizer.c | 8 | 4448 | 0% | 14% | 0% | IrOptimizer.c | reworked |
| IroLoopInvariants.c | 24 | 4240 | 0% | 6% | 0% | IroLoopInvariants.c | new |
| Alias.c | 26 | 4144 | 1% | 10% | 1% | Alias.c | new |
| CExprTools.c | 15 | 4016 | 0% | 55% | 0% | CExpr2.c | near-verbatim |
| IroVars.c | 15 | 3952 | 0% | 12% | 0% | IroVars.c | new |
| IroLifetime.c | 6 | 3776 | 0% | 0% | 0% |  | new |
| IroRangePropagation.c | 9 | 3584 | 0% | 39% | 0% | IroRange301.c | reworked |
| IroScalarization.c | 7 | 3152 | 2% | 42% | 0% | IroVars.c | near-verbatim |
| COptimizer.c | 16 | 2864 | 5% | 15% | 5% | COptimizer.c | reworked |
| CTypeTools.c | 13 | 2752 | 0% | 0% | 0% | extras.c | new |
| IroJump.c | 7 | 2224 | 0% | 58% | 0% | IroJump.c | near-verbatim |
| IroNonRegLoopAccesses.c | 9 | 2048 | 0% | 1% | 0% | IroNonRegLoopAccesses.c | reworked |
| IroExprs.c | 3 | 1728 | 0% | 59% | 0% | IroVars.c | near-verbatim |
| IroFlowgraph.c | 7 | 1696 | 0% | 7% | 0% | IroFlowgraph.c | new |
| IroBitVect.c | 14 | 1600 | 62% | 66% | 47% | IroBitVect.c | verbatim |
| CCallGraph.c | 12 | 1584 | 0% | 2% | 0% | IroRangePropagation.c | new |
| IroLoopReversal.c | 8 | 1488 | 16% | 54% | 16% | IroLoopReversal.c | near-verbatim |
| LoopDetection.c | 8 | 1408 | 2% | 2% | 2% | LoopDetection.c | new |
| IroMalloc.c | 18 | 1392 | 58% | 78% | 58% | IroMalloc.c | verbatim |
| BitVectors.c | 12 | 1216 | 93% | 93% | 93% | BitVectors.c | verbatim |
| IRFlowgraph.c | 6 | 1120 | 0% | 0% | 0% |  | new |
| CIRTransform.c | 4 | 592 | 0% | 45% | 0% | CIRTransform.c | near-verbatim |
| ValueNumbering.c | 6 | 464 | 31% | 72% | 31% | ValueNumbering.c | near-verbatim |
| IroLogicalSelection.c | 5 | 464 | 72% | 100% | 72% | IroLogicalSelection.c | verbatim |
| LoopDetection301.c | 6 | 448 | 39% | 75% | 0% | LoopDetection301.c | near-verbatim |
| IroLoopRotation.c | 1 | 416 | 0% | 100% | 0% | IroLoopRotation.c | near-verbatim |
| IroPointerAnalysisADTs.c | 3 | 400 | 0% | 0% | 0% | IroPointerAnalysis.c | reworked |
| IroRepositionCode.c | 2 | 336 | 19% | 100% | 19% | IroRepositionCode.c | near-verbatim |
| IroCounterLoop.c | 1 | 336 | 0% | 0% | 0% |  | new |
| IroEmptyLoop301.c | 1 | 240 | 0% | 100% | 0% | IroEmptyLoop301.c | near-verbatim |
| UseDefChains301.c | 1 | 224 | 100% | 100% | 0% | UseDefChains301.c | verbatim |
| IROUseDef.c | 3 | 208 | 46% | 100% | 46% | IROUseDef.c | near-verbatim |
| VectorArraysToRegs.c | 1 | 176 | 100% | 100% | 100% | VectorArraysToRegs.c | verbatim |
| IroCSE.c | 2 | 144 | 0% | 100% | 0% | IroCSE.c | near-verbatim |
| IroDump.c | 4 | 144 | 100% | 100% | 100% | IroDump.c | verbatim |
| UseDefChains.c | 2 | 112 | 100% | 100% | 100% | UseDefChains.c | verbatim |
| IroTypeConv.c | 1 | 48 | 100% | 100% | 100% | IroTypeConv.c | verbatim |
| IroScalarization301.c | 1 | 32 | 100% | 100% | 0% | IroScalarization301.c | verbatim |
| IroVarCheck.c | 1 | 16 | 0% | 100% | 0% | IroVarCheck.c | near-verbatim |

### D ARM back end

| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |
|---|---:|---:|---:|---:|---:|---|---|
| PeepholePatterns.c | 105 | 37088 | 0% | 0% | 62% |  | new: written |
| InlineAsmARM.c | 34 | 18384 | 0% | 0% | 0% | CExpr2.c | new |
| ExpandIR3.c | 38 | 11504 | 0% | 0% | 0% | FunctionCalls.c | new |
| PCodeExpandARM.c | 27 | 11104 | 0% | 0% | 0% |  | new |
| CMachine.c | 34 | 10496 | 0% | 42% | 0% | CMachine.c | near-verbatim |
| PCodeExpandThumb.c | 27 | 9984 | 0% | 0% | 0% |  | new |
| CodeGenStructs.c | 13 | 8832 | 0% | 0% | 0% |  | new |
| CodeGenUtils.c | 27 | 7072 | 0% | 0% | 0% | CodeGen.c | new |
| PCodeAssembly.c | 9 | 7040 | 0% | 0% | 0% |  | new |
| PCodeInfo.c | 19 | 5776 | 0% | 0% | 0% | Alias.c | new |
| AddressModePropagation.c | 16 | 5616 | 0% | 3% | 0% | CExpr.c | new |
| InterferenceGraph.c | 11 | 5456 | 0% | 2% | 0% | Coloring.c | new |
| CodeGenExprs.c | 4 | 5296 | 0% | 0% | 0% |  | new |
| CodeGen.c | 16 | 4656 | 0% | 3% | 0% | CodeGen.c | new |
| DivideOpt.c | 12 | 4624 | 0% | 0% | 0% |  | new |
| Scheduler.c | 26 | 4544 | 0% | 40% | 0% | Scheduler.c | near-verbatim |
| xSpill.c | 13 | 4128 | 0% | 1% | 0% | SpillCode.c | new |
| InlineAsm.c | 21 | 4048 | 1% | 5% | 1% | InlineAsm.c | reworked |
| ExpandIR1.c | 20 | 3632 | 0% | 2% | 0% | IroTransform.c | new |
| ConstantPools.c | 13 | 3616 | 0% | 0% | 0% |  | new |
| PCode.c | 31 | 3440 | 4% | 27% | 0% | PCode.c | reworked |
| StackFrame.c | 13 | 3312 | 0% | 0% | 0% | CPrec.c | new |
| NintendoByteAccess.c | 9 | 3216 | 0% | 0% | 0% |  | new |
| SchedulerArm11.c | 15 | 2864 | 0% | 2% | 0% | Operands.c | new |
| CodeGenStmts.c | 16 | 2800 | 0% | 3% | 0% | mips.c | new |
| Coloring.c | 9 | 2416 | 5% | 5% | 0% | Coloring.c | new |
| CodeGenCalls.c | 8 | 2384 | 0% | 2% | 0% | CLIO.c | new |
| ShifterOperandPropagation.c | 2 | 2096 | 0% | 0% | 0% |  | new |
| ExpandIR2.c | 15 | 1968 | 0% | 0% | 0% | IroPointerAnalysis.c | new |
| Runtime.c | 14 | 1424 | 0% | 0% | 0% |  | new |
| AliasPropagationARM.c | 1 | 1200 | 0% | 0% | 0% |  | new |
| RegisterInfo.c | 10 | 976 | 0% | 0% | 0% |  | new |
| TranslatorUtils.c | 3 | 928 | 0% | 0% | 0% |  | new |
| SchedulerARM9.c | 8 | 896 | 0% | 7% | 0% | Operands.c | new |
| Registers.c | 7 | 848 | 0% | 54% | 0% | Registers.c | near-verbatim |
| Liveness.c | 4 | 784 | 0% | 75% | 0% | Liveness.c | near-verbatim |
| EnodeInfoHandler.c | 6 | 688 | 0% | 4% | 0% | CParser.c | new |
| RegClasses.c | 5 | 544 | 20% | 100% | 0% | RegClasses.c | near-verbatim |
| BackEndErrors.c | 5 | 336 | 0% | 66% | 0% | printf_g.c | near-verbatim |
| LiveRegisters.c | 1 | 256 | 0% | 0% | 0% |  | new |
| BackEndMacros.c | 1 | 208 | 0% | 0% | 0% |  | new |
| CopyPropagation301.c | 1 | 176 | 100% | 100% | 0% | CopyPropagation301.c | verbatim |
| InlineAsmRegisters.c | 2 | 160 | 100% | 100% | 100% | InlineAsmRegisters.c | verbatim |
| DeadCodeElimination.c | 1 | 128 | 0% | 100% | 0% | DeadCodeElimination.c | near-verbatim |
| InlineAsmTables.c | 1 | 112 | 100% | 100% | 0% | InlineAsmTables.c | verbatim |
| ExpandIR.c | 1 | 96 | 0% | 0% | 0% |  | new |
| ScanFloatX86.c | 1 | 80 | 100% | 100% | 100% | ScanFloatX86.c | verbatim |
| MachineSimulation601.c | 1 | 64 | 100% | 100% | 0% | time_g.c | verbatim |
| SchedulerARM7.c | 1 | 48 | 0% | 0% | 0% |  | new |

### E object file and debug info

| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |
|---|---:|---:|---:|---:|---:|---|---|
| DWARF2.c | 65 | 11440 | 0% | 1% | 0% | PCodeListing.c | new |
| Exceptions.c | 20 | 7232 | 5% | 14% | 0% | Exceptions.c | reworked |
| ObjGen.c | 19 | 3472 | 0% | 1% | 0% | ObjGen.c | new |
| ELFgen.c | 24 | 2320 | 22% | 28% | 0% | ELFgen.c | reworked |
| SourceText.c | 1 | 128 | 0% | 0% | 0% |  | new |
<!-- inventory -->
