// Tries the rules for a picture from Home Assistant (src/MiniPicture.h):
// limits, damaged files, alerts that come first, and old pictures.
// The files are made here: only their headers are real, because the check
// does not decode the picture data.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_picture.cpp -o /tmp/test_picture
//   /tmp/test_picture
#include <cstdio>
#include <string>
#include <vector>

#include "MiniPicture.h"

using namespace uspmini;
using Bytes = std::vector<uint8_t>;
using E = PictureError;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failed;
}

// A JPEG whose header a test can change.
struct Jpeg {
  uint8_t frame = 0xC0;      // C0 usual, C2 progressive
  unsigned width = 240, height = 240;
  uint8_t bits = 8, sampling = 0x11, colour = 0x11;
  uint8_t fill = 0x55;       // the picture data

  Bytes make(size_t dataBytes = 100) const {
    Bytes out = {0xFF, 0xD8, 0xFF, 0xE0, 0, 4, 'J', 'F', 0xFF, frame, 0, 17, bits,
                 uint8_t(height >> 8), uint8_t(height), uint8_t(width >> 8), uint8_t(width),
                 3, 1, sampling, 0, 2, colour, 1, 3, colour, 1,
                 0xFF, 0xDA, 0, 12, 3, 1, 0, 2, 17, 3, 17, 0, 63, 0};
    out.insert(out.end(), dataBytes, fill);
    out.push_back(0xFF);
    out.push_back(0xD9);
    return out;
  }
};

static E checkFile(const Bytes& file) { return checkPicture(file.data(), file.size()); }

// A quiet panel with a lot of free memory.
static PictureMoment quiet(uint32_t now) { return {now, 20000, 200000, 100000}; }

// Sends a whole file in pieces of 1000 bytes.
static E send(PictureStore& store, const Bytes& file, uint32_t now) {
  E error = store.begin(file.size(), quiet(now));
  for (size_t at = 0; error == E::None && at < file.size(); at += 1000) {
    const size_t left = file.size() - at;
    error = store.add(file.data() + at, left < 1000 ? left : 1000, now + 1);
  }
  return error == E::None ? store.finish(now + 2) : error;
}

static void testFiles() {
  check("a usual file is taken", checkFile(Jpeg().make()) == E::None);
  Jpeg jpeg;
  jpeg.sampling = 0x22;
  check("4:2:0 colours are taken", checkFile(jpeg.make()) == E::None);
  jpeg.sampling = 0x41;
  check("4:1:1 colours are refused", checkFile(jpeg.make()) == E::Unsupported);
  jpeg = Jpeg();
  jpeg.colour = 0x21;
  check("unusual colour parts are refused", checkFile(jpeg.make()) == E::Unsupported);
  jpeg = Jpeg();
  jpeg.frame = 0xC2;
  check("a progressive file is refused", checkFile(jpeg.make()) == E::Unsupported);
  jpeg = Jpeg();
  jpeg.bits = 12;
  check("12 bits per colour are refused", checkFile(jpeg.make()) == E::Unsupported);
  jpeg = Jpeg();
  jpeg.width = 241;
  check("a wrong width is refused", checkFile(jpeg.make()) == E::WrongSize);
  jpeg = Jpeg();
  jpeg.height = 65535;
  check("a wrong height is refused", checkFile(jpeg.make()) == E::WrongSize);
  const std::string gif = "GIF89a and more";
  check("a GIF is refused", checkFile(Bytes(gif.begin(), gif.end())) == E::NotJpeg);
  check("an empty file is refused", checkPicture(nullptr, 0) == E::NotJpeg);
}

static void testDamagedFiles() {
  const Bytes good = Jpeg().make();
  bool refused = true;
  // Each cut file lies in memory of its own size, so that a build with
  // -fsanitize=address sees a read past its end.
  for (size_t size = 0; size < good.size(); ++size)
    refused = refused && checkFile(Bytes(good.begin(), good.begin() + size)) != E::None;
  check("a file cut off at any place is refused", refused);

  // The same with an end mark after the cut, so that the header is read.
  refused = true;
  for (size_t size = 2; size <= 41; ++size) {
    Bytes cut(good.begin(), good.begin() + size);
    cut.push_back(0xFF);
    cut.push_back(0xD9);
    refused = refused && checkFile(cut) != E::None;
  }
  check("a cut header with an end mark is refused", refused);

  Bytes changed = good;
  changed[4] = 0xFF;   // the first segment says it is 65284 bytes long
  check("a segment longer than the file is refused", checkFile(changed) == E::Broken);
  changed = good;
  changed[5] = 0;
  check("a segment of length 0 is refused", checkFile(changed) == E::Broken);
  changed = good;
  changed.insert(changed.begin() + 8, 0xFF);
  check("a fill byte between segments is allowed", checkFile(changed) == E::None);

  // Any single wrong byte in the header must not make the check read past
  // the end; whether the file is refused depends on the byte.
  for (size_t at = 0; at < 41; ++at)
    for (int value = 0; value < 256; ++value) {
      changed = good;
      changed[at] = uint8_t(value);
      checkFile(changed);
    }
}

static void testAdmission() {
  PictureStore store;
  check("the largest file may come", store.begin(kPictureMaxBytes, quiet(0)) == E::None);
  store = PictureStore();
  check("one byte more is refused", store.begin(kPictureMaxBytes + 1, quiet(0)) == E::TooLarge);
  check("a request without a body is refused", store.begin(0, quiet(0)) == E::Broken);

  PictureMoment moment = quiet(0);
  moment.alertDueMs = kPictureUploadMs + kPictureAlertSpareMs - 1;
  check("refused shortly before an alert check", store.begin(1000, moment) == E::AlertDue);
  ++moment.alertDueMs;
  check("allowed when the upload ends in time", store.begin(1000, moment) == E::None);

  store = PictureStore();
  moment = quiet(0);
  moment.freeHeap = 1000 + kPictureHeapSpare - 1;
  check("refused when the alert checks need the memory", store.begin(1000, moment) == E::NoMemory);
  moment = quiet(0);
  moment.largestBlock = 999;
  check("refused without one large enough block", store.begin(1000, moment) == E::NoMemory);
  check("a refusal does not start the pause", store.begin(1000, quiet(0)) == E::None);
}

static void testUpload() {
  const Bytes file = Jpeg().make(17000);
  PictureStore store;
  check("no picture at the start", !store.shown(0) && store.size() == 0);
  check("a piece without begin() is refused", store.add(file.data(), 1, 0) == E::NotStarted);
  check("finish() without begin() is refused", store.finish(0) == E::NotStarted);
  check("a whole file is taken", send(store, file, 0) == E::None);
  check("the picture is the file", store.size() == file.size() &&
                                       !memcmp(store.shown(10), file.data(), file.size()));
  check("a second upload too soon is refused", send(store, file, kPictureGapMs - 1) == E::TooSoon);
  const uint32_t drawn = store.revision();
  check("the same file again is taken", send(store, file, 6000) == E::None);
  check("it is not drawn again", store.revision() == drawn);
  check("but it is fresh", store.ageSec(6002) == 0);
  Jpeg other;
  other.fill = 0x33;
  check("another file is taken", send(store, other.make(17000), 12000) == E::None);
  check("it is drawn", store.revision() == drawn + 1);
}

// Every failed upload must leave the old picture and its age alone.
static void testFailedUploads() {
  const Bytes file = Jpeg().make();
  Jpeg wide;
  wide.width = 320;
  PictureStore store;
  send(store, file, 0);
  const uint32_t drawn = store.revision();

  check("a file of the wrong size is refused", send(store, wide.make(), 10000) == E::WrongSize);
  store.begin(file.size(), quiet(20000));
  check("a slow piece ends the upload",
        store.add(file.data(), 10, 20000 + kPictureUploadMs) == E::TooSlow);
  check("nothing more is taken then", store.add(file.data(), 10, 20001) == E::NotStarted);
  store.begin(file.size(), quiet(30000));
  store.add(file.data(), file.size(), 30001);
  check("a late end is refused", store.finish(30000 + kPictureUploadMs) == E::TooSlow);
  store.begin(10, quiet(40000));
  check("more data than announced is refused",
        store.add(file.data(), 11, 40001) == E::TooLarge);
  store.begin(file.size(), quiet(50000));
  store.add(file.data(), file.size() / 2, 50001);
  check("half a file is refused", store.finish(50002) == E::Broken);
  store.begin(file.size(), quiet(60000));
  store.add(file.data(), 10, 60001);
  store.cancel();
  check("a broken connection ends the upload", store.finish(60002) == E::NotStarted);

  check("the old picture is still there", store.shown(60003) && store.size() == file.size());
  check("it is not drawn again after failures", store.revision() == drawn);
  check("its age counts from its own upload", store.ageSec(60002) == 60);
}

static void testAge() {
  const Bytes file = Jpeg().make();
  // The second start is just before millis() begins again from 0.
  for (uint32_t start : {0u, 0xFFFFFF00u}) {
    PictureStore store;
    send(store, file, start);
    const uint32_t at = start + 2;   // send() ends 2 ms after its start
    check("fresh before ten minutes", !store.old(at + kPictureOldMs - 1));
    check("old from ten minutes on", store.old(at + kPictureOldMs));
    check("shown before thirty minutes", store.shown(at + kPictureDropMs - 1) != nullptr);
    check("gone from thirty minutes on", !store.shown(at + kPictureDropMs) && !store.size());
    check("a new picture comes back", send(store, file, at + kPictureDropMs) == E::None);
  }
}

static void testAlertsFirst() {
  const Bytes file = Jpeg().make();
  PictureStore store;
  send(store, file, 0);
  store.begin(file.size(), quiet(10000));
  store.yieldToAlerts(10001);
  check("the picture gives its memory to the alerts", !store.shown(10002) && !store.size());
  check("the open upload ends too", store.add(file.data(), 10, 10002) == E::NotStarted);
  check("new pictures wait", send(store, file, 10001 + kPictureYieldMs - 1) == E::Paused);
  check("and come again later", send(store, file, 10001 + kPictureYieldMs) == E::None);
  store.clear();
  check("switching the screen off frees the picture", !store.shown(400000));
}

static void testStatus() {
  check("answer 200", pictureStatus(E::None) == 200);
  check("answer 400", pictureStatus(E::Broken) == 400 && pictureStatus(E::NotStarted) == 400);
  check("answer 408", pictureStatus(E::TooSlow) == 408);
  check("answer 413", pictureStatus(E::TooLarge) == 413);
  check("answer 415", pictureStatus(E::NotJpeg) == 415 && pictureStatus(E::Unsupported) == 415 &&
                          pictureStatus(E::WrongSize) == 415);
  check("answer 429", pictureStatus(E::TooSoon) == 429);
  check("answer 503", pictureStatus(E::AlertDue) == 503 && pictureStatus(E::Paused) == 503 &&
                          pictureStatus(E::NoMemory) == 503);
}

int main() {
  testFiles();
  testDamagedFiles();
  testAdmission();
  testUpload();
  testFailedUploads();
  testAge();
  testAlertsFirst();
  testStatus();
  std::printf("%s\n", failed ? "FAILED" : "test_picture: OK");
  return failed ? 1 : 0;
}
