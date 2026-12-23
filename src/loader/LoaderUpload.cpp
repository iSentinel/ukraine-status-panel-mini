// LoaderUpload.cpp — see LoaderUpload.h.
#include "LoaderUpload.h"
#include <ESP8266WebServer.h>
#include <Updater.h>
#include <bearssl/bearssl_hash.h>
#include <flash_hal.h>        // FS_PHYS_ADDR: where the storage area starts
#include <eboot_command.h>    // eboot_command_clear(): cancel an installation
#include "ImageCheck.h"
#include "LoaderConfig.h"
#include "LoaderScreen.h"

namespace loader {

namespace {

constexpr size_t kShaHex = 64;   // a SHA-256 written as hex digits
// Byte 2 of a firmware file is its flash mode. The core's updater writes
// the mode of the running firmware there instead (Updater::_writeBuffer),
// so the read-back check puts the file's own byte back.
constexpr uint32_t kFlashModeByte = 2;
static_assert(loader::kRoom <= UINT32_MAX / 100u,
              "Upload progress multiplication must not overflow");

// Everything about the upload in progress.
struct Upload {
  imagecheck::Checker image;
  br_sha256_context sha;
  uint8_t wantSha[32];         // binary digest from the page
  const char* fault;           // the reason code once something failed
  bool hasWantedSha;
  bool started;                // a file has started to arrive
  bool installed;              // the new firmware is marked for installation
  uint8_t flashMode;           // byte 2 of the file, see kFlashModeByte
  uint8_t percent;             // shown on the screen
};

Upload g_up;

// Copy the page's SHA-256 (64 hex digits, any case). Returns false when the
// value is there but is not a SHA-256.
bool readWantedSha(const String& text) {
  g_up.hasWantedSha = false;
  if (!text.length()) return true;
  if (text.length() != kShaHex) return false;
  for (size_t i = 0; i < kShaHex; ++i) {
    const unsigned char c = text[i];
    const int n = c >= '0' && c <= '9' ? c - '0' :
                  c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                  c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (n < 0) return false;
    if (i & 1) g_up.wantSha[i / 2] |= uint8_t(n);
    else g_up.wantSha[i / 2] = uint8_t(n << 4);
  }
  g_up.hasWantedSha = true;
  return true;
}

// A SHA-256 as lowercase hex.
void shaHex(const uint8_t (&digest)[32], char (&out)[kShaHex + 1]) {
  for (size_t i = 0; i < sizeof(digest); ++i) {
    const uint8_t hi = digest[i] >> 4;
    const uint8_t lo = digest[i] & 15;
    out[2 * i] = hi < 10 ? '0' + hi : 'a' + hi - 10;
    out[2 * i + 1] = lo < 10 ? '0' + lo : 'a' + lo - 10;
  }
  out[kShaHex] = '\0';
}

// Read the stored copy back from the flash and compare its SHA-256 with
// the SHA-256 of what arrived. The updater wrote it at the end of kRoom,
// right below the storage area.
bool storedCopyMatches(const uint8_t* wanted) {
  const uint32_t start = FS_PHYS_ADDR - loader::kRoom;
  const uint32_t size = g_up.image.received();
  // The upload digest has already been finalized; reuse its context.
  br_sha256_init(&g_up.sha);
  uint8_t buf[256];
  for (uint32_t at = 0; at < size; at += sizeof(buf)) {
    const uint32_t n = size - at < sizeof(buf) ? size - at : sizeof(buf);
    if (!ESP.flashRead(start + at, buf, n)) return false;
    if (at == 0) buf[kFlashModeByte] = g_up.flashMode;
    br_sha256_update(&g_up.sha, buf, n);
    if ((at & 0xFFFF) == 0) yield();   // let Wi-Fi work every 64 KB
  }
  uint8_t got[32];
  br_sha256_out(&g_up.sha, got);
  return memcmp(got, wanted, sizeof(got)) == 0;
}

// Stop the upload: nothing is installed, the loader keeps running.
void fail(const char* code) {
  if (!g_up.fault) g_up.fault = code;
  if (Update.isRunning()) Update.end();   // without "true": installs nothing
  screenFailed(g_up.fault);
}

// The first piece: reset everything and prepare the free flash area.
void start(ESP8266WebServer& server) {
  g_up.fault = nullptr;
  g_up.started = true;
  g_up.installed = false;
  g_up.percent = 0;
  br_sha256_init(&g_up.sha);
  g_up.image.begin(loader::kRoom);
  if (Update.isRunning()) Update.end();   // left over from a broken attempt
  Serial.printf_P(PSTR("[loader] upload %s\n"), server.upload().filename.c_str());
  screenBusy();
  if (!readWantedSha(server.arg("sha256"))) return fail("sha-format");
  if (!Update.begin(loader::kRoom, U_FLASH)) fail("flash");
}

// One piece of the file: check it, count it, write it.
void write(ESP8266WebServer& server) {
  HTTPUpload& up = server.upload();
  if (g_up.fault) return;   // already refused: let the rest arrive, ignore it
  imagecheck::Fault f = g_up.image.feed(up.buf, up.currentSize);
  if (f != imagecheck::Fault::None) return fail(imagecheck::faultCode(f));
  const uint32_t before = g_up.image.received() - up.currentSize;   // offset of this piece
  if (before <= kFlashModeByte && kFlashModeByte < g_up.image.received())
    g_up.flashMode = up.buf[kFlashModeByte - before];
  br_sha256_update(&g_up.sha, up.buf, up.currentSize);
  if (Update.write(up.buf, up.currentSize) != up.currentSize) return fail("flash");
  if (!up.contentLength) return;
  // The image checker bounds received bytes to kRoom (< 1 MiB).
  // Use that checked count to avoid 64-bit multiplication and division.
  const uint32_t received = g_up.image.received();
  const uint8_t percent = received >= up.contentLength ? 100 :
      uint8_t(received * 100u / up.contentLength);
  if (percent != g_up.percent) {
    screenProgress(g_up.percent, percent);
    g_up.percent = percent;
  }
}

// The last piece arrived: final checks, then mark the new firmware.
void end() {
  if (g_up.fault) return;
  imagecheck::Fault f = g_up.image.finish();
  if (f != imagecheck::Fault::None) return fail(imagecheck::faultCode(f));
  uint8_t digest[32];
  br_sha256_out(&g_up.sha, digest);
  {
    char got[kShaHex + 1];
    shaHex(digest, got);
    Serial.printf_P(PSTR("[loader] received %u bytes, SHA-256 %s\n"),
                  (unsigned)g_up.image.received(), got);
  }
  if (g_up.hasWantedSha && memcmp(digest, g_up.wantSha, sizeof(digest)) != 0) return fail("sha256");
  // "true": the file is shorter than the room asked for in Update.begin().
  g_up.installed = Update.end(true);
  if (!g_up.installed) return fail("flash");
  if (storedCopyMatches(digest)) return;
  eboot_command_clear();   // the copy in the flash is bad: install nothing
  g_up.installed = false;
  fail("flash");
}

}  // namespace

void uploadPiece(ESP8266WebServer& server) {
  switch (server.upload().status) {
    case UPLOAD_FILE_START:   start(server); break;
    case UPLOAD_FILE_WRITE:   write(server); break;
    case UPLOAD_FILE_END:     end(); break;
    case UPLOAD_FILE_ABORTED: fail("aborted"); break;
  }
}

void uploadFinish(ESP8266WebServer& server) {
  if (!g_up.started) g_up.fault = "no-file";
  g_up.started = false;
  if (!g_up.installed) {
    server.send(400, "text/plain", g_up.fault ? g_up.fault : "flash");
    return;
  }
  screenDone();
  server.client().setNoDelay(true);
  server.send(200, "text/plain", "ok");
  delay(200);   // let the reply leave before the restart
  server.client().stop();
  ESP.restart();
}

}  // namespace loader
