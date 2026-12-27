// LoaderUpload.cpp — see LoaderUpload.h.
#include "LoaderUpload.h"
#include "LoaderInstall.h"
#include "LoaderScreen.h"

namespace loader {

static bool g_started = false;   // a file has started to arrive

void uploadPiece(ESP8266WebServer& server) {
  HTTPUpload& up = server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START:
      g_started = true;
      Serial.printf("[loader] upload %s\n", up.filename.c_str());
      installBegin(server.arg("sha256"));
      break;
    case UPLOAD_FILE_WRITE:   installPiece(up.buf, up.currentSize, up.contentLength); break;
    case UPLOAD_FILE_END:     installFinish(); break;
    case UPLOAD_FILE_ABORTED: installFail("aborted"); break;
  }
}

void uploadFinish(ESP8266WebServer& server) {
  const bool arrived = g_started;
  g_started = false;
  if (!arrived || !installDone()) {
    const char* fault = arrived ? installFault() : "no-file";
    server.send(400, "text/plain", fault ? fault : "flash");
    return;
  }
  screenDone();
  server.client().setNoDelay(true);
  server.send(200, "text/plain", "ok");
  delay(200);   // let the reply leave before the restart
  server.client().stop();
  // The home Wi-Fi is not handed over here (LoaderOnline.h): anyone near the
  // panel can send a file, and it need not be USP Mini.
  ESP.restart();
}

}  // namespace loader
