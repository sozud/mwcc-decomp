#include "compiler/mwcc_core.h"
#include "compiler/CPrep.h"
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
#if MWCC_CORE == MWCC_CORE_B52
extern void IRO_InitializeAllocators(void);
extern void IRO_TerminateAllocators(void);
#endif

#if !MWCCPSP // 3.0.1: natural alignment (CPrep_PushOption allocates 12 bytes)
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
    COPTS_B210_OPTION("mwabi_bitfields", mwabi_bitfields)
    "fastmath", OPT_OFFSET(fastmath),
    "volatileasm", OPT_OFFSET(volatileasm),
    "memoryrewrite", OPT_OFFSET(memoryrewrite),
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
    COPTS_B210_OPTION("mwabi_bitfields", mwabi_bitfields)
    "sym", OPT_OFFSET(filesyminfo),
    "symstringtypes", OPT_OFFSET(symstringtypes),
    NULL, 0
};
#else
CompilerOption compileroptions[] = {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    "little_endian", 0x4000 | OPT_OFFSET(littleendian),
#else
    "little_endian", OPT_FLAG_NOPRAGMA | OPT_OFFSET(littleendian),
#endif
    "longlong", OPT_OFFSET(longlong),
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    "usefloatacc", OPT_OFFSET(usefloatacc),
    "padloop", OPT_OFFSET(padloop),
    "dividefix", OPT_OFFSET(dividefix),
#if MWCC_CORE != MWCC_CORE_B233 // not in 2.3.3's copts (0xD2 bytes)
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
    "objective_c", OPT_OFFSET(objective_c),
    "objc_strict", OPT_OFFSET(objc_strict),
#endif
#if MWCC_CORE != MWCC_CORE_B52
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
#if MWCC_CORE != MWCC_CORE_B233 // not in 2.3.3's copts (0xD2 bytes)
    "inline_bottom_up", OPT_OFFSET(inline_bottom_up),
#endif
#if MWCC_CORE == MWCC_CORE_B52
    "inline_bottom_up_once", OPT_OFFSET(inline_bottom_up_once),
#endif
    "defer_codegen", OPT_OFFSET(defer_codegen),
    "direct_to_som", OPT_OFFSET(direct_to_som),
    "SOMCheckEnvironment", OPT_OFFSET(som_env_check),
    "SOMCallOptimization", OPT_OFFSET(som_call_optimize),
    "bool", OPT_OFFSET(booltruefalse),
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
    "c99", OPT_OFFSET(c9x),
#endif
    "float_constants", OPT_OFFSET(float_constants),
    "no_static_dtors", OPT_OFFSET(no_static_dtors),
    "longlong_prepeval", OPT_OFFSET(longlong_prepeval),
    "const_strings", OPT_OFFSET(const_strings),
    "dumpir", OPT_OFFSET(dumpir),
    "experimental", OPT_OFFSET(experimental),
#if MWCC_CORE == MWCC_CORE_B52
    "late_fixes", OPT_OFFSET(late_fixes),
#endif
    "gcc_extensions", OPT_OFFSET(gcc_extensions),
    "stdc_fp_contract", OPT_OFFSET(stdc_fp_contract),
    "stdc_fenv_access", OPT_OFFSET(stdc_fenv_access),
    "stdc_cx_limitedr", OPT_OFFSET(stdc_cx_limitedr),
#if MWCC_CORE != MWCC_CORE_B233 // not in 2.3.3's copts (0xD2 bytes)
    "old_argmatch", OPT_OFFSET(old_argmatch),
    "optEH", OPT_OFFSET(optEH),
    "optEH2", OPT_OFFSET(optEH2),
    "new_mangler", OPT_OFFSET(new_mangler),
#endif
#if MWCC_CORE == MWCC_CORE_B52
    "parse_func_templ", OPT_OFFSET(parse_func_templ),
    "parse_mfunc_templ", OPT_OFFSET(parse_mfunc_templ),
    "old_depfunc_lookup", OPT_OFFSET(old_depfunc_lookup),
    "show_error_filestack", OPT_OFFSET(show_error_filestack),
    "defer_defarg_parsing", OPT_OFFSET(defer_defarg_parsing),
    "reg_class_allocs", OPT_OFFSET(reg_class_allocs),
    "old_pragma_once", OPT_OFFSET(old_pragma_once),
    "new_calldeduction", OPT_OFFSET(new_calldeduction),
#endif
#if MWCC_CORE != MWCC_CORE_B233 && MWCC_CORE != MWCC_CORE_B011126 // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "fullpath_file", OPT_OFFSET(fullpath_file),
#endif
#if MWCC_CORE == MWCC_CORE_B52
    "opt_classresults", OPT_OFFSET(opt_classresults),
    "ushort_wchar_t", 0x8000 | OPT_OFFSET(ushort_wchar_t),
    "microsoft_exceptions", 0x8000 | OPT_OFFSET(microsoft_EH),
#else
    "microsoft_exceptions", OPT_OFFSET(microsoft_EH),
#endif
    "microsoft_RTTI", OPT_OFFSET(microsoft_EH),
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#if MWCC_CORE != MWCC_CORE_B52
#if MWCC_CORE != MWCC_CORE_B233 && MWCC_CORE != MWCC_CORE_B011126 // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "stdc_libfuncname_redefined", 0x8000 | OPT_OFFSET(no_ansi_lib_builtin),
#endif
#endif
#else
    "stdc_libfuncname_redefined", (short)(OPT_FLAG_RECONFIGURE | OPT_OFFSET(no_ansi_lib_builtin)),
#endif
#if MWCC_CORE != MWCC_CORE_B52
#if MWCC_CORE != MWCC_CORE_B233 && MWCC_CORE != MWCC_CORE_B011126 // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "no-ansi-lib-builtin", OPT_OFFSET(no_ansi_lib_builtin),
#endif
#endif
    "warning_errors", OPT_OFFSET(warningerrors),
#if MWCC_CORE == MWCC_CORE_B52
    "access_errors", OPT_OFFSET(access_errors),
#endif
    "extended_errorcheck", OPT_OFFSET(pedantic),
    "check_header_flags", OPT_OFFSET(checkprecompflags),
#if MWCC_CORE == MWCC_CORE_B52
    "suppress_warnings", OPT_OFFSET(supress_warnings),
#else
#if MWCC_CORE != MWCC_CORE_B233 // not in 2.3.3's copts (0xD2 bytes)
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
#if MWCC_CORE == MWCC_CORE_B52
    "warn_impl_i2f_conv", OPT_OFFSET(warn_impl_i2f_conv),
    "warn_impl_f2i_conv", OPT_OFFSET(warn_impl_f2i_conv),
    "warn_impl_s2u_conv", OPT_OFFSET(warn_impl_s2u_conv),
#endif
    "warn_notinlined", OPT_OFFSET(warn_notinlined),
    "warn_structclass", OPT_OFFSET(warn_structclass),
    "warn_padding", OPT_OFFSET(warn_padding),
    "warn_no_side_effect", OPT_OFFSET(warn_no_side_effect),
    "warn_resultnotused", OPT_OFFSET(warn_resultnotused),
#if MWCC_CORE != MWCC_CORE_B233 // not in 2.3.3's copts (0xD2 bytes)
    "warn_ptr_int_conv", OPT_OFFSET(warn_ptr_int_conv),
#endif
#if MWCC_CORE == MWCC_CORE_B52
    "warn_no_typename", OPT_OFFSET(warn_no_typename),
    "warn_filenamecaps", OPT_OFFSET(warn_filenamecaps),
    "warn_filenamecaps_system", OPT_OFFSET(warn_filenamecaps_system),
    "warn_no_explicit_virtual", OPT_OFFSET(warn_no_explicit_virtual),
    "warn_pch_portability", OPT_OFFSET(warn_pch_portability),
#endif
#if MWCC_CORE != MWCC_CORE_B233 && MWCC_CORE != MWCC_CORE_B011126 // not in 2.3.3's copts (0xD2 bytes) nor 011126's (0x534248)
    "warn_uninitializedvar", OPT_OFFSET(warn_uninitializedvar),
#endif
#if MWCC_CORE == MWCC_CORE_B52
    "warn_illunionmembers", OPT_OFFSET(warn_illunionmembers),
    "warn_undefmacro", OPT_OFFSET(warn_undefmacro),
#endif
    "align_array_members", OPT_OFFSET(alignarraymembers),
    "dont_reuse_strings", OPT_OFFSET(dont_reuse_strings),
    "pool_strings", OPT_OFFSET(poolstrings),
    "explicit_zero_data", OPT_OFFSET(explicit_zero_data),
    "readonly_strings", OPT_OFFSET(readonly_strings),
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE != MWCC_CORE_B233 // not in 2.3.3's copts (0xD2 bytes)
    "opt_pointer_analysis", OPT_OFFSET(opt_pointer_analysis),
#endif
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE != MWCC_CORE_B233 // not in 2.3.3's copts (0xD2 bytes)
    "block_assign", OPT_OFFSET(block_assign),
#endif
    "has8bytebitfields", OPT_OFFSET(has8bytebitfields),
    "sym", OPT_OFFSET(filesyminfo),
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCCPSP && !MWCCPS2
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
static CPrepFileInfo* cprep_extrafile;
#endif
static UInt32 linetick;
static UInt8 waslockedmacro;
static UInt8 include_once;
#if MWCC_CORE == MWCC_CORE_B52
static Boolean cprep_warned_pch_once; // 3.0.1's; b52 0x584964 (cleared by setupprep)
#endif
static SInt32 now_time;
static SInt32 lineoffset;
static UInt8 was_prep_error;
static UInt8 cprep_hasprepline;
static UInt8 cprep_incondexpr;
static PackStack cprep_packstack[128];
static SInt16 cprep_packstackp;
static Macro lineM;
static Macro fileM;
static Macro dateM;
static Macro timeM;
static Macro stdcM;
static Macro stcvM;
static Macro stchM;
static Macro casmM;
static Macro cpplM;
static Macro MWRSM;
static Macro dtsomM;
static Macro ecppM;
#if MWCC_CORE == MWCC_CORE_B52
static Macro ia64M; // 3.0.1's __IA64_CPP_ABI__, inserted by b52 too (0x43BBDE)
#endif
#if MWCCPSP
static Macro ia64M; // 3.0.1: __IA64_CPP_ABI__
#endif
static Macro optiM;
static Macro trgtM;
#if MWCC_CORE == MWCC_CORE_B52
static Macro envM;
#endif
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
static Macro envM;
#endif
GList pplist;
static COptsPush* coptpushs;
static COptPush* coptpush;
static CompilerLinkerOptions* coptssave;
static UInt8 dofreeaheap;
static GList mlist;
static Handle ts_buffer;
static TStreamElement* ts_first;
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

#if MWCCPSP && !MWCCPS2 // b210 keeps 2.4.7's 128 KB
#define CPREP_MACRO_LIMIT 0x100000 // 3.0.1: expanded macro text up to 1 MB
#else
#define CPREP_MACRO_LIMIT 0x20000
#endif
#endif
static void prepmacro(Macro* macro);
static void prepifskip(void);
static void gotonexttoken(void);

#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
    char buf[260];
    const char* name;
#else
    static char fname[64];
#endif

#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
    CPrep_InsertSpecialMacro(&ia64M, "__IA64_CPP_ABI__");
    CPrep_InsertSpecialMacro(&envM, "__env_var");
#endif
#if MWCCPSP
    CPrep_InsertSpecialMacro(&ia64M, "__IA64_CPP_ABI__");
#endif
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
    CPrep_InsertSpecialMacro(&envM, "__env_var");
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

#if MWCCPSP
extern Boolean data_00625EC1;

// 3.0.1 (0x445770): no reconfiguration or ELF setup here; '$' is an
// identifier character when #pragma dollar_identifiers is on
int setupprep(void) {
    int x;

    now_time = time(NULL);
    lineoffset = 0;
    include_once = FALSE;
    cprep_warned_pch_once = FALSE;
    cprep_eoltokens = FALSE;
    data_00625EC1 = FALSE;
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
    ELF_Setup();
#endif
    return 0;
}
#endif

static unsigned int high_mem_mark;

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

#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-4)
#if MWCC_CORE == MWCC_CORE_B52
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
void CPrep_UnLex(void) {
    ++ts_preread_elements;
    --ts_current;
#if MWCCPSP
    CError_ASSERT(1384, ts_current >= ts_first);
#else
#if MWCC_CORE == MWCC_CORE_B233
    CError_ASSERT(1269, ts_current >= ts_first);
#else
    CError_ASSERT(909, ts_current >= ts_first);
#endif
#endif
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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

#if MWCCPSP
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

#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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

void CPrep_NewFileOffsetInfo(FileOffsetInfo* foi, TStreamElement* ts) {
    if (!ts || !ts->tokenfile) {
        if (ts_first < ts_current) {
            foi->file = ts_current[-1].tokenfile;
            foi->tokenline = ts_current[-1].tokenline;
#if MWCC_CORE != MWCC_CORE_B233
            foi->tokenoffset = ts_current[-1].tokenoffset;
#endif
        } else {
            foi->file = filestack[filesp];
            foi->tokenline = linenumber;
#if MWCC_CORE != MWCC_CORE_B233
            if (tokenstacklevel) {
                foi->tokenoffset = tokenstack[0].pos - filestack[filesp]->textbuffer;
            } else {
                foi->tokenoffset = pos - filestack[filesp]->textbuffer;
            }
#endif
        }
    } else {
        foi->file = ts->tokenfile;
        foi->tokenline = ts->tokenline;
#if MWCC_CORE != MWCC_CORE_B233
        foi->tokenoffset = ts->tokenoffset;
#endif
    }
    foi->is_inline = FALSE;
}

SInt32 CPrep_GetFileOffsetInfo(FileOffsetInfo* foi) {
    SInt32 p;
    SInt32 i;
    SInt32 off;

    if (ts_first < ts_current && ts_current[-1].tokenfile == foi->file) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
        i = ts_current[-1].tokenline;
        if (i > foi->tokenline) {
            foi->tokenline = i;
#else
        p = ts_current[-1].tokenline;
        if (p > foi->tokenline) {
            foi->tokenline = p;
#endif
        }
#if MWCC_CORE != MWCC_CORE_B233
        off = ts_current[-1].tokenoffset;
        if (off > foi->tokenoffset) {
            foi->tokenoffset = off;
        }
#endif
    } else if (foi->file == filestack[filesp]) {
        if (linenumber > foi->tokenline) {
            foi->tokenline = linenumber;
        }
#if MWCC_CORE != MWCC_CORE_B233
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
#if MWCC_CORE != MWCC_CORE_B233
                if (filestack[i]->pos > foi->tokenoffset) {
                    foi->tokenoffset = filestack[i]->pos;
                }
#endif
                break;
            }
        }
    }

    return foi->tokenline;
}

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-4)
#if MWCC_CORE == MWCC_CORE_B52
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
void CPrep_GetFileOffsetInfo2(FileOffsetInfo* foi, SInt32* pLine, HashNameNode** pName) {
    SInt32 p;
    SInt32 i;
    SInt32 off;

    if (ts_first < ts_current && ts_current[-1].tokenfile == foi->file) {
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#elif MWCC_CORE != MWCC_CORE_B233
        off = ts_current[-1].tokenoffset;
        if (off > foi->tokenoffset) {
            foi->tokenoffset = off;
        }
#endif
    } else if (foi->file == filestack[filesp]) {
        if (linenumber > foi->tokenline) {
            foi->tokenline = linenumber;
        }
#if MWCC_CORE != MWCC_CORE_B233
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
#if MWCC_CORE != MWCC_CORE_B233
                if (filestack[i]->pos > foi->tokenoffset) {
                    foi->tokenoffset = filestack[i]->pos;
                }
#endif
                break;
            }
        }
    }

#if MWCCPSP
    // 3.0.1 keeps the path and names the statement's file by hashing it
    *pLine = foi->tokenline;
    CError_ASSERT(2579, *pLine >= 0);
    *pName = NULL;
    {
        CPrepFileInfo* file;
        char* path;
        if ((file = foi->file) && (path = file->nameNode)) {
            *pName = GetHashNameNodeExport(path);
        }
    }
#else
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
    if (foi->file && foi->file->linedelta) {
        *pLine = linenumber;
    } else {
#endif
        *pLine = foi->tokenline;
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
    }
#endif
    CError_ASSERT(2019, *pLine >= 0);
    *pName = foi->file ? foi->file->nameNode : NULL;
#endif
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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
#if MWCCPSP
// 3.0.1: the option defaults C_Compiler starts from (0x442C40)
static void CPrep_SetDefaultOptions(void) {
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
    COPTS_B210_SET(mwabi_bitfields, TRUE);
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
    copts.delete_exception = TRUE;
    copts.som_call_optimize = TRUE;
    copts.template_patch = TRUE;
    copts.template_friends = TRUE;
    copts.simple_class_byval = TRUE;
    copts.array_new_delete = TRUE;
    copts.syspath_once = TRUE;
    copts.arg_dep_lookup = TRUE;
#if MWCC_CORE == MWCC_CORE_B233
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
#if MWCC_CORE == MWCC_CORE_B233
    COPTS_T.optEH = TRUE;
    COPTS_T.optEH2 = FALSE;
#else
    copts.optEH = TRUE;
    copts.optEH2 = FALSE;
#endif
    if (copts.cplusplus) {
        copts.const_strings = TRUE;
    }
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
    copts.inline_bottom_up = TRUE;
#endif
#if MWCC_CORE == MWCC_CORE_B233
    // 2.3.3 has only the old argument matching: its CExpr_AssignmentPromotion
    // (0x46F220) is oldassignmentpromotion (assign_check, then assign_node),
    // its argument lists always pointer_generation (0x46F500), and it has no
    // #pragma old_argmatch
    COPTS_T.old_argmatch = TRUE;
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCCPSP && !MWCCPS2
    if (tokenstacklevel >= 256) {
#else
    if (tokenstacklevel >= 128) {
#endif
        was_prep_error = TRUE;
        CError_ErrorTerm(ERR_MACROS_TOO_COMPLEX);
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    short level;
#else
    short level = tokenstacklevel;
#endif
    short c;
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
    short b69_dead;
#endif

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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

static void CPrep_MacroRedefError(char* name, Boolean* reported) {
    if (!*reported) {
        if (copts.gcc_extensions) {
            CPrep_WarningName(ERR_MACRO_REDEFINED, name);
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
#if MWCCPSP && !MWCCPS2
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

#if MWCC_CORE == MWCC_CORE_B52
static char* CPrep_GetQuotedEnvVar(char* buffer) {
    int len = 0;
    char* value;
    char c;
#endif
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
    static char* CPrep_GetQuotedEnvVar(char* buffer) {
        int len = 0;
        char* value;
        char c;
#endif

#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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

#if MWCC_CORE == MWCC_CORE_B52
    // b52 has none of the PowerPC names; structalignment comes first (0x43F340)
    if (!strcmp(tkidentifier->name, "structalignment")) {
        result = copts.structalignment;
#else
    if (!strcmp(tkidentifier->name, "scheduling")) {
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#if MWCC_CORE != MWCC_CORE_B52
        result = COPTS_X.schedule_factor != 0;
#endif
#else
        result = copts.schedule_factor != 0;
#endif
#if MWCC_CORE != MWCC_CORE_B52
    } else if (!strcmp(tkidentifier->name, "floatingpoint")) {
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#if MWCC_CORE != MWCC_CORE_B52
        result = COPTS_X.use_fp;
#endif
#else
        result = copts.use_fp;
#endif
#if MWCC_CORE != MWCC_CORE_B52
    } else if (!strcmp(tkidentifier->name, "sfp_emulation")) {
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#if MWCC_CORE != MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
            c = *p;
            p++;
            if (!c) {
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

#if MWCC_CORE != MWCC_CORE_B011126 // 011126 has none (XpandSpecialMacro)
    static void CPrep_GetQuotedFileName(char* buffer) {
#if MWCCPS2
        char filename[260]; // b210: MAX_PATH, the name read as a C string
#else
        char filename[256];
#endif
        char* src;
        int len;

#if MWCC_CORE == MWCC_CORE_B233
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

#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B011126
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
#if MWCC_CORE == MWCC_CORE_B52
        sprintf(cprep_mwerks_version, "0x%lx", 0x3004L); // b52 0x43FCF5
        return cprep_mwerks_version;
#else
        return "0x2407";
#endif
#endif
        } else if (macro == &cpplM) {
            return "199711L";
        } else if (macro == &dtsomM) {
            return copts.direct_to_som ? "1" : "0";
        } else if (macro == &ecppM) {
            return copts.ecplusplus ? "1" : "0";
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
        } else if (macro == &envM) {
            CPrep_GetQuotedEnvVar(buf);
            goto do_string;
#endif
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
                    char quote = 0;
#endif
                    while ((character = *argumentText++) != 0) {
                        switch (character) {
#if MWCC_CORE == MWCC_CORE_B52
                            case TK_MACRO_NOEXPAND:
                            case TK_MACRO_BOUNDARY:
                                break;
#endif
                            case '"':
#if MWCC_CORE == MWCC_CORE_B52
                                quote = (quote == '"') ? 0 : '"';
#endif
                                AppendGListByte(&mlist, '\\');
#if MWCC_CORE == MWCC_CORE_B52
                                AppendGListByte(&mlist, '"');
                                break;
#endif
                            case '\'':
#if MWCC_CORE == MWCC_CORE_B52
                                quote = (quote == '\'') ? 0 : '\'';
#endif
                                AppendGListByte(&mlist, character);
#if MWCC_CORE == MWCC_CORE_B52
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

#if MWCCPSP
        opt->value = ((UInt8*)&copts)[(UInt32)id];
#else
    opt->value = ((UInt8*)&copts)[id];
#endif
        opt->id = id;
        opt->pushed = TRUE;
#if MWCCPSP
        ((UInt8*)&copts)[(UInt32)id] = value;
#else
    ((UInt8*)&copts)[id] = value;
#endif
    }

    void CPrep_PopOption(SInt32 id) {
        struct COptPush* opt;

        for (opt = coptpush; opt; opt = opt->next) {
            if (opt->pushed && opt->id == id) {
#if MWCCPSP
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

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-4)
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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

        if (cparamblkptr->preprocess) {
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

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
                        if (!lv) {
                            lv = -1;
                        }
                        copts.inlinelevel = lv;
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#if defined(__MWERKS__)
#pragma dont_inline reset
#endif
#endif

    static void CPrep_PragmaInlineMaxSize(void) {
        if (notendofline() && plex() == '(' && notendofline()) {
            switch (plex()) {
                case TK_INTCONST:
#if MWCC_CORE == MWCC_CORE_B233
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

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#if defined(__MWERKS__)
#pragma dont_inline on // b69 calls the header inlines out of line here
#endif
#endif
    static void CPrep_PragmaInlineMaxTotalSize(void) {
        if (notendofline() && plex() == '(' && notendofline()) {
            switch (plex()) {
                case TK_INTCONST:
#if MWCC_CORE == MWCC_CORE_B233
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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

        if (cparamblkptr->preprocess) {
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
#if MWCC_CORE == MWCC_CORE_B233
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
        char str[128];
        char* ptr;
#endif
        int start_tokenstacklevel;
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
    extern int COS_FileMakeSpec(CWFileSpec * spec, const char* path); // 0x439800

    // 3.0.1: a #line file name only renames the current file
    static void prepline(void) {
        short t;
        short len;
        char buf[256];
        char* path;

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

        path = filestack[filesp]->nameNode ? filestack[filesp]->nameNode
                                           : CTool_GetPathName(&filestack[filesp]->textfile, NULL);
        filestack[filesp]->nameNode = path;
        COS_FileMakeSpec(&filestack[filesp]->textfile, buf);
        goendofline();

        if (preprocessing_only && !copts.simple_prepdump) {
            CPrep_PreprocessDumpFileInfo(FALSE);
        }
    }
#elif MWCC_CORE
#if MWCC_CORE == MWCC_CORE_B52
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

#if MWCC_CORE == MWCC_CORE_B52
    // b52 inlines CPrep_GetSourceFilePath and names files by path
    if (!filestack[filesp]->nameNode) {
        filestack[filesp]->nameNode = CTool_GetPathName(&filestack[filesp]->textfile, NULL);
    }
    COS_FileMakeSpec(&filestack[filesp]->textfile, buf);
#else
    CTool_CtoPstr(buf);
#if MWCC_CORE != MWCC_CORE_B233 // 2.3.3 keeps no name in the file info
    filestack[filesp]->nameNode = CPrep_GetSourceFilePath(filestack[filesp]);
#endif
    COS_FileMakeFSSpec(&filestack[filesp]->textfile, (StringPtr)buf);
#endif
    goendofline();

#if MWCC_CORE != MWCC_CORE_B233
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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

#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if !MWCC_CORE || MWCC_CORE > MWCC_CORE_B52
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

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-24)
#if MWCC_CORE == MWCC_CORE_B52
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
static void prepelif(void) {
#if MWCCPSP
    int state;

    if (iflevel <= 0 ||
        (state = ifstack[iflevel - 1].state) == IfState_ElseActive ||
        state == IfState_ElseDone) {
        CPrep_Error(ERR_PRECEDING_IF_MISSING);
        skipendofline();
        return;
    }

    switch (state) {
#else
        if (iflevel <= 0 ||
            ifstack[iflevel - 1].state == IfState_ElseActive ||
            ifstack[iflevel - 1].state == IfState_ElseDone) {
            CPrep_Error(ERR_PRECEDING_IF_MISSING);
            skipendofline();
            return;
        }

        switch (ifstack[iflevel - 1].state) {
#endif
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
#if MWCC_CORE == MWCC_CORE_B233
                CError_FATAL(5833);
#else
                CError_FATAL(5787);
#endif
#endif
    }
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT 0
#endif
#if MWCCPSP
#undef CError_B119_SHIFT
#define CError_B119_SHIFT 0
#undef CError_B145_SHIFT
#define CError_B145_SHIFT 0
#endif

#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
#undef CError_B69_SHIFT
#define CError_B69_SHIFT (-24)
#if MWCC_CORE == MWCC_CORE_B52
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
#if MWCC_CORE == MWCC_CORE_B233
                CError_FATAL(5871);
#else
                CError_FATAL(5825);
#endif
#endif
    }
}
#if MWCC_CORE == MWCC_CORE_B52
#undef CError_B52_SHIFT
#define CError_B52_SHIFT (0)
#endif
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
#if MWCCPSP && !(MWCCPS2 && MWCCPS2_BUILD == 119)
            return; // 3.0.1: case 13 handles the newline now (not yet in b119)
#endif
        case 13:
#if MWCCPSP && !(MWCCPS2 && MWCCPS2_BUILD == 119)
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
#if MWCCPSP
            // 3.0.1: #warning stays a warning under warning_errors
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
#if MWCC_CORE && MWCC_CORE <= MWCC_CORE_B52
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
    CPrep_Error(ERR_UNDEFINED_PREPROCESSOR_DIRECTIVE);
    skipendofline();
    macrocheck = TRUE;
}

SInt32 CPrep_BrowserTokenOffset(FileOffsetInfo* foi) {
#if MWCC_CORE == MWCC_CORE_B233 // no token offset in 2.3.3's FileOffsetInfo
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
