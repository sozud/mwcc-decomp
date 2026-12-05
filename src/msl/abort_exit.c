#include "ansi_prefix.Win32.h"
#if defined(__MWERKS__) && defined(MWCCPS2_BUILD) && MWCCPS2_BUILD >= 198
#include <abort_exit_win32.c>
#else
#include <abort_exit.c>
#endif
