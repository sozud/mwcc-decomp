#include "compiler/mwcc_core.h"
#if MWCC_OLD
#ifndef COMPILER_CPARSER_H
#define COMPILER_CPARSER_H

#include "compiler/common.h"
#include "compiler/enode.h"
#include "compiler/tokens.h"
#include "driver/CWPlugins.h"
#include "driver/oslib.h"
#include <setjmp.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)
enum {
    AlignMode0_Mac68k,
    AlignMode1_Mac68k4byte,
    AlignMode2_PPC,
    AlignMode3_1Byte,
    AlignMode4_2Byte,
    AlignMode5_4Byte,
    AlignMode6_8Byte,
    AlignMode7_16Byte,
    AlignMode8_Packed
};
enum {
    CPU_PPC401,
    CPU_PPC403,
    CPU_PPC505,
    CPU_PPC509,
    CPU_PPC555,
    CPU_PPC601,
    CPU_PPC602,
    CPU_PPC603,
    CPU_PPC603e,
    CPU_PPC604,
    CPU_PPC604e,
    CPU_PPC740,
    CPU_PPC750,
    CPU_PPC801,
    CPU_PPC821,
    CPU_PPC823,
    CPU_PPC850,
    CPU_PPC860,
    CPU_PPC8240,
    CPU_PPC8260,
    CPU_Generic,
    CPU_PPC7400,
    CPU_PPCGEKKO,
    CPU_PPCELF,
    CPU_PPC7450,
    CPU_PPC556,
    CPU_PPC565
};

/* The MIPS back end (src/psp/backend, from the 3.0.1 tree) reads b210-only
   fields through these; b69, like b145, has none of them (no
   late_conditional_move, debug_1..5, int_multiply_add, mwabi_bitfields). */
#define COPTS_B210_FIELDS 0
#define COPTS_LATE_CONDITIONAL_MOVE conditional_move
#define COPTS_FIELD(f, absent) (absent)
#define COPTS_B210_OPTION(name, f)
#define COPTS_B210_SET(f, v) ((void)0)
#define COPTS_B151_FIELDS 0
#define COPTS_B151_OPTION(name, f)
#define COPTS_B151_SET(f, v) ((void)0)
#define COPTS_B95_FIELDS 1 // (b87's missing fields, MWCCPS2_B87: never these builds)
#define COPTS_B95_OPTION(name, f) name, OPT_OFFSET(f),
#define COPTS_B95(stmt) stmt

#if OLD_IS(OLD_233)
/* mwccps2 2.3.3's copts (0x557BA0): 0xD2 bytes (initialize_compiler_options
   0x41FC80 clears 0xD2). Every field marked #pragma sits at the offset the
   compileroptions table gives (tools/mwccps2/re/b233/pragmas.txt; checked by
   b233/re/pragma_check.py). Unmarked head fields keep b69's order (the MIPS
   options, unverified). The fields after cursegmentname are named by the
   shared code but have no place in 2.3.3's copts (b69 or later additions);
   they lie beyond 0xD2 (placement ours alone: never bind them to the
   original's image). */
struct CompilerLinkerOptions {
    UInt8 littleendian; // 0x000 NOPRAGMA little_endian
    UInt8 mips_option01; // 0x001
    SInt16 mips_flags02; // 0x002
    SInt16 mips_option04; // 0x004
    SInt16 mips_option39; // 0x006 (CodeGen's processor setup 0x436430: word 3)
    char fp_library; // 0x008 #pragma fp_library
    UInt8 mips_option07; // 0x009
    UInt8 mips_option08; // 0x00a
    UInt8 unknown09[1]; // 0x00b
    SInt16 mips_option0A; // 0x00c
    SInt16 mips_isa; // 0x00e
    UInt8 unknown0E[1]; // 0x010
    UInt8 mips_option0F; // 0x011
    UInt8 mips_option10; // 0x012
    UInt8 mips_option11; // 0x013
    UInt8 inline_intrinsics; // 0x014 #pragma inline_intrinsics
    unsigned char debuglisting; // 0x015 #pragma debug_listing
    UInt8 interrupt; // 0x016 #pragma interrupt
    UInt8 mips_long64; // 0x017
    UInt8 mips_option16; // 0x018
    UInt8 mips_option17; // 0x019
    char cats; // 0x01a #pragma cats
    UInt8 mips_option19; // 0x01b
    UInt8 mips_option1A; // 0x01c
    UInt8 warn_inlineasm; // 0x01d #pragma warn_inlineasm
    UInt8 mips_option41; // 0x01e (R5900 case 0x4363A0; CParser_ParseAttribute's "TI")
    UInt8 conditional_move; // 0x01f #pragma conditional_move
    UInt8 gencvtcheck; // 0x020 #pragma gencvtcheck
    UInt8 far_call; // 0x021 #pragma far_call
    UInt8 prefetch; // 0x022 #pragma prefetch
    UInt8 trunc; // 0x023 #pragma trunc
    UInt8 sqrt; // 0x024 #pragma sqrt
    UInt8 floatsp32; // 0x025 #pragma floatsp32
    UInt8 mips_option25; // 0x026
    UInt8 mips_option26; // 0x027
    UInt8 no_branch_likely; // 0x028
    UInt8 no_load_delay_nops; // 0x029
    UInt8 mips_option2F; // 0x02a
    UInt8 mips_option30; // 0x02b
    UInt8 mips_option31; // 0x02c
    UInt8 nofpregforblkmv; // 0x02d #pragma nofpregforblkmv
    UInt8 mips_option33; // 0x02e
    UInt8 schedule; // 0x02f #pragma schedule
    UInt8 tailcall; // 0x030 #pragma tailcall
    UInt8 unknown36[1]; // 0x031
    UInt8 divbyzerocheck; // 0x032 #pragma divbyzerocheck
    UInt8 nomacro; // 0x033 #pragma nomacro
    union {
        UInt8 alignlabel; // 0x034 #pragma alignlabel
        UInt8 mips_option3A; // set by CodeGen's setup (0x4365F0); gates p2alignl (0x4957D0)
    };
    UInt8 padloop; // 0x035 #pragma padloop
    UInt8 dividefix; // 0x036 #pragma dividefix
    UInt8 usefloatacc; // 0x037 #pragma usefloatacc
    UInt8 uclcregister; // 0x038 #pragma uclcregister
    union {
        UInt8 rsqrt; // 0x039 #pragma rsqrt
        UInt8 mips_option23; // the opcode table builder 0x48A600 tests it; set for ISA >= 4
    };
    Boolean asmsemicolcomment; // 0x03a #pragma asmsemicolcomment
    Boolean asmpoundcomment; // 0x03b #pragma asmpoundcomment
    UInt8 x86_3dnow; // 0x03c #pragma 3dnow / k63d
    UInt8 unknown3D_b233; // 0x03d
    StringPtr oldprefixname; // 0x03e
    SInt16 inlinelevel; // 0x042
    UInt8 cplusplus; // 0x044 #pragma cplusplus
    UInt8 ecplusplus; // 0x045 #pragma ecplusplus
    UInt8 objective_c; // 0x046
    SInt8 objc_strict; // 0x047
    char ARMconform; // 0x048 #pragma ARM_conform
    char ARMscoping;
    Boolean checkprotos;
    char trigraphs;
    UInt8 onlystdkeywords;
    UInt8 enumsalwaysint;
    UInt8 ANSIstrict;
    UInt8 mpwc_relax;
    UInt8 mpwc_newline;
    Boolean ignore_oldstyle;
    Boolean cpp_extensions;
    UInt8 pointercast_lvalue;
    char RTTI;
    UInt8 delete_exception; // 0x055 #pragma delete_exception
    Boolean test_dummy;
    Boolean oldalignment; // 0x057 #pragma oldalignment
    UInt8 unsigned_char;
    char multibyteaware;
    UInt8 auto_inline;
    UInt8 defer_codegen;
    UInt8 direct_to_som;
    UInt8 som_env_check;
    UInt8 som_call_optimize;
    UInt8 booltruefalse;
    Boolean old_enum_mangler;
    UInt8 longlong;
    UInt8 longlong_enums;
    Boolean no_tfuncinline; // 0x063 #pragma no_tfuncinline
    UInt8 always_vdispatch;
    char flat_include; // 0x065 #pragma flat_include
    char syspath_once;
    char always_import;
    UInt8 simple_class_byval;
    char wchar_type;
    UInt8 vbase_ctor_offset;
    char vbase_abi_v2;
    char def_inherited;
    UInt8 template_patch;
    UInt8 template_friends;
    Boolean faster_pch_gen;
    UInt8 array_new_delete;
    UInt8 dollar_identifiers;
    Boolean def_inline_tfuncs;
    UInt8 arg_dep_lookup;
    char simple_prepdump;
    char line_prepdump;
    UInt8 fullpath_prepdump;
    Boolean old_mtemplparser;
    UInt8 suppress_init_code;
    Boolean reverse_bitfields;
    UInt8 c9x;
    Boolean float_constants;
    Boolean no_static_dtors;
    Boolean longlong_prepeval;
    UInt8 const_strings;
    Boolean dumpir;
    UInt8 experimental;
    UInt8 gcc_extensions;
    Boolean stdc_fp_contract;
    Boolean stdc_fenv_access;
    Boolean stdc_cx_limitedr; // 0x084 #pragma stdc_cx_limitedr
    Boolean microsoft_EH; // 0x085 #pragma microsoft_exceptions
    char warningerrors; // 0x086 #pragma warning_errors
    char pedantic;
    UInt8 checkprecompflags;
    Boolean warn_illpragma; // 0x089 #pragma warn_illpragma
    UInt8 warn_emptydecl;
    Boolean warn_possunwant;
    char warn_unusedvar;
    char warn_unusedarg;
    UInt8 warn_extracomma;
    Boolean warn_hidevirtual;
    char warn_largeargs;
    Boolean warn_implicitconv;
    UInt8 warn_notinlined;
    SInt8 warn_structclass;
    Boolean warn_padding;
    Boolean warn_no_side_effect;
    Boolean warn_resultnotused; // 0x096 #pragma warn_resultnotused
    signed char structalignment;
    UInt8 alignarraymembers; // 0x098 #pragma align_array_members
    SInt8 dont_reuse_strings;
    UInt8 poolstrings;
    UInt8 explicit_zero_data;
    UInt8 readonly_strings;
    UInt8 exceptions; // 0x09d #pragma exceptions
    Boolean dddummy;
    UInt8 dontinline; // 0x09f #pragma dont_inline
    UInt8 alwaysinline;
    char peephole;
    Boolean globaloptimizer;
    UInt8 sideeffects; // 0x0a3 #pragma side_effects
    char profile; // 0x0a4 #pragma profile
    UInt8 cfm_internal; // 0x0a5 #pragma internal
    UInt8 cfm_import;
    UInt8 cfm_export;
    UInt8 cfm_lib_export; // 0x0a8 #pragma lib_export
    char nosyminline; // 0x0a9 #pragma nosyminline
    char force_active;
    Boolean has8bytebitfields; // 0x0ab #pragma has8bytebitfields
    SInt8 optimizationlevel;
    UInt8 optimizesize; // 0x0ad #pragma optimize_for_size
    UInt8 optimizewithasm; // 0x0ae (or crippled)
    UInt8 commonsubs; // 0x0af #pragma opt_common_subs
    UInt8 loopinvariants;
    UInt8 propagation;
    UInt8 deadstore;
    UInt8 strengthreduction;
    UInt8 strengthreductionstrict;
    UInt8 deadcode;
    UInt8 lifetimes; // 0x0b6 #pragma opt_lifetimes
    UInt8 logopts;
    UInt8 unrolling; // 0x0b8 #pragma opt_unroll_loops
    Boolean vectorizeloops; // 0x0b9 #pragma opt_vectorize_loops
    UInt8 multiplepasses;
    signed char unrollfactor;
    SInt8 unrollinstrfactor;
    UInt8 filesyminfo; // 0x0bd #pragma sym
    UInt8 unknownfd;
    char dwarf_siblings;
    UInt8 dwarf_relocations;
    Boolean absolutepath;
    CWDataType appltype; // 0x0c2
    CWDataType headtype;
    CWDataType texttype;
    struct HashNameNode* cursegmentname; // 0x0ce; ends at 0x0d2
};
/* Not in 2.3.3's copts (beyond its 0xD2 bytes): a separate COptsT233
   (copts_tail, ours alone) read through COPTS_T, so that writing them does
   not land on what follows copts in 2.3.3's image (ctempl_instdepth 0x557C72,
   optsLinker, catchinfostruct; the source-only link binds copts there). */
typedef struct COptsT233 {
    SInt32 inlinemaxsize;
    SInt32 inlinemaxtotalsize;
    UInt8 inline_bottom_up;
    UInt8 old_argmatch;
    char optEH;
    Boolean optEH2;
    Boolean new_mangler;
    Boolean fullpath_file;
    Boolean no_ansi_lib_builtin;
    Boolean supress_warnings;
    UInt8 warn_ptr_int_conv;
    UInt8 warn_uninitializedvar;
    unsigned char block_assign;
    UInt8 crippled;
    UInt8 opt_pointer_analysis;
    UInt8 opt_pointer_analysis_mode;
    UInt8 fast_fptosi;
    UInt8 irocseglobaladdresses;
    UInt8 enable_vu0_registers;
    UInt8 fastmath;
    UInt8 vu0_register_number;
} COptsT233;
#else
struct CompilerLinkerOptions {
    UInt8 littleendian;
    // mwccps2 2.4.5 b69 (MIPS) head: the compileroptions table in b69
    // (tools/mwccps2/re/b69/pragmas.txt) fixes the #pragma fields; the other
    // names follow tools/mwccpsp's 3.0.1 layout shifted like b145 (unverified).
    UInt8 mips_option01; // 0x001
    SInt16 mips_flags02; // 0x002
    SInt16 mips_option04; // 0x004
    char fp_library; // 0x006 #pragma fp_library
    UInt8 mips_option07; // 0x007
    UInt8 mips_option08; // 0x008
    UInt8 unknown09[1]; // 0x009
    SInt16 mips_option0A; // 0x00a
    SInt16 mips_isa; // 0x00c
    UInt8 unknown0E[1]; // 0x00e
    UInt8 mips_option0F; // 0x00f
    UInt8 mips_option10; // 0x010
    UInt8 mips_option11; // 0x011
    UInt8 inline_intrinsics; // 0x012 #pragma inline_intrinsics
    unsigned char debuglisting; // 0x013 #pragma debug_listing
    UInt8 interrupt; // 0x014 #pragma interrupt
    UInt8 mips_long64; // 0x015
    UInt8 mips_option16; // 0x016
    UInt8 mips_option17; // 0x017
    char cats; // 0x018 #pragma cats
    UInt8 mips_option19; // 0x019
    UInt8 mips_option1A; // 0x01a
    UInt8 warn_inlineasm; // 0x01b #pragma warn_inlineasm
    UInt8 conditional_move; // 0x01c #pragma conditional_move
    UInt8 gencvtcheck; // 0x01d #pragma gencvtcheck
    UInt8 far_call; // 0x01e #pragma far_call
    UInt8 prefetch; // 0x01f #pragma prefetch
    UInt8 trunc; // 0x020 #pragma trunc
    UInt8 sqrt; // 0x021 #pragma sqrt
    UInt8 mips_option23; // 0x022
    UInt8 floatsp32; // 0x023 #pragma floatsp32
    UInt8 mips_option25; // 0x024
    UInt8 mips_option26; // 0x025
    UInt8 no_branch_likely; // 0x026
    UInt8 no_load_delay_nops; // 0x027
    UInt8 mips_option2F; // 0x028
    UInt8 mips_option30; // 0x029
    UInt8 mips_option31; // 0x02a
    UInt8 nofpregforblkmv; // 0x02b #pragma nofpregforblkmv
    UInt8 mips_option33; // 0x02c
    UInt8 schedule; // 0x02d #pragma schedule
    UInt8 tailcall; // 0x02e #pragma tailcall
    UInt8 unknown36[1]; // 0x02f
    UInt8 divbyzerocheck; // 0x030 #pragma divbyzerocheck
    UInt8 nomacro; // 0x031 #pragma nomacro
    UInt8 mips_option39; // 0x032
    UInt8 mips_option3A; // 0x033
    UInt8 dividefix; // 0x034 #pragma dividefix
    UInt8 usefloatacc; // 0x035 #pragma usefloatacc
    UInt8 padloop; // 0x036 #pragma padloop
    UInt8 mips_option41; // 0x037
    UInt8 fast_fptosi; // 0x038 #pragma fast_fptosi
    UInt8 irocseglobaladdresses; // 0x039 #pragma irocseglobaladdresses
    UInt8 enable_vu0_registers; // 0x03a #pragma enable_vu0_registers
    UInt8 fastmath; // 0x03b #pragma fastmath
    UInt8 vu0_register_number; // 0x03c NOPRAGMA entry
    UInt8 unknown3D[1]; // 0x03d
    Boolean asmsemicolcomment;
    Boolean asmpoundcomment;
    // b69: inline_bottom_up at 0x050, cplusplus at 0x051 (pragma table)
#if MWCC_OLD_LATE
    // extra bytes sit before it is unverified
    UInt8 unknown66[4];
#else
    UInt8 unknown66[2];
#endif
    StringPtr oldprefixname;
    SInt16 inlinelevel;
    SInt32 inlinemaxsize;
    SInt32 inlinemaxtotalsize;
    UInt8 inline_bottom_up;
#if MWCC_OLD_LATE
    UInt8 inline_bottom_up_once; // b52 0x053
#endif
    UInt8 cplusplus;
    UInt8 ecplusplus;
#if !MWCC_OLD_LATE
    char ARMconform;
#endif
    char ARMscoping;
    Boolean checkprotos;
    char trigraphs;
    UInt8 onlystdkeywords;
    UInt8 enumsalwaysint;
    UInt8 ANSIstrict;
    UInt8 mpwc_relax;
    UInt8 mpwc_newline;
    Boolean ignore_oldstyle;
    Boolean cpp_extensions;
    UInt8 pointercast_lvalue;
    char RTTI;
    UInt8 delete_exception;
    Boolean test_dummy;
    Boolean oldalignment;
    UInt8 unsigned_char;
    char multibyteaware;
    UInt8 auto_inline;
    UInt8 defer_codegen;
    UInt8 direct_to_som;
    UInt8 som_env_check;
    UInt8 som_call_optimize;
    UInt8 booltruefalse; // b52 0x06c: bool and _Bool
#if !MWCC_OLD_LATE
    Boolean old_enum_mangler;
#endif
    UInt8 longlong;
    UInt8 longlong_enums;
    Boolean no_tfuncinline;
    UInt8 always_vdispatch;
    char flat_include;
    char syspath_once;
    char always_import;
    UInt8 simple_class_byval;
    char wchar_type;
    UInt8 vbase_ctor_offset;
    char vbase_abi_v2;
    char def_inherited;
    UInt8 template_patch;
    UInt8 template_friends;
    Boolean faster_pch_gen;
    UInt8 array_new_delete;
    UInt8 dollar_identifiers;
    Boolean def_inline_tfuncs;
    UInt8 arg_dep_lookup;
    char simple_prepdump;
    char line_prepdump;
    UInt8 fullpath_prepdump;
#if MWCC_OLD_LATE
    UInt8 unknown83_b52; // b52 0x083: no pragma
#endif
    Boolean old_mtemplparser;
    UInt8 suppress_init_code;
    Boolean reverse_bitfields;
    UInt8 c9x;
    Boolean float_constants;
    Boolean no_static_dtors;
    Boolean longlong_prepeval;
    UInt8 const_strings;
    Boolean dumpir;
    UInt8 experimental;
#if MWCC_OLD_LATE
    UInt8 late_fixes; // b52 0x08e
#endif
    UInt8 gcc_extensions;
    Boolean stdc_fp_contract;
    Boolean stdc_fenv_access;
    Boolean stdc_cx_limitedr;
    UInt8 old_argmatch;
    char optEH;
    Boolean optEH2;
    Boolean new_mangler;
#if MWCC_OLD_LATE
    UInt8 parse_func_templ; // b52 0x097
    UInt8 parse_mfunc_templ;
    UInt8 old_depfunc_lookup;
    UInt8 show_error_filestack;
    UInt8 defer_defarg_parsing;
    UInt8 reg_class_allocs;
    UInt8 old_pragma_once;
    UInt8 new_calldeduction; // b52 0x09e
#endif
    Boolean fullpath_file;
#if MWCC_OLD_LATE
    UInt8 opt_classresults; // b52 0x0a0
    UInt8 ushort_wchar_t; // b52 0x0a1 (RECONF)
    UInt8 thread_safe_init; // b52 0x0a2
#endif
    Boolean microsoft_EH;
    // b52 0x0a4: no pragma (b69's stdc_libfuncname_redefined/no-ansi-lib-builtin
    // are gone from b52's table); the field is kept here, unverified
    Boolean no_ansi_lib_builtin;
    char warningerrors;
#if MWCC_OLD_LATE
    UInt8 access_errors; // b52 0x0a6
#endif
    char pedantic;
    UInt8 checkprecompflags;
    Boolean supress_warnings;
    Boolean warn_illpragma;
    UInt8 warn_emptydecl;
    Boolean warn_possunwant;
    char warn_unusedvar;
    char warn_unusedarg;
    UInt8 warn_extracomma;
    Boolean warn_hidevirtual;
    char warn_largeargs;
    Boolean warn_implicitconv;
#if MWCC_OLD_LATE
    UInt8 warn_impl_i2f_conv; // b52 0x0b3
    UInt8 warn_impl_f2i_conv;
    UInt8 warn_impl_s2u_conv;
#endif
    UInt8 warn_notinlined;
    SInt8 warn_structclass;
    Boolean warn_padding;
    Boolean warn_no_side_effect;
    Boolean warn_resultnotused;
    UInt8 warn_ptr_int_conv;
#if MWCC_OLD_LATE
    UInt8 warn_no_typename; // b52 0x0bc
    UInt8 warn_filenamecaps;
    UInt8 warn_filenamecaps_system;
    UInt8 warn_no_explicit_virtual;
    UInt8 warn_pch_portability; // b52 0x0c0
#endif
    UInt8 warn_uninitializedvar;
#if MWCC_OLD_LATE
    UInt8 warn_illunionmembers; // b52 0x0c2
    UInt8 warn_undefmacro;
#endif
    signed char structalignment;
    UInt8 alignarraymembers;
    SInt8 dont_reuse_strings;
    UInt8 poolstrings;
    UInt8 explicit_zero_data;
    UInt8 readonly_strings;
    UInt8 exceptions;
    Boolean dddummy;
    UInt8 dontinline;
    UInt8 alwaysinline;
    char peephole;
    Boolean globaloptimizer;
    UInt8 sideeffects;
    UInt8 cfm_internal;
    UInt8 cfm_import;
    UInt8 cfm_export;
    UInt8 cfm_lib_export;
    char nosyminline;
    char force_active;
    unsigned char block_assign;
    Boolean has8bytebitfields;
    SInt8 optimizationlevel;
    UInt8 optimizesize;
    UInt8 optimizewithasm;
    UInt8 crippled;
    UInt8 commonsubs;
    UInt8 loopinvariants;
    UInt8 propagation;
    UInt8 deadstore;
    UInt8 strengthreduction;
    UInt8 strengthreductionstrict;
    UInt8 deadcode;
#if !MWCC_OLD_LATE
    UInt8 lifetimes;
#endif
    UInt8 logopts;
#if MWCC_OLD_LATE
    UInt8 lifetimes; // b52 0x0e5
#endif
    UInt8 unrolling;
    Boolean vectorizeloops;
    UInt8 multiplepasses;
    UInt8 opt_pointer_analysis;
    UInt8 opt_pointer_analysis_mode;
    signed char unrollfactor;
    SInt8 unrollinstrfactor;
#if MWCC_OLD_LATE
    UInt8 unknownED_b52; // b52 0x0ed: no pragma
    // b52 0x0ee..0x120: the 3.0 optimizer switches (b69 has none), as in
    // tools/mwccpsp's 3.0.1 tree and in b52's pragma table order
    UInt8 opt_scalarize;
    UInt8 opt_prelinearize;
    UInt8 opt_treetransformation;
    UInt8 opt_arithtransformation;
    UInt8 opt_rebuildconditionals;
    UInt8 opt_rebuildlogicals;
    UInt8 opt_generateconditionalassignments;
    UInt8 opt_removeemptyloops;
    UInt8 opt_alwaysdumpopts;
    UInt8 opt_rotateloops;
    UInt8 opt_optimizenonregaccess;
    UInt8 opt_movepostops;
    UInt8 opt_findoptimalunrollfactor;
    UInt8 opt_findoptimalvectorunrollfactor;
    UInt8 opt_unrollpostloop;
    UInt8 opt_unrollvectorpostloop;
    UInt8 opt_createvectortemps;
    UInt8 opt_unpromotetypes;
    UInt8 opt_dumptypes;
    UInt8 opt_scalarizebitfields;
    UInt8 opt_propagatemultiplydivideassignments;
    UInt8 opt_moveinvariantsinaddressexpr;
    UInt8 opt_convertfpconsts;
    UInt8 opt_markcounterloops;
    UInt8 opt_markvariablecounterloops;
    UInt8 opt_pulloutconstants;
    UInt8 opt_defineargorder;
    UInt8 opt_useexpressioncostswhenlinearizingassignments;
    UInt8 opt_intelcompareoplinearizationhack;
    UInt8 opt_rearrangemultiplesubscripts;
    UInt8 opt_returnloopdepthinstatementvalue;
    UInt8 opt_marknonregtemps;
    UInt8 opt_addgotounrolledlooptest;
    UInt8 opt_addtogetherconstantpartsoftreeexpressions;
    UInt8 opt_propagateequivalentscalartypes;
    UInt8 opt_unpromoteenumtointconversions;
    UInt8 opt_unpromotemultipliestochartype;
    UInt8 opt_dospecialmultiplyunpromotion;
    UInt8 opt_docrossconversionofinductionreference;
    UInt8 opt_intrinsicfunctioncallscanhavesideeffects;
    UInt8 opt_collapselogicalselectionintobittest;
    UInt8 opt_collapselogicalselectionintobittest_uselonglong;
    UInt8 opt_reverseloops;
    UInt8 opt_foldconstants;
    UInt8 opt_optimizecontrolflow;
    UInt8 opt_serializeassignments;
    UInt8 opt_branchlessexpensivethandiv;
    UInt8 opt_repositioncode;
    UInt8 opt_decomposeaggregates;
    UInt8 opt_recomposeaggregates;
    UInt8 opt_scalarizeliveranges; // b52 0x120
#endif
    UInt8 filesyminfo;
#if MWCC_OLD_LATE
    UInt8 symstringtypes; // b52 0x122
#endif
    UInt8 unknownfd;
    char dwarf_siblings;
    UInt8 dwarf_relocations;
    Boolean absolutepath;
    CWDataType appltype;
    CWDataType headtype;
    CWDataType texttype;
    struct HashNameNode* cursegmentname;
#if MWCC_OLD_LATE
    // fields b52's pragma table no longer places: an unverified tail
    char ARMconform;
    Boolean old_enum_mangler;
#endif
};
#endif

/* b69's copts ends here: 0xEA bytes (initialize_compiler_options' memclrw,
   C_Compiler's copy at 0x43CB00). The fields below are named by the shared
   GC front end and the 3.0.1 back end but have no place in b69's copts, so
   they live in a separate COptsX (coptsx, ours alone) and are read through
   COPTS_X rather than aliasing whatever follows copts in b69's image. */
typedef struct COptsX {
    // GC (PowerPC) fields the shared front end still names
    SInt16 processor;
    SInt8 scheduling;
    UInt8 schedule_factor;
    char profile;
    Boolean traceback;
    char disable_registers;
    UInt8 fp_contract;
    UInt8 no_register_save_helpers;
    Boolean unroll_speculative;
    SInt16 unroll_instr_limit;
    SInt16 unroll_factor_limit;
    UInt8 altivec_model;
    UInt8 altivec_vrsave;
    UInt8 function_align;
    char force_cats;
    SInt32 sdata_threshold;
    int sdata2_threshold;
    UInt8 pool_data;
    UInt8 common;
    char use_fp;
    Boolean soft_float;
    UInt8 codegen_pic;
    UInt8 full_dwarf;
    char no_comment_records;
    SInt8 rel109_offset;
    struct ObjGenSection* textSection;
    struct ObjGenSection* dataSection;
    struct ObjGenSection* constSection;
    struct ObjGenSection* sdataSection;
    struct ObjGenSection* sconstSection;
    SInt32 sectionHeaderTableSize;
    struct SectionSymbolAttributes** sectionHeaderTable;
    struct InterruptList* interruptList;
    struct InterruptGenerationRecord* interruptOptions;
    UInt8 incompatible_return_small_structs;
    Boolean create_file_object;
    UInt8 incompatible_sfpe_double_params;
    UInt8 ibm_stackframe;
    UInt8 gen_isel;
    UInt8 gen_fsel;
    UInt8 gecko_float_typecons;
    UInt8 disable_vector_frame;
    UInt8 opt_bcc_lr_ctr;
    UInt8 use_lmw_stmw;
    char report_heap_info;
    UInt8 misaligned_mem_access;
    UInt8 switch_tables;
    UInt8 prepare_compress;
    char min_struct_alignment;
    UInt8 unsafe_global_reg_vars;
    UInt8 ignore_global_reg_vars;
    UInt32 bc_range;
    UInt8 gprfloatcopy;
    UInt8 objective_c;
    SInt8 objc_strict;
    // MIPS fields the 3.0.1 back end names that b69's pragma table does not
    // place (no pragma in b69: cse_hard_reg_*, cse_vector_type, volatileasm,
    // ushort_wchar_t); placement unverified
    UInt8 cse_hard_reg_gpr;
    UInt8 cse_hard_reg_fpr;
    UInt8 cse_hard_reg_special;
    UInt8 cse_hard_reg_vu0;
    UInt8 cse_vector_type;
    UInt8 function_align16;
    UInt8 mips_option3B;
    UInt8 mips_option3C;
    UInt8 mips_option3D;
    UInt8 mips_option43;
    UInt8 mips_option47;
    UInt8 volatileasm;
    UInt8 ushort_wchar_t;
    UInt8 mips_option132;
} COptsX;
#pragma pack(pop)

struct ParserTryBlock {
    struct ParserTryBlock* next;
    jmp_buf jmpbuf;
    NameSpace* cscope_current;
    struct TypeClass* cscope_currentclass;
    Object* cscope_currentfunc;
    TemplStack* ctempl_curinstance;
    struct TStreamElement* cerror_locktoken;
    Boolean cscope_is_member_func;
};

typedef struct CallbackAction {
    struct CallbackAction* next;
    Object* obj;
    struct TypeClass* tclass;
} CallbackAction;

extern FileOffsetInfo cparser_fileoffset;
extern struct TStreamElement symdecltoken;
extern ParserTryBlock* trychain;
extern TypeStruct ptmstruct;
extern TypeStruct catchinfostruct;
extern Boolean in_assembler;
extern Boolean illegalimplicitconversion;
extern Boolean in_func_arglist;
extern NameSpaceName* newp_fobj;
extern NameSpaceName* newa_fobj;
extern NameSpaceName* delp_fobj;
extern NameSpaceName* dela_fobj;
extern Object* newh_func;
extern Object* delh_func;
extern Object* copy_func;
extern Object* clear_func;
extern Object* Rgtid_func;
extern Object* Rdync_func;
extern Object* rt_ptmf_cast;
extern Object* rt_ptmf_cmpr;
extern Object* rt_ptmf_test;
extern Object* rt_ptmf_call;
extern Object* rt_ptmf_scall;
extern Object* rt_ptmf_call4;
extern Object* rt_ptmf_scall4;
extern Object* rt_ptmf_null;
extern Object* rt_builtin_next_arg;
extern Object* rt_som_new;
extern Object* rt_som_newcheck;
extern Object* rt_som_check;
extern Object* rt_som_glue1;
extern Object* rt_som_glue2;
extern Object* rt_som_glue3;
extern Object* carr_func;
extern Object* cnar_func;
extern Object* darr_func;
extern Object* dnar_func;
extern Object* dnar3_func;
extern Object* Xgreg_func;
extern Object* Xthrw_func;
extern Object* Xicth_func;
extern Object* Xecth_func;
extern Object* Xunex_func;
extern CompilerLinkerOptions copts;
#if OLD_IS(OLD_233)
extern COptsT233 copts_tail;
#define COPTS_T copts_tail
#else
#define COPTS_T copts
#endif
extern COptsX coptsx;
#define COPTS_X coptsx
// ushort_wchar_t: b52's copts has it (0x0a1, re/b52/pragmas.txt); b69's has not
#if MWCC_OLD_LATE
#define COPTS_WCHAR copts
#else
#define COPTS_WCHAR COPTS_X
#endif
extern GList name_mangle_list;
extern HashNameNode* no_name_node;
extern HashNameNode* temp_argument_name;
extern HashNameNode* this_name_node;
extern HashNameNode* self_name_node;
extern HashNameNode* vptr_name_node;
extern CallbackAction* callbackactions;
extern Boolean fatalerrors;
extern Boolean anyerrors;
extern jmp_buf errorreturn;
extern char string[256];

extern Type sttemplexpr;
extern Type stillegal;
extern Type stvoid;
extern TypePointer void_ptr;
extern TypeFunc rt_func;

#ifdef __MWERKS__
#define ORIGINAL_ADDRESS(ptr) ((UInt32)(ptr))
#define TYPE_INTEGRAL_UNCHECKED(ty) (TYPE_INTEGRAL(ty)->integral)
#else
#define ORIGINAL_ADDRESS(ptr) CParser_OriginalAddress(ptr)
#define TYPE_INTEGRAL_UNCHECKED(ty) CParser_UncheckedIntegral(TYPE(ty))
extern UInt32 CParser_OriginalAddress(const void* ptr);
extern UInt8 CParser_UncheckedIntegral(Type* type);
#endif

enum {
    ATOM_VOID = 1,
    ATOM_CHAR,
    ATOM_UCHAR,
    ATOM_WCHAR,
    ATOM_SHORT,
    ATOM_USHORT,
    ATOM_INT,
    ATOM_UINT,
    ATOM_LONG,
    ATOM_ULONG,
    ATOM_LONGLONG,
    ATOM_ULONGLONG,
    ATOM_INT128, // b69 atomtype 0x42EFC0: 13 is the 16-byte integer (0x536128), floats 14..17
    ATOM_FLOAT,
    ATOM_SHORTDOUBLE,
    ATOM_DOUBLE,
    ATOM_LONGDOUBLE
};

extern Object* CParser_NewRTFunc(Type* rettype, HashNameNode* name, UInt8 kind, int argcount, ...);
extern Boolean CParser_IsPublicRuntimeObject(Object* obj);
extern Boolean CParser_ReInitRuntimeObjects(Boolean is_precompiler);
extern void CParser_Setup(void);
extern void CParser_Cleanup(void);
extern short GetPrec(short token);
extern Boolean CParser_ParseOperatorName(
    short* token, Boolean allowConversion, Boolean parseConversionType
);
extern SInt32 CParser_GetUniqueID(void);
extern void CParser_PrintUniqueID(char* buf);
extern void CParser_SetUniqueID(SInt32 id);
extern HashNameNode* CParser_GetUniqueName(void);
extern HashNameNode* CParser_NameConcat(const char* a, const char* b);
extern HashNameNode* CParser_AppendUniqueName(char* prefix);
extern HashNameNode* CParser_AppendUniqueNameFile(char* prefix);
extern Boolean IsTempName(HashNameNode* name);
extern void CParser_UpdateObject(Object* object, DeclInfo* declinfo);
extern Object* CParser_NewObject(DeclInfo* declinfo);
extern Object* CParser_NewLocalDataObject(DeclInfo* declinfo, Boolean add_to_locals);
extern Object* CParser_NewGlobalDataObject(DeclInfo* declinfo);
extern Object* CParser_NewCompilerDefDataObject(void);
extern Object* CParser_NewFunctionObject(DeclInfo* declinfo);
extern Object* CParser_NewCompilerDefFunctionObject(void);
extern Object* CParser_NewAliasObject(Object* object, SInt32 offset);
extern FuncArg* CParser_NewFuncArg(void);
extern Type* atomtype(void);
extern Object* CParser_FindDeallocationObject(
    Type* type, FuncArg* args, Boolean isArray, Boolean isGlobal, Boolean* includeSize
);
extern short is_memberpointerequal(Type* a, Type* b);
extern short is_typeequal(const Type* a, const Type* b);
extern short iscpp_typeequal(const Type* a, const Type* b);
extern short CParser_CompareArgLists(FuncArg* a, FuncArg* b);
#if MWCCPSP
extern Boolean oldstylecompatible(const FuncArg* arg);
#endif
extern Boolean is_arglistsame(const FuncArg* a, const FuncArg* b);
extern short is_typesame(const Type* a, const Type* b);
extern Type* CParser_GetBoolType(void);
extern Type* CParser_GetWCharType(void);
extern short CParser_GetOperator(ENodeType t);
extern Boolean CParser_IsMoreCVQualified(UInt32 a, UInt32 b);
extern Boolean CParser_IsSameOrMoreCVQualified(UInt32 a, UInt32 b);
extern Boolean is_unsigned(Type* type);
extern StructMember* ismember(TypeStruct* tstruct, HashNameNode* name);
extern void appendmember(TypeStruct* tstruct, StructMember* member);
extern Boolean isdeclaration(
    UInt8 scanDeclarator, UInt8 requireName, UInt8 isNewExpression, short token
);
extern Boolean islookaheaddeclaration(void);
extern Type* CParser_ParseTypeID(UInt32* qual, Boolean* isTemplateName);
extern Boolean CParser_TryParamList(Boolean stopAtComma);
#if MWCC_OLD_LATE
extern Type* CParser_RemoveTopMostQualifiers(Type* type, UInt32* qual);
extern UInt32 CParser_GetTypeQualifiers(Type* type, UInt32 qual);
extern UInt32 CParser_GetCVTypeQualifiers(Type* type, UInt32 qual);
// prototype a caller tests all of eax)
extern Boolean CParser_IsReadOnly(Type* type, UInt32 qual);
#else
extern Type* CParser_RemoveTopMostQualifiers(Type* type, UInt32* qual);
extern UInt32 CParser_GetTypeQualifiers(Type* type, UInt32 qual);
extern UInt32 CParser_GetCVTypeQualifiers(Type* type, UInt32 qual);
#if VERSION >= VERSION_GC_2_5 || 0 // b52's 3.0 optimizer calls it (without the
// prototype a caller tests all of eax)
extern Boolean CParser_IsReadOnly(Type* type, UInt32 qual);
#endif
#endif
extern Boolean CParser_IsConst(Type* type, UInt32 qual);
extern Boolean CParser_IsVolatile(const Type* type, UInt32 qual);
extern Boolean is_const_object(Object* obj);
extern Boolean is_volatile_object(Object* obj);
extern Boolean CParserIsConstExpr(ENode* expr);
extern Boolean CParserIsVolatileExpr(ENode* expr);
extern Boolean CParser_HasInternalLinkage(const Object* obj);
extern Boolean CParser_HasInternalLinkage2(const Object* obj);
extern Boolean CParser_IsVirtualFunction(const Object* obj, TypeClass** tclass, SInt32* index);
extern Boolean is_pascal_object(Object* obj);
extern void CParser_ParseAttribute(Type* type, DeclInfo* declinfo);
extern void CParser_ParseDeclSpec(DeclInfo* declinfo, Boolean unused);
extern Boolean CParser_CheckTemplateClassUsage(TemplClass* tmclass, Boolean reportError);
extern void CParser_GetDeclSpecs(DeclInfo* di, Boolean resolveMembers);
extern void CParser_RegisterNonGlobalClass(TypeClass* tclass);
extern void CParser_RegisterSingleExprFunction(Object* func, ENode* expr);
extern void CParser_RegisterDummyCtorFunction(Object* func, Object* obj);
extern Boolean CParser_IsAnonymousUnion(DeclInfo* di, Boolean allowStruct);
extern void CParser_CheckAnonymousUnion(DeclInfo* di, Boolean isLocal);
extern void CParser_NewCallBackAction(Object* obj, TypeClass* tclass);
extern void CParser_NewClassAction(TypeClass* tclass);
extern void CParser_CallBackAction(Object* obj);
extern Object* CParser_ParseObject(void);
extern void CParser_ParseGlobalDeclaration(void);
extern void cparser(void);

#ifdef __cplusplus
}
#endif

#endif
#else
#ifndef COMPILER_CPARSER_H
#define COMPILER_CPARSER_H

#include "compiler/common.h"
#include "compiler/enode.h"
#include "compiler/tokens.h"
#include "driver/CWPlugins.h"
#include "driver/oslib.h"
#include <setjmp.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)
enum {
    AlignMode0_Mac68k,
    AlignMode1_Mac68k4byte,
    AlignMode2_PPC,
    AlignMode3_1Byte,
    AlignMode4_2Byte,
    AlignMode5_4Byte,
    AlignMode6_8Byte,
    AlignMode7_16Byte,
    AlignMode8_Packed
};
enum {
    CPU_PPC401,
    CPU_PPC403,
    CPU_PPC505,
    CPU_PPC509,
    CPU_PPC555,
    CPU_PPC601,
    CPU_PPC602,
    CPU_PPC603,
    CPU_PPC603e,
    CPU_PPC604,
    CPU_PPC604e,
    CPU_PPC740,
    CPU_PPC750,
    CPU_PPC801,
    CPU_PPC821,
    CPU_PPC823,
    CPU_PPC850,
    CPU_PPC860,
    CPU_PPC8240,
    CPU_PPC8260,
    CPU_Generic,
    CPU_PPC7400,
    CPU_PPCGEKKO,
    CPU_PPCELF,
    CPU_PPC7450,
    CPU_PPC556,
    CPU_PPC565
};

#if MWCCPSP
/* mwccps2 b145 (Yakuza) has no late_conditional_move, debug_1..debug_5,
   int_multiply_add (b210 0x02d) or mwabi_bitfields (its compileroptions
   table, re/pragmas.py, and the copts slots of its functions): every later
   field sits 1 (from 0x01e), 7 (from 0x02e) or 8 (from 0x050) bytes lower
   than b210's. no_branch_likely stays (0x026 in b145) without its pragma. COPTS_FIELD(name, value) reads such a field, and
   is `value` in a build without it. */
/* b198 already has b210's layout (identical compileroptions tables), so the
   fields arrived between b145 and b198. */
#define COPTS_B210_FIELDS (!MWCCPS2 || PS2_SINCE(198))
/* b151 already has mwabi_bitfields (b151 0x048: its compileroptions table), and one byte fewer
   after asmpoundcomment (oldprefixname stays at b145's 0x04c): asmsemicolcomment and
   asmpoundcomment sit 1 byte higher than b145's, the rest where b145's are. */
#define COPTS_B151_FIELDS (COPTS_B210_FIELDS || PS2_SINCE(151))
/* b119 (PS2_BEFORE(120)) also lacks cse_vector_type (b145 0x043) and
   opt_constnonchanging (b145 0x12b) (pragma tables of both exes): fields
   from b145 0x044 sit 1 byte lower up to oldprefixname, whose alignment
   absorbs it, and from b145 0x12c on 1 byte lower again. */
#define COPTS_B145_FIELDS (!MWCCPS2 || MWCC_OLD || PS2_SINCE(120))
/* b95 (PS2_BEFORE(119)) also lacks cse_hard_reg_gpr/fpr/special (b119 0x034..0x036) and
   cse_hard_reg_vu0 (b119 0x042) (pragma tables of both exes): fields from b119 0x037 sit 3
   bytes lower, from 0x043 on 4 bytes lower. */
#define COPTS_B119_FIELDS (!MWCCPS2 || MWCC_OLD || PS2_SINCE(119))
/* b87 (PS2_BEFORE(95)) also lacks memoryrewrite (b95 0x040, no pragma), mips_option47
   (b95 0x042) and mips_option3D (b95 0x046) (the pragma table, CMach_Get/SetBackEndOptions and
   the processor setup of both exes): asmsemicolcomment/asmpoundcomment sit 2 bytes lower,
   mips_option3C 2 and everything from oldprefixname on 4. */
#define COPTS_B95_FIELDS (!PS2_BEFORE(95))
/* COPTS_B210_OPTION (a compileroptions entry) and COPTS_B210_SET (a store)
   vanish in such a build; they keep the line numbers asserts encode. */
/* b145's processor setup sets conditional_move where b210's sets
   late_conditional_move: copts.COPTS_LATE_CONDITIONAL_MOVE = 1 */
#if COPTS_B210_FIELDS
#define COPTS_LATE_CONDITIONAL_MOVE late_conditional_move
#define COPTS_FIELD(f, absent) (copts.f)
#define COPTS_B210_OPTION(name, f) name, OPT_OFFSET(f),
#define COPTS_B210_SET(f, v) (copts.f = (v))
#else
#define COPTS_LATE_CONDITIONAL_MOVE conditional_move
#define COPTS_FIELD(f, absent) (absent)
#define COPTS_B210_OPTION(name, f)
#define COPTS_B210_SET(f, v) ((void)0)
#endif
#if COPTS_B151_FIELDS
#define COPTS_B151_OPTION(name, f) name, OPT_OFFSET(f),
#define COPTS_B151_SET(f, v) (copts.f = (v))
#else
#define COPTS_B151_OPTION(name, f)
#define COPTS_B151_SET(f, v) ((void)0)
#endif
/* the same for b87's missing fields: COPTS_B95_OPTION (a compileroptions entry) and
   COPTS_B95(statement) vanish in b87 without moving the lines after them */
#if COPTS_B95_FIELDS
#define COPTS_B95_OPTION(name, f) name, OPT_OFFSET(f),
#define COPTS_B95(stmt) stmt
#else
#define COPTS_B95_OPTION(name, f)
#define COPTS_B95(stmt)
#endif

#if MWCC_ARM
struct CompilerLinkerOptions {
    // mwccarm b137 layout (tools/mwccarm/b137/re/gen_copts.py): placed by b137's compileroptions
    // table (#pragma name -> offset); PSP 3.0.1 fields without a b137 pragma follow, not placed
    UInt8 littleendian; // 0x000 #pragma little_endian
    UInt8 unk001[1]; // 0x001
    unsigned char debuglisting; // 0x002 #pragma debug_listing
    UInt8 unk003; // 0x003 1 (b137_func_004F1A50)
    SInt16 unk004; // 0x004 0xB010 (b137_func_004F1A50)
    UInt8 unk006[4]; // 0x006
    SInt32 unk00A; // 0x00a 150 (b137_func_004F1A50)
    UInt8 processor; // 0x00e ARM CodeGen panel: the processor's index
    UInt8 unk00F[1]; // 0x00f
    UInt32 processorfeatures; // 0x010 the processor's feature bits (a table by index)
    UInt8 fpu; // 0x014 ARM CodeGen panel; then set to 3
    UInt8 unk015[1]; // 0x015
    SInt32
        sdata_threshold; // 0x016 objects up to this size go in sdata (ObjGen.c, ObjGen_GetObjectSection)
    UInt8 thumb; // 0x01a #pragma thumb
    UInt8 profile; // 0x01b #pragma profile
    UInt8 stack_alloc_vla; // 0x01c #pragma stack_alloc_vla
    UInt8 interworking; // 0x01d #pragma interworking
    UInt8 PIC; // 0x01e #pragma PIC
    UInt8 PID; // 0x01f #pragma PID
    UInt8 ASHLA; // 0x020 #pragma ASHLA
    UInt8 dead_stripping; // 0x021 #pragma dead_stripping
    UInt8 unk022[2]; // 0x022
    SInt32 unk024; // 0x024 cleared by ObjGen_Setup
    UInt8 unk028[1]; // 0x028
    UInt8 nintendo029[7]; // 0x029 bytes 2..8 of the Nintendo CodeGen panel (byte 9: rename_statics)
    UInt8 rename_statics; // 0x030 statics get unique link names (ObjGen_RenameStatic); ObjGen_Setup
    // clears it when symbolics are on
    UInt8 big_switch; // 0x031 #pragma big_switch
    UInt8 pace_native_object; // 0x032 #pragma pace_native_object
    UInt8 armlet_callback; // 0x033 #pragma armlet_callback
    UInt8 unk034[6]; // 0x034
    UInt8 keepcomments; // 0x03a #pragma keepcomments
    char trigraphs; // 0x03b #pragma trigraphs
    char multibyteaware; // 0x03c #pragma multibyteaware
    UInt8 dollar_identifiers; // 0x03d #pragma dollar_identifiers
    UInt8 srcrelincludes; // 0x03e #pragma srcrelincludes
    char flat_include; // 0x03f #pragma flat_include
    char syspath_once; // 0x040 #pragma syspath_once
    char always_import; // 0x041 #pragma always_import
    UInt8 warn_filenamecaps; // 0x042 #pragma warn_filenamecaps
    UInt8 warn_filenamecaps_system; // 0x043 #pragma warn_filenamecaps_system
    Boolean fullpath_file; // 0x044 #pragma fullpath_file
    char simple_prepdump; // 0x045 #pragma simple_prepdump
    char line_prepdump; // 0x046 #pragma line_prepdump
    UInt8 fullpath_prepdump; // 0x047 #pragma fullpath_prepdump
    UInt8 space_prepdump; // 0x048 #pragma space_prepdump
    UInt8 macro_prepdump; // 0x049 #pragma macro_prepdump
    Boolean longlong_prepeval; // 0x04a #pragma longlong_prepeval
    Boolean asmsemicolcomment; // 0x04b #pragma asmsemicolcomment
    Boolean asmpoundcomment; // 0x04c #pragma asmpoundcomment
    UInt8 warn_undefmacro; // 0x04d #pragma warn_undefmacro
    UInt8 multibyteaware_preserve_literals; // 0x04e #pragma multibyteaware_preserve_literals
    UInt8 msg_show_lineref; // 0x04f #pragma msg_show_lineref
    UInt8 msg_show_realref; // 0x050 #pragma msg_show_realref
    UInt8 pragma_prepdump; // 0x051 #pragma pragma_prepdump
    UInt8 warn_illtokenpasting; // 0x052 #pragma warn_illtokenpasting
    UInt8 new_textloading; // 0x053 #pragma new_textloading
    UInt8 filestack_show_fullpath; // 0x054 #pragma filestack_show_fullpath
    UInt8 allow_macro_redefs; // 0x055 #pragma allow_macro_redefs
    UInt8 asm_accept_unterm_quote; // 0x056 #pragma asm_accept_unterm_quote
    UInt8 showmessagenumber; // 0x057 #pragma showmessagenumber
    char warningerrors; // 0x058 #pragma warning_errors
    UInt8 unk059[1]; // 0x059
    SInt32 unk05A; // 0x05a b137_func_00473E20 adds its seventh argument to it
    Boolean supress_warnings; // 0x05e #pragma suppress_warnings
    UInt8 unk05F[1]; // 0x05f
    UInt8 oldprefixname[256]; // 0x060 the prefix file, a C string (initialize_compiler_options)
    SInt32 unknown52; // 0x160 set to 15
    SInt32 inlinemaxsize; // 0x164 default 256
    SInt32 inlinemaxtotalsize; // 0x168 default 10000
    SInt16 inlinelevel; // 0x16c
    UInt8 unk16E[2]; // 0x16e
    UInt8 inline_bottom_up; // 0x170 #pragma inline_bottom_up
    UInt8 inline_bottom_up_once; // 0x171 #pragma inline_bottom_up_once
    UInt8 cplusplus; // 0x172 #pragma cplusplus
    UInt8 ecplusplus; // 0x173 #pragma ecplusplus
    char ARMscoping; // 0x174 #pragma ARM_scoping
    Boolean checkprotos; // 0x175 #pragma require_prototypes
    UInt8 error_on_missingprotos; // 0x176 #pragma error_on_missingprotos
    UInt8 onlystdkeywords; // 0x177 #pragma only_std_keywords
    UInt8 enumsalwaysint; // 0x178 #pragma enumsalwaysint
    UInt8 ANSIstrict; // 0x179 #pragma ANSI_strict
    UInt8 mpwc_relax; // 0x17a #pragma mpwc_relax
    UInt8 mpwc_newline; // 0x17b #pragma mpwc_newline
    Boolean ignore_oldstyle; // 0x17c #pragma ignore_oldstyle
    Boolean cpp_extensions; // 0x17d #pragma cpp_extensions
    UInt8 pointercast_lvalue; // 0x17e #pragma pointercast_lvalue
    char RTTI; // 0x17f #pragma RTTI
    UInt8 delete_exception; // 0x180 #pragma delete_exception
    UInt8 unk181[1]; // 0x181
    Boolean oldalignment; // 0x182 #pragma oldalignment
    UInt8 unsigned_char; // 0x183 #pragma unsigned_char
    UInt8 auto_inline; // 0x184 #pragma auto_inline
    UInt8 defer_codegen; // 0x185 #pragma defer_codegen
    UInt8 booltruefalse; // 0x186 #pragma _Bool / bool
    UInt8 longlong; // 0x187 #pragma longlong
    UInt8 reject_floats; // 0x188 #pragma reject_floats
    UInt8 longlong_enums; // 0x189 #pragma longlong_enums
    UInt8 unk18A[1]; // 0x18a
    UInt8 simple_class_byval; // 0x18b #pragma simple_class_byval
    char wchar_type; // 0x18c #pragma wchar_type
    UInt8 vbase_ctor_offset; // 0x18d #pragma vbase_ctor_offset
    char def_inherited; // 0x18e #pragma def_inherited
    UInt8 template_patch; // 0x18f #pragma template_patch
    Boolean faster_pch_gen; // 0x190 #pragma faster_pch_gen
    UInt8 array_new_delete; // 0x191 #pragma array_new_delete
    UInt8 arg_dep_lookup; // 0x192 #pragma arg_dep_lookup
    UInt8 suppress_init_code; // 0x193 #pragma suppress_init_code
    Boolean reverse_bitfields; // 0x194 #pragma reverse_bitfields
    UInt8 c9x; // 0x195 #pragma c99 / c9x
    UInt8 c9x_alias_by_type; // 0x196 #pragma c9x_alias_by_type
    Boolean float_constants; // 0x197 #pragma float_constants
    Boolean no_static_dtors; // 0x198 #pragma no_static_dtors
    UInt8 const_strings; // 0x199 #pragma const_strings
    Boolean dumpir; // 0x19a #pragma dumpir
    UInt8 dumpfsir; // 0x19b #pragma dumpfsir
    UInt8 dumpfsalias; // 0x19c #pragma dumpfsalias
    UInt8 dumpir_postiro; // 0x19d #pragma dumpir_postiro
    UInt8 dump_file; // 0x19e #pragma dump_file
    UInt8 dump_files; // 0x19f #pragma dump_files
    UInt8 dump_source; // 0x1a0 #pragma dump_source
    UInt8 dump_options; // 0x1a1 #pragma dump_options
    UInt8 experimental; // 0x1a2 #pragma experimental
    UInt8 late_fixes; // 0x1a3 #pragma late_fixes
    UInt8 gcc_extensions; // 0x1a4 #pragma gcc_extensions
    Boolean stdc_fp_contract; // 0x1a5 #pragma stdc_fp_contract
    Boolean stdc_fenv_access; // 0x1a6 #pragma stdc_fenv_access
    Boolean stdc_cx_limitedr; // 0x1a7 #pragma stdc_cx_limitedr
    UInt8 always_fold_floats; // 0x1a8 #pragma always_fold_floats
    char optEH; // 0x1a9 #pragma optEH
    UInt8 optEHC; // 0x1aa #pragma optEHC
    Boolean new_mangler; // 0x1ab #pragma new_mangler
    UInt8 parse_func_templ; // 0x1ac #pragma parse_func_templ
    UInt8 parse_mfunc_templ; // 0x1ad #pragma parse_mfunc_templ
    UInt8 old_depfunc_lookup; // 0x1ae #pragma old_depfunc_lookup
    UInt8 show_error_filestack; // 0x1af #pragma show_error_filestack
    UInt8 defer_defarg_parsing; // 0x1b0 #pragma defer_defarg_parsing
    UInt8 reg_class_allocs; // 0x1b1 #pragma reg_class_allocs
    UInt8 new_calldeduction; // 0x1b2 #pragma new_calldeduction
    UInt8 opt_classresults; // 0x1b3 #pragma opt_classresults
    UInt8 thread_safe_init; // 0x1b4 #pragma thread_safe_init
    UInt8 old_class_export; // 0x1b5 #pragma old_class_export
    UInt8 use_simple_stdpnew; // 0x1b6 #pragma use_simple_stdpnew
    UInt8 unk1B7[1]; // 0x1b7
    UInt8 rvalue_refs; // 0x1b8 #pragma rvalue_refs
    UInt8 old_tail_padding; // 0x1b9 #pragma old_tail_padding
    UInt8 old_pods; // 0x1ba #pragma old_pods
    UInt8 cobj_extensions; // 0x1bb #pragma cobj_extensions
    Boolean microsoft_EH; // 0x1bc #pragma microsoft_RTTI / microsoft_exceptions
    UInt8 no_conststringconv; // 0x1bd #pragma no_conststringconv
    UInt8 unk1BE[1]; // 0x1be
    UInt8 store_object_files; // 0x1bf #pragma store_object_files
    UInt8 emit_templ_stack; // 0x1c0 #pragma emit_templ_stack
    UInt8 continue_on_error; // 0x1c1 #pragma continue_on_error
    UInt8 access_errors; // 0x1c2 #pragma access_errors
    char pedantic; // 0x1c3 #pragma extended_errorcheck
    UInt8 checkprecompflags; // 0x1c4 #pragma check_header_flags
    Boolean warn_illpragma; // 0x1c5 #pragma warn_illpragma
    UInt8 warn_emptydecl; // 0x1c6 #pragma warn_emptydecl
    Boolean warn_possunwant; // 0x1c7 #pragma warn_possunwant
    char warn_unusedvar; // 0x1c8 #pragma warn_unusedvar
    char warn_unusedarg; // 0x1c9 #pragma warn_unusedarg
    UInt8 warn_extracomma; // 0x1ca #pragma warn_extracomma
    Boolean warn_hidevirtual; // 0x1cb #pragma warn_hidevirtual
    char warn_largeargs; // 0x1cc #pragma warn_largeargs
    Boolean warn_implicitconv; // 0x1cd #pragma warn_implicitconv
    UInt8 warn_impl_i2f_conv; // 0x1ce #pragma warn_impl_i2f_conv
    UInt8 warn_impl_f2i_conv; // 0x1cf #pragma warn_impl_f2i_conv
    UInt8 warn_impl_s2u_conv; // 0x1d0 #pragma warn_impl_s2u_conv
    UInt8 relax_i2i_conv; // 0x1d1 #pragma relax_i2i_conv
    UInt8 warn_notinlined; // 0x1d2 #pragma warn_notinlined
    SInt8 warn_structclass; // 0x1d3 #pragma warn_structclass
    Boolean warn_padding; // 0x1d4 #pragma warn_padding
    Boolean warn_no_side_effect; // 0x1d5 #pragma warn_no_side_effect
    Boolean warn_resultnotused; // 0x1d6 #pragma warn_resultnotused
    UInt8 warn_ptr_int_conv; // 0x1d7 #pragma warn_ptr_int_conv
    UInt8 warn_no_typename; // 0x1d8 #pragma warn_no_typename
    UInt8 warn_no_explicit_virtual; // 0x1d9 #pragma warn_no_explicit_virtual
    UInt8 warn_uninitializedvar; // 0x1da #pragma warn_uninitializedvar
    UInt8 warn_possiblyuninitializedvar; // 0x1db #pragma warn_possiblyuninitializedvar
    UInt8 warn_illunionmembers; // 0x1dc #pragma warn_illunionmembers
    UInt8 warn_hiddenlocals; // 0x1dd #pragma warn_hiddenlocals
    UInt8 warn_missingreturn; // 0x1de #pragma warn_missingreturn
    UInt8 warn_any_ptr_int_conv; // 0x1df #pragma warn_any_ptr_int_conv
    UInt8 warn_imm_to_ptr_conv; // 0x1e0 #pragma warn_imm_to_ptr_conv
    UInt8 warn_nonpod_vararg; // 0x1e1 #pragma warn_nonpod_vararg
    UInt8 warn_missing_enum_case; // 0x1e2 #pragma warn_missing_enum_case
    UInt8 unk1E3[1]; // 0x1e3
    UInt8 alignarraymembers; // 0x1e4 #pragma align_array_members
    SInt8 dont_reuse_strings; // 0x1e5 #pragma dont_reuse_strings
    UInt8 poolstrings; // 0x1e6 #pragma pool_strings
    UInt8 explicit_zero_data; // 0x1e7 #pragma explicit_zero_data
    UInt8 readonly_strings; // 0x1e8 #pragma readonly_strings
    UInt8 exceptions; // 0x1e9 #pragma exceptions
    UInt8 unk1EA[1]; // 0x1ea
    UInt8 dontinline; // 0x1eb #pragma dont_inline
    UInt8 alwaysinline; // 0x1ec #pragma always_inline
    char peephole; // 0x1ed #pragma peephole
    Boolean globaloptimizer; // 0x1ee #pragma global_optimizer
    UInt8 sideeffects; // 0x1ef #pragma side_effects
    UInt8 cfm_internal; // 0x1f0 #pragma internal
    UInt8 cfm_import; // 0x1f1 #pragma import
    UInt8 cfm_export; // 0x1f2 #pragma export
    UInt8 cfm_lib_export; // 0x1f3 #pragma lib_export
    char nosyminline; // 0x1f4 #pragma nosyminline
    UInt8 unk1F5[1]; // 0x1f5
    char force_active; // 0x1f6 #pragma force_active
    unsigned char block_assign; // 0x1f7 #pragma block_assign
    UInt8 force_func_export; // 0x1f8 #pragma force_func_export
    UInt8 inlineintrinsics; // 0x1f9 #pragma inlineintrinsics
    UInt8 strictheaderchecking; // 0x1fa #pragma strictheaderchecking
    UInt8 optimization_level; // 0x1fb #pragma optimization_level
    UInt8 optimizesize; // 0x1fc #pragma optimize_for_size
    UInt8 unk1FD[1]; // 0x1fd
    UInt8 crippled; // 0x1fe
    UInt8 commonsubs; // 0x1ff #pragma opt_common_subs
    UInt8 loopinvariants; // 0x200 #pragma opt_loop_invariants
    UInt8 propagation; // 0x201 #pragma opt_propagation
    UInt8 deadstore; // 0x202 #pragma opt_dead_assignments
    UInt8 strengthreduction; // 0x203 #pragma opt_strength_reduction
    UInt8 strengthreductionstrict; // 0x204 #pragma opt_strength_reduction_strict
    UInt8 deadcode; // 0x205 #pragma opt_dead_code
    UInt8 unk206[1]; // 0x206
    UInt8 lifetimes; // 0x207 #pragma opt_lifetimes
    UInt8 unrolling; // 0x208 #pragma opt_unroll_loops
    Boolean vectorizeloops; // 0x209 #pragma opt_vectorize_loops
    UInt8 unk20A[1]; // 0x20a
    UInt8 opt_pointer_analysis; // 0x20b #pragma opt_pointer_analysis
    UInt8 unk20C[1]; // 0x20c
    signed char unrollfactor; // 0x20d default 8
    UInt8 unknownF6; // 0x20e default 8
    SInt8 unrollinstrfactor; // 0x20f default 100
    UInt8 opt_scalarize; // 0x210 #pragma opt_scalarize
    UInt8 opt_prelinearize; // 0x211 #pragma opt_prelinearize
    UInt8 opt_treetransformation; // 0x212 #pragma opt_treetransformation
    UInt8 opt_arithtransformation; // 0x213 #pragma opt_arithtransformation
    UInt8 opt_rebuildconditionals; // 0x214 #pragma opt_rebuildconditionals
    UInt8 opt_rebuildlogicals; // 0x215 #pragma opt_rebuildlogicals
    UInt8 opt_generateconditionalassignments; // 0x216 #pragma opt_generateconditionalassignments
    UInt8 opt_removeemptyloops; // 0x217 #pragma opt_removeemptyloops
    UInt8 opt_alwaysdumpopts; // 0x218 #pragma opt_alwaysdumpopts
    UInt8 opt_rotateloops; // 0x219 #pragma opt_rotateloops
    UInt8 opt_optimizenonregaccess; // 0x21a #pragma opt_optimizenonregaccess
    UInt8 opt_movepostops; // 0x21b #pragma opt_movepostops
    UInt8 opt_findoptimalunrollfactor; // 0x21c #pragma opt_findoptimalunrollfactor
    UInt8 opt_findoptimalvectorunrollfactor; // 0x21d #pragma opt_findoptimalvectorunrollfactor
    UInt8 opt_unrollpostloop; // 0x21e #pragma opt_unrollpostloop
    UInt8 opt_unrollvectorpostloop; // 0x21f #pragma opt_unrollvectorpostloop
    UInt8 opt_createvectortemps; // 0x220 #pragma opt_createvectortemps
    UInt8 opt_unpromotetypes; // 0x221 #pragma opt_unpromotetypes
    UInt8 opt_dumptypes; // 0x222 #pragma opt_dumptypes
    UInt8 opt_scalarizebitfields; // 0x223 #pragma opt_scalarizebitfields
    UInt8
        opt_propagatemultiplydivideassignments; // 0x224 #pragma opt_propagatemultiplydivideassignments
    UInt8 opt_moveinvariantsinaddressexpr; // 0x225 #pragma opt_moveinvariantsinaddressexpr
    UInt8 opt_convertfpconsts; // 0x226 #pragma opt_convertfpconsts
    UInt8 opt_transformcounterloops; // 0x227 #pragma opt_transformcounterloops
    UInt8 opt_markcounterloops; // 0x228 #pragma opt_markcounterloops
    UInt8 opt_markvariablecounterloops; // 0x229 #pragma opt_markvariablecounterloops
    UInt8 opt_pulloutconstants; // 0x22a #pragma opt_pulloutconstants
    UInt8 opt_defineargorder; // 0x22b #pragma opt_defineargorder
    UInt8
        opt_useexpressioncostswhenlinearizingassignments; // 0x22c #pragma opt_useexpressioncostswhenlinearizingassignments
    UInt8 opt_intelcompareoplinearizationhack; // 0x22d #pragma opt_intelcompareoplinearizationhack
    UInt8 opt_rearrangemultiplesubscripts; // 0x22e #pragma opt_rearrangemultiplesubscripts
    UInt8 opt_returnloopdepthinstatementvalue; // 0x22f #pragma opt_returnloopdepthinstatementvalue
    UInt8 opt_marknonregtemps; // 0x230 #pragma opt_marknonregtemps
    UInt8 opt_addgotounrolledlooptest; // 0x231 #pragma opt_addgotounrolledlooptest
    UInt8
        opt_addtogetherconstantpartsoftreeexpressions; // 0x232 #pragma opt_addtogetherconstantpartsoftreeexpressions
    UInt8 opt_propagateequivalentscalartypes; // 0x233 #pragma opt_propagateequivalentscalartypes
    UInt8 opt_unpromoteenumtointconversions; // 0x234 #pragma opt_unpromoteenumtointconversions
    UInt8 opt_unpromotemultipliestochartype; // 0x235 #pragma opt_unpromotemultipliestochartype
    UInt8 opt_dospecialmultiplyunpromotion; // 0x236 #pragma opt_dospecialmultiplyunpromotion
    UInt8
        opt_docrossconversionofinductionreference; // 0x237 #pragma opt_docrossconversionofinductionreference
    UInt8
        opt_intrinsicfunctioncallscanhavesideeffects; // 0x238 #pragma opt_intrinsicfunctioncallscanhavesideeffects
    UInt8
        opt_collapselogicalselectionintobittest; // 0x239 #pragma opt_collapselogicalselectionintobittest
    UInt8
        opt_collapselogicalselectionintobittest_uselonglong; // 0x23a #pragma opt_collapselogicalselectionintobittest_uselonglong
    UInt8 opt_reverseloops; // 0x23b #pragma opt_reverseloops
    UInt8 opt_foldconstants; // 0x23c #pragma opt_foldconstants
    UInt8 opt_optimizecontrolflow; // 0x23d #pragma opt_optimizecontrolflow
    UInt8 opt_serializeassignments; // 0x23e #pragma opt_serializeassignments
    UInt8 opt_branchlessexpensivethandiv; // 0x23f #pragma opt_branchlessexpensivethandiv
    UInt8 opt_repositioncode; // 0x240 #pragma opt_repositioncode
    UInt8 opt_decomposeaggregates; // 0x241 #pragma opt_decomposeaggregates
    UInt8 opt_recomposeaggregates; // 0x242 #pragma opt_recomposeaggregates
    UInt8 opt_scalarizeliveranges; // 0x243 #pragma opt_scalarizeliveranges
    UInt8 opt_obeyfunceffects; // 0x244 #pragma opt_obeyfunceffects
    UInt8 inlineforsize; // 0x245 #pragma inlineforsize
    SInt32 unk246; // 0x246 0 (initialize_compiler_options)
    SInt32 unk24A; // 0x24a 0x7FFFFFFF
    UInt8 opt_econdsfromarithmeticexpressions; // 0x24e #pragma opt_econdsfromarithmeticexpressions
    UInt8 opt_altransformlandtoand; // 0x24f #pragma opt_altransformlandtoand
    UInt8 opt_removetailrecursions; // 0x250 #pragma opt_removetailrecursions
    UInt8 filesyminfo; // 0x251 #pragma sym
    UInt8 symstringtypes; // 0x252 #pragma symstringtypes
    UInt8 debuginline; // 0x253 #pragma debuginline
    UInt8 unk254[5]; // 0x254
    UInt8 compilestats; // 0x259 #pragma compilestats
    CWDataType appltype; // 0x25a 'CWIE'
    CWDataType headtype; // 0x25e 'MMCH'
    CWDataType texttype; // 0x262 'TEXT'
    // PSP 3.0.1 fields b137's compileroptions table does not place (0x266 on)
    UInt8 mips_option01; // cleared from the PSP MIPS CodeGen panel
    SInt16
        mips_flags02; // BE nop pass: 0x2000 puts a nop between some HI/LO operations; 0x1E from the PSP MIPS CodeGen panel
    SInt16 mips_option04; // set from the PSP Project panel; 0 turns on .mwcats
    char fp_library; // #pragma fp_library
    UInt8 mips_option07; // ObjGen_GetObjectAddress: required for far $gp-relative sections
    UInt8 mips_option08; // ObjGen_GetObjectAddress: required for $s7-relative sections
    UInt8 unknown09[1]; // unknown (1 bytes)
    SInt16 mips_option0A; // ObjGen_Setup: 1 sets a flag (0x20000000) in data_00625388
    SInt16 mips_isa; // ObjGen_Setup: ISA level, picks the EF_MIPS_ARCH bits
    UInt8 unknown0E[1]; // unknown (1 bytes)
    UInt8 mips_option0F; // from the PSP MIPS CodeGen panel
    UInt8 mips_option10; // from the PSP MIPS CodeGen panel
    UInt8 mips_option11; // from the PSP MIPS CodeGen panel
    UInt8 inline_intrinsics; // #pragma inline_intrinsics
    UInt8 interrupt; // #pragma interrupt
    UInt8 mips_long64; // CMach_Configure: long is 8 bytes
    UInt8 mips_option16; // processor setup (0x435300)
    UInt8 mips_option17; // set when the PSP Project panel's option is nonzero
    char cats; // #pragma cats
    UInt8 mips_option19; // from the PSP MIPS CodeGen panel
    UInt8 mips_option1A; // Coloring
    UInt8 warn_inlineasm; // #pragma warn_inlineasm
    UInt8 conditional_move; // #pragma conditional_move
    UInt8 late_conditional_move; // #pragma late_conditional_move
    UInt8 gencvtcheck; // #pragma gencvtcheck
    UInt8 far_call; // #pragma far_call
    UInt8 prefetch; // #pragma prefetch
    UInt8 trunc; // #pragma trunc
    UInt8 sqrt; // #pragma sqrt
    UInt8 mips_option23; // processor setup (0x435300)
    UInt8 floatsp32; // #pragma floatsp32
    UInt8 mips_option25; // processor setup (0x435300)
    UInt8 mips_option26; // processor setup (0x435300)
    UInt8 no_branch_likely; // #pragma no_branch_likely (b145: no pragma, still read)
    UInt8 debug_1; // #pragma debug_1
    UInt8 debug_2; // #pragma debug_2
    UInt8 debug_3; // #pragma debug_3
    UInt8 debug_4; // #pragma debug_4
    UInt8 debug_5; // #pragma debug_5
    UInt8 int_multiply_add; // #pragma int_multiply_add
    UInt8 no_load_delay_nops; // BE nop pass: when set, loads get no delay nop
    UInt8 mips_option2F; // processor setup (0x435300)
    UInt8 mips_option30; // processor setup (0x435300)
    UInt8 mips_option31; // processor setup (0x435300)
    UInt8 nofpregforblkmv; // #pragma nofpregforblkmv
    UInt8 mips_option33; // from the PSP MIPS CodeGen panel (4)
    UInt8 schedule; // #pragma schedule
    UInt8 tailcall; // #pragma tailcall
    UInt8 unknown36[1]; // unknown (1 bytes)
    UInt8 divbyzerocheck; // #pragma divbyzerocheck
    UInt8 nomacro; // #pragma nomacro
    UInt8 mips_option39; // from the PSP MIPS CodeGen panel (2)
    UInt8 mips_option3A; // set without optimize_for_size
    UInt8 mips_option3B; // from the PSP MIPS CodeGen panel
    UInt8 mips_option3C; // processor setup (0x435300)
    UInt8 mips_option3D; // from the PSP MIPS CodeGen panel
    UInt8 function_align16; // ObjGen_EmitCode: functions aligned to 16 instead of 4
    UInt8 unknown3F[2]; // unknown (2 bytes)
    UInt8 mips_option41; // from the PSP MIPS CodeGen panel
    UInt8 fastmath; // #pragma fastmath
    UInt8 mips_option43; // from the PSP MIPS CodeGen panel (0x20)
    UInt8 volatileasm; // #pragma volatileasm
    UInt8 memoryrewrite; // #pragma memoryrewrite
    UInt8 unknown46[1]; // unknown (1 bytes)
    UInt8 mips_option47; // processor setup (0x435300)
    UInt8 mwabi_bitfields; // #pragma mwabi_bitfields
    UInt8 unknown4B[1]; // unknown (1 bytes)
    Boolean test_dummy; // gap filled in 2.4.7 order
    UInt8 direct_to_som; // #pragma direct_to_som
    UInt8 som_env_check; // #pragma SOMCheckEnvironment
    UInt8 som_call_optimize; // #pragma SOMCallOptimization
    Boolean no_tfuncinline; // #pragma no_tfuncinline
    UInt8 always_vdispatch; // gap filled in 2.4.7 order
    char vbase_abi_v2; // #pragma vbase_abi_v2
    UInt8 template_friends; // #pragma template_friends
    Boolean def_inline_tfuncs; // #pragma def_inline_tfuncs
    UInt8 unknown8D[1]; // unknown (1 bytes)
    Boolean old_mtemplparser; // #pragma old_mtemplparser
    UInt8 old_argmatch; // #pragma old_argmatch
    Boolean optEH2; // #pragma optEH2
    UInt8 old_pragma_once; // #pragma old_pragma_once
    UInt8 ushort_wchar_t; // #pragma ushort_wchar_t
    Boolean no_ansi_lib_builtin; // gap filled in 2.4.7 order
    UInt8 warn_pch_portability; // #pragma warn_pch_portability
    signed char structalignment; // re/field_map.py: 2.4.7 0xd3 -> 0xce at 3 sites
    Boolean dddummy; // gap filled in 2.4.7 order
    Boolean has8bytebitfields; // #pragma has8bytebitfields
    SInt8 optimizationlevel; // initialize_compiler_options
    UInt8 optimizewithasm; // gap filled in 2.4.7 order
    UInt8 unknownEE[1]; // unknown (1 bytes)
    UInt8 multiplepasses; // gap filled in 2.4.7 order
    UInt8 opt_pointer_analysis_mode; // gap filled in 2.4.7 order
    UInt8 opt_constnonchanging; // #pragma opt_constnonchanging
    UInt8 unknown12E[2]; // unknown (2 bytes)
    UInt8 unknown130[1]; // unknown (1 bytes)
    Boolean absolutepath; // byte 5 of the PSP Linker Panel (symfullpath in 2.4.7)
    UInt8 mips_option132; // from the PSP MIPS CodeGen panel
    UInt8 unknown133[1]; // unknown (1 bytes)
    struct HashNameNode* cursegmentname; // last field, placement unverified
};
#else
struct CompilerLinkerOptions {
    // mwccpsp 3.0.1 layout, 0x144 bytes, from the compileroptions table in
    // mwccpsp.exe (#pragma name -> offset) and initialize_compiler_options
    // (0x423500).
    UInt8 littleendian; // 0x000 #pragma little_endian
    UInt8 mips_option01; // 0x001 cleared from the PSP MIPS CodeGen panel
    SInt16
        mips_flags02; // 0x002 BE nop pass: 0x2000 puts a nop between some HI/LO operations; 0x1E from the PSP MIPS CodeGen panel
    SInt16 mips_option04; // 0x004 set from the PSP Project panel; 0 turns on .mwcats
    char fp_library; // 0x006 #pragma fp_library
    UInt8 mips_option07; // 0x007 ObjGen_GetObjectAddress: required for far $gp-relative sections
    UInt8 mips_option08; // 0x008 ObjGen_GetObjectAddress: required for $s7-relative sections
    UInt8 unknown09[1]; // 0x009 unknown (1 bytes)
    SInt16 mips_option0A; // 0x00a ObjGen_Setup: 1 sets a flag (0x20000000) in data_00625388
    SInt16 mips_isa; // 0x00c ObjGen_Setup: ISA level, picks the EF_MIPS_ARCH bits
    UInt8 unknown0E[1]; // 0x00e unknown (1 bytes)
    UInt8 mips_option0F; // 0x00f from the PSP MIPS CodeGen panel
    UInt8 mips_option10; // 0x010 from the PSP MIPS CodeGen panel
    UInt8 mips_option11; // 0x011 from the PSP MIPS CodeGen panel
    UInt8 inline_intrinsics; // 0x012 #pragma inline_intrinsics
    unsigned char debuglisting; // 0x013 #pragma debug_listing
    UInt8 interrupt; // 0x014 #pragma interrupt
    UInt8 mips_long64; // 0x015 CMach_Configure: long is 8 bytes
    UInt8 mips_option16; // 0x016 processor setup (0x435300)
    UInt8 mips_option17; // 0x017 set when the PSP Project panel's option is nonzero
    char cats; // 0x018 #pragma cats
    UInt8 mips_option19; // 0x019 from the PSP MIPS CodeGen panel
    UInt8 mips_option1A; // 0x01a Coloring
    UInt8 warn_inlineasm; // 0x01b #pragma warn_inlineasm
    UInt8 conditional_move; // 0x01c #pragma conditional_move
#if COPTS_B210_FIELDS
    UInt8 late_conditional_move; // 0x01d #pragma late_conditional_move
#endif
    UInt8 gencvtcheck; // 0x01e #pragma gencvtcheck
    UInt8 far_call; // 0x01f #pragma far_call
    UInt8 prefetch; // 0x020 #pragma prefetch
    UInt8 trunc; // 0x021 #pragma trunc
    UInt8 sqrt; // 0x022 #pragma sqrt
    UInt8 mips_option23; // 0x023 processor setup (0x435300)
    UInt8 floatsp32; // 0x024 #pragma floatsp32
    UInt8 mips_option25; // 0x025 processor setup (0x435300)
    UInt8 mips_option26; // 0x026 processor setup (0x435300)
    UInt8 no_branch_likely; // 0x027 #pragma no_branch_likely (b145: no pragma, still read)
#if COPTS_B210_FIELDS
    UInt8 debug_1; // 0x028 #pragma debug_1
    UInt8 debug_2; // 0x029 #pragma debug_2
    UInt8 debug_3; // 0x02a #pragma debug_3
    UInt8 debug_4; // 0x02b #pragma debug_4
    UInt8 debug_5; // 0x02c #pragma debug_5
    UInt8 int_multiply_add; // 0x02d #pragma int_multiply_add
#endif
    UInt8 no_load_delay_nops; // 0x02e BE nop pass: when set, loads get no delay nop
    UInt8 mips_option2F; // 0x02f processor setup (0x435300)
    UInt8 mips_option30; // 0x030 processor setup (0x435300)
    UInt8 mips_option31; // 0x031 processor setup (0x435300)
    UInt8 nofpregforblkmv; // 0x032 #pragma nofpregforblkmv
    UInt8 mips_option33; // 0x033 from the PSP MIPS CodeGen panel (4)
    UInt8 schedule; // 0x034 #pragma schedule
    UInt8 tailcall; // 0x035 #pragma tailcall
    UInt8 unknown36[1]; // 0x036 unknown (1 bytes)
    UInt8 divbyzerocheck; // 0x037 #pragma divbyzerocheck
    UInt8 nomacro; // 0x038 #pragma nomacro
    UInt8 mips_option39; // 0x039 from the PSP MIPS CodeGen panel (2)
    UInt8 mips_option3A; // 0x03a set without optimize_for_size
#if MWCCPS2
    // mwccps2 3.0.1 b210: the compileroptions table in mwccps2.exe
    // (tools/mwccps2/re/pragmas.py) puts the PS2 options here; offsets from
    // 0x05c (PSP) on move by 8. Names without a pragma are unverified; the
    // PSP-only fields sit in unknown slots so the PSP back end compiles (a
    // wrong slot only costs matches: the compare and equivalence checks catch it).
#if COPTS_B119_FIELDS
    UInt8 cse_hard_reg_gpr; // 0x03b #pragma cse_hard_reg_gpr
    UInt8 cse_hard_reg_fpr; // 0x03c #pragma cse_hard_reg_fpr
    UInt8 cse_hard_reg_special; // 0x03d #pragma cse_hard_reg_special
#endif
    UInt8 dividefix; // 0x03e #pragma dividefix
    UInt8 usefloatacc; // 0x03f #pragma usefloatacc
    UInt8 padloop; // 0x040 #pragma padloop
    // b210 usage of 0x041/0x047/0x048 (names kept so PSP-layout objects do not change):
    //   0x041: 16-byte alignment/quadword option (PSP's function_align16 role): ObjGen_EmitCode,
    //          func_0048FFA0, func_004A7400, CMachine and StructMoves test it; processor setup sets it
    //   0x047: data objects in registers (func_004B8980, CodeGen_UpdateObject, RegClasses' VU0
    //          pass); the PS2 panel code clears it
    //   0x048: a count (the PS2 panel code sets 0x19), the VU0 register limit in RegClasses
    UInt8 mips_option41; // 0x041 unverified (PSP 0x041)
    UInt8 fast_fptosi; // 0x042 #pragma fast_fptosi
    UInt8 irocseglobaladdresses; // 0x043 #pragma irocseglobaladdresses
    UInt8 enable_vu0_registers; // 0x044 #pragma enable_vu0_registers
    UInt8 fastmath; // 0x045 #pragma fastmath
    UInt8 vu0_register_number; // 0x046 #pragma vu0_register_number
    UInt8 mips_option43; // 0x047 placement unverified (PSP 0x043)
    UInt8 function_align16; // 0x048 placement unverified (PSP 0x03e)
#if COPTS_B119_FIELDS
    UInt8 cse_hard_reg_vu0; // 0x049 #pragma cse_hard_reg_vu0
#endif
#if COPTS_B145_FIELDS
    UInt8 cse_vector_type; // 0x04a #pragma cse_vector_type
#endif
    UInt8 volatileasm; // 0x04b #pragma volatileasm
#if COPTS_B95_FIELDS
    UInt8 memoryrewrite; // 0x04c #pragma memoryrewrite
#endif
    UInt8 mips_option3B; // 0x04d placement unverified (PSP 0x03b)
#if COPTS_B95_FIELDS
    UInt8 mips_option47; // 0x04e (PSP 0x047) unverified
#endif
#if COPTS_B151_FIELDS
    UInt8 mwabi_bitfields; // 0x04f #pragma mwabi_bitfields (b151 0x048)
#endif
    Boolean asmsemicolcomment; // 0x050 #pragma asmsemicolcomment
    Boolean asmpoundcomment; // 0x051 #pragma asmpoundcomment
#if COPTS_B210_FIELDS || !COPTS_B151_FIELDS
    UInt8 mips_option3C; // 0x052 placement unverified (PSP 0x03c); b151 has one byte fewer here
#endif
#if COPTS_B95_FIELDS
    UInt8 mips_option3D; // 0x053 placement unverified (PSP 0x03d)
#endif
#else
    UInt8 mips_option3B; // 0x03b from the PSP MIPS CodeGen panel
    UInt8 mips_option3C; // 0x03c processor setup (0x435300)
    UInt8 mips_option3D; // 0x03d from the PSP MIPS CodeGen panel
    UInt8 function_align16; // 0x03e ObjGen_EmitCode: functions aligned to 16 instead of 4
    UInt8 unknown3F[2]; // 0x03f unknown (2 bytes)
    UInt8 mips_option41; // 0x041 from the PSP MIPS CodeGen panel
    UInt8 fastmath; // 0x042 #pragma fastmath
    UInt8 mips_option43; // 0x043 from the PSP MIPS CodeGen panel (0x20)
    UInt8 volatileasm; // 0x044 #pragma volatileasm
    UInt8 memoryrewrite; // 0x045 #pragma memoryrewrite
    UInt8 unknown46[1]; // 0x046 unknown (1 bytes)
    UInt8 mips_option47; // 0x047 processor setup (0x435300)
    UInt8 mwabi_bitfields; // 0x048 #pragma mwabi_bitfields
    Boolean asmsemicolcomment; // 0x049 #pragma asmsemicolcomment
    Boolean asmpoundcomment; // 0x04a #pragma asmpoundcomment
    UInt8 unknown4B[1]; // 0x04b unknown (1 bytes)
#endif
    StringPtr oldprefixname; // 0x04c initialize_compiler_options
    SInt16 inlinelevel; // 0x050 initialize_compiler_options
    SInt16 unknown52; // 0x052 set to 15 at startup
    SInt32 inlinemaxsize; // 0x054 default 256
    SInt32 inlinemaxtotalsize; // 0x058 default 10000
    UInt8 inline_bottom_up; // 0x05c #pragma inline_bottom_up
    UInt8 inline_bottom_up_once; // 0x05d #pragma inline_bottom_up_once
    UInt8 cplusplus; // 0x05e #pragma cplusplus
    UInt8 ecplusplus; // 0x05f #pragma ecplusplus
    char ARMscoping; // 0x060 #pragma ARM_scoping
    Boolean checkprotos; // 0x061 #pragma require_prototypes
    char trigraphs; // 0x062 #pragma trigraphs
    UInt8 onlystdkeywords; // 0x063 #pragma only_std_keywords
    UInt8 enumsalwaysint; // 0x064 #pragma enumsalwaysint
    UInt8 ANSIstrict; // 0x065 #pragma ANSI_strict
    UInt8 mpwc_relax; // 0x066 #pragma mpwc_relax
    UInt8 mpwc_newline; // 0x067 #pragma mpwc_newline
    Boolean ignore_oldstyle; // 0x068 #pragma ignore_oldstyle
    Boolean cpp_extensions; // 0x069 #pragma cpp_extensions
    UInt8 pointercast_lvalue; // 0x06a #pragma pointercast_lvalue
    char RTTI; // 0x06b #pragma RTTI
    UInt8 delete_exception; // 0x06c #pragma delete_exception
    Boolean test_dummy; // 0x06d gap filled in 2.4.7 order
    Boolean oldalignment; // 0x06e #pragma oldalignment
    UInt8 unsigned_char; // 0x06f #pragma unsigned_char
    char multibyteaware; // 0x070 #pragma multibyteaware
    UInt8 auto_inline; // 0x071 #pragma auto_inline
    UInt8 defer_codegen; // 0x072 #pragma defer_codegen
    UInt8 direct_to_som; // 0x073 #pragma direct_to_som
    UInt8 som_env_check; // 0x074 #pragma SOMCheckEnvironment
    UInt8 som_call_optimize; // 0x075 #pragma SOMCallOptimization
    UInt8 booltruefalse; // 0x076 #pragma _Bool / bool
    UInt8 longlong; // 0x077 #pragma longlong
    UInt8 longlong_enums; // 0x078 #pragma longlong_enums
    Boolean no_tfuncinline; // 0x079 #pragma no_tfuncinline
    UInt8 always_vdispatch; // 0x07a gap filled in 2.4.7 order
    char flat_include; // 0x07b #pragma flat_include
    char syspath_once; // 0x07c #pragma syspath_once
    char always_import; // 0x07d #pragma always_import
    UInt8 simple_class_byval; // 0x07e #pragma simple_class_byval
    char wchar_type; // 0x07f #pragma wchar_type
    UInt8 vbase_ctor_offset; // 0x080 #pragma vbase_ctor_offset
    char vbase_abi_v2; // 0x081 #pragma vbase_abi_v2
    char def_inherited; // 0x082 #pragma def_inherited
    UInt8 template_patch; // 0x083 #pragma template_patch
    UInt8 template_friends; // 0x084 #pragma template_friends
    Boolean faster_pch_gen; // 0x085 #pragma faster_pch_gen
    UInt8 array_new_delete; // 0x086 #pragma array_new_delete
    UInt8 dollar_identifiers; // 0x087 #pragma dollar_identifiers
    Boolean def_inline_tfuncs; // 0x088 #pragma def_inline_tfuncs
    UInt8 arg_dep_lookup; // 0x089 #pragma arg_dep_lookup
    char simple_prepdump; // 0x08a #pragma simple_prepdump
    char line_prepdump; // 0x08b #pragma line_prepdump
    UInt8 fullpath_prepdump; // 0x08c #pragma fullpath_prepdump
    UInt8 unknown8D[1]; // 0x08d unknown (1 bytes)
    Boolean old_mtemplparser; // 0x08e #pragma old_mtemplparser
    UInt8 suppress_init_code; // 0x08f #pragma suppress_init_code
    Boolean reverse_bitfields; // 0x090 #pragma reverse_bitfields
    UInt8 c9x; // 0x091 #pragma c99 / c9x
    Boolean float_constants; // 0x092 #pragma float_constants
    Boolean no_static_dtors; // 0x093 #pragma no_static_dtors
    Boolean longlong_prepeval; // 0x094 #pragma longlong_prepeval
    UInt8 const_strings; // 0x095 #pragma const_strings
    Boolean dumpir; // 0x096 #pragma dumpir
    UInt8 experimental; // 0x097 #pragma experimental
    UInt8 late_fixes; // 0x098 #pragma late_fixes
    UInt8 gcc_extensions; // 0x099 #pragma gcc_extensions
    Boolean stdc_fp_contract; // 0x09a #pragma stdc_fp_contract
    Boolean stdc_fenv_access; // 0x09b #pragma stdc_fenv_access
    Boolean stdc_cx_limitedr; // 0x09c #pragma stdc_cx_limitedr
    UInt8 old_argmatch; // 0x09d #pragma old_argmatch
    char optEH; // 0x09e #pragma optEH
    Boolean optEH2; // 0x09f #pragma optEH2
    Boolean new_mangler; // 0x0a0 #pragma new_mangler
    UInt8 parse_func_templ; // 0x0a1 #pragma parse_func_templ
    UInt8 parse_mfunc_templ; // 0x0a2 #pragma parse_mfunc_templ
    UInt8 old_depfunc_lookup; // 0x0a3 #pragma old_depfunc_lookup
    UInt8 show_error_filestack; // 0x0a4 #pragma show_error_filestack
    UInt8 defer_defarg_parsing; // 0x0a5 #pragma defer_defarg_parsing
    UInt8 reg_class_allocs; // 0x0a6 #pragma reg_class_allocs
    UInt8 old_pragma_once; // 0x0a7 #pragma old_pragma_once
    UInt8 new_calldeduction; // 0x0a8 #pragma new_calldeduction
    Boolean fullpath_file; // 0x0a9 #pragma fullpath_file
    UInt8 opt_classresults; // 0x0aa #pragma opt_classresults
    UInt8 ushort_wchar_t; // 0x0ab #pragma ushort_wchar_t
    UInt8 thread_safe_init; // 0x0ac #pragma thread_safe_init
    Boolean microsoft_EH; // 0x0ad #pragma microsoft_RTTI / microsoft_exceptions
    Boolean no_ansi_lib_builtin; // 0x0ae gap filled in 2.4.7 order
    char warningerrors; // 0x0af #pragma warning_errors
    UInt8 access_errors; // 0x0b0 #pragma access_errors
    char pedantic; // 0x0b1 #pragma extended_errorcheck
    UInt8 checkprecompflags; // 0x0b2 #pragma check_header_flags
    Boolean supress_warnings; // 0x0b3 #pragma suppress_warnings
    Boolean warn_illpragma; // 0x0b4 #pragma warn_illpragma
    UInt8 warn_emptydecl; // 0x0b5 #pragma warn_emptydecl
    Boolean warn_possunwant; // 0x0b6 #pragma warn_possunwant
    char warn_unusedvar; // 0x0b7 #pragma warn_unusedvar
    char warn_unusedarg; // 0x0b8 #pragma warn_unusedarg
    UInt8 warn_extracomma; // 0x0b9 #pragma warn_extracomma
    Boolean warn_hidevirtual; // 0x0ba #pragma warn_hidevirtual
    char warn_largeargs; // 0x0bb #pragma warn_largeargs
    Boolean warn_implicitconv; // 0x0bc #pragma warn_implicitconv
    UInt8 warn_impl_i2f_conv; // 0x0bd #pragma warn_impl_i2f_conv
    UInt8 warn_impl_f2i_conv; // 0x0be #pragma warn_impl_f2i_conv
    UInt8 warn_impl_s2u_conv; // 0x0bf #pragma warn_impl_s2u_conv
    UInt8 warn_notinlined; // 0x0c0 #pragma warn_notinlined
    SInt8 warn_structclass; // 0x0c1 #pragma warn_structclass
    Boolean warn_padding; // 0x0c2 #pragma warn_padding
    Boolean warn_no_side_effect; // 0x0c3 #pragma warn_no_side_effect
    Boolean warn_resultnotused; // 0x0c4 #pragma warn_resultnotused
    UInt8 warn_ptr_int_conv; // 0x0c5 #pragma warn_ptr_int_conv
    UInt8 warn_no_typename; // 0x0c6 #pragma warn_no_typename
    UInt8 warn_filenamecaps; // 0x0c7 #pragma warn_filenamecaps
    UInt8 warn_filenamecaps_system; // 0x0c8 #pragma warn_filenamecaps_system
    UInt8 warn_no_explicit_virtual; // 0x0c9 #pragma warn_no_explicit_virtual
    UInt8 warn_pch_portability; // 0x0ca #pragma warn_pch_portability
    UInt8 warn_uninitializedvar; // 0x0cb #pragma warn_uninitializedvar
    UInt8 warn_illunionmembers; // 0x0cc #pragma warn_illunionmembers
    UInt8 warn_undefmacro; // 0x0cd #pragma warn_undefmacro
    signed char structalignment; // 0x0ce re/field_map.py: 2.4.7 0xd3 -> 0xce at 3 sites
    UInt8 alignarraymembers; // 0x0cf #pragma align_array_members
    SInt8 dont_reuse_strings; // 0x0d0 #pragma dont_reuse_strings
    UInt8 poolstrings; // 0x0d1 #pragma pool_strings
    UInt8 explicit_zero_data; // 0x0d2 #pragma explicit_zero_data
    UInt8 readonly_strings; // 0x0d3 #pragma readonly_strings
    UInt8 exceptions; // 0x0d4 #pragma exceptions
    Boolean dddummy; // 0x0d5 gap filled in 2.4.7 order
    UInt8 dontinline; // 0x0d6 #pragma dont_inline
    UInt8 alwaysinline; // 0x0d7 #pragma always_inline
    char peephole; // 0x0d8 #pragma peephole
    Boolean globaloptimizer; // 0x0d9 #pragma global_optimizer
    UInt8 sideeffects; // 0x0da #pragma side_effects
    UInt8 cfm_internal; // 0x0db #pragma internal
    UInt8 cfm_import; // 0x0dc #pragma import
    UInt8 cfm_export; // 0x0dd #pragma export
    UInt8 cfm_lib_export; // 0x0de #pragma lib_export
    char nosyminline; // 0x0df #pragma nosyminline
    char force_active; // 0x0e0 #pragma force_active
    unsigned char block_assign; // 0x0e1 #pragma block_assign
    Boolean has8bytebitfields; // 0x0e2 #pragma has8bytebitfields
    SInt8 optimizationlevel; // 0x0e3 initialize_compiler_options
    UInt8 optimizesize; // 0x0e4 #pragma optimize_for_size
    UInt8 optimizewithasm; // 0x0e5 gap filled in 2.4.7 order
    UInt8 crippled; // 0x0e6 initialize_compiler_options
    UInt8 commonsubs; // 0x0e7 #pragma opt_common_subs
    UInt8 loopinvariants; // 0x0e8 #pragma opt_loop_invariants
    UInt8 propagation; // 0x0e9 #pragma opt_propagation
    UInt8 deadstore; // 0x0ea #pragma opt_dead_assignments
    UInt8 strengthreduction; // 0x0eb #pragma opt_strength_reduction
    UInt8 strengthreductionstrict; // 0x0ec #pragma opt_strength_reduction_strict
    UInt8 deadcode; // 0x0ed #pragma opt_dead_code
    UInt8 unknownEE[1]; // 0x0ee unknown (1 bytes)
    UInt8 lifetimes; // 0x0ef #pragma opt_lifetimes
    UInt8 unrolling; // 0x0f0 #pragma opt_unroll_loops
    Boolean vectorizeloops; // 0x0f1 #pragma opt_vectorize_loops
    UInt8 multiplepasses; // 0x0f2 gap filled in 2.4.7 order
    UInt8 opt_pointer_analysis; // 0x0f3 #pragma opt_pointer_analysis
    UInt8 opt_pointer_analysis_mode; // 0x0f4 gap filled in 2.4.7 order
    signed char unrollfactor; // 0x0f5 default 8
    UInt8 unknownF6; // 0x0f6 new, default 8
    SInt8 unrollinstrfactor; // 0x0f7 default 100
    UInt8 opt_scalarize; // 0x0f8 #pragma opt_scalarize
    UInt8 opt_prelinearize; // 0x0f9 #pragma opt_prelinearize
    UInt8 opt_treetransformation; // 0x0fa #pragma opt_treetransformation
    UInt8 opt_arithtransformation; // 0x0fb #pragma opt_arithtransformation
    UInt8 opt_rebuildconditionals; // 0x0fc #pragma opt_rebuildconditionals
    UInt8 opt_rebuildlogicals; // 0x0fd #pragma opt_rebuildlogicals
    UInt8 opt_generateconditionalassignments; // 0x0fe #pragma opt_generateconditionalassignments
    UInt8 opt_removeemptyloops; // 0x0ff #pragma opt_removeemptyloops
    UInt8 opt_alwaysdumpopts; // 0x100 #pragma opt_alwaysdumpopts
    UInt8 opt_rotateloops; // 0x101 #pragma opt_rotateloops
    UInt8 opt_optimizenonregaccess; // 0x102 #pragma opt_optimizenonregaccess
    UInt8 opt_movepostops; // 0x103 #pragma opt_movepostops
    UInt8 opt_findoptimalunrollfactor; // 0x104 #pragma opt_findoptimalunrollfactor
    UInt8 opt_findoptimalvectorunrollfactor; // 0x105 #pragma opt_findoptimalvectorunrollfactor
    UInt8 opt_unrollpostloop; // 0x106 #pragma opt_unrollpostloop
    UInt8 opt_unrollvectorpostloop; // 0x107 #pragma opt_unrollvectorpostloop
    UInt8 opt_createvectortemps; // 0x108 #pragma opt_createvectortemps
    UInt8 opt_unpromotetypes; // 0x109 #pragma opt_unpromotetypes
    UInt8 opt_dumptypes; // 0x10a #pragma opt_dumptypes
    UInt8 opt_scalarizebitfields; // 0x10b #pragma opt_scalarizebitfields
    UInt8
        opt_propagatemultiplydivideassignments; // 0x10c #pragma opt_propagatemultiplydivideassignments
    UInt8 opt_moveinvariantsinaddressexpr; // 0x10d #pragma opt_moveinvariantsinaddressexpr
    UInt8 opt_convertfpconsts; // 0x10e #pragma opt_convertfpconsts
    UInt8 opt_markcounterloops; // 0x10f #pragma opt_markcounterloops
    UInt8 opt_markvariablecounterloops; // 0x110 #pragma opt_markvariablecounterloops
    UInt8 opt_pulloutconstants; // 0x111 #pragma opt_pulloutconstants
    UInt8 opt_defineargorder; // 0x112 #pragma opt_defineargorder
    UInt8
        opt_useexpressioncostswhenlinearizingassignments; // 0x113 #pragma opt_useexpressioncostswhenlinearizingassignments
    UInt8 opt_intelcompareoplinearizationhack; // 0x114 #pragma opt_intelcompareoplinearizationhack
    UInt8 opt_rearrangemultiplesubscripts; // 0x115 #pragma opt_rearrangemultiplesubscripts
    UInt8 opt_returnloopdepthinstatementvalue; // 0x116 #pragma opt_returnloopdepthinstatementvalue
    UInt8 opt_marknonregtemps; // 0x117 #pragma opt_marknonregtemps
    UInt8 opt_addgotounrolledlooptest; // 0x118 #pragma opt_addgotounrolledlooptest
    UInt8
        opt_addtogetherconstantpartsoftreeexpressions; // 0x119 #pragma opt_addtogetherconstantpartsoftreeexpressions
    UInt8 opt_propagateequivalentscalartypes; // 0x11a #pragma opt_propagateequivalentscalartypes
    UInt8 opt_unpromoteenumtointconversions; // 0x11b #pragma opt_unpromoteenumtointconversions
    UInt8 opt_unpromotemultipliestochartype; // 0x11c #pragma opt_unpromotemultipliestochartype
    UInt8 opt_dospecialmultiplyunpromotion; // 0x11d #pragma opt_dospecialmultiplyunpromotion
    UInt8
        opt_docrossconversionofinductionreference; // 0x11e #pragma opt_docrossconversionofinductionreference
    UInt8
        opt_intrinsicfunctioncallscanhavesideeffects; // 0x11f #pragma opt_intrinsicfunctioncallscanhavesideeffects
    UInt8
        opt_collapselogicalselectionintobittest; // 0x120 #pragma opt_collapselogicalselectionintobittest
    UInt8
        opt_collapselogicalselectionintobittest_uselonglong; // 0x121 #pragma opt_collapselogicalselectionintobittest_uselonglong
    UInt8 opt_reverseloops; // 0x122 #pragma opt_reverseloops
    UInt8 opt_foldconstants; // 0x123 #pragma opt_foldconstants
    UInt8 opt_optimizecontrolflow; // 0x124 #pragma opt_optimizecontrolflow
    UInt8 opt_serializeassignments; // 0x125 #pragma opt_serializeassignments
    UInt8 opt_branchlessexpensivethandiv; // 0x126 #pragma opt_branchlessexpensivethandiv
    UInt8 opt_repositioncode; // 0x127 #pragma opt_repositioncode
    UInt8 opt_decomposeaggregates; // 0x128 #pragma opt_decomposeaggregates
    UInt8 opt_recomposeaggregates; // 0x129 #pragma opt_recomposeaggregates
    UInt8 opt_scalarizeliveranges; // 0x12a #pragma opt_scalarizeliveranges
#if COPTS_B145_FIELDS
    UInt8 opt_constnonchanging; // 0x12b #pragma opt_constnonchanging
#endif
    UInt8 filesyminfo; // 0x12c #pragma sym
    UInt8 symstringtypes; // 0x12d #pragma symstringtypes
    UInt8 unknown12E[2]; // 0x12e unknown (2 bytes)
    UInt8 unknown130[1]; // 0x130 unknown (1 bytes)
    Boolean absolutepath; // 0x131 byte 5 of the PSP Linker Panel (symfullpath in 2.4.7)
    UInt8 mips_option132; // 0x132 from the PSP MIPS CodeGen panel
    UInt8 unknown133[1]; // 0x133 unknown (1 bytes)
    CWDataType appltype; // 0x134 'CWIE'
    CWDataType headtype; // 0x138 'MMCH'
    CWDataType texttype; // 0x13c 'TEXT'
    struct HashNameNode* cursegmentname; // 0x140 last field, placement unverified
};
#endif
#else
struct CompilerLinkerOptions {
    UInt8 littleendian;
    SInt16 processor;
    SInt8 scheduling;
    UInt8 schedule_factor;
    unsigned char debuglisting;
    char profile;
    Boolean traceback;
    char disable_registers;
    UInt8 fp_contract;
    UInt8 no_register_save_helpers;
    Boolean unroll_speculative;
    SInt16 unroll_instr_limit;
    SInt16 unroll_factor_limit;
    UInt8 altivec_model;
    UInt8 altivec_vrsave;
    UInt8 function_align;
    char cats;
    char force_cats;
    SInt32 sdata_threshold;
    int sdata2_threshold;
    UInt8 pool_data;
    UInt8 common;
    char use_fp;
    Boolean soft_float;
    UInt8 codegen_pic;
    UInt8 full_dwarf;
    char no_comment_records;
    SInt8 rel109_offset;
    struct ObjGenSection* textSection;
    struct ObjGenSection* dataSection;
    struct ObjGenSection* constSection;
    struct ObjGenSection* sdataSection;
    struct ObjGenSection* sconstSection;
    SInt32 sectionHeaderTableSize;
    struct SectionSymbolAttributes** sectionHeaderTable;
    struct InterruptList* interruptList;
    struct InterruptGenerationRecord* interruptOptions;
    UInt8 incompatible_return_small_structs;
    Boolean create_file_object;
    UInt8 incompatible_sfpe_double_params;
    UInt8 ibm_stackframe;
    UInt8 gen_isel;
    UInt8 gen_fsel;
    UInt8 gecko_float_typecons;
    UInt8 disable_vector_frame;
    UInt8 opt_bcc_lr_ctr;
    UInt8 use_lmw_stmw;
    char report_heap_info;
    UInt8 misaligned_mem_access;
    UInt8 switch_tables;
    UInt8 prepare_compress;
    char min_struct_alignment;
    UInt8 unsafe_global_reg_vars;
    UInt8 ignore_global_reg_vars;
    UInt32 bc_range;
    UInt8 gprfloatcopy;
#if VERSION >= VERSION_GC_2_5
    UInt8 old_style_bitfields;
#endif
    Boolean asmsemicolcomment;
    Boolean asmpoundcomment;
#if VERSION >= VERSION_GC_2_5
    UInt8 unknown66[2];
#endif
    StringPtr oldprefixname;
    SInt16 inlinelevel;
    SInt32 inlinemaxsize;
    SInt32 inlinemaxtotalsize;
    UInt8 inline_bottom_up;
    UInt8 cplusplus;
    UInt8 ecplusplus;
    UInt8 objective_c;
    SInt8 objc_strict;
    char ARMconform;
    char ARMscoping;
    Boolean checkprotos;
    char trigraphs;
    UInt8 onlystdkeywords;
    UInt8 enumsalwaysint;
    UInt8 ANSIstrict;
    UInt8 mpwc_relax;
    UInt8 mpwc_newline;
    Boolean ignore_oldstyle;
    Boolean cpp_extensions;
    UInt8 pointercast_lvalue;
    char RTTI;
    UInt8 delete_exception;
    Boolean test_dummy;
    Boolean oldalignment;
    UInt8 unsigned_char;
    char multibyteaware;
    UInt8 auto_inline;
    UInt8 defer_codegen;
    UInt8 direct_to_som;
    UInt8 som_env_check;
    UInt8 som_call_optimize;
    UInt8 booltruefalse;
    Boolean old_enum_mangler;
    UInt8 longlong;
    UInt8 longlong_enums;
    Boolean no_tfuncinline;
    UInt8 always_vdispatch;
    char flat_include;
    char syspath_once;
    char always_import;
    UInt8 simple_class_byval;
    char wchar_type;
    UInt8 vbase_ctor_offset;
    char vbase_abi_v2;
    char def_inherited;
    UInt8 template_patch;
    UInt8 template_friends;
    Boolean faster_pch_gen;
    UInt8 array_new_delete;
    UInt8 dollar_identifiers;
    Boolean def_inline_tfuncs;
    UInt8 arg_dep_lookup;
    char simple_prepdump;
    char line_prepdump;
    UInt8 fullpath_prepdump;
    Boolean old_mtemplparser;
    UInt8 suppress_init_code;
    Boolean reverse_bitfields;
    UInt8 c9x;
    Boolean float_constants;
    Boolean no_static_dtors;
    Boolean longlong_prepeval;
    UInt8 const_strings;
    Boolean dumpir;
    UInt8 experimental;
    UInt8 gcc_extensions;
    Boolean stdc_fp_contract;
    Boolean stdc_fenv_access;
    Boolean stdc_cx_limitedr;
    UInt8 old_argmatch;
    char optEH;
    Boolean optEH2;
    Boolean new_mangler;
    Boolean fullpath_file;
    Boolean microsoft_EH;
    Boolean no_ansi_lib_builtin;
    char warningerrors;
    char pedantic;
    UInt8 checkprecompflags;
    Boolean supress_warnings;
    Boolean warn_illpragma;
    UInt8 warn_emptydecl;
    Boolean warn_possunwant;
    char warn_unusedvar;
    char warn_unusedarg;
    UInt8 warn_extracomma;
    Boolean warn_hidevirtual;
    char warn_largeargs;
    Boolean warn_implicitconv;
    UInt8 warn_notinlined;
    SInt8 warn_structclass;
    Boolean warn_padding;
    Boolean warn_no_side_effect;
    Boolean warn_resultnotused;
    UInt8 warn_ptr_int_conv;
    UInt8 warn_uninitializedvar;
    signed char structalignment;
    UInt8 alignarraymembers;
    SInt8 dont_reuse_strings;
    UInt8 poolstrings;
    UInt8 explicit_zero_data;
    UInt8 readonly_strings;
    UInt8 exceptions;
    Boolean dddummy;
    UInt8 dontinline;
    UInt8 alwaysinline;
    char peephole;
    Boolean globaloptimizer;
    UInt8 sideeffects;
    UInt8 cfm_internal;
    UInt8 cfm_import;
    UInt8 cfm_export;
    UInt8 cfm_lib_export;
    char nosyminline;
    char force_active;
    unsigned char block_assign;
    Boolean has8bytebitfields;
    SInt8 optimizationlevel;
    UInt8 optimizesize;
    UInt8 optimizewithasm;
    UInt8 crippled;
    UInt8 commonsubs;
    UInt8 loopinvariants;
    UInt8 propagation;
    UInt8 deadstore;
    UInt8 strengthreduction;
    UInt8 strengthreductionstrict;
    UInt8 deadcode;
    UInt8 lifetimes;
    UInt8 logopts;
    UInt8 unrolling;
    Boolean vectorizeloops;
    UInt8 multiplepasses;
    UInt8 opt_pointer_analysis;
    UInt8 opt_pointer_analysis_mode;
    signed char unrollfactor;
    SInt8 unrollinstrfactor;
    UInt8 filesyminfo;
    UInt8 unknownfd;
    char dwarf_siblings;
    UInt8 dwarf_relocations;
    Boolean absolutepath;
    CWDataType appltype;
    CWDataType headtype;
    CWDataType texttype;
    struct HashNameNode* cursegmentname;
};
#endif
#pragma pack(pop)

struct ParserTryBlock {
    struct ParserTryBlock* next;
    jmp_buf jmpbuf;
    NameSpace* cscope_current;
    struct TypeClass* cscope_currentclass;
    Object* cscope_currentfunc;
    TemplStack* ctempl_curinstance;
    struct TStreamElement* cerror_locktoken;
    Boolean cscope_is_member_func;
};

typedef struct CallbackAction {
    struct CallbackAction* next;
    Object* obj;
    struct TypeClass* tclass;
} CallbackAction;

extern FileOffsetInfo cparser_fileoffset;
extern struct TStreamElement symdecltoken;
extern ParserTryBlock* trychain;
extern TypeStruct ptmstruct;
extern TypeStruct catchinfostruct;
extern Boolean in_assembler;
extern Boolean illegalimplicitconversion;
extern Boolean in_func_arglist;
extern NameSpaceName* newp_fobj;
extern NameSpaceName* newa_fobj;
extern NameSpaceName* delp_fobj;
extern NameSpaceName* dela_fobj;
extern Object* newh_func;
extern Object* delh_func;
extern Object* copy_func;
extern Object* clear_func;
extern Object* Rgtid_func;
extern Object* Rdync_func;
extern Object* rt_ptmf_cast;
extern Object* rt_ptmf_cmpr;
extern Object* rt_ptmf_test;
extern Object* rt_ptmf_call;
extern Object* rt_ptmf_scall;
extern Object* rt_ptmf_call4;
extern Object* rt_ptmf_scall4;
extern Object* rt_ptmf_null;
extern Object* rt_som_new;
extern Object* rt_som_newcheck;
extern Object* rt_som_check;
extern Object* rt_som_glue1;
extern Object* rt_som_glue2;
extern Object* rt_som_glue3;
extern Object* carr_func;
extern Object* cnar_func;
extern Object* darr_func;
extern Object* dnar_func;
extern Object* dnar3_func;
extern Object* Xgreg_func;
extern Object* Xthrw_func;
extern Object* Xicth_func;
extern Object* Xecth_func;
extern Object* Xunex_func;
extern CompilerLinkerOptions copts;
#define COPTS_T copts // 2.3.3 reads part of copts through COPTS_T (copts_tail)
#if MWCCPSP
// 2.4.7 options that mwccpsp 3.0.1 does not have, or whose place in the
// 0x144-byte struct is not known yet. Shared code reads them from here (all
// zero: "option off"); a function that does will not match until the option
// is located.
typedef struct CompilerLinkerOptionsGone {
    UInt8 ARMconform;
    UInt8 altivec_model;
    UInt8 incompatible_sfpe_double_params;
    UInt8 objective_c;
    UInt8 soft_float;
    UInt8 objc_strict;
    UInt8 create_file_object;
    UInt8 disable_registers;
    UInt8 disable_vector_frame;
    UInt8 force_cats;
    UInt8 fp_contract;
    UInt8 gecko_float_typecons;
    UInt8 gprfloatcopy;
    UInt8 ibm_stackframe;
    UInt8 ignore_global_reg_vars;
    UInt8 incompatible_return_small_structs;
    UInt8 misaligned_mem_access;
    UInt8 no_register_save_helpers;
    UInt8 old_style_bitfields;
    UInt8 opt_bcc_lr_ctr;
    UInt8 pool_data;
    UInt8 prepare_compress;
    UInt8 profile;
    UInt8 schedule_factor;
    UInt8 switch_tables;
    UInt8 unsafe_global_reg_vars;
    UInt8 use_fp;
    UInt8 use_lmw_stmw;
    SInt16 processor;
} CompilerLinkerOptionsGone;
extern CompilerLinkerOptionsGone copts_gone;
// nothing sets these (3.0.1 has no such options), so they are constant
// zero: the code that tested them compiles away as in the original
#define COPTS_GONE(f) (0)

#endif
extern GList name_mangle_list;
extern HashNameNode* no_name_node;
extern HashNameNode* temp_argument_name;
extern HashNameNode* this_name_node;
extern HashNameNode* self_name_node;
extern HashNameNode* vptr_name_node;
extern CallbackAction* callbackactions;
extern Boolean fatalerrors;
extern Boolean anyerrors;
extern jmp_buf errorreturn;
extern char string[256];

extern Type sttemplexpr;
extern Type stillegal;
extern Type stvoid;
extern TypePointer void_ptr;
extern TypeFunc rt_func;

#ifdef __MWERKS__
#define ORIGINAL_ADDRESS(ptr) ((UInt32)(ptr))
#define TYPE_INTEGRAL_UNCHECKED(ty) (TYPE_INTEGRAL(ty)->integral)
#else
#define ORIGINAL_ADDRESS(ptr) CParser_OriginalAddress(ptr)
#define TYPE_INTEGRAL_UNCHECKED(ty) CParser_UncheckedIntegral(TYPE(ty))
extern UInt32 CParser_OriginalAddress(const void* ptr);
extern UInt8 CParser_UncheckedIntegral(Type* type);
#endif

enum {
    ATOM_VOID = 1,
    ATOM_CHAR,
    ATOM_UCHAR,
    ATOM_WCHAR,
    ATOM_SHORT,
    ATOM_USHORT,
    ATOM_INT,
    ATOM_UINT,
    ATOM_LONG,
    ATOM_ULONG,
    ATOM_LONGLONG,
    ATOM_ULONGLONG,
#if MWCCPSP
    ATOM_INT128, // 3.0.1: a 16-byte integer (stint128)
#endif
    ATOM_FLOAT,
    ATOM_SHORTDOUBLE,
    ATOM_DOUBLE,
    ATOM_LONGDOUBLE
};

extern Object* CParser_NewRTFunc(Type* rettype, HashNameNode* name, UInt8 kind, int argcount, ...);
extern Boolean CParser_IsPublicRuntimeObject(Object* obj);
extern Boolean CParser_ReInitRuntimeObjects(Boolean is_precompiler);
extern void CParser_Setup(void);
extern void CParser_Cleanup(void);
#if MWCCPSP
extern void CParser_FreeLocalHeap(void);
#endif
extern short GetPrec(short token);
#if MWCCPSP
// 3.0.1 can also hand back a conversion operator's type and qualifiers
extern Boolean CParser_ParseOperatorName(
    short* token,
    Boolean allowConversion,
    Boolean parseConversionType,
    Type** conversionType,
    UInt32* conversionQual
);
#define CPARSER_PARSEOPNAME(token, a, b) CParser_ParseOperatorName(token, a, b, NULL, NULL)
#else
extern Boolean CParser_ParseOperatorName(
    short* token, Boolean allowConversion, Boolean parseConversionType
);
#endif
extern SInt32 CParser_GetUniqueID(void);
extern void CParser_PrintUniqueID(char* buf);
extern void CParser_SetUniqueID(SInt32 id);
extern HashNameNode* CParser_GetUniqueName(void);
extern HashNameNode* CParser_NameConcat(const char* a, const char* b);
extern HashNameNode* CParser_AppendUniqueName(char* prefix);
extern HashNameNode* CParser_AppendUniqueNameFile(char* prefix);
extern Boolean IsTempName(HashNameNode* name);
extern void CParser_UpdateObject(Object* object, DeclInfo* declinfo);
extern Object* CParser_NewObject(DeclInfo* declinfo);
extern Object* CParser_NewLocalDataObject(DeclInfo* declinfo, Boolean add_to_locals);
extern Object* CParser_NewGlobalDataObject(DeclInfo* declinfo);
extern Object* CParser_NewCompilerDefDataObject(void);
extern Object* CParser_NewFunctionObject(DeclInfo* declinfo);
extern Object* CParser_NewCompilerDefFunctionObject(void);
extern Object* CParser_NewAliasObject(Object* object, SInt32 offset);
extern FuncArg* CParser_NewFuncArg(void);
extern Type* atomtype(void);
extern Object* CParser_FindDeallocationObject(
    Type* type, FuncArg* args, Boolean isArray, Boolean isGlobal, Boolean* includeSize
);
extern short is_memberpointerequal(Type* a, Type* b);
extern short is_typeequal(const Type* a, const Type* b);
extern short iscpp_typeequal(const Type* a, const Type* b);
extern short CParser_CompareArgLists(FuncArg* a, FuncArg* b);
#if MWCCPSP
extern Boolean oldstylecompatible(const FuncArg* arg);
#endif
extern Boolean is_arglistsame(const FuncArg* a, const FuncArg* b);
extern short is_typesame(const Type* a, const Type* b);
extern Type* CParser_GetBoolType(void);
extern Type* CParser_GetWCharType(void);
extern short CParser_GetOperator(ENodeType t);
extern Boolean CParser_IsMoreCVQualified(UInt32 a, UInt32 b);
extern Boolean CParser_IsSameOrMoreCVQualified(UInt32 a, UInt32 b);
extern Boolean is_unsigned(Type* type);
extern StructMember* ismember(TypeStruct* tstruct, HashNameNode* name);
extern void appendmember(TypeStruct* tstruct, StructMember* member);
extern Boolean isdeclaration(
    UInt8 scanDeclarator, UInt8 requireName, UInt8 isNewExpression, short token
);
extern Boolean islookaheaddeclaration(void);
extern Type* CParser_ParseTypeID(UInt32* qual, Boolean* isTemplateName);
extern Boolean CParser_TryParamList(Boolean stopAtComma);
extern Type* CParser_RemoveTopMostQualifiers(Type* type, UInt32* qual);
extern UInt32 CParser_GetTypeQualifiers(Type* type, UInt32 qual);
extern UInt32 CParser_GetCVTypeQualifiers(Type* type, UInt32 qual);
#if VERSION >= VERSION_GC_2_5
extern Boolean CParser_IsReadOnly(Type* type, UInt32 qual);
#endif
extern Boolean CParser_IsConst(Type* type, UInt32 qual);
extern Boolean CParser_IsVolatile(const Type* type, UInt32 qual);
extern Boolean is_const_object(Object* obj);
#if MWCCPSP
extern Boolean CParser_IsDataObject(Object* obj);
#endif
extern Boolean is_volatile_object(Object* obj);
extern Boolean CParserIsConstExpr(ENode* expr);
extern Boolean CParserIsVolatileExpr(ENode* expr);
extern Boolean CParser_HasInternalLinkage(const Object* obj);
extern Boolean CParser_HasInternalLinkage2(const Object* obj);
extern Boolean CParser_IsVirtualFunction(const Object* obj, TypeClass** tclass, SInt32* index);
extern Boolean is_pascal_object(Object* obj);
extern void CParser_ParseAttribute(Type* type, DeclInfo* declinfo);
extern void CParser_ParseDeclSpec(DeclInfo* declinfo, Boolean unused);
#if MWCCPSP
extern Boolean CParser_CheckTemplateClassUsage(TypeClass* tclass, Boolean reportError);
#define CPARSER_CHECKTEMPLCLASSUSAGE(t, r) CParser_CheckTemplateClassUsage(TYPE_CLASS(t), r)
#else
extern Boolean CParser_CheckTemplateClassUsage(TemplClass* tmclass, Boolean reportError);
#endif
extern void CParser_GetDeclSpecs(DeclInfo* di, Boolean resolveMembers);
extern void CParser_RegisterNonGlobalClass(TypeClass* tclass);
extern void CParser_RegisterSingleExprFunction(Object* func, ENode* expr);
extern void CParser_RegisterDummyCtorFunction(Object* func, Object* obj);
extern Boolean CParser_IsAnonymousUnion(DeclInfo* di, Boolean allowStruct);
extern void CParser_CheckAnonymousUnion(DeclInfo* di, Boolean isLocal);
extern void CParser_NewCallBackAction(Object* obj, TypeClass* tclass);
extern void CParser_NewClassAction(TypeClass* tclass);
extern void CParser_CallBackAction(Object* obj);
extern Object* CParser_ParseObject(void);
extern void CParser_ParseGlobalDeclaration(void);
extern void cparser(void);

#ifdef __cplusplus
}
#endif

#endif
#endif
