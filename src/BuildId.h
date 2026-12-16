// BuildId.h — which source commit this firmware was built from.
//
// The release number (FW_VERSION_FULL in BuildInfo.h) can be the same for
// many test builds. The commit tells them apart: it is shown on the Wi-Fi
// setup screen and in /api/status as "build".
#pragma once

// The short git commit id, for example "fbf153a1c2d3". It ends in "-dirty"
// when the build had edits that were not committed, and is "unknown" when
// the source had no git history (extra_script.py sets it at build time).
const char* buildCommit();
