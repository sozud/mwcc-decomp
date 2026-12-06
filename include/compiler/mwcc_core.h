#ifndef COMPILER_MWCC_CORE_H
#define COMPILER_MWCC_CORE_H

// ---- The version axis ----
//
// One codebase, built as many compilers. A version guard tests the build through the macros
// below, and only through them: tools/check_guards.py (run in CI) rejects a bare comparison of
// MWCC_VER or MWCC_OLD, and the build inputs and retired names at the end of this file, anywhere
// else.
//
// Two lines of builds, by their PE timestamps:
//
// The 3.0.1 line (linker 3.00 with CodeWarrior 8.3 through b95, 3.02 with 9.2 from b103). PS2 and
// PSP share one build counter: b205 and b210 were built the same day for both, and PSP b201 falls
// between PS2 b198 and b205. MWCC_VER is the build number, 0 in an old-line build:
//     PS2  b44 b51 b87 b95 b103 b119 b145 b151 b198 b205 b210
//     PSP  b180 b192 b201 b205 b210 b219
//   V301_SINCE(n)    a 3.0.1 build numbered n or later
//   V301_BEFORE(n)   a 3.0.1 build numbered before n (never an old-line build)
//   V301_IS(n)       3.0.1 build n
//   PS2_SINCE(n), PS2_BEFORE(n), PSP_SINCE(n), PSP_BEFORE(n): the same for one target only
// n is the first build a range leaves out: what older guards wrote `<= 119` is BEFORE(120).
// The ARM compilers (mwccarm, Nintendo DS) continue this line: their builds sit above every PS2
// and PSP build, at ARM_VER_BASE + their own build number (b137, Pokemon HeartGold/SoulSilver: 1137),
// so V301_SINCE(n) takes them into the 3.0.1 code they keep (an ARM build compiles the 3.0.1 PSP
// tree, as PSP b219 does), while PS2_* and PSP_* leave them out:
//     ARM  b114 b126 b131 b136 b137 b138 b139 (1114 .. 1139; b137 is the base, the others are deltas on it:
//          tools/mwccarm/builds)
//   ARM_SINCE(n), ARM_BEFORE(n): an ARM build numbered n (its own number: 137) or later, before n
// The target on this line: MWCC_PS2 (mwccps2, R5900), MWCC_PSP (mwccpsp, Allegrex) and MWCC_ARM
// (mwccarm, ARM9). Code that ARM changes tests MWCC_ARM (ARM_SINCE(n) once two ARM builds differ).
// Underneath, a build passes MWCCPSP for a unit of the 3.0.1 MIPS tree (an ARM build too) and
// MWCCPS2 for its PS2 form; an old-line build passes them too, for the units it copied from that
// tree (its MIPS back end: MWCCPS2 && MWCC_OLD), which MWCC_PS2 and MWCC_PSP leave out. Code
// that is PS2- or PSP-only whatever the build (an R5900 instruction, a PS2 pragma) tests the
// target alone.
//
// The old line (linker 2.50, CodeWarrior Pro 6; Pro 5.3 for 2.3): mwccps2 2.3.3 to 3.0 b52, placed
// by the code itself, not the version strings (b69 reports 3.0.3). MWCC_OLD is the build's date
// as YYYYMMDD, 0 in a 3.0.1 build, so a build joins the line at its date:
#define OLD_233 20000921 // 2.3.3 (Yu-Gi-Oh! Duelists of the Roses): b69's code, older
#define OLD_24 20001213 // 2.4 (side branch)
#define OLD_011126 20011123 // 3.0 011126 (Persona 3 FES's game code): b69's code, older
#define OLD_020123 20020123 // 3.0.1 020123: 011126's code with b69's driver back
#define OLD_B69 20020716 // 3.0.3 b69 (Silent Hill 3): GameCube 2.x front end, MIPS back end
#define OLD_B22 20020926 // 3.0 b22-020926
#define OLD_B38 20030307 // 3.0 b38
#define OLD_B50 20030527 // 3.0 b50
#define OLD_B52 20030722 // 3.0 b52 (Monster Hunter)
//   OLD_SINCE(x), OLD_BEFORE(x), OLD_IS(x): an old-line build from date x on, before x, of date x
//   MWCC_OLD_LATE    b52's code: b69's plus 3.0.1's MPCode and IRO optimizer (GameCube 3.0a3's
//                    phases minus eight), C99 designated initializers, GCC statement expressions
//                    and some 3.0.1 front end (`MWCCPSP || MWCC_OLD_LATE`). Every old-line build
//                    from OLD_LATE_FIRST on has it: an older build that shares b52's paths (b50,
//                    b38) lowers OLD_LATE_FIRST to its own date, and its own differences test
//                    OLD_IS or OLD_BEFORE, without touching any MWCC_OLD_LATE guard
//   MWCC_OLD_EARLY   the old line before that: b69's code and the builds older than b69
//   MWCC_OLD_011126_LINE  011126's differences from b69, which 020123 keeps
#define OLD_LATE_FIRST OLD_B52

// The build inputs: an old-line build passes -DMWCCPS2_B69=1 and its own -DMWCCPS2_B<x>=1
// (tools/mwccps2/<x>); a 3.0.1 PS2 build -DMWCCPS2=1 -DMWCCPS2_BUILD=<n>, a PSP build
// -DMWCCPSP_BUILD=<n> (none for b219), an ARM build -DMWCCPSP=1 -DMWCCARM=1 -DMWCCARM_BUILD=<n>
// (137 when absent).
#if defined(MWCCPS2_B52) && MWCCPS2_B52
#define MWCC_OLD OLD_B52
#elif defined(MWCCPS2_B233) && MWCCPS2_B233
#define MWCC_OLD OLD_233
#elif defined(MWCCPS2_B011126) && MWCCPS2_B011126
#define MWCC_OLD OLD_011126
#elif defined(MWCCPS2_B020123) && MWCCPS2_B020123
#define MWCC_OLD OLD_020123
#elif defined(MWCCPS2_B69) && MWCCPS2_B69
#define MWCC_OLD OLD_B69
#else
#define MWCC_OLD 0
#endif

#if defined(MWCCARM) && MWCCARM
#define MWCC_ARM 1
#else
#define MWCC_ARM 0
#endif
#define ARM_VER_BASE 1000

#if MWCC_OLD
#define MWCC_VER 0
#elif MWCC_ARM && defined(MWCCARM_BUILD)
#define MWCC_VER (ARM_VER_BASE + MWCCARM_BUILD)
#elif MWCC_ARM
#define MWCC_VER (ARM_VER_BASE + 137)
#elif defined(MWCCPS2_BUILD)
#define MWCC_VER MWCCPS2_BUILD
#elif defined(MWCCPS2) && MWCCPS2
#define MWCC_VER 210
#elif defined(MWCCPSP_BUILD)
#define MWCC_VER MWCCPSP_BUILD
#else
#define MWCC_VER 219
#endif

#if !MWCC_OLD && defined(MWCCPS2) && MWCCPS2
#define MWCC_PS2 1
#else
#define MWCC_PS2 0
#endif
#if !MWCC_OLD && defined(MWCCPSP) && MWCCPSP && !MWCC_PS2 && !MWCC_ARM
#define MWCC_PSP 1
#else
#define MWCC_PSP 0
#endif

// An old-line native build runs the 3.0.1 back end it copied on b145's data (tools/mwccps2/
// native_core.py passes -DMWCC_OLD_BE145=1 for those units); its exact build has b69's
#ifndef MWCC_OLD_BE145
#define MWCC_OLD_BE145 0
#endif

#define V301_SINCE(n) (MWCC_VER >= (n))
#define V301_BEFORE(n) (MWCC_VER && MWCC_VER < (n))
#define V301_IS(n) (MWCC_VER == (n))
#define PS2_SINCE(n) (MWCC_PS2 && V301_SINCE(n))
#define PS2_BEFORE(n) (MWCC_PS2 && V301_BEFORE(n))
#define PSP_SINCE(n) (MWCC_PSP && V301_SINCE(n))
#define PSP_BEFORE(n) (MWCC_PSP && V301_BEFORE(n))
#define ARM_SINCE(n) (MWCC_ARM && V301_SINCE(ARM_VER_BASE + (n)))
#define ARM_BEFORE(n) (MWCC_ARM && V301_BEFORE(ARM_VER_BASE + (n)))

// The code PSP builds share with PS2 b210: first written for the PS2 compiler, and byte-identical in
// every PSP build from PSP_SHARED_FIRST on (192, 201, 205, 210, 219). MWCCPS2 takes in the old
// line's copied back end too. A PSP build older than 192 that has it (b180) lowers
// PSP_SHARED_FIRST, without touching any MWCC_PS2_SHARED guard. An ARM build compiles the PSP tree
// and keeps this code too.
#define PSP_SHARED_FIRST 192
#define MWCC_PS2_SHARED (MWCCPS2 || PSP_SINCE(PSP_SHARED_FIRST) || MWCC_ARM)

#define OLD_SINCE(x) (MWCC_OLD >= (x))
#define OLD_BEFORE(x) (MWCC_OLD && MWCC_OLD < (x))
#define OLD_IS(x) (MWCC_OLD == (x))
// (0 or 1, so C code can test them too)
#if OLD_SINCE(OLD_LATE_FIRST)
#define MWCC_OLD_LATE 1
#else
#define MWCC_OLD_LATE 0
#endif
#if OLD_BEFORE(OLD_LATE_FIRST)
#define MWCC_OLD_EARLY 1
#else
#define MWCC_OLD_EARLY 0
#endif
#if OLD_SINCE(OLD_011126) && OLD_BEFORE(OLD_B69)
#define MWCC_OLD_011126_LINE 1
#else
#define MWCC_OLD_011126_LINE 0
#endif

// b210/b198 code (MWCCPS2) that calls b210 functions no source has yet: the
// CodeWarrior build (tools/exact) compiles it, as the originals' code, while a
// native build (MWCCPSP_NATIVE), which could not run the missing callees, compiles 3.0.1 b219's
// code there instead (the guard's #else). Each use goes once its callees exist.
#if defined(MWCCPS2) && MWCCPS2 && !(defined(MWCCPSP_NATIVE) && MWCCPSP_NATIVE)
#define MWCCPS2_B210_PARTIAL 1
#else
#define MWCCPS2_B210_PARTIAL 0
#endif

// ---- Retired names ----
// Defined on the new axis for branches written before it, until they merge: tools/check_guards.py
// rejects every use. MWCC_CORE keeps its order (2.3.3 < 011126 < 020123 < b69 < b52), as dates.
#define MWCC_CORE MWCC_OLD
#define MWCC_CORE_B233 OLD_233
#define MWCC_CORE_B011126 OLD_011126
#define MWCC_CORE_B020123 OLD_020123
#define MWCC_CORE_B69 OLD_B69
#define MWCC_CORE_B52 OLD_B52
#define MWCC_CORE_011126_LINE MWCC_OLD_011126_LINE
#define MWCCPS2_B87 PS2_BEFORE(95)
#define MWCCPS2_B103 (PS2_SINCE(103) && PS2_BEFORE(119))
#define MWCCPSP_B210 PSP_BEFORE(219)
#define MWCCPSP_B205 PSP_BEFORE(210)
#define MWCCPSP_B201 PSP_BEFORE(205)
#define MWCCPSP_B192 PSP_BEFORE(201)

#endif
