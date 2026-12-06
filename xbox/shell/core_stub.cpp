// Linked when no game core is given (UFC_CORE_LIB unset): the shell then
// only finds the game files and reports what it saw.

#include "ufc_core.h"

extern "C" int32_t UfcCoreAvailable(void) { return 0; }
extern "C" int32_t UfcCoreRun(const UfcLaunch*) { return -1; }
