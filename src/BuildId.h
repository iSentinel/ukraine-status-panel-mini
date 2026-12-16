// BuildId.h — which source commit this firmware was built from.
//
// The release number (FW_VERSION_FULL in BuildInfo.h) can be the same for
// many test builds. The commit tells them apart: /api/status reports it in
// full as "build", and the Wi-Fi setup screen shows a short form of it.
// It names the source only: to be sure which file a panel runs, compare the
// variant and the SHA-256 of the .bin as well (docs/BUILD.md).
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// The full git commit id. It ends in "-dirty" when the build had edited or
// new files, in "-unchecked" when git could not tell, and is "unknown"
// without git (tools/build_commit.py decides, at build time).
const char* buildCommit();

namespace uspmini {

// Commit characters the setup screen shows (the full id is 64 characters
// in this repository and does not fit on one line).
constexpr size_t kShortCommitChars = 12;

// "<version> <first 12 characters of the commit><its ending>" into `out`,
// for example "0.6.0 3b6cf4ad9edb-dirty". The ending ("-dirty",
// "-unchecked") is kept because it changes what the commit means. A commit
// without a "-" ending, like "unknown", is shortened the same way.
inline void buildLabel(const char* version, const char* commit,
                       char* out, size_t size) {
  const char* ending = strchr(commit, '-');
  if (!ending) ending = "";
  const size_t idChars = strlen(commit) - strlen(ending);
  const int shown = (int)(idChars < kShortCommitChars ? idChars
                                                      : kShortCommitChars);
  snprintf(out, size, "%s %.*s%s", version, shown, commit, ending);
}

}  // namespace uspmini
