// MiniPicture.h - a finished picture sent by Home Assistant (issue 432).
//
// Home Assistant draws a screen and sends it as a JPEG file. This file holds
// the rules for taking such a picture: when it may come, how large it may
// be, which files are refused and how long it stays on the screen. The
// picture is kept in memory only, never in the flash.
//
// The first step of issue 432: no build uses this file yet. The web
// addresses, the drawing and the setting come later, after a trial on a
// board. The limits below are proposals until then.
//
// How the web page is meant to use it:
//   begin()   the headers have arrived: may the picture come now?
//   add()     for every piece of the file
//   finish()  the file is complete: check it and show it
//   cancel()  the connection broke
// The picture on the screen changes only in finish(), so half a picture is
// never shown.
//
// No Arduino types: tests/test_picture.cpp builds it on a computer.
#pragma once
#include <memory>
#include <new>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <utility>

namespace uspmini {

constexpr uint16_t kPictureSide = 240;             // width and height, pixels
constexpr size_t kPictureMaxBytes = 40 * 1024;     // the largest file
constexpr uint32_t kPictureUploadMs = 2000;        // the whole upload
constexpr uint32_t kPictureAlertSpareMs = 1000;    // left before an alert check
constexpr uint32_t kPictureGapMs = 5000;           // between two uploads
constexpr uint32_t kPictureOldMs = 10 * 60000UL;   // from here on marked as old
constexpr uint32_t kPictureDropMs = 30 * 60000UL;  // from here on not shown
// No pictures for this long after their memory went to the alert checks.
constexpr uint32_t kPictureYieldMs = 5 * 60000UL;
// Free memory that must remain for the alert checks while a picture comes.
constexpr size_t kPictureHeapSpare = 60 * 1024;

/** Why a picture was refused. */
enum class PictureError : uint8_t {
  None,
  TooLarge,    // the file is over kPictureMaxBytes
  TooSoon,     // the last upload was less than kPictureGapMs ago
  AlertDue,    // an alert check comes before the upload could end
  Paused,      // the memory is left to the alert checks for a while
  NoMemory,    // not enough free memory now
  TooSlow,     // the upload took longer than kPictureUploadMs
  NotStarted,  // no upload is open
  NotJpeg,     // another kind of file, for example GIF or PNG
  Unsupported, // a JPEG the decoder cannot read, for example a progressive one
  WrongSize,   // not 240 x 240 pixels
  Broken,      // the file is damaged or cut off
};

/** The HTTP status code of the answer (200 for None). */
inline uint16_t pictureStatus(PictureError error) {
  switch (error) {
    case PictureError::None:        return 200;
    case PictureError::TooLarge:    return 413;
    case PictureError::TooSoon:     return 429;
    case PictureError::AlertDue:
    case PictureError::Paused:
    case PictureError::NoMemory:    return 503;
    case PictureError::TooSlow:     return 408;
    case PictureError::NotJpeg:
    case PictureError::Unsupported:
    case PictureError::WrongSize:   return 415;
    default:                        return 400;
  }
}

/** Two bytes of a JPEG file as one number, the high byte first. */
inline uint16_t pictureWord(const uint8_t* at) {
  return uint16_t(at[0] << 8 | at[1]);
}

/**
 * Check the frame header of a JPEG ("SOF0"): its size and its colours.
 *
 * @param body the header after its length field.
 * @param size how many bytes it has.
 */
inline PictureError checkPictureFrame(const uint8_t* body, size_t size) {
  // Bits per colour, height, width, number of colour parts, then three
  // bytes for each part: its number, its sampling and its table.
  if (size < 6) return PictureError::Broken;
  if (body[0] != 8 || body[5] != 3) return PictureError::Unsupported;
  if (size != 15) return PictureError::Broken;
  if (pictureWord(body + 1) != kPictureSide || pictureWord(body + 3) != kPictureSide)
    return PictureError::WrongSize;
  // The decoder in the ESP32 reads full colour (4:4:4), 4:2:2 and 4:2:0.
  const uint8_t light = body[7];
  if (light != 0x11 && light != 0x21 && light != 0x22) return PictureError::Unsupported;
  return body[10] == 0x11 && body[13] == 0x11 ? PictureError::None
                                               : PictureError::Unsupported;
}

/** True for the frame headers of the kinds of JPEG the decoder cannot read. */
inline bool otherPictureFrame(uint8_t marker) {
  // C4, C8 and CC lie in the same range but are not frame headers.
  return marker >= 0xC1 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 &&
         marker != 0xCC;
}

/**
 * Check a whole JPEG file without decoding it: it starts and ends as a JPEG
 * does, and its header names a picture the panel can draw. Damage inside
 * the picture data is found only by the decoder.
 */
inline PictureError checkPicture(const uint8_t* data, size_t size) {
  if (size < 2 || pictureWord(data) != 0xFFD8) return PictureError::NotJpeg;
  if (size < 4 || pictureWord(data + size - 2) != 0xFFD9) return PictureError::Broken;
  const size_t end = size - 2;   // the end mark is not a part of any segment
  bool frame = false;
  size_t at = 2;
  // Each segment is FF, its kind, its length (which counts itself) and a body.
  while (end - at >= 4) {
    if (data[at] != 0xFF) return PictureError::Broken;
    const uint8_t marker = data[at + 1];
    if (marker == 0xFF) {        // a fill byte before the next segment
      ++at;
      continue;
    }
    const size_t length = pictureWord(data + at + 2);
    if (length < 2 || length > end - at - 2) return PictureError::Broken;
    if (otherPictureFrame(marker)) return PictureError::Unsupported;
    if (marker == 0xC0) {
      if (frame) return PictureError::Broken;
      const PictureError error = checkPictureFrame(data + at + 4, length - 2);
      if (error != PictureError::None) return error;
      frame = true;
    }
    at += 2 + length;
    // "Start of scan": the picture data follow, up to the end mark.
    if (marker == 0xDA) return frame && at < end ? PictureError::None : PictureError::Broken;
  }
  return PictureError::Broken;
}

/** The state of the panel when a picture is about to come. */
struct PictureMoment {
  uint32_t now;           // millis()
  uint32_t alertDueMs;    // time until the next alert check
  size_t freeHeap;        // all free memory, in bytes
  size_t largestBlock;    // the largest piece of it in one block
};

/** The picture on the screen and the one that is being received. */
class PictureStore {
 public:
  /**
   * May a picture come now? When it may, its memory is taken.
   *
   * @param length the length of the request body. It is a little more than
   *               the file, because a form has a few lines around it.
   */
  PictureError begin(size_t length, const PictureMoment& moment) {
    cancel();
    const PictureError error = admit(length, moment);
    if (error != PictureError::None) return error;
    incoming_.reset(new (std::nothrow) uint8_t[length]);
    if (!incoming_) return PictureError::NoMemory;
    room_ = length;
    startedAt_ = moment.now;
    started_ = true;
    return PictureError::None;
  }

  /** Take the next piece of the file. An error ends the upload. */
  PictureError add(const uint8_t* piece, size_t size, uint32_t now) {
    if (!incoming_) return PictureError::NotStarted;
    if (late(now)) return stop(PictureError::TooSlow);
    if (size > room_ - received_) return stop(PictureError::TooLarge);
    if (size) memcpy(incoming_.get() + received_, piece, size);
    received_ += size;
    return PictureError::None;
  }

  /**
   * The file is complete: check it and put it on the screen. After an error
   * the old picture stays, and so does its age.
   */
  PictureError finish(uint32_t now) {
    if (!incoming_) return PictureError::NotStarted;
    if (late(now)) return stop(PictureError::TooSlow);
    const PictureError error = checkPicture(incoming_.get(), received_);
    if (error != PictureError::None) return stop(error);
    // The add-on sends an unchanged picture again every five minutes. That
    // makes it fresh, but there is nothing new to draw.
    const bool same = picture_ && size_ == received_ &&
                      !memcmp(picture_.get(), incoming_.get(), size_);
    if (!same) {
      picture_ = std::move(incoming_);
      size_ = received_;
      ++revision_;
    }
    shownAt_ = now;
    cancel();
    return PictureError::None;
  }

  /** The connection broke: forget what has come. The old picture stays. */
  void cancel() {
    incoming_.reset();
    room_ = received_ = 0;
  }

  /**
   * The picture for the screen, or nullptr when there is none. One older
   * than kPictureDropMs is dropped here and its memory freed. The panel
   * asks this on every screen update, so an old picture never lives long
   * enough to look new again when millis() starts from 0.
   */
  const uint8_t* shown(uint32_t now) {
    if (picture_ && now - shownAt_ >= kPictureDropMs) dropPicture();
    return picture_.get();
  }
  /** The length of the picture in bytes, 0 when there is none. */
  size_t size() const { return size_; }
  /** True while the picture is shown but must be marked as old. */
  bool old(uint32_t now) { return shown(now) && now - shownAt_ >= kPictureOldMs; }
  /** Seconds since the last upload; only meaningful while a picture is shown. */
  uint32_t ageSec(uint32_t now) const { return (now - shownAt_) / 1000u; }
  /** Grows with every different picture: the screen draws it again. */
  uint32_t revision() const { return revision_; }

  /**
   * Alerts come first: call this when an alert check could not be sent for
   * lack of memory. All pictures are dropped at once, and new ones are
   * refused until kPictureYieldMs have passed since the last call.
   */
  void yieldToAlerts(uint32_t now) {
    clear();
    yieldedAt_ = now;
    yielded_ = true;
  }
  /** The screen was switched off: free all memory. */
  void clear() {
    cancel();
    dropPicture();
  }
  /** True while pictures are refused after yieldToAlerts(). */
  bool paused(uint32_t now) {
    if (yielded_ && now - yieldedAt_ >= kPictureYieldMs) yielded_ = false;
    return yielded_;
  }

 private:
  /** The checks of begin() that need no memory. */
  PictureError admit(size_t length, const PictureMoment& moment) {
    if (length > kPictureMaxBytes) return PictureError::TooLarge;
    if (!length) return PictureError::Broken;
    if (paused(moment.now)) return PictureError::Paused;
    if (started_ && moment.now - startedAt_ < kPictureGapMs) return PictureError::TooSoon;
    if (moment.alertDueMs < kPictureUploadMs + kPictureAlertSpareMs)
      return PictureError::AlertDue;
    if (moment.largestBlock < length || moment.freeHeap < length + kPictureHeapSpare)
      return PictureError::NoMemory;
    return PictureError::None;
  }
  bool late(uint32_t now) const { return now - startedAt_ >= kPictureUploadMs; }
  PictureError stop(PictureError error) {
    cancel();
    return error;
  }
  void dropPicture() {
    picture_.reset();
    size_ = 0;
  }

  std::unique_ptr<uint8_t[]> picture_;    // on the screen
  std::unique_ptr<uint8_t[]> incoming_;   // being received
  size_t size_ = 0;          // bytes in picture_
  size_t room_ = 0;          // bytes that fit into incoming_
  size_t received_ = 0;      // bytes already in incoming_
  uint32_t shownAt_ = 0;     // when the picture last came
  uint32_t startedAt_ = 0;   // when the last upload began
  uint32_t yieldedAt_ = 0;   // time of the last yieldToAlerts()
  uint32_t revision_ = 0;
  bool started_ = false;     // an upload has begun since the start
  bool yielded_ = false;     // the pause after yieldToAlerts() is not over
};

}  // namespace uspmini
