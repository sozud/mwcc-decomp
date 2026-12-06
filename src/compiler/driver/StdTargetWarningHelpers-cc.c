#include "driver/StdTargetWarningHelpers-cc.h"
#include "driver/parser.h"
#include "driver/pref_structs.h"
#include "driver/StringUtils.h"

#if MWCC_ARM
// b137 keeps most warnings in the "C/C++ Warnings" panel itself; two pragma settings remain
// here (0x63CCAC)
typedef struct PExtraWarningC {
    UInt8 warn_largeargs;
    UInt8 warn_any_ptr_int_conv;
} PExtraWarningC;

PExtraWarningC pExtraWarningC = {0};

int TargetSetWarningFlags(short val, Boolean set) {
    switch (val) {
        case 'Ip':
            pWarningC.warn_illpragma = set;
            break;
        case 'Ed':
            pWarningC.warn_emptydecl = set;
            break;
        case 'Pu':
            pWarningC.warn_possunwant = set;
            break;
        case 'Uv':
            pWarningC.warn_unusedvar = set;
            break;
        case 'Ua':
            pWarningC.warn_unusedarg = set;
            break;
        case 'Ec':
            pWarningC.warn_extracomma = set;
            break;
        case 'Pd':
            pWarningC.pedantic = set;
            break;
        case 'Hv':
            pWarningC.warn_hidevirtual = set;
            break;
        case 'Ic':
            pWarningC.warn_implicitconv = set;
            break;
        case 'Ni':
            pWarningC.warn_notinlined = set;
            break;
        case 'Sc':
            pWarningC.warn_structclass = set;
            break;
        case 'Pa':
            pWarningC.warn_padding = set;
            break;
        case 'Se':
            pWarningC.warn_no_side_effect = set;
            break;
        case 'PI':
            pWarningC.warn_ptr_int_conv = set;
            break;
        case 'Nu':
            pWarningC.warn_resultnotused = set;
            break;
        case 'Um':
            pWarningC.warn_undefmacro = set;
            break;
        case 'Mr':
            pWarningC.warn_missingreturn = set;
            break;
        case 'Tp':
            pWarningC.warn_illtokenpasting = set;
            break;
        case 'If':
            pWarningC.warn_impl_i2f_conv = set;
            break;
        case 'Ii':
            pWarningC.warn_impl_f2i_conv = set;
            break;
        case 'Is':
            pWarningC.warn_impl_s2u_conv = set;
            break;
        case 'Fc':
            pWarningC.warn_filenamecaps = set;
            break;
        case 'Fs':
            pWarningC.warn_filenamecapssystem = set;
            break;
        case 'P*':
            pExtraWarningC.warn_any_ptr_int_conv = set ? PR_ON : PR_OFF;
            break;
        case 'La':
            pExtraWarningC.warn_largeargs = set ? PR_ON : PR_OFF;
            break;
        case 'We':
            pWarningC.warningerrors = set;
            break;
        case 'Cp':
            pFrontEndC.checkprotos = set;
            break;
        default:
            return FALSE;
    }

    return TRUE;
}

void TargetDisplayWarningOptions(Handle txt) {
    HPrintF(txt, "C language warning options:\n");
    if (pWarningC.warn_illpragma) {
        HPrintF(txt, "\t- illegal pragmas\n");
    }
    if (pWarningC.warn_emptydecl) {
        HPrintF(txt, "\t- empty declarations\n");
    }
    if (pWarningC.warn_possunwant) {
        HPrintF(txt, "\t- possible unwanted effects\n");
    }
    if (pWarningC.warn_unusedvar) {
        HPrintF(txt, "\t- unused variables\n");
    }
    if (pWarningC.warn_unusedarg) {
        HPrintF(txt, "\t- unused arguments\n");
    }
    if (pWarningC.warn_extracomma) {
        HPrintF(txt, "\t- extra commas\n");
    }
    if (pWarningC.pedantic) {
        HPrintF(txt, "\t- pedantic\n");
    }
    if (pWarningC.warn_hidevirtual) {
        HPrintF(txt, "\t- hidden virtual functions\n");
    }
    if (pWarningC.warn_notinlined) {
        HPrintF(txt, "\t- 'inline' not performed\n");
    }
    if (pWarningC.warn_structclass) {
        HPrintF(txt, "\t- struct/class conflict\n");
    }
    if (pWarningC.warn_missingreturn) {
        HPrintF(txt, "\t- return without value in non-void-returning function\n");
    }
    if (pWarningC.warn_undefmacro) {
        HPrintF(txt, "\t- undefined macros used in #if/#elif\n");
    }
    if (pWarningC.warn_no_side_effect) {
        HPrintF(txt, "\t- use of expressions as statements without side effects\n");
    }
    if (pWarningC.warn_padding) {
        HPrintF(txt, "\t- padding added between struct members\n");
    }
    if (pWarningC.warn_resultnotused) {
        HPrintF(txt, "\t- result of non-void function call not used\n");
    }
    if (pExtraWarningC.warn_largeargs == 1) {
        HPrintF(txt, "\t- large args passed to unprototyped functions\n");
    }
    if (pWarningC.warn_implicitconv) {
        HPrintF(txt, "\t- implicit conversions\n");
    }
    if (pWarningC.warn_impl_i2f_conv) {
        HPrintF(txt, "\t- implicit conversions of integers to floats\n");
    }
    // b137 tests the integer-to-float setting again here, and prints the same line
    if (pWarningC.warn_impl_i2f_conv) {
        HPrintF(txt, "\t- implicit conversions of integers to floats\n");
    }
    if (pWarningC.warn_impl_s2u_conv) {
        HPrintF(txt, "\t- implicit conversions between signed/unsigned integers\n");
    }
    if (pWarningC.warn_ptr_int_conv) {
        HPrintF(txt, "\t- lossy integer/pointer conversions\n");
    }
    if (pWarningC.warn_illtokenpasting) {
        HPrintF(txt, "\t- invalid use of token pasting operator\n");
    }
    if (pWarningC.warn_filenamecaps) {
        HPrintF(txt, "\t- incorrect capitalization of #include files\n");
    }
    if (pWarningC.warn_filenamecapssystem) {
        HPrintF(txt, "\t- incorrect capitalization of system #include files\n");
    }
    if (pExtraWarningC.warn_any_ptr_int_conv == 1) {
        HPrintF(txt, "\t- any integer/pointer conversion\n");
    }
    if (pFrontEndC.checkprotos) {
        HPrintF(txt, "\t- checking prototypes\n");
    }
    if (pWarningC.warningerrors) {
        HPrintF(txt, "\t- warnings are errors\n");
    } else {
        HPrintF(txt, "\t- warnings are not errors\n");
    }
}
#else
typedef struct PExtraWarningC {
    UInt8 warn_largeargs;
    UInt8 warn_padding;
    UInt8 warn_resultnotused;
    UInt8 warn_ptr_int_conv;
    UInt8 warn_no_side_effect;
#if MWCCPSP
    UInt8 warn_undefmacro;
#endif
} PExtraWarningC;

PExtraWarningC pExtraWarningC = {0};
// clang-format off
Pragma warningPragmas[] = {
    {&pExtraWarningC.warn_largeargs, "warn_largeargs", 0},
    {&pExtraWarningC.warn_padding, "warn_padding", 0},
    {&pExtraWarningC.warn_resultnotused, "warn_resultnotused", 0},
    {&pExtraWarningC.warn_ptr_int_conv, "warn_ptr_int_conv", 0},
    {&pExtraWarningC.warn_no_side_effect, "warn_no_side_effect", 0},
#if MWCCPSP
    {&pExtraWarningC.warn_undefmacro, "warn_undefmacro", 0},
#endif
    {0, 0, 0}
};
// clang-format on

int TargetSetWarningFlags(short val, Boolean set) {
    switch (val) {
        case 'Ip':
            pWarningC.warn_illpragma = set;
            break;
        case 'Ed':
            pWarningC.warn_emptydecl = set;
            break;
        case 'Pu':
            pWarningC.warn_possunwant = set;
            break;
        case 'Uv':
            pWarningC.warn_unusedvar = set;
            break;
        case 'Ua':
            pWarningC.warn_unusedarg = set;
            break;
        case 'Ec':
            pWarningC.warn_extracomma = set;
            break;
        case 'Pd':
            pWarningC.pedantic = set;
            break;
        case 'Hv':
            pWarningC.warn_hidevirtual = set;
            break;
        case 'Ic':
            pWarningC.warn_implicitconv = set;
            break;
        case 'Ni':
            pWarningC.warn_notinlined = set;
            break;
        case 'Sc':
            pWarningC.warn_structclass = set;
            break;
        case 'Pa':
            pExtraWarningC.warn_padding = set ? PR_ON : PR_OFF;
            break;
        case 'Nu':
            pExtraWarningC.warn_resultnotused = set ? PR_ON : PR_OFF;
            break;
        case 'Se':
            pExtraWarningC.warn_no_side_effect = set ? PR_ON : PR_OFF;
            break;
        case 'PI':
            pExtraWarningC.warn_ptr_int_conv = set ? PR_ON : PR_OFF;
            break;
#if MWCCPSP
        case 'Um':
            pExtraWarningC.warn_undefmacro = set ? PR_ON : PR_OFF;
            break;
#endif
        case 'La':
            pExtraWarningC.warn_largeargs = set ? PR_ON : PR_OFF;
            break;
        case 'We':
            pWarningC.warningerrors = set;
            break;
        case 'Cp':
            pFrontEndC.checkprotos = set;
            break;
        default:
            return FALSE;
    }

    return TRUE;
}

void TargetDisplayWarningOptions(Handle txt) {
    HPrintF(txt, "C language warning options:\n");
    if (pWarningC.warn_illpragma) {
        HPrintF(txt, "\t- illegal pragmas\n");
    }
    if (pWarningC.warn_emptydecl) {
        HPrintF(txt, "\t- empty declarations\n");
    }
    if (pWarningC.warn_possunwant) {
        HPrintF(txt, "\t- possible unwanted effects\n");
    }
    if (pWarningC.warn_unusedvar) {
        HPrintF(txt, "\t- unused variables\n");
    }
    if (pWarningC.warn_unusedarg) {
        HPrintF(txt, "\t- unused arguments\n");
    }
    if (pWarningC.warn_extracomma) {
        HPrintF(txt, "\t- extra commas\n");
    }
    if (pWarningC.pedantic) {
        HPrintF(txt, "\t- pedantic\n");
    }
    if (pWarningC.warn_hidevirtual) {
        HPrintF(txt, "\t- hidden virtual functions\n");
    }
    if (pWarningC.warn_implicitconv) {
        HPrintF(txt, "\t- implicit conversions\n");
    }
    if (pWarningC.warn_notinlined) {
        HPrintF(txt, "\t- 'inline' not performed\n");
    }
    if (pWarningC.warn_structclass) {
        HPrintF(txt, "\t- struct/class conflict\n");
    }
    if (pExtraWarningC.warn_largeargs == 1) {
        HPrintF(txt, "\t- large args passed to unprototyped functions\n");
    }
    if (pExtraWarningC.warn_padding == 1) {
        HPrintF(txt, "\t- padding added between struct members\n");
    }
    if (pExtraWarningC.warn_resultnotused == 1) {
        HPrintF(txt, "\t- result of non-void function call not used\n");
    }
    if (pExtraWarningC.warn_no_side_effect == 1) {
        HPrintF(txt, "\t- use of expressions as statements without side effects\n");
    }
    if (pExtraWarningC.warn_ptr_int_conv == 1) {
        HPrintF(txt, "\t- implicit integer/pointer conversions\n");
    }
#if MWCCPSP
    if (pExtraWarningC.warn_undefmacro == 1) {
        HPrintF(txt, "\t- undefined macros used in #if/#elif\n");
    }
#endif
    if (pFrontEndC.checkprotos) {
        HPrintF(txt, "\t- checking prototypes\n");
    }
    if (pWarningC.warningerrors) {
        HPrintF(txt, "\t- warnings are errors\n");
    } else {
        HPrintF(txt, "\t- warnings are not errors\n");
    }
}
#endif
