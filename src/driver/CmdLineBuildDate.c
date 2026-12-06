#include "driver/CmdLineBuildDate.h"
#include "version.h"

#if ARM_BEFORE(126)
// mwccarm b114
const char* CMDLINE_BUILD_TIME = "14:39:17";
const char* CMDLINE_BUILD_DATE = "Mar 30 2006";
#elif ARM_BEFORE(131)
// mwccarm b126
const char* CMDLINE_BUILD_TIME = "14:03:15";
const char* CMDLINE_BUILD_DATE = "Oct 13 2006";
#elif ARM_BEFORE(136)
// mwccarm b131
const char* CMDLINE_BUILD_TIME = "23:57:37";
const char* CMDLINE_BUILD_DATE = "Apr  3 2007";
#elif ARM_BEFORE(137)
// mwccarm b136
const char* CMDLINE_BUILD_TIME = "13:35:23";
const char* CMDLINE_BUILD_DATE = "Oct  1 2007";
#elif ARM_SINCE(139)
// mwccarm b139
const char* CMDLINE_BUILD_TIME = "11:12:41";
const char* CMDLINE_BUILD_DATE = "May 29 2009";
#elif ARM_SINCE(138)
// mwccarm b138
const char* CMDLINE_BUILD_TIME = "14:51:22";
const char* CMDLINE_BUILD_DATE = "Apr  7 2008";
#elif MWCC_ARM
// mwccarm b137 (0x5AE000/0x5AE010)
const char* CMDLINE_BUILD_TIME = "20:45:07";
const char* CMDLINE_BUILD_DATE = "Jan 26 2008";
#elif MWCCPSP
// 3.0.1 (0x5AF000/0x5AF010)
const char* CMDLINE_BUILD_TIME = "03:56:49";
const char* CMDLINE_BUILD_DATE = "Aug 24 2006";
#else
#if VERSION <= VERSION_GC_2_0P2
const char* CMDLINE_BUILD_TIME = "15:14:48";
const char* CMDLINE_BUILD_DATE = "Sep 16 2002";
#elif VERSION == VERSION_GC_2_5
const char* CMDLINE_BUILD_TIME = "14:21:02";
const char* CMDLINE_BUILD_DATE = "Feb 20 2003";
#elif VERSION == VERSION_GC_2_6
const char* CMDLINE_BUILD_TIME = "14:19:11";
const char* CMDLINE_BUILD_DATE = "Jul 14 2003";
#else
const char* CMDLINE_BUILD_TIME = "17:19:15";
const char* CMDLINE_BUILD_DATE = "Jul 22 2004";
#endif
#endif
