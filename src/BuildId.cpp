// BuildId.cpp — the only file that receives the commit id at build time.
//
// extra_script.py passes FW_BUILD_COMMIT to this file alone, so a new commit
// recompiles only this file. A build without that script (or without git)
// gets "unknown".
#include "BuildId.h"

#ifndef FW_BUILD_COMMIT
#define FW_BUILD_COMMIT "unknown"
#endif

const char* buildCommit() { return FW_BUILD_COMMIT; }
