#!/usr/bin/env python3
"""Build the native mwccarm 3.0 build 137 skeleton: build/ARM_3_0_b137/native/<arch>/mwccarm.

    native_build.py [--build 137|114|126|131|136|138|139] [-j N] [--arch x86_64|arm64] [--asan] [--only UNIT] [-o OUT]

The driver of b137 as a 64-bit program against the host C library, as tools/mwccpsp/native.py
builds mwccpsp: the src/driver units, the driver glue ARM keeps from the PSP compiler
(src/psp/driver/CLPluginAPI.c, ELFImportGlue.c, libimp-psp.c) and b137's own (src/arm/driver:
ParserGlue-arm.c, cc-arm.c, cc-arm-mw.c and CCompilerARM.c, whose compile request reports that the
compiler is not implemented yet), compiled with -DMWCCPSP=1 -DMWCCARM=1 -DMWCCPSP_NATIVE=1.

What the sources leave undefined comes from orig/ARM_3_0_b137/mwccarm.exe through b137's name map
(config/ARM_3_0_b137/symbols.txt), into build/ARM_3_0_b137/native/<arch>/gen/:

  parser_tables.c  the option tables: tools/mwccpsp/gen_parser_psp.py on parser_arm (0x5B9868),
                   its option lists, its PARAM_T chains and its preference panels (whose
                   PrefDataPanel entries are 16 bytes in b137)
  strings.c        the string table resources (LoadStringA): tools/mwccpsp/gen_native_strings.py
  version.c        the version resource (GetFileVersionInfoA, VerQueryValueA): the banner's
                   version and copyright lines
  glue.c           the rest: original code without source is an aborting stub that names itself;
                   data is the exe's bytes up to its first pointer (zeros after), .bss zeros

The streams that bring the compiler (front end, middle layer, ARM back end, object writer) add
their units to UNITS and replace CCompilerARM.c's reqCompile case. Needs clang (and lld on Linux).

--build N builds a neighbour of b137 (tools/mwccarm/builds/builds.py: 114, 126, 131, 136, 138, 139) the same
way: -DMWCCARM_BUILD=N, its original (orig/ARM_3_0_bN, tools/mwccarm/builds/get_orig.py) and its
name map (config/ARM_3_0_bN, moved from b137's by tools/mwccarm/builds/gen_config.py), into
build/ARM_3_0_bN/native/<arch>/mwccarm. The source's b137_func_XXXXXXXX and b137_data_XXXXXXXX
names are b137 addresses: they resolve through build N's map, where gen_config.py moved them.
"""

import argparse
import collections
import contextlib
import functools
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import gen_native_strings  # noqa: E402
import gen_parser_psp  # noqa: E402
from pe import PE  # noqa: E402
from units import DRIVER_MACSPEC_UNITS, DRIVER_PLUGIN_UNITS, units  # noqa: E402

sys.path.insert(0, os.path.join(HERE, "builds"))
import builds  # noqa: E402

BUILD = 137
EXE = os.path.join(REPO, "orig", "ARM_3_0_b137", "mwccarm.exe")
MAP = os.path.join(REPO, "config", "ARM_3_0_b137", "symbols.txt")
PARSER_TOOL = "parser_arm"  # b137: 0x5B9868, its address is read from the map
PREFIX = "arm_"  # unnamed b137 addresses: arm_func_XXXXXXXX, arm_data_XXXXXXXX

FLAGS = [
    "-std=gnu17",
    os.environ.get("MWCC_NATIVE_OPT", "-O1"),
    "-g",
    "-fwrapv",
    "-fno-strict-aliasing",
    "-fsigned-char",
    "-fshort-enums",
    "-fms-extensions",
    "-fgnu89-inline",
    "-Wno-everything",
    "-ferror-limit=50",
    "-DVERSION=4",
    "-DMWCCPSP=1",
    "-DMWCCARM=1",
    "-DMWCCARM_BUILD=137",
    "-DMWCCPSP_NATIVE=1",
]


def set_build(n):
    """the ARM build to build: its original, its name map and its MWCCARM_BUILD"""
    global BUILD, EXE, MAP
    BUILD = n
    sys.path.insert(0, os.path.join(REPO, "tools", "mwccarm", "builds"))
    import builds

    EXE = os.path.join(REPO, "orig", builds.name(n), "mwccarm.exe")
    MAP = os.path.join(REPO, "config", builds.name(n), "symbols.txt")
    FLAGS[FLAGS.index("-DMWCCARM_BUILD=137")] = f"-DMWCCARM_BUILD={n}"


# mwccpsp's src/driver units (tools/mwccpsp/units.py) but the PowerPC linker's errors
DRIVER_EXCLUDE = {"src/driver/LinkErrorsPPC_EABI.c"}
UNITS = (
    [
        "src/compiler/driver/ParserHelpers-cc.c",
        "src/compiler/driver/StdTargetWarningHelpers-cc.c",
        "src/compiler/driver/ToolHelpers-cc.c",
        "src/compiler/driver/OptimizerHelpers.c",
        "src/psp/driver/CLPluginAPI.c",
        "src/psp/driver/ELFImportGlue.c",
        "src/psp/driver/libimp-psp.c",
        "src/native/win32_posix.c",
        "src/host/ShiftJIS.c",
    ]
    + sorted(src for src, _ in units() if src.startswith("src/driver/") and src not in DRIVER_EXCLUDE)
    + sorted("src/arm/driver/" + f for f in os.listdir(os.path.join(REPO, "src", "arm", "driver")) if f.endswith(".c"))
    # stream D: the ARM back end (nothing calls it until reqCompile runs the compiler) and the
    # back-end file it shares with PSP (CMachine.c: alignments, constant arithmetic and conversions,
    # with CInt64.c under it)
    + ["src/psp/backend/CMachine.c", "src/compiler/frontend/CInt64.c"]
    + sorted(
        "src/arm/backend/" + f for f in os.listdir(os.path.join(REPO, "src", "arm", "backend")) if f.endswith(".c")
    )
)

# --compiler: the compiler proper (front end, optimizer, middle layer, ARM back end, object
# writer): every unit config/ARM_3_0_b137/exact_units.json compiles for b137 outside the driver and
# the libraries, but the PSP plugin entry (b137's is CCompilerARM.c) and the PowerPC panel helpers
COMPILER_EXCLUDE = {"src/psp/driver/CCompilerPSP.c", "src/compiler/driver/TargetOptimizerHelpers-eabi-ppc.c"}


# units the native needs that exact_units.json does not list (none of their functions is placed)
COMPILER_EXTRA = [
    "src/compiler/backend/MachineSimulation601.c",
    # the 3.0.1 back end hooks the front end's 3.0.1 code still names: weak no-ops
    "src/native/arm/PrepFallback.c",
    # MSL's qsort, as b137 links it (equal keys keep their b137 order)
    "src/native/arm/msl_qsort.c",
    # preprocess only (-E): an unnamed b137 unit, 0x4F3170 .. 0x4F3B9F
    "src/arm/frontend/CPrepOutput.c",
    # 3.0.1 IRO units b137 has no placed functions for yet (IRO_IsRegable, the factoring); the
    # loop accesses are 3.0.1's (src/psp: the node flag b137 reads at +0x3B, the preheader check)
    "src/compiler/optimizer/IroFactor.c",
    "src/psp/optimizer/IroNonRegLoopAccesses.c",
]


def compiler_units():
    table = json.load(open(os.path.join(REPO, "config", "ARM_3_0_b137", "exact_units.json")))
    units = [
        u["path"]
        for u in table
        if u["path"].split("/")[1] in ("compiler", "psp", "arm", "frontend")
        and u["path"] not in UNITS
        and u["path"] not in COMPILER_EXCLUDE
    ]
    return units + [u for u in COMPILER_EXTRA if u not in units]


# --asan: AddressSanitizer and UBSan (as tools/mwccpsp/native.py; pack(2) tables hold pointers)
SANITIZE = [
    "-fsanitize=address,undefined",
    # memcpy of 0 bytes from NULL (lexer_peek's first growth) is b137's
    "-fno-sanitize=array-bounds,function,alignment,nonnull-attribute",
    "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined",
]

# b137 code without source yet whose absence a compile survives (setters, a check that answers
# no): a stub that returns 0; any other stub aborts, naming itself
NOOP_STUBS = {
    "b137_func_00467480",
    "b137_func_00472BB0",
    # CPrepScanner.cpp: sets the source text encoding (initialize_compiler_options); a no-op keeps
    # the default (none) until stream B brings the file
    "b137_func_00452690",
    # CIRStreamCallGraph.c: whether the source text is an IR object (its magic); 0 is right for a
    # C or C++ source until stream C brings the file
    "b137_func_004EF880",
    # the inline assembler setup (b137's SetupAssembler: empty)
    "b137_func_004F4100",
    # CClass.c: the class data pass (vtables and type info of the classes on CClass's list,
    # 0x63BB6C); 0 (nothing generated) is right while the list is empty, as it is for C. Wrong for
    # C++ classes with virtual functions until the pass is written
    "b137_func_0049A2F0",
    # CTemplateNew.c: the template instantiation pass (CTempl_Instantiate over ctempl_templates and
    # ctempl_templatefuncs); 0 (nothing instantiated) is right while there are no templates, as in
    # C. Wrong for C++ templates until the pass is written
    "b137_func_004EDA20",
}

# data the driver reads that other streams' units define (a zeroed definition until they land)
FOREIGN_DATA = {"CLT_filesp", "CLT_filestack", "copts"}

# copts fields the back end reads by address (b137_data_0063D594 is copts.thumb, ...): on Linux they
# link as copts + their offset, not as storage of their own, so they see the options. The native
# CompilerLinkerOptions has b137's offsets up to texttype (+0x262); ld64 has no offset aliases, so
# on macOS they stay separate storage
COPTS_SHARED = 0x266

DARWIN = sys.platform == "darwin"
LINK = ["-lc++"] if DARWIN else ["-fuse-ld=lld", "-lm", "-Wl,--error-limit=0", "-Wl,--no-demangle", "-lstdc++"]


def arch_flags(arch):
    if DARWIN:
        return ["-arch", arch]
    host = {"x86_64": "x86_64", "amd64": "x86_64", "aarch64": "arm64", "arm64": "arm64"}.get(os.uname().machine)
    return [] if host == arch else [f"--target={'aarch64' if arch == 'arm64' else arch}-linux-gnu"]


def link_flags(arch):
    # packed tables hold pointers at unaligned offsets (as tools/mwccpsp/native_build.py)
    return LINK + (["-Wl,-no_fixup_chains"] if DARWIN and arch == "arm64" else [])


def out_dir(arch):
    return os.path.join(
        REPO,
        "build",
        "ARM_%d_0_b%d" % (2 if BUILD < 100 else 3, BUILD),
        "native",
        arch + ("-asan" if SANITIZE[0] in FLAGS else ""),
    )


def obj_path(src, arch):
    return os.path.join(out_dir(arch), "obj", src.replace("/", "_") + ".o")


# src/arm/driver units on the compiler's side of the plugin API (they fill or read
# CompilerLinkerParamBlk): compiled without MWCCPSP_DRIVER
PLUGIN_SIDE = {"CCompilerARM.c", "ARMCodeGenPanels.c"}


def compile_args(src, arch, out):
    lang = ["-xc++", "-std=gnu++17"] if src.endswith(".cpp") else ["-xc"]
    args = [f for f in FLAGS if not (lang[0] == "-xc++" and f in ("-std=gnu17", "-fgnu89-inline"))]
    args = ["clang", "-c", *arch_flags(arch), *args, *lang]
    base = os.path.basename(src)
    # the compiler plugin side (as src/psp/driver/CCompilerPSP.c in the PSP native): the compiler's
    # CWFileSpec and CWObjectData, so CompilerLinkerParamBlk matches CPrep.c's
    if src.startswith(("src/driver/", "src/arm/driver/")) and base not in PLUGIN_SIDE:
        args.append("-DMWCCPSP_DRIVER=1")
        if base in DRIVER_PLUGIN_UNITS:
            args.append("-DMWCCPSP_DRIVER_PLUGIN=1")
        if base in DRIVER_MACSPEC_UNITS:
            args.append("-DMWCCPSP_MAC_FILESPEC=1")
    return [*args, f"-I{os.path.dirname(src)}", "-Iinclude", src, "-o", out]


def compile_unit(src, arch):
    p = subprocess.run(compile_args(src, arch, obj_path(src, arch)), cwd=REPO, capture_output=True, text=True)
    return src, p.returncode == 0, re.findall(r"^(\S+):(\d+):\d+: error: (.*)$", p.stderr, re.M)


def psp_aliases():
    """PSP 219 address -> the names config/PSP_3_0_1 gives it: a func_XXXXXXXX name in our source
    (a PSP address) is often a function we define under its real name"""
    out = collections.defaultdict(set)
    for f in ("symbols.manual.txt", "symbols.txt"):
        for line in open(os.path.join(REPO, "config", "PSP_3_0_1", f), encoding="latin-1"):
            m = re.match(r"\s*([\w$?@]+)\s*=\s*0x([0-9A-Fa-f]+)\s*;", line)
            if m:
                out[int(m.group(2), 16)].add(m.group(1))
    return out


def alias_flag(name, target):
    return f"-Wl,-alias,_{target},_{name}" if DARWIN else f"-Wl,--defsym={name}={target}"


def load_map():
    """b137 address -> name (plain names first), name -> address"""
    va_of = {}
    for line in open(MAP):
        m = re.match(r"([\w./+$?@-]+)\s*=\s*0x([0-9A-Fa-f]+)\s*;", line)
        if m:
            va_of.setdefault(m.group(1), int(m.group(2), 16))
    by_va = {}
    for name in sorted(va_of, key=lambda n: (n.startswith(("func_", "data_")), n)):
        if "/" not in name and "$" not in name:
            by_va.setdefault(va_of[name], name)
    return by_va, va_of


def copts_offset(n, va, va_of):
    """the offset of copts field n (at va in this build) in b137's copts, the layout of the native's
    CompilerLinkerOptions, or None: another build's copts may differ (b138 has 2 more bytes at +0xE)"""
    copts_va = va_of.get("copts")
    if va is None or copts_va is None or not copts_va < va < copts_va + COPTS_SHARED + 0x10:
        return None
    if BUILD != 137:
        va_of = map137()
        m = re.match(r"b137_data_([0-9A-F]{8})$", n)
        va = int(m.group(1), 16) if m else va_of.get(n)
        copts_va = va_of.get("copts")
        if va is None:
            return None
    return va - copts_va if copts_va < va < copts_va + COPTS_SHARED else None


@functools.lru_cache(None)
def map137():
    """name -> b137 address (config/ARM_3_0_b137/symbols.txt)"""
    va_of = {}
    for line in open(os.path.join(REPO, "config", "ARM_3_0_b137", "symbols.txt")):
        m = re.match(r"([\w./+$?@-]+)\s*=\s*0x([0-9A-Fa-f]+)\s*;", line)
        if m:
            va_of.setdefault(m.group(1), int(m.group(2), 16))
    return va_of


def undefined_symbols(stderr):
    und = collections.defaultdict(set)
    if DARWIN:
        for blk in re.split(r'\n(?=  "_)', stderr):
            m = re.match(r'\s*"_([^"]+)", referenced from:', blk)
            if m:
                und[m.group(1)] |= {os.path.basename(o) for o in re.findall(r" in (\S+\.o)$", blk, re.M)}
    else:
        for blk in re.split(r"\n(?=ld\.lld: error: )", stderr):
            m = re.match(r"ld\.lld: error: undefined symbol: (.+)", blk)
            if m:
                for o in re.findall(r"^>>>\s+(\S+\.o):", blk, re.M):
                    und[m.group(1)].add(os.path.basename(o))
    return und


def version_info(exe):
    pe = PE(exe)
    rva, _ = pe.dirs[2]
    base = pe.off(rva)
    d = pe.data

    def entries(off):
        named, ids = struct.unpack_from("<HH", d, base + off + 12)
        for i in range(named + ids):
            yield struct.unpack_from("<II", d, base + off + 16 + 8 * i)

    for typ, t in entries(0):
        if typ != 16:
            continue
        _, b = next(entries(t & 0x7FFFFFFF))
        _, leaf = next(entries(b & 0x7FFFFFFF))
        data_rva, size = struct.unpack_from("<II", d, base + leaf)
        blob = bytes(d[pe.off(data_rva) : pe.off(data_rva) + size])
        break
    else:
        return None, {}

    def node(o):
        ln, vl, ty = struct.unpack_from("<HHH", blob, o)
        k = o + 6
        e = blob.index(b"\0\0", k)
        while (e - k) % 2:
            e = blob.index(b"\0\0", e + 1)
        key = blob[k:e].decode("utf-16-le")
        v = (e + 2 + 3) & ~3
        vlen = vl * 2 if ty == 1 else vl
        value = blob[v : v + vlen]
        c = (v + vlen + 3) & ~3
        kids = []
        while c < o + ln:
            kid = node(c)
            kids.append(kid)
            c = (c + kid[3] + 3) & ~3
        return key, (value.decode("utf-16-le").rstrip("\0") if ty == 1 else value), kids, ln

    root = node(0)
    fixed = struct.unpack_from("<13I", root[1])
    strings = {}
    for key, _, kids, _ in root[2]:
        if key == "StringFileInfo":
            for table, _, ss, _ in kids[:1]:
                for k, v, _, _ in ss:
                    strings[k] = v
    return fixed, strings


def gen_version(dst):
    """gen/version.c: the version resource for the native GetFileVersionInfoA/VerQueryValueA"""
    fixed, strings = version_info(EXE)
    lit = gen_parser_psp.literal
    out = [
        f"// generated by tools/mwccarm/native_build.py from mwccarm.exe (b{BUILD}): do not edit",
        "// The exe's version resource, for the native VerQueryValueA (src/native/win32_posix.c).",
        "",
        "typedef struct NativeVersionString {",
        "    const char* key;",
        "    const char* value;",
        "} NativeVersionString;",
        "",
        f"const unsigned int native_version_fixed[13] = {{{', '.join(f'0x{x:X}' for x in fixed)}}};",
        f"const unsigned int native_version_string_count = {len(strings)};",
        "const NativeVersionString native_version_strings[] = {",
    ]
    for k, v in strings.items():
        out.append(f"    {{{lit(k.encode('latin-1'))}, {lit(v.encode('latin-1', 'replace'))}}},")
    out.append("};")
    open(dst, "w").write("\n".join(out) + "\n")


def defined_names(objs):
    p = subprocess.run(["nm", "-g", "--defined-only", *objs], capture_output=True, text=True)
    pfx = "_" if DARWIN else ""
    return {f[2][len(pfx) :] for f in (l.split() for l in p.stdout.splitlines()) if len(f) == 3}


def generate(gdir, undefined, by_va, va_of, defined):
    """gen/parser_tables.c, gen/strings.c and gen/glue.c for the undefined names"""
    os.makedirs(gdir, exist_ok=True)
    g = gen_parser_psp.Gen(
        exe=EXE,
        syms=by_va,
        roots=[(PARSER_TOOL, va_of[PARSER_TOOL])],
        dst=os.path.join(gdir, "parser_tables.c"),
        prefix=PREFIX,
        panel_stride=16,
        native_fields=True,
    )
    with contextlib.redirect_stdout(io.StringIO()) as log:
        g.run()
    print(log.getvalue().splitlines()[0])
    with contextlib.redirect_stdout(io.StringIO()) as log:
        gen_native_strings.main(exe=EXE, dst=os.path.join(gdir, "strings.c"))
    print(log.getvalue().strip())
    ptext = open(os.path.join(gdir, "parser_tables.c")).read()
    pdefined = set(re.findall(r'__asm__\(SYM\("(\w+)"\)\) =', ptext))
    prefs = set(re.findall(r'__asm__\(SYM\("(\w+)"\)\);', ptext))

    pe = PE(EXE)
    relocs = sorted(pe.relocations())
    sections = [(n, pe.base + s, pe.base + s + vs) for n, s, vs, _, _ in pe.sections]

    def section(va):
        return next((n for n, lo, hi in sections if lo <= va < hi), None)

    labels = sorted(set(by_va))

    def extent(va):
        """bytes up to the next named address (at most 64 KB)"""
        i = next((k for k, a in enumerate(labels) if a > va), None)
        return min((labels[i] - va) if i is not None else 16, 0x10000)

    name = "mwccarm (native)"
    lines = [
        f"// generated by tools/mwccarm/native_build.py from mwccarm.exe (b{BUILD}): do not edit",
        "",
        "extern long write(int fd, const void* buf, unsigned long n);",
        "static unsigned long len(const char* s) { unsigned long n = 0; while (s[n]) n++; return n; }",
        "static void unimplemented(const char* name) {",
        f'    write(2, "{name}: not implemented: ", {len(name + ": not implemented: ")});',
        "    write(2, name, len(name));",
        '    write(2, "\\n", 1);',
        "    __builtin_abort();",
        "}",
        "",
    ]

    def stub(n, why):
        # a C++ unit's reference is mangled: bind the stub to it with an asm label
        cid = re.sub(r"\W", "_", n)
        label = f' __asm__("{"_" if DARWIN else ""}{n}")' if cid != n or n.startswith("_Z") else ""
        lines.append(f"void {cid}(void){label};")
        lines.append(f'void {cid}(void) {{ unimplemented("{n} ({why})"); }}')

    def storage(n, size, init=b""):
        init = init.rstrip(b"\0")
        body = f" = {{{', '.join(str(c) for c in init)}}}" if init else ""
        # pointers grow natively: room for twice the original's bytes
        lines.append(f"__attribute__((aligned(16))) unsigned char {n}[{max(size * 2, 64)}]{body};")

    def data(n, va):
        size = extent(va)
        if section(va) in (".bss", None):
            storage(n, size)
            return
        first = min((r for r in relocs if va <= r < va + size), default=va + size) - va
        if first < size:
            lines.append(f"// {n} (0x{va:08X}): its {first} bytes before the first pointer")
        storage(n, size, pe.read(va, first) if first else b"")

    kinds = collections.Counter()
    names_at = collections.defaultdict(set)
    for name, va in va_of.items():
        if "/" not in name and "$" not in name:
            names_at[va].add(name)
    ldflags = []
    aliases = psp_aliases()
    for n in sorted(set(undefined) | prefs):
        if n in pdefined or n in defined or n.startswith(("native_strings", "native_string_count", "native_version")):
            continue
        # only a bare func_XXXXXXXX is a PSP address; b137_func_ and arm_func_ names are b137's
        m = re.match(r"func_([0-9A-F]{8})$", n)
        target = sorted(t for t in aliases.get(int(m.group(1), 16), ()) if t in defined) if m else []
        if target:
            ldflags.append(alias_flag(n, target[0]))
            kinds["alias"] += 1
            continue
        # arm_ names are unnamed b137 addresses; b137_ names are addresses the source names so
        m = re.match(rf"(?:{PREFIX}|b137_)(func|data)_([0-9A-F]{{8}})$", n)
        if n.startswith("_Z") or (m and BUILD != 137 and n.startswith("b137_")):
            # another build: a b137 address is at the address gen_config.py moved it to, if any
            m = None
        va = int(m.group(2), 16) if m else va_of.get(n)
        same = sorted(d for d in names_at.get(va, ()) if d in defined and d != n) if va is not None else []
        if same and n not in NOOP_STUBS:
            # a b137_func_XXXXXXXX or b137_data_XXXXXXXX name for code or data another unit
            # defines under its own name
            ldflags.append(alias_flag(n, same[0]))
            kinds["alias"] += 1
            continue
        off = copts_offset(n, va, va_of)
        if not DARWIN and off is not None and "copts" in defined:
            ldflags.append(f"-Wl,--defsym={n}=copts+{off}")
            kinds["copts field"] += 1
            continue
        if n in FOREIGN_DATA:
            storage(n, 0x800)
            kinds["foreign data"] += 1
        elif va is None and re.search(r"(^|_)data_[0-9A-F]{8}$", n):
            # a PSP 3.0.1 global the shared code keeps that b137 has no address for: zeroed storage
            storage(n, 0x100)
            kinds["unplaced data"] += 1
        elif va is None:
            stub(n, "no source, no address")
            kinds["no address"] += 1
        elif n in NOOP_STUBS:
            lines.append(f"long {n}(void) {{ return 0; }} // 0x{va:08X}: no source yet")
            kinds["no-op"] += 1
        elif section(va) == ".text":
            stub(n, f"0x{va:08X}, no source")
            kinds["code"] += 1
        else:
            data(n, va)
            kinds["data"] += 1
    open(os.path.join(gdir, "glue.c"), "w").write("\n".join(lines) + "\n")
    print("glue: " + ", ".join(f"{v} {k}" for k, v in sorted(kinds.items())))
    open(os.path.join(gdir, "ldflags.txt"), "w").write("\n".join(ldflags) + "\n")
    gen_version(os.path.join(gdir, "version.c"))
    return [os.path.join(gdir, f) for f in ("parser_tables.c", "strings.c", "version.c", "glue.c")]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=int, default=137, choices=(137, *builds.NEIGHBOURS))
    ap.add_argument("-j", type=int, default=2)
    ap.add_argument("--arch", default="arm64" if os.uname().machine in ("arm64", "aarch64") else "x86_64")
    ap.add_argument("--only", help="recompile only units whose path contains this (the rest are reused)")
    ap.add_argument("-o", "--output")
    ap.add_argument("--asan", action="store_true", help="AddressSanitizer and UBSan build (<arch>-asan)")
    ap.add_argument("--compiler", action="store_true", help="link the compiler proper too (compiler_units)")
    # b137's own preprocessor is the only one now; the option is kept for old scripts
    ap.add_argument("--b137-prep", action="store_true", help=argparse.SUPPRESS)
    a = ap.parse_args()
    set_build(a.build)
    if a.compiler:
        UNITS.extend(compiler_units())
    if a.asan:
        FLAGS.extend(SANITIZE)
    if not os.path.exists(EXE):
        get = "b137/get_orig.py" if BUILD == 137 else f"builds/get_orig.py {BUILD}"
        sys.exit(f"{EXE} is missing: run tools/mwccarm/{get}")
    out = out_dir(a.arch)
    os.makedirs(os.path.join(out, "obj"), exist_ok=True)
    todo = [u for u in UNITS if not a.only or a.only in u]
    bad = []
    with ThreadPoolExecutor(a.j) as ex:
        for src, good, errs in ex.map(lambda u: compile_unit(u, a.arch), todo):
            if not good:
                bad.append(src)
                for f, line, msg in errs[:5]:
                    print(f"{f}:{line}: {msg}")
    print(f"{len(todo) - len(bad)}/{len(todo)} units compile")
    if bad:
        sys.exit(1)
    objs = [obj_path(u, a.arch) for u in UNITS]
    exe = os.path.join(out, "mwccarm")
    p = subprocess.run(
        ["clang", *arch_flags(a.arch), *(SANITIZE[:1] if a.asan else []), "-o", exe, *objs, *link_flags(a.arch)],
        capture_output=True,
        text=True,
    )
    und = undefined_symbols(p.stderr)
    open(os.path.join(out, "undefined.txt"), "w").write(
        "".join(f"{n} {' '.join(sorted(v))}\n" for n, v in sorted(und.items()))
    )
    print(f"{len(und)} undefined -> {os.path.join(out, 'undefined.txt')}")
    by_va, va_of = load_map()
    gobjs = []
    for src in generate(os.path.join(out, "gen"), set(und), by_va, va_of, defined_names(objs)):
        o = src[:-2] + ".o"
        p = subprocess.run(
            ["clang", "-c", *arch_flags(a.arch), *FLAGS, "-Iinclude", src, "-o", o],
            cwd=REPO,
            capture_output=True,
            text=True,
        )
        if p.returncode:
            sys.exit(f"{src}:\n{p.stderr[-3000:]}")
        gobjs.append(o)
    p = subprocess.run(
        [
            "clang",
            *arch_flags(a.arch),
            *(SANITIZE[:1] if a.asan else []),
            "-o",
            exe,
            *objs,
            *gobjs,
            *open(os.path.join(out, "gen", "ldflags.txt")).read().split(),
            *link_flags(a.arch),
        ],
        capture_output=True,
        text=True,
    )
    if p.returncode or "error" in p.stderr:
        print(p.stderr[-3000:])
        sys.exit(f"link failed (rc={p.returncode})")
    if a.output:
        os.makedirs(os.path.dirname(os.path.abspath(a.output)), exist_ok=True)
        shutil.copy(exe, a.output)
        exe = a.output
    print(exe)


if __name__ == "__main__":
    main()
