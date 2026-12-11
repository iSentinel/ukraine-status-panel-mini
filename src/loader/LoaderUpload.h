// LoaderUpload.h — receive a firmware file and install it only when it is good.
//
// The page sends the file to POST /update?sha256=<64 hex digits>. While the
// file arrives, every piece is checked (src/ImageCheck.h), added to a
// SHA-256 and written to the free part of the flash. Only when the whole file
// passed, and its SHA-256 equals the one the page computed before sending,
// the new firmware is marked for installation and the panel restarts. Any
// failure leaves the loader as it is, so the user can simply try again.
//
// The reply is "ok", or a short reason code that the page translates:
// gzip, not-esp8266, size, crc, truncated (from ImageCheck.h), and
// sha256 (the file changed on the way), sha-format (bad sha256 value),
// flash (the flash refused to write), aborted, no-file.
#pragma once

class ESP8266WebServer;

namespace loader {

// Called by the web server for every piece of the uploaded file.
void uploadPiece(ESP8266WebServer& server);
// Called once the request is complete: replies and, on success, restarts.
void uploadFinish(ESP8266WebServer& server);
// True while a file is arriving (the loader then leaves Wi-Fi alone).
bool uploadBusy();

}  // namespace loader
