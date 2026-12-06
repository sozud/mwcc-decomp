// mwccarm 3.0 build 137: the static target (0x405EC0..0x405F50), src/psp/driver/cc-psp-mw.c for
// the DS: any OS on 'arm ', a C/C++ compiler plugin, the 'Seep' parser style.
#include "driver/cc-eabi-ppc-mw.h"
#include "driver/cc-eabi-ppc.h"
#include "driver/CWPlugins.h"
#include "driver/libimp-eabi-ppc.h"
#include "driver/oslib.h"

void GetStaticTarget(OSType* cpu, OSType* os) {
    *cpu = 'arm ';
    *os = '****';
}

void GetStaticPluginType(OSType* language, OSType* plugintype) {
    *language = Lang_C_CPP;
    *plugintype = CWDROPINCOMPILERTYPE;
}

void GetStaticParserPluginType(OSType* style) {
    *style = 'Seep';
}

int RegisterStaticTargetPlugins(void) {
    return RegisterStaticCompilerPlugin() && RegisterStaticLibImporterPlugin();
}

int RegisterStaticTargetResources(void) {
    return RegisterCompilerResources() && RegisterLibImporterResources();
}
