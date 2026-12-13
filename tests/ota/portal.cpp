// Exercise the production upload callbacks with no networking or Flash.
#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "config.h"
#include "UploadLatch.h"
#include "ImageCheck.h"
#include "ImageTarget.h"
#define PROGMEM
#define memcmp_P memcmp
#include "ImageRollback.h"

using Bytes = std::vector<uint8_t>;
static Bytes input;
static std::string mode;
static bool reboot, didEnd, wrote;
static size_t stride;
static int response;
extern "C" unsigned char* SHA256(const unsigned char*, size_t, unsigned char*);
struct DigestSha256 {
  Bytes data;
  void begin() { data.clear(); }
  void add(const uint8_t* p, size_t n) { data.insert(data.end(), p, p+n); }
  void finish(uint8_t* out) { SHA256(data.data(), data.size(), out); }
};

struct FakeUpdate {
  bool running = false;
  size_t n = 0, room = 0;
  bool begin(size_t len) {
    assert(!running);
    n = 0;
    room = len;
    return running = mode != "begin";
  }
  bool isRunning() { return running; }
  bool hasError() { return false; }
  size_t write(uint8_t*, size_t len) {
    assert(running);
    wrote = true;
    n += len;
    return mode == "short" ? 0 : len;
  }
  bool end(bool commit) {
    assert(running);
    running = false;
    if (!commit) { assert(n < room); return false; }
    didEnd = true;
    return mode != "sdk";
  }
  void abort() { running = false; }
} Update;

struct Part { size_t address, size; };
constexpr size_t UPDATE_SIZE_UNKNOWN = ~size_t(0);
#ifdef USP_BOARD_PRO
constexpr size_t slot = 0x220000;
#else
constexpr size_t slot = 0x180000;
#endif
Part primary{65536, slot}, secondary{65536+slot, slot};
const Part* esp_ota_get_running_partition() { return &primary; }
const Part* esp_ota_get_next_update_partition(void*) {
  return mode == "layout" ? &primary : &secondary;
}
struct Platform {
  unsigned getFlashChipRealSize() { return mode == "layout" ? 2097152 : 4194304; }
  unsigned getFreeSketchSpace() { return 2097152; }
  unsigned getFreeHeap() { return 34500; }
} ESP;
namespace WiFiUDP { void stopAll() {} }
namespace updatebuf {
bool uploadCanStart(uint32_t, uint32_t) { return mode != "heap"; }
void refusalText(char* p, size_t, uint32_t, uint32_t) { *p = 0; }
}
struct Config { struct Auth { std::string pass = "set"; } auth; } settings;
Config* S = &settings;
bool guardAllowed() { return mode != "guard"; }
bool loginValid(void*) { return mode != "auth"; }
bool requireAuth() { return loginValid(nullptr) && guardAllowed(); }
void scheduleReboot(int) { reboot = true; }
uint32_t platformMaxFreeBlock() { return 23000; }
void yield() {}

enum Event { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
struct HTTPUpload {
  Event status;
  uint8_t* buf;
  size_t currentSize, totalSize;
};
struct Web {
  HTTPUpload up{};
  bool uploadInProgress() { return true; }
  HTTPUpload& upload() { return up; }
  void sendHeader(const char*, const char*) {}
  void send(int code, const char*, const char*) { response = code; }
  void handleClient();
} server;

#include "callbacks.inc"

void Web::handleClient() {
  if (mode == "empty") { handleUpdateDone(); return; }
  up = {UPLOAD_FILE_START, nullptr, 0, 0};
  handleUpdateUpload();
  for (size_t pos = 0; pos < input.size(); pos += stride) {
    up.status = UPLOAD_FILE_WRITE;
    up.buf = input.data() + pos;
    up.currentSize = std::min(stride, input.size() - pos);
    handleUpdateUpload();
    up.totalSize += up.currentSize;
  }
  if (mode == "abort") { up.status = UPLOAD_FILE_ABORTED; handleUpdateUpload(); return; }
  if (mode == "size") ++up.totalSize;
  up.status = UPLOAD_FILE_END;
  handleUpdateUpload();
  assert(!didEnd);
  if (mode == "disconnect") return;
  if (mode == "double") { up.status = UPLOAD_FILE_START; handleUpdateUpload(); }
  handleUpdateDone();
}

void visit(const std::string& name, bool expected, size_t chunk = 1024) {
  reboot = didEnd = wrote = false;
  response = 0;
  mode = name;
  stride = chunk;
  handleVerifiedOtaVisit();
  assert(!Update.running);
  if (expected != reboot || (response == 200) != expected ||
      (didEnd != (expected || name == "sdk"))) {
    std::cerr << targetid::record << " mode=" << name << " code=" << response
              << " end=" << didEnd << " reboot=" << reboot << std::endl;
    std::abort();
  }
  if (name == "auth" || name == "guard" || name == "layout") assert(!wrote);
}

int main(int argc, char** argv) {
  assert(argc >= 3);
  for (int i = 2; i < argc; i++) {
    std::ifstream f(argv[i], std::ios::binary);
    assert(f);
    input.assign(std::istreambuf_iterator<char>(f), {});
    const std::string policy(argv[1]);
    if (policy == "reject") { visit("wrong", false); continue; }
    visit("normal", true);
    if (policy == "quick") continue;
    for (auto m : {"abort","auth","guard","short","begin","heap","sdk","empty",
                   "layout","size","disconnect","double"}) visit(m, false);
    visit("normal", true, 1);
    visit("normal", true, 317);
    input.push_back(0);
    visit("trailing", false);
    input.resize(input.size()-2);
    visit("truncated", false);
  }
  std::cout << targetid::record << " " << argv[1] << " " << argc-2 << " PASS\n";
}
