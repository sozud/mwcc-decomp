#include "compiler/mwcc_core.h"
#include "compiler/CPrep.h"
#if MWCC_ARM
#include "arm/CPreprocessor.h"
#endif
#include "compiler/IroPointerAnalysis.h"
#include "compiler/IrOptimizer.h"
#include "compiler/CBrowse.h"
#include "compiler/CError.h"
#include "compiler/CException.h"
#include "compiler/CInt64.h"
#include "compiler/CMachine.h"
#include "compiler/CodeGen.h"
#include "compiler/CompilerTools.h"
#include "compiler/CParser.h"
#include "compiler/CPrec.h"
#include "compiler/CPreprocess.h"
#include "compiler/CPrepTokenizer.h"
#include "compiler/CScope.h"
#include "compiler/CSOM.h"
#include "compiler/FuncLevelAsmPPC.h"
#include "compiler/objects.h"
#include "compiler/ObjGen_PPC_EABI.h"
#include "compiler/scopes.h"
#include "compiler/tokens.h"
#include "compiler/types.h"
#include "compiler/win32.h"
#include "driver/CCompiler.h"
#include "driver/CLDependencies.h"
#include "driver/COSToolsCLT.h"
#include "driver/CWPlugins.h"
#include "driver/CWPluginsPrivate.h"
#include "driver/DropInCompilerLinker.h"
#include "driver/oslib.h"
#include <ctype.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if MWCC_OLD_LATE
extern void IRO_InitializeAllocators(void);
extern void IRO_TerminateAllocators(void);
#endif

#if !MWCCPSP || MWCC_ARM // 3.0.1: natural alignment (CPrep_PushOption allocates 12 bytes)
#pragma pack(2)
#endif
typedef struct COptsPush {
    struct COptsPush* next;
    CompilerLinkerOptions opts;
} COptsPush;
typedef struct COptPush {
    struct COptPush* next;
    SInt32 id;
    Boolean pushed;
    UInt8 value;
} COptPush;
typedef struct IfStack {
    struct CPrepFileInfo* file;
    SInt32 pos;
    SInt16 state;
} IfStack;
typedef struct PrepValue {
    CInt64 val;
    char is_unsigned;
} PrepValue;
typedef struct PackStack {
    struct HashNameNode* identifier;
    SInt16 align_mode;
} PackStack;
typedef struct CompilerOption {
    char* name;
    short bits;
} CompilerOption;
typedef struct CPrepFileInfoList {
    struct CPrepFileInfoList* next;
    struct CPrepFileInfo* fileinfo;
} CPrepFileInfoList;

enum {
    IfState_Active = 0,
    IfState_Searching = 1,
    IfState_ElseActive = 2,
    IfState_Done = 3,
    IfState_ElseDone = 4
};

// clang-format off
#if MWCCPS2 && MWCCPSP_NATIVE
// the native PS2 build's table is b210's, generated from mwccps2.exe
// (src/native/ps2/compileroptions.c)
extern CompilerOption compileroptions[];
#elif MWCCPSP
// The 3.0.1 table, extracted from mwccpsp.exe in order.
CompilerOption compileroptions[] = {
    "little_endian", OPT_FLAG_NOPRAGMA | OPT_OFFSET(littleendian),
    "longlong", OPT_OFFSET(longlong),
    "fp_library", OPT_OFFSET(fp_library),
    "debug_listing", OPT_OFFSET(debuglisting),
    "interrupt", OPT_OFFSET(interrupt),
    "inline_intrinsics", OPT_OFFSET(inline_intrinsics),
    "far_call", OPT_OFFSET(far_call),
    "peephole", OPT_OFFSET(peephole),
    "schedule", OPT_OFFSET(schedule),
    "tailcall", OPT_OFFSET(tailcall),
    COPTS_B210_OPTION("late_conditional_move", late_conditional_move)
    "conditional_move", OPT_OFFSET(conditional_move),
    "gencvtcheck", OPT_OFFSET(gencvtcheck),
    "trunc", OPT_OFFSET(trunc),
    "prefetch", OPT_OFFSET(prefetch),
    "sqrt", OPT_OFFSET(sqrt),
    "floatsp32", OPT_OFFSET(floatsp32),
    "nofpregforblkmv", OPT_OFFSET(nofpregforblkmv),
    "divbyzerocheck", OPT_OFFSET(divbyzerocheck),
    "nomacro", OPT_OFFSET(nomacro),
    "warn_inlineasm", OPT_OFFSET(warn_inlineasm),
    COPTS_B210_OPTION("no_branch_likely", no_branch_likely)
    COPTS_B210_OPTION("debug_1", debug_1)
    COPTS_B210_OPTION("debug_2", debug_2)
    COPTS_B210_OPTION("debug_3", debug_3)
    COPTS_B210_OPTION("debug_4", debug_4)
    COPTS_B210_OPTION("debug_5", debug_5)
    COPTS_B210_OPTION("int_multiply_add", int_multiply_add)
    "cats", OPT_OFFSET(cats),
#if PSP_BEFORE(201)
    // b192: three of the MIPS panel's bytes are pragmas too (as in the PS2 builds)
    "usefloatacc", OPT_OFFSET(mips_option3C),
    "padloop", OPT_OFFSET(mips_option3D),
    "dividefix", OPT_OFFSET(mips_option3B),
#endif
    COPTS_B151_OPTION("mwabi_bitfields", mwabi_bitfields)
    "fastmath", OPT_OFFSET(fastmath),
    "volatileasm", OPT_OFFSET(volatileasm),
    COPTS_B95_OPTION("memoryrewrite", memoryrewrite)
    "asmsemicolcomment", OPT_OFFSET(asmsemicolcomment),
    "asmpoundcomment", OPT_OFFSET(asmpoundcomment),
    "cplusplus", OPT_OFFSET(cplusplus),
    "ecplusplus", OPT_OFFSET(ecplusplus),
    "ARM_scoping", OPT_OFFSET(ARMscoping),
    "require_prototypes", OPT_OFFSET(checkprotos),
    "trigraphs", OPT_OFFSET(trigraphs),
    "only_std_keywords", OPT_OFFSET(onlystdkeywords),
    "enumsalwaysint", OPT_OFFSET(enumsalwaysint),
    "ANSI_strict", OPT_OFFSET(ANSIstrict),
    "mpwc_relax", OPT_OFFSET(mpwc_relax),
    "mpwc_newline", OPT_OFFSET(mpwc_newline),
    "ignore_oldstyle", OPT_OFFSET(ignore_oldstyle),
    "cpp_extensions", OPT_OFFSET(cpp_extensions),
    "pointercast_lvalue", OPT_OFFSET(pointercast_lvalue),
    "RTTI", OPT_OFFSET(RTTI),
    "delete_exception", OPT_OFFSET(delete_exception),
    "oldalignment", OPT_OFFSET(oldalignment),
    "multibyteaware", OPT_OFFSET(multibyteaware),
    "unsigned_char", OPT_OFFSET(unsigned_char),
    "auto_inline", OPT_OFFSET(auto_inline),
    "inline_bottom_up", OPT_OFFSET(inline_bottom_up),
    "inline_bottom_up_once", OPT_OFFSET(inline_bottom_up_once),
    "defer_codegen", OPT_OFFSET(defer_codegen),
    "direct_to_som", OPT_OFFSET(direct_to_som),
    "SOMCheckEnvironment", OPT_OFFSET(som_env_check),
    "SOMCallOptimization", OPT_OFFSET(som_call_optimize),
    "bool", OPT_OFFSET(booltruefalse),
    "_Bool", OPT_OFFSET(booltruefalse),
    "longlong_enums", OPT_OFFSET(longlong_enums),
    "no_tfuncinline", OPT_OFFSET(no_tfuncinline),
    "flat_include", OPT_OFFSET(flat_include),
    "syspath_once", OPT_OFFSET(syspath_once),
    "always_import", OPT_OFFSET(always_import),
    "simple_class_byval", OPT_OFFSET(simple_class_byval),
    "wchar_type", OPT_OFFSET(wchar_type),
    "vbase_ctor_offset", OPT_OFFSET(vbase_ctor_offset),
    "vbase_abi_v2", OPT_OFFSET(vbase_abi_v2),
    "def_inherited", OPT_OFFSET(def_inherited),
    "template_patch", OPT_OFFSET(template_patch),
    "template_friends", OPT_OFFSET(template_friends),
    "faster_pch_gen", OPT_OFFSET(faster_pch_gen),
    "array_new_delete", OPT_OFFSET(array_new_delete),
    "dollar_identifiers", OPT_OFFSET(dollar_identifiers),
    "def_inline_tfuncs", OPT_OFFSET(def_inline_tfuncs),
    "arg_dep_lookup", OPT_OFFSET(arg_dep_lookup),
    "simple_prepdump", OPT_OFFSET(simple_prepdump),
    "line_prepdump", OPT_OFFSET(line_prepdump),
    "fullpath_prepdump", OPT_OFFSET(fullpath_prepdump),
    "old_mtemplparser", OPT_OFFSET(old_mtemplparser),
    "suppress_init_code", OPT_OFFSET(suppress_init_code),
    "reverse_bitfields", OPT_OFFSET(reverse_bitfields),
    "c9x", OPT_OFFSET(c9x),
    "c99", OPT_OFFSET(c9x),
    "float_constants", OPT_OFFSET(float_constants),
    "no_static_dtors", OPT_OFFSET(no_static_dtors),
    "longlong_prepeval", OPT_OFFSET(longlong_prepeval),
    "const_strings", OPT_OFFSET(const_strings),
    "dumpir", OPT_OFFSET(dumpir),
    "experimental", OPT_OFFSET(experimental),
    "late_fixes", OPT_OFFSET(late_fixes),
    "gcc_extensions", OPT_OFFSET(gcc_extensions),
    "stdc_fp_contract", OPT_OFFSET(stdc_fp_contract),
    "stdc_fenv_access", OPT_OFFSET(stdc_fenv_access),
    "stdc_cx_limitedr", OPT_OFFSET(stdc_cx_limitedr),
    "old_argmatch", OPT_OFFSET(old_argmatch),
    "optEH", OPT_OFFSET(optEH),
    "optEH2", OPT_OFFSET(optEH2),
    "new_mangler", OPT_OFFSET(new_mangler),
    "parse_func_templ", OPT_OFFSET(parse_func_templ),
    "parse_mfunc_templ", OPT_OFFSET(parse_mfunc_templ),
    "old_depfunc_lookup", OPT_OFFSET(old_depfunc_lookup),
    "show_error_filestack", OPT_OFFSET(show_error_filestack),
    "defer_defarg_parsing", OPT_OFFSET(defer_defarg_parsing),
    "reg_class_allocs", OPT_OFFSET(reg_class_allocs),
    "old_pragma_once", OPT_OFFSET(old_pragma_once),
    "new_calldeduction", OPT_OFFSET(new_calldeduction),
    "fullpath_file", OPT_OFFSET(fullpath_file),
    "opt_classresults", OPT_OFFSET(opt_classresults),
    "ushort_wchar_t", (short)(OPT_FLAG_RECONFIGURE | OPT_OFFSET(ushort_wchar_t)),
    "microsoft_exceptions", (short)(OPT_FLAG_RECONFIGURE | OPT_OFFSET(microsoft_EH)),
    "microsoft_RTTI", OPT_OFFSET(microsoft_EH),
    "warning_errors", OPT_OFFSET(warningerrors),
    "access_errors", OPT_OFFSET(access_errors),
    "extended_errorcheck", OPT_OFFSET(pedantic),
    "check_header_flags", OPT_OFFSET(checkprecompflags),
    "suppress_warnings", OPT_OFFSET(supress_warnings),
    "warn_illpragma", OPT_OFFSET(warn_illpragma),
    "warn_emptydecl", OPT_OFFSET(warn_emptydecl),
    "warn_possunwant", OPT_OFFSET(warn_possunwant),
    "warn_unusedvar", OPT_OFFSET(warn_unusedvar),
    "warn_unusedarg", OPT_OFFSET(warn_unusedarg),
    "warn_extracomma", OPT_OFFSET(warn_extracomma),
    "warn_hidevirtual", OPT_OFFSET(warn_hidevirtual),
    "warn_largeargs", OPT_OFFSET(warn_largeargs),
    "warn_implicitconv", OPT_OFFSET(warn_implicitconv),
    "warn_impl_i2f_conv", OPT_OFFSET(warn_impl_i2f_conv),
    "warn_impl_f2i_conv", OPT_OFFSET(warn_impl_f2i_conv),
    "warn_impl_s2u_conv", OPT_OFFSET(warn_impl_s2u_conv),
    "warn_notinlined", OPT_OFFSET(warn_notinlined),
    "warn_structclass", OPT_OFFSET(warn_structclass),
    "warn_padding", OPT_OFFSET(warn_padding),
    "warn_no_side_effect", OPT_OFFSET(warn_no_side_effect),
    "warn_resultnotused", OPT_OFFSET(warn_resultnotused),
    "warn_ptr_int_conv", OPT_OFFSET(warn_ptr_int_conv),
    "warn_no_typename", OPT_OFFSET(warn_no_typename),
    "warn_filenamecaps", OPT_OFFSET(warn_filenamecaps),
    "warn_filenamecaps_system", OPT_OFFSET(warn_filenamecaps_system),
    "warn_no_explicit_virtual", OPT_OFFSET(warn_no_explicit_virtual),
    "warn_pch_portability", OPT_OFFSET(warn_pch_portability),
    "warn_uninitializedvar", OPT_OFFSET(warn_uninitializedvar),
    "warn_illunionmembers", OPT_OFFSET(warn_illunionmembers),
    "warn_undefmacro", OPT_OFFSET(warn_undefmacro),
    "align_array_members", OPT_OFFSET(alignarraymembers),
    "dont_reuse_strings", OPT_OFFSET(dont_reuse_strings),
    "pool_strings", OPT_OFFSET(poolstrings),
    "explicit_zero_data", OPT_OFFSET(explicit_zero_data),
    "readonly_strings", OPT_OFFSET(readonly_strings),
    "thread_safe_init", OPT_OFFSET(thread_safe_init),
    "opt_common_subs", OPT_OFFSET(commonsubs),
    "opt_loop_invariants", OPT_OFFSET(loopinvariants),
    "opt_propagation", OPT_OFFSET(propagation),
    "opt_unroll_loops", OPT_OFFSET(unrolling),
    "opt_lifetimes", OPT_OFFSET(lifetimes),
    "opt_strength_reduction", OPT_OFFSET(strengthreduction),
    "opt_strength_reduction_strict", OPT_OFFSET(strengthreductionstrict),
    "opt_dead_code", OPT_OFFSET(deadcode),
    "opt_dead_assignments", OPT_OFFSET(deadstore),
    "opt_vectorize_loops", OPT_OFFSET(vectorizeloops),
    "opt_pointer_analysis", OPT_OFFSET(opt_pointer_analysis),
    "opt_scalarize", OPT_OFFSET(opt_scalarize),
    "opt_prelinearize", OPT_OFFSET(opt_prelinearize),
    "opt_treetransformation", OPT_OFFSET(opt_treetransformation),
    "opt_arithtransformation", OPT_OFFSET(opt_arithtransformation),
    "opt_rebuildconditionals", OPT_OFFSET(opt_rebuildconditionals),
    "opt_rebuildconditionals", OPT_OFFSET(opt_rebuildconditionals),
    "opt_rebuildconditionals", OPT_OFFSET(opt_rebuildconditionals),
    "opt_rebuildlogicals", OPT_OFFSET(opt_rebuildlogicals),
    "opt_generateconditionalassignments", OPT_OFFSET(opt_generateconditionalassignments),
    "opt_removeemptyloops", OPT_OFFSET(opt_removeemptyloops),
    "opt_alwaysdumpopts", OPT_OFFSET(opt_alwaysdumpopts),
    "opt_rotateloops", OPT_OFFSET(opt_rotateloops),
    "opt_optimizenonregaccess", OPT_OFFSET(opt_optimizenonregaccess),
    "opt_movepostops", OPT_OFFSET(opt_movepostops),
    "opt_findoptimalunrollfactor", OPT_OFFSET(opt_findoptimalunrollfactor),
    "opt_findoptimalvectorunrollfactor", OPT_OFFSET(opt_findoptimalvectorunrollfactor),
    "opt_unrollpostloop", OPT_OFFSET(opt_unrollpostloop),
    "opt_unrollvectorpostloop", OPT_OFFSET(opt_unrollvectorpostloop),
    "opt_createvectortemps", OPT_OFFSET(opt_createvectortemps),
    "opt_unpromotetypes", OPT_OFFSET(opt_unpromotetypes),
    "opt_dumptypes", OPT_OFFSET(opt_dumptypes),
    "opt_scalarizebitfields", OPT_OFFSET(opt_scalarizebitfields),
    "opt_propagatemultiplydivideassignments", OPT_OFFSET(opt_propagatemultiplydivideassignments),
    "opt_moveinvariantsinaddressexpr", OPT_OFFSET(opt_moveinvariantsinaddressexpr),
    "opt_convertfpconsts", OPT_OFFSET(opt_convertfpconsts),
    "opt_markcounterloops", OPT_OFFSET(opt_markcounterloops),
    "opt_markvariablecounterloops", OPT_OFFSET(opt_markvariablecounterloops),
    "opt_pulloutconstants", OPT_OFFSET(opt_pulloutconstants),
    "opt_defineargorder", OPT_OFFSET(opt_defineargorder),
    "opt_useexpressioncostswhenlinearizingassignments", OPT_OFFSET(opt_useexpressioncostswhenlinearizingassignments),
    "opt_intelcompareoplinearizationhack", OPT_OFFSET(opt_intelcompareoplinearizationhack),
    "opt_rearrangemultiplesubscripts", OPT_OFFSET(opt_rearrangemultiplesubscripts),
    "opt_returnloopdepthinstatementvalue", OPT_OFFSET(opt_returnloopdepthinstatementvalue),
    "opt_marknonregtemps", OPT_OFFSET(opt_marknonregtemps),
    "opt_addgotounrolledlooptest", OPT_OFFSET(opt_addgotounrolledlooptest),
    "opt_addtogetherconstantpartsoftreeexpressions", OPT_OFFSET(opt_addtogetherconstantpartsoftreeexpressions),
    "opt_propagateequivalentscalartypes", OPT_OFFSET(opt_propagateequivalentscalartypes),
    "opt_unpromoteenumtointconversions", OPT_OFFSET(opt_unpromoteenumtointconversions),
    "opt_unpromotemultipliestochartype", OPT_OFFSET(opt_unpromotemultipliestochartype),
    "opt_dospecialmultiplyunpromotion", OPT_OFFSET(opt_dospecialmultiplyunpromotion),
    "opt_docrossconversionofinductionreference", OPT_OFFSET(opt_docrossconversionofinductionreference),
    "opt_intrinsicfunctioncallscanhavesideeffects", OPT_OFFSET(opt_intrinsicfunctioncallscanhavesideeffects),
    "opt_collapselogicalselectionintobittest", OPT_OFFSET(opt_collapselogicalselectionintobittest),
    "opt_collapselogicalselectionintobittest_uselonglong", OPT_OFFSET(opt_collapselogicalselectionintobittest_uselonglong),
    "opt_reverseloops", OPT_OFFSET(opt_reverseloops),
    "opt_foldconstants", OPT_OFFSET(opt_foldconstants),
    "opt_optimizecontrolflow", OPT_OFFSET(opt_optimizecontrolflow),
    "opt_serializeassignments", OPT_OFFSET(opt_serializeassignments),
    "opt_branchlessexpensivethandiv", OPT_OFFSET(opt_branchlessexpensivethandiv),
    "opt_repositioncode", OPT_OFFSET(opt_repositioncode),
    "opt_decomposeaggregates", OPT_OFFSET(opt_decomposeaggregates),
    "opt_recomposeaggregates", OPT_OFFSET(opt_recomposeaggregates),
    "opt_scalarizeliveranges", OPT_OFFSET(opt_scalarizeliveranges),
#if COPTS_B145_FIELDS // not in b119
    "opt_constnonchanging", OPT_OFFSET(opt_constnonchanging),
#endif
    "exceptions", OPT_OFFSET(exceptions),
    "dont_inline", OPT_OFFSET(dontinline),
    "always_inline", OPT_OFFSET(alwaysinline),
    "optimize_for_size", OPT_OFFSET(optimizesize),
    "peephole", OPT_OFFSET(peephole),
    "global_optimizer", OPT_OFFSET(globaloptimizer),
    "side_effects", OPT_OFFSET(sideeffects),
    "internal", OPT_FLAG_LIST | OPT_OFFSET(cfm_internal),
    "import", OPT_FLAG_LIST | OPT_OFFSET(cfm_import),
    "export", OPT_FLAG_LIST | OPT_OFFSET(cfm_export),
    "lib_export", OPT_FLAG_LIST | OPT_OFFSET(cfm_lib_export),
    "nosyminline", OPT_OFFSET(nosyminline),
    "force_active", OPT_OFFSET(force_active),
    "block_assign", OPT_OFFSET(block_assign),
    "has8bytebitfields", OPT_OFFSET(has8bytebitfields),
    COPTS_B151_OPTION("mwabi_bitfields", mwabi_bitfields)
    "sym", OPT_OFFSET(filesyminfo),
    "symstringtypes", OPT_OFFSET(symstringtypes),
    NULL, 0
};
#else
CompilerOption compileroptions[] = {
#if MWCC_OLD
    "little_endian", 0x4000 | OPT_OFFSET(littleendian),
#else
    "little_endian", OPT_FLAG_NOPRAGMA | OPT_OFFSET(littleendian),
#endif
    "longlong", OPT_OFFSET(longlong),
#if MWCC_OLD
    "fp_library", OPT_OFFSET(fp_library),
#else
    "disable_registers", OPT_OFFSET(disable_registers),
    "fp_contract", OPT_OFFSET(fp_contract),
    "pool_data", OPT_OFFSET(pool_data),
    "incompatible_return_small_structs", OPT_OFFSET(incompatible_return_small_structs),
    "create_file_object", OPT_OFFSET(create_file_object),
    "incompatible_sfpe_double_params", OPT_OFFSET(incompatible_sfpe_double_params),
    "ibm_stackframe", OPT_OFFSET(ibm_stackframe),
#endif
    "debug_listing", OPT_OFFSET(debuglisting),
#if MWCC_OLD
    "interrupt", OPT_OFFSET(interrupt),
    "inline_intrinsics", OPT_OFFSET(inline_intrinsics),
    "far_call", OPT_OFFSET(far_call),
    "peephole", OPT_OFFSET(peephole),
    "schedule", OPT_OFFSET(schedule),
    "tailcall", OPT_OFFSET(tailcall),
    "conditional_move", OPT_OFFSET(conditional_move),
    "gencvtcheck", OPT_OFFSET(gencvtcheck),
    "trunc", OPT_OFFSET(trunc),
    "prefetch", OPT_OFFSET(prefetch),
    "sqrt", OPT_OFFSET(sqrt),
    "floatsp32", OPT_OFFSET(floatsp32),
    "nofpregforblkmv", OPT_OFFSET(nofpregforblkmv),
    "divbyzerocheck", OPT_OFFSET(divbyzerocheck),
    "nomacro", OPT_OFFSET(nomacro),
    "warn_inlineasm", OPT_OFFSET(warn_inlineasm),
#else
    "profile", OPT_OFFSET(profile),
    "optimizewithasm", OPT_OFFSET(optimizewithasm),
    "use_lmw_stmw", OPT_OFFSET(use_lmw_stmw),
    "no_register_save_helpers", OPT_OFFSET(no_register_save_helpers),
#endif
    "cats", OPT_OFFSET(cats),
#if MWCC_OLD
    "usefloatacc", OPT_OFFSET(usefloatacc),
    "padloop", OPT_OFFSET(padloop),
    "dividefix", OPT_OFFSET(dividefix),
#if !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes)
    "fast_fptosi", OPT_OFFSET(fast_fptosi),
    "irocseglobaladdresses", OPT_OFFSET(irocseglobaladdresses),
    "fastmath", OPT_OFFSET(fastmath),
    "enable_vu0_registers", OPT_OFFSET(enable_vu0_registers),
    "vu0_register_number", 0x4000 | OPT_OFFSET(vu0_register_number),
#endif
#else
    "force_cats", OPT_OFFSET(force_cats),
    "gecko_float_typecons", OPT_OFFSET(gecko_float_typecons),
    "disable_vector_frame", OPT_OFFSET(disable_vector_frame),
    "ppc_opt_bclr_bcctr", OPT_OFFSET(opt_bcc_lr_ctr),
    "misaligned_mem_access", OPT_OFFSET(misaligned_mem_access),
    "switch_tables", OPT_OFFSET(switch_tables),
    "prepare_compress", OPT_OFFSET(prepare_compress),
    "unsafe_global_reg_vars", OPT_OFFSET(unsafe_global_reg_vars),
    "ignore_global_reg_vars", OPT_OFFSET(ignore_global_reg_vars),
    "gprfloatcopy", OPT_OFFSET(gprfloatcopy),
#if VERSION >= VERSION_GC_2_5
    "old_style_bitfields", OPT_OFFSET(old_style_bitfields),
#endif
#endif
    "asmsemicolcomment", OPT_OFFSET(asmsemicolcomment),
    "asmpoundcomment", OPT_OFFSET(asmpoundcomment),
    "cplusplus", OPT_OFFSET(cplusplus),
    "ecplusplus", OPT_OFFSET(ecplusplus),
#if !MWCC_OLD
    "objective_c", OPT_OFFSET(objective_c),
    "objc_strict", OPT_OFFSET(objc_strict),
#endif
#if !MWCC_OLD_LATE
    "ARM_conform", OPT_OFFSET(ARMconform),
#endif
    "ARM_scoping", OPT_OFFSET(ARMscoping),
    "require_prototypes", OPT_OFFSET(checkprotos),
    "trigraphs", OPT_OFFSET(trigraphs),
    "only_std_keywords", OPT_OFFSET(onlystdkeywords),
    "enumsalwaysint", OPT_OFFSET(enumsalwaysint),
    "ANSI_strict", OPT_OFFSET(ANSIstrict),
    "mpwc_relax", OPT_OFFSET(mpwc_relax),
    "mpwc_newline", OPT_OFFSET(mpwc_newline),
    "ignore_oldstyle", OPT_OFFSET(ignore_oldstyle),
    "cpp_extensions", OPT_OFFSET(cpp_extensions),
    "pointercast_lvalue", OPT_OFFSET(pointercast_lvalue),
    "RTTI", OPT_OFFSET(RTTI),
    "delete_exception", OPT_OFFSET(delete_exception),
    "oldalignment", OPT_OFFSET(oldalignment),
    "multibyteaware", OPT_OFFSET(multibyteaware),
    "unsigned_char", OPT_OFFSET(unsigned_char),
    "auto_inline", OPT_OFFSET(auto_inline),
#if !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes)
    "inline_bottom_up", OPT_OFFSET(inline_bottom_up),
#endif
#if MWCC_OLD_LATE
    "inline_bottom_up_once", OPT_OFFSET(inline_bottom_up_once),
#endif
    "defer_codegen", OPT_OFFSET(defer_codegen),
    "direct_to_som", OPT_OFFSET(direct_to_som),
    "SOMCheckEnvironment", OPT_OFFSET(som_env_check),
    "SOMCallOptimization", OPT_OFFSET(som_call_optimize),
    "bool", OPT_OFFSET(booltruefalse),
#if MWCC_OLD_LATE
    "_Bool", OPT_OFFSET(booltruefalse),
#else
    "old_enum_mangler", OPT_OFFSET(old_enum_mangler),
#endif
    "longlong_enums", OPT_OFFSET(longlong_enums),
    "no_tfuncinline", OPT_OFFSET(no_tfuncinline),
    "flat_include", OPT_OFFSET(flat_include),
    "syspath_once", OPT_OFFSET(syspath_once),
    "always_import", OPT_OFFSET(always_import),
    "simple_class_byval", OPT_OFFSET(simple_class_byval),
    "wchar_type", OPT_OFFSET(wchar_type),
    "vbase_ctor_offset", OPT_OFFSET(vbase_ctor_offset),
    "vbase_abi_v2", OPT_OFFSET(vbase_abi_v2),
    "def_inherited", OPT_OFFSET(def_inherited),
    "template_patch", OPT_OFFSET(template_patch),
    "template_friends", OPT_OFFSET(template_friends),
    "faster_pch_gen", OPT_OFFSET(faster_pch_gen),
    "array_new_delete", OPT_OFFSET(array_new_delete),
    "dollar_identifiers", OPT_OFFSET(dollar_identifiers),
    "def_inline_tfuncs", OPT_OFFSET(def_inline_tfuncs),
    "arg_dep_lookup", OPT_OFFSET(arg_dep_lookup),
    "simple_prepdump", OPT_OFFSET(simple_prepdump),
    "line_prepdump", OPT_OFFSET(line_prepdump),
    "fullpath_prepdump", OPT_OFFSET(fullpath_prepdump),
    "old_mtemplparser", OPT_OFFSET(old_mtemplparser),
    "suppress_init_code", OPT_OFFSET(suppress_init_code),
    "reverse_bitfields", OPT_OFFSET(reverse_bitfields),
    "c9x", OPT_OFFSET(c9x),
#if MWCC_OLD_LATE
    "c99", OPT_OFFSET(c9x),
#endif
    "float_constants", OPT_OFFSET(float_constants),
    "no_static_dtors", OPT_OFFSET(no_static_dtors),
    "longlong_prepeval", OPT_OFFSET(longlong_prepeval),
    "const_strings", OPT_OFFSET(const_strings),
    "dumpir", OPT_OFFSET(dumpir),
    "experimental", OPT_OFFSET(experimental),
#if MWCC_OLD_LATE
    "late_fixes", OPT_OFFSET(late_fixes),
#endif
    "gcc_extensions", OPT_OFFSET(gcc_extensions),
    "stdc_fp_contract", OPT_OFFSET(stdc_fp_contract),
    "stdc_fenv_access", OPT_OFFSET(stdc_fenv_access),
    "stdc_cx_limitedr", OPT_OFFSET(stdc_cx_limitedr),
#if !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes)
    "old_argmatch", OPT_OFFSET(old_argmatch),
    "optEH", OPT_OFFSET(optEH),
    "optEH2", OPT_OFFSET(optEH2),
    "new_mangler", OPT_OFFSET(new_mangler),
#endif
#if MWCC_OLD_LATE
    "parse_func_templ", OPT_OFFSET(parse_func_templ),
    "parse_mfunc_templ", OPT_OFFSET(parse_mfunc_templ),
    "old_depfunc_lookup", OPT_OFFSET(old_depfunc_lookup),
    "show_error_filestack", OPT_OFFSET(show_error_filestack),
    "defer_defarg_parsing", OPT_OFFSET(defer_defarg_parsing),
    "reg_class_allocs", OPT_OFFSET(reg_class_allocs),
    "old_pragma_once", OPT_OFFSET(old_pragma_once),
    "new_calldeduction", OPT_OFFSET(new_calldeduction),
#endif
#if !MWCC_OLD_011126_LINE && !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "fullpath_file", OPT_OFFSET(fullpath_file),
#endif
#if MWCC_OLD_LATE
    "opt_classresults", OPT_OFFSET(opt_classresults),
    "ushort_wchar_t", 0x8000 | OPT_OFFSET(ushort_wchar_t),
    "microsoft_exceptions", 0x8000 | OPT_OFFSET(microsoft_EH),
#else
    "microsoft_exceptions", OPT_OFFSET(microsoft_EH),
#endif
    "microsoft_RTTI", OPT_OFFSET(microsoft_EH),
#if MWCC_OLD
#if !MWCC_OLD_LATE
#if !MWCC_OLD_011126_LINE && !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "stdc_libfuncname_redefined", 0x8000 | OPT_OFFSET(no_ansi_lib_builtin),
#endif
#endif
#else
    "stdc_libfuncname_redefined", (short)(OPT_FLAG_RECONFIGURE | OPT_OFFSET(no_ansi_lib_builtin)),
#endif
#if !MWCC_OLD_LATE
#if !MWCC_OLD_011126_LINE && !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "no-ansi-lib-builtin", OPT_OFFSET(no_ansi_lib_builtin),
#endif
#endif
    "warning_errors", OPT_OFFSET(warningerrors),
#if MWCC_OLD_LATE
    "access_errors", OPT_OFFSET(access_errors),
#endif
    "extended_errorcheck", OPT_OFFSET(pedantic),
    "check_header_flags", OPT_OFFSET(checkprecompflags),
#if MWCC_OLD_LATE
    "suppress_warnings", OPT_OFFSET(supress_warnings),
#else
#if !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes)
    "supress_warnings", OPT_OFFSET(supress_warnings),
#endif
#endif
    "warn_illpragma", OPT_OFFSET(warn_illpragma),
    "warn_emptydecl", OPT_OFFSET(warn_emptydecl),
    "warn_possunwant", OPT_OFFSET(warn_possunwant),
    "warn_unusedvar", OPT_OFFSET(warn_unusedvar),
    "warn_unusedarg", OPT_OFFSET(warn_unusedarg),
    "warn_extracomma", OPT_OFFSET(warn_extracomma),
    "warn_hidevirtual", OPT_OFFSET(warn_hidevirtual),
    "warn_largeargs", OPT_OFFSET(warn_largeargs),
    "warn_implicitconv", OPT_OFFSET(warn_implicitconv),
#if MWCC_OLD_LATE
    "warn_impl_i2f_conv", OPT_OFFSET(warn_impl_i2f_conv),
    "warn_impl_f2i_conv", OPT_OFFSET(warn_impl_f2i_conv),
    "warn_impl_s2u_conv", OPT_OFFSET(warn_impl_s2u_conv),
#endif
    "warn_notinlined", OPT_OFFSET(warn_notinlined),
    "warn_structclass", OPT_OFFSET(warn_structclass),
    "warn_padding", OPT_OFFSET(warn_padding),
    "warn_no_side_effect", OPT_OFFSET(warn_no_side_effect),
    "warn_resultnotused", OPT_OFFSET(warn_resultnotused),
#if !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes)
    "warn_ptr_int_conv", OPT_OFFSET(warn_ptr_int_conv),
#endif
#if MWCC_OLD_LATE
    "warn_no_typename", OPT_OFFSET(warn_no_typename),
    "warn_filenamecaps", OPT_OFFSET(warn_filenamecaps),
    "warn_filenamecaps_system", OPT_OFFSET(warn_filenamecaps_system),
    "warn_no_explicit_virtual", OPT_OFFSET(warn_no_explicit_virtual),
    "warn_pch_portability", OPT_OFFSET(warn_pch_portability),
#endif
#if !MWCC_OLD_011126_LINE && !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "warn_uninitializedvar", OPT_OFFSET(warn_uninitializedvar),
#endif
#if MWCC_OLD_LATE
    "warn_illunionmembers", OPT_OFFSET(warn_illunionmembers),
    "warn_undefmacro", OPT_OFFSET(warn_undefmacro),
#endif
    "align_array_members", OPT_OFFSET(alignarraymembers),
    "dont_reuse_strings", OPT_OFFSET(dont_reuse_strings),
    "pool_strings", OPT_OFFSET(poolstrings),
    "explicit_zero_data", OPT_OFFSET(explicit_zero_data),
    "readonly_strings", OPT_OFFSET(readonly_strings),
#if MWCC_OLD_LATE
    "thread_safe_init", OPT_OFFSET(thread_safe_init),
#endif
    "opt_common_subs", OPT_OFFSET(commonsubs),
    "opt_loop_invariants", OPT_OFFSET(loopinvariants),
    "opt_propagation", OPT_OFFSET(propagation),
    "opt_unroll_loops", OPT_OFFSET(unrolling),
    "opt_lifetimes", OPT_OFFSET(lifetimes),
    "opt_strength_reduction", OPT_OFFSET(strengthreduction),
    "opt_strength_reduction_strict", OPT_OFFSET(strengthreductionstrict),
    "opt_dead_code", OPT_OFFSET(deadcode),
    "opt_dead_assignments", OPT_OFFSET(deadstore),
    "opt_vectorize_loops", OPT_OFFSET(vectorizeloops),
#if !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes)
    "opt_pointer_analysis", OPT_OFFSET(opt_pointer_analysis),
#endif
#if MWCC_OLD_LATE
    "opt_scalarize", OPT_OFFSET(opt_scalarize),
    "opt_prelinearize", OPT_OFFSET(opt_prelinearize),
    "opt_treetransformation", OPT_OFFSET(opt_treetransformation),
    "opt_arithtransformation", OPT_OFFSET(opt_arithtransformation),
    "opt_rebuildconditionals", OPT_OFFSET(opt_rebuildconditionals),
    "opt_rebuildconditionals", OPT_OFFSET(opt_rebuildconditionals),
    "opt_rebuildconditionals", OPT_OFFSET(opt_rebuildconditionals),
    "opt_rebuildlogicals", OPT_OFFSET(opt_rebuildlogicals),
    "opt_generateconditionalassignments", OPT_OFFSET(opt_generateconditionalassignments),
    "opt_removeemptyloops", OPT_OFFSET(opt_removeemptyloops),
    "opt_alwaysdumpopts", OPT_OFFSET(opt_alwaysdumpopts),
    "opt_rotateloops", OPT_OFFSET(opt_rotateloops),
    "opt_optimizenonregaccess", OPT_OFFSET(opt_optimizenonregaccess),
    "opt_movepostops", OPT_OFFSET(opt_movepostops),
    "opt_findoptimalunrollfactor", OPT_OFFSET(opt_findoptimalunrollfactor),
    "opt_findoptimalvectorunrollfactor", OPT_OFFSET(opt_findoptimalvectorunrollfactor),
    "opt_unrollpostloop", OPT_OFFSET(opt_unrollpostloop),
    "opt_unrollvectorpostloop", OPT_OFFSET(opt_unrollvectorpostloop),
    "opt_createvectortemps", OPT_OFFSET(opt_createvectortemps),
    "opt_unpromotetypes", OPT_OFFSET(opt_unpromotetypes),
    "opt_dumptypes", OPT_OFFSET(opt_dumptypes),
    "opt_scalarizebitfields", OPT_OFFSET(opt_scalarizebitfields),
    "opt_propagatemultiplydivideassignments", OPT_OFFSET(opt_propagatemultiplydivideassignments),
    "opt_moveinvariantsinaddressexpr", OPT_OFFSET(opt_moveinvariantsinaddressexpr),
    "opt_convertfpconsts", OPT_OFFSET(opt_convertfpconsts),
    "opt_markcounterloops", OPT_OFFSET(opt_markcounterloops),
    "opt_markvariablecounterloops", OPT_OFFSET(opt_markvariablecounterloops),
    "opt_pulloutconstants", OPT_OFFSET(opt_pulloutconstants),
    "opt_defineargorder", OPT_OFFSET(opt_defineargorder),
    "opt_useexpressioncostswhenlinearizingassignments", OPT_OFFSET(opt_useexpressioncostswhenlinearizingassignments),
    "opt_intelcompareoplinearizationhack", OPT_OFFSET(opt_intelcompareoplinearizationhack),
    "opt_rearrangemultiplesubscripts", OPT_OFFSET(opt_rearrangemultiplesubscripts),
    "opt_returnloopdepthinstatementvalue", OPT_OFFSET(opt_returnloopdepthinstatementvalue),
    "opt_marknonregtemps", OPT_OFFSET(opt_marknonregtemps),
    "opt_addgotounrolledlooptest", OPT_OFFSET(opt_addgotounrolledlooptest),
    "opt_addtogetherconstantpartsoftreeexpressions", OPT_OFFSET(opt_addtogetherconstantpartsoftreeexpressions),
    "opt_propagateequivalentscalartypes", OPT_OFFSET(opt_propagateequivalentscalartypes),
    "opt_unpromoteenumtointconversions", OPT_OFFSET(opt_unpromoteenumtointconversions),
    "opt_unpromotemultipliestochartype", OPT_OFFSET(opt_unpromotemultipliestochartype),
    "opt_dospecialmultiplyunpromotion", OPT_OFFSET(opt_dospecialmultiplyunpromotion),
    "opt_docrossconversionofinductionreference", OPT_OFFSET(opt_docrossconversionofinductionreference),
    "opt_intrinsicfunctioncallscanhavesideeffects", OPT_OFFSET(opt_intrinsicfunctioncallscanhavesideeffects),
    "opt_collapselogicalselectionintobittest", OPT_OFFSET(opt_collapselogicalselectionintobittest),
    "opt_collapselogicalselectionintobittest_uselonglong", OPT_OFFSET(opt_collapselogicalselectionintobittest_uselonglong),
    "opt_reverseloops", OPT_OFFSET(opt_reverseloops),
    "opt_foldconstants", OPT_OFFSET(opt_foldconstants),
    "opt_optimizecontrolflow", OPT_OFFSET(opt_optimizecontrolflow),
    "opt_serializeassignments", OPT_OFFSET(opt_serializeassignments),
    "opt_branchlessexpensivethandiv", OPT_OFFSET(opt_branchlessexpensivethandiv),
    "opt_repositioncode", OPT_OFFSET(opt_repositioncode),
    "opt_decomposeaggregates", OPT_OFFSET(opt_decomposeaggregates),
    "opt_recomposeaggregates", OPT_OFFSET(opt_recomposeaggregates),
    "opt_scalarizeliveranges", OPT_OFFSET(opt_scalarizeliveranges),
#endif
    "exceptions", OPT_OFFSET(exceptions),
    "dont_inline", OPT_OFFSET(dontinline),
    "always_inline", OPT_OFFSET(alwaysinline),
    "optimize_for_size", OPT_OFFSET(optimizesize),
    "peephole", OPT_OFFSET(peephole),
    "global_optimizer", OPT_OFFSET(globaloptimizer),
    "side_effects", OPT_OFFSET(sideeffects),
#if MWCC_OLD
    "internal", 0x2000 | OPT_OFFSET(cfm_internal),
    "import", 0x2000 | OPT_OFFSET(cfm_import),
    "export", 0x2000 | OPT_OFFSET(cfm_export),
    "lib_export", 0x2000 | OPT_OFFSET(cfm_lib_export),
#else
    "internal", OPT_FLAG_LIST | OPT_OFFSET(cfm_internal),
    "import", OPT_FLAG_LIST | OPT_OFFSET(cfm_import),
    "export", OPT_FLAG_LIST | OPT_OFFSET(cfm_export),
    "lib_export", OPT_FLAG_LIST | OPT_OFFSET(cfm_lib_export),
#endif
    "nosyminline", OPT_OFFSET(nosyminline),
    "force_active", OPT_OFFSET(force_active),
#if !OLD_IS(OLD_233) // not in 2.3.3's copts (0xD2 bytes)
    "block_assign", OPT_OFFSET(block_assign),
#endif
    "has8bytebitfields", OPT_OFFSET(has8bytebitfields),
    "sym", OPT_OFFSET(filesyminfo),
#if MWCC_OLD_LATE
    "symstringtypes", OPT_OFFSET(symstringtypes),
#endif
    NULL, 0
};
#endif
// clang-format on

SInt16 tk;
CInt64 tkintconst;
Float tkfloatconst;
char* tkstring;
HashNameNode* tkidentifier;
SInt32 tksize;
short ispascalstring;
SInt16 nlflag;
SInt32 lines;
UInt8 cprep_nomem_exit;
UInt8 cprep_nostring;
CompilerLinkerParamBlk* cparamblkptr;
#if MWCCPSP
extern void func_00439EA0(void); // FEInterface.c: the optimizer options from copts
#endif
UInt8 cprep_eoltokens;
static IfStack ifstack[64];
static SInt16 iflevel;
#if V301_SINCE(219)
TokenStack tokenstack[256]; // 3.0.1 nests macros 256 deep (b210: 128)
#else
TokenStack tokenstack[128];
#endif
SInt16 tokenstacklevel;
CPrepFileInfo* cprep_cursymfile;
char* pos;
char* macropos;
char* nextcharpos;
unsigned char CPrep_SkipNewCommentChar;
UInt8 preprocessing_only;
Handle stringmem;
SInt32 maxstringsize;
UInt8 cprep_idarray[256];
UInt8 was_escchar;
UInt8 macrocheck;
UInt8 widestring;
unsigned char at_linestart;
char* prep_file_start;
char* prep_file_end;
char* macrostart;
UInt8 cprep_strconcat;
CPrepFileInfo* prep_file;
short filesp;
SInt32 linenumber;
static CPrepFileInfo* filestack[32];
static CPrepFileInfoList* cprep_files;
#if !MWCC_OLD
static CPrepFileInfo* cprep_extrafile;
#endif
static UInt32 linetick;
static UInt8 waslockedmacro;
static UInt8 include_once;
#if MWCC_OLD_LATE
static Boolean cprep_warned_pch_once; // 3.0.1's; b52 0x584964 (cleared by setupprep)
#endif
static SInt32 now_time;
static SInt32 lineoffset;
static UInt8 was_prep_error;
static UInt8 cprep_hasprepline;
static UInt8 cprep_incondexpr;
static PackStack cprep_packstack[128];
static SInt16 cprep_packstackp;
#if OLD_IS(OLD_233)
// 2.3.3 initializes the special macros' records: they are named .data (0x514388..), not .bss
#define SPECIAL_MACRO_INIT = {0}
#else
#define SPECIAL_MACRO_INIT
#endif
static Macro lineM SPECIAL_MACRO_INIT;
static Macro fileM SPECIAL_MACRO_INIT;
static Macro dateM SPECIAL_MACRO_INIT;
static Macro timeM SPECIAL_MACRO_INIT;
static Macro stdcM SPECIAL_MACRO_INIT;
static Macro stcvM SPECIAL_MACRO_INIT;
static Macro stchM SPECIAL_MACRO_INIT;
static Macro casmM SPECIAL_MACRO_INIT;
static Macro cpplM SPECIAL_MACRO_INIT;
static Macro MWRSM SPECIAL_MACRO_INIT;
static Macro dtsomM SPECIAL_MACRO_INIT;
static Macro ecppM SPECIAL_MACRO_INIT;
#if MWCC_OLD_LATE
static Macro ia64M SPECIAL_MACRO_INIT; // 3.0.1's __IA64_CPP_ABI__, inserted by b52 too (0x43BBDE)
#endif
#if MWCCPSP
static Macro ia64M SPECIAL_MACRO_INIT; // 3.0.1: __IA64_CPP_ABI__
#endif
static Macro optiM SPECIAL_MACRO_INIT;
static Macro trgtM SPECIAL_MACRO_INIT;
#if OLD_IS(OLD_233)
// 2.3.3's 68K-era names (0x514400..0x51448C)
static Macro mc68020M SPECIAL_MACRO_INIT;
static Macro mc68881M SPECIAL_MACRO_INIT;
static Macro a5M SPECIAL_MACRO_INIT;
static Macro ieeedM SPECIAL_MACRO_INIT;
static Macro fourbyteintsM SPECIAL_MACRO_INIT;
static Macro profM SPECIAL_MACRO_INIT;
#endif
#if MWCC_OLD_LATE
static Macro envM;
#endif
#if !MWCC_OLD
static Macro envM;
#endif
GList pplist;
static COptsPush* coptpushs;
static COptPush* coptpush;
static CompilerLinkerOptions* coptssave;
static UInt8 dofreeaheap;
static GList mlist;
static Handle ts_buffer;
#if MWCC_ARM
TStreamElement* ts_first; // CError.c reads it
#else
static TStreamElement* ts_first;
#endif
TStreamElement* ts_last;
TStreamElement* ts_current;
static SInt32 ts_elements;
SInt32 ts_preread_elements;
static SInt32 gDirectiveStart;

struct CPrepFileInfo** CLT_filestack;
SInt16* CLT_filesp;

static PrepValue CPrep_ParseCond(void);
static PrepValue CPrep_ParseBinary(PrepValue* rhs, short precLimit);
static char* XpandMacro(Macro* macro);
#if MWCCPSP

#if V301_SINCE(219) // b210 keeps 2.4.7's 128 KB
#define CPREP_MACRO_LIMIT 0x100000 // 3.0.1: expanded macro text up to 1 MB
#else
#define CPREP_MACRO_LIMIT 0x20000
#endif
#endif
static void prepmacro(Macro* macro);
static void prepifskip(void);
static void gotonexttoken(void);

#if MWCC_OLD_LATE
extern void COS_p2cstrcpy(char* dst, ConstStringPtr src);
extern const char* COS_GetFileName(const char* path);
// b52 (0x43BA30), like 3.0.1, names the file without its path (no static buffer)
#endif
#if MWCCPSP
extern void COS_p2cstrcpy(char* dst, ConstStringPtr src);
extern void COS_c2pstrcpy(StringPtr dst, const char* src);
extern const char* COS_GetFileName(const char* path);
extern int COS_FileReadAt(COSFileRef refNum, SInt32 pos, void* buffer, SInt32 count);
extern void* COS_AllocateMemory(SInt32 size);
extern int COS_FileGetActualName(char* path); // 0x439AD0: the file's name as stored
extern char* func_004393A0(const CWFileSpec* spec); // the spec's file name

UInt8 cprep_pchloaded; // 0x625EBC: a precompiled header was read
#define PREP_NAMENODE(path) GetHashNameNodeExport(path) // 3.0.1 keeps paths, not name nodes
static Macro* ismacroname4(HashNameNode* name);
extern UInt8 data_0062455C; // 3.0.1, set while precompiling (not identified)
static Boolean cprep_warned_pch_once; // 0x5E9368

// 3.0.1 names the file without its path
static void cannotopenerror(StringPtr filename, Boolean err) {
    char buf[260];
    const char* name;

    COS_p2cstrcpy(buf, filename);
    name = COS_GetFileName(buf);
    CError_ResetErrorSkip();

    if (prep_file) {
        was_prep_error = TRUE;
        CError_Error(ERR_FILE_CANNOT_OPENED, name);
        if (err) {
            longjmp(errorreturn, 1);
        }
    } else {
        CError_CannotOpen();
    }
}
#else
static void cannotopenerror(StringPtr filename, Boolean err) {
#if MWCC_OLD_LATE
    char buf[260];
    const char* name;
#else
    static char fname[64];
#endif

#if MWCC_OLD_LATE
    COS_p2cstrcpy(buf, filename);
    name = COS_GetFileName(buf);
#else
    short len = filename[0];
    if (len > 63) {
        len = 63;
    }
    memcpy(fname, filename + 1, len);
    fname[len] = 0;

#endif
    CError_ResetErrorSkip();

    if (prep_file) {
        was_prep_error = TRUE;
#if MWCC_OLD_LATE
        CError_Error(ERR_FILE_CANNOT_OPENED, name);
#else
        CError_Error(ERR_FILE_CANNOT_OPENED, fname);
#endif
        if (err) {
            longjmp(errorreturn, 1);
        }
    } else {
        CError_CannotOpen();
    }
}
#endif

static void insertmacro(Macro* macro) {
    macro->next = macrohashtable[macro->name->hashval];
    macrohashtable[macro->name->hashval] = macro;
    macro->isExpanding = FALSE;
}

void CPrep_InsertSpecialMacro(Macro* macro, const char* name) {
    macro->name = GetHashNameNodeExport(name);
    macro->is_special = TRUE;
    insertmacro(macro);
}

void CPrep_InsertSpecialMacros(void) {
#if OLD_IS(OLD_233)
    // 2.3.3 (0x43EFA0): the 68K-era names; no __STDC_VERSION__,
    // __STDC_HOSTED__, __ide_target or __env_var
    CPrep_InsertSpecialMacro(&fileM, "__FILE__");
    CPrep_InsertSpecialMacro(&lineM, "__LINE__");
    CPrep_InsertSpecialMacro(&dateM, "__DATE__");
    CPrep_InsertSpecialMacro(&timeM, "__TIME__");
    CPrep_InsertSpecialMacro(&stdcM, "__STDC__");
    CPrep_InsertSpecialMacro(&casmM, "__CASM__");
    CPrep_InsertSpecialMacro(&mc68020M, "__MC68020__");
    CPrep_InsertSpecialMacro(&mc68881M, "__MC68881__");
    CPrep_InsertSpecialMacro(&a5M, "__A5__");
    CPrep_InsertSpecialMacro(&cpplM, "__cplusplus");
    CPrep_InsertSpecialMacro(&ieeedM, "__IEEEdoubles__");
    CPrep_InsertSpecialMacro(&fourbyteintsM, "__fourbyteints__");
    CPrep_InsertSpecialMacro(&MWRSM, "__MWERKS__");
    CPrep_InsertSpecialMacro(&profM, "__profile__");
    CPrep_InsertSpecialMacro(&optiM, "__option");
    CPrep_InsertSpecialMacro(&dtsomM, "__SOM_ENABLED__");
    CPrep_InsertSpecialMacro(&ecppM, "__embedded_cplusplus");
#else
    CPrep_InsertSpecialMacro(&lineM, "__LINE__");
    CPrep_InsertSpecialMacro(&fileM, "__FILE__");
    CPrep_InsertSpecialMacro(&dateM, "__DATE__");
    CPrep_InsertSpecialMacro(&timeM, "__TIME__");
    CPrep_InsertSpecialMacro(&stdcM, "__STDC__");
    CPrep_InsertSpecialMacro(&stcvM, "__STDC_VERSION__");
    CPrep_InsertSpecialMacro(&stchM, "__STDC_HOSTED__");
    CPrep_InsertSpecialMacro(&casmM, "__CASM__");
    CPrep_InsertSpecialMacro(&cpplM, "__cplusplus");
    CPrep_InsertSpecialMacro(&MWRSM, "__MWERKS__");
    CPrep_InsertSpecialMacro(&dtsomM, "__SOM_ENABLED__");
    CPrep_InsertSpecialMacro(&ecppM, "__embedded_cplusplus");
    CPrep_InsertSpecialMacro(&optiM, "__option");
    CPrep_InsertSpecialMacro(&trgtM, "__ide_target");
#if MWCC_OLD_LATE
    CPrep_InsertSpecialMacro(&ia64M, "__IA64_CPP_ABI__");
    CPrep_InsertSpecialMacro(&envM, "__env_var");
#endif
#if MWCCPSP
    CPrep_InsertSpecialMacro(&ia64M, "__IA64_CPP_ABI__");
#endif
#if !MWCC_OLD
    CPrep_InsertSpecialMacro(&envM, "__env_var");
#endif
#endif
    CodeGen_InsertSpecialMacros();
}

void CPrep_RemoveSpecialMacros(void) {
    Macro** scan;
    int x;

    for (x = 0; x < 2048; x++) {
        scan = &macrohashtable[x];
        while (*scan) {
            if ((*scan)->is_special) {
                *scan = (*scan)->next;
            } else {
                scan = &(*scan)->next;
            }
        }
    }
}

static void CPrep_Reconfig(void) {
    cprep_idarray['$'] = copts.dollar_identifiers != 0;
}

#if MWCC_ARM
// mwccarm b137: the preprocessor is a library of its own (CPreprocessor.c, CPrepLexer.c,
// CPrepScanner.cpp); setupprep hands it the front end's callbacks and its special macros. Its
// macro records are the lexer's (PrepMacro).
#if MWCCPSP_NATIVE
#include <locale.h>
#define CPREP_LC_CTYPE LC_CTYPE
#define CPREP_LC_NUMERIC LC_NUMERIC
#else
extern char* setlocale(int category, const char* locale);
#define CPREP_LC_CTYPE 2 // MSL's LC_CTYPE
#define CPREP_LC_NUMERIC 8 // MSL's LC_NUMERIC
#endif

static PrepMacro prep_stdcM; // 0x607654
static PrepMacro prep_stcvM; // 0x607630
static PrepMacro prep_stchM; // 0x60760C
static PrepMacro prep_casmM; // 0x6075E8
static PrepMacro prep_cpplM; // 0x6075C4
static PrepMacro prep_MWRSM; // 0x6075A0
static PrepMacro prep_ecppM; // 0x60757C
static PrepMacro prep_ia64M; // 0x607558
static PrepMacro prep_ia64armM; // 0x607534
static PrepMacro prep_optiM; // 0x607510
static PrepMacro prep_pragM; // 0x6074EC
static PrepMacro prep_hasintrM; // 0x6074C8
static PrepMacro prep_hasfeatM; // 0x6074A4

extern void b137_func_00473EE0(void* messages, jmp_buf* jb);
extern void b137_func_00473F20(void* messages, void* x);
extern void* b137_data_0063A730; // the message table (MWC_main)
extern void b137_func_004D5370(void* ref, int code, ...); // a warning (CPrepLexer.c)
static UInt8 cprep_expandmacros; // 0x6466A0: plex expands macros
extern UInt8 b137_data_006463A3;
#if MWCC_ARM
PrepToken cprep_lextoken; // 0x63A098: the lexer reads the next token here (CError.c too)
#else
static PrepToken cprep_lextoken;
#endif
extern SInt16 tkliteralsize; // a literal's size or kind, for primary_expression
// CPrep.c's callbacks for the preprocessor (PrepCallbacks)
extern void b137_func_0046FBA0(PrepFile* a, UInt8 b); // CPrec.c
extern void CLibrary_Reset(void);
extern void b137_func_004F3590(
    PrepFile* a, HashNameNode* b, SInt32 c, SInt32 d, UInt8 e
); // the text
extern void b137_func_004F3490(void);
extern UInt16 b137_data_0063D80E;
extern Boolean b137_func_00470D40(PrepFile* file, void* unused, const char* text, SInt32 length);
extern void b137_func_00470DC0(PrepFile* file, void* unused, const char* text, SInt32 length);
extern Boolean b137_func_004712F0(PrepFile* file, void* unused, const char* text, SInt32 length);
extern void b137_func_004713B0(
    PrepFile* file, void* unused, const char* text, SInt32 length, GList* out
);
static char* CPrep_SpecialMacroText(PrepMacro* macro);
static Boolean CPrep_DoPragma(PrepToken* tok);
extern void b137_func_004F35C0(GList* text); // CPrepOutput.c
extern Boolean b137_func_004F37C0(const char* name);
extern void b137_func_00469E90(void);
// 0x469B40: an assembler number ending in f or b (a local label reference: 1f, 2b): its value, with
// the token -100 and subtype 0x15 (f) or 0x16 (b); the end of the text taken, or NULL
static const char* b137_func_00469B40(TStreamElement* ts, const char* text) {
    const char* last;
    const char* end;
    Boolean fail;

    last = text + strlen(text) - 1;
    if (*last != 'f' && *last != 'b') {
        return NULL;
    }
    end = CInt64_ScanDecString(&ts->data.tkintconst, (char*)text, &fail);
    if (fail || end != last) {
        return NULL;
    }
    if (*last == 'f') {
        ts->tokentype = -100;
        ts->subtype = 0x15;
    } else if (*last == 'b') {
        ts->tokentype = -100;
        ts->subtype = 0x16;
    }
    return last + 1;
}

// b137's keywords (0x5DED8E): when cond is an option (PREPKW_OPTION) the keyword is one while it is
// on; when it is a function (PREPKW_FUNC), while that says so
// 0x468E40
static Boolean cprep_kw_inline(void) {
    return copts.cplusplus || copts.c9x || !copts.onlystdkeywords;
}

// 0x468E60
static Boolean cprep_kw_bool(void) {
    return copts.cplusplus && copts.booltruefalse;
}

// 0x468E80
static Boolean cprep_kw_wchar(void) {
    return copts.cplusplus && copts.wchar_type;
}

// 0x468EA0: a C++ keyword that Embedded C++ warns about
static Boolean cprep_kw_cplusplus_ext(void) {
    if (!copts.cplusplus) {
        return FALSE;
    }
    if (copts.ecplusplus) {
        b137_func_004D5370(NULL, 0xF0);
    }
    return TRUE;
}

// 0x468ED0
static Boolean cprep_kw_c99(void) {
    return copts.c9x;
}

// 0x468EE0
static Boolean cprep_kw_always(void) {
    return TRUE;
}

// 0x468EF0
static Boolean cprep_kw_cplusplus(void) {
    return copts.cplusplus;
}

static PrepKeyword cprep_keywords[] = {
    {"auto", 0x100, 0, NULL},
    {"register", 0x101, 0, NULL},
    {"static", 0x102, 0, NULL},
    {"extern", 0x103, 0, NULL},
    {"typedef", 0x104, 0, NULL},
    {"inline", 0x105, 4, (const void*)cprep_kw_inline},
    {"__inline__", 0x105, 0, NULL},
    {"__inline", 0x105, 0, NULL},
    {"void", 0x106, 0, NULL},
    {"char", 0x107, 0, NULL},
    {"short", 0x108, 0, NULL},
    {"int", 0x109, 0, NULL},
    {"long", 0x10A, 0, NULL},
    {"float", 0x10B, 0, NULL},
    {"double", 0x10C, 0, NULL},
    {"signed", 0x10D, 0, NULL},
    {"unsigned", 0x10E, 0, NULL},
    {"struct", 0x10F, 0, NULL},
    {"union", 0x110, 0, NULL},
    {"enum", 0x111, 0, NULL},
    {"typeof", 0x11B, 2, (const void*)&copts.gcc_extensions},
    {"__typeof__", 0x11B, 0, NULL},
    {"__decltype__", 0x11C, 0, NULL},
    {"bool", 0x11D, 4, (const void*)cprep_kw_bool},
    {"_Bool", 0x11D, 2, (const void*)&copts.c9x},
    {"wchar_t", 0x11E, 4, (const void*)cprep_kw_wchar},
    {"_Complex", 0x11F, 2, (const void*)&copts.c9x},
    {"_Imaginary", 0x120, 2, (const void*)&copts.c9x},
    {"typename", 0x121, 4, (const void*)cprep_kw_cplusplus_ext},
    {"const", 0x122, 0, NULL},
    {"__const", 0x122, 0, NULL},
    {"__const__", 0x122, 0, NULL},
    {"volatile", 0x123, 0, NULL},
    {"__volatile", 0x123, 0, NULL},
    {"__volatile__", 0x123, 0, NULL},
    {"pascal", 0x124, 3, (const void*)&copts.onlystdkeywords},
    {"explicit", 0x12F, 2, (const void*)&copts.cplusplus},
    {"mutable", 0x130, 4, (const void*)cprep_kw_cplusplus_ext},
    {"asm", 0x143, 4, (const void*)cprep_kw_inline},
    {"__asm", 0x143, 0, NULL},
    {"__asm__", 0x143, 0, NULL},
    {"case", 0x144, 0, NULL},
    {"default", 0x145, 0, NULL},
    {"if", 0x146, 0, NULL},
    {"else", 0x147, 0, NULL},
    {"switch", 0x148, 0, NULL},
    {"while", 0x149, 0, NULL},
    {"do", 0x14A, 0, NULL},
    {"for", 0x14B, 0, NULL},
    {"goto", 0x14C, 0, NULL},
    {"continue", 0x14D, 0, NULL},
    {"break", 0x14E, 0, NULL},
    {"return", 0x14F, 0, NULL},
    {"sizeof", 0x150, 0, NULL},
    {"__alignof__", 0x193, 0, NULL},
    {"__ALIGNOF__", 0x193, 2, (const void*)&copts.cobj_extensions},
    {"restrict", 0x12C, 4, (const void*)cprep_kw_c99},
    {"__restrict", 0x12C, 0, NULL},
    {"__restrict__", 0x12C, 0, NULL},
    {"__attribute", 0x12D, 0, NULL},
    {"__attribute__", 0x12D, 0, NULL},
    {"__uuidof", 0x194, 2, (const void*)&copts.cplusplus},
    {"__static_assert", 0x195, 0, NULL},
    {"__signed__", 0x10D, 2, (const void*)&copts.gcc_extensions},
    {"__unsigned__", 0x10E, 2, (const void*)&copts.gcc_extensions},
    {"__ALIGN1__", 0x13B, 4, (const void*)cprep_kw_always},
    {"__ALIGN2__", 0x13C, 4, (const void*)cprep_kw_always},
    {"__ALIGN4__", 0x13D, 4, (const void*)cprep_kw_always},
    {"__ALIGN8__", 0x13E, 4, (const void*)cprep_kw_always},
    {"__ALIGN16__", 0x13F, 4, (const void*)cprep_kw_always},
    {"__PACK1__", 0x140, 4, (const void*)cprep_kw_always},
    {"__PACK2__", 0x141, 4, (const void*)cprep_kw_always},
    {"__PACK__", 0x142, 4, (const void*)cprep_kw_always},
    {"__declspec", 0x125, 0, NULL},
    {"class", 0x112, 2, (const void*)&copts.cplusplus},
    {"catch", 0x151, 4, (const void*)cprep_kw_cplusplus_ext},
    {"delete", 0x152, 2, (const void*)&copts.cplusplus},
    {"friend", 0x153, 2, (const void*)&copts.cplusplus},
    {"new", 0x154, 2, (const void*)&copts.cplusplus},
    {"operator", 0x155, 2, (const void*)&copts.cplusplus},
    {"private", 0x156, 2, (const void*)&copts.cplusplus},
    {"protected", 0x157, 2, (const void*)&copts.cplusplus},
    {"public", 0x158, 2, (const void*)&copts.cplusplus},
    {"template", 0x159, 4, (const void*)cprep_kw_cplusplus_ext},
    {"this", 0x15A, 2, (const void*)&copts.cplusplus},
    {"throw", 0x15B, 4, (const void*)cprep_kw_cplusplus_ext},
    {"try", 0x15C, 4, (const void*)cprep_kw_cplusplus_ext},
    {"virtual", 0x15D, 2, (const void*)&copts.cplusplus},
    {"inherited", 0x15E, 1, NULL},
    {"const_cast", 0x15F, 4, (const void*)cprep_kw_cplusplus_ext},
    {"dynamic_cast", 0x160, 4, (const void*)cprep_kw_cplusplus_ext},
    {"namespace", 0x161, 2, (const void*)&copts.cplusplus},
    {"reinterpret_cast", 0x162, 4, (const void*)cprep_kw_cplusplus_ext},
    {"static_cast", 0x163, 4, (const void*)cprep_kw_cplusplus_ext},
    {"using", 0x164, 2, (const void*)&copts.cplusplus},
    {"true", 0x165, 4, (const void*)cprep_kw_bool},
    {"false", 0x166, 4, (const void*)cprep_kw_bool},
    {"typeid", 0x167, 4, (const void*)cprep_kw_cplusplus_ext},
    {"export", 0x168, 4, (const void*)cprep_kw_cplusplus_ext},
    {"and", 0x174, 4, (const void*)cprep_kw_cplusplus},
    {"bitor", 0x7C, 2, (const void*)&copts.cplusplus},
    {"or", 0x173, 4, (const void*)cprep_kw_cplusplus},
    {"xor", 0x5E, 4, (const void*)cprep_kw_cplusplus},
    {"compl", 0x7E, 2, (const void*)&copts.cplusplus},
    {"bitand", 0x26, 2, (const void*)&copts.cplusplus},
    {"and_eq", 0x170, 2, (const void*)&copts.cplusplus},
    {"or_eq", 0x172, 2, (const void*)&copts.cplusplus},
    {"xor_eq", 0x171, 2, (const void*)&copts.cplusplus},
    {"not", 0x21, 4, (const void*)cprep_kw_cplusplus},
    {"not_eq", 0x176, 2, (const void*)&copts.cplusplus},
    {"__irq", 0x137, 0, NULL},
};

// CPrep.c's callbacks for the preprocessor (setupprep)
// 0x468F00
static void cprep_cb_8(void* a, PrepFile* b, UInt8 c) {
    if (cparamblkptr->precompile) {
        b137_func_0046FBA0(b, c);
    }
}

// 0x468F30
static void cprep_cb_C(PrepFile* file, SInt32 depth, UInt8 sysinclude, Boolean entering) {
    CLibrary_Reset();
}

// 0x468F40
static void cprep_cb_10(PrepFile* a, HashNameNode* b, SInt32 c, SInt32 d, UInt8 e, Boolean back) {
    if (preprocessing_only && !copts.simple_prepdump) {
        b137_func_004F3590(a, b, c, d, e);
    }
}

// 0x4F2F90 (CBrowse.c): a macro the browser records
extern void b137_func_004F2F90(PrepMacro* macro, PrepFile* file, SInt32 start, SInt32 end);

// 0x469990: a macro is defined
static void cprep_definemacro(PrepFile* file, PrepToken* name, PrepToken* tok, PrepMacro* macro) {
    if (cparamblkptr->browseoptions.recordMacros) {
        b137_func_004F2F90(macro, file, name->pos.tokenoffset + 1, tok->pos.tokenoffset + 1);
    }
}

// 0x468F80: a line was read
static void cprep_cb_14(void) {
    b137_data_0063D80E = 1;
    if (preprocessing_only) {
        b137_func_004F3490();
    }
    if ((UInt32)COS_GetTicks() > linetick) {
        if (CWDisplayLines(cparamblkptr->context, lexer_getlines())) {
            anyerrors = TRUE;
            CError_UserBreak();
        }
        linetick = COS_GetTicks() + 5;
    }
}

// 0x468FE0: the standard's macros the language does not define now
static PrepMacro* cprep_specialmacro(PrepMacro* macro) {
    if (macro == &prep_stdcM && copts.cplusplus) {
        return NULL;
    }
    if (macro == &prep_cpplM && !copts.cplusplus) {
        return NULL;
    }
    if (macro == &prep_ecppM && (!copts.cplusplus || !copts.ecplusplus)) {
        return NULL;
    }
    return macro;
}

// 0x465DC0
static void CPrep_DefineSpecialMacro(
    CompilerLinkerParamBlk* params, PrepMacro* macro, const char* name, const char* text
) {
    if (!params->main) {
        CError_Internal("CPrep.c", 271);
    }
    lexer_define_special_macro(macro, name, text);
}

// 0x465E00
static void CPrep_DefineSpecialMacros(CompilerLinkerParamBlk* params, PrepSpecialMacroFunc func) {
    if (params->main) {
        lexer_define_special_macros();
    }
    func(params, &prep_stdcM, "__STDC__", NULL);
    func(params, &prep_stcvM, "__STDC_VERSION__", NULL);
    func(params, &prep_stchM, "__STDC_HOSTED__", NULL);
    func(params, &prep_casmM, "__CASM__", NULL);
    func(params, &prep_cpplM, "__cplusplus", NULL);
    func(params, &prep_MWRSM, "__MWERKS__", NULL);
    func(params, &prep_ecppM, "__embedded_cplusplus", NULL);
    if (params->main) {
        func(params, &prep_optiM, "__option", NULL);
    }
    func(params, &prep_ia64M, "__IA64_CPP_ABI__", NULL);
    func(params, &prep_ia64armM, "__IA64_CPP_ABI_ARM__", NULL);
    if (params->main) {
        func(params, &prep_pragM, "_Pragma", NULL);
    }
    func(params, &prep_hasintrM, "__has_intrinsic", NULL);
    func(params, &prep_hasfeatM, "__has_feature", NULL);
    BackEnd_DefineSpecialMacros(params, func);
}

// b137's lex layer: the lexer (CPrepLexer.c) reads a token into cprep_lextoken, and lexer_convert
// makes it a stream element; the element's data go to the parser's globals (tkintconst & co)
// 0x466DD0: the parser's token globals from a stream element; FALSE for an end of line the parser
// does not want
static Boolean CPrep_TokenGlobals(TStreamElement* ts) {
    spaceskip = ts->spaceskip;
    switch (ts->tokentype) {
        case TK_INTCONST:
            tkintconst = ts->data.tkintconst;
            tksize = ts->subtype;
            tkliteralsize = tksize;
            break;
        case TK_FLOATCONST:
            tkfloatconst = ts->data.tkfloatconst;
            tksize = ts->subtype;
            tkliteralsize = tksize;
            break;
        case TK_IDENTIFIER:
            tkidentifier = ts->data.tkidentifier;
            break;
        case TK_STRING:
        case TK_STRING_WIDE:
            tkstring = ts->data.tkstring.data;
            tksize = (SInt32)((UInt32)ts->data.tkstring.size << 1) >> 1; // 31 bits, a flag above
            ispascalstring = ts->stringflags & 1;
            tkliteralsize = ts->subtype;
            break;
        case TK_EOL:
            if (!cprep_eoltokens) {
                return FALSE;
            }
            break;
    }
    return TRUE;
}

// 0x466EA0: the next token without the token stream (directives, pragmas), macros expanded while
// cprep_expandmacros says so
short plex(void) {
    TStreamElement ts;

    do {
        if (cprep_expandmacros) {
            lexer_next(&cprep_lextoken);
        } else {
            lexer_scan(&cprep_lextoken);
        }
        lexer_convert(&cprep_lextoken, &ts, in_assembler, TRUE);
        if (CPrep_TokenGlobals(&ts)) {
            return ts.tokentype;
        }
    } while (ts.tokentype);
    return 0;
}

// 0x466F10: plex up to the end of the line (0 there, an error unless quiet)
short CPrep_PLexLine(Boolean quiet) {
    Boolean save;
    short t;

    save = cprep_eoltokens;
    cprep_eoltokens = TRUE;
    if ((t = plex()) == TK_EOL) {
        if (!quiet) {
            CPrep_Error(13);
        }
        t = 0;
    }
    cprep_eoltokens = save;
    return t;
}

// 0x466F50: the next token: one read ahead in the token stream, or the lexer's (keywords: an
// identifier that is a keyword is one)
static short CPrep_Lex(Boolean keywords) {
    TStreamElement ts;
    short t;

    while (ts_preread_elements > 0) {
        Boolean keep = CPrep_TokenGlobals(ts_current);
        ts_current++;
        ts_preread_elements--;
        if (keep) {
            cprep_lextoken.pos.tokenfile = ts_current[-1].tokenfile;
            cprep_lextoken.pos.tokenoffset = ts_current[-1].tokenoffset;
            cprep_lextoken.pos.tokenline = ts_current[-1].tokenline;
            return ts_current[-1].tokentype;
        }
    }
    do {
        t = lexer_lex(&cprep_lextoken, &ts, cprep_eoltokens, in_assembler, keywords);
    } while (!CPrep_TokenGlobals(&ts));
    if (ts_current >= ts_last) {
        CPrep_TSBufferGrow(1024);
    }
    *ts_current = ts;
    if (t) {
        ts_current++;
    }
    return t;
}

#if MWCCPSP_NATIVE
// CPrep_Lex for the inline assembler (InlineAsm.c's 0x4E1340 calls 0x466F50 directly)
short CPrep_LexKeywords(Boolean keywords) {
    return CPrep_Lex(keywords);
}
#endif

// 0x467050
short lex(void) {
    return CPrep_Lex(TRUE);
}

// 0x467060: the next token with no macro expansion and no keywords
short CPrep_LexRaw(void) {
    TStreamElement ts;

    do {
        lexer_macro_expansion_lock();
        lexer_next(&cprep_lextoken);
        lexer_macro_expansion_unlock();
        lexer_convert(&cprep_lextoken, &ts, in_assembler, FALSE);
        if (CPrep_TokenGlobals(&ts)) {
            return ts.tokentype;
        }
    } while (ts.tokentype);
    return 0;
}

// 0x4670C0: the last token again (keywords as lex's), converted anew from the lexer's token unless
// the stream has tokens read ahead
short CPrep_ReLex(Boolean keywords) {
    TStreamElement ts;

    if (ts_first >= ts_current) {
        CError_Internal("CPrep.c", 1204);
    }
    ts = ts_current[-1];
    if (!ts_preread_elements) {
        lexer_convert(&cprep_lextoken, &ts, in_assembler, keywords);
    }
    CPrep_TokenGlobals(&ts);
    return ts.tokentype;
}

// 0x467160 (CPrepTokenizer.c's, as 3.0.1's)
short lookahead(void) {
    SInt32 state;
    short t;

    CPrep_TokenStreamGetState(&state);
    t = lex();
    CPrep_TokenStreamSetState(&state);

    return t;
}

// 0x467190
short lookahead_noeol(void) {
    SInt32 state;
    short t;

    CPrep_TokenStreamGetState(&state);
    do {
        t = lex();
    } while (t == TK_EOL);
    CPrep_TokenStreamSetState(&state);

    return t;
}

// 0x4671C0: inline assembly on or off; the old setting
Boolean CPrep_SetInAssembler(Boolean on) {
    Boolean old;

    old = in_assembler;
    in_assembler = on;
    if (copts.asmsemicolcomment) {
        scanner_set_comment_char(';', on);
    }
    if (copts.asmpoundcomment) {
        scanner_set_comment_char('#', on);
    }
    preprocessor_option_changed(NULL);
    return old;
}

// 0x4672D0: a set position as the line table needs it (inside a macro or a string: where it came
// from; into a string's file only with nosyminline off)
void CPrep_FlattenSourcePos(TStreamPos* pos) {
    if (CParser_IsPosSet(pos)) {
        lexer_flattensourceref(pos, copts.nosyminline == 0);
    }
}

// 0x467300: a token's source position (no token, or one without: the last token read, or the
// lexer's)
void CPrep_GetSourcePos(TStreamPos* pos, TStreamElement* ts) {
    if (ts && ts->tokenfile) {
        pos->tokenfile = ts->tokenfile;
        pos->tokenoffset = ts->tokenoffset;
        pos->tokenline = ts->tokenline;
    } else if (ts_first < ts_current) {
        pos->tokenfile = ts_current[-1].tokenfile;
        pos->tokenoffset = ts_current[-1].tokenoffset;
        pos->tokenline = ts_current[-1].tokenline;
    } else {
        lexer_getpos(pos);
    }
}

// 0x467360: the current position, as read and flattened
void CPrep_GetSourcePos2(TStreamPos* pos, TStreamPos* flat) {
    CPrep_GetSourcePos(pos, NULL);
    *flat = *pos;
    CPrep_FlattenSourcePos(flat);
}

// 0x469BD0: a literal's type. In C a plain character constant is an int; in C++ a char. A
// constant of more characters is a long, or longer than a long, an unsigned long long
static void CPrep_LiteralType(
    SInt32 width,
    Boolean isstring,
    Boolean ispascal,
    Boolean wide,
    SInt16* subtype,
    Type** type,
    Boolean* signext
) {
    if (!wide) {
        if (!isstring) {
            if (width == stchar.size) {
                if (!copts.cplusplus) {
                    *subtype = ATOM_INT;
                    *type = TYPE(&stsignedint);
                } else {
                    *subtype = ATOM_CHAR;
                    *type = TYPE(&stchar);
                }
                *signext = !copts.unsigned_char;
            } else if (width <= stsignedlong.size) {
                *subtype = ATOM_LONG;
                *type = TYPE(&stsignedlong);
                *signext = FALSE;
            } else {
                *subtype = ATOM_ULONGLONG;
                *type = TYPE(&stunsignedlonglong);
                *signext = FALSE;
            }
        } else if (!ispascal) {
            *subtype = ATOM_CHAR;
            *type = TYPE(&stchar);
            *signext = !copts.unsigned_char;
        } else {
            *subtype = ATOM_UCHAR;
            *type = TYPE(&stunsignedchar);
            *signext = FALSE;
        }
        return;
    }

    if (copts.cplusplus && copts.wchar_type && width == stwchar.size) {
        *subtype = ATOM_WCHAR;
        *type = TYPE(&stwchar);
        *signext = !is_unsigned(TYPE(&stwchar));
        return;
    }
    if (width == stunsignedshort.size) {
        *signext = FALSE;
        *subtype = ATOM_USHORT;
        *type = TYPE(&stunsignedshort);
        return;
    }
    if (width == stsignedint.size) {
        *signext = TRUE;
        *subtype = ATOM_INT;
        *type = TYPE(&stsignedint);
        return;
    }

    *signext = !is_unsigned(TYPE(&stwchar));
    if (width == stunsignedchar.size) {
        *subtype = *signext ? ATOM_CHAR : ATOM_UCHAR;
        *type = *signext ? TYPE(&stsignedchar) : TYPE(&stunsignedchar);
    } else if (width == stunsignedshort.size) {
        *subtype = *signext ? ATOM_SHORT : ATOM_USHORT;
        *type = *signext ? TYPE(&stsignedshort) : TYPE(&stunsignedshort);
    } else if (width == stunsignedint.size) {
        *subtype = *signext ? ATOM_INT : ATOM_UINT;
        *type = *signext ? TYPE(&stsignedint) : TYPE(&stunsignedint);
    } else if (width == stunsignedlong.size) {
        *subtype = *signext ? ATOM_LONG : ATOM_ULONG;
        *type = *signext ? TYPE(&stsignedlong) : TYPE(&stunsignedlong);
    } else if (width == stunsignedlonglong.size) {
        *subtype = *signext ? ATOM_LONGLONG : ATOM_ULONGLONG;
        *type = *signext ? TYPE(&stsignedlonglong) : TYPE(&stunsignedlonglong);
    } else {
        CError_FATAL(4702);
    }
}

// 0x469EA0
void setupprep(void) {
    PrepCallbacks cb = {0};

    setlocale(CPREP_LC_CTYPE, "");
    setlocale(CPREP_LC_NUMERIC, "C");
    if (!b137_data_0063A730) {
        longjmp(errorreturn, -1);
    }
    b137_func_00473EE0(b137_data_0063A730, &errorreturn);
    cb.include = cprep_cb_8;
    cb.enterfile = cprep_cb_C;
    cb.ispch = b137_func_00470D40;
    cb.loadpch = b137_func_00470DC0;
    cb.canprecompile = b137_func_004712F0;
    cb.precompile = b137_func_004713B0;
    cb.fileline = cprep_cb_10;
    cb.unk14 = cprep_cb_14;
    cb.specialmacro = cprep_specialmacro;
    cb.unk2C = (PrepCallbackFunc)CPrep_SpecialMacroText;
    cb.definemacro = cprep_definemacro;
    cb.unk38 = (PrepCallbackFunc)CPrep_DoPragma;
    cb.unk40 = preprocessing_only ? (PrepCallbackFunc)b137_func_004F35C0 : NULL;
    cb.unk44 = preprocessing_only ? (PrepCallbackFunc)b137_func_004F37C0 : NULL;
    cb.literaltype = CPrep_LiteralType;
    cb.unk4C = b137_func_00469E90;
    cb.unk50 = (PrepCallbackFunc)b137_func_00469B40;
    preprocessor_setup(cparams.context, b137_data_0063A730, &cb);
    lexer_add_keywords(cprep_keywords, sizeof(cprep_keywords) / sizeof(cprep_keywords[0]));
    cprep_eoltokens = FALSE;
    CPrep_SetInAssembler(FALSE);
    cprep_expandmacros = 1;
    precomp_target_str = NULL;
    b137_data_006463A3 = anyerrors = FALSE;
    GListErrorProc = CError_NoMem;
    memset(&cprep_lextoken, 0, sizeof(cprep_lextoken));
    if (!(ts_buffer = COS_NewHandle(1024 * sizeof(TStreamElement)))) {
        CError_NoMem();
    }
    COS_LockHandleHi(ts_buffer);
    ts_first = (TStreamElement*)*ts_buffer;
    ts_last = ts_first + 1023;
    ts_current = ts_first;
    ts_elements = 1024;
    ts_preread_elements = 0;
    CPrep_DefineSpecialMacros(&cparams, CPrep_DefineSpecialMacro);
    scanner_setup_decoders();
    lexer_start();
}
#elif MWCCPSP

// 3.0.1 (0x445770): no reconfiguration or ELF setup here; '$' is an
// identifier character when #pragma dollar_identifiers is on
int setupprep(void) {
    int x;

    now_time = time(NULL);
    lineoffset = 0;
    include_once = FALSE;
    cprep_warned_pch_once = FALSE;
    cprep_eoltokens = FALSE;
    cprep_nostring = FALSE;
    cprep_incondexpr = FALSE;
    cprep_pchloaded = FALSE;
    filesp = -1;
    linetick = 0;
    lines = 0;
    dofreeaheap = TRUE;
    macrocheck = TRUE;
    maxstringsize = 256;
    iflevel = 0;
    tokenstacklevel = 0;
    cprep_cursymfile = NULL;
    cprep_files = NULL;

    CLT_filesp = &filesp;
    CLT_filestack = filestack;

    anyerrors = FALSE;
    fatalerrors = FALSE;
    was_prep_error = FALSE;
    cprep_strconcat = FALSE;

    GListErrorProc = CError_NoMem;
    mlist.data = NULL;
    pplist.data = NULL;
    if (InitGList(&mlist, 10000)) {
        CError_NoMem();
    }

    if (!(stringmem = COS_NewHandle(256))) {
        CError_NoMem();
    }
    if (!(ts_buffer = COS_NewHandle(1024 * sizeof(TStreamElement)))) {
        CError_NoMem();
    }
    COS_LockHandleHi(ts_buffer);
    ts_first = (TStreamElement*)*ts_buffer;
    ts_last = ts_first + 1023;
    ts_elements = 1024;
    ts_preread_elements = 0;
    ts_current = ts_first;

    macrohashtable = galloc(sizeof(Macro*) * 2048);
    memclrw(macrohashtable, sizeof(Macro*) * 2048);
    CPrep_InsertSpecialMacros();

    for (x = 0; x < 256; x++) {
        cprep_idarray[x] = 0;
    }

    for (x = 'a';; x++) {
        cprep_idarray[x] = 1;
        if (x == 'z') {
            break;
        }
    }

    for (x = 'A';; x++) {
        cprep_idarray[x] = 1;
        if (x == 'Z') {
            break;
        }
    }

    for (x = '0';; x++) {
        cprep_idarray[x] = 2;
        if (x == '9') {
            break;
        }
    }

    cprep_idarray['$'] = copts.dollar_identifiers != 0;
    cprep_idarray['_'] = 1;
    return 0;
}
#else
int setupprep(void) {
    int x;

    now_time = time(NULL);
    lineoffset = 0;
    include_once = FALSE;
#if MWCC_OLD_LATE
    cprep_warned_pch_once = FALSE;
#endif
    cprep_eoltokens = FALSE;
    cprep_nostring = FALSE;
    cprep_incondexpr = FALSE;
    filesp = -1;
    lines = linetick = 0;
    macrocheck = dofreeaheap = TRUE;
    maxstringsize = 256;
    tokenstacklevel = iflevel = 0;
    cprep_cursymfile = NULL;
    cprep_files = NULL;

    CLT_filesp = &filesp;
    CLT_filestack = filestack;

    was_prep_error = fatalerrors = anyerrors = FALSE;

    cprep_strconcat = FALSE;

    GListErrorProc = CError_NoMem;
    mlist.data = NULL;
    pplist.data = NULL;
    if (InitGList(&mlist, 10000)) {
        CError_NoMem();
    }

    if (!(stringmem = COS_NewHandle(256))) {
        CError_NoMem();
    }
    if (!(ts_buffer = COS_NewHandle(1024 * sizeof(TStreamElement)))) {
        CError_NoMem();
    }
    COS_LockHandleHi(ts_buffer);
    ts_first = (TStreamElement*)*ts_buffer;
    ts_last = ts_first + 1023;
    ts_current = ts_first;
    ts_elements = 1024;
    ts_preread_elements = 0;

    macrohashtable = galloc(sizeof(Macro*) * 2048);
    memclrw(macrohashtable, sizeof(Macro*) * 2048);
    CPrep_InsertSpecialMacros();

    for (x = 0; x < 256; x++) {
        cprep_idarray[x] = 0;
    }

    for (x = 'a';; x++) {
        cprep_idarray[x] = 1;
        if (x == 'z') {
            break;
        }
    }

    for (x = 'A';; x++) {
        cprep_idarray[x] = 1;
        if (x == 'Z') {
            break;
        }
    }

    for (x = '0';; x++) {
        cprep_idarray[x] = 2;
        if (x == '9') {
            break;
        }
    }

    cprep_idarray['_'] = 1;

    CPrep_Reconfig();
#if !MWCC_OLD
    ELF_Setup();
#endif
    return 0;
}
#endif

static unsigned int high_mem_mark;

#if MWCC_ARM
// 0x46A0A0
void cleanupprep(void) {
    high_mem_mark = CTool_TotalHeapSize();
    preprocessor_cleanup();
    releaseheaps();
    GListErrorProc = NULL;
    FreeGList(&pplist);
    if (ts_buffer) {
        COS_FreeHandle(ts_buffer);
        ts_buffer = NULL;
    }
    ts_first = ts_last = ts_current = NULL;
    CError_SetNullErrorToken();
    b137_func_00473F20(b137_data_0063A730, NULL);
}
#else
void cleanupprep(void) {
    while (filesp >= 0) {
        popfile();
    }

    high_mem_mark = CTool_TotalHeapSize();
    releaseheaps();
    GListErrorProc = NULL;
    FreeGList(&mlist);
    FreeGList(&pplist);

    if (stringmem) {
        COS_FreeHandle(stringmem);
        stringmem = NULL;
    }

    if (ts_buffer) {
        COS_FreeHandle(ts_buffer);
        ts_buffer = NULL;
    }
    ts_first = ts_last = ts_current = NULL;
}
#endif

#if MWCCPSP
// b210's name buffers are 0x100 bytes longer (the clamp is the same)
#if MWCCPS2
#define PRAGMA_ONCE_NAMEBUF 520
#else
#define PRAGMA_ONCE_NAMEBUF 264
#endif

#endif
#if MWCCPSP
// 3.0.1: #pragma once keys are made from the file's full path (and, unless
// old_pragma_once, from the name as written as well); a header that is
// already known is not even loaded; precompiled headers start with the magic
// 0xBEEFFACE
static Boolean setupfile(StringPtr filename, Boolean fullsearch, Boolean isImport, Boolean unk) {
    CPrepFileInfo prepinfo;
    CWFileInfo fileinfo;
    char myfilename[256];
    Str255 file_filename;
    COSFileRef refnum;
    UInt32 magic;
    SInt32 file_size;
    CWMemHandle cache_hnd;
    void* cache;
    CWFileSpec* spec;
    char* path;
    HashNameNode* pathname;
    HashNameNode* writtenname;
    Macro* macro;
    char pathbuf[0x104];
    char namebuf[PRAGMA_ONCE_NAMEBUF];
    char* dst;
    int i;
    int sys;
#if MWCCPS2
    char* base;
#endif

    if (filesp >= 31) {
        was_prep_error = TRUE;
        CError_ErrorTerm(ERR_INCLUDE_NESTING_OVERFLOW);
        return FALSE;
    }

    memclrw(&prepinfo, sizeof(prepinfo));
    prepinfo.isSystemInclude = !fullsearch;
    if (filename) {
        memclrw(&fileinfo, sizeof(fileinfo));
        fileinfo.fullsearch = fullsearch;
        fileinfo.dependencyType = unk ? (char)1 : (char)0;
        fileinfo.isdependentoffile = -1;
        fileinfo.suppressload = !copts.old_pragma_once && cprep_pchloaded;
        memcpy(myfilename, &filename[1], filename[0]);
        myfilename[filename[0]] = 0;

        if (CWFindAndLoadFile(cparamblkptr->context, myfilename, &fileinfo) != cwNoErr) {
            cannotopenerror(filename, FALSE);
            return FALSE;
        }

        if (fileinfo.filedatatype == 0) {
            // not loaded: read it ourselves unless it is a precompiled header
            if (!COS_FileOpen(&fileinfo.filespec, &refnum)) {
                if (!COS_FileGetSize(refnum, &fileinfo.filedatalength) &&
                    !COS_FileReadAt(refnum, 0, &magic, 4) &&
                    magic != 0xBEEFFACE &&
                    (cache = COS_AllocateMemory(fileinfo.filedatalength)) &&
                    !COS_FileRead(refnum, cache, fileinfo.filedatalength)) {
                    fileinfo.filedatatype = cwFileTypeText;
                    fileinfo.filedata = cache;
                }
                COS_FileClose(refnum);
            }
        }

        if ((isImport && fileinfo.alreadyincluded) ||
            (copts.old_pragma_once && include_once && fileinfo.alreadyincluded)) {
            if (fileinfo.filedata) {
                CWReleaseFileText(cparamblkptr->context, fileinfo.filedata);
            }
            return TRUE;
        }

        if (copts.old_pragma_once) {
            prepinfo.textfile = fileinfo.filespec;
            spec = &fileinfo.filespec;
            prepinfo.nameNode =
                CTool_GetPathName(&fileinfo.filespec, (COSFileTime*)&prepinfo.fileModDate);
        } else {
            spec = &fileinfo.filespec;
            path = CTool_GetPathName(&fileinfo.filespec, (COSFileTime*)&prepinfo.fileModDate);

#if MWCCPS2
            // b210 builds both keys through a pointer past the prefix byte
            sys = prepinfo.isSystemInclude;
            base = pathbuf + 1;
            strncpy(base, path, 0x103);
            base[0x102] = 0;
            for (dst = base; *dst; dst++) {
                *dst = tolower(*dst);
            }
            *(--base) = (copts.syspath_once && sys) ? '$' : -'\\';
            pathname = GetHashNameNodeExport(base);

            sys = prepinfo.isSystemInclude;
            base = namebuf + 1;
            if (filename[0] > 0x104U) {
                dst = base + 0x104;
                i = 0x104;
            } else {
                dst = base + filename[0];
                i = filename[0];
            }
            dst[1] = 0;
            while (i >= 0) {
                *(dst--) = tolower((signed char)filename[i]);
                i--;
            }
            *(--base) = (copts.syspath_once && sys) ? '$' : -'\\';
            writtenname = GetHashNameNodeExport(base);
#else
            sys = prepinfo.isSystemInclude;
            strncpy(pathbuf + 1, path, 0x103);
            pathbuf[1 + 0x102] = 0;
            for (dst = pathbuf + 1; *dst; dst++) {
                *dst = tolower(*dst);
            }
            pathbuf[0] = (copts.syspath_once && sys) ? '$' : -'\\';
            pathname = GetHashNameNodeExport(pathbuf);

            sys = prepinfo.isSystemInclude;
            i = filename[0];
            if (i > 0x104) {
                i = 0x104;
            }
            dst = namebuf + 1 + i;
            dst[1] = 0;
            while (i >= 0) {
                *(dst--) = tolower((signed char)filename[i]);
                i--;
            }
            *dst = (copts.syspath_once && sys) ? '$' : -'\\';
            writtenname = GetHashNameNodeExport(dst);
#endif

            if (ismacroname4(pathname)) {
                if (fileinfo.filedata) {
                    CWReleaseFileText(cparamblkptr->context, fileinfo.filedata);
                }
                return TRUE;
            }

            prepinfo.textfile = fileinfo.filespec;
            prepinfo.nameNode = path;
            if (include_once) {
                if (!ismacroname4(pathname)) {
                    macro = galloc(sizeof(Macro));
                    memclrw(macro, sizeof(Macro));
                    macro->name = pathname;
                    macro->next = macrohashtable[pathname->hashval];
                    macro->is_special = FALSE;
                    macrohashtable[pathname->hashval] = macro;
                    if (!copts.old_pragma_once &&
                        copts.warn_pch_portability &&
                        data_0062455C &&
                        !cprep_warned_pch_once) {
                        cprep_warned_pch_once = TRUE;
                        CError_ResetErrorSkip();
                        CError_Warning(ERR_PRAGMA_ONCE_PCH_PORTABILITY);
                    }
                }
                if (!ismacroname4(writtenname)) {
                    macro = galloc(sizeof(Macro));
                    memclrw(macro, sizeof(Macro));
                    macro->name = writtenname;
                    macro->next = macrohashtable[writtenname->hashval];
                    macro->is_special = !copts.old_pragma_once;
                    macrohashtable[writtenname->hashval] = macro;
                    if (!copts.old_pragma_once &&
                        copts.warn_pch_portability &&
                        data_0062455C &&
                        !cprep_warned_pch_once) {
                        cprep_warned_pch_once = TRUE;
                        CError_ResetErrorSkip();
                        CError_Warning(ERR_PRAGMA_ONCE_PCH_PORTABILITY);
                    }
                }
            }

            if (fileinfo.suppressload &&
                CWGetFileText(
                    cparamblkptr->context,
                    &fileinfo.filespec,
                    &fileinfo.filedata,
                    &fileinfo.filedatalength,
                    &fileinfo.filedatatype
                )) {
                fileinfo.fullsearch = fullsearch;
                fileinfo.dependencyType = unk ? (char)1 : (char)0;
                fileinfo.isdependentoffile = -1;
                fileinfo.suppressload = FALSE;
                if (CWFindAndLoadFile(cparamblkptr->context, myfilename, &fileinfo) != cwNoErr) {
                    cannotopenerror(filename, FALSE);
                    return FALSE;
                }
            }
        }

        if (copts.warn_filenamecaps && (copts.warn_filenamecaps_system || fullsearch)) {
            COS_FileGetActualName((char*)spec);
            if (strcmp(func_004393A0(&fileinfo.filespec), myfilename)) {
                CError_Warning(
                    ERR_FILENAME_CASE_MISMATCH, myfilename, func_004393A0(&fileinfo.filespec)
                );
            }
        }

        if (fileinfo.filedata) {
            if (fileinfo.filedatatype == cwFileTypeText) {
                prepinfo.textbuffer = (char*)fileinfo.filedata;
                prepinfo.textlength = fileinfo.filedatalength;
                prepinfo.fileID = fileinfo.fileID;
                prepinfo.recordbrowseinfo = fileinfo.recordbrowseinfo;
            } else if (fileinfo.filedatatype == cwFileTypePrecompiledHeader) {
                cprep_pchloaded = TRUE;
                PrecompilerRead(0, (void*)fileinfo.filedata);
                return TRUE;
            } else {
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
        } else {
            COS_FileGetFSSpecInfo(
                &prepinfo.textfile, NULL, 0, (char*)file_filename, sizeof(file_filename)
            );
            COS_c2pstrcpy(file_filename, (char*)file_filename);
            if (COS_FileOpen(&prepinfo.textfile, &refnum)) {
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
            if (COS_FileReadAt(refnum, 0, &magic, 4) || COS_FileGetSize(refnum, &file_size)) {
                COS_FileClose(refnum);
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
            if (magic == 0xBEEFFACE) {
                if (cparamblkptr->caching_includes) {
                    if (CWAllocMemHandle(cparamblkptr->context, file_size, TRUE, &cache_hnd) !=
                        cwNoErr) {
                        if (CWAllocMemHandle(cparamblkptr->context, file_size, FALSE, &cache_hnd) !=
                            cwNoErr) {
                            COS_FileClose(refnum);
                            CError_NoMem();
                        }
                    }

                    CWLockMemHandle(cparamblkptr->context, cache_hnd, FALSE, &cache);
                    if (COS_FileRead(refnum, cache, file_size)) {
                        COS_FileClose(refnum);
                        CWFreeMemHandle(cparamblkptr->context, cache_hnd);
                        cannotopenerror(filename, FALSE);
                        return FALSE;
                    }
                    COS_FileClose(refnum);
                    CWCachePrecompiledHeader(cparamblkptr->context, &prepinfo.textfile, cache_hnd);
                    cprep_pchloaded = TRUE;
                    PrecompilerRead(0, cache);
                    CWUnlockMemHandle(cparamblkptr->context, cache_hnd);
                    return TRUE;
                } else {
                    cprep_pchloaded = TRUE;
                    PrecompilerRead(refnum, NULL);
                    COS_FileClose(refnum);
                    return TRUE;
                }
            } else {
                COS_FileClose(refnum);
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
        }
    } else {
        if (!cparamblkptr->sourcetext) {
            COS_FileGetFSSpecInfo(
                &cparamblkptr->sourcefile, NULL, 0, (char*)file_filename, sizeof(file_filename)
            );
            COS_c2pstrcpy(file_filename, (char*)file_filename);
            cannotopenerror(file_filename, TRUE);
            return FALSE;
        }

        prepinfo.textfile = cparamblkptr->sourcefile;
        prepinfo.textbuffer = (char*)cparamblkptr->sourcetext;
        prepinfo.textlength = cparamblkptr->sourcetextsize;
        prepinfo.fileID = cparamblkptr->browserfileID;
        prepinfo.recordbrowseinfo = cparamblkptr->recordbrowseinfo;
    }

    if (filesp >= 0) {
        filestack[filesp]->linenumber = linenumber;
        filestack[filesp]->hasprepline = cprep_hasprepline;
        filestack[filesp]->pos = pos - filestack[filesp]->textbuffer;
    }

    pos = prepinfo.textbuffer;
    linenumber = 1;
    at_linestart = TRUE;
    filestack[++filesp] = galloc(sizeof(CPrepFileInfo));
    *filestack[filesp] = prepinfo;
    prep_file = filestack[filesp];
    prep_file_start = prep_file->textbuffer;
    prep_file_end = prep_file->textbuffer + prep_file->textlength;
    if (preprocessing_only && !copts.simple_prepdump) {
        CPrep_PreprocessDumpFileInfo(TRUE);
    }

    return TRUE;
}
#else
static Boolean setupfile(StringPtr filename, Boolean fullsearch, Boolean isImport) {
    CPrepFileInfo prepinfo;
    OSType file_type;
    SInt32 file_size;
    SInt16 refnum;
    Str255 file_filename;
    SInt16 file_vrefnum;
    SInt32 file_dirid;
    CWFileInfo fileinfo;
    char myfilename[256];
    void* cache;
    CWMemHandle cache_hnd;

    if (filesp >= 31) {
        was_prep_error = TRUE;
        CError_ErrorTerm(ERR_INCLUDE_NESTING_OVERFLOW);
        return FALSE;
    }

    memclrw(&prepinfo, sizeof(prepinfo));
    prepinfo.isSystemInclude = !fullsearch;
    if (filename) {
        memclrw(&fileinfo, sizeof(fileinfo));
        fileinfo.fullsearch = fullsearch;
        fileinfo.dependencyType = cwNormalDependency;
        fileinfo.isdependentoffile = -1;
        memcpy(myfilename, &filename[1], filename[0]);
        myfilename[filename[0]] = 0;

        if (CWFindAndLoadFile(cparamblkptr->context, myfilename, &fileinfo) != cwNoErr) {
            cannotopenerror(filename, FALSE);
            return FALSE;
        }

        if ((isImport || include_once) && fileinfo.alreadyincluded) {
            return TRUE;
        }

        prepinfo.textfile = fileinfo.filespec;
        prepinfo.nameNode = CTool_GetPathName(&fileinfo.filespec, &prepinfo.fileModDate);
        if (fileinfo.filedata) {
            if (fileinfo.filedatatype == cwFileTypeText) {
                prepinfo.textbuffer = (char*)fileinfo.filedata;
                prepinfo.textlength = fileinfo.filedatalength;
                prepinfo.fileID = fileinfo.fileID;
                prepinfo.recordbrowseinfo = fileinfo.recordbrowseinfo;
            } else if (fileinfo.filedatatype == cwFileTypePrecompiledHeader) {
                PrecompilerRead(0, (void*)fileinfo.filedata);
                return TRUE;
            } else {
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
        } else {
            COS_FileGetFSSpecInfo(&prepinfo.textfile, &file_vrefnum, &file_dirid, file_filename);
            if (COS_FileOpen(&prepinfo.textfile, &refnum)) {
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
            if (COS_FileGetType(&prepinfo.textfile, &file_type) ||
                COS_FileGetSize(refnum, &file_size)) {
                COS_FileClose(refnum);
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
            if (file_type == copts.headtype) {
                if (cparamblkptr->caching_includes) {
                    if (CWAllocMemHandle(cparamblkptr->context, file_size, TRUE, &cache_hnd) !=
                        cwNoErr) {
                        if (CWAllocMemHandle(cparamblkptr->context, file_size, FALSE, &cache_hnd) !=
                            cwNoErr) {
                            COS_FileClose(refnum);
                            CError_NoMem();
                        }
                    }

                    CWLockMemHandle(cparamblkptr->context, cache_hnd, FALSE, &cache);
                    if (COS_FileRead(refnum, cache, file_size)) {
                        COS_FileClose(refnum);
                        CWFreeMemHandle(cparamblkptr->context, cache_hnd);
                        cannotopenerror(filename, FALSE);
                        return FALSE;
                    }
                    COS_FileClose(refnum);
                    CWCachePrecompiledHeader(cparamblkptr->context, &prepinfo.textfile, cache_hnd);
                    PrecompilerRead(0, cache);
                    CWUnlockMemHandle(cparamblkptr->context, cache_hnd);
                    return TRUE;
                } else {
                    PrecompilerRead(refnum, NULL);
                    COS_FileClose(refnum);
                    return TRUE;
                }
            } else {
                COS_FileClose(refnum);
                cannotopenerror(filename, FALSE);
                return FALSE;
            }
        }
    } else {
        if (!cparamblkptr->sourcetext) {
            COS_FileGetFSSpecInfo(
                &cparamblkptr->sourcefile, &file_vrefnum, &file_dirid, file_filename
            );
            cannotopenerror(file_filename, TRUE);
            return FALSE;
        }

        prepinfo.textfile = cparamblkptr->sourcefile;
        prepinfo.textbuffer = (char*)cparamblkptr->sourcetext;
        prepinfo.textlength = cparamblkptr->sourcetextsize;
        prepinfo.fileID = cparamblkptr->browserfileID;
        prepinfo.recordbrowseinfo = cparamblkptr->recordbrowseinfo;
    }

    if (filesp >= 0) {
        filestack[filesp]->linenumber = linenumber;
        filestack[filesp]->hasprepline = cprep_hasprepline;
        filestack[filesp]->pos = pos - filestack[filesp]->textbuffer;
    }

    pos = prepinfo.textbuffer;
    linenumber = 1;
    at_linestart = TRUE;
    filestack[++filesp] = galloc(sizeof(CPrepFileInfo));
    *filestack[filesp] = prepinfo;
    prep_file = filestack[filesp];
    prep_file_start = prep_file->textbuffer;
    prep_file_end = prep_file->textbuffer + prep_file->textlength;
    if (preprocessing_only && !copts.simple_prepdump) {
        CPrep_PreprocessDumpFileInfo(TRUE);
    }

#if !MWCC_OLD
    cprep_extrafile = NULL;
#endif
    return TRUE;
}
#endif

void CPrep_TSBufferGrow(SInt32 amount) {
    int current_offset = ts_current - ts_first;

    COS_UnlockHandle(ts_buffer);
    if (!COS_ResizeHandle(ts_buffer, sizeof(TStreamElement) * (ts_elements + amount))) {
        CError_NoMem();
    }
    COS_LockHandleHi(ts_buffer);
    ts_elements += amount;
    ts_first = (TStreamElement*)*ts_buffer;
    ts_last = ts_first + (ts_elements - 1);
    ts_current = ts_first + current_offset;
}

void CPrep_TokenStreamGetState(SInt32* state) {
    *state = ts_current - ts_first;
}

void CPrep_TokenStreamSetState(SInt32* state) {
    ts_preread_elements += ts_current - ts_first - *state;
    ts_current = ts_first + *state;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-4)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (444)
#endif
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -4 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 4 // b151 asserts
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT -974 // b137 asserts
#endif
void CPrep_UnLex(void) {
    ++ts_preread_elements;
    --ts_current;
#if MWCCPSP
    CError_ASSERT(1384, ts_current >= ts_first);
#else
#if OLD_IS(OLD_233)
    CError_ASSERT(1269, ts_current >= ts_first);
#else
    CError_ASSERT(909, ts_current >= ts_first);
#endif
#endif
}
#if MWCC_ARM
#undef CError_ARM_SHIFT
#define CError_ARM_SHIFT 0
#endif
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

void CPrep_TokenStreamSetCurState(SInt32* state) {
    ts_preread_elements += ts_current - ts_first - (*state - 1);
    ts_current = ts_first + (*state - 1);
    tk = lex();
}

static SInt32 CPrep_StreamSkipToBrace(CPrepStreamFuncPtr func, SInt32 val) {
    TStreamElement ts;
    val++;

    do {
        switch (lex()) {
            case '{':
                return val;
            case 0:
            case ';':
                return 0;
            case TK_IDENTIFIER:
                if (func) {
                    ts = ts_current[-1];
                    func(&ts);
                    ts_current[-1] = ts;
                    tk = ts.tokentype;
                }
                break;
        }
        val++;
    } while (1);
}

static SInt32 CPrep_StreamSkipBlock(CPrepStreamFuncPtr func, SInt32 val) {
    TStreamElement ts;
    SInt32 brace_level;
    char save_asmpoundcomment;
    char save_cplusplus;
    char starttoken;
    char endtoken;
    SInt32 level;
    SInt16 t;

    save_asmpoundcomment = copts.asmpoundcomment;
    save_cplusplus = copts.cplusplus;
    level = 0;
    brace_level = 1;
    val++;

loop:
    val++;
    switch ((t = lex())) {
        case 0:
            return 0;
        case TK_ASM:
            cprep_nostring = TRUE;
            val++;
            t = lex();
            if ((t == TK_VOLATILE) ||
                ((t == TK_IDENTIFIER) && !strcmp(tkidentifier->name, "__volatile__"))) {
                val++;
                t = lex();
            }
            if (!t) {
                return 0;
            }
            if (t == TK_EOL) {
                t = lex();
                val++;
            }
            if (t == '(') {
                starttoken = '(';
                endtoken = ')';
            } else if (t == '{') {
                starttoken = '{';
                endtoken = '}';
                brace_level++;
            }
            level = 1;
            in_assembler = TRUE;
            val++;
            t = lex();
            if (t == '"') {
                copts.cplusplus = FALSE;
                copts.asmpoundcomment = TRUE;
                goto loop;
            }
            if (t) {
                goto loop;
            }
            return 0;

        case '(':
            if (starttoken == t) {
                level++;
            }
            goto loop;
        case ')':
            if (level && endtoken == t && !--level) {
                cprep_nostring = FALSE;
                in_assembler = FALSE;
                copts.cplusplus = save_cplusplus;
                copts.asmpoundcomment = save_asmpoundcomment;
            }
            goto loop;

        case TK_IDENTIFIER:
            if (func) {
                ts = ts_current[-1];
                func(&ts);
                ts_current[-1] = ts;
                tk = ts.tokentype;
            }
            goto loop;

        case '{':
            brace_level++;
            if (starttoken == t) {
                level++;
            }
            goto loop;
        case '}':
            if (level && endtoken == t && !--level) {
                cprep_nostring = FALSE;
                in_assembler = FALSE;
                copts.cplusplus = save_cplusplus;
                copts.asmpoundcomment = save_asmpoundcomment;
            }
            if (--brace_level > 0) {
                goto loop;
            }
            break;
        default:
            goto loop;
    }

    return val;
}

void CPrep_StreamGetBlock(TokenStream* stream, CPrepStreamFuncPtr func, int unused) {
    Boolean save_eoltokens;
    Boolean tryflag;
    SInt32 start_offset;
    SInt32 count;

    start_offset = ts_current - ts_first - 1;
    tryflag = FALSE;
    stream->tokens = 0;
    stream->firsttoken = NULL;
    count = 0;
    save_eoltokens = cprep_eoltokens;
    cprep_eoltokens = TRUE;

    switch (tk) {
        case TK_TRY:
            tryflag = TRUE;
        case ':':
            if (!(count = CPrep_StreamSkipToBrace(func, 0))) {
                CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
                cprep_eoltokens = save_eoltokens;
                return;
            }
        case '{':
            break;
        default:
            CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
            cprep_eoltokens = save_eoltokens;
            return;
    }

    if (!(count = CPrep_StreamSkipBlock(func, count))) {
        CError_Error(ERR_DECLARATION_SYNTAX_ERROR);
        cprep_eoltokens = save_eoltokens;
        return;
    }

    if (tryflag) {
tryloop:
        switch (lex()) {
            case TK_EOL:
                count++;
                goto tryloop;
            case TK_CATCH:
                if ((count = CPrep_StreamSkipToBrace(func, count)) == 0 ||
                    (count = CPrep_StreamSkipBlock(func, count)) == 0) {
                    CError_Error(ERR_CATCH_EXPECTED);
                    cprep_eoltokens = save_eoltokens;
                    return;
                }
                if (lookahead_noeol() == TK_CATCH) {
                    goto tryloop;
                }
                break;
            default:
                CError_Error(ERR_CATCH_EXPECTED);
                cprep_eoltokens = save_eoltokens;
                return;
        }
    }

    cprep_eoltokens = save_eoltokens;
    stream->tokens = count;
    stream->firsttoken = galloc(count * sizeof(TStreamElement));
    memcpy(stream->firsttoken, ts_first + start_offset, count * sizeof(TStreamElement));
}

void CPrep_StreamGetSemicolon(TokenStream* stream, CPrepStreamFuncPtr func) {
    SInt32 count;
    SInt32 start_offset;
    int save_eoltokens;

    start_offset = ts_current - ts_first - 1;
    save_eoltokens = cprep_eoltokens;
    cprep_eoltokens = TRUE;
    stream->tokens = 0;
    stream->firsttoken = NULL;
    count = 1;

    while (tk && tk != ';') {
        tk = lex();
        if ((tk == TK_IDENTIFIER) && func) {
            func(&ts_current[-1]);
            tk = ts_current[-1].tokentype;
        }
        count++;
    }

    stream->tokens = count;
    stream->firsttoken = galloc(count * sizeof(TStreamElement));
    memcpy(stream->firsttoken, ts_first + start_offset, count * sizeof(TStreamElement));
    cprep_eoltokens = save_eoltokens;
}

void CPrep_StreamGetTemplate(TokenStream* stream, CPrepStreamFuncPtr func) {
    SInt32 count;
    SInt32 start_offset;
    Boolean save_eoltokens;
    SInt16 level;

    start_offset = ts_current - ts_first - 1;
    save_eoltokens = cprep_eoltokens;
    cprep_eoltokens = TRUE;
    stream->tokens = 0;
    stream->firsttoken = NULL;
    count = 0;

loop:
    switch (tk) {
        case 0:
            CError_ErrorTerm(ERR_UNEXPECTED_END_FILE);
        case '}':
            CError_Error(ERR_ILLEGAL_TEMPLATE_DECLARATION);
            return;
        case ';':
            count++;
            break;
        case TK_IDENTIFIER:
            if (func) {
                func(&ts_current[-1]);
                tk = ts_current[-1].tokentype;
            }
        default:
            count++;
            tk = lex();
            goto loop;
        case '{':
            level = 0;
            do {
                count++;
                switch (tk) {
                    case TK_IDENTIFIER:
                        if (func) {
                            func(&ts_current[-1]);
                            tk = ts_current[-1].tokentype;
                        }
                        break;
                    case '{':
                        level++;
                        break;
                    case '}':
                        level--;
                        break;
                }
                if (level <= 0) {
                    break;
                }
                if (!(tk = lex())) {
                    CError_ErrorTerm(ERR_UNEXPECTED_END_FILE);
                }
            } while (1);
            if (lookahead() == ';') {
                tk = lex();
                count++;
            }
    }

    stream->tokens = count;
    stream->firsttoken = galloc(count * sizeof(TStreamElement));
    memcpy(stream->firsttoken, ts_first + start_offset, count * sizeof(TStreamElement));
    cprep_eoltokens = save_eoltokens;
}

void CPrep_StreamInsert(TokenStream* stream, SInt32* state) {
    if (ts_preread_elements + (ts_current - ts_first) + stream->tokens >= ts_elements) {
        CPrep_TSBufferGrow(stream->tokens);
    }
    if (ts_preread_elements) {
        memmove(
            ts_current + stream->tokens, ts_current, sizeof(TStreamElement) * ts_preread_elements
        );
    }
    memcpy(ts_current, stream->firsttoken, sizeof(TStreamElement) * stream->tokens);
    ts_preread_elements += stream->tokens;
    CPrep_TokenStreamGetState(state);
}

void CPrep_StreamRemove(TokenStream* stream, SInt32* state) {
    TStreamElement* end;
    SInt32 amount;

    end = ts_first + *state;
    amount = ts_preread_elements + ((ts_current - ts_first) - *state - stream->tokens);
    if (amount >= 0) {
        if (amount) {
            memmove(end, end + stream->tokens, sizeof(TStreamElement) * amount);
        }
        ts_current = end;
        ts_preread_elements = amount;
    }
}

void CPrep_RemoveTokens(SInt32 amount) {
    CError_ASSERT(1305, ts_preread_elements >= amount);

    ts_preread_elements -= amount;
    memmove(ts_current, ts_current + amount, sizeof(TStreamElement) * ts_preread_elements);
}

void CPrep_TokenStreamFlush(void) {
    if (!ts_preread_elements) {
        ts_current = ts_first;
    }
}

static short CPrep_TokenSize(char* str) {
    int len;
    short c;

    if ((str[0] >= 'a' && str[0] <= 'z') || (str[0] >= 'A' && str[0] <= 'Z') || (str[0] == '_')) {
        len = 1;
        str++;
        do {
            c = *(str++);
            if ((c >= 'a' && c <= 'z') ||
                (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') ||
                (c == '_')) {
                len++;
            } else {
                break;
            }
        } while (1);
        return len;
    }

    switch (str[0]) {
        case '*':
            if (str[1] == '=') {
                return 2;
            }
            break;
        case '/':
            if (str[1] == '=' || str[1] == '*' || str[1] == '/') {
                return 2;
            }
            break;
        case '%':
            if (str[1] == '=') {
                return 2;
            }
            break;
        case '+':
            if (str[1] == '=' || str[1] == '+') {
                return 2;
            }
            break;
        case '-':
            if (str[1] == '>') {
                if (str[2] == '*') {
                    return 3;
                } else {
                    return 2;
                }
            }
            if (str[1] == '=' || str[1] == '-') {
                return 2;
            }
            break;
        case '<':
            if (str[1] == '=') {
                return 2;
            }
            if (str[1] == '<') {
                if (str[2] == '=') {
                    return 3;
                } else {
                    return 2;
                }
            }
            break;
        case '>':
            if (str[1] == '=') {
                return 2;
            }
            if (str[1] == '>') {
                if (str[2] == '=') {
                    return 3;
                } else {
                    return 2;
                }
            }
            break;
        case '&':
            if (str[1] == '=' || str[1] == '&') {
                return 2;
            }
            break;
        case '^':
            if (str[1] == '=') {
                return 2;
            }
            break;
        case '|':
            if (str[1] == '=' || str[1] == '|') {
                return 2;
            }
            break;
        case '=':
            if (str[1] == '=') {
                return 2;
            }
            break;
        case '!':
            if (str[1] == '=') {
                return 2;
            }
            break;
        case '.':
            if (str[1] == '.' && str[2] == '.') {
                return 3;
            }
            if (str[1] == '*') {
                return 2;
            }
            break;
        case ':':
            if (str[1] == ':') {
                return 2;
            }
            break;
    }

    return 1;
}

#if MWCCPSP
static TStreamElement dummyelement; // at file scope so it can be pinned (0x5E8DB8)

TStreamElement* CPrep_CurStreamElement(void) {
#else
TStreamElement* CPrep_CurStreamElement(void) {
    static TStreamElement dummyelement;
#endif

    if (ts_first < ts_current) {
        return ts_current - 1;
    } else {
        return &dummyelement;
    }
}

#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -6 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
void CPrep_GetTokenContext(
    TStreamElement* token,
    CPrepFileInfo** file,
    SInt32* position,
    short* column,
    SInt32* line,
    char* text,
    short* textpos,
    short* textcol,
    char* context,
    short* contextpos
) {
    SInt32 j;
    SInt32 n;
    TStreamElement* tok;
    char *base, *cursor, *start;
    SInt32 offset;
    SInt32 i;
    short c;
    Boolean release;
    short auxshort;
    SInt32 auxlong;
    char* loaded;
    unsigned char name[256];
    CPrepFileInfo* pf;
    char* end;

    if (token && !token->tokenfile) {
        token = NULL;
    }
    tok = token;
    if (!tok && ts_first < ts_current) {
        tok = ts_current - 1;
    }
    if (tok && !tok->tokenfile) {
#if MWCCPSP
        CError_FATAL(1989);
#else
        CError_FATAL(1463);
#endif
    }
    if (was_prep_error || !tok) {
        if (!prep_file) {
            CError_CannotOpen();
        }
        *file = prep_file;
        if (!tokenstacklevel) {
            offset = pos - prep_file_start;
            if (was_prep_error && offset > 0) {
                --offset;
            }
        } else {
            offset = tokenstack[0].pos - prep_file_start;
        }
        *position = offset;
    } else {
        *file = tok->tokenfile;
        *position = offset = tok->tokenoffset;
    }
    if (!(base = (pf = *file)->textbuffer)) {
        if (CWGetFileText(
                cparamblkptr->context, &pf->textfile, (const char**)&loaded, &auxlong, &auxshort
            )) {
#if MWCCPSP
            COS_FileGetPascalName(&pf->textfile, name);
#else
            COS_FileGetFSSpecInfo(&pf->textfile, NULL, NULL, name);
#endif
            cannotopenerror(name, TRUE);
            base = NULL;
        } else {
            base = loaded;
        }
        release = TRUE;
    } else {
        release = FALSE;
    }
#if MWCCPS2
    // b210: a file with #line directives reports the current line number
    if (cprep_hasprepline) {
        *line = linenumber;
    } else
#endif
#if MWCCPSP
    {
        for (j = 0, n = 1; j < offset; j++) {
            if (base[j] == 13) {
                n++;
            }
#else
    for (j = 0, n = 1; j < offset; j++) {
        if (base[j] == 13) {
            n++;
#endif
        }
#if MWCCPSP
        *line = n;
#endif
    }
#if !MWCCPSP
    *line = n;
#endif
    c = CPrep_TokenSize(end = base + offset);
    *column = c;
    if (!token && tokenstacklevel == 1) {
        start = macrostart;
        cursor = macropos;
    } else {
        start = base;
        cursor = end;
    }
    *textpos = 0;
    for (i = 1; i < 80 && cursor - i >= start && cursor[-i] != 13; i++) {}
    --i;
    while ((c = cursor[-i]) && (c == 32 || c == 9 || c == TK_MACRO_NOEXPAND)) {
        --i;
    }
    j = 0;
    while ((c = cursor[-i]) != 13 && c && j < 126) {
        if (!i) {
            *textpos = j;
        }
#if MWCCPS2
        // b210 also shows a macro boundary as a space
        switch (c) {
            case TK_MACRO_NOEXPAND:
                break;
            case TK_MACRO_BOUNDARY:
            case 9:
                text[j] = 32;
                j++;
                break;
            default:
                text[j] = c;
                j++;
                break;
        }
#else
        if (c != TK_MACRO_NOEXPAND) {
            text[j] = c == 9 ? 32 : c;
            j++;
        }
#endif
        --i;
    }
    if (!i) {
        text[j] = 32;
        *textpos = j;
        text[j + 1] = 0;
        *textcol = 1;
    } else {
        text[j] = 0;
        *textcol = CPrep_TokenSize(text + *textpos);
    }
    if (offset > 16) {
        cursor = end - 16;
        *contextpos = 16;
    } else {
        cursor = base;
        *contextpos = offset;
    }
    for (n = 0; n < 31 && *cursor; n++) {
        context[n] = *cursor++;
    }
    context[n] = 0;
    if (release) {
        CWReleaseFileText(cparamblkptr->context, base);
    }
    was_prep_error = FALSE;
}
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

void CPrep_Error(short code) {
    Boolean save = in_assembler;
    in_assembler = FALSE;
    if (code == ERR_UNEXPECTED_END_FILE && (tokenstacklevel > 0 || pos < prep_file_end)) {
        code = ERR_ILLEGAL_TOKEN;
    }
    was_prep_error = TRUE;
    CError_Error(code);
    in_assembler = save;
}

void CPrep_ErrorName(short code, const char* name) {
    Boolean save = in_assembler;
    in_assembler = FALSE;
    was_prep_error = TRUE;
    if ((unsigned short)code == ERR_UNEXPECTED_END_FILE &&
        (tokenstacklevel > 0 || pos < prep_file_end)) {
        CError_Error(ERR_ILLEGAL_TOKEN);
    } else {
        CError_Error(code, name);
    }
    in_assembler = save;
}

void CPrep_Warning(short code) {
    Boolean save = in_assembler;
    in_assembler = FALSE;
    was_prep_error = TRUE;
    CError_Warning(code);
    in_assembler = save;
}

void CPrep_WarningName(short code, const char* name) {
    Boolean save = in_assembler;
    in_assembler = FALSE;
    was_prep_error = TRUE;
    CError_Warning(code, name);
    in_assembler = save;
}

void CPrep_ErrorMessage(int errTable, char* str, Boolean isTerminal, Boolean isWarning) {
    Boolean save = in_assembler;
    in_assembler = FALSE;
    was_prep_error = TRUE;
    CError_ErrorMessage(errTable, str, isTerminal, isWarning);
    in_assembler = save;
}

void CPrep_ErrorMessageVA(
    int code, const char* format, va_list list, Boolean isTerminal, Boolean isWarning
) {
    Boolean save = in_assembler;
    in_assembler = FALSE;
    was_prep_error = TRUE;
    CError_ErrorMessageVA(code, format, list, isTerminal, isWarning);
    in_assembler = save;
}

void popfile(void) {
    char* text;
    CPrepFileInfo* file;

    if (filesp < 0) {
        return;
    }

#if MWCCPSP
    // 3.0.1: only text with a file name behind it is released
    if (prep_file->nameNode) {
        CWReleaseFileText(cparamblkptr->context, prep_file->textbuffer);
    }
    prep_file->textbuffer = NULL;
#else
    CWReleaseFileText(cparamblkptr->context, prep_file->textbuffer);
    prep_file->textbuffer = NULL;
#if !MWCC_OLD
    if (cprep_extrafile && (text = cprep_extrafile->textbuffer)) {
        CWReleaseFileText(cparams.context, text);
        cprep_extrafile->textbuffer = NULL;
        cprep_extrafile = NULL;
    }
#endif
#endif
    if (--filesp >= 0) {
#if MWCCPSP
        prep_file = file = filestack[filesp];
        prep_file_start = file->textbuffer;
        prep_file_end = file->textbuffer + file->textlength;
        pos = prep_file_start + file->pos;
        linenumber = file->linenumber;
        cprep_hasprepline = file->hasprepline;
#else
        prep_file_start = (prep_file = file = filestack[filesp])->textbuffer;
        prep_file_end = prep_file->textbuffer + prep_file->textlength;
        pos = prep_file_start + file->pos;
        linenumber = prep_file->linenumber;
        cprep_hasprepline = prep_file->hasprepline;
#endif
        at_linestart = TRUE;
    }
    if (preprocessing_only && !copts.simple_prepdump) {
        CPrep_PreprocessDumpFileInfo(TRUE);
    }
}

static SInt32 prepoffset(void) {
    if (filesp > 0) {
        return filestack[0]->pos;
    } else if (tokenstacklevel) {
        return tokenstack[0].pos - filestack[filesp]->textbuffer;
    } else {
        return pos - filestack[0]->textbuffer;
    }
}

static SInt32 prepoffset2(void) {
    return lineoffset;
}

#if MWCC_ARM
// 0x467390: the source file the following code and data come from (the main file: none). b137
// passes the file's date as two words (a string's: the current time); ObjGen_SrcBreakName
// ignores it, and the shared prototype has one word.
void CPrep_SetSourceFile(FileOffsetInfo* foi) {
    TStreamPos pos;
    PrepFile* file;

    pos = *(TStreamPos*)foi; // the 12 bytes, as b137 copies them
    CPrep_FlattenSourcePos(&pos);
    file = (PrepFile*)pos.tokenfile;
    if (!file) {
        return;
    }
    if ((PrepFile*)cprep_cursymfile == file) {
        return;
    }
    if (file->kind == PREPFILE_FILE && file->mainfile) {
        if (cparamblkptr->precompile != 1) {
            ObjGen_SrcBreakName(NULL, file->u.f.moddate.lo, FALSE);
        }
        cprep_cursymfile = (CPrepFileInfo*)file;
        return;
    }
    if (cparamblkptr->precompile != 1) {
        ObjGen_SrcBreakName(file->name, file->kind ? 0 : file->u.f.moddate.lo, FALSE);
    }
    cprep_cursymfile = (CPrepFileInfo*)file;
}
#elif MWCCPSP
extern unsigned long long func_00439CF0(void); // COSToolsCLT: the current time

void CPrep_SetSourceFile(FileOffsetInfo* foi) {
    CPrepFileInfoList* list;

    if (!foi->file) {
        return;
    }

    if (foi->file == filestack[0]) {
        if (!cprep_cursymfile) {
            return;
        }
        if (cparamblkptr->precompile != 1) {
            ObjGen_SrcBreakName(NULL, func_00439CF0(), FALSE);
        }
        cprep_cursymfile = NULL;
        return;
    }

    if (cprep_cursymfile == foi->file) {
        return;
    }

    for (list = cprep_files; list; list = list->next) {
        if (foi->file == list->fileinfo) {
            if (cparamblkptr->precompile != 1) {
                ObjGen_SrcBreakName(
                    GetHashNameNodeExport(list->fileinfo->nameNode),
                    *(unsigned long long*)&list->fileinfo->fileModDate,
                    FALSE
                );
            }
            cprep_cursymfile = foi->file;
            return;
        }
    }

    list = galloc(sizeof(CPrepFileInfoList));
    list->next = cprep_files;
    cprep_files = list;
    list->fileinfo = foi->file;
    if (cparamblkptr->precompile != 1) {
        ObjGen_SrcBreakName(
            GetHashNameNodeExport(list->fileinfo->nameNode),
            *(unsigned long long*)&list->fileinfo->fileModDate,
            TRUE
        );
    }
    cprep_cursymfile = foi->file;
}
#else
void CPrep_SetSourceFile(FileOffsetInfo* foi) {
    CPrepFileInfoList* list;

    if (!foi->file) {
        return;
    }

    if (foi->file == filestack[0]) {
        if (!cprep_cursymfile) {
            return;
        }
        if (cparamblkptr->precompile != 1) {
            ObjGen_SrcBreakName(NULL, 0, FALSE);
        }
        cprep_cursymfile = NULL;
        return;
    }

    if (cprep_cursymfile == foi->file) {
        return;
    }

    for (list = cprep_files; list; list = list->next) {
        if (foi->file == list->fileinfo) {
            if (cparamblkptr->precompile != 1) {
                ObjGen_SrcBreakName(list->fileinfo->nameNode, list->fileinfo->fileModDate, FALSE);
            }
            cprep_cursymfile = foi->file;
            return;
        }
    }

#if !MWCC_OLD
    if (foi->file == cprep_extrafile) {
        if (cparamblkptr->precompile != 1) {
            ObjGen_SrcBreakName(cprep_extrafile->nameNode, cprep_extrafile->fileModDate, FALSE);
        }
        cprep_cursymfile = foi->file;
        return;
    }
#endif

    list = galloc(sizeof(CPrepFileInfoList));
    list->next = cprep_files;
    cprep_files = list;
    list->fileinfo = foi->file;
    if (cparamblkptr->precompile != 1) {
        ObjGen_SrcBreakName(list->fileinfo->nameNode, list->fileinfo->fileModDate, TRUE);
    }
    cprep_cursymfile = foi->file;
}
#endif

#if MWCCPSP
char* CPrep_GetSourceFilePath(CPrepFileInfo* fileinfo) {
    char* node;
#else
HashNameNode* CPrep_GetSourceFilePath(CPrepFileInfo* fileinfo) {
    HashNameNode* node;
#endif

    if ((node = fileinfo->nameNode) == NULL) {
        node = CTool_GetPathName(&fileinfo->textfile, NULL);
    }
    return node;
}

#if MWCC_ARM
// b137: the lexer's position, for a file offset in the file being read (3.0.1's file stack is gone;
// b137's CFunc.cpp keeps TStreamPos positions instead, not yet decompiled)
static void CPrep_LexerFileOffset(FileOffsetInfo* foi) {
    TStreamPos pos;

    lexer_getpos(&pos);
    if (pos.tokenline > foi->tokenline) {
        foi->tokenline = pos.tokenline;
    }
    if (pos.tokenoffset > foi->tokenoffset) {
        foi->tokenoffset = pos.tokenoffset;
    }
}
#endif

void CPrep_NewFileOffsetInfo(FileOffsetInfo* foi, TStreamElement* ts) {
    if (!ts || !ts->tokenfile) {
        if (ts_first < ts_current) {
            foi->file = ts_current[-1].tokenfile;
            foi->tokenline = ts_current[-1].tokenline;
#if !OLD_IS(OLD_233)
            foi->tokenoffset = ts_current[-1].tokenoffset;
#endif
        } else {
#if MWCC_ARM
            TStreamPos pos;

            lexer_getpos(&pos);
            foi->file = pos.tokenfile;
            foi->tokenline = pos.tokenline;
            foi->tokenoffset = pos.tokenoffset;
#else
            foi->file = filestack[filesp];
            foi->tokenline = linenumber;
#if !OLD_IS(OLD_233)
            if (tokenstacklevel) {
                foi->tokenoffset = tokenstack[0].pos - filestack[filesp]->textbuffer;
            } else {
                foi->tokenoffset = pos - filestack[filesp]->textbuffer;
            }
#endif
#endif
        }
    } else {
        foi->file = ts->tokenfile;
        foi->tokenline = ts->tokenline;
#if !OLD_IS(OLD_233)
        foi->tokenoffset = ts->tokenoffset;
#endif
    }
#if !MWCC_ARM
    foi->is_inline = FALSE;
#endif
}

SInt32 CPrep_GetFileOffsetInfo(FileOffsetInfo* foi) {
    SInt32 p;
    int i;
    SInt32 off;

    if (ts_first < ts_current && ts_current[-1].tokenfile == foi->file) {
#if MWCC_OLD
        i = ts_current[-1].tokenline;
        if (i > foi->tokenline) {
            foi->tokenline = i;
#else
        p = ts_current[-1].tokenline;
        if (p > foi->tokenline) {
            foi->tokenline = p;
#endif
        }
#if !OLD_IS(OLD_233)
        off = ts_current[-1].tokenoffset;
        if (off > foi->tokenoffset) {
            foi->tokenoffset = off;
        }
#endif
#if MWCC_ARM
    } else if (foi->file == (struct CPrepFileInfo*)lexer_curfile()) {
        CPrep_LexerFileOffset(foi);
#else
    } else if (foi->file == filestack[filesp]) {
        if (linenumber > foi->tokenline) {
            foi->tokenline = linenumber;
        }
#if !OLD_IS(OLD_233)
        if (tokenstacklevel) {
            p = tokenstack[0].pos - filestack[filesp]->textbuffer;
        } else {
            p = pos - filestack[filesp]->textbuffer;
        }
        if (p > foi->tokenoffset) {
            foi->tokenoffset = p;
        }
#endif
    } else {
        for (i = filesp - 1; i >= 0; i--) {
            if (foi->file == filestack[i]) {
                if (filestack[i]->linenumber > foi->tokenline) {
                    foi->tokenline = filestack[i]->linenumber;
                }
#if !OLD_IS(OLD_233)
                if (filestack[i]->pos > foi->tokenoffset) {
                    foi->tokenoffset = filestack[i]->pos;
                }
#endif
                break;
            }
        }
#endif
    }

    return foi->tokenline;
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-4)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (525)
#endif
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -6 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
#if MWCC_ARM
extern FileOffsetInfo b137_data_0063BA58; // CFunc.c: the statements' position, flattened
extern FileOffsetInfo b137_data_0063CCD0; // CParser.c: the declaration's
extern SInt32 sourceline; // CFunc.c
#endif
void CPrep_GetFileOffsetInfo2(FileOffsetInfo* foi, SInt32* pLine, HashNameNode** pName) {
    SInt32 p;
    int i;
    SInt32 off;

#if MWCC_ARM
    // 0x4A3C70 (CFunc.c): b137's statements take the current position, as read (the
    // declaration's) and flattened; 3.0.1's callers ask for the flattened position's file
    // (sourcefilepath) and last word (sourceoffset), and sourceline is its middle word
    CPrep_GetSourcePos2((TStreamPos*)&b137_data_0063CCD0, (TStreamPos*)&b137_data_0063BA58);
    *pName = (HashNameNode*)b137_data_0063BA58.file;
    sourceline = b137_data_0063BA58.tokenline;
    *pLine = b137_data_0063BA58.tokenoffset;
    return;
#endif
    if (ts_first < ts_current && ts_current[-1].tokenfile == foi->file) {
#if MWCC_OLD
        i = ts_current[-1].tokenline;
        if (i > foi->tokenline) {
            foi->tokenline = i;
#else
        p = ts_current[-1].tokenline;
        if (p > foi->tokenline) {
            foi->tokenline = p;
#endif
        }
#if MWCCPSP
        p = ts_current[-1].tokenoffset;
        if (p > foi->tokenoffset) {
            foi->tokenoffset = p;
        }
#elif !OLD_IS(OLD_233)
        off = ts_current[-1].tokenoffset;
        if (off > foi->tokenoffset) {
            foi->tokenoffset = off;
        }
#endif
#if MWCC_ARM
    } else if (foi->file == (struct CPrepFileInfo*)lexer_curfile()) {
        CPrep_LexerFileOffset(foi);
#else
    } else if (foi->file == filestack[filesp]) {
        if (linenumber > foi->tokenline) {
            foi->tokenline = linenumber;
        }
#if !OLD_IS(OLD_233)
        if (tokenstacklevel) {
            p = tokenstack[0].pos - filestack[filesp]->textbuffer;
        } else {
            p = pos - filestack[filesp]->textbuffer;
        }
        if (p > foi->tokenoffset) {
            foi->tokenoffset = p;
        }
#endif
    } else {
        for (i = filesp - 1; i >= 0; i--) {
            if (foi->file == filestack[i]) {
                if (filestack[i]->linenumber > foi->tokenline) {
                    foi->tokenline = filestack[i]->linenumber;
                }
#if !OLD_IS(OLD_233)
                if (filestack[i]->pos > foi->tokenoffset) {
                    foi->tokenoffset = filestack[i]->pos;
                }
#endif
                break;
            }
        }
#endif
    }

#if MWCCPSP
    // 3.0.1 keeps the path and names the statement's file by hashing it
    *pLine = foi->tokenline;
    CError_ASSERT(2579, *pLine >= 0);
    *pName = NULL;
    {
        CPrepFileInfo* file;
        char* path;
#if MWCC_ARM
        // b137: the file is the preprocessor's (PrepFile), and has its name
        if (foi->file) {
            *pName = ((PrepFile*)foi->file)->name;
        }
#else
        if ((file = foi->file) && (path = file->nameNode)) {
            *pName = GetHashNameNodeExport(path);
        }
#endif
    }
#else
#if !MWCC_OLD
    if (foi->file && foi->file->linedelta) {
        *pLine = linenumber;
    } else {
#endif
        *pLine = foi->tokenline;
#if !MWCC_OLD
    }
#endif
    CError_ASSERT(2019, *pLine >= 0);
    *pName = foi->file ? foi->file->nameNode : NULL;
#endif
}
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

void CPrep_ResetFileInfo(CPrepFileInfo* file) {
#if MWCCPSP
    char* name;
    char* mainname;

    if (file && file->hasprepline) {
        name = CTool_GetPathName(&file->textfile, NULL);
        if (!file->nameNode || strcmp(file->nameNode, name)) {
            mainname = CTool_GetPathName(&cparamblkptr->sourcefile, NULL);
            if (!strcmp(name, mainname)) {
                name = NULL;
            }
            file->nameNode = name;
        }
    }
#else
    HashNameNode* name;
    HashNameNode* mainname;

    if (file && file->hasprepline) {
        name = CTool_GetPathName(&file->textfile, NULL);
        if (file->nameNode != name) {
            mainname = CTool_GetPathName(&cparamblkptr->sourcefile, NULL);
#if !MWCC_OLD
            file->linedelta = 0;
#endif
            if (name == mainname) {
                name = NULL;
            }
            file->nameNode = name;
        }
    }
#endif
}

void CPrep_GetPrepPos(CPrepFileInfo** file, SInt32* ppos) {
    *file = prep_file;
    if (tokenstacklevel > 0) {
        *ppos = tokenstack->pos - prep_file_start;
    } else {
        *ppos = pos - prep_file_start;
    }
}
#if MWCCPSP

#endif
#if MWCCPSP || MWCC_OLD_LATE
// 3.0.1: the option defaults C_Compiler starts from (0x442C40; b52 0x43DC10)
static void CPrep_SetDefaultOptions(void) {
#if MWCC_ARM
    // b137 (0x46A120)
    copts.emit_templ_stack = TRUE;
    copts.access_errors = TRUE;
    copts.delete_exception = TRUE;
    copts.template_patch = TRUE;
    copts.simple_class_byval = TRUE;
    copts.array_new_delete = TRUE;
    copts.syspath_once = TRUE;
    copts.arg_dep_lookup = TRUE;
    copts.warn_uninitializedvar = TRUE;
    copts.warn_possiblyuninitializedvar = FALSE;
    copts.longlong_prepeval = copts.longlong = TRUE;
    copts.vbase_ctor_offset = TRUE;
    copts.optEH = TRUE;
    copts.optEHC = FALSE;
    copts.new_mangler = TRUE;
    if (copts.cplusplus) {
        copts.const_strings = TRUE;
    }
    copts.new_calldeduction = TRUE;
    copts.late_fixes = TRUE;
    copts.opt_classresults = TRUE;
    copts.show_error_filestack = TRUE;
    copts.filestack_show_fullpath = TRUE;
    copts.stdc_fp_contract = FALSE;
    copts.stdc_fenv_access = TRUE;
    copts.stdc_cx_limitedr = FALSE;
    copts.always_fold_floats = TRUE;
    copts.warn_illunionmembers = TRUE;
    copts.msg_show_lineref = TRUE;
    copts.msg_show_realref = TRUE;
    copts.dumpir_postiro = TRUE; // ExpandIR_Dump does nothing
    copts.multibyteaware_preserve_literals = TRUE;
    copts.defer_defarg_parsing = TRUE;
    copts.showmessagenumber = FALSE;
    copts.strictheaderchecking = TRUE;
    return;
#endif
    copts.access_errors = TRUE;
    copts.delete_exception = TRUE;
    copts.som_call_optimize = TRUE;
    copts.template_patch = TRUE;
    copts.template_friends = TRUE;
    copts.simple_class_byval = TRUE;
    copts.array_new_delete = TRUE;
    copts.syspath_once = TRUE;
    copts.arg_dep_lookup = TRUE;
    copts.warn_impl_i2f_conv = FALSE;
    copts.warn_impl_f2i_conv = TRUE;
    copts.warn_impl_s2u_conv = TRUE;
    copts.warn_uninitializedvar = TRUE;
    copts.longlong_prepeval = copts.longlong = TRUE;
    copts.vbase_ctor_offset = TRUE;
    copts.vbase_abi_v2 = TRUE;
    copts.optEH = TRUE;
    copts.optEH2 = FALSE;
    copts.new_mangler = TRUE;
    if (copts.cplusplus) {
        copts.const_strings = TRUE;
    }
    copts.new_calldeduction = TRUE;
    copts.late_fixes = TRUE;
    copts.opt_classresults = FALSE;
    copts.show_error_filestack = TRUE;
    copts.warn_illunionmembers = TRUE;
    COPTS_B151_SET(mwabi_bitfields, TRUE);
}
#endif

#if MWCCPSP
// setup/cleanup as 3.0.1 calls them (no argument to the precompiler setup)
extern void func_004F85E0(void); // SetupPrecompiler
extern void IRO_InitializeAllocators(void); // 3.0.1: the optimizer pools of both heaps
extern void IRO_TerminateAllocators(void);
extern CWMemHandle COS_DetachHandle(Handle* handle); // the list's data as a handle

UInt8 C_Compiler(CompilerLinkerParamBlk* param) {
    TStreamElement ts;
    UInt8 code;

    CInt64_Init();
    cprep_packstackp = 128;
    widestring = FALSE;
    cprep_nomem_exit = FALSE;
    cparamblkptr = param;
    prep_file = NULL;
    linenumber = lines = 0;
    cprep_hasprepline = FALSE;

    if (CWDisplayLines(param->context, 0) != cwNoErr) {
        return 0;
    }

    linetick = COS_GetTicks() + 5;
    code = 0;
    CPrep_SetDefaultOptions();

    if (initheaps(&CError_NoMem)) {
        releaseheaps();
        cprep_nomem_exit = TRUE;
        code = 255;
    } else {
        if (setjmp(errorreturn) == 0) {
            preprocessing_only = param->preprocess;
            InitNameHash();
            setupprep();
            CParser_Setup();
            func_004F85E0();
            SetupAssembler();
            ObjGen_Setup();
            IRO_InitializeAllocators();
            PointerAnalysis_Setup();
            CBrowse_Setup(param);
            if (preprocessing_only && InitGList(&pplist, 10000)) {
                CError_NoMem();
            }

            setupfile(NULL, TRUE, FALSE, TRUE);
            if (copts.oldprefixname[0]) {
                setupfile(copts.oldprefixname, TRUE, FALSE, TRUE);
            }

            coptssave = galloc(sizeof(CompilerLinkerOptions));
            *coptssave = copts;
            coptpushs = NULL;
            coptpush = NULL;
            if (preprocessing_only) {
                CPrep_Preprocess();
            } else {
                cparser();
            }

            if (CWDisplayLines(param->context, lines) != cwNoErr) {
                anyerrors = TRUE;
            }

            if (tokenstacklevel) {
                was_prep_error = TRUE;
                CError_ErrorTerm(ERR_UNTERMINATED_IF_MACRO);
            } else if (iflevel) {
                memset(&ts, 0, sizeof(ts));
                was_prep_error = FALSE;
                ts.tokenfile = ifstack[iflevel - 1].file;
                ts.tokenoffset = ifstack[iflevel - 1].pos;
                if (iflevel) {
                    CError_SetErrorToken(&ts);
                }
                CError_ErrorTerm(ERR_UNTERMINATED_IF_MACRO);
            }

            if (!anyerrors) {
                if (param->precompile == 1 && !param->preprocess) {
                    CBrowse_Finish(param);
                    PrecompilerWrite();
                } else if (!param->preprocess) {
                    ObjGen_Finish();
                    CBrowse_Finish(param);
                }
                code = 1;
            }
        } else {
            CWDisplayLines(param->context, lines);
        }

        if (param->preprocess && pplist.data) {
            if (code || anyerrors) {
                ShrinkGList(&pplist);
                cparamblkptr->object.objectdata = COS_DetachHandle((Handle*)&pplist);
                cparamblkptr->object.browsedata = NULL;
            } else {
                FreeGList(&pplist);
            }
        }

        CParser_Cleanup();
        CleanupPrecompiler();
        CleanupAssembler();
        ObjGen_Cleanup();
        ObjGen_CodeCleanup();
        PointerAnalysis_Cleanup();
        IRO_TerminateAllocators();
        cleanupprep();
        CBrowse_Cleanup(param);
    }

    param->object.compiledlines = lines;
    if (cprep_nomem_exit) {
        CompilerGetCString(7, string);
        CWReportMessage(cparamblkptr->context, NULL, string, NULL, messagetypeError, 0);
    }

    return code;
}
#else
UInt8 C_Compiler(CompilerLinkerParamBlk* param) {
    TStreamElement ts;
    UInt8 code;

    CInt64_Init();
    cprep_packstackp = 128;
    widestring = FALSE;
    cprep_nomem_exit = FALSE;
    cparamblkptr = param;
    prep_file = NULL;
    linenumber = lines = 0;
    cprep_hasprepline = FALSE;

    if (CWDisplayLines(param->context, 0) != cwNoErr) {
        return 0;
    }

    linetick = COS_GetTicks() + 5;
    code = 0;
#if MWCC_OLD_LATE
    CPrep_SetDefaultOptions();
#else
    copts.delete_exception = TRUE;
    copts.som_call_optimize = TRUE;
    copts.template_patch = TRUE;
    copts.template_friends = TRUE;
    copts.simple_class_byval = TRUE;
    copts.array_new_delete = TRUE;
    copts.syspath_once = TRUE;
    copts.arg_dep_lookup = TRUE;
#if OLD_IS(OLD_233)
    COPTS_T.warn_uninitializedvar = TRUE;
#else
    // 011126 has no warn_uninitializedvar (C_Compiler 0x43CDA0 doesn't store
    // it; IRO_Optimizer 0x43A910 calls IRO_CheckInit unconditionally). Its
    // pragma is gone, so here it stays TRUE: the same thing.
    copts.warn_uninitializedvar = TRUE;
#endif
    copts.longlong_prepeval = copts.longlong = TRUE;
    copts.vbase_ctor_offset = TRUE;
    copts.vbase_abi_v2 = TRUE;
#if OLD_IS(OLD_233)
    COPTS_T.optEH = TRUE;
    COPTS_T.optEH2 = FALSE;
#else
    copts.optEH = TRUE;
    copts.optEH2 = FALSE;
#endif
    if (copts.cplusplus) {
        copts.const_strings = TRUE;
    }
#if !MWCC_OLD
    copts.inline_bottom_up = TRUE;
#endif
#if OLD_IS(OLD_233)
    // 2.3.3 has only the old argument matching: its CExpr_AssignmentPromotion
    // (0x46F220) is oldassignmentpromotion (assign_check, then assign_node),
    // its argument lists always pointer_generation (0x46F500), and it has no
    // #pragma old_argmatch
    COPTS_T.old_argmatch = TRUE;
#endif
#endif

    if (initheaps(&CError_NoMem)) {
        releaseheaps();
        cprep_nomem_exit = TRUE;
        code = 255;
    } else {
        if (setjmp(errorreturn) == 0) {
            InitNameHash();
            setupprep();
            CParser_Setup();
            SetupPrecompiler(cparamblkptr->precompile);
            SetupAssembler();
            ObjGen_Setup();
#if MWCC_OLD_LATE
            IRO_InitializeAllocators();
#endif
            PointerAnalysis_Setup();
            CBrowse_Setup(param);

            setupfile(NULL, TRUE, FALSE);
            if (copts.oldprefixname[0]) {
                setupfile(copts.oldprefixname, TRUE, FALSE);
            }

            coptssave = galloc(sizeof(CompilerLinkerOptions));
            *coptssave = copts;
            coptpushs = NULL;
            coptpush = NULL;
            preprocessing_only = param->preprocess;
            if (param->preprocess) {
                CPrep_Preprocess();
            } else {
                cparser();
            }

            if (CWDisplayLines(param->context, lines) != cwNoErr) {
                anyerrors = TRUE;
            }

            if (tokenstacklevel) {
                was_prep_error = TRUE;
                CError_ErrorTerm(ERR_UNTERMINATED_IF_MACRO);
            } else if (iflevel) {
                was_prep_error = FALSE;
                ts.tokenfile = ifstack[iflevel - 1].file;
                ts.tokenoffset = ifstack[iflevel - 1].pos;
                if (iflevel) {
                    CError_SetErrorToken(&ts);
                }
                CError_ErrorTerm(ERR_UNTERMINATED_IF_MACRO);
            }

            if (!anyerrors) {
                if (param->precompile == 1) {
                    CBrowse_Finish(param);
                    PrecompilerWrite();
                } else if (!param->preprocess) {
                    ObjGen_Finish();
                    CBrowse_Finish(param);
                }
                code = 1;
            }

            if (param->preprocess) {
                cparamblkptr->objectdata = pplist.data;
                pplist.data = NULL;
                cparamblkptr->browsedata = NULL;
            }
        } else {
            CWDisplayLines(param->context, lines);
        }

        CParser_Cleanup();
        CleanupPrecompiler();
        CleanupAssembler();
        ObjGen_Cleanup();
        ObjGen_CodeCleanup();
        PointerAnalysis_Cleanup();
#if MWCC_OLD_LATE
        IRO_TerminateAllocators();
#endif
        cleanupprep();
        CBrowse_Cleanup(param);
    }

    param->object.compiledlines = lines;
    if (cprep_nomem_exit) {
        CompilerGetCString(7, string);
        CWReportMessage(cparamblkptr->context, NULL, string, NULL, messagetypeError, 0);
    }

    return code;
}
#endif

static void pushtokenseq(Macro* macro) {
#if V301_SINCE(219)
    if (tokenstacklevel >= 256) {
#else
    if (tokenstacklevel >= 128) {
#endif
        was_prep_error = TRUE;
        CError_ErrorTerm(ERR_MACROS_TOO_COMPLEX);
#if MWCC_OLD
        return;
#endif
    } else {
        tokenstack[tokenstacklevel].pos = pos;
        tokenstack[tokenstacklevel].macrostart = macrostart;
        tokenstack[tokenstacklevel].macro = macro;
        if (macro) {
            macro->isExpanding = TRUE;
        }
        tokenstack[tokenstacklevel].macrocheck = macrocheck;
        tokenstacklevel++;
    }
}

void poptokenseq(void) {
    if (!--tokenstacklevel && dofreeaheap) {
        freeaheap();
    }

    pos = tokenstack[tokenstacklevel].pos;
    macrostart = tokenstack[tokenstacklevel].macrostart;
    if (tokenstack[tokenstacklevel].macro) {
        tokenstack[tokenstacklevel].macro->isExpanding = FALSE;
    }
    macrocheck = tokenstack[tokenstacklevel].macrocheck;
    spaceskip = TRUE;
}

static Boolean is_nextchar(short t) {
    char* p = pos;
#if MWCC_OLD
    short level;
#else
    short level = tokenstacklevel;
#endif
    short c;
#if MWCC_OLD
    short b69_dead;
#endif

#if MWCC_OLD
    b69_dead = level = tokenstacklevel;

#endif
    do {
        switch ((c = *p)) {
            case 0:
                if (level <= 0) {
                    return FALSE;
                }
                p = tokenstack[--level].pos;
                continue;
            case 13:
                p++;
                continue;
        }
        if (c == t) {
            return TRUE;
        }
        if (c != ' ' && (c < 9 || c > 12)) {
            break;
        }
        p++;
    } while (1);

    return FALSE;
}

static Macro* ismacroname(void) {
    Macro* scan;
    int save_macrocheck;
    HashNameNode* name = tkidentifier;

    for (scan = macrohashtable[name->hashval]; scan; scan = scan->next) {
        if (scan->name == name) {
            if (scan->is_special) {
#if MWCCPSP
                // 3.0.1 has no AltiVec model and always defines __STDC__
                if (scan == &cpplM && !copts.cplusplus) {
                    return NULL;
                }
                if (scan == &ecppM && (!copts.cplusplus || !copts.ecplusplus)) {
                    return NULL;
                }
#else
#if MWCC_OLD
                if (scan == &vecM && !COPTS_X.altivec_model) {
#else
                if (scan == &vecM && !copts.altivec_model) {
#endif
                    return NULL;
                }
                if (scan == &stdcM && copts.cplusplus) {
                    return NULL;
                }
                if (scan == &cpplM && !copts.cplusplus) {
                    return NULL;
                }
                if (scan == &ecppM && (!copts.cplusplus || !copts.ecplusplus)) {
                    return NULL;
                }
#endif
            }

            if (scan->isExpanding) {
                waslockedmacro = TRUE;
                return NULL;
            }

            if (scan->nargs) {
                save_macrocheck = macrocheck;
                macrocheck = FALSE;
                gotonexttoken();
                macrocheck = save_macrocheck;
                if (*pos != '(') {
                    return NULL;
                }
            }

            return scan;
        }
    }

    return NULL;
}

static Macro* ismacroname2(char* str) {
    Macro* scan;
    HashNameNode* name = tkidentifier;

    for (scan = macrohashtable[name->hashval]; scan; scan = scan->next) {
        if (scan->name == name) {
            if (scan->isExpanding) {
                waslockedmacro = TRUE;
                return NULL;
            }

            if (scan->nargs) {
                while (*str == ' ' || (*str >= 9 && *str <= 12)) {
                    str++;
                }
                if (*str != '(' && !is_nextchar('(')) {
                    return NULL;
                }
            }

            return scan;
        }
    }

    return NULL;
}

static Macro* ismacroname5(char* str) {
    Macro* scan;
    HashNameNode* name = tkidentifier;

    for (scan = macrohashtable[name->hashval]; scan; scan = scan->next) {
        if (scan->name == name) {
            if (scan->isExpanding) {
                waslockedmacro = TRUE;
                return NULL;
            }

            if (scan->nargs) {
                while (*str == ' ' || (*str >= 9 && *str <= 12)) {
                    str++;
                }
                if (*str != '(') {
                    return NULL;
                }
            }

            return scan;
        }
    }

    return NULL;
}

static Macro* ismacroname3(void) {
    Macro* scan;
    HashNameNode* name = tkidentifier;

    for (scan = macrohashtable[name->hashval]; scan; scan = scan->next) {
        if (scan->name == name) {
            if (scan->is_special) {
#if MWCCPSP // 3.0.1 only hides __cplusplus in C
                if (scan == &cpplM && !copts.cplusplus) {
                    return NULL;
                }
#else
#if MWCC_OLD
                if (scan == &vecM && !COPTS_X.altivec_model) {
#else
                if (scan == &vecM && !copts.altivec_model) {
#endif
                    return NULL;
                }
                if (scan == &stdcM && copts.cplusplus) {
                    return NULL;
                }
                if (scan == &cpplM && !copts.cplusplus) {
                    return NULL;
                }
#endif
            }
            break;
        }
    }

    return scan;
}

static Macro* ismacroname4(HashNameNode* name) {
    Macro* scan;

    for (scan = macrohashtable[name->hashval]; scan; scan = scan->next) {
        if (scan->name == name) {
#if MWCCPSP
            // 3.0.1 has no AltiVec model and always defines __STDC__
            if (scan->is_special && scan == &cpplM && !copts.cplusplus) {
                scan = NULL;
            }
            break;
#else
            if (scan->is_special) {
#if MWCC_OLD
                if (scan == &vecM && !COPTS_X.altivec_model) {
#else
                if (scan == &vecM && !copts.altivec_model) {
#endif
                    return NULL;
                }
                if (scan == &stdcM && copts.cplusplus) {
                    return NULL;
                }
                if (scan == &cpplM && !copts.cplusplus) {
                    return NULL;
                }
            }
            break;
#endif
        }
    }

    return scan;
}

void foundnl(void) {
    if (!tokenstacklevel) {
        if (preprocessing_only) {
            CPrep_PreprocessDumpNewLine();
        }
        linenumber++;
        lines++;
        if (filesp <= 0) {
            lineoffset = pos - filestack[0]->textbuffer;
        }
    }
}

void newline(void) {
    foundnl();
    nlflag = TRUE;
    at_linestart = TRUE;
    spaceskip = TRUE;
    if ((UInt32)COS_GetTicks() > linetick) {
        if (CWDisplayLines(cparamblkptr->context, lines) != cwNoErr) {
            CError_UserBreak();
        }
        linetick = COS_GetTicks() + 5;
    }
}

static void gotonexttoken(void) {
    char* save_pos;
    Macro* macro;
    char c;

loop:
    switch ((c = prepskipnextchar())) {
        case 0:
            if (tokenstacklevel) {
                poptokenseq();
                goto loop;
            }
            if (tokenstacklevel > 0 || pos >= prep_file_end) {
                if (filesp > 0) {
                    popfile();
                    goto loop;
                }
                return;
            }
            pos = nextcharpos;
            goto loop;
        case 13:
            newline();
            pos = nextcharpos;
            goto loop;
    }

    if (macrocheck && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c == '_'))) {
        pos = ReadIdentifier(save_pos = pos);
        if ((macro = ismacroname())) {
            prepmacro(macro);
            goto loop;
        } else {
            pos = save_pos;
        }
    }
}

#if !MWCC_ARM
short notendofline(void) {
    char* save_pos;
    Macro* macro;
    char c;

loop:
    switch ((c = prepskipnextchar())) {
        case 0:
            if (tokenstacklevel) {
                poptokenseq();
                goto loop;
            }
        case 13:
            return FALSE;
    }

    if (macrocheck && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c == '_'))) {
        pos = ReadIdentifier(save_pos = pos);
        if ((macro = ismacroname())) {
            prepmacro(macro);
            goto loop;
        } else {
            pos = save_pos;
        }
    }

    return TRUE;
}
#endif

static void CPrep_MacroRedefError(char* name, Boolean* reported) {
    if (!*reported) {
        if (copts.gcc_extensions) {
#if !OLD_IS(OLD_233) // 2.3.3 (0x4415A0): silent under gcc_extensions
            CPrep_WarningName(ERR_MACRO_REDEFINED, name);
#endif
        } else if (copts.cpp_extensions) {
            if (copts.pedantic) {
                CPrep_WarningName(ERR_MACRO_REDEFINED, name);
            }
        } else {
            CPrep_ErrorName(ERR_MACRO_REDEFINED, name);
        }
        *reported = TRUE;
    }
}

static void goendofline(void) {
    if (notendofline()) {
        CPrep_Error(ERR_END_LINE_EXPECTED);
        skipendofline();
    }
}

#if MWCCPSP
static char* CPrep_CopyQuoted(char* p, signed char quote);
#endif
#if MWCCPSP

#undef CError_B145_SHIFT
#define CError_B145_SHIFT -10 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
static void CPrep_Define(void) {
    Macro* existing_macro;
    Macro* macro;
    HashNameNode* name;
    HashNameNode** names;
    short t;
    short i;
    short argCount;
    char* token_start;
    char* save_pos;
    Boolean hasVarArgs;
    Boolean isPrecedingTokenAnArg;
    Boolean tokenPasteFlag;
    Boolean error_flag;
    HashNameNode* myNameList[128];

    nlflag = macrocheck = FALSE;
    t = lexidentifier();
    if (nlflag) {
        CPrep_Error(ERR_UNEXPECTED_END_LINE);
        skipendofline();
    }
    if (t != TK_IDENTIFIER) {
        CPrep_Error(ERR_IDENTIFIER_EXPECTED);
        skipendofline();
        return;
    }

    existing_macro = ismacroname3();
    name = tkidentifier;
    error_flag = FALSE;
    hasVarArgs = FALSE;
    if (prepcurchar() == '(') {
        argCount = 1;
#if MWCCPSP
        skipcurchar('(');
#else
        pos = nextcharpos;
#endif
        if (existing_macro) {
            names = existing_macro->names;
        } else {
            names = NULL;
        }

        do {
            t = lexidentifier();
            if (t != TK_IDENTIFIER) {
                break;
            }

            if (nlflag) {
                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                return;
            }

            if (!strcmp(tkidentifier->name, "__VA_ARGS__")) {
                CPrep_ErrorName(ERR_ILLEGAL_MACRO_ARGUMENT_NAME, tkidentifier->name);
                return;
            }

            for (i = 1; i < argCount; i++) {
                if (!strcmp(tkidentifier->name, myNameList[i - 1]->name)) {
                    CPrep_ErrorName(ERR_ILLEGAL_MACRO_ARGUMENT_NAME, tkidentifier->name);
                    return;
                }
            }

            myNameList[argCount - 1] = tkidentifier;

            if (existing_macro) {
                if ((existing_macro->nargs & 0x7FFF) < argCount) {
                    CPrep_MacroRedefError(name->name, &error_flag);
                }
                if (names[argCount - 1] != tkidentifier && !copts.cpp_extensions) {
                    CPrep_MacroRedefError(name->name, &error_flag);
                }
            }

            if (argCount >= 128) {
                CError_Error(ERR_TOO_MANY_MACRO_ARGUMENTS);
            } else {
                argCount++;
            }

            t = plex();
            if (nlflag) {
                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                return;
            }
        } while (t == ',');

        if (nlflag) {
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
            return;
        }

        if (t == TK_ELLIPSIS) {
            hasVarArgs = TRUE;
#if MWCCPSP
            myNameList[argCount - 1] = GetHashNameNodeExport("__VA_ARGS__");
#else
            myNameList[argCount - 1] = GetHashNameNode("__VA_ARGS__");
#endif
            if (argCount >= 128) {
                CError_Error(ERR_TOO_MANY_MACRO_ARGUMENTS);
            } else {
                argCount++;
            }

            t = plex();
            if (nlflag) {
                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                return;
            }
        }

        if (t != ')') {
            CPrep_Error(ERR_ILLEGAL_ARGUMENT_LIST);
            skipendofline();
            return;
        }

        macro = galloc(sizeof(Macro) + sizeof(HashNameNode*) * (argCount - 2));
    } else {
        macro = galloc(sizeof(Macro) - sizeof(HashNameNode*));
        argCount = 0;
    }

    if (existing_macro && (existing_macro->nargs & 0x7FFF) != argCount) {
        CPrep_MacroRedefError(name->name, &error_flag);
    }

    macro->name = name;
    macro->nargs = hasVarArgs ? (argCount | 0x8000) : argCount;
    macro->is_special = FALSE;
    macro->isExpanding = FALSE;

    for (i = 1; i < argCount; i++) {
        macro->names[i - 1] = myNameList[i - 1];
    }

    mlist.size = 0;
    if (notendofline()) {
        while (1) {
            tokenPasteFlag = FALSE;
innerLoop:
            isPrecedingTokenAnArg = FALSE;
            token_start = pos;
            spaceskip = FALSE;
            t = prepnextchar();

            switch (t) {
                case 0:
                    CPrep_Error(ERR_UNEXPECTED_END_FILE);
                    break;

                case '"':
                case '\'':
#if MWCCPSP
                    pos = CPrep_CopyQuoted(pos, t);
#else
                    CPrep_MatchChar(t, TRUE);
                    AppendGListData(&mlist, token_start, pos - token_start);
#endif
                    break;

                case '#':
                    save_pos = pos;
                    if (prepnextchar() == '#') {
                        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
                    }
                    pos = save_pos;

                    if (notendofline()) {
                        t = prepnextchar();
                        if ((t >= 'a' && t <= 'z') || (t >= 'A' && t <= 'Z') || t == '_') {
                            pos = ReadIdentifier(pos - 1);
                            for (i = 1; i < argCount; i++) {
                                if (tkidentifier == macro->names[i - 1]) {
                                    break;
                                }
                            }

                            if (i < argCount) {
                                AppendGListByte(&mlist, TK_MACRO_ARG_HASH);
                                AppendGListByte(&mlist, i);
                                break;
                            }
                        }
                    }

#if MWCCPSP
                    // 3.0.1: a lone # is only an error in a function-like macro
                    if (argCount > 0 && copts.ANSIstrict) {
#else
                    if (copts.ANSIstrict) {
#endif
                        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
                    }
                    AppendGListByte(&mlist, '#');
                    pos = save_pos;
                    break;

                default:
                    if ((t >= 'a' && t <= 'z') || (t >= 'A' && t <= 'Z') || t == '_') {
                        pos = ReadIdentifier(pos - 1);
                        for (i = 1; i < argCount; i++) {
                            if (tkidentifier == macro->names[i - 1]) {
                                break;
                            }
                        }

                        if (i < argCount) {
                            AppendGListByte(
                                &mlist, tokenPasteFlag ? TK_MACRO_ARG_PASTED : TK_MACRO_ARG_EXPANDED
                            );
                            AppendGListByte(&mlist, i);
                            isPrecedingTokenAnArg = TRUE;
                        } else {
                            AppendGListName(&mlist, tkidentifier->name);
                        }
                    } else {
                        AppendGListByte(&mlist, t);
                    }
            }

            if (!notendofline()) {
                break;
            }

            save_pos = pos;
            if (prepnextchar() == '#' && prepnextchar() == '#') {
                if (!notendofline()) {
                    CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
                }
                if (isPrecedingTokenAnArg) {
                    (*mlist.data)[mlist.size - 2] = TK_MACRO_ARG_PASTED;
                }
                tokenPasteFlag = TRUE;
                goto innerLoop;
            }
            pos = save_pos;

            if (spaceskip) {
                AppendGListByte(&mlist, ' ');
            }
        }
    }

    macrocheck = TRUE;

    if (mlist.size > 0) {
        SInt32 length;

        AppendGListByte(&mlist, 0);
        length = mlist.size;
#if V301_SINCE(219)
        if (length > 0x100000) {
#else
        if (length > 0x20000) {
#endif
            CPrep_Error(ERR_MACROS_TOO_COMPLEX);
            return;
        }

        if (existing_macro &&
            (!existing_macro->text || memcmp(*mlist.data, existing_macro->text, length))) {
            CPrep_MacroRedefError(name->name, &error_flag);
        }

        macro->text = galloc(mlist.size);
        memcpy(macro->text, *mlist.data, mlist.size);
    } else {
        macro->text = NULL;
        if (existing_macro && existing_macro->text) {
            CPrep_MacroRedefError(name->name, &error_flag);
        }
    }

    if (!existing_macro || error_flag) {
        macro->next = macrohashtable[macro->name->hashval];
        macrohashtable[macro->name->hashval] = macro;

        if (cparamblkptr->browseoptions.recordMacros && prep_file->recordbrowseinfo) {
            CBrowse_NewMacro(macro, prep_file, gDirectiveStart, pos - prep_file_start + 1);
        }

        if (error_flag) {
            macro = macrohashtable[macro->name->hashval];
            while (1) {
                if (macro->next == existing_macro) {
                    macro->next = macro->next->next;
                    break;
                }
#if MWCCPSP
                CError_ASSERT(3746, macro = macro->next);
#else
                CError_ASSERT(2858, macro = macro->next);
#endif
            }
        }
    }
}
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

static void prepundefine(void) {
    short t;
    Macro* macro;
    Macro** scan;
    HashNameNode* name;

    nlflag = FALSE;
    t = lexidentifier();
    if (nlflag) {
        CPrep_Error(ERR_UNEXPECTED_END_LINE);
        skipendofline();
        return;
    }
    if (t != TK_IDENTIFIER) {
        CPrep_Error(ERR_IDENTIFIER_EXPECTED);
        skipendofline();
        return;
    }

    name = tkidentifier;
    for (scan = &macrohashtable[name->hashval], macro = *scan; macro;
         scan = &macro->next, macro = *scan) {
        if (macro->name == name) {
            *scan = macro->next;
            macrocheck = TRUE;
            return;
        }
    }
    goendofline();
}

static Boolean CPrep_CheckTarget(void) {
    Boolean result;

    if (!notendofline()) {
        CError_Error(ERR_UNEXPECTED_END_LINE);
        return FALSE;
    }

    if (plex() != '(') {
        CError_Error(ERR_LPAREN_EXPECTED);
        return FALSE;
    }

    if (!notendofline()) {
        CError_Error(ERR_UNEXPECTED_END_LINE);
        return FALSE;
    }

    if (plex() != TK_STRING) {
        CError_Error(ERR_UNEXPECTED_TOKEN);
        return FALSE;
    }

    result = strcmp(cparams.idetargetname, tkstring) == 0;

    if (!notendofline()) {
        CError_Error(ERR_UNEXPECTED_END_LINE);
        return FALSE;
    }

    if (plex() != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return FALSE;
    }

    return result;
}

#if MWCC_OLD_LATE
static char* CPrep_GetQuotedEnvVar(char* buffer) {
    int len = 0;
    char* value;
    char c;
#endif
#if !MWCC_OLD
    static char* CPrep_GetQuotedEnvVar(char* buffer) {
        int len = 0;
        char* value;
        char c;
#endif

#if !MWCC_OLD
        if (!notendofline()) {
            CError_Error(ERR_UNEXPECTED_END_LINE);
            return NULL;
        }
        if (plex() != '(') {
            CError_Error(ERR_LPAREN_EXPECTED);
            return NULL;
        }
        if (!notendofline()) {
            CError_Error(ERR_UNEXPECTED_END_LINE);
            return NULL;
        }
        if (lexidentifier() != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return NULL;
        }

        value = getenv(tkidentifier->name);
        *buffer++ = '"';
        if (value) {
            while (len < 512 && (c = *value)) {
                len++;
                *buffer++ = *value++;
                if (c == '\\') {
                    *buffer++ = '\\';
                    len++;
                }
            }
        }
        *buffer = '"';
        buffer[1] = 0;

        if (!notendofline()) {
            CError_Error(ERR_UNEXPECTED_END_LINE);
            return NULL;
        }
        if (plex() != ')') {
            CError_Error(ERR_RPAREN_EXPECTED);
            return NULL;
        }
        return buffer + 1;
    }

#endif
#if MWCCPSP
    // 3.0.1: __option() gives the option's value
    static SInt32 CPrep_CheckOption(void) {
        CompilerOption* option;
        SInt32 offset;
        SInt32 result;

        if (!notendofline()) {
            CError_Error(ERR_UNEXPECTED_END_LINE);
            return 0;
        }

        if (plex() != '(') {
            CError_Error(ERR_LPAREN_EXPECTED);
            return 0;
        }

        if (!notendofline()) {
            CError_Error(ERR_UNEXPECTED_END_LINE);
            return 0;
        }

        if (lexidentifier() != TK_IDENTIFIER) {
            CError_Error(ERR_IDENTIFIER_EXPECTED);
            return 0;
        }

        if (!strcmp(tkidentifier->name, "structalignment")) {
            result = copts.structalignment;
        } else if (!strcmp(tkidentifier->name, "precompile")) {
            result = cparamblkptr->precompile == 1;
        } else if (!strcmp(tkidentifier->name, "preprocess")) {
            result = cparamblkptr->preprocess;
        } else {
            for (option = compileroptions; option->name; option++) {
                if (!strcmp(tkidentifier->name, option->name)) {
                    offset = option->bits & OPT_OFFSET_MASK;
                    result = ((signed char*)&copts)[offset];
                    if (offset == OPT_OFFSET(booltruefalse) && !copts.cplusplus) {
                        result = 0;
                    }
                    goto gotResult;
                }
            }
            result = 0;
        }

gotResult:
        if (!notendofline()) {
            CError_Error(ERR_UNEXPECTED_END_LINE);
            return 0;
        }

        if (plex() != ')') {
            CError_Error(ERR_RPAREN_EXPECTED);
            return 0;
        }

        return result;
    }
#else
#if MWCC_OLD_LATE
if (!notendofline()) {
    CError_Error(ERR_UNEXPECTED_END_LINE);
    return NULL;
}
if (plex() != '(') {
    CError_Error(ERR_LPAREN_EXPECTED);
    return NULL;
}
if (!notendofline()) {
    CError_Error(ERR_UNEXPECTED_END_LINE);
    return NULL;
}
if (lexidentifier() != TK_IDENTIFIER) {
    CError_Error(ERR_IDENTIFIER_EXPECTED);
    return NULL;
}

value = getenv(tkidentifier->name);
*buffer++ = '"';
if (value) {
    while (len < 512 && (c = *value)) {
        len++;
        *buffer++ = *value++;
        if (c == '\\') {
            *buffer++ = '\\';
            len++;
        }
    }
}
*buffer = '"';
buffer[1] = 0;

if (!notendofline()) {
    CError_Error(ERR_UNEXPECTED_END_LINE);
    return NULL;
}
if (plex() != ')') {
    CError_Error(ERR_RPAREN_EXPECTED);
    return NULL;
}
return buffer + 1;
}

// b52 (0x43F2E0): the option's value as a signed byte, not a Boolean
static SInt32 CPrep_CheckOption(void) {
#else
static Boolean CPrep_CheckOption(void) {
#endif
    CompilerOption* option;
    SInt32 offset;
#if MWCC_OLD_LATE
    SInt32 result;
#else
    Boolean result;
#endif

    if (!notendofline()) {
        CError_Error(ERR_UNEXPECTED_END_LINE);
        return FALSE;
    }

    if (plex() != '(') {
        CError_Error(ERR_LPAREN_EXPECTED);
        return FALSE;
    }

    if (!notendofline()) {
        CError_Error(ERR_UNEXPECTED_END_LINE);
        return FALSE;
    }

    if (lexidentifier() != TK_IDENTIFIER) {
        CError_Error(ERR_IDENTIFIER_EXPECTED);
        return FALSE;
    }

#if MWCC_OLD_LATE
    // b52 has none of the PowerPC names; structalignment comes first (0x43F340)
    if (!strcmp(tkidentifier->name, "structalignment")) {
        result = copts.structalignment;
#else
    if (!strcmp(tkidentifier->name, "scheduling")) {
#endif
#if MWCC_OLD
#if !MWCC_OLD_LATE
        result = COPTS_X.schedule_factor != 0;
#endif
#else
        result = copts.schedule_factor != 0;
#endif
#if !MWCC_OLD_LATE
    } else if (!strcmp(tkidentifier->name, "floatingpoint")) {
#endif
#if MWCC_OLD
#if !MWCC_OLD_LATE
        result = COPTS_X.use_fp;
#endif
#else
        result = copts.use_fp;
#endif
#if !MWCC_OLD_LATE
    } else if (!strcmp(tkidentifier->name, "sfp_emulation")) {
#endif
#if MWCC_OLD
#if !MWCC_OLD_LATE
        result = COPTS_X.soft_float;
#endif
#else
        result = copts.soft_float;
#endif
    } else if (!strcmp(tkidentifier->name, "precompile")) {
        result = cparamblkptr->precompile == 1;
    } else if (!strcmp(tkidentifier->name, "preprocess")) {
        result = cparamblkptr->preprocess;
    } else {
        for (option = compileroptions; option->name; option++) {
            if (!strcmp(tkidentifier->name, option->name)) {
                offset = option->bits & OPT_OFFSET_MASK;
#if MWCC_OLD_LATE
                result = ((SInt8*)&copts)[offset];
#else
                result = ((UInt8*)&copts)[offset];
#endif
                if (offset == OPT_OFFSET(booltruefalse) && !copts.cplusplus) {
                    result = FALSE;
                }
                goto gotResult;
            }
        }
        result = FALSE;
    }

gotResult:
    if (!notendofline()) {
        CError_Error(ERR_UNEXPECTED_END_LINE);
        return FALSE;
    }

    if (plex() != ')') {
        CError_Error(ERR_RPAREN_EXPECTED);
        return FALSE;
    }

    return result;
}
#endif

    static char* CPrep_XpandDefinedCheck(char* str) {
        while (*str == ' ' || (*str >= 9 && *str <= 12)) {
            str++;
        }

        if (*str == '(') {
            str++;
            while (*str == ' ' || (*str >= 9 && *str <= 12)) {
                str++;
            }
        }

        if ((*str >= 'a' && *str <= 'z') || (*str >= 'A' && *str <= 'Z') || *str == '_') {
            return ReadIdentifier(str);
        }

        return NULL;
    }

    static void poptokenseqInline(void) {
        Macro* macro;

        if (!--tokenstacklevel && dofreeaheap) {
            freeaheap();
        }

        pos = tokenstack[tokenstacklevel].pos;
        macrostart = tokenstack[tokenstacklevel].macrostart;
        if ((macro = tokenstack[tokenstacklevel].macro)) {
            macro->isExpanding = FALSE;
        }
        macrocheck = tokenstack[tokenstacklevel].macrocheck;
        spaceskip = TRUE;
    }
#if MWCCPSP

#endif
#if MWCCPSP
    // 3.0.1 (0x441CB0): copy a character or string literal, from just after the
    // opening quote, into mlist (trigraphs decoded, continued lines joined);
    // returns the position after the closing quote
    static char* CPrep_CopyQuoted(char* p, signed char quote) {
        char* start;
        char c;

        AppendGListByte(&mlist, quote);
        start = p;
        for (;;) {
            if (!(c = *p++)) {
unterminated:
                if (quote == '"') {
                    CPrep_Error(ERR_ILLEGAL_STRING_CONSTANT);
                } else if (quote == '\'') {
                    CPrep_Error(ERR_ILLEGAL_CHARACTER_CONSTANT);
                } else {
                    CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
                }
                return p - 1;
            }
            if (c == CR) {
                if (copts.multibyteaware && COS_IsMultiByte(start, p - 1)) {
                    AppendGListByte(&mlist, CR);
                    continue;
                }
                foundnl();
                if (*p == LF) {
                    p++;
                }
                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                goto close;
            }
            if (c == '?' && *p == '?' && copts.trigraphs) {
                switch (p[1]) {
                    case '=':
                        p += 2;
                        AppendGListByte(&mlist, '#');
                        continue;
                    case '\'':
                        p += 2;
                        AppendGListByte(&mlist, '^');
                        continue;
                    case '(':
                        p += 2;
                        AppendGListByte(&mlist, '[');
                        continue;
                    case ')':
                        p += 2;
                        AppendGListByte(&mlist, ']');
                        continue;
                    case '!':
                        p += 2;
                        AppendGListByte(&mlist, '|');
                        continue;
                    case '<':
                        p += 2;
                        AppendGListByte(&mlist, '{');
                        continue;
                    case '>':
                        p += 2;
                        AppendGListByte(&mlist, '}');
                        continue;
                    case '-':
                        p += 2;
                        AppendGListByte(&mlist, '~');
                        continue;
                    case '/':
                        p += 2;
                        goto backslash;
                    default:
                        AppendGListByte(&mlist, c);
                        continue;
                }
            }
            if (c == '\\') {
                if (copts.multibyteaware && COS_IsMultiByte(start, p - 1)) {
                    goto plain;
                }
backslash:
                if (*p == CR) {
                    foundnl();
                    p++;
                    if (*p == LF) {
                        p++;
                    }
                    continue;
                }
                AppendGListByte(&mlist, '\\');
                if (!*p) {
                    goto unterminated;
                }
                AppendGListByte(&mlist, *(p++));
                continue;
            }
plain:
            if (c == quote) {
close:
                AppendGListByte(&mlist, quote);
                return p;
            }
            AppendGListByte(&mlist, c);
        }
    }
#endif

    static char* XpandString(Macro * macro, char* text) {
        short character;
        short initialDepth;
        char* token;
        char* quotedText;
        char* remainingText;
        Macro* expansion;
        SInt32 length;
        char* next;
        char* savedText;
        int split;
        SInt32 size;

        pushtokenseq(macro);
        macrostart = macropos = text;
        initialDepth = tokenstacklevel;
        pos = text;
        mlist.size = 0;

        goto checkDepth;
        for (;;) {
            switch ((char)*pos) {
                case 0:
                    break;

                case TK_MACRO_NOEXPAND:
                    AppendGListByte(&mlist, TK_MACRO_NOEXPAND);
                    pos++;
                    pos = ReadIdentifier((token = pos));
                    if (cprep_incondexpr != 0) {
                        if (!strcmp(tkidentifier->name, "defined")) {
                            next = CPrep_XpandDefinedCheck(pos);
                            if (next != NULL) {
                                pos = next;
                            }
                        }
                    }
                    AppendGListData(&mlist, token, pos - token);
                    continue;

                case '"':
                case '\'':
#if MWCCPSP
                    pos = CPrep_CopyQuoted(pos + 1, *pos);
#else
                quotedText = pos++;
                CPrep_MatchChar(*quotedText, FALSE);
                AppendGListData(&mlist, quotedText, pos - quotedText);
#endif
                    continue;

                case 'A':
                case 'B':
                case 'C':
                case 'D':
                case 'E':
                case 'F':
                case 'G':
                case 'H':
                case 'I':
                case 'J':
                case 'K':
                case 'L':
                case 'M':
                case 'N':
                case 'O':
                case 'P':
                case 'Q':
                case 'R':
                case 'S':
                case 'T':
                case 'U':
                case 'V':
                case 'W':
                case 'X':
                case 'Y':
                case 'Z':
                case '_':
                case 'a':
                case 'b':
                case 'c':
                case 'd':
                case 'e':
                case 'f':
                case 'g':
                case 'h':
                case 'i':
                case 'j':
                case 'k':
                case 'l':
                case 'm':
                case 'n':
                case 'o':
                case 'p':
                case 'q':
                case 'r':
                case 's':
                case 't':
                case 'u':
                case 'v':
                case 'w':
                case 'x':
                case 'y':
                case 'z':
                    pos = ReadIdentifier((token = pos));
                    waslockedmacro = FALSE;
                    if (cprep_incondexpr != 0) {
                        if (!strcmp(tkidentifier->name, "defined")) {
                            next = CPrep_XpandDefinedCheck(pos);
                            if (next != NULL) {
                                pos = next;
                                AppendGListData(&mlist, token, next - token);
                                continue;
                            }
                        }
                    }
                    if (macro != NULL) {
                        expansion = ismacroname2(pos);
                    } else {
                        expansion = ismacroname5(pos);
                    }
                    if (expansion != NULL) {
                        AppendGListByte(&mlist, TK_MACRO_BOUNDARY);
                        length = mlist.size;
#if MWCCPSP
                        if (length > CPREP_MACRO_LIMIT) {
#else
                    if (length > 0x20000) {
#endif
                            macropos = pos;
                            CPrep_Error(ERR_MACROS_TOO_COMPLEX);
                            return "";
                        }
                        savedText = aalloc(length);
                        memcpy(savedText, *mlist.data, length);
                        token = XpandMacro(expansion);
                        if (tokenstacklevel == initialDepth) {
                            split = strlen(token) - 1;
                            for (; split > 0; split--) {
                                switch ((char)token[split]) {
                                    case ' ':
                                    case '"':
                                    case '\'':
                                    case ';':
                                        break;
                                    default:
                                        continue;
                                }
                                break;
                            }
                            if (split > 0) {
                                mlist.size = 0;
                                AppendGListName(&mlist, &token[split + 1]);
                                AppendGListID(&mlist, pos);
                                pos = aalloc(mlist.size);
                                memcpy(pos, *mlist.data, mlist.size);
                                mlist.size = 0;
                                AppendGListData(&mlist, savedText, length);
                                AppendGListData(&mlist, token, split + 1);
                            } else {
                                mlist.size = 0;
                                AppendGListName(&mlist, token);
                                AppendGListID(&mlist, pos);
                                remainingText = aalloc(mlist.size);
                                memcpy(remainingText, *mlist.data, mlist.size);
                                mlist.size = 0;
                                pos = remainingText;
                                AppendGListData(&mlist, savedText, length);
                            }
                            goto checkDepth;
                        } else {
                            mlist.size = 0;
                            AppendGListData(&mlist, savedText, length);
                            AppendGListID(&mlist, token);
                            if (tokenstacklevel < initialDepth) {
                                goto allocateResult;
                            }
                            mlist.size--;
                            continue;
                        }
                    } else {
                        if (waslockedmacro != 0) {
                            AppendGListByte(&mlist, TK_MACRO_NOEXPAND);
                        }
                        AppendGListData(&mlist, token, pos - token);
                    }
                    continue;

                case '0':
                case '1':
                case '2':
                case '3':
                case '4':
                case '5':
                case '6':
                case '7':
                case '8':
                case '9':
                    AppendGListByte(&mlist, *pos++);
                    for (;;) {
                        character = (char)*pos;
                        if ((character >= 'a' && character <= 'z') ||
                            (character >= 'A' && character <= 'Z') ||
                            character == '_' ||
                            (character >= '0' && character <= '9')) {
                            AppendGListByte(&mlist, character);
                            pos++;
                        } else {
                            break;
                        }
                    }
                    continue;

                default:
                    AppendGListByte(&mlist, *pos++);
                    continue;
            }
            if (tokenstacklevel >= initialDepth) {
                poptokenseqInline();
            }
checkDepth:
            if (tokenstacklevel >= initialDepth) {
                continue;
            }
            break;
        }

        AppendGListByte(&mlist, 0);
allocateResult:
        size = mlist.size;
#if MWCCPSP
        if (size > CPREP_MACRO_LIMIT) {
#else
    if (size > 0x20000) {
#endif
            CPrep_Error(ERR_MACROS_TOO_COMPLEX);
            return "";
        }
        savedText = aalloc(size);
        memcpy(savedText, *mlist.data, size);
        return savedText;
    }

    char* CPrep_GetFileName(char* buffer, Boolean mainFile, Boolean quoted) {
        Str255 filename;
        int size;
        char* dst;
        int i;

#if MWCCPSP
        COS_FileGetPascalName(&filestack[mainFile ? 0 : filesp]->textfile, filename);
#else
    COS_FileGetFSSpecInfo(&filestack[mainFile ? 0 : filesp]->textfile, NULL, NULL, filename);
#endif

        size = filename[0];
        if (!buffer) {
            buffer = galloc(size + 3);
        }

        dst = buffer;

        if (quoted) {
            *(dst++) = '"';
        }

        i = 0;
        while (i < size) {
            i++;
            *(dst++) = filename[i];
        }

        if (quoted) {
            *(dst++) = '"';
        }

        *dst = 0;

        return buffer;
    }

    static inline char* CTool_PtoCstr(StringPtr str) {
        StringPtr start = str;
        int n;
        for (n = str[0]; n > 0; n--) {
            *str = str[1];
            str++;
        }
        *str = 0;
        return (char*)start;
    }

#if !MWCC_OLD_011126_LINE // 011126 has none (XpandSpecialMacro)
    static void CPrep_GetQuotedFileName(char* buffer) {
#if MWCCPS2
        char filename[260]; // b210: MAX_PATH, the name read as a C string
#else
        char filename[256];
#endif
        char* src;
        int len;

#if OLD_IS(OLD_233)
        if (COPTS_T.fullpath_file) {
#else
        if (copts.fullpath_file) {
#endif
            COS_FileGetPathName(filename, &filestack[filesp]->textfile, NULL);
        } else {
#if MWCCPS2
            COS_FileGetFSSpecInfo(
                &filestack[filesp]->textfile, NULL, 0, filename, sizeof(filename)
            );
#elif MWCCPSP
            COS_FileGetPascalName(&filestack[filesp]->textfile, filename);
#else
        COS_FileGetFSSpecInfo(&filestack[filesp]->textfile, NULL, NULL, (StringPtr)filename);
#endif
#if !MWCCPS2
            CTool_PtoCstr((StringPtr)filename);
#endif
        }

        src = filename;
        *buffer++ = '"';
        for (len = 1; *src && len < 250; len++) {
            if (*src == '\\' || *src == '"') {
                *buffer++ = '\\';
                len++;
            }
            *buffer++ = *src++;
        }
        *buffer = '"';
        buffer[1] = 0;
    }
#endif

#if MWCC_OLD_LATE
    static char cprep_mwerks_version[16]; // 3.0.1's; b52 0x5844B4

#endif
#if MWCCPSP
    static char cprep_mwerks_version[16]; // 0x5E8DD0
#endif
#if MWCCPSP

#endif
    static char* XpandSpecialMacro(Macro * macro) {
#if MWCCPSP
        char buf[256];
#else
#if MWCC_OLD_LATE
    char buf[256];
#else
    char buf[512];
#endif
#endif
        char smallbuf[32];
        char* strptr;
        struct tm* tm;

        if (macro == &optiM) {
#if MWCCPSP
            // 3.0.1: the option's value, not just whether it is set
            sprintf(buf, "%ld", CPrep_CheckOption());
            goto do_string;
#else
#if MWCC_OLD_LATE
        // 3.0.1: the option's value, not just whether it is set
        sprintf(buf, "%ld", CPrep_CheckOption());
        goto do_string;
#else
        return CPrep_CheckOption() ? "1" : "0";
#endif
#endif
        } else if (macro == &trgtM) {
            return CPrep_CheckTarget() ? "1" : "0";
        } else if (macro == &lineM) {
            sprintf(buf, "%ld", linenumber);
do_string:
            strptr = aalloc(strlen(buf) + 1);
            strcpy(strptr, buf);
            return strptr;
        } else if (macro == &fileM) {
#if MWCC_OLD_011126_LINE
            // 011126 (0x43E6E0): the plain quoted name (CPrep_GetFileName
            // 0x43E650), no fullpath_file, no escapes
            CPrep_GetFileName(buf, FALSE, TRUE);
#else
        CPrep_GetQuotedFileName(buf);
#endif
            goto do_string;
        } else if (macro == &dateM) {
            tm = localtime(&now_time);
            strftime(buf, 64, "\"%b ", tm);
            strftime(smallbuf, 32, "%d", tm);
            if (smallbuf[0] == '0') {
                smallbuf[0] = ' ';
            }
            strcat(buf, smallbuf);
            strftime(smallbuf, 32, " %Y\"", tm);
            strcat(buf, smallbuf);
            goto do_string;
        } else if (macro == &timeM) {
            strftime(buf, 64, "\"%H:%M:%S\"", localtime(&now_time));
            goto do_string;
        } else if (macro == &stdcM) {
            return "1";
        } else if (macro == &casmM || macro == &MWRSM) {
#if MWCCPSP
#if MWCCPS2
            sprintf(cprep_mwerks_version, "0x%lx", 0x3004L); // mwccps2 b210: __MWERKS__ is 0x3004
#else
            sprintf(cprep_mwerks_version, "0x%lx", 0x3014L); // 3.0.1: 0x3014
#endif
            return cprep_mwerks_version;
#else
#if MWCC_OLD_LATE
        sprintf(cprep_mwerks_version, "0x%lx", 0x3004L); // b52 0x43FCF5
        return cprep_mwerks_version;
#elif OLD_IS(OLD_233)
        return "0x2301"; // 2.3.3 0x442725
#else
        return "0x2407";
#endif
#endif
#if OLD_IS(OLD_233)
        } else if (macro == &mc68020M || macro == &mc68881M || macro == &a5M) {
            return "0";
        } else if (macro == &ieeedM || macro == &fourbyteintsM) {
            return "1";
        } else if (macro == &profM) {
            return copts.profile ? "1" : "0";
#endif
        } else if (macro == &cpplM) {
            return "199711L";
        } else if (macro == &dtsomM) {
            return copts.direct_to_som ? "1" : "0";
        } else if (macro == &ecppM) {
            return copts.ecplusplus ? "1" : "0";
#if MWCC_OLD_LATE
        } else if (macro == &ia64M) {
            return "0";
#endif
#if MWCCPSP
        } else if (macro == &ia64M) {
            return "0";
#endif
        } else if (macro == &stcvM) {
            return copts.c9x ? "199901L" : "199409L";
        } else if (macro == &stchM) {
            return "0";
#if MWCC_OLD_LATE
        } else if (macro == &envM) {
            CPrep_GetQuotedEnvVar(buf);
            goto do_string;
#endif
#if !MWCC_OLD
        } else if (macro == &envM) {
            CPrep_GetQuotedEnvVar(buf);
            goto do_string;
#endif
        } else {
            return CodeGen_ExpandSpecialMacro(macro);
        }
    }

#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -10 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
    static char* XpandMacro(Macro * macro) {
        char* text;
        Boolean variadicArgument;
        SInt16 argument;
        char** arguments;
        char** expandedArguments;
        SInt32 argumentCount;
        SInt32 parameterCount;
        Boolean variadic;
        UInt16 nargs;
        SInt16 argumentIndex;
        char* result;
        char* argumentText;
        SInt16 character;
        SInt32 length;
        char* tokenStart;
        SInt16 token;
        SInt16 depth;
        SInt16 firstToken;

        if (macro->is_special) {
            return XpandSpecialMacro(macro);
        }

        nargs = macro->nargs & 0x7fff;
        variadic = (macro->nargs & 0x8000) != 0;
        if (nargs != 0) {
            gotonexttoken();
#if MWCCPS2
            CError_ASSERT(4439, prepnextchar() == '(');
#else
        CError_ASSERT(3360, prepnextchar() == '(');
#endif

            if (nargs > 1) {
                variadicArgument = variadic && nargs == 2;
                parameterCount = (argumentCount = nargs) - 1;
                length = parameterCount * sizeof(char*);
                arguments = aalloc(length);
                expandedArguments = aalloc(length);
                argument = 1;
                for (; argument < argumentCount;) {
                    firstToken = TRUE;
                    depth = 0;
                    mlist.size = 0;
                    for (;;) {
                        spaceskip = FALSE;
                        for (;;) {
                            token = prepnextchar();
                            switch (token) {
                                case CR:
                                    foundnl();
                                    spaceskip = TRUE;
                                    continue;
                                case '\t':
                                case LF:
                                case '\v':
                                case '\f':
                                case ' ':
                                    spaceskip = TRUE;
                                    continue;
                                case 0:
                                    if (tokenstacklevel != 0) {
                                        poptokenseq();
                                        continue;
                                    }
                                    CPrep_Error(ERR_UNEXPECTED_END_FILE);
                                    goto argumentFinished;
                                case '"':
                                case '\'':
#if MWCCPSP
                                    pos = CPrep_CopyQuoted(pos, token);
#else
                                tokenStart = pos - 1;
                                CPrep_MatchChar(token, FALSE);
                                AppendGListData(&mlist, tokenStart, pos - tokenStart);
#endif
                                    goto tokenFinished;
                                case ')':
                                    depth--;
                                    if (depth < 0) {
                                        argument++;
                                        if (argument < argumentCount) {
                                            macropos = pos;
                                            CPrep_Error(ERR_COMMA_EXPECTED);
                                            return "";
                                        }
                                        goto argumentFinished;
                                    }
                                    break;
                                case ',':
                                    if (depth <= 0 && !variadicArgument) {
                                        argument++;
                                        if (variadic && argument == parameterCount) {
                                            variadicArgument = TRUE;
                                        } else if (argument >= argumentCount) {
                                            macropos = pos;
                                            CPrep_Error(ERR_RPAREN_EXPECTED);
                                            return "";
                                        }
                                        goto argumentFinished;
                                    }
                                    break;
                                case '(':
                                    depth++;
                                default:
                                    break;
                            }
                            if (spaceskip != 0 && !firstToken) {
                                AppendGListByte(&mlist, ' ');
                            }
                            AppendGListByte(&mlist, token);
                            firstToken = FALSE;
tokenFinished:
                            break;
                        }
                    }
argumentFinished:
                    expandedArguments[argument - 2] = arguments[argument - 2] = NULL;
                    if (mlist.size > 0) {
                        AppendGListByte(&mlist, 0);
                        length = mlist.size;
#if MWCCPSP
                        if (length <= CPREP_MACRO_LIMIT) {
#else
                    if (length <= 0x20000) {
#endif
                            arguments[argument - 2] = aalloc(length);
                            memcpy(arguments[argument - 2], *mlist.data, length);
                        } else {
                            CPrep_Error(ERR_MACROS_TOO_COMPLEX);
                        }
                    }
                }
            } else {
                gotonexttoken();
                if (prepnextchar() != ')') {
                    macropos = pos;
                    CPrep_Error(ERR_RPAREN_EXPECTED);
                }
            }
        }

        if ((text = macro->text) == NULL) {
            return "";
        }
        if (nargs <= 1 && !variadic) {
            return XpandString(macro, text);
        }

        mlist.size = 0;
        while ((token = *text++) != 0) {
            switch (token) {
                case '"':
                case '\'': {
#if MWCCPSP
                    text = CPrep_CopyQuoted(text, token);
#else
                result = text - 1;
                text = CPrep_MatchChar2(text, token, FALSE);
                AppendGListData(&mlist, result, text - result);
#endif
                    continue;
                }
                case TK_MACRO_ARG_PASTED:
                    if ((argumentText = arguments[*text++ - 1]) != NULL) {
                        for (;;) {
                            switch (*argumentText) {
                                case 0:
                                    break;
                                case TK_MACRO_NOEXPAND:
                                case TK_MACRO_BOUNDARY:
                                    argumentText++;
                                    continue;
                                default:
                                    AppendGListByte(&mlist, *argumentText++);
                                    continue;
                            }
                            break;
                        }
                    }
                    continue;
                case TK_MACRO_ARG_HASH:
#if MWCCPSP
                    // 3.0.1: tracks whether it is inside a literal; " is always
                    // escaped, \ only inside a literal, and \" inside a string
                    // stays \"
                    AppendGListByte(&mlist, '"');
                    if ((argumentText = arguments[*text++ - 1]) != NULL) {
                        char quote = 0;
                        while ((character = *argumentText++) != 0) {
                            switch (character) {
                                case TK_MACRO_NOEXPAND:
                                case TK_MACRO_BOUNDARY:
                                    break;
                                case '"':
                                    quote = (quote == '"') ? 0 : '"';
                                    AppendGListByte(&mlist, '\\');
                                    AppendGListByte(&mlist, '"');
                                    break;
                                case '\'':
                                    quote = (quote == '\'') ? 0 : '\'';
                                    AppendGListByte(&mlist, character);
                                    break;
                                case '\\':
                                    if (*argumentText == '"' && quote == '"') {
                                        AppendGListByte(&mlist, '\\');
                                        AppendGListByte(&mlist, '"');
                                        argumentText++;
                                        break;
                                    }
                                    if (quote) {
                                        AppendGListByte(&mlist, '\\');
                                    }
                                    AppendGListByte(&mlist, '\\');
                                    break;
                                default:
                                    AppendGListByte(&mlist, character);
                                    break;
                            }
                        }
                    }
                    AppendGListByte(&mlist, '"');
                    continue;
#else
                AppendGListByte(&mlist, '"');
                if ((argumentText = arguments[*text++ - 1]) != NULL) {
#if MWCC_OLD_LATE
                    char quote = 0;
#endif
                    while ((character = *argumentText++) != 0) {
                        switch (character) {
#if MWCC_OLD_LATE
                            case TK_MACRO_NOEXPAND:
                            case TK_MACRO_BOUNDARY:
                                break;
#endif
                            case '"':
#if MWCC_OLD_LATE
                                quote = (quote == '"') ? 0 : '"';
#endif
                                AppendGListByte(&mlist, '\\');
#if MWCC_OLD_LATE
                                AppendGListByte(&mlist, '"');
                                break;
#endif
                            case '\'':
#if MWCC_OLD_LATE
                                quote = (quote == '\'') ? 0 : '\'';
#endif
                                AppendGListByte(&mlist, character);
#if MWCC_OLD_LATE
                                break;
                            case '\\':
                                if (*argumentText == '"' && quote == '"') {
                                    AppendGListByte(&mlist, '\\');
                                    AppendGListByte(&mlist, '"');
                                    argumentText++;
                                    break;
                                }
                                if (quote) {
                                    AppendGListByte(&mlist, '\\');
                                }
                                AppendGListByte(&mlist, '\\');
                                break;
                            default:
                                AppendGListByte(&mlist, character);
                                break;
                        }
                    }
                }
                AppendGListByte(&mlist, '"');
                continue;
                AppendGListByte(&mlist, '"');
                if ((argumentText = arguments[*text++ - 1]) != NULL) {
                    while ((character = *argumentText++) != 0) {
                        switch (character) {
                            case '"':
                                AppendGListByte(&mlist, '\\');
                            case '\'':
                                AppendGListByte(&mlist, character);
#endif
                                while (*argumentText != 0 && *argumentText != character) {
                                    if (*argumentText == '"' || *argumentText == '\\') {
                                        AppendGListByte(&mlist, '\\');
                                    }
                                    AppendGListByte(&mlist, *argumentText++);
                                }
                                if (*argumentText == '"') {
                                    AppendGListByte(&mlist, '\\');
                                }
                                if (*argumentText != 0) {
                                    AppendGListByte(&mlist, *argumentText++);
                                }
                                break;
                            case TK_MACRO_NOEXPAND:
                            case TK_MACRO_BOUNDARY:
                                break;
                            default:
                                AppendGListByte(&mlist, character);
                                break;
                        }
                    }
                }
                AppendGListByte(&mlist, '"');
                continue;
#endif
                case TK_MACRO_ARG_EXPANDED: {
                    char* savedText;
                    SInt32 savedLength;
                    if ((argumentText = expandedArguments[argumentIndex = *text++ - 1]) == NULL) {
                        if (arguments[argumentIndex] == NULL) {
                            continue;
                        }
                        savedLength = mlist.size;
                        savedText = aalloc(savedLength);
                        memcpy(savedText, *mlist.data, savedLength);
                        expandedArguments[argumentIndex] =
                            XpandString(NULL, arguments[argumentIndex]);
                        argumentText = expandedArguments[argumentIndex];
                        mlist.size = 0;
                        AppendGListData(&mlist, savedText, savedLength);
                    }
                    while (*argumentText != 0) {
                        AppendGListByte(&mlist, *argumentText++);
                    }
                    if (argumentText[-1] == '>' && *text == '>') {
                        AppendGListByte(&mlist, ' ');
                    }
                    continue;
                }
                default:
                    AppendGListByte(&mlist, token);
            }
        }
        AppendGListByte(&mlist, 0);
        length = mlist.size;
#if MWCCPSP
        if (length > CPREP_MACRO_LIMIT) {
#else
    if (length > 0x20000) {
#endif
            CPrep_Error(ERR_MACROS_TOO_COMPLEX);
            return "";
        }
        result = aalloc(length);
        memcpy(result, *mlist.data, mlist.size);
        return XpandString(macro, result);
    }
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

    static void prepmacro(Macro * macro) {
        Boolean save_spaceskip;
        char* result;

        dofreeaheap = macrocheck = FALSE;
        save_spaceskip = spaceskip;
        result = XpandMacro(macro);
        macrocheck = TRUE;
        pushtokenseq(NULL);
        macrostart = pos = macropos = result;
        dofreeaheap = TRUE;
        macrocheck = FALSE;
        spaceskip = save_spaceskip;
    }

    Boolean macrotest(void) {
        Macro* macro;

#if MWCCPSP
        if ((macro = ismacroname()) != NULL) {
#else
    if ((macro = ismacroname())) {
#endif
            prepmacro(macro);
            return TRUE;
#if !MWCCPSP
        } else {
            return FALSE;
#endif
        }
#if MWCCPSP
        return FALSE;
#endif
    }
#if MWCCPSP

#endif

    short CPrep_PragmaLex(Boolean no_err) {
        if (notendofline()) {
            return plex();
        }
        if (!no_err) {
            CPrep_Error(ERR_END_LINE_EXPECTED);
        }
        return 0;
    }

#if MWCC_ARM && MWCCPSP_NATIVE
    // a pragma with no option and no handler (ushort_wchar_t, uchar_bool) pushes id -1: b137 writes
    // the byte before copts there (the last of ptmstruct, which C never reads); the native, this one
    static UInt8 cprep_beforecopts;
#define COPTS_BYTE(id) (*((id) < 0 ? &cprep_beforecopts : &((UInt8*)&copts)[(UInt32)(id)]))
#endif

    void CPrep_PushOption(SInt32 id, char value) {
        struct COptPush* opt;
        struct COptPush* newopt;

        opt = coptpush;
        do {
            if (!opt || (opt->pushed && opt->id == id)) {
                newopt = galloc(sizeof(struct COptPush));
                newopt->next = coptpush;
                coptpush = opt = newopt;
                break;
            }
            if (!opt->pushed) {
                break;
            }
            opt = opt->next;
        } while (1);

#if MWCC_ARM && MWCCPSP_NATIVE
        opt->value = COPTS_BYTE(id);
#elif MWCCPSP
    opt->value = ((UInt8*)&copts)[(UInt32)id];
#else
    opt->value = ((UInt8*)&copts)[id];
#endif
        opt->id = id;
        opt->pushed = TRUE;
#if MWCC_ARM && MWCCPSP_NATIVE
        COPTS_BYTE(id) = value;
#elif MWCCPSP
    ((UInt8*)&copts)[(UInt32)id] = value;
#else
    ((UInt8*)&copts)[id] = value;
#endif
    }

    void CPrep_PopOption(SInt32 id) {
        struct COptPush* opt;

        for (opt = coptpush; opt; opt = opt->next) {
            if (opt->pushed && opt->id == id) {
#if MWCC_ARM && MWCCPSP_NATIVE
                COPTS_BYTE(id) = opt->value;
#elif MWCCPSP
            ((UInt8*)&copts)[(UInt32)id] = opt->value;
#else
            ((UInt8*)&copts)[id] = opt->value;
#endif
                opt->pushed = FALSE;
                return;
            }
        }

#if MWCCPSP
        ((UInt8*)&copts)[(UInt32)id] = ((UInt8*)coptssave)[(UInt32)id];
#else
    ((UInt8*)&copts)[id] = ((UInt8*)coptssave)[id];
#endif
    }

    static void CPrep_PragmaImExport(int flags) {
        NameSpaceObjectList* list;

        do {
            if (!notendofline() ||
                plex() != TK_IDENTIFIER ||
                !(list = CScope_GetLocalObject(cscope_root, tkidentifier))) {
                break;
            }

            while (list) {
                if (list->object->otype == OT_OBJECT) {
                    switch (OBJECT(list->object)->datatype) {
                        case DDATA:
                        case DFUNC:
                            OBJECT(list->object)->flags |= flags;
                            break;
                        default:
                            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                            return;
                    }
                }
                list = list->next;
            }

            if (!notendofline()) {
                return;
            }
        } while (plex() == ',' && notendofline());

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-4)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1089)
#endif
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -10 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
    static void pragma_on_off_reset(int bits) {
#if MWCCPSP
        short imex_flags;
#else
    int imex_flags;
#endif
        Boolean allowList = (bits & OPT_FLAG_LIST) != 0;

        if (notendofline() && plex() == TK_IDENTIFIER) {
            if (!strcmp(tkidentifier->name, "on")) {
                CPrep_PushOption(bits & OPT_OFFSET_MASK, TRUE);
                return;
            }
            if (!strcmp(tkidentifier->name, "off")) {
                CPrep_PushOption(bits & OPT_OFFSET_MASK, FALSE);
                return;
            }
            if (!strcmp(tkidentifier->name, "reset")) {
                CPrep_PopOption(bits & OPT_OFFSET_MASK);
                return;
            }
            if (allowList && !strcmp(tkidentifier->name, "list")) {
#if MWCCPSP
                if (preprocessing_only) {
#else
            if (cparamblkptr->preprocess) {
#endif
                    skipendofline();
                    return;
                }

                macrocheck = TRUE;
                if ((bits & OPT_OFFSET_MASK) == OPT_OFFSET(cfm_internal)) {
                    imex_flags = OBJECT_INTERNAL;
                } else if ((bits & OPT_OFFSET_MASK) == OPT_OFFSET(cfm_import)) {
                    imex_flags = OBJECT_IMPORT;
                } else if ((bits & OPT_OFFSET_MASK) == OPT_OFFSET(cfm_export)) {
                    imex_flags = OBJECT_EXPORT;
                } else if ((bits & OPT_OFFSET_MASK) == OPT_OFFSET(cfm_lib_export)) {
                    imex_flags = OBJECT_LIB_EXPORT;
                } else {
#if MWCCPSP
                    CError_FATAL(4814);
#else
                CError_FATAL(3677);
#endif
                }
                CPrep_PragmaImExport(imex_flags);
                return;
            }
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

#if MWCCPSP
    extern UInt8 data_0062455C; // 3.0.1, set while precompiling (not identified)
    static Boolean cprep_warned_pch_once; // 0x5E9368

    // 3.0.1 (0x43EE80): the 2.4.7 key (lower-case file name without its path),
    // still used under #pragma old_pragma_once
    static HashNameNode* CPrep_OldPragmaOnceName(StringPtr name, Boolean isSystemInclude) {
        char buf[256];
        char* myname;
        char* src;
        char* dst;
        char* base;
        short len;
        short c;

        len = name[0];
        if (len > 250) {
            len = 250;
        }

        myname = buf;
        myname++;
        dst = myname;
        src = (char*)&name[1];
        while (len-- > 0) {
            *(dst++) = tolower(*(src++));
        }
        *dst = 0;

        base = myname;
        for (;;) {
            c = *(myname++);
            if (!c) {
                break;
            }
            if (c == '/' || c == ':' || c == '\\') {
                base = myname;
            }
        }

        *(--base) = (copts.syspath_once && isSystemInclude) ? '$' : -'\\';
        return GetHashNameNodeExport(base);
    }

    // 3.0.1: the key is the whole (lower-case) path, length byte included
    static inline HashNameNode* CPrep_PragmaOnceName(StringPtr name, Boolean isSystemInclude) {
        char buf[PRAGMA_ONCE_NAMEBUF];
        char* dst;
        int i;
#if MWCCPS2
        char* base;
#endif

        if (copts.old_pragma_once) {
            return CPrep_OldPragmaOnceName(name, isSystemInclude);
        }

#if MWCCPS2
        base = buf + 1;
        if (name[0] > 260U) {
            dst = base + 260;
            i = 260;
        } else {
            dst = base + name[0];
            i = name[0];
        }
        dst[1] = 0;
        while (i >= 0) {
            *(dst--) = tolower((signed char)name[i]);
            i--;
        }

        *(--base) = (copts.syspath_once && isSystemInclude) ? '$' : -'\\';
        return GetHashNameNodeExport(base);
#else
        i = name[0];
        if (i > 260) {
            i = 260;
        }
        dst = buf + 1 + i;
        dst[1] = 0;
        while (i >= 0) {
            *(dst--) = tolower((signed char)name[i]);
            i--;
        }

        *dst = (copts.syspath_once && isSystemInclude) ? '$' : -'\\';
        return GetHashNameNodeExport(dst);
#endif
    }
#else
static inline HashNameNode* CPrep_PragmaOnceName(StringPtr name, Boolean isSystemInclude) {
    char buf[256];
    char* myname;
    char* src;
    char* dst;
    short len;

    len = name[0];
    if (len > 250) {
        len = 250;
    }

    myname = buf;
    myname++;
    dst = myname;
    src = (char*)&name[1];
    while (len-- > 0) {
        *(dst++) = tolower(*(src++));
    }
    *dst = 0;

    *(--myname) = (copts.syspath_once && isSystemInclude) ? '$' : -'\\';
    return GetHashNameNodeExport(myname);
}
#endif

#if MWCCPSP
#pragma dont_inline on // 3.0.1 calls it
#endif
    static void pragma_precompile_target(void) {
        if (!notendofline()) {
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
            return;
        }

        if (plex() != TK_STRING) {
            CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
            skipendofline();
            return;
        }

        if (ispascalstring) {
            CPrep_Error(ERR_ILLEGAL_STRING_CONSTANT);
            skipendofline();
            return;
        }

        precomp_target_str = tkstring;
        goendofline();
    }
#if MWCCPSP
#pragma dont_inline reset
#endif

    static inline void CPrep_DefinePragmaOnceMacro(StringPtr name, Boolean isSystemInclude) {
        HashNameNode* namenode;
        Macro* macro;

        namenode = CPrep_PragmaOnceName(name, isSystemInclude);
        if (!ismacroname4(namenode)) {
            macro = galloc(sizeof(Macro));
            memclrw(macro, sizeof(Macro));
            macro->name = namenode;
            macro->next = macrohashtable[namenode->hashval];
            macrohashtable[namenode->hashval] = macro;
#if MWCCPSP
            if (!copts.old_pragma_once &&
                copts.warn_pch_portability &&
                data_0062455C &&
                !cprep_warned_pch_once) {
                cprep_warned_pch_once = TRUE;
                CError_ResetErrorSkip();
                CError_Warning(ERR_PRAGMA_ONCE_PCH_PORTABILITY);
            }
#endif
        }
    }

#if MWCCPSP
    // 3.0.1: #pragma once / notonce; without arguments it defines (or removes)
    // the current file's guards under both keys
    static void CPrep_PragmaOnce(Boolean once) {
        char pathbuf[0x104];
        unsigned char filename[256];
        HashNameNode* name;
        Macro* macro;
        Macro* prev;
        char* path;
        char* dst;
        int sys;

        if (notendofline()) {
            if (once && plex() == TK_IDENTIFIER) {
                if (!strcmp(tkidentifier->name, "on")) {
                    include_once = TRUE;
                    return;
                } else if (!strcmp(tkidentifier->name, "off")) {
                    include_once = FALSE;
                    return;
                }
            }
            if (copts.warn_illpragma) {
                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
            }
            return;
        }

        COS_FileGetFSSpecInfo(&prep_file->textfile, NULL, 0, (char*)filename + 1, 255);
        filename[0] = strlen((char*)filename + 1);
        name = CPrep_PragmaOnceName(filename, prep_file->isSystemInclude);
        if (once) {
            if (!ismacroname4(name)) {
                macro = galloc(sizeof(Macro));
                memclrw(macro, sizeof(Macro));
                macro->name = name;
                macro->next = macrohashtable[name->hashval];
                macro->is_special = !copts.old_pragma_once;
                macrohashtable[name->hashval] = macro;
                if (!copts.old_pragma_once &&
                    copts.warn_pch_portability &&
                    data_0062455C &&
                    !cprep_warned_pch_once) {
                    cprep_warned_pch_once = TRUE;
                    CError_ResetErrorSkip();
                    CError_Warning(ERR_PRAGMA_ONCE_PCH_PORTABILITY);
                }
            }
        } else {
            prev = NULL;
            for (macro = macrohashtable[name->hashval]; macro; prev = macro, macro = macro->next) {
                if (macro->name == name && macro->is_special == TRUE) {
                    break;
                }
            }
            if (macro) {
                if (prev) {
                    prev->next = macro->next;
                } else {
                    macrohashtable[name->hashval] = macro->next;
                }
            }
        }

        if (copts.old_pragma_once) {
            return;
        }

        path = prep_file->nameNode ? prep_file->nameNode
                                   : CTool_GetPathName(&prep_file->textfile, NULL);
        sys = prep_file->isSystemInclude;
        strncpy(pathbuf + 1, path, 0x103);
        pathbuf[1 + 0x102] = 0;
        for (dst = pathbuf + 1; *dst; dst++) {
            *dst = tolower(*dst);
        }
        pathbuf[0] = (copts.syspath_once && sys) ? '$' : -'\\';
        name = GetHashNameNodeExport(pathbuf);
        if (once) {
            if (!ismacroname4(name)) {
                macro = galloc(sizeof(Macro));
                memclrw(macro, sizeof(Macro));
                macro->name = name;
                macro->next = macrohashtable[name->hashval];
                macro->is_special = FALSE;
                macrohashtable[name->hashval] = macro;
                if (!copts.old_pragma_once &&
                    copts.warn_pch_portability &&
                    data_0062455C &&
                    !cprep_warned_pch_once) {
                    cprep_warned_pch_once = TRUE;
                    CError_ResetErrorSkip();
                    CError_Warning(ERR_PRAGMA_ONCE_PCH_PORTABILITY);
                }
            }
        } else {
            prev = NULL;
            for (macro = macrohashtable[name->hashval]; macro; prev = macro, macro = macro->next) {
                if (macro->name == name && macro->is_special == FALSE) {
                    break;
                }
            }
            if (macro) {
                if (prev) {
                    prev->next = macro->next;
                } else {
                    macrohashtable[name->hashval] = macro->next;
                }
            }
        }
    }

    // 0x43E160: #pragma inline_max_auto_size(n)
    static void CPrep_PragmaInlineMaxAutoSize(void) {
        if (notendofline() && plex() == '(' && notendofline()) {
            switch (plex()) {
                case TK_INTCONST:
                    copts.unknown52 = CInt64_GetULong(&tkintconst);
                    break;
                default:
                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    skipendofline();
                    return;
            }

            if (!notendofline() || plex() != ')') {
                CPrep_Warning(ERR_RPAREN_EXPECTED);
            }
            if (notendofline()) {
                CPrep_Warning(ERR_END_LINE_EXPECTED);
                skipendofline();
            }
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }

    extern SInt32 ctempl_maxinstdepth; // CTemplateTools.c

    // 0x43E6A0: #pragma template_depth(n), 1..30000
    static void CPrep_PragmaTemplateDepth(void) {
        SInt32 depth;

        if (notendofline() && plex() == '(' && notendofline()) {
            switch (plex()) {
                case TK_INTCONST:
                    depth = CInt64_GetULong(&tkintconst);
                    if (depth >= 1 && depth <= 30000) {
                        ctempl_maxinstdepth = depth;
                    } else {
                        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    }
                    break;
                default:
                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    skipendofline();
                    return;
            }

            if (!notendofline() || plex() != ')') {
                CPrep_Warning(ERR_RPAREN_EXPECTED);
            }
            if (notendofline()) {
                CPrep_Warning(ERR_END_LINE_EXPECTED);
                skipendofline();
            }
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }
#else
static void CPrep_PragmaOnce(void) {
    if (notendofline()) {
        if (plex() == TK_IDENTIFIER) {
            if (!strcmp(tkidentifier->name, "on")) {
                include_once = TRUE;
                return;
            } else if (!strcmp(tkidentifier->name, "off")) {
                include_once = FALSE;
                return;
            }
        }
        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        return;
    } else {
        unsigned char filename[256];
        COS_FileGetFSSpecInfo(&prep_file->textfile, NULL, NULL, filename);
        CPrep_DefinePragmaOnceMacro(filename, prep_file->isSystemInclude);
    }
}
#endif

    static void CPrep_PragmaUnused(void) {
        NameSpace* nspace;
        NameSpaceObjectList* list;
        short t;

#if MWCCPSP || MWCC_OLD_LATE
        if (preprocessing_only) {
#else
    if (cparamblkptr->preprocess) {
#endif
            skipendofline();
            return;
        }

        if (cscope_currentfunc && notendofline() && plex() == '(' && notendofline()) {
restart:
            if (plex() == TK_IDENTIFIER) {
                for (nspace = cscope_current; nspace; nspace = nspace->parent) {
                    if (nspace->is_global) {
                        break;
                    }

                    list = CScope_GetLocalObject(nspace, tkidentifier);
                    if (list &&
                        list->object->otype == OT_OBJECT &&
                        OBJECT(list->object)->datatype == DLOCAL) {
                        OBJECT(list->object)->flags |= OBJECT_USED;
                        if (notendofline()) {
                            t = plex();
                            if (t == ')') {
                                return;
                            }
                            if (t == ',' && notendofline()) {
                                goto restart;
                            }
                        }
                        break;
                    }
                }
            }
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }

#if MWCC_OLD
#if defined(__MWERKS__)
#pragma dont_inline on // b69 calls the header inlines out of line here
#endif
#endif
    static void CPrep_PragmaInlineDepth(void) {
        int lv;

        if (notendofline() && plex() == '(' && notendofline()) {
            switch (plex()) {
                case TK_IDENTIFIER:
                    if (strcmp(tkidentifier->name, "smart")) {
                        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    } else {
                        copts.inlinelevel = 0;
                    }
                    break;
                case TK_INTCONST:
                    lv = CInt64_GetULong(&tkintconst);
                    if (lv >= 0 && lv <= 1024) {
#if MWCCPSP
                        copts.inlinelevel = lv ? lv : -1;
#else
                    if (!lv) {
                        lv = -1;
                    }
                    copts.inlinelevel = lv;
#endif
                    } else {
                        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    }
                    break;
                default:
                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    skipendofline();
                    return;
            }

            if (!notendofline() || plex() != ')') {
                CPrep_Warning(ERR_RPAREN_EXPECTED);
            }
            if (notendofline()) {
                CPrep_Warning(ERR_END_LINE_EXPECTED);
                skipendofline();
            }
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }
#if MWCC_OLD
#if defined(__MWERKS__)
#pragma dont_inline reset
#endif
#endif

    static void CPrep_PragmaInlineMaxSize(void) {
        if (notendofline() && plex() == '(' && notendofline()) {
            switch (plex()) {
                case TK_INTCONST:
#if OLD_IS(OLD_233)
                    COPTS_T.inlinemaxsize = CInt64_GetULong(&tkintconst);
#else
                copts.inlinemaxsize = CInt64_GetULong(&tkintconst);
#endif
                    break;
                default:
                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    skipendofline();
                    return;
            }

            if (!notendofline() || plex() != ')') {
                CPrep_Warning(ERR_RPAREN_EXPECTED);
            }
            if (notendofline()) {
                CPrep_Warning(ERR_END_LINE_EXPECTED);
                skipendofline();
            }
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }

#if MWCC_OLD_EARLY
#if defined(__MWERKS__)
#pragma dont_inline on // b69 calls the header inlines out of line here
#endif
#endif
    static void CPrep_PragmaInlineMaxTotalSize(void) {
        if (notendofline() && plex() == '(' && notendofline()) {
            switch (plex()) {
                case TK_INTCONST:
#if OLD_IS(OLD_233)
                    COPTS_T.inlinemaxtotalsize = CInt64_GetULong(&tkintconst);
#else
                copts.inlinemaxtotalsize = CInt64_GetULong(&tkintconst);
#endif
                    break;
                default:
                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    skipendofline();
                    return;
            }

            if (!notendofline() || plex() != ')') {
                CPrep_Warning(ERR_RPAREN_EXPECTED);
            }
            if (notendofline()) {
                CPrep_Warning(ERR_END_LINE_EXPECTED);
                skipendofline();
            }
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }
#if MWCC_OLD
#if defined(__MWERKS__)
#pragma dont_inline reset
#endif
#endif

    static void pragma_segment(void) {
        short i;
        short t;
        char name[256];

        if (notendofline()) {
            for (i = 0; i < 255; i++) {
                spaceskip = FALSE;
                t = prepskipnextchar();
                if (spaceskip) {
                    break;
                }
                if (t <= ' ') {
                    break;
                }
                name[i] = t;
                pos = nextcharpos;
            }
            name[i] = 0;

            if (!i || i >= 255) {
                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
            }

            copts.cursegmentname = GetHashNameNodeExport(name);
            ObjGen_SegmentName(copts.cursegmentname);
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
    }

    static void pragma_options(void) {
        if (notendofline() &&
            plex() == TK_IDENTIFIER &&
            !strcmp(tkidentifier->name, "align") &&
            notendofline() &&
            plex() == '=' &&
            notendofline() &&
            plex() == TK_IDENTIFIER) {
            if (!strcmp(tkidentifier->name, "reset")) {
                CPrep_PopOption(OPT_OFFSET(structalignment));
                goto done;
#if MWCC_OLD_LATE
            }
            // b52 (0x441166): align=reset only; any other mode is an illegal pragma
            if (1) {
#endif
            } else if (!strcmp(tkidentifier->name, "native")) {
                CPrep_PushOption(OPT_OFFSET(structalignment), AlignMode2_PPC);
                goto done;
            } else if (!strcmp(tkidentifier->name, "mac68k")) {
                CPrep_PushOption(OPT_OFFSET(structalignment), AlignMode0_Mac68k);
                goto done;
            } else if (!strcmp(tkidentifier->name, "mac68k4byte")) {
                CPrep_PushOption(OPT_OFFSET(structalignment), AlignMode1_Mac68k4byte);
                goto done;
            } else if (!strcmp(tkidentifier->name, "power")) {
                CPrep_PushOption(OPT_OFFSET(structalignment), AlignMode2_PPC);
                goto done;
            } else if (!strcmp(tkidentifier->name, "packed")) {
                CPrep_PushOption(OPT_OFFSET(structalignment), AlignMode8_Packed);
                goto done;
            }
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        skipendofline();
        return;

done:
        if (notendofline()) {
            CPrep_Error(ERR_END_LINE_EXPECTED);
            skipendofline();
        }
    }

    static void pragma_push(void) {
        COptsPush* push;

#if !MWCCPSP // 3.0.1 saves only the options
#if !MWCC_OLD
        CodeGen_PragmaPush();
#endif
#endif
        push = galloc(sizeof(COptsPush));
        push->next = coptpushs;
        coptpushs = push;
        push->opts = copts;
    }

    static void pragma_pop(void) {
        if (coptpushs) {
            copts = coptpushs->opts;
            coptpushs = coptpushs->next;
#if !MWCCPSP
#if !MWCC_OLD
            CodeGen_PragmaPop();
#endif
#endif
            CMach_Configure();
        } else {
            CPrep_Error(ERR_PRECEDING_PRAGMA_PUSH_MISSING);
        }
    }

    static void pragma_overload(void) {
        Object* obj;

#if MWCCPSP || MWCC_OLD_LATE
        if (preprocessing_only) {
#else
    if (cparamblkptr->preprocess) {
#endif
            skipendofline();
            return;
        }

        nlflag = FALSE;
        tk = lex();
        if ((obj = CParser_ParseObject())) {
            if (obj->sclass && obj->sclass != TK_EXTERN) {
                CPrep_Error(ERR_ILLEGAL_STORAGE_CLASS);
            }
            obj->qual |= Q_WEAK;
        } else {
            CPrep_Error(ERR_ILLEGAL_PRAGMA);
        }

        if (nlflag) {
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
        }
        if (tk != ';') {
            CPrep_Error(ERR_SEMICOLON_EXPECTED);
        }
    }

    static void pragma_optimization_level(void) {
        short t;
        int lv;

        if (notendofline()) {
            t = plex();
            if (t == TK_INTCONST) {
                lv = CInt64_GetULong(&tkintconst);
                if (lv >= 0 && lv <= 4) {
#if OLD_IS(OLD_233)
                    if (COPTS_T.crippled && lv > 1) {
#else
                if (copts.crippled && lv > 1) {
#endif
                        CPrep_Warning(ERR_ILLEGAL_OPTIMIZATION_LEVEL_LIMITED);
                        lv = 1;
                    }
                    CPrep_PushOption(OPT_OFFSET(optimizationlevel), lv);
#if MWCCPSP
                    func_00439EA0(); // 3.0.1: the optimizer's options, then the back end's
                    CodeGen_UpdateOptimizerOptions();
#else
                CodeGen_UpdateOptimizerOptions();
                CodeGen_UpdateBackEndOptions();
#endif
                    return;
                }
                CPrep_Error(ERR_NUMBER_OUT_RANGE);
                skipendofline();
                return;
            }
            if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "reset")) {
                CPrep_PopOption(OPT_OFFSET(optimizationlevel));
#if MWCCPSP
                func_00439EA0(); // 3.0.1: the optimizer's options, then the back end's
                CodeGen_UpdateOptimizerOptions();
#else
            CodeGen_UpdateOptimizerOptions();
            CodeGen_UpdateBackEndOptions();
#endif
                return;
            }
            CPrep_Error(ERR_ILLEGAL_TOKEN);
            skipendofline();
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        skipendofline();
    }

#if MWCCPSP
    extern void func_00439EA0(void); // the optimizer options from copts

    // 0x43D830, 0x43DB10, 0x43D9A0
    static void pragma_opt_full_unroll_limit(void) {
        short t;
        int lv;

        if (notendofline()) {
            t = plex();
            if (t == TK_INTCONST) {
                lv = CInt64_GetULong(&tkintconst);
                if (lv < 0 || lv > 127) {
                    CPrep_Error(ERR_NUMBER_OUT_RANGE);
                    skipendofline();
                    return;
                }
                CPrep_PushOption(OPT_OFFSET(unknownF6), lv);
                func_00439EA0();
                CodeGen_UpdateOptimizerOptions();
                return;
            }
            if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "reset")) {
                CPrep_PopOption(OPT_OFFSET(unknownF6));
                func_00439EA0();
                CodeGen_UpdateOptimizerOptions();
                return;
            }
            CPrep_Error(ERR_ILLEGAL_TOKEN);
            skipendofline();
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        skipendofline();
    }

    static void pragma_opt_unroll_count(void) {
        short t;
        int lv;

        if (notendofline()) {
            t = plex();
            if (t == TK_INTCONST) {
                lv = CInt64_GetULong(&tkintconst);
                if (lv < 0 || lv > 127) {
                    CPrep_Error(ERR_NUMBER_OUT_RANGE);
                    skipendofline();
                    return;
                }
                CPrep_PushOption(OPT_OFFSET(unrollfactor), lv);
                func_00439EA0();
                CodeGen_UpdateOptimizerOptions();
                return;
            }
            if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "reset")) {
                CPrep_PopOption(OPT_OFFSET(unrollfactor));
                func_00439EA0();
                CodeGen_UpdateOptimizerOptions();
                return;
            }
            CPrep_Error(ERR_ILLEGAL_TOKEN);
            skipendofline();
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        skipendofline();
    }

    static void pragma_opt_unroll_instr_count(void) {
        short t;
        int lv;

        if (notendofline()) {
            t = plex();
            if (t == TK_INTCONST) {
                lv = CInt64_GetULong(&tkintconst);
                if (lv < 0 || lv > 127) {
                    CPrep_Error(ERR_NUMBER_OUT_RANGE);
                    skipendofline();
                    return;
                }
                CPrep_PushOption(OPT_OFFSET(unrollinstrfactor), lv);
                func_00439EA0();
                CodeGen_UpdateOptimizerOptions();
                return;
            }
            if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "reset")) {
                CPrep_PopOption(OPT_OFFSET(unrollinstrfactor));
                func_00439EA0();
                CodeGen_UpdateOptimizerOptions();
                return;
            }
            CPrep_Error(ERR_ILLEGAL_TOKEN);
            skipendofline();
            return;
        }

        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        skipendofline();
    }
#else
static void pragma_opt_unroll_count(void) {
    short t;
    int lv;

    if (notendofline()) {
        t = plex();
        if (t == TK_INTCONST) {
            lv = CInt64_GetULong(&tkintconst);
            if (lv >= 0 && lv <= 127) {
                CPrep_PushOption(OPT_OFFSET(unrollfactor), lv);
                CodeGen_UpdateOptimizerOptions();
                CodeGen_UpdateBackEndOptions();
                return;
            }
            CPrep_Error(ERR_NUMBER_OUT_RANGE);
            skipendofline();
            return;
        }
        if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "reset")) {
            CPrep_PopOption(OPT_OFFSET(unrollfactor));
            CodeGen_UpdateOptimizerOptions();
            CodeGen_UpdateBackEndOptions();
            return;
        }
        CPrep_Error(ERR_ILLEGAL_TOKEN);
        skipendofline();
        return;
    }

    if (copts.warn_illpragma) {
        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
    }
    skipendofline();
}

static void pragma_opt_unroll_instr_count(void) {
    short t;
    int lv;

    if (notendofline()) {
        t = plex();
        if (t == TK_INTCONST) {
            lv = CInt64_GetULong(&tkintconst);
            if (lv >= 0 && lv <= 127) {
                CPrep_PushOption(OPT_OFFSET(unrollinstrfactor), lv);
                CodeGen_UpdateOptimizerOptions();
                CodeGen_UpdateBackEndOptions();
                return;
            }
            CPrep_Error(ERR_NUMBER_OUT_RANGE);
            skipendofline();
            return;
        }
        if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "reset")) {
            CPrep_PopOption(OPT_OFFSET(unrollinstrfactor));
            CodeGen_UpdateOptimizerOptions();
            CodeGen_UpdateBackEndOptions();
            return;
        }
        CPrep_Error(ERR_ILLEGAL_TOKEN);
        skipendofline();
        return;
    }

    if (copts.warn_illpragma) {
        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
    }
    skipendofline();
}
#endif

    static void pragma_pack(void) {
        SInt32 t;
        SInt32 i;
        Boolean did_pop;
        Boolean did_push;

        if (notendofline() && plex() == '(') {
            macrocheck = TRUE;
            if (notendofline() && ((t = plex()) == ')')) {
                copts.structalignment = coptssave->structalignment;
            } else {
                did_push = did_pop = FALSE;
                do {
                    if (t == TK_IDENTIFIER) {
                        if (!strcmp(tkidentifier->name, "push")) {
                            if (cprep_packstackp) {
                                cprep_packstackp--;
                                cprep_packstack[cprep_packstackp].identifier = NULL;
                                cprep_packstack[cprep_packstackp].align_mode =
                                    copts.structalignment;
                                did_push = TRUE;
                            } else {
                                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                            }
                        } else if (!strcmp(tkidentifier->name, "pop")) {
                            if (cprep_packstackp < 128) {
                                copts.structalignment =
                                    cprep_packstack[cprep_packstackp].align_mode;
                                cprep_packstackp++;
                                did_pop = TRUE;
                            } else {
                                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                            }
                        } else {
                            if (did_push) {
                                cprep_packstack[cprep_packstackp].identifier = tkidentifier;
                            } else if (did_pop) {
                                for (i = cprep_packstackp - 1; i < 128; i++) {
                                    if (cprep_packstack[i].identifier == tkidentifier) {
                                        break;
                                    }
                                }
                                if (i < 128) {
                                    copts.structalignment = cprep_packstack[i].align_mode;
                                    cprep_packstackp = i + 1;
                                } else {
                                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                                }
                            } else {
                                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                            }
                            did_push = did_pop = FALSE;
                        }
                    } else {
                        if (t == TK_INTCONST) {
                            switch (CInt64_GetULong(&tkintconst)) {
                                case 0:
                                    copts.structalignment = coptssave->structalignment;
                                    break;
                                case 1:
                                    copts.structalignment = AlignMode3_1Byte;
                                    break;
                                case 2:
                                    copts.structalignment = AlignMode4_2Byte;
                                    break;
                                case 4:
                                    copts.structalignment = AlignMode5_4Byte;
                                    break;
                                case 8:
                                    copts.structalignment = AlignMode6_8Byte;
                                    break;
                                case 16:
                                    copts.structalignment = AlignMode7_16Byte;
                                    break;
                                default:
                                    if (copts.warn_illpragma) {
                                        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                                    }
                            }
                        }
                        did_push = did_pop = FALSE;
                    }

                    if (notendofline()) {
                        t = plex();
                    }
                    if (t != ',') {
                        break;
                    }
                    t = plex();
                } while (1);
            }
            if (t != ')' && copts.warn_illpragma) {
                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
            }
            macrocheck = FALSE;
        } else {
            if (copts.warn_illpragma) {
                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
            }
        }
    }

    static void pragma_comment(void) {
        int t;
        short start_tokenstacklevel = tokenstacklevel;

        if (notendofline() && plex() == '(') {
            if (notendofline()) {
                t = plex();
                if (t == TK_IDENTIFIER) {
                    if (!strcmp(tkidentifier->name, "compiler")) {
                        t = plex();
                    } else if (!strcmp(tkidentifier->name, "exestr") ||
                               !strcmp(tkidentifier->name, "linker") ||
                               !strcmp(tkidentifier->name, "user")) {
                        if (plex() == ',') {
                            macrocheck = TRUE;
                            t = plex();
                            macrocheck = FALSE;
                            if (t == TK_STRING) {
                                while (t == TK_STRING) {
                                    macrocheck = TRUE;
                                    if (tokenstacklevel == start_tokenstacklevel &&
                                        !notendofline()) {
                                        break;
                                    }
                                    macrocheck = TRUE;
                                    t = plex();
                                    macrocheck = FALSE;
                                }
                            } else {
                                if (copts.warn_illpragma) {
                                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                                }
                                skipendofline();
                                return;
                            }
                        } else {
                            if (copts.warn_illpragma) {
                                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                            }
                            skipendofline();
                            return;
                        }
                    } else if (!strcmp(tkidentifier->name, "lib")) {
                        if (plex() == ',') {
                            macrocheck = TRUE;
                            t = plex();
                            macrocheck = FALSE;
                            if (t == TK_STRING) {
                                while (t == TK_STRING) {
                                    macrocheck = TRUE;
                                    if (tokenstacklevel == start_tokenstacklevel &&
                                        !notendofline()) {
                                        break;
                                    }
                                    macrocheck = TRUE;
                                    t = plex();
                                    macrocheck = FALSE;
                                }
                            } else {
                                if (copts.warn_illpragma) {
                                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                                }
                                skipendofline();
                                return;
                            }
                        } else {
                            if (copts.warn_illpragma) {
                                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                            }
                            skipendofline();
                            return;
                        }
                    } else {
                        if (copts.warn_illpragma) {
                            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                        }
                        skipendofline();
                        return;
                    }
                } else {
                    if (copts.warn_illpragma) {
                        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    }
                    skipendofline();
                    return;
                }
            }

            if (t != ')') {
                if (copts.warn_illpragma) {
                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                }
                skipendofline();
            }
        } else {
            if (copts.warn_illpragma) {
                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
            }
            skipendofline();
        }
    }

    static void pragma_message(void) {
#if !MWCC_OLD
        char str[128];
        char* ptr;
#endif
        int start_tokenstacklevel;
#if MWCC_OLD
        char* ptr;
        char str[128];
#endif
        int t;

        if (notendofline() && plex() == '(') {
            if (notendofline()) {
                start_tokenstacklevel = tokenstacklevel;
                ptr = str;
                str[0] = 0;
                macrocheck = TRUE;
                t = plex();
                macrocheck = FALSE;
                if (t == TK_STRING) {
                    while (t == TK_STRING) {
                        strncpy(ptr, tkstring, sizeof(str) - (ptr - str));
                        str[sizeof(str) - 1] = 0;
                        ptr = str + strlen(str);

                        macrocheck = TRUE;
                        if (tokenstacklevel == start_tokenstacklevel && !notendofline()) {
                            break;
                        }
                        macrocheck = TRUE;
                        t = plex();
                        macrocheck = FALSE;
                    }

                    CWReportMessage(cparamblkptr->context, NULL, str, NULL, messagetypeInfo, 337);
                    skipendofline();
                    return;
                } else {
                    if (copts.warn_illpragma) {
                        CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                    }
                    skipendofline();
                    return;
                }
            } else if (plex() != ')') {
                if (copts.warn_illpragma) {
                    CPrep_Warning(ERR_ILLEGAL_PRAGMA);
                }
                skipendofline();
                return;
            }
        } else {
            if (copts.warn_illpragma) {
                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
            }
            skipendofline();
            return;
        }
    }

#if MWCCPSP
    // 3.0.1's pragma names (no directive dump; pack is a code generator pragma)
    static void preppragma(void) {
        CompilerOption* opt;
        Boolean save_eoltokens;
        SInt32 count;

        if (!notendofline()) {
            return;
        }

        macrocheck = FALSE;
        if (lexidentifier() != TK_IDENTIFIER) {
            if (copts.warn_illpragma) {
                CPrep_Warning(ERR_ILLEGAL_PRAGMA);
            }
            skipendofline();
            macrocheck = TRUE;
            return;
        }

        if (!strcmp(tkidentifier->name, "optimization_level")) {
            pragma_optimization_level();
        } else if (!strcmp(tkidentifier->name, "once")) {
            CPrep_PragmaOnce(TRUE);
        } else if (!strcmp(tkidentifier->name, "notonce")) {
            CPrep_PragmaOnce(FALSE);
        } else if (!strcmp(tkidentifier->name, "unused")) {
            CPrep_PragmaUnused();
        } else if (!strcmp(tkidentifier->name, "template_depth")) {
            CPrep_PragmaTemplateDepth();
        } else if (!strcmp(tkidentifier->name, "inline_depth")) {
            CPrep_PragmaInlineDepth();
        } else if (!strcmp(tkidentifier->name, "inline_max_size")) {
            CPrep_PragmaInlineMaxSize();
        } else if (!strcmp(tkidentifier->name, "inline_max_total_size")) {
            CPrep_PragmaInlineMaxTotalSize();
        } else if (!strcmp(tkidentifier->name, "inline_max_auto_size")) {
            CPrep_PragmaInlineMaxAutoSize();
        } else if (!strcmp(tkidentifier->name, "opt_pointer_analysis_mode")) {
            PointerAnalysis_PragmaMode();
        } else if (!strcmp(tkidentifier->name, "options")) {
            pragma_options();
            macrocheck = TRUE;
            return;
        } else if (!strcmp(tkidentifier->name, "segment")) {
            pragma_segment();
        } else if (!strcmp(tkidentifier->name, "push")) {
            pragma_push();
        } else if (!strcmp(tkidentifier->name, "pop")) {
            pragma_pop();
        } else if (!strcmp(tkidentifier->name, "parameter")) {
            macrocheck = TRUE;
            CMach_PragmaParams();
        } else if (!strcmp(tkidentifier->name, "overload")) {
            macrocheck = TRUE;
            pragma_overload();
        } else if (!strcmp(tkidentifier->name, "mark")) {
            skipendofline();
            macrocheck = TRUE;
            return;
        } else if (!strcmp(tkidentifier->name, "precompile_target")) {
            pragma_precompile_target();
        } else if (!strcmp(tkidentifier->name, "message")) {
            pragma_message();
        } else if (!strcmp(tkidentifier->name, "opt_full_unroll_limit")) {
            pragma_opt_full_unroll_limit();
        } else if (!strcmp(tkidentifier->name, "opt_unroll_count")) {
            pragma_opt_unroll_count();
        } else if (!strcmp(tkidentifier->name, "opt_unroll_instr_count")) {
            pragma_opt_unroll_instr_count();
        } else if (!strcmp(tkidentifier->name, "exception_terminate")) {
            if (!preprocessing_only) {
                CExcept_Terminate();
            }
        } else if (!strcmp(tkidentifier->name, "exception_arrayinit")) {
            if (!preprocessing_only) {
                CExcept_ArrayInit();
            }
        } else if (!strcmp(tkidentifier->name, "exception_magic")) {
            if (!preprocessing_only) {
                CExcept_Magic();
            }
        } else if (!strcmp(tkidentifier->name, "SOMReleaseOrder")) {
            macrocheck = TRUE;
            CSOM_PragmaReleaseOrder();
        } else if (!strcmp(tkidentifier->name, "SOMClassVersion")) {
            macrocheck = TRUE;
            CSOM_PragmaClassVersion();
        } else if (!strcmp(tkidentifier->name, "SOMMetaClass")) {
            macrocheck = TRUE;
            CSOM_PragmaMetaClass();
        } else if (!strcmp(tkidentifier->name, "SOMCallStyle")) {
            CSOM_PragmaCallStyle();
        } else if (!strcmp(tkidentifier->name, "BeginErrorCheck")) {
            // the test suite's expected-error markers
            count = 0;
            if (notendofline()) {
                if (plex() == TK_INTCONST) {
                    count = CInt64_GetULong(&tkintconst);
                } else {
                    CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                }
            }
            CError_ExpectErrors(count);
        } else if (!strcmp(tkidentifier->name, "EndErrorCheck")) {
            count = -1;
            if (notendofline()) {
                if (plex() == TK_INTCONST) {
                    count = CInt64_GetULong(&tkintconst);
                    if (count <= 0) {
                        CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                    }
                } else {
                    CError_Error(ERR_ILLEGAL_CONSTANT_EXPRESSION);
                }
            }
            CError_CheckExpectedErrors(count);
        } else {
            for (opt = compileroptions; opt->name; opt++) {
                if (!strcmp(tkidentifier->name, opt->name) && !(opt->bits & OPT_FLAG_NOPRAGMA)) {
                    pragma_on_off_reset(opt->bits);
                    if (opt->bits & OPT_FLAG_RECONFIGURE) {
                        CMach_Configure();
                    }
                    goto foundOption;
                }
            }

            save_eoltokens = cprep_eoltokens;
            cprep_eoltokens = TRUE;
            CodeGen_ParsePragma(tkidentifier);
            cprep_eoltokens = save_eoltokens;
            macrocheck = TRUE;
            return;
        }

foundOption:
        goendofline();
        CPrep_Reconfig();
        macrocheck = TRUE;
    }
#else
static void preppragma(void) {
    CompilerOption* opt;
    Boolean save_eoltokens;

    if (!notendofline()) {
        return;
    }

    macrocheck = FALSE;
    if (lexidentifier() == TK_IDENTIFIER) {
        if (preprocessing_only) {
            CPrep_PreprocessDumpDirective("#pragma ", tkidentifier->name);
        }
#if MWCC_OLD
        // b69 0x43FC70 has no "pack": the back end's CodeGen_ParsePragma takes it
        // (0x437FC0, an alignment cap outside copts, so push/pop keep it)
        if (!strcmp(tkidentifier->name, "optimization_level")) {
#else
        if (!strcmp(tkidentifier->name, "pack")) {
            pragma_pack();
        } else if (!strcmp(tkidentifier->name, "optimization_level")) {
#endif
            pragma_optimization_level();
        } else if (!strcmp(tkidentifier->name, "once")) {
            CPrep_PragmaOnce();
        } else if (!strcmp(tkidentifier->name, "unused")) {
            CPrep_PragmaUnused();
        } else if (!strcmp(tkidentifier->name, "inline_depth")) {
            CPrep_PragmaInlineDepth();
        } else if (!strcmp(tkidentifier->name, "inline_max_size")) {
            CPrep_PragmaInlineMaxSize();
        } else if (!strcmp(tkidentifier->name, "inline_max_total_size")) {
            CPrep_PragmaInlineMaxTotalSize();
        } else if (!strcmp(tkidentifier->name, "opt_pointer_analysis_mode")) {
            PointerAnalysis_PragmaMode();
        } else if (!strcmp(tkidentifier->name, "options")) {
            pragma_options();
            macrocheck = TRUE;
            goto exit;
        } else if (!strcmp(tkidentifier->name, "segment")) {
            pragma_segment();
        } else if (!strcmp(tkidentifier->name, "push")) {
            pragma_push();
        } else if (!strcmp(tkidentifier->name, "pop")) {
            pragma_pop();
        } else if (!strcmp(tkidentifier->name, "parameter")) {
            macrocheck = TRUE;
            CMach_PragmaParams();
        } else if (!strcmp(tkidentifier->name, "overload")) {
            macrocheck = TRUE;
            pragma_overload();
        } else if (!strcmp(tkidentifier->name, "mark")) {
            skipendofline();
            macrocheck = TRUE;
            goto exit;
        } else if (!strcmp(tkidentifier->name, "precompile_target")) {
            pragma_precompile_target();
        } else if (!strcmp(tkidentifier->name, "message")) {
            pragma_message();
        } else if (!strcmp(tkidentifier->name, "opt_unroll_count")) {
            pragma_opt_unroll_count();
        } else if (!strcmp(tkidentifier->name, "opt_unroll_instr_count")) {
            pragma_opt_unroll_instr_count();
        } else if (!strcmp(tkidentifier->name, "exception_terminate")) {
            if (!preprocessing_only) {
                CExcept_Terminate();
            }
        } else if (!strcmp(tkidentifier->name, "exception_arrayinit")) {
            if (!preprocessing_only) {
                CExcept_ArrayInit();
            }
        } else if (!strcmp(tkidentifier->name, "exception_magic")) {
            if (!preprocessing_only) {
                CExcept_Magic();
            }
        } else if (!strcmp(tkidentifier->name, "SOMReleaseOrder")) {
            macrocheck = TRUE;
            CSOM_PragmaReleaseOrder();
        } else if (!strcmp(tkidentifier->name, "SOMClassVersion")) {
            macrocheck = TRUE;
            CSOM_PragmaClassVersion();
        } else if (!strcmp(tkidentifier->name, "SOMMetaClass")) {
            macrocheck = TRUE;
            CSOM_PragmaMetaClass();
        } else if (!strcmp(tkidentifier->name, "SOMCallStyle")) {
            CSOM_PragmaCallStyle();
        } else {
            for (opt = compileroptions; opt->name; opt++) {
                if (!strcmp(tkidentifier->name, opt->name) && !(opt->bits & OPT_FLAG_NOPRAGMA)) {
                    pragma_on_off_reset(opt->bits);
                    if (opt->bits & OPT_FLAG_RECONFIGURE) {
                        CMach_Configure();
                    }
                    goto foundOption;
                }
            }

            save_eoltokens = cprep_eoltokens;
            cprep_eoltokens = TRUE;
            CodeGen_ParsePragma(tkidentifier);
            cprep_eoltokens = save_eoltokens;
            macrocheck = TRUE;
            goto exit;
        }
    } else {
        if (copts.warn_illpragma) {
            CPrep_Warning(ERR_ILLEGAL_PRAGMA);
        }
        skipendofline();
        macrocheck = TRUE;
        goto exit;
    }
foundOption:
    goendofline();
    CPrep_Reconfig();
    macrocheck = TRUE;
exit:
    if (preprocessing_only) {
        CPrep_PreprocessDumpDirectiveEnd();
    }
}
#endif

    static void prepinclude(Boolean isImport) {
        short t;
        short c;
        Boolean fullsearch;
        short len;
        char* save_pos;
        char buf[256];
        StringPtr ptr;
#if MWCCPSP
        HashNameNode* namenode;
        Macro* macro;
#endif

        if (!notendofline()) {
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
            return;
        }

        t = prepnextchar();
        if (t != '"' && t != '<') {
            CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
            skipendofline();
            return;
        }

        save_pos = pos;
        fullsearch = TRUE;
        if (t == '<') {
            t = '>';
            if (!copts.flat_include) {
                fullsearch = FALSE;
            }
        }
        len = 0;
        while ((c = prepnextstringchar((StringPtr)save_pos, TRUE)) != t) {
            if (c != TK_MACRO_BOUNDARY) {
                if (len > 254) {
                    CPrep_Error(ERR_STRING_TOO_LONG);
                    skipendofline();
                    return;
                }
                buf[++len] = c;
            }
        }
        buf[0] = len;
        ptr = (StringPtr)buf;

        goendofline();
#if MWCCPSP
#if MWCCPS2
        namenode = CPrep_PragmaOnceName(ptr, !fullsearch);
#else
        namenode = CPrep_PragmaOnceName((StringPtr)buf, !fullsearch);
#endif
        if (!ismacroname4(namenode)) {
            if ((isImport || copts.always_import) && !ismacroname4(namenode)) {
                macro = galloc(sizeof(Macro));
                memclrw(macro, sizeof(Macro));
                macro->name = namenode;
                macro->next = macrohashtable[namenode->hashval];
                macro->is_special = FALSE;
                macrohashtable[namenode->hashval] = macro;
                if (!copts.old_pragma_once &&
                    copts.warn_pch_portability &&
                    data_0062455C &&
                    !cprep_warned_pch_once) {
                    cprep_warned_pch_once = TRUE;
                    CError_ResetErrorSkip();
                    CError_Warning(ERR_PRAGMA_ONCE_PCH_PORTABILITY);
                }
            }
#else
    if (!ismacroname4(CPrep_PragmaOnceName((StringPtr)buf, !fullsearch))) {
        if (isImport || copts.always_import) {
            CPrep_DefinePragmaOnceMacro((StringPtr)buf, !fullsearch);
        }
#endif

            if (copts.flat_include) {
                for (t = len; t > 0; t--) {
                    switch (buf[t]) {
                        case ':':
                        case '/':
                        case '\\':
                            ptr = (StringPtr)buf;
                            ptr += t;
                            buf[t] = len - t;
                            goto all_done;
                    }
                }
            }

all_done:
#if MWCCPSP
            setupfile(ptr, fullsearch, isImport, TRUE);
#else
        setupfile(ptr, fullsearch, isImport);
#endif
        }
    }

#if MWCCPSP
    // 3.0.1: a #line file name only renames the current file
    static void prepline(void) {
        short t;
        short len;
        char buf[256];
        CPrepFileInfo* file;

        cprep_hasprepline = TRUE;
        if (!notendofline()) {
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
            return;
        }

        if (plex() != TK_INTCONST) {
            CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
            skipendofline();
            return;
        }

        linenumber = CInt64_GetULong(&tkintconst) - 1;
        if (!notendofline()) {
            return;
        }

        if (prepnextchar() != '"') {
            CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
            skipendofline();
            return;
        }

        len = 0;
        while ((t = prepnextchar()) != '"') {
            if (!t) {
                break;
            }
            if (len > 252) {
                CPrep_Error(ERR_STRING_TOO_LONG);
                skipendofline();
                return;
            }
            buf[len] = t;
            len++;
        }
        buf[len] = 0;

        file = filestack[filesp];
        filestack[filesp]->nameNode =
            file->nameNode ? file->nameNode : CTool_GetPathName(&file->textfile, NULL);
        COS_FileMakeSpec(&filestack[filesp]->textfile, buf);
        goendofline();

        if (preprocessing_only && !copts.simple_prepdump) {
            CPrep_PreprocessDumpFileInfo(FALSE);
        }
    }
#elif MWCC_OLD
#if MWCC_OLD_LATE
extern void COS_FileMakeSpec(CWFileSpec* spec, const char* path); // b52 0x42D850
#else
extern void COS_FileMakeFSSpec(FSSpec* spec, ConstStringPtr name); // b69 0x4418B0
extern unsigned char* CTool_CtoPstr(char* cstr);
#endif

// the PS2 builds before 3.0.1 (b69 0x4402E0, 011126 0x440540, 2.3.3 0x4446C0,
// b52 0x441FB0): as 3.0.1, a #line file name only renames the current file,
// with no search for it
static void prepline(void) {
    short t;
    short len;
    char buf[256];

    cprep_hasprepline = TRUE;
    if (!notendofline()) {
        CPrep_Error(ERR_UNEXPECTED_END_LINE);
        return;
    }

    if (plex() != TK_INTCONST) {
        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
        skipendofline();
        return;
    }

    linenumber = CInt64_GetULong(&tkintconst) - 1;
    if (!notendofline()) {
        return;
    }

    if (prepnextchar() != '"') {
        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
        skipendofline();
        return;
    }

    len = 0;
    while ((t = prepnextchar()) != '"') {
        if (!t) {
            break;
        }
        if (len > 252) {
            CPrep_Error(ERR_STRING_TOO_LONG);
            skipendofline();
            return;
        }
        buf[len] = t;
        len++;
    }
    buf[len] = 0;

#if MWCC_OLD_LATE
    // b52 inlines CPrep_GetSourceFilePath and names files by path
    if (!filestack[filesp]->nameNode) {
        filestack[filesp]->nameNode = CTool_GetPathName(&filestack[filesp]->textfile, NULL);
    }
    COS_FileMakeSpec(&filestack[filesp]->textfile, buf);
#else
    CTool_CtoPstr(buf);
#if !OLD_IS(OLD_233) // 2.3.3 keeps no name in the file info
    filestack[filesp]->nameNode = CPrep_GetSourceFilePath(filestack[filesp]);
#endif
    COS_FileMakeFSSpec(&filestack[filesp]->textfile, (StringPtr)buf);
#endif
    goendofline();

#if !OLD_IS(OLD_233)
    if (preprocessing_only && !copts.simple_prepdump) {
        CPrep_PreprocessDumpFileInfo(FALSE);
    }
#endif
}
#else
static void prepline(void) {
    short t;
    short len;
    char buf[256];
    CWFileInfo fileinfo;
    SInt32 moddate;
    SInt32 linedelta;

    cprep_hasprepline = TRUE;
    if (!notendofline()) {
        CPrep_Error(ERR_UNEXPECTED_END_LINE);
        return;
    }

    if (plex() != TK_INTCONST) {
        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
        skipendofline();
        return;
    }

    linenumber = CInt64_GetULong(&tkintconst) - 1;
    if (!notendofline()) {
        strncpy(buf, CPrep_GetSourceFilePath(filestack[filesp])->name, 255);
        buf[255] = 0;
    } else {
        if (prepnextchar() != '"') {
            CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
            skipendofline();
            return;
        }

        len = 0;
        while ((t = prepnextchar()) != '"') {
            if (!t) {
                break;
            }
            if (len > 252) {
                CPrep_Error(ERR_STRING_TOO_LONG);
                skipendofline();
                return;
            }
            buf[len] = t;
            len++;
        }
        buf[len] = 0;
        goendofline();
    }

    memset(&fileinfo, 0, sizeof(fileinfo));
    fileinfo.fullsearch = TRUE;
    fileinfo.suppressload = FALSE;
    fileinfo.dependencyType = cwNormalDependency;
    fileinfo.isdependentoffile = -1;
    if (!CWFindAndLoadFile(cparams.context, buf, &fileinfo)) {
        COS_FileGetPathName(buf, &fileinfo.filespec, &moddate);
        linedelta = filestack[filesp]->linenumber - linenumber;
    } else {
        if (copts.warn_possunwant) {
            CPrep_WarningName(ERR_FILE_CANNOT_OPENED, buf);
        }
        linedelta = 0;
    }

    filestack[filesp]->nameNode = GetHashNameNode(buf);
#if !MWCC_OLD
    filestack[filesp]->linedelta = linedelta;
#endif
    filestack[filesp]->linenumber = linenumber;
    if (copts.filesyminfo && !cparamblkptr->precompile) {
        ObjGen_SrcBreakName(filestack[filesp]->nameNode, moddate, TRUE);
    }
    if (preprocessing_only && !copts.simple_prepdump) {
        CPrep_PreprocessDumpFileInfo(FALSE);
    }
}
#endif

    static short exprtk;
#if MWCC_OLD_LATE
    static UInt8
        cprep_noeval; // 3.0.1's data_005E8DE0 (b52 0x5844B0): set while an operand is not evaluated
#endif

    static Type* CPrep_GetPrepType(PrepValue * pv) {
        if (copts.longlong_prepeval || copts.c9x) {
            if (pv->is_unsigned) {
                return TYPE(&stunsignedlonglong);
            } else {
                return TYPE(&stsignedlonglong);
            }
        } else {
            if (pv->is_unsigned) {
                return TYPE(&stunsignedlong);
            } else {
                return TYPE(&stsignedlong);
            }
        }
    }
#if MWCCPSP

#endif
#if MWCCPSP
    extern UInt8 data_005E8DE0; // 3.0.1, set while an operand is not evaluated
#endif

    static PrepValue CPrep_ParseUnary(void) {
        PrepValue val;

        if (!notendofline()) {
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
            val.val = cint64_zero;
            val.is_unsigned = FALSE;
        } else {
            switch (plex()) {
                case '-':
                    val = CPrep_ParseUnary();
                    val.val = CMach_CalcIntMonadic(CPrep_GetPrepType(&val), '-', val.val);
                    return val;

                case '+':
                    val = CPrep_ParseUnary();
                    return val;

                case '!':
                    val = CPrep_ParseUnary();
                    CInt64_SetLong(&val.val, CInt64_IsZero(&val.val));
                    return val;

                case '~':
                    val = CPrep_ParseUnary();
                    val.val = CMach_CalcIntMonadic(CPrep_GetPrepType(&val), '~', val.val);
                    return val;

                case '(':
                    val = CPrep_ParseCond();
                    if (exprtk != ')') {
                        CPrep_Error(ERR_RPAREN_EXPECTED);
                        return val;
                    }
                    break;

                case TK_TRUE:
                    val.val = cint64_one;
                    val.is_unsigned = TRUE;
                    break;

                default:
                    CPrep_Error(ERR_EXPRESSION_SYNTAX_ERROR);
                case TK_FALSE:
                    val.val = cint64_zero;
                    val.is_unsigned = TRUE;
                    break;

                case TK_INTCONST:
                    val.val = tkintconst;
                    val.is_unsigned =
                        (tksize == IT_ULONGLONG ||
                         tksize == IT_ULONG ||
                         tksize == IT_UINT ||
                         tksize == IT_UCHAR);
                    break;

                case TK_IDENTIFIER:
                    val.val = cint64_zero;
                    val.is_unsigned = FALSE;
                    if (!strcmp("defined", tkidentifier->name)) {
                        macrocheck = FALSE;
                        if (!notendofline()) {
                            CPrep_Error(ERR_UNEXPECTED_END_LINE);
                            break;
                        }

                        if ((exprtk = plex()) == '(') {
                            if (!notendofline()) {
                                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                                macrocheck = TRUE;
                                break;
                            }

                            if (lexidentifier() != TK_IDENTIFIER) {
                                CPrep_Error(ERR_IDENTIFIER_EXPECTED);
                                macrocheck = TRUE;
                                break;
                            }

                            if (ismacroname3()) {
                                val.val = cint64_one;
                            }

                            if (!notendofline()) {
                                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                                macrocheck = TRUE;
                                break;
                            }

                            if (plex() != ')') {
                                CPrep_Error(ERR_RPAREN_EXPECTED);
                            }
                        } else if (exprtk == TK_IDENTIFIER) {
                            if (ismacroname3()) {
                                val.val = cint64_one;
                            }
                        } else {
                            CPrep_Error(ERR_IDENTIFIER_EXPECTED);
                        }

                        macrocheck = TRUE;
                    }
#if MWCCPSP
                    else if (!data_005E8DE0 && copts.warn_undefmacro) {
                        CPrep_WarningName(ERR_UNDEFINED_MACRO_IN_IF, tkidentifier->name);
                    }
#endif
#if MWCC_OLD_LATE
                    else if (!cprep_noeval && copts.warn_undefmacro) {
                        // 0x4424A8: message 427 (the enum stops before it)
                        CPrep_WarningName(427 - CError_ERR_SHIFT, tkidentifier->name);
                    }
#endif
                    break;
            }
        }

        if (notendofline()) {
            exprtk = plex();
        } else {
            exprtk = 0;
        }
        return val;
    }

    static PrepValue CPrep_ParseBinary(PrepValue * rhs, short precLimit) {
        PrepValue a;
        PrepValue b;
        short op;
        short prec;
        short newprec;
#if MWCC_OLD_LATE
        UInt8 saved;
#endif
#if MWCCPSP
        UInt8 saved;
#endif

        if (!rhs) {
            a = CPrep_ParseUnary();
        } else {
            a = *rhs;
        }

        while (1) {
            if (!(prec = GetPrec(op = exprtk))) {
                return a;
            }

            if (!notendofline()) {
                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                return a;
            }

#if MWCC_OLD_LATE
            // 3.0.1: the right operand of a decided && or || is not evaluated
            saved = cprep_noeval;
            if ((int)op == TK_LOGICAL_AND && CInt64_IsZero(&a.val)) {
                cprep_noeval = 1;
            }
            if ((int)op == TK_LOGICAL_OR && !CInt64_IsZero(&a.val)) {
                cprep_noeval = 1;
            }
#endif
#if MWCCPSP
            // 3.0.1: the right operand of a decided && or || is not evaluated
            saved = data_005E8DE0;
            if ((int)op == TK_LOGICAL_AND && CInt64_IsZero(&a.val)) {
                data_005E8DE0 = 1;
            }
            if ((int)op == TK_LOGICAL_OR && !CInt64_IsZero(&a.val)) {
                data_005E8DE0 = 1;
            }
            b = CPrep_ParseUnary();
            data_005E8DE0 = saved;
#else
        b = CPrep_ParseUnary();
#if MWCC_OLD_LATE
        cprep_noeval = saved;
#endif
#endif
            while (1) {
                if (exprtk == ')' || !notendofline()) {
                    if (b.is_unsigned) {
                        a.is_unsigned = TRUE;
                    }
                    a.val = CMach_CalcIntDiadic(CPrep_GetPrepType(&a), a.val, op, b.val);
                    return a;
                }

                if (!(newprec = GetPrec(exprtk))) {
                    CPrep_Error(ERR_EXPRESSION_SYNTAX_ERROR);
                    return a;
                }

                if (prec >= newprec) {
                    if (b.is_unsigned) {
                        a.is_unsigned = TRUE;
                    }
                    a.val = CMach_CalcIntDiadic(CPrep_GetPrepType(&a), a.val, op, b.val);
                    if (GetPrec(newprec) <= precLimit) {
                        return a;
                    }
                    break;
                } else {
                    b = CPrep_ParseBinary(&b, prec);
                }
            }
        }
    }

    static PrepValue CPrep_ParseCond(void) {
        PrepValue a;
        PrepValue b;
        PrepValue c;

        a = CPrep_ParseBinary(NULL, -1);
        if (exprtk == '?') {
            b = CPrep_ParseCond();
            if (!notendofline()) {
                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                return a;
            }
            if (exprtk != ':') {
                CPrep_Error(ERR_COLON_EXPECTED);
                return a;
            }
            if (!notendofline()) {
                CPrep_Error(ERR_UNEXPECTED_END_LINE);
                return a;
            }
            c = CPrep_ParseCond();
            a = !CInt64_IsZero(&a.val) ? b : c;
        }

        return a;
    }

    static void doevalconstexpr(void) {
        PrepValue v;

        macrocheck = TRUE;
        nlflag = FALSE;
        cprep_incondexpr = TRUE;
#if MWCC_OLD_LATE
        cprep_noeval = 0;
#endif
#if MWCCPSP
        data_005E8DE0 = 0;
#endif
        v = CPrep_ParseCond();
        if (exprtk) {
            CPrep_Error(ERR_EXPRESSION_SYNTAX_ERROR);
        }
        cprep_incondexpr = FALSE;
        if (nlflag) {
            CPrep_Error(ERR_UNEXPECTED_END_LINE);
        } else {
            goendofline();
        }
        tkintconst = v.val;
    }

    static void pushifstate(SInt16 state) {
        if (iflevel >= 64) {
            CPrep_Error(ERR_IF_NESTING_OVERFLOW);
#if MWCC_OLD
            return;
        }
#else
    } else {
#endif
        ifstack[iflevel].state = state;
        ifstack[iflevel].file = prep_file;
#if MWCCPSP
        // 3.0.1: inside a macro expansion, the position in the file
        ifstack[iflevel].pos = tokenstacklevel ? filestack[filesp]->pos : pos - prep_file_start;
#else
        ifstack[iflevel].pos = pos - prep_file_start;
#endif
        iflevel++;
    }
#if !MWCC_OLD
}
#endif

static void popifstate(void) {
    if (iflevel <= 0) {
        CPrep_Error(ERR_PREPROCESSOR_SYNTAX_ERROR);
    } else {
        switch (ifstack[iflevel - 1].state) {
            case IfState_Searching:
            case IfState_Done:
            case IfState_ElseDone:
                iflevel--;
                return;
        }

        iflevel--;
        if (iflevel > 0) {
            switch (ifstack[iflevel - 1].state) {
                case IfState_Searching:
                case IfState_Done:
                case IfState_ElseDone:
                    prepifskip();
            }
        }
    }
}

static void positiveif(void) {
    pushifstate(IfState_Active);
}

#if MWCCPSP
#pragma auto_inline off // 3.0.1 calls it (0x43B830)
#endif
static void negativeif(Boolean isFalse) {
    if (isFalse) {
        pushifstate(IfState_Searching);
        prepifskip();
    } else {
        pushifstate(IfState_Done);
    }
}
#if MWCCPSP
#pragma auto_inline reset
#endif

static void prepif(void) {
    if (iflevel > 0) {
        switch (ifstack[iflevel - 1].state) {
            case IfState_Searching:
            case IfState_Done:
            case IfState_ElseDone:
                skipendofline();
                negativeif(FALSE);
                return;
        }
    }

    doevalconstexpr();
    if (CInt64_IsZero(&tkintconst)) {
        negativeif(TRUE);
    } else {
        positiveif();
    }
}

static void prepifdef(void) {
    if (iflevel > 0) {
        switch (ifstack[iflevel - 1].state) {
            case IfState_Searching:
            case IfState_Done:
            case IfState_ElseDone:
                skipendofline();
                negativeif(FALSE);
                return;
        }
    }

    macrocheck = FALSE;
    if (!notendofline()) {
        CPrep_Error(ERR_UNEXPECTED_END_LINE);
        negativeif(TRUE);
        return;
    }

    if (lexidentifier() != TK_IDENTIFIER) {
        CPrep_Error(ERR_IDENTIFIER_EXPECTED);
        negativeif(TRUE);
        return;
    }

    macrocheck = TRUE;
    goendofline();
    if (ismacroname3()) {
        positiveif();
    } else {
        negativeif(TRUE);
    }
}

static void prepifndef(void) {
    if (iflevel > 0) {
        switch (ifstack[iflevel - 1].state) {
            case IfState_Searching:
            case IfState_Done:
            case IfState_ElseDone:
                skipendofline();
                negativeif(FALSE);
                return;
        }
    }

    macrocheck = FALSE;
    if (!notendofline()) {
        CPrep_Error(ERR_UNEXPECTED_END_LINE);
        negativeif(TRUE);
        return;
    }

    if (lexidentifier() != TK_IDENTIFIER) {
        CPrep_Error(ERR_IDENTIFIER_EXPECTED);
        negativeif(TRUE);
        return;
    }

    macrocheck = TRUE;
    goendofline();
    if (!ismacroname3()) {
        positiveif();
    } else {
        negativeif(TRUE);
    }
}

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-24)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1404)
#endif
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -10 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 8 // b151 asserts
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -2 // b95 asserts
#undef CError_B87_SHIFT
#define CError_B87_SHIFT -4 // b87 asserts
static void prepelif(void) {
    if (iflevel <= 0 ||
        ifstack[iflevel - 1].state == IfState_ElseActive ||
        ifstack[iflevel - 1].state == IfState_ElseDone) {
        CPrep_Error(ERR_PRECEDING_IF_MISSING);
        skipendofline();
        return;
    }

    switch (ifstack[iflevel - 1].state) {
        case IfState_Searching:
            doevalconstexpr();
            if (!CInt64_IsZero(&tkintconst)) {
                ifstack[iflevel - 1].state = IfState_Active;
            }
            return;
        case IfState_Done:
            skipendofline();
            return;
        case IfState_Active:
            ifstack[iflevel - 1].state = IfState_Done;
            skipendofline();
            prepifskip();
            return;
        default:
#if MWCCPSP
            CError_FATAL(7219);
#else
#if OLD_IS(OLD_233)
                CError_FATAL(5833);
#else
                CError_FATAL(5787);
#endif
#endif
    }
}
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 0
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#undef CError_B87_SHIFT
#define CError_B87_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-24)
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (1404)
#endif
#endif
#if MWCCPSP
#undef CError_B145_SHIFT
#define CError_B145_SHIFT -10 // b145 asserts
#undef CError_B119_SHIFT
#define CError_B119_SHIFT -21 // b119 asserts
#endif
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 8 // b151 asserts
#undef CError_B95_SHIFT
#define CError_B95_SHIFT -2 // b95 asserts
#undef CError_B87_SHIFT
#define CError_B87_SHIFT -4 // b87 asserts
static void prepelse(void) {
    if (iflevel <= 0 ||
#if MWCCPSP
        (int)ifstack[iflevel - 1].state == IfState_ElseActive ||
        (int)ifstack[iflevel - 1].state == IfState_ElseDone) {
#else
            ifstack[iflevel - 1].state == IfState_ElseActive ||
            ifstack[iflevel - 1].state == IfState_ElseDone) {
#endif
        CPrep_Error(ERR_PRECEDING_IF_MISSING);
        skipendofline();
        return;
    }

    if (!copts.ANSIstrict) {
        skipendofline();
    } else {
        goendofline();
    }

    switch (ifstack[iflevel - 1].state) {
        case IfState_Searching:
            ifstack[iflevel - 1].state = IfState_ElseActive;
            return;
        case IfState_Active:
            ifstack[iflevel - 1].state = IfState_ElseDone;
            prepifskip();
            return;
        case IfState_Done:
            ifstack[iflevel - 1].state = IfState_ElseDone;
            return;
        default:
#if MWCCPSP
            CError_FATAL(7257);
#else
#if OLD_IS(OLD_233)
                CError_FATAL(5871);
#else
                CError_FATAL(5825);
#endif
#endif
    }
}
#undef CError_B151_SHIFT
#define CError_B151_SHIFT 0
#undef CError_B95_SHIFT
#define CError_B95_SHIFT 0
#undef CError_B87_SHIFT
#define CError_B87_SHIFT 0
#if MWCC_OLD_LATE
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_OLD
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

static void prependif(void) {
    if (iflevel <= 0) {
        CPrep_Error(ERR_PRECEDING_IF_MISSING);
        skipendofline();
        return;
    }

    macrocheck = FALSE;
    if (!copts.ANSIstrict) {
        skipendofline();
    } else {
        goendofline();
    }

    macrocheck = TRUE;
    popifstate();
}

static void prepifskip(void) {
    TStreamElement ts;
    short t;

    while (iflevel > 0) {
        switch (ifstack[iflevel - 1].state) {
            case IfState_Searching:
            case IfState_Done:
            case IfState_ElseDone:
restart:
                t = prepskipnextchar();
                pos = nextcharpos;
                switch (t) {
                    case 0:
                        if (tokenstacklevel > 0) {
                            poptokenseq();
                        } else if (tokenstacklevel > 0 || pos >= prep_file_end) {
                            if (filesp > 0) {
                                popfile();
                            } else {
                                was_prep_error = FALSE;
                                ts.tokenfile = ifstack[iflevel - 1].file;
                                ts.tokenoffset = ifstack[iflevel - 1].pos;
                                CError_SetErrorToken(&ts);
                                CError_ErrorTerm(ERR_UNTERMINATED_IF_MACRO);
                                iflevel = 0;
                                return;
                            }
                        } else {
                            CPrep_Error(ERR_ILLEGAL_TOKEN);
                        }
                        goto restart;
                    case 13:
                        newline();
                        goto restart;
                    case '"':
                        skipendoflinematch((StringPtr)pos, '"');
                        goto restart;
                    case '\'':
                        skipendoflinematch((StringPtr)pos, '"');
                        goto restart;
                    case '#':
                        t = prepskipnextchar();
                        pos = nextcharpos;
                        switch (t) {
                            case 13:
                                goto restart;
                            case 0:
                                CPrep_Error(ERR_UNEXPECTED_END_FILE);
                            default:
                                pos = ReadIdentifier(pos - 1);
                                if (!strcmp("if", tkidentifier->name)) {
                                    prepif();
                                } else if (!strcmp("ifdef", tkidentifier->name)) {
                                    prepifdef();
                                } else if (!strcmp("ifndef", tkidentifier->name)) {
                                    prepifndef();
                                } else if (!strcmp("elif", tkidentifier->name)) {
                                    prepelif();
                                } else if (!strcmp("else", tkidentifier->name)) {
                                    prepelse();
                                } else if (!strcmp("endif", tkidentifier->name)) {
                                    prependif();
                                } else {
                                    skipendofline();
                                    goto restart;
                                }
                        }
                        break;
                    default:
                        skipendofline();
                        goto restart;
                }
                break;
            case IfState_ElseActive:
            default:
                return;
        }
    }
}

void preprocessor(void) {
    short t;

    gDirectiveStart = pos - prep_file_start;
    t = prepskipnextchar();
    pos = nextcharpos;

    switch (t) {
        case 0:
            CPrep_Error(ERR_UNEXPECTED_END_FILE);
#if V301_SINCE(120)
            return; // 3.0.1: case 13 handles the newline now (not yet in b119)
#endif
        case 13:
#if V301_SINCE(120)
            newline();
#endif
            return;
    }

    pos = ReadIdentifier(pos - 1);
    if (!strcmp("define", tkidentifier->name)) {
        CPrep_Define();
        macrocheck = TRUE;
        return;
    }
    if (!strcmp("undef", tkidentifier->name)) {
        prepundefine();
        macrocheck = TRUE;
        return;
    }
    if (!strcmp("include", tkidentifier->name)) {
        prepinclude(FALSE);
        macrocheck = TRUE;
        return;
    }
    if (!strcmp("line", tkidentifier->name)) {
        prepline();
        macrocheck = TRUE;
        return;
    }
    if (!strcmp("error", tkidentifier->name)) {
        CPrep_Error(ERR_PREPROCESSOR_ERROR_DIRECTIVE);
        CError_ResetErrorSkip();
        skipendofline();
        macrocheck = TRUE;
        return;
    }
    if (!strcmp("pragma", tkidentifier->name)) {
        preppragma();
        macrocheck = TRUE;
        return;
    }
    if (!copts.ANSIstrict) {
        if (!strcmp("warning", tkidentifier->name)) {
#if MWCCPSP || MWCC_OLD_LATE
            // 3.0.1 (b52 0x443169): #warning stays a warning under warning_errors
            char save = copts.warningerrors;
            copts.warningerrors = FALSE;
            CPrep_Warning(ERR_PREPROCESSOR_WARNING_DIRECTIVE);
            copts.warningerrors = save;
#else
                CPrep_Warning(ERR_PREPROCESSOR_WARNING_DIRECTIVE);
#endif
            skipendofline();
            macrocheck = TRUE;
            return;
        }
        if (!strcmp(tkidentifier->name, "ident")) {
            skipendofline();
            macrocheck = TRUE;
            return;
        }
    }
    if (!strcmp("if", tkidentifier->name)) {
        macrocheck = TRUE;
        prepif();
        return;
    }
    if (!strcmp("ifdef", tkidentifier->name)) {
        macrocheck = TRUE;
        prepifdef();
        return;
    }
    if (!strcmp("ifndef", tkidentifier->name)) {
        macrocheck = TRUE;
        prepifndef();
        return;
    }
    if (!strcmp("elif", tkidentifier->name)) {
        macrocheck = TRUE;
        prepelif();
        return;
    }
    if (!strcmp("else", tkidentifier->name)) {
        macrocheck = TRUE;
        prepelse();
        return;
    }
    if (!strcmp("endif", tkidentifier->name)) {
        macrocheck = TRUE;
        prependif();
        return;
    }
#if MWCCPSP
    if (!copts.ANSIstrict) {
#else
#if MWCC_OLD
        if (COPTS_X.objective_c || !copts.ANSIstrict) {
#else
        if (copts.objective_c || !copts.ANSIstrict) {
#endif
#endif
        if (!strcmp("import", tkidentifier->name)) {
            prepinclude(TRUE);
            macrocheck = TRUE;
            return;
        }
    }
#if MWCCPSP
    // 3.0.1: in assembler with '#' comments an unknown directive is a comment
    if (in_assembler && copts.asmpoundcomment) {
        skipendofline();
        macrocheck = TRUE;
        return;
    }
#endif
#if !OLD_IS(OLD_233) // 2.3.3 (0x445995) skips an unknown directive silently
    CPrep_Error(ERR_UNDEFINED_PREPROCESSOR_DIRECTIVE);
#endif
    skipendofline();
    macrocheck = TRUE;
}

SInt32 CPrep_BrowserTokenOffset(FileOffsetInfo* foi) {
#if OLD_IS(OLD_233) // no token offset in 2.3.3's FileOffsetInfo
    return 0;
#else
        return foi->tokenoffset;
#endif
}

SInt32 CPrep_BrowserFileOffset(void) {
    if (ts_first < ts_current) {
        return ts_current[-1].tokenoffset + 1;
    } else if (tokenstacklevel) {
        return tokenstack[0].pos - filestack[filesp]->textbuffer;
    } else {
        return pos - filestack[filesp]->textbuffer;
    }
}

#if MWCC_ARM
Boolean CPrep_FileRecordsBrowseInfo(CPrepFileInfo* file) {
    PrepFile* f = (PrepFile*)file;

    return f && f->kind == PREPFILE_FILE && f->recordbrowseinfo;
}
#endif

void CPrep_BrowserFilePosition(CPrepFileInfo** fileinfo, SInt32* offset) {
    CPrepFileInfo* file;

    if (ts_first < ts_current) {
        file = ts_current[-1].tokenfile;
        *offset = ts_current[-1].tokenoffset + 1;
    } else {
        file = filestack[filesp];
        if (tokenstacklevel) {
            *offset = tokenstack[0].pos - filestack[filesp]->textbuffer;
        } else {
            *offset = pos - filestack[filesp]->textbuffer;
        }
    }

    if (file && file->fileID > 0 && (file->recordbrowseinfo || gForceSourceLoc)) {
        *fileinfo = file;
    } else {
        *fileinfo = NULL;
        *offset = 0;
    }
}

CPrepFileInfo* CPrep_BrowserCurrentFile(void) {
    return prep_file;
}
#if MWCCPSP

#endif
#if MWCCPSP
// 3.0.1: the #include chain for a diagnostic (copts.show_error_filestack),
// innermost first, one "\t<file>:<line>" per line; NULL at top level
char* func_0043FFC0(void) {
    char buf[0x108];
    GList gl;
    int i;
    char* result;

    if (filesp <= 1) {
        return NULL;
    }
    if (InitGList(&gl, 0x100)) {
        return NULL;
    }

    for (i = filesp - 1; i >= 0; i--) {
        snprintf(
            buf,
            sizeof(buf),
            "\t%s:%d%s",
            func_004393A0(&filestack[i]->textfile),
            filestack[i]->linenumber,
            (i > 0) ? "\n" : ""
        );
        AppendGListData(&gl, buf, strlen(buf));
    }

    AppendGListByte(&gl, 0);
    ShrinkGList(&gl);
    LockGList(&gl);
    result = galloc(gl.size);
    memcpy(result, *gl.data, gl.size);
    UnlockGList(&gl);
    FreeGList(&gl);
    return result;
}
#endif

#if MWCC_ARM
// mwccarm b137 0x46A2E0..0x46AD90: the compiler's entry (b137_func_0046AB60, from MWC_main) and its
// helpers, the tail of b137's CPrep.c. 3.0.1's C_Compiler is split up: setup and cleanup, the
// preprocessor's file push (the new lexer), the parse, the outputs (object, precompiled header,
// preprocessed text, the IR object) and the -compilestats report. The helper names are ours.

typedef struct COptsB137 {
    UInt8 bytes[0x26A];
} COptsB137; // b137's copts is 0x26A bytes; ours keeps 3.0.1's unplaced fields after them
#define COPTS_SAVE() (*(COptsB137*)coptssave = *(COptsB137*)&copts)

extern UInt32 b137_data_0063A818; // ticks: the compile's start
extern UInt32 b137_data_0063BAC0; // ticks: phase marks for -compilestats
extern UInt32 b137_data_0063A1D4;
extern UInt32 b137_data_0063A140;
extern UInt32 b137_data_0063A1B8; // ticks: the compile's end
extern void* b137_data_0063A7A4;
extern COSFileSpec*
    b137_data_0063A2B0; // an alternate source: a file to compile instead of the text
extern UInt8 b137_data_00646535;
extern UInt8 b137_data_0064642D; // the preprocessor panel's pchUsesPrefixText (CCompilerARM.c)
extern void* b137_data_00607498; // the warnings #pragma warning turned off (ArmWarningSave)
extern jmp_buf b137_data_00630DB8;
extern SInt32 b137_data_0063A120; // errors the message table counted (Messages.c)
extern void* b137_data_0063A730; // the message table (MWC_main)
extern void b137_func_004F40F0(void);
extern void b137_func_004F4100(void);
extern void b137_func_004F3830(void);
extern Boolean lexer_push_string(
    const char* name,
    const char* text,
    SInt32 length,
    UInt8 encoding,
    const TStreamPos* pos,
    UInt8 notline,
    UInt8 unk25,
    PrepFile** out
); // CPrepLexer.c
extern PrepFile* b137_data_0063BAF0; // the prefix text's file (lexer_push_string)
extern void b137_func_00467240(SInt16 error, const char* arg);
extern Boolean b137_func_004D58B0(const char* name, Boolean a, Boolean b, Boolean c, Boolean d);
extern void b137_func_004F3B20(void);
extern Boolean b137_func_0044FC30(void);
extern void b137_func_0044FBE0(void);
extern Boolean b137_func_004EF880(const char* text, SInt32 size);
extern SInt32 b137_func_00441FE0(void);
extern void b137_func_00474700(void* messages, SInt32 a, SInt32 b, const char* format, ...);
extern void m601_initialize(void);
extern void PointerAnalysis_Cleanup(void);
extern CWMemHandle COS_DetachHandle(Handle* handle);
extern int COS_FileDelete(const COSFileSpec* spec);
extern const char* COS_FileGetPath(const COSFileSpec* spec);
extern const char* COS_GetFileExtension(const char* path);
extern const char* COS_GetErrorText(int err);
extern void ObjGen_CodeCleanup(void);

// 0x46A230: the preprocessor panel's prefix text, as the first file
static void C_Compiler_PushPrefixText(void) {
    char* text;

    b137_data_0063BAF0 = 0;
    if ((!cparamblkptr->precompile || b137_data_0064642D) &&
        !(cparamblkptr->stage10 && cparamblkptr->preprocess) &&
        cparams.prefixtext &&
        !CWLockMemHandle(cparams.context, cparams.prefixtext, 0, (void**)&text) &&
        *text) {
        lexer_push_string(
            "(C-C++ Preprocessor Panel)", text, strlen(text), 0, NULL, 0, 0, &b137_data_0063BAF0
        );
    }
}

// 0x46A2E0
static Boolean C_Compiler_Init(void) {
    CInt64_Init();
    b137_data_0063A818 = 0;
    b137_data_0063BAC0 = 0;
    b137_data_0063A1D4 = 0;
    b137_data_0063A140 = 0;
    cprep_packstackp = 128;
    b137_data_0063A7A4 = NULL;
    cprep_nomem_exit = FALSE;
    if (CWDisplayLines(cparamblkptr->context, 0) != cwNoErr) {
        return 0;
    }
    linetick = COS_GetTicks() + 5;
    CPrep_SetDefaultOptions();
    coptssave = NULL;
    b137_data_0063A2B0 = NULL;
    b137_data_00646535 = 0;
    if (initheaps(&CError_NoMem)) {
        releaseheaps();
        cprep_nomem_exit = TRUE;
        return 0;
    }
    return 1;
}

// 0x46A390
static void C_Compiler_Exit(void) {
    coptssave = NULL;
    if (cprep_nomem_exit) {
        CompilerGetCString(7, string);
        CWReportMessage(cparamblkptr->context, NULL, string, NULL, messagetypeError, 0);
    }
}

// 0x46A3D0
static void C_Compiler_Setup(Boolean output) {
    InitNameHash();
    setupprep();
    CParser_Setup();
    m601_initialize();
    b137_func_004F40F0();
    ObjGen_Setup();
    IRO_InitializeAllocators();
    BackEnd_ResetMacros();
    PointerAnalysis_Setup();
    CBrowse_Setup(cparamblkptr);
    if (preprocessing_only && output) {
        b137_func_004F3830();
    }
}

// 0x46A430: -compilestats
static void C_Compiler_Stats(void) {
    if (!anyerrors && copts.compilestats) {
        b137_func_00474700(
            b137_data_0063A730, 0, 0, "File: '%u'", preprocessor_get_mainfile()->name->name
        );
        if (b137_data_0063A140) {
            b137_func_00474700(
                b137_data_0063A730,
                0,
                0,
                "    Total Time: %i ticks / IPA Inliner: %i ticks / IPA Optimizer: %i ticks / BE/IRO: %i ticks",
                b137_data_0063A1B8 - b137_data_0063A818,
                b137_data_0063A1D4 - b137_data_0063BAC0,
                b137_data_0063A140 - b137_data_0063A1D4,
                b137_data_0063A1B8 - b137_data_0063A140
            );
        } else {
            b137_func_00474700(
                b137_data_0063A730,
                0,
                0,
                "    Total Time: %i ticks",
                b137_data_0063A1B8 - b137_data_0063A818
            );
        }
        b137_func_00474700(
            b137_data_0063A730,
            0,
            0,
            "    All heaps: %i bytes / gheap: %i bytes",
            CTool_TotalHeapSize(),
            b137_func_00441FE0()
        );
    }
}

// 0x46A510
static void C_Compiler_Cleanup(void) {
    b137_data_0063A1B8 = COS_GetTicks();
    C_Compiler_Stats();
    CParser_Cleanup();
    CleanupPrecompiler();
    b137_func_004F4100();
    ObjGen_Cleanup();
    ObjGen_CodeCleanup();
    PointerAnalysis_Cleanup();
    IRO_TerminateAllocators();
    cleanupprep();
    CBrowse_Cleanup(cparamblkptr);
}

// 0x46A560: the main file and the prefix file
static void C_Compiler_PushMainFile(void) {
    PrepFile* mainfile;

    mainfile = preprocessor_get_mainfile();
    if (!lexer_push_file(mainfile, 0, 1, NULL)) {
        b137_func_00467240(0x149, mainfile->name->name);
        longjmp(errorreturn, -1);
    }
    if (copts.oldprefixname[0] &&
        !b137_func_004D58B0((const char*)copts.oldprefixname, 0, 0, 0, 0)) {
        b137_func_00467240(0x16E, (const char*)copts.oldprefixname);
    }
    C_Compiler_PushPrefixText();
}

// 0x46A5D0: the alternate source, or the text the shell gave
static void C_Compiler_PushSource(void) {
    PrepFile* file;

    if (b137_data_0063A2B0) {
        if ((file = preprocessor_lookup_file(
                 GetHashNameNodeExport(COS_FileGetPath(b137_data_0063A2B0)), 0, NULL, 0, 0
             )) &&
            lexer_push_file(file, 0, 0, NULL)) {
            return;
        }
        longjmp(errorreturn, -1);
    }
    if ((file = preprocessor_new_string(
             GetHashNameNodeExport(func_004393A0(&cparamblkptr->sourcefile)),
             2,
             *pplist.data,
             pplist.size,
             NULL
         )) &&
        lexer_push_file(file, 1, 0, NULL)) {
        return;
    }
    longjmp(errorreturn, -1);
}

// 0x46A680: preprocess only
static void C_Compiler_Preprocess(Boolean dump) {
    if (!coptssave) {
        coptssave = galloc(sizeof(COptsB137));
    }
    COPTS_SAVE();
    coptpushs = NULL;
    coptpush = NULL;
    b137_data_00607498 = 0;
    if (dump) {
        copts.line_prepdump = 1;
        copts.fullpath_prepdump = 1;
        copts.space_prepdump = 1;
        copts.pragma_prepdump = 1;
        copts.simple_prepdump = 0;
    }
    C_Compiler_PushMainFile();
    b137_func_004F3B20();
    lexer_pop();
}

// 0x46A760: the options as they were before preprocessing
static void C_Compiler_RestoreOptions(void) {
    *(COptsB137*)&copts = *(COptsB137*)coptssave;
    coptpushs = NULL;
    coptpush = NULL;
    b137_data_00607498 = 0;
}

// 0x46A7E0: the parse
static void C_Compiler_Parse(Boolean preprocessed) {
    if (b137_func_0044FC30()) {
        return;
    }
    if (!coptssave) {
        coptssave = galloc(sizeof(COptsB137));
    }
    COPTS_SAVE();
    coptpushs = NULL;
    coptpush = NULL;
    b137_data_00607498 = 0;
    if (preprocessed) {
        C_Compiler_PushSource();
    } else {
        C_Compiler_PushMainFile();
    }
    cparser();
    lexer_pop();
}

// 0x46A8C0: the preprocessed text, to the shell
static Boolean C_Compiler_StorePreprocessed(void) {
    COSFileRef ref;
    void* ptr;
    SInt32 size;
    CWMemHandle handle;
    int err;

    cparamblkptr->object.browsedata = NULL;
    cparamblkptr->object.objectdata = NULL;
    if (CWUserBreak(cparamblkptr->context)) {
        FreeGList(&pplist);
        b137_data_0063A2B0 = NULL;
        return 1;
    }
    if (!b137_data_0063A2B0) {
        if (pplist.data) {
            ShrinkGList(&pplist);
            cparamblkptr->object.objectdata = COS_DetachHandle((Handle*)&pplist);
        } else {
            FreeGList(&pplist);
        }
        return 1;
    }
    ref = 0;
    handle = NULL;
    if (!(err = COS_FileOpen(b137_data_0063A2B0, &ref)) && !(err = COS_FileGetSize(ref, &size))) {
        err = 8;
        if (CWAllocMemHandle(cparamblkptr->context, size ? size : 1, 0, &handle) == cwNoErr &&
            CWLockMemHandle(cparamblkptr->context, handle, 0, &ptr) == cwNoErr &&
            !(err = COS_FileRead(ref, ptr, size))) {
            COS_FileClose(ref);
            cparamblkptr->object.objectdata = handle;
            COS_FileDelete(b137_data_0063A2B0);
            return 1;
        }
    }
    CWFreeMemHandle(cparamblkptr->context, handle);
    COS_FileClose(ref);
    CError_SetNullErrorToken();
    CError_Error(0x165, COS_FileGetPath(b137_data_0063A2B0), COS_GetErrorText(err));
    return 0;
}

// 0x46AAA0
static Boolean C_Compiler_WritePrecompiled(void) {
    if (anyerrors) {
        return 0;
    }
    CBrowse_Finish(cparamblkptr);
    PrecompilerWrite();
    return 1;
}

// 0x46AAD0
static Boolean C_Compiler_WriteObject(void) {
    if (anyerrors) {
        return 0;
    }
    ObjGen_Finish();
    CBrowse_Finish(cparamblkptr);
    return 1;
}

// 0x46AB00: an IR object (".irobj"): set up and write the object straight away
static Boolean C_Compiler_IRObject(void) {
    Boolean result;

    if (setjmp(errorreturn)) {
        result = 0;
    } else {
        InitNameHash();
        setupprep();
        CParser_Setup();
        m601_initialize();
        b137_func_004F40F0();
        ObjGen_Setup();
        ObjGen_Finish();
        result = 1;
    }
    ObjGen_Cleanup();
    ObjGen_CodeCleanup();
    cleanupprep();
    CParser_Cleanup();
    return result;
}

// 0x46AB60: the compiler, for one file (MWC_main)
UInt8 b137_func_0046AB60(CompilerLinkerParamBlk* params) {
    Boolean result;

    if (!C_Compiler_Init()) {
        return 0;
    }
    b137_data_0063A818 = COS_GetTicks();
    result = 0;
    switch (params->request) {
        case reqCompile:
            if (!strcmp(COS_GetFileExtension(COS_FileGetPath(&params->sourcefile)), ".irobj") ||
                b137_func_004EF880(params->sourcetext, params->sourcetextsize)) {
                return C_Compiler_IRObject();
            }
            if (!setjmp(errorreturn)) {
                setjmp(b137_data_00630DB8);
                if (b137_data_00646535) {
                    result = 1;
                } else {
                    result = 0;
                }
                if (result) {
                    preprocessing_only = 1;
                } else {
                    preprocessing_only = params->preprocess;
                }
                C_Compiler_Setup(1);
                if (preprocessing_only) {
                    C_Compiler_Preprocess(result);
                    if (!anyerrors && result) {
                        C_Compiler_Setup(0);
                        preprocessing_only = params->preprocess;
                        C_Compiler_RestoreOptions();
                    }
                }
                if (!anyerrors && !params->preprocess) {
                    preprocessing_only = 0;
                    C_Compiler_Parse(result);
                }
                anyerrors |= b137_data_0063A120 > 0;
                if (params->precompile == 1 && !params->preprocess) {
                    result = C_Compiler_WritePrecompiled();
                } else if (!params->preprocess) {
                    result = C_Compiler_WriteObject();
                } else {
                    result = 1;
                }
            }
            CWDisplayLines(params->context, lexer_getlines());
            if (params->preprocess) {
                C_Compiler_StorePreprocessed();
            }
            C_Compiler_Cleanup();
            params->object.compiledlines = lexer_getlines();
            break;
        case -20:
        case -17:
        case -16:
            if (!setjmp(errorreturn)) {
                C_Compiler_Setup(1);
                anyerrors |= b137_data_0063A120 > 0;
                result = !anyerrors;
            }
            C_Compiler_Cleanup();
            break;
        case -14:
            if (!setjmp(errorreturn)) {
                copts.filesyminfo = 1;
                C_Compiler_Setup(1);
                b137_func_0044FBE0();
                anyerrors |= b137_data_0063A120 > 0;
                result = !anyerrors;
            }
            C_Compiler_Cleanup();
            break;
    }
    C_Compiler_Exit();
    return result;
}
#endif

#if MWCC_ARM
// ---- b137's pragmas (0x467280 .. 0x467AB8, 0x4699D0): a table of the pragmas (0x5DD656), each an
// option (a copts byte set by on/off/reset) or a routine of its own, found by a hash of its name

#define PRAGMA_LIST 0x2000 // on/off/reset/list (the cfm export pragmas)
#define PRAGMA_IGNORED 0x4000 // known, not taken (an unknown pragma's warning)
#define PRAGMA_NOEXPAND 0x800 // its arguments' macros are not expanded
#define PRAGMA_NOPREPROCESS 0x400 // skipped when preprocessing only
#define PRAGMA_GLOBALSCOPE 0x200 // only before any declaration
#define PRAGMA_CONFIGURE 0x8000 // the machine is configured again after it

typedef struct CPrepPragma {
    const char* name;
    SInt16 offset; // +4: its copts byte (-1 none)
    SInt16 flags; // +6: PRAGMA_*
    Boolean (*handler)(struct CPrepPragma* pragma); // +8: NULL: on/off/reset of the copts byte
    void (*unkC)(void); // +0xC
} CPrepPragma;

typedef struct CPrepPragmaLink {
    CPrepPragma* pragma;
    struct CPrepPragmaLink* next;
} CPrepPragmaLink;

#define COPT_OFFSET(field) ((SInt16)offsetof(CompilerLinkerOptions, field))

extern Boolean b137_func_00467AC0(struct CPrepPragma* pragma);
static Boolean arm_pragma_unused(struct CPrepPragma* pragma);
extern Boolean b137_func_00467E90(struct CPrepPragma* pragma);
extern Boolean b137_func_00467F00(struct CPrepPragma* pragma);
extern Boolean b137_func_00467F70(struct CPrepPragma* pragma);
extern Boolean b137_func_00467F90(struct CPrepPragma* pragma);
static Boolean arm_pragma_push(struct CPrepPragma* pragma);
static Boolean arm_pragma_pop(struct CPrepPragma* pragma);
extern Boolean b137_func_004682B0(struct CPrepPragma* pragma);
extern Boolean b137_func_00468310(struct CPrepPragma* pragma);
static Boolean arm_pragma_optimization_level(struct CPrepPragma* pragma);
static Boolean arm_pragma_ipa(struct CPrepPragma* pragma);
static Boolean arm_pragma_options(struct CPrepPragma* pragma);
static Boolean arm_pragma_warning(struct CPrepPragma* pragma);
static Boolean arm_pragma_template_depth(struct CPrepPragma* pragma);
static Boolean arm_pragma_inline_depth(struct CPrepPragma* pragma);
static Boolean arm_pragma_inline_max_size(struct CPrepPragma* pragma);
static Boolean arm_pragma_inline_max_total_size(struct CPrepPragma* pragma);
static Boolean arm_pragma_inline_max_auto_size(struct CPrepPragma* pragma);
extern Boolean b137_func_00468410(struct CPrepPragma* pragma);
extern Boolean b137_func_004684D0(struct CPrepPragma* pragma);
extern Boolean b137_func_00468590(struct CPrepPragma* pragma);
extern Boolean b137_func_00468650(struct CPrepPragma* pragma);
extern Boolean b137_func_00468690(struct CPrepPragma* pragma);
extern Boolean b137_func_004686E0(struct CPrepPragma* pragma);
extern Boolean b137_func_00468B50(struct CPrepPragma* pragma);
extern Boolean b137_func_00468CD0(struct CPrepPragma* pragma);
extern Boolean b137_func_00468D40(struct CPrepPragma* pragma);
extern Boolean b137_func_004914D0(struct CPrepPragma* pragma);
extern Boolean b137_func_00491520(struct CPrepPragma* pragma);
extern Boolean b137_func_004B7CE0(struct CPrepPragma* pragma);
extern Boolean b137_func_004B80F0(struct CPrepPragma* pragma);
extern Boolean b137_func_004B8280(struct CPrepPragma* pragma);
extern Boolean b137_func_004B8390(struct CPrepPragma* pragma);
extern Boolean b137_func_004B84E0(struct CPrepPragma* pragma);
extern Boolean b137_func_004B85F0(struct CPrepPragma* pragma);
extern Boolean b137_func_004C9D00(struct CPrepPragma* pragma);
extern Boolean b137_func_004E6440(struct CPrepPragma* pragma);
extern Boolean b137_func_004E6470(struct CPrepPragma* pragma);
extern Boolean b137_func_004E64D0(struct CPrepPragma* pragma);
extern Boolean b137_func_004F01B0(struct CPrepPragma* pragma);
extern Boolean b137_func_004F1430(struct CPrepPragma* pragma);
extern Boolean b137_func_004F1670(struct CPrepPragma* pragma);
extern Boolean b137_func_004F1A70(struct CPrepPragma* pragma);
extern Boolean b137_func_004F1BD0(struct CPrepPragma* pragma);
extern void b137_func_00467570(void);
extern void b137_func_004675D0(void);
extern void b137_func_004675F0(void);
extern void b137_func_00467620(void);
extern void b137_func_00467630(void);
extern void b137_func_004F19F0(void);
extern void b137_func_004F1A10(void);
extern void b137_func_004F1CA0(void);

// 0x5DD656
static CPrepPragma cprep_pragmas[] = {
    {"little_endian", COPT_OFFSET(littleendian), 0x4000, NULL, NULL},
    {"longlong", COPT_OFFSET(longlong), 0x0000, NULL, NULL},
    {"debug_listing", COPT_OFFSET(debuglisting), 0x0000, NULL, NULL},
    {"debuglisting", COPT_OFFSET(debuglisting), 0x0000, NULL, NULL},
    {"debugmode", -1, 0x0000, b137_func_004F1A70, NULL},
    {"opt_usedef_mem_limit", -1, 0x0000, b137_func_004F1BD0, b137_func_004F1CA0},
    {"opt_defuse_mem_limit", -1, 0x0000, b137_func_004F1BD0, b137_func_004F1CA0},
    {"codegen_statistics", -1, 0x0000, b137_func_004F1430, b137_func_004F19F0},
    {"instruction_statistics", -1, 0x0000, b137_func_004F1670, b137_func_004F1A10},
    {"interworking", COPT_OFFSET(interworking), 0x0000, NULL, NULL},
    {"PIC", COPT_OFFSET(PIC), 0x0000, NULL, NULL},
    {"PID", COPT_OFFSET(PID), 0x0000, NULL, NULL},
    {"ASHLA", COPT_OFFSET(ASHLA), 0x0000, NULL, NULL},
    {"dead_stripping", COPT_OFFSET(dead_stripping), 0x0000, NULL, NULL},
    {"debuglisting", COPT_OFFSET(unk022), 0x0000, NULL, NULL},
    {"thumb", COPT_OFFSET(thumb), 0x0000, NULL, NULL},
    {"profile", COPT_OFFSET(profile), 0x0000, NULL, NULL},
    {"stack_alloc_vla", COPT_OFFSET(stack_alloc_vla), 0x0000, NULL, NULL},
    {"define_section", -1, 0x0000, b137_func_004B7CE0, NULL},
    {"section", -1, 0x0000, b137_func_004B80F0, NULL},
    {"avoid_byte", -1, 0x0000, b137_func_004B8280, NULL},
    {"allow_byte", -1, 0x0000, b137_func_004B8390, NULL},
    {"warn_byte", -1, 0x0000, b137_func_004B84E0, NULL},
    {"generic_symbol_names", -1, 0x0000, b137_func_004B85F0, NULL},
    {"big_switch", COPT_OFFSET(big_switch), 0x0000, NULL, NULL},
    {"pace_native_object", COPT_OFFSET(pace_native_object), 0x0000, NULL, NULL},
    {"armlet_callback", COPT_OFFSET(armlet_callback), 0x0000, NULL, NULL},
    {"pace_native_callback", COPT_OFFSET(armlet_callback), 0x0000, NULL, NULL},
    {"keepcomments", COPT_OFFSET(keepcomments), 0x0000, NULL, NULL},
    {"trigraphs", COPT_OFFSET(trigraphs), 0x8000, NULL, NULL},
    {"multibyteaware", COPT_OFFSET(multibyteaware), 0x8000, NULL, NULL},
    {"dollar_identifiers", COPT_OFFSET(dollar_identifiers), 0x8000, NULL, NULL},
    {"srcrelincludes", COPT_OFFSET(srcrelincludes), 0x0000, NULL, NULL},
    {"flat_include", COPT_OFFSET(flat_include), 0x0000, NULL, NULL},
    {"syspath_once", COPT_OFFSET(syspath_once), 0x0000, NULL, NULL},
    {"always_import", COPT_OFFSET(always_import), 0x0000, NULL, NULL},
    {"warn_filenamecaps", COPT_OFFSET(warn_filenamecaps), 0x0000, NULL, NULL},
    {"warn_filenamecaps_system", COPT_OFFSET(warn_filenamecaps_system), 0x0000, NULL, NULL},
    {"fullpath_file", COPT_OFFSET(fullpath_file), 0x0000, NULL, NULL},
    {"simple_prepdump", COPT_OFFSET(simple_prepdump), 0x0000, NULL, NULL},
    {"line_prepdump", COPT_OFFSET(line_prepdump), 0x0000, NULL, NULL},
    {"fullpath_prepdump", COPT_OFFSET(fullpath_prepdump), 0x0000, NULL, NULL},
    {"space_prepdump", COPT_OFFSET(space_prepdump), 0x0000, NULL, NULL},
    {"macro_prepdump", COPT_OFFSET(macro_prepdump), 0x0000, NULL, NULL},
    {"longlong_prepeval", COPT_OFFSET(longlong_prepeval), 0x0000, NULL, NULL},
    {"asmsemicolcomment", COPT_OFFSET(asmsemicolcomment), 0x0000, NULL, NULL},
    {"asmpoundcomment", COPT_OFFSET(asmpoundcomment), 0x0000, NULL, NULL},
    {"warn_undefmacro", COPT_OFFSET(warn_undefmacro), 0x0000, NULL, NULL},
    {"multibyteaware_preserve_literals",
     COPT_OFFSET(multibyteaware_preserve_literals),
     0x0000,
     NULL,
     NULL},
    {"msg_show_lineref", COPT_OFFSET(msg_show_lineref), 0x0000, NULL, NULL},
    {"msg_show_realref", COPT_OFFSET(msg_show_realref), 0x0000, NULL, NULL},
    {"pragma_prepdump", COPT_OFFSET(pragma_prepdump), 0x0000, NULL, NULL},
    {"warn_illtokenpasting", COPT_OFFSET(warn_illtokenpasting), 0x0000, NULL, NULL},
    {"new_textloading", COPT_OFFSET(new_textloading), 0x1000, NULL, NULL},
    {"filestack_show_fullpath", COPT_OFFSET(filestack_show_fullpath), 0x0000, NULL, NULL},
    {"allow_macro_redefs", COPT_OFFSET(allow_macro_redefs), 0x0000, NULL, NULL},
    {"asm_accept_unterm_quote", COPT_OFFSET(asm_accept_unterm_quote), 0x0000, NULL, NULL},
    {"showmessagenumber", COPT_OFFSET(showmessagenumber), 0x0000, NULL, NULL},
    {"warning_errors", COPT_OFFSET(warningerrors), 0x0000, NULL, NULL},
    {"maxerrorcount", -1, 0x0000, b137_func_00468B50, NULL},
    {"suppress_warnings", COPT_OFFSET(supress_warnings), 0x0000, NULL, NULL},
    {"cplusplus", COPT_OFFSET(cplusplus), 0x0000, NULL, NULL},
    {"ecplusplus", COPT_OFFSET(ecplusplus), 0x0000, NULL, NULL},
    {"ARM_scoping", COPT_OFFSET(ARMscoping), 0x0000, NULL, NULL},
    {"require_prototypes", COPT_OFFSET(checkprotos), 0x0000, NULL, NULL},
    {"error_on_missingprotos", COPT_OFFSET(error_on_missingprotos), 0x0000, NULL, NULL},
    {"only_std_keywords", COPT_OFFSET(onlystdkeywords), 0x0000, NULL, NULL},
    {"enumsalwaysint", COPT_OFFSET(enumsalwaysint), 0x0000, NULL, NULL},
    {"ANSI_strict", COPT_OFFSET(ANSIstrict), 0x0000, NULL, NULL},
    {"mpwc_relax", COPT_OFFSET(mpwc_relax), 0x0000, NULL, NULL},
    {"mpwc_newline", COPT_OFFSET(mpwc_newline), 0x0000, NULL, NULL},
    {"ignore_oldstyle", COPT_OFFSET(ignore_oldstyle), 0x0000, NULL, NULL},
    {"cpp_extensions", COPT_OFFSET(cpp_extensions), 0x0000, NULL, NULL},
    {"pointercast_lvalue", COPT_OFFSET(pointercast_lvalue), 0x1000, NULL, NULL},
    {"RTTI", COPT_OFFSET(RTTI), 0x0000, NULL, NULL},
    {"delete_exception", COPT_OFFSET(delete_exception), 0x0000, NULL, NULL},
    {"oldalignment", COPT_OFFSET(oldalignment), 0x1000, NULL, NULL},
    {"unsigned_char", COPT_OFFSET(unsigned_char), 0x0000, NULL, NULL},
    {"auto_inline", COPT_OFFSET(auto_inline), 0x0000, NULL, NULL},
    {"inline_bottom_up", COPT_OFFSET(inline_bottom_up), 0x0000, NULL, NULL},
    {"inline_bottom_up_once", COPT_OFFSET(inline_bottom_up_once), 0x0000, NULL, NULL},
    {"defer_codegen", COPT_OFFSET(defer_codegen), 0x0000, NULL, NULL},
    {"bool", COPT_OFFSET(booltruefalse), 0x0000, NULL, b137_func_004675F0},
    {"_Bool", COPT_OFFSET(booltruefalse), 0x1000, NULL, b137_func_004675F0},
    {"longlong_enums", COPT_OFFSET(longlong_enums), 0x0000, NULL, NULL},
    {"simple_class_byval", COPT_OFFSET(simple_class_byval), 0x1000, NULL, NULL},
    {"wchar_type", COPT_OFFSET(wchar_type), 0x0000, NULL, NULL},
    {"vbase_ctor_offset", COPT_OFFSET(vbase_ctor_offset), 0x1000, NULL, NULL},
    {"def_inherited", COPT_OFFSET(def_inherited), 0x0000, NULL, NULL},
    {"template_patch", COPT_OFFSET(template_patch), 0x1000, NULL, NULL},
    {"faster_pch_gen", COPT_OFFSET(faster_pch_gen), 0x0000, NULL, NULL},
    {"array_new_delete", COPT_OFFSET(array_new_delete), 0x0000, NULL, NULL},
    {"arg_dep_lookup", COPT_OFFSET(arg_dep_lookup), 0x0000, NULL, NULL},
    {"suppress_init_code", COPT_OFFSET(suppress_init_code), 0x0000, NULL, NULL},
    {"reverse_bitfields", COPT_OFFSET(reverse_bitfields), 0x0000, NULL, NULL},
    {"c9x", COPT_OFFSET(c9x), 0x0000, NULL, NULL},
    {"c99", COPT_OFFSET(c9x), 0x0000, NULL, NULL},
    {"c9x_alias_by_type", COPT_OFFSET(c9x_alias_by_type), 0x0000, NULL, NULL},
    {"float_constants", COPT_OFFSET(float_constants), 0x0000, NULL, NULL},
    {"no_static_dtors", COPT_OFFSET(no_static_dtors), 0x0000, NULL, NULL},
    {"const_strings", COPT_OFFSET(const_strings), 0x0000, NULL, NULL},
    {"dumpir", COPT_OFFSET(dumpir), 0x1000, NULL, NULL},
    {"dumpfsir", COPT_OFFSET(dumpfsir), 0x1000, NULL, NULL},
    {"dumpfsalias", COPT_OFFSET(dumpfsalias), 0x1000, NULL, NULL},
    {"dumpir_postiro", COPT_OFFSET(dumpir_postiro), 0x1000, NULL, NULL},
    {"dump_file", COPT_OFFSET(dump_file), 0x1000, NULL, NULL},
    {"dump_files", COPT_OFFSET(dump_files), 0x1000, NULL, NULL},
    {"dump_source", COPT_OFFSET(dump_source), 0x1000, NULL, NULL},
    {"dump_options", COPT_OFFSET(dump_options), 0x1000, NULL, NULL},
    {"experimental", COPT_OFFSET(experimental), 0x1000, NULL, NULL},
    {"late_fixes", COPT_OFFSET(late_fixes), 0x1000, NULL, NULL},
    {"gcc_extensions", COPT_OFFSET(gcc_extensions), 0x0000, NULL, NULL},
    {"stdc_fp_contract", COPT_OFFSET(stdc_fp_contract), 0x1000, NULL, NULL},
    {"stdc_fenv_access", COPT_OFFSET(stdc_fenv_access), 0x1000, NULL, NULL},
    {"stdc_cx_limitedr", COPT_OFFSET(stdc_cx_limitedr), 0x1000, NULL, NULL},
    {"always_fold_floats", COPT_OFFSET(always_fold_floats), 0x0000, NULL, NULL},
    {"optEH", COPT_OFFSET(optEH), 0x0000, NULL, NULL},
    {"optEHC", COPT_OFFSET(optEHC), 0x0000, NULL, NULL},
    {"new_mangler", COPT_OFFSET(new_mangler), 0x0000, NULL, NULL},
    {"parse_func_templ", COPT_OFFSET(parse_func_templ), 0x0000, NULL, NULL},
    {"parse_mfunc_templ", COPT_OFFSET(parse_mfunc_templ), 0x0000, NULL, NULL},
    {"old_depfunc_lookup", COPT_OFFSET(old_depfunc_lookup), 0x1000, NULL, NULL},
    {"show_error_filestack", COPT_OFFSET(show_error_filestack), 0x0000, NULL, NULL},
    {"defer_defarg_parsing", COPT_OFFSET(defer_defarg_parsing), 0x0000, NULL, NULL},
    {"reg_class_allocs", COPT_OFFSET(reg_class_allocs), 0x1000, NULL, NULL},
    {"new_calldeduction", COPT_OFFSET(new_calldeduction), 0x1000, NULL, NULL},
    {"opt_classresults", COPT_OFFSET(opt_classresults), 0x0000, NULL, NULL},
    {"use_simple_stdpnew", COPT_OFFSET(use_simple_stdpnew), 0x0000, NULL, NULL},
    {"ushort_wchar_t", -1, 0x0000, NULL, b137_func_00467620},
    {"uchar_bool", -1, 0x0000, NULL, b137_func_00467630},
    {"no_conststringconv", COPT_OFFSET(no_conststringconv), 0x0000, NULL, NULL},
    {"store_object_files", COPT_OFFSET(store_object_files), 0x0000, NULL, NULL},
    {"min_enum_size", -1, 0x0000, b137_func_00468CD0, NULL},
    {"rvalue_refs", COPT_OFFSET(rvalue_refs), 0x1000, NULL, NULL},
    {"old_tail_padding", COPT_OFFSET(old_tail_padding), 0x0000, NULL, NULL},
    {"old_pods", COPT_OFFSET(old_pods), 0x0000, NULL, NULL},
    {"cobj_extensions", COPT_OFFSET(cobj_extensions), 0x0000, NULL, NULL},
    {"reject_floats", COPT_OFFSET(reject_floats), 0x0000, NULL, NULL},
    {"ipa", -1, 0x1000, arm_pragma_ipa, NULL},
    {"microsoft_exceptions", COPT_OFFSET(microsoft_EH), 0x8000, NULL, NULL},
    {"microsoft_RTTI", COPT_OFFSET(microsoft_EH), 0x9000, NULL, NULL},
    {"emit_templ_stack", COPT_OFFSET(emit_templ_stack), 0x0000, NULL, NULL},
    {"continue_on_error", COPT_OFFSET(continue_on_error), 0x1000, NULL, NULL},
    {"access_errors", COPT_OFFSET(access_errors), 0x0000, NULL, NULL},
    {"extended_errorcheck", COPT_OFFSET(pedantic), 0x0000, NULL, NULL},
    {"check_header_flags", COPT_OFFSET(checkprecompflags), 0x0000, NULL, NULL},
    {"warn_illpragma", COPT_OFFSET(warn_illpragma), 0x0000, NULL, NULL},
    {"warn_emptydecl", COPT_OFFSET(warn_emptydecl), 0x0000, NULL, NULL},
    {"warn_possunwant", COPT_OFFSET(warn_possunwant), 0x0000, NULL, NULL},
    {"warn_unusedvar", COPT_OFFSET(warn_unusedvar), 0x0000, NULL, NULL},
    {"warn_unusedarg", COPT_OFFSET(warn_unusedarg), 0x0000, NULL, NULL},
    {"warn_extracomma", COPT_OFFSET(warn_extracomma), 0x0000, NULL, NULL},
    {"warn_hidevirtual", COPT_OFFSET(warn_hidevirtual), 0x0000, NULL, NULL},
    {"warn_largeargs", COPT_OFFSET(warn_largeargs), 0x0000, NULL, NULL},
    {"warn_implicitconv", COPT_OFFSET(warn_implicitconv), 0x0000, NULL, NULL},
    {"warn_impl_i2f_conv", COPT_OFFSET(warn_impl_i2f_conv), 0x0000, NULL, NULL},
    {"warn_impl_f2i_conv", COPT_OFFSET(warn_impl_f2i_conv), 0x0000, NULL, NULL},
    {"warn_impl_s2u_conv", COPT_OFFSET(warn_impl_s2u_conv), 0x0000, NULL, NULL},
    {"relax_i2i_conv", COPT_OFFSET(relax_i2i_conv), 0x0000, NULL, NULL},
    {"warn_notinlined", COPT_OFFSET(warn_notinlined), 0x0000, NULL, NULL},
    {"warn_structclass", COPT_OFFSET(warn_structclass), 0x0000, NULL, NULL},
    {"warn_padding", COPT_OFFSET(warn_padding), 0x0000, NULL, NULL},
    {"warn_no_side_effect", COPT_OFFSET(warn_no_side_effect), 0x0000, NULL, NULL},
    {"warn_resultnotused", COPT_OFFSET(warn_resultnotused), 0x0000, NULL, NULL},
    {"warn_ptr_int_conv", COPT_OFFSET(warn_ptr_int_conv), 0x0000, NULL, NULL},
    {"warn_no_typename", COPT_OFFSET(warn_no_typename), 0x0000, NULL, NULL},
    {"warn_no_explicit_virtual", COPT_OFFSET(warn_no_explicit_virtual), 0x0000, NULL, NULL},
    {"warn_uninitializedvar", COPT_OFFSET(warn_uninitializedvar), 0x0000, NULL, NULL},
    {"warn_possiblyuninitializedvar",
     COPT_OFFSET(warn_possiblyuninitializedvar),
     0x0000,
     NULL,
     NULL},
    {"warn_illunionmembers", COPT_OFFSET(warn_illunionmembers), 0x0000, NULL, NULL},
    {"warn_hiddenlocals", COPT_OFFSET(warn_hiddenlocals), 0x0000, NULL, NULL},
    {"warn_missingreturn", COPT_OFFSET(warn_missingreturn), 0x0000, NULL, NULL},
    {"warn_any_ptr_int_conv", COPT_OFFSET(warn_any_ptr_int_conv), 0x0000, NULL, NULL},
    {"warn_imm_to_ptr_conv", COPT_OFFSET(warn_imm_to_ptr_conv), 0x0000, NULL, NULL},
    {"warn_nonpod_vararg", COPT_OFFSET(warn_nonpod_vararg), 0x1000, NULL, NULL},
    {"warn_missing_enum_case", COPT_OFFSET(warn_missing_enum_case), 0x0000, NULL, NULL},
    {"align_array_members", COPT_OFFSET(alignarraymembers), 0x0000, NULL, NULL},
    {"dont_reuse_strings", COPT_OFFSET(dont_reuse_strings), 0x0000, NULL, NULL},
    {"pool_strings", COPT_OFFSET(poolstrings), 0x0000, NULL, NULL},
    {"explicit_zero_data", COPT_OFFSET(explicit_zero_data), 0x0000, NULL, NULL},
    {"readonly_strings", COPT_OFFSET(readonly_strings), 0x0000, NULL, NULL},
    {"thread_safe_init", COPT_OFFSET(thread_safe_init), 0x0000, NULL, NULL},
    {"old_class_export", COPT_OFFSET(old_class_export), 0x0000, NULL, NULL},
    {"opt_common_subs", COPT_OFFSET(commonsubs), 0x0000, NULL, NULL},
    {"opt_loop_invariants", COPT_OFFSET(loopinvariants), 0x0000, NULL, NULL},
    {"opt_propagation", COPT_OFFSET(propagation), 0x0000, NULL, NULL},
    {"opt_unroll_loops", COPT_OFFSET(unrolling), 0x0000, NULL, NULL},
    {"opt_lifetimes", COPT_OFFSET(lifetimes), 0x0000, NULL, NULL},
    {"opt_strength_reduction", COPT_OFFSET(strengthreduction), 0x0000, NULL, NULL},
    {"opt_strength_reduction_strict", COPT_OFFSET(strengthreductionstrict), 0x0000, NULL, NULL},
    {"opt_dead_code", COPT_OFFSET(deadcode), 0x0000, NULL, NULL},
    {"opt_dead_assignments", COPT_OFFSET(deadstore), 0x0000, NULL, NULL},
    {"opt_vectorize_loops", COPT_OFFSET(vectorizeloops), 0x0000, NULL, NULL},
    {"opt_pointer_analysis", COPT_OFFSET(opt_pointer_analysis), 0x1000, NULL, NULL},
    {"opt_scalarize", COPT_OFFSET(opt_scalarize), 0x1000, NULL, NULL},
    {"opt_prelinearize", COPT_OFFSET(opt_prelinearize), 0x1000, NULL, NULL},
    {"opt_treetransformation", COPT_OFFSET(opt_treetransformation), 0x1000, NULL, NULL},
    {"opt_arithtransformation", COPT_OFFSET(opt_arithtransformation), 0x1000, NULL, NULL},
    {"opt_rebuildconditionals", COPT_OFFSET(opt_rebuildconditionals), 0x1000, NULL, NULL},
    {"opt_rebuildlogicals", COPT_OFFSET(opt_rebuildlogicals), 0x1000, NULL, NULL},
    {"opt_generateconditionalassignments",
     COPT_OFFSET(opt_generateconditionalassignments),
     0x1000,
     NULL,
     NULL},
    {"opt_removeemptyloops", COPT_OFFSET(opt_removeemptyloops), 0x1000, NULL, NULL},
    {"opt_alwaysdumpopts", COPT_OFFSET(opt_alwaysdumpopts), 0x1000, NULL, NULL},
    {"opt_rotateloops", COPT_OFFSET(opt_rotateloops), 0x1000, NULL, NULL},
    {"opt_optimizenonregaccess", COPT_OFFSET(opt_optimizenonregaccess), 0x1000, NULL, NULL},
    {"opt_movepostops", COPT_OFFSET(opt_movepostops), 0x1000, NULL, NULL},
    {"opt_findoptimalunrollfactor", COPT_OFFSET(opt_findoptimalunrollfactor), 0x1000, NULL, NULL},
    {"opt_findoptimalvectorunrollfactor",
     COPT_OFFSET(opt_findoptimalvectorunrollfactor),
     0x1000,
     NULL,
     NULL},
    {"opt_unrollpostloop", COPT_OFFSET(opt_unrollpostloop), 0x1000, NULL, NULL},
    {"opt_unrollvectorpostloop", COPT_OFFSET(opt_unrollvectorpostloop), 0x1000, NULL, NULL},
    {"opt_createvectortemps", COPT_OFFSET(opt_createvectortemps), 0x1000, NULL, NULL},
    {"opt_unpromotetypes", COPT_OFFSET(opt_unpromotetypes), 0x1000, NULL, NULL},
    {"opt_dumptypes", COPT_OFFSET(opt_dumptypes), 0x1000, NULL, NULL},
    {"opt_scalarizebitfields", COPT_OFFSET(opt_scalarizebitfields), 0x1000, NULL, NULL},
    {"opt_propagatemultiplydivideassignments",
     COPT_OFFSET(opt_propagatemultiplydivideassignments),
     0x1000,
     NULL,
     NULL},
    {"opt_moveinvariantsinaddressexpr",
     COPT_OFFSET(opt_moveinvariantsinaddressexpr),
     0x1000,
     NULL,
     NULL},
    {"opt_convertfpconsts", COPT_OFFSET(opt_convertfpconsts), 0x1000, NULL, NULL},
    {"opt_transformcounterloops", COPT_OFFSET(opt_transformcounterloops), 0x1000, NULL, NULL},
    {"opt_markcounterloops", COPT_OFFSET(opt_markcounterloops), 0x1000, NULL, NULL},
    {"opt_markvariablecounterloops", COPT_OFFSET(opt_markvariablecounterloops), 0x1000, NULL, NULL},
    {"opt_pulloutconstants", COPT_OFFSET(opt_pulloutconstants), 0x1000, NULL, NULL},
    {"opt_defineargorder", COPT_OFFSET(opt_defineargorder), 0x1000, NULL, NULL},
    {"opt_useexpressioncostswhenlinearizingassignments",
     COPT_OFFSET(opt_useexpressioncostswhenlinearizingassignments),
     0x1000,
     NULL,
     NULL},
    {"opt_intelcompareoplinearizationhack",
     COPT_OFFSET(opt_intelcompareoplinearizationhack),
     0x1000,
     NULL,
     NULL},
    {"opt_rearrangemultiplesubscripts",
     COPT_OFFSET(opt_rearrangemultiplesubscripts),
     0x1000,
     NULL,
     NULL},
    {"opt_returnloopdepthinstatementvalue",
     COPT_OFFSET(opt_returnloopdepthinstatementvalue),
     0x1000,
     NULL,
     NULL},
    {"opt_marknonregtemps", COPT_OFFSET(opt_marknonregtemps), 0x1000, NULL, NULL},
    {"opt_addgotounrolledlooptest", COPT_OFFSET(opt_addgotounrolledlooptest), 0x1000, NULL, NULL},
    {"opt_addtogetherconstantpartsoftreeexpressions",
     COPT_OFFSET(opt_addtogetherconstantpartsoftreeexpressions),
     0x1000,
     NULL,
     NULL},
    {"opt_propagateequivalentscalartypes",
     COPT_OFFSET(opt_propagateequivalentscalartypes),
     0x1000,
     NULL,
     NULL},
    {"opt_unpromoteenumtointconversions",
     COPT_OFFSET(opt_unpromoteenumtointconversions),
     0x1000,
     NULL,
     NULL},
    {"opt_unpromotemultipliestochartype",
     COPT_OFFSET(opt_unpromotemultipliestochartype),
     0x1000,
     NULL,
     NULL},
    {"opt_dospecialmultiplyunpromotion",
     COPT_OFFSET(opt_dospecialmultiplyunpromotion),
     0x1000,
     NULL,
     NULL},
    {"opt_docrossconversionofinductionreference",
     COPT_OFFSET(opt_docrossconversionofinductionreference),
     0x1000,
     NULL,
     NULL},
    {"opt_intrinsicfunctioncallscanhavesideeffects",
     COPT_OFFSET(opt_intrinsicfunctioncallscanhavesideeffects),
     0x1000,
     NULL,
     NULL},
    {"opt_collapselogicalselectionintobittest",
     COPT_OFFSET(opt_collapselogicalselectionintobittest),
     0x1000,
     NULL,
     NULL},
    {"opt_collapselogicalselectionintobittest_uselonglong",
     COPT_OFFSET(opt_collapselogicalselectionintobittest_uselonglong),
     0x1000,
     NULL,
     NULL},
    {"opt_reverseloops", COPT_OFFSET(opt_reverseloops), 0x1000, NULL, NULL},
    {"opt_foldconstants", COPT_OFFSET(opt_foldconstants), 0x1000, NULL, NULL},
    {"opt_optimizecontrolflow", COPT_OFFSET(opt_optimizecontrolflow), 0x1000, NULL, NULL},
    {"opt_serializeassignments", COPT_OFFSET(opt_serializeassignments), 0x1000, NULL, NULL},
    {"opt_branchlessexpensivethandiv",
     COPT_OFFSET(opt_branchlessexpensivethandiv),
     0x1000,
     NULL,
     NULL},
    {"opt_repositioncode", COPT_OFFSET(opt_repositioncode), 0x1000, NULL, NULL},
    {"opt_decomposeaggregates", COPT_OFFSET(opt_decomposeaggregates), 0x1000, NULL, NULL},
    {"opt_recomposeaggregates", COPT_OFFSET(opt_recomposeaggregates), 0x1000, NULL, NULL},
    {"opt_scalarizeliveranges", COPT_OFFSET(opt_scalarizeliveranges), 0x1000, NULL, NULL},
    {"opt_obeyfunceffects", COPT_OFFSET(opt_obeyfunceffects), 0x1000, NULL, NULL},
    {"inlineforsize", COPT_OFFSET(inlineforsize), 0x1000, NULL, NULL},
    {"inline_optimization_max_size", -1, 0x1000, b137_func_00467E90, NULL},
    {"inline_const_arg_analysis_max", -1, 0x1000, b137_func_00467F00, NULL},
    {"loopinvariantmax", -1, 0x1000, b137_func_00467F70, NULL},
    {"opt_econdsfromarithmeticexpressions",
     COPT_OFFSET(opt_econdsfromarithmeticexpressions),
     0x1000,
     NULL,
     NULL},
    {"opt_altransformlandtoand", COPT_OFFSET(opt_altransformlandtoand), 0x1000, NULL, NULL},
    {"opt_removetailrecursions", COPT_OFFSET(opt_removetailrecursions), 0x1000, NULL, NULL},
    {"exceptions", COPT_OFFSET(exceptions), 0x0000, NULL, NULL},
    {"dont_inline", COPT_OFFSET(dontinline), 0x0000, NULL, NULL},
    {"always_inline", COPT_OFFSET(alwaysinline), 0x0000, NULL, NULL},
    {"optimize_for_size", COPT_OFFSET(optimizesize), 0x0000, NULL, NULL},
    {"peephole", COPT_OFFSET(peephole), 0x0000, NULL, NULL},
    {"global_optimizer", COPT_OFFSET(globaloptimizer), 0x0000, NULL, NULL},
    {"side_effects", COPT_OFFSET(sideeffects), 0x0000, NULL, NULL},
    {"internal", COPT_OFFSET(cfm_internal), 0x2000, NULL, NULL},
    {"import", COPT_OFFSET(cfm_import), 0x2000, NULL, NULL},
    {"export", COPT_OFFSET(cfm_export), 0x2000, NULL, NULL},
    {"lib_export", COPT_OFFSET(cfm_lib_export), 0x2000, NULL, NULL},
    {"nosyminline", COPT_OFFSET(nosyminline), 0x0000, NULL, NULL},
    {"force_active", COPT_OFFSET(force_active), 0x0000, NULL, NULL},
    {"block_assign", COPT_OFFSET(block_assign), 0x1000, NULL, NULL},
    {"force_func_export", COPT_OFFSET(force_func_export), 0x0000, NULL, NULL},
    {"inlineintrinsics", COPT_OFFSET(inlineintrinsics), 0x0000, NULL, NULL},
    {"strictheaderchecking", COPT_OFFSET(strictheaderchecking), 0x0000, NULL, NULL},
    {"sym", COPT_OFFSET(filesyminfo), 0x0000, NULL, NULL},
    {"symstringtypes", COPT_OFFSET(symstringtypes), 0x1000, NULL, NULL},
    {"debuginline", COPT_OFFSET(debuginline), 0x0000, NULL, NULL},
    {"compilestats", COPT_OFFSET(compilestats), 0x1000, NULL, NULL},
    {"preprocess_for_compile", -1, 0x0000, b137_func_00468D40, NULL},
    {"optimization_level",
     COPT_OFFSET(optimization_level),
     0x0000,
     arm_pragma_optimization_level,
     NULL},
    {"unused", -1, 0x0400, arm_pragma_unused, NULL},
    {"template_depth", -1, 0x0000, arm_pragma_template_depth, NULL},
    {"inline_depth", -1, 0x0000, arm_pragma_inline_depth, NULL},
    {"inline_max_size", -1, 0x0000, arm_pragma_inline_max_size, NULL},
    {"inline_max_total_size", -1, 0x0000, arm_pragma_inline_max_total_size, NULL},
    {"inline_max_auto_size", -1, 0x0000, arm_pragma_inline_max_auto_size, NULL},
    {"opt_pointer_analysis_mode", -1, 0x1400, b137_func_004C9D00, NULL},
    {"errno_name", -1, 0x0000, b137_func_004F01B0, NULL},
    {"options", -1, 0x0000, arm_pragma_options, NULL},
    {"segment", -1, 0x0000, b137_func_00467F90, NULL},
    {"push", -1, 0x0000, arm_pragma_push, NULL},
    {"pop", -1, 0x0000, arm_pragma_pop, NULL},
    {"parameter", -1, 0x0000, b137_func_00468310, NULL},
    {"overload", -1, 0x1400, b137_func_004682B0, NULL},
    {"precompile_target", -1, 0x0000, b137_func_00467AC0, NULL},
    {"opt_full_unroll_limit", -1, 0x1000, b137_func_00468590, NULL},
    {"opt_unroll_count", -1, 0x1000, b137_func_00468410, NULL},
    {"opt_unroll_instr_count", -1, 0x1000, b137_func_004684D0, NULL},
    {"exception_terminate", -1, 0x0400, b137_func_004E6440, NULL},
    {"exception_arrayinit", -1, 0x0400, b137_func_004E64D0, NULL},
    {"exception_magic", -1, 0x0400, b137_func_004E6470, NULL},
    {"BeginErrorCheck", -1, 0x0000, b137_func_00468650, NULL},
    {"EndErrorCheck", -1, 0x0000, b137_func_00468690, NULL},
    {"STDC", -1, 0x0000, b137_func_004686E0, NULL},
    {"implements_std_header", -1, 0x1000, b137_func_004914D0, NULL},
    {"debug_stdlibfuncchecking", -1, 0x1000, b137_func_00491520, NULL},
    {"warning", -1, 0x0000, arm_pragma_warning, NULL},
    {"structalignment", COPT_OFFSET(unk1E3), 0x0000, NULL, NULL},
    {"precompile", -1, 0x0000, NULL, b137_func_00467570},
    {"preprocess", -1, 0x0000, NULL, b137_func_004675D0},
    {NULL, 0, 0, NULL, NULL}
};

#define PRAGMA_HASH 97
static CPrepPragmaLink* cprep_pragmahash[PRAGMA_HASH]; // 0x607314

// 0x467480: the pragmas hashed (each chain in the table's order)
void CPrep_InitPragmas(void) {
    CPrepPragma* p;
    CPrepPragmaLink* link;
    short h;

    memset(cprep_pragmahash, 0, sizeof(cprep_pragmahash));
    for (p = cprep_pragmas; p->name; p++) {}
    for (p--; p >= cprep_pragmas; p--) {
        h = CHash(p->name) % PRAGMA_HASH;
        link = malloc(sizeof(CPrepPragmaLink));
        link->pragma = p;
        link->next = cprep_pragmahash[h];
        cprep_pragmahash[h] = link;
    }
}

// 0x467510
static CPrepPragma* CPrep_FindPragma(const char* name) {
    CPrepPragmaLink* link;
    short h;

    h = CHash(name) % PRAGMA_HASH;
    for (link = cprep_pragmahash[h]; link; link = link->next) {
        if (!strcmp(name, link->pragma->name)) {
            return link->pragma;
        }
    }
    return NULL;
}

extern short lexer_peek_next(void* stop, PrepToken* tok, Boolean atstop, Boolean skipeol);
extern char* BackEnd_GetSpecialMacroText(CompilerLinkerParamBlk* params, PrepMacro* macro);
extern UInt8 b137_data_0064669E; // CPrepLexer.c: no warnings for undefined names (#if)
extern Boolean lexer_expect_next(PrepToken* tok, short type, short code);
extern Boolean CodeGen_HasIntrinsic(const char* name);
extern void b137_func_004D5310(void* ref, int code, ...);
extern void lexer_skip_line(void);

// 0x469040: _Pragma("text"): the text, its \" and \\ unescaped, is read next as a #pragma line
static char* CPrep_PragmaOperator(void) {
    PrepToken tok;
    char* text;
    char* p;
    const char* s;
    SInt32 length;

    if (lexer_peek_next(NULL, &tok, FALSE, TRUE) != '(') {
        return "_Pragma";
    }
    if (!lexer_expect_next(&tok, '(', 0xF)) {
        return "";
    }
    switch (lexer_next(&tok)) {
        case PREPTK_STRING:
        case PREPTK_STRING16:
        case PREPTK_STRING32:
            break;
        default:
            if (tok.type == PREPTK_EOL) {
                b137_func_004D5310(&tok, 0xD);
            } else {
                b137_func_004D5310(&tok, 0x14F);
                lexer_skip_line();
            }
            return "";
    }
    text = galloc(tok.length + 13);
    strcpy(text, "\n#pragma ");
    p = text + 9;
    for (s = tok.text; s < tok.text + tok.length; s++) {
        if (s[0] == '\\' && (s[1] == '"' || s[1] == '\\')) {
            s++;
        }
        *p++ = *s;
    }
    p[0] = '\n';
    p[1] = 0;
    length = p + 1 - text;
    if (!lexer_expect_next(&tok, ')', 0x10)) {
        return "";
    }
    lexer_push_string("(_Pragma)", text, length, PREPENC_PLAIN, &tok.pos, TRUE, FALSE, NULL);
    return "";
}

// (name): the name, read with no macros expanded (NULL: "" is the macro's text)
static HashNameNode* CPrep_SpecialMacroName(void) {
    PrepToken tok;
    HashNameNode* name;

    if (!lexer_expect_next(&tok, '(', 0xF)) {
        return NULL;
    }
    lexer_macro_expansion_lock();
    if (!lexer_expect_next(&tok, PREPTK_IDENTIFIER, 8)) {
        lexer_macro_expansion_unlock();
        return NULL;
    }
    lexer_macro_expansion_unlock();
    name = GetHashNameNode(tok.text);
    if (!lexer_expect_next(&tok, ')', 0x10)) {
        return NULL;
    }
    return name;
}

// 0x469210: __has_intrinsic(name): 1 for the front end's intrinsics (and the back end's)
static char* CPrep_HasIntrinsic(void) {
    static const char* const names[] = {
        "__builtin_align",
        "__builtin_type",
        "__builtin_ntype",
        "__builtin_vargtype",
        "__builtin_classify_type",
        "__builtin_trivial_members",
        "__builtin_constant_p",
        "__builtin_isintconst",
        "__builtin_expect",
        "__builtin_is_pod",
        "__builtin_is_polymorphic",
        "__builtin_is_abstract",
        "__builtin_has_nothrow_default_constructor",
        "__builtin_has_nothrow_copy",
        "__builtin_has_nothrow_assign",
        "__builtin_has_nothrow_destructor",
        "__builtin_has_virtual_destructor",
        "__builtin_passbyaddress",
        "__builtin_addressof",
        "__noop",
        "__offsetof",
    };
    PrepToken tok;
    HashNameNode* name;
    int i;

    if (lexer_peek_next(NULL, &tok, FALSE, TRUE) != '(') {
        return "__has_intrinsic";
    }
    if (!(name = CPrep_SpecialMacroName())) {
        return "";
    }
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (!strcmp(name->name, names[i])) {
            return "1";
        }
    }
    return CodeGen_HasIntrinsic(name->name) ? "1" : "0";
}

// 0x469580: __has_feature(name)
static char* CPrep_HasFeature(void) {
    PrepToken tok;
    HashNameNode* name;

    if (lexer_peek_next(NULL, &tok, FALSE, TRUE) != '(') {
        return "__has_feature";
    }
    if (!(name = CPrep_SpecialMacroName())) {
        return "";
    }
    if (!strcmp(name->name, "LONGLONG") ||
        !strcmp(name->name, "HAS_ALIGN_QUALS") ||
        !strcmp(name->name, "DISABLE_FE_BITFIELD_OPT")) {
        return "1";
    }
    return "0";
}

// 0x467590
static CInt64 CPrep_LongValue(SInt32 value) {
    CInt64 result;

    CInt64_SetLong(&result, value);
    return result;
}

// 0x4672A0: a warning at the pragma, with its name
static void CPrep_PragmaWarningName(short code, const char* name) {
    b137_func_004D5370(&cprep_lextoken, code, name);
}

// 0x467640: __option(name): the pragma's value (its copts byte, or what its function gives)
static CInt64 CPrep_OptionValue(void) {
    CPrepPragma* pragma;
    CInt64 value;

    if (!notendofline()) {
        CPrep_Error(13);
        return cint64_zero;
    }
    if (plex() != '(') {
        CPrep_Error(15);
        return cint64_zero;
    }
    if (!notendofline()) {
        CPrep_Error(13);
        return cint64_zero;
    }
    if (CPrep_LexRaw() != TK_IDENTIFIER) {
        CPrep_Error(8);
        return cint64_zero;
    }
    if (!(pragma = CPrep_FindPragma(tkidentifier->name))) {
        if (!b137_data_0064669E && copts.warn_illpragma) {
            CPrep_PragmaWarningName(0x16F, tkidentifier->name);
        }
        value = cint64_zero;
    } else if (pragma->unkC) {
        value = ((CInt64 (*)(CPrepPragma*))pragma->unkC)(pragma);
    } else if (pragma->handler) {
        if (!b137_data_0064669E && copts.warn_illpragma) {
            CPrep_PragmaWarningName(0x170, tkidentifier->name);
        }
        value = cint64_zero;
    } else {
        value = CPrep_LongValue(((char*)&copts)[pragma->offset]);
    }
    if (!notendofline()) {
        CPrep_Error(13);
        return cint64_zero;
    }
    if (plex() != ')') {
        CPrep_Error(16);
        return cint64_zero;
    }
    return value;
}

// 0x469690: a special macro's text (NULL: none; the text is the caller's to free). b137 reads the
// options through params->options, which is &copts
static char* CPrep_MacroText(CompilerLinkerParamBlk* params, PrepMacro* macro) {
    PrepToken tok;
    char buf[0x100];
    char* result;
    CInt64 value;

    result = NULL;
    if (macro == &prep_optiM) {
        if (!params->main) {
            return NULL;
        }
        if (lexer_peek_next(NULL, &tok, FALSE, FALSE) != '(') {
            return "__option";
        }
        value = CPrep_OptionValue();
        if (CInt64_IsInRange(value, 4)) {
            sprintf(buf, "%ld", (long)(SInt32)CInt64_GetULong(&value));
        } else {
            CInt64_PrintDec(buf, value);
        }
    } else if (macro == &prep_stdcM) {
        return "1";
    } else if (macro == &prep_casmM || macro == &prep_MWRSM) {
        sprintf(buf, "0x%lx", 0x4020L);
    } else if (macro == &prep_cpplM) {
        return "199711L";
    } else if (macro == &prep_ecppM) {
        return copts.ecplusplus ? "1" : "0";
    } else if (macro == &prep_ia64M || macro == &prep_ia64armM || macro == &prep_stchM) {
        return "1";
    } else if (macro == &prep_stcvM) {
        return copts.c9x ? "199901L" : "199409L";
    } else if (macro == &prep_pragM && (!copts.ANSIstrict || copts.c9x)) {
        return params->main ? CPrep_PragmaOperator() : NULL;
    } else if (macro == &prep_hasintrM) {
        return params->main ? CPrep_HasIntrinsic() : NULL;
    } else if (macro == &prep_hasfeatM) {
        return params->main ? CPrep_HasFeature() : NULL;
    } else {
        return BackEnd_GetSpecialMacroText(params, macro);
    }
    if (!CWAllocateMemory(params->context, strlen(buf) + 1, FALSE, (void**)&result)) {
        strcpy(result, buf);
    }
    return result;
}

// 0x469970
static char* CPrep_SpecialMacroText(PrepMacro* macro) {
    return CPrep_MacroText(&cparams, macro);
}

// 0x467280: a warning at the pragma
static void CPrep_PragmaWarning(short code) {
    b137_func_004D5370(&cprep_lextoken, code);
}

// 0x4678D0: #pragma internal/import/export/lib_export list name, ...: each function or data
// object named gets the flag
static Boolean CPrep_PragmaList(UInt16 flag) {
    NameSpaceObjectList* list;
    Object* obj;

    for (;;) {
        if (!notendofline() || plex() != TK_IDENTIFIER) {
            return FALSE;
        }
        if (!(list = CScope_GetLocalObject(cscope_root, tkidentifier))) {
            return FALSE;
        }
        for (; list; list = list->next) {
            obj = OBJECT(list->object);
            if (obj->otype == OT_OBJECT) {
                switch (obj->datatype) {
                    case DDATA:
                    case DFUNC:
                        obj->flags |= flag;
                        break;
                    case DLOCAL:
                    case DABSOLUTE:
                        return FALSE;
                }
            }
        }
        if (!notendofline()) {
            return TRUE;
        }
        if (plex() != ',') {
            return FALSE;
        }
        if (!notendofline()) {
            return FALSE;
        }
    }
}

// 0x467960: on, off or reset of the pragma's copts byte (or a list, for PRAGMA_LIST)
static Boolean CPrep_PragmaOnOff(CPrepPragma* pragma) {
    const char* s;
    SInt16 id;
    UInt16 flag;
    Boolean list;

    list = (pragma->flags & PRAGMA_LIST) != 0;
    id = pragma->offset;
    if (!notendofline()) {
        return FALSE;
    }
    if (plex() != TK_IDENTIFIER) {
        return FALSE;
    }
    s = tkidentifier->name;
    if (!strcmp(s, "on")) {
        CPrep_PushOption(id, 1);
        return TRUE;
    }
    if (!strcmp(s, "off")) {
        CPrep_PushOption(id, 0);
        return TRUE;
    }
    if (!strcmp(s, "reset")) {
        CPrep_PopOption(id);
        return TRUE;
    }
    if (!list || strcmp(s, "list")) {
        return FALSE;
    }
    if (preprocessing_only) {
        skipendofline();
        return TRUE;
    }
    cprep_expandmacros = 1;
    if (id == COPT_OFFSET(cfm_internal)) {
        flag = 0x10;
    } else if (id == COPT_OFFSET(cfm_import)) {
        flag = 0x20;
    } else if (id == COPT_OFFSET(cfm_export)) {
        flag = 0x40;
    } else if (id == COPT_OFFSET(cfm_lib_export)) {
        flag = 0x60;
    } else {
        CError_Internal("CPrep.c", 1825);
        flag = 0;
    }
    return CPrep_PragmaList(flag);
}

// 0x4699D0: a #pragma the lexer does not take itself (tok: its name); FALSE when it is not known
static Boolean CPrep_DoPragma(PrepToken* tok) {
    CPrepPragma* pragma;
    Boolean save;
    Boolean known;
    SInt16 offset;

    save = cprep_eoltokens;
    cprep_lextoken = *tok;
    cprep_expandmacros = 1;
    known = TRUE;
    cprep_eoltokens = 0;
    if (!(pragma = CPrep_FindPragma(tok->text)) || (pragma->flags & PRAGMA_IGNORED)) {
        known = FALSE;
    } else {
        if (pragma->flags & PRAGMA_NOEXPAND) {
            cprep_expandmacros = 0;
        }
        if ((pragma->flags & PRAGMA_NOPREPROCESS) && preprocessing_only) {
            skipendofline();
        } else if (!(pragma->handler ? pragma->handler(pragma) : CPrep_PragmaOnOff(pragma))) {
            if (copts.warn_illpragma) {
                CPrep_PragmaWarning(0x57);
            }
            skipendofline();
        } else {
            if ((pragma->flags & PRAGMA_GLOBALSCOPE) && !CScope_IsEmptySymTable()) {
                CError_Internal("CPrep.c", 4497);
            }
            if (pragma->flags & PRAGMA_CONFIGURE) {
                CMach_Configure();
                offset = pragma->offset;
                if (offset < 0) {
                    offset = 0;
                }
                preprocessor_option_changed((UInt8*)&copts + offset);
            }
        }
    }
    cprep_eoltokens = save;
    return known;
}

extern Boolean lexer_rest_empty(void);
extern void lexer_skip_line(void);

// 0x466DA0: more than white space is left on the line
short notendofline(void) {
    return !lexer_rest_empty();
}

// 0x466DC0
void skipendofline(void) {
    lexer_skip_line();
}

extern void b137_func_0046B050(CompilerLinkerParamBlk* params); // ARMCodeGenPanels.c
extern void b137_func_0046B080(CompilerLinkerParamBlk* params);

// 0x467AF0: #pragma unused(local, ...): the locals marked used
static Boolean arm_pragma_unused(struct CPrepPragma* pragma) {
    NameSpace* nspace;
    NameSpaceObjectList* list;
    short t;

    if (!cscope_currentfunc || !notendofline() || plex() != '(' || !notendofline()) {
        return FALSE;
    }
    for (;;) {
        if (plex() != TK_IDENTIFIER) {
            return FALSE;
        }
        for (nspace = cscope_current;; nspace = nspace->parent) {
            if (!nspace || nspace->is_global) {
                return FALSE;
            }
            list = CScope_GetLocalObject(nspace, tkidentifier);
            if (list &&
                list->object->otype == OT_OBJECT &&
                OBJECT(list->object)->datatype == DLOCAL) {
                break;
            }
        }
        OBJECT(list->object)->flags |= OBJECT_USED;
        if (!notendofline()) {
            return FALSE;
        }
        t = plex();
        if (t == ')') {
            return TRUE;
        }
        if (t != ',' || !notendofline()) {
            return FALSE;
        }
    }
}

// 0x4681A0: #pragma push: the options saved
static Boolean arm_pragma_push(struct CPrepPragma* pragma) {
    COptsPush* push;

    push = galloc(sizeof(COptsPush));
    push->next = coptpushs;
    coptpushs = push;
    push->opts = copts;
    return TRUE;
}

// 0x468220: #pragma pop: and restored
static Boolean arm_pragma_pop(struct CPrepPragma* pragma) {
    if (coptpushs) {
        copts = coptpushs->opts;
        coptpushs = coptpushs->next;
        CMach_Configure();
    } else {
        CPrep_Error(ERR_PRECEDING_PRAGMA_PUSH_MISSING);
    }
    return TRUE;
}

extern void b137_func_0044D6C0(UInt8 level); // CMiddleLayer.c: the IPA level

// 0x468C10: #pragma ipa file|on|program|function|off: before any declaration only
static Boolean arm_pragma_ipa(struct CPrepPragma* pragma) {
    const char* s;
    UInt8 level;

    if (!CScope_IsEmptySymTable()) {
        CError_Error(0x197, pragma->name);
        return TRUE;
    }
    if (!notendofline() || plex() != TK_IDENTIFIER) {
        return FALSE;
    }
    s = tkidentifier->name;
    if (!strcmp(s, "file") || !strcmp(s, "on")) {
        level = 1;
    } else if (!strcmp(s, "program")) {
        level = 2;
    } else if (!strcmp(s, "function") || !strcmp(s, "off")) {
        level = 0;
    } else {
        return FALSE;
    }
    b137_func_0044D6C0(level);
    return TRUE;
}

// 0x467C20: the integer just read when it is in [min, max]; else a warning, and def
static SInt32 arm_pragma_intvalue(SInt32 min, SInt32 def, SInt32 max) {
    SInt32 value;

    if (CInt64_IsInRange(tkintconst, 4)) {
        value = CInt64_GetULong(&tkintconst);
        if (value >= min && value <= max) {
            return value;
        }
    }
    CPrep_PragmaWarning(0x37);
    return def;
}

// 0x467BA0: #pragma template_depth(1..30000)
static Boolean arm_pragma_template_depth(struct CPrepPragma* pragma) {
    SInt32 value;

    if (!notendofline() || plex() != '(' || !notendofline()) {
        return FALSE;
    }
    if (plex() == TK_INTCONST) {
        value = CInt64_GetULong(&tkintconst);
        if (value < 1 || value > 30000) {
            return FALSE;
        }
        ctempl_maxinstdepth = value;
    }
    if (!notendofline() || plex() != ')') {
        CPrep_PragmaWarning(0x10);
    }
    return TRUE;
}

// 0x467C60: #pragma inline_depth(smart | 0..1024): 0 is no inlining (-1)
static Boolean arm_pragma_inline_depth(struct CPrepPragma* pragma) {
    if (!notendofline() || plex() != '(' || !notendofline()) {
        return FALSE;
    }
    switch (plex()) {
        case TK_IDENTIFIER:
            if (!strcmp(tkidentifier->name, "smart")) {
                copts.inlinelevel = 0;
            } else if (copts.warn_illpragma) {
                CPrep_PragmaWarning(0x57);
            }
            break;
        case TK_INTCONST:
            copts.inlinelevel = arm_pragma_intvalue(0, copts.inlinelevel, 0x400);
            if (!copts.inlinelevel) {
                copts.inlinelevel = -1;
            }
            break;
        default:
            return FALSE;
    }
    if (!notendofline() || plex() != ')') {
        CPrep_PragmaWarning(0x10);
    }
    return TRUE;
}

// #pragma name(n): *value is n (0x467D40, 0x467DB0, 0x467E20 each do this)
static Boolean arm_pragma_size(SInt32* value) {
    if (!notendofline() || plex() != '(' || !notendofline() || plex() != TK_INTCONST) {
        return FALSE;
    }
    *value = arm_pragma_intvalue(0, *value, 0x7FFFFFFF);
    if (!notendofline() || plex() != ')') {
        CPrep_PragmaWarning(0x10);
    }
    return TRUE;
}

// 0x467D40: #pragma inline_max_size(n)
static Boolean arm_pragma_inline_max_size(struct CPrepPragma* pragma) {
    return arm_pragma_size(&copts.inlinemaxsize);
}

// 0x467DB0: #pragma inline_max_total_size(n)
static Boolean arm_pragma_inline_max_total_size(struct CPrepPragma* pragma) {
    return arm_pragma_size(&copts.inlinemaxtotalsize);
}

// 0x467E20: #pragma inline_max_auto_size(n)
static Boolean arm_pragma_inline_max_auto_size(struct CPrepPragma* pragma) {
    return arm_pragma_size(&copts.unknown52);
}

// 0x468050: #pragma options align=mac68k|mac68k4byte|power|packed|native|reset (native: nothing
// changes)
static Boolean arm_pragma_options(struct CPrepPragma* pragma) {
    const char* s;

    if (!notendofline() ||
        plex() != TK_IDENTIFIER ||
        strcmp(tkidentifier->name, "align") ||
        !notendofline() ||
        plex() != '=' ||
        !notendofline() ||
        plex() != TK_IDENTIFIER) {
        return FALSE;
    }
    s = tkidentifier->name;
    if (!strcmp(s, "reset")) {
        CPrep_PopOption(COPT_OFFSET(unk1E3));
        return TRUE;
    }
    if (!strcmp(s, "native")) {
        return TRUE;
    }
    if (copts.warn_illpragma) {
        CPrep_PragmaWarningName(0x16F, s);
    }
    s = tkidentifier->name;
    if (!strcmp(s, "mac68k")) {
        CPrep_PushOption(COPT_OFFSET(unk1E3), 0);
    } else if (!strcmp(s, "mac68k4byte")) {
        CPrep_PushOption(COPT_OFFSET(unk1E3), 1);
    } else if (!strcmp(s, "power")) {
        CPrep_PushOption(COPT_OFFSET(unk1E3), 2);
    } else if (!strcmp(s, "packed")) {
        CPrep_PushOption(COPT_OFFSET(unk1E3), 8);
    } else {
        return FALSE;
    }
    return TRUE;
}

// a warning #pragma warning off(n) turned off, and how it was (10 bytes; galloc)
typedef struct ArmWarningSave {
    struct ArmWarningSave* next;
    SInt32 number; // +4
    Boolean used; // +8
    Boolean wasoff; // +9
} ArmWarningSave;

extern SInt32 msg_index(void* messages, SInt32 number); // Messages.c
extern Boolean msg_set_off(void* messages, SInt32 index, Boolean off);
extern Boolean msg_is_off(void* messages, SInt32 index);

// 0x468800: message number turned off (or on)
static void arm_warning_set(SInt32 number, Boolean off) {
    SInt32 index;

    if ((index = msg_index(b137_data_0063A730, number)) == -1) {
        if (copts.warn_illpragma) {
            CError_Warning(0x179);
        }
    } else {
        msg_set_off(b137_data_0063A730, index, off);
    }
}

// 0x468850: message number is off
static Boolean arm_warning_is_off(SInt32 number) {
    SInt32 index;

    if ((index = msg_index(b137_data_0063A730, number)) == -1) {
        return FALSE;
    }
    return msg_is_off(b137_data_0063A730, index);
}

// 0x468880: #pragma warning on|off(number): the old state kept for reset
static void arm_warning_change(SInt32 number, Boolean off) {
    ArmWarningSave* save;

    for (save = (ArmWarningSave*)b137_data_00607498; save; save = save->next) {
        if (save->used) {
            if (save->number == number) {
                break;
            }
        } else {
            goto use;
        }
    }
    save = galloc(sizeof(ArmWarningSave));
    save->next = (ArmWarningSave*)b137_data_00607498;
    b137_data_00607498 = save;
use:
    save->wasoff = arm_warning_is_off(number);
    save->number = number;
    save->used = TRUE;
    arm_warning_set(number, off);
}

// 0x4688F0: #pragma warning reset(number): as it was before the first on or off
static void arm_warning_reset(SInt32 number) {
    ArmWarningSave* save;

    for (save = (ArmWarningSave*)b137_data_00607498; save; save = save->next) {
        if (save->used && save->number == number) {
            arm_warning_set(number, save->wasoff);
            save->used = FALSE;
            return;
        }
    }
    arm_warning_set(number, FALSE);
}

// 0x468940: #pragma warning on|off|reset(number, ...); the Microsoft form, warning(disable: n ...,
// push, ...), is read and does nothing
static Boolean arm_pragma_warning(struct CPrepPragma* pragma) {
    const char* s;
    Boolean off;
    Boolean reset;
    short t;

    off = FALSE;
    reset = FALSE;
    t = CPrep_PLexLine(FALSE);
    if (t == '(') {
        for (;;) {
            t = CPrep_PLexLine(FALSE);
            if (t == TK_IDENTIFIER) {
                s = tkidentifier->name;
                if (strcmp(s, "enable") &&
                    strcmp(s, "disable") &&
                    strcmp(s, "push") &&
                    strcmp(s, "pop")) {
                    return FALSE;
                }
            } else if (t != TK_DEFAULT) {
                return FALSE;
            }
            t = CPrep_PLexLine(FALSE);
            if (t == ':') {
                if (CPrep_PLexLine(FALSE) != TK_INTCONST) {
                    return FALSE;
                }
                while ((t = CPrep_PLexLine(FALSE)) == TK_INTCONST) {}
            }
            if (t != ',') {
                return t == ')';
            }
        }
    }
    if (t != TK_IDENTIFIER) {
        return FALSE;
    }
    s = tkidentifier->name;
    if (!strcmp(s, "on")) {
        off = FALSE;
    } else if (!strcmp(s, "off")) {
        off = TRUE;
    } else if (!strcmp(s, "reset")) {
        reset = TRUE;
    } else {
        return FALSE;
    }
    if (CPrep_PLexLine(FALSE) != '(') {
        return FALSE;
    }
    t = CPrep_PLexLine(FALSE);
    if (t != ')' && t != TK_INTCONST) {
        return FALSE;
    }
    while (t == TK_INTCONST) {
        if (reset) {
            arm_warning_reset(CInt64_GetULong(&tkintconst));
        } else {
            arm_warning_change(CInt64_GetULong(&tkintconst), off);
        }
        if ((t = CPrep_PLexLine(FALSE)) != ',') {
            break;
        }
        t = CPrep_PLexLine(FALSE);
    }
    return t == ')';
}

// 0x468320: #pragma optimization_level 0-4 | reset
static Boolean arm_pragma_optimization_level(struct CPrepPragma* pragma) {
    short t;
    int lv;

    if (!notendofline()) {
        return FALSE;
    }
    t = plex();
    if (t == TK_INTCONST) {
        lv = CInt64_GetULong(&tkintconst);
        if (lv >= 0 && lv <= 4) {
            if (copts.crippled && lv > 1) {
                CPrep_PragmaWarning(ERR_ILLEGAL_OPTIMIZATION_LEVEL_LIMITED);
                lv = 1;
            }
            CPrep_PushOption(OPT_OFFSET(optimization_level), lv);
            b137_func_0046B080(&cparams);
            b137_func_0046B050(&cparams);
            return TRUE;
        }
        CPrep_Error(ERR_NUMBER_OUT_RANGE);
    } else if (t == TK_IDENTIFIER && !strcmp(tkidentifier->name, "reset")) {
        CPrep_PopOption(OPT_OFFSET(optimization_level));
        b137_func_0046B080(&cparams);
        b137_func_0046B050(&cparams);
        return TRUE;
    } else {
        CPrep_Error(ERR_ILLEGAL_TOKEN);
    }
    skipendofline();
    return TRUE;
}

#endif
