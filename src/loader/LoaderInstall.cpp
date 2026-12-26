// LoaderInstall.cpp — see LoaderInstall.h.
#include "LoaderInstall.h"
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

// Everything about the file in progress.
struct Install {
  imagecheck::Checker image;
  br_sha256_context sha;
  char wantSha[kShaHex + 1];   // from the sender; empty = not checked
  const char* fault;           // the reason code once something failed
  bool installed;              // the new firmware is marked for installation
  uint8_t flashMode;           // byte 2 of the file, see kFlashModeByte
  uint8_t percent;             // shown on the screen
};

Install g_up;

// Copy the sender's SHA-256 (64 hex digits, any case). Returns false when the
// value is there but is not a SHA-256.
bool readWantedSha(const String& text) {
  g_up.wantSha[0] = 0;
  if (!text.length()) return true;
  if (text.length() != kShaHex) return false;
  for (size_t i = 0; i < kShaHex; i++) {
    char c = tolower(text[i]);
    if (!isxdigit(c)) return false;
    g_up.wantSha[i] = c;
  }
  g_up.wantSha[kShaHex] = 0;
  return true;
}

// A SHA-256 as lowercase hex.
void shaHex(const br_sha256_context& sha, char (&out)[kShaHex + 1]) {
  uint8_t digest[32];
  br_sha256_out(&sha, digest);
  for (int i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", digest[i]);
}

// Read the stored copy back from the flash and compare its SHA-256 with
// the SHA-256 of what arrived. The updater wrote it at the end of kRoom,
// right below the storage area.
bool storedCopyMatches(const char* wanted) {
  const uint32_t start = FS_PHYS_ADDR - loader::kRoom;
  const uint32_t size = g_up.image.received();
  br_sha256_context sha;
  br_sha256_init(&sha);
  uint8_t buf[256];
  for (uint32_t at = 0; at < size; at += sizeof(buf)) {
    const uint32_t n = size - at < sizeof(buf) ? size - at : sizeof(buf);
    if (!ESP.flashRead(start + at, buf, n)) return false;
    if (at == 0) buf[kFlashModeByte] = g_up.flashMode;
    br_sha256_update(&sha, buf, n);
    if ((at & 0xFFFF) == 0) yield();   // let Wi-Fi work every 64 KB
  }
  char got[kShaHex + 1];
  shaHex(sha, got);
  return strcmp(got, wanted) == 0;
}

}  // namespace

void installFail(const char* code) {
  if (!g_up.fault) g_up.fault = code;
  if (Update.isRunning()) Update.end();   // without "true": installs nothing
  // The updater would still order the copy for a file that filled the whole
  // room, so an order left by it is always taken back.
  eboot_command_clear();
  screenFailed(g_up.fault);
}

const char* installFault() { return g_up.fault; }
bool installDone() { return g_up.installed; }

void installClear() {
  g_up.fault = nullptr;
  g_up.installed = false;
}

void installBegin(const String& sha256) {
  installClear();
  g_up.percent = 0;
  br_sha256_init(&g_up.sha);
  g_up.image.begin(loader::kRoom);
  if (Update.isRunning()) Update.end();   // left over from a broken attempt
  screenBusy();
  if (!readWantedSha(sha256)) return installFail("sha-format");
  if (!Update.begin(loader::kRoom, U_FLASH)) installFail("flash");
}

void installPiece(uint8_t* data, size_t size, uint32_t total) {
  if (g_up.fault) return;   // already refused: ignore the rest
  imagecheck::Fault f = g_up.image.feed(data, size);
  if (f != imagecheck::Fault::None) return installFail(imagecheck::faultCode(f));
  const uint32_t before = g_up.image.received() - size;   // offset of this piece
  if (before <= kFlashModeByte && kFlashModeByte < g_up.image.received())
    g_up.flashMode = data[kFlashModeByte - before];
  br_sha256_update(&g_up.sha, data, size);
  if (Update.write(data, size) != size) return installFail("flash");
  if (!total) return;
  uint8_t percent = (uint64_t)g_up.image.received() * 100 / total;
  if (percent != g_up.percent) screenProgress(g_up.percent = percent);
}

void installFinish() {
  if (g_up.fault) return;
  imagecheck::Fault f = g_up.image.finish();
  if (f != imagecheck::Fault::None) return installFail(imagecheck::faultCode(f));
  char got[kShaHex + 1];
  shaHex(g_up.sha, got);
  Serial.printf("[loader] received %u bytes, SHA-256 %s\n",
                (unsigned)g_up.image.received(), got);
  if (g_up.wantSha[0] && strcmp(got, g_up.wantSha) != 0) return installFail("sha256");
  // "true": the file is shorter than the room asked for in Update.begin().
  g_up.installed = Update.end(true);
  if (!g_up.installed) return installFail("flash");
  if (storedCopyMatches(got)) return;
  g_up.installed = false;   // the copy in the flash is bad: install nothing
  installFail("flash");
}

}  // namespace loader
