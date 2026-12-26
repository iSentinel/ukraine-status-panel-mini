// LoaderInstall.h — write a firmware file to the flash, only when it is good.
//
// Both ways to the panel use it: the file from the phone (LoaderUpload.h)
// and the file from the Internet (LoaderOnline.h). Every piece is checked
// (src/ImageCheck.h), added to a SHA-256 and written to the free part of the
// flash. Only when the whole file passed and its SHA-256 is the expected one
// is the new firmware marked for installation. Then the copy in the flash is
// read back and its SHA-256 compared once more. Any failure leaves the
// loader as it is.
//
// Reason codes: gzip, not-esp8266, size, crc, truncated (ImageCheck.h),
// sha256 (another SHA-256 than expected), sha-format (bad expected value),
// flash (the flash refused to write, or the read-back copy differs), and
// the codes that the callers give to installFail().
#pragma once
#include <Arduino.h>

namespace loader {

// Forget the last failure: a new try begins.
void installClear();
// Start a new file. `sha256`: 64 hex digits, or empty when not known.
void installBegin(const String& sha256);
// The next piece. `total` is the size of the whole, for the progress bar
// (0: not known). After a failure the pieces are ignored.
void installPiece(uint8_t* data, size_t size, uint32_t total);
// The file is complete: last checks, then mark it for installation.
void installFinish();
// Stop: nothing is installed, the screen shows the reason code.
void installFail(const char* code);

const char* installFault();   // the reason code, or nullptr
bool installDone();           // marked for installation: restart now

}  // namespace loader
