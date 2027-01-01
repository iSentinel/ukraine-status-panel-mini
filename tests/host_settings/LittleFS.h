#pragma once
// Host-only stand-in for the LittleFS file system: files are kept in
// memory, and a test can make the "flash" misbehave (HostFs below).
// Never on target include paths.
#include <Arduino.h>
#include <map>
#include <memory>
#include <string>

struct LittleFSConfig {
  explicit LittleFSConfig(bool) {}
};
struct FSInfo {
  size_t usedBytes = 0, blockSize = 8192;
};

class HostFs;

/** One open file. Text written to it reaches the file system on close(). */
class File {
 public:
  File() {}
  File(HostFs* fs, const std::string& path, bool writing, const std::string& text)
      : fs_(fs), path_(path), writing_(writing), text_(text) {}
  explicit operator bool() const { return fs_ != nullptr; }
  // Reading: one byte (-1 at the end) or up to `n` bytes.
  int read() { return at_ < text_.size() ? uint8_t(text_[at_++]) : -1; }
  int read(uint8_t* out, size_t n) { return int(readBytes(reinterpret_cast<char*>(out), n)); }
  size_t readBytes(char* out, size_t n);
  // Writing: stops at the test's limit, as a full disk would.
  size_t write(uint8_t b) { return write(&b, 1); }
  size_t write(const uint8_t* data, size_t n);
  size_t print(const char* text) { return write(reinterpret_cast<const uint8_t*>(text), strlen(text)); }
  void flush() {}
  bool getWriteError() const { return writeError_; }
  size_t size() const { return text_.size(); }
  bool seek(size_t at) {
    if (at > text_.size()) return false;
    at_ = at;
    return true;
  }
  void close();

 private:
  HostFs* fs_ = nullptr;
  std::string path_;
  bool writing_ = false, writeError_ = false;
  std::string text_;
  size_t at_ = 0;
};

/** The list of the root folder: only "is there anything" is asked. */
class Dir {
 public:
  explicit Dir(bool any) : any_(any) {}
  bool rewind() { return true; }
  bool next() { const bool had = any_; any_ = false; return had; }

 private:
  bool any_;
};

/** The file system. The public fields are the test's switches. */
class HostFs {
 public:
  std::map<std::string, std::string> files;   // path -> content
  bool mounts = true;          // false: begin() fails (damaged volume)
  size_t writeLimit = SIZE_MAX;   // bytes a file takes before writes fail
  bool renameWorks = true;     // false: rename() fails
  size_t removesLeft = SIZE_MAX;   // remove() fails after so many files
  bool commits = true;         // false: a closed file has nothing of the last write
  size_t opensLeft = SIZE_MAX;   // open() fails after so many files
  std::string badPath;         // reading this file goes wrong: open() fails,
  size_t badAfter = 0;         // or, when above 0, its text ends after so many bytes
  int formats = 0;             // how often format() was called
  size_t opens = 0;            // files opened
  uint32_t openMs = 0;         // how long opening a file takes (millis())
  size_t bytesRead = 0;        // bytes read from files

  bool setConfig(const LittleFSConfig&) { return true; }
  bool begin() { return mounts; }
  void end() {}
  bool format() { ++formats; files.clear(); mounts = true; return true; }
  bool exists(const char* path) const { return files.count(path) > 0; }
  File open(const char* path, const char* mode) {
    ++opens;
    hostMillis += openMs;
    if (!opensLeft) return File();
    --opensLeft;
    if (mode[0] == 'w') return File(this, path, true, "");
    if (mode[0] == 'a') return File(this, path, true, files[path]);
    if (!exists(path) || (badPath == path && !badAfter)) return File();
    return File(this, path, false, badPath == path ? files[path].substr(0, badAfter) : files[path]);
  }
  bool remove(const char* path) {
    if (!removesLeft || !files.erase(path)) return false;
    --removesLeft;
    return true;
  }
  bool rename(const char* from, const char* to) {
    if (!renameWorks || !exists(from)) return false;
    files[to] = files[from];
    files.erase(from);
    return true;
  }
  // An empty volume uses exactly its two header blocks.
  bool info(FSInfo& out) const {
    out.usedBytes = (2 + files.size()) * out.blockSize;
    return true;
  }
  Dir openDir(const char*) const { return Dir(!files.empty()); }
};

inline size_t File::readBytes(char* out, size_t n) {
  const size_t count = n < text_.size() - at_ ? n : text_.size() - at_;
  memcpy(out, text_.data() + at_, count);
  at_ += count;
  if (fs_) fs_->bytesRead += count;
  return count;
}
inline size_t File::write(const uint8_t* data, size_t n) {
  if (!fs_ || !writing_) return 0;
  const size_t room = fs_->writeLimit > text_.size() ? fs_->writeLimit - text_.size() : 0;
  const size_t count = n < room ? n : room;
  text_.append(reinterpret_cast<const char*>(data), count);
  if (count < n) writeError_ = true;
  if (fs_->commits) fs_->files[path_] = text_;   // what reached the disk so far
  return count;
}
inline void File::close() {
  if (fs_ && writing_ && fs_->commits) fs_->files[path_] = text_;
  fs_ = nullptr;
}

extern HostFs LittleFS;
