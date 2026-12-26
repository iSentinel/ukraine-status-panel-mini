// LoaderUpload.h — receive a firmware file and install it only when it is good.
//
// The page sends the file to POST /update?sha256=<64 hex digits>, with the
// SHA-256 it computed before sending. LoaderInstall.h checks and writes it;
// only a good file restarts the panel. Any failure leaves the loader as it
// is, so the user can simply try again.
//
// The reply is "ok", or a short reason code that the page translates: those
// of LoaderInstall.h, and aborted, no-file.
#pragma once

#include <ESP8266WebServer.h>   // an alias in the core, so no forward declaration

namespace loader {

// Called by the web server for every piece of the uploaded file.
void uploadPiece(ESP8266WebServer& server);
// Called once the request is complete: replies and, on success, restarts.
void uploadFinish(ESP8266WebServer& server);

}  // namespace loader
