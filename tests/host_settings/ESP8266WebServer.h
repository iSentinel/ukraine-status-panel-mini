#pragma once
// Host-only stand-in: Platform.h only names the class. The loader's upload
// test (tests/test_loader_upload.cpp) sends a file through it.
#include <Arduino.h>
enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
struct HTTPUpload {
  HTTPUploadStatus status = UPLOAD_FILE_START;
  String filename;
  uint8_t buf[16] = {};
  size_t currentSize = 0, contentLength = 0;
};
struct HostWebClient {
  void setNoDelay(bool) {}
  void stop() {}
};
class ESP8266WebServer {
 public:
  HTTPUpload piece;     // set by the test
  int answered = 0;     // the last answer: 200, 400 ...
  HTTPUpload& upload() { return piece; }
  String arg(const char*) { return ""; }
  void send(int code, const char*, const char*) { answered = code; }
  HostWebClient client() { return {}; }
};
