// RequestGuard.h - limits for a request that the web server of the ESP32
// core does not have (issue #136).
//
// The core (arduino-esp32 3.3.13, WebServer/src/Parsing.cpp) bounds the time
// of the headers and the length of every line. But it takes the last of two
// Content-Length headers, reads "12abc" as 12, reads a multipart form at any
// address, joins the lines of a text field without a total limit, and lets a
// body take as long as it likes when a byte comes now and then. While it
// reads, the panel does nothing else, alert checks included.
//
// The core reads everything through one connection object, and its class is
// ours to choose (WebServer::client()). GuardedClient is that object. It
// watches the bytes that the core reads and ends the request when it breaks a
// rule; the core itself is not changed or copied:
//
//   headers        the rules of RequestRules.h, as on the ESP8266
//   whole body     within Rules::bodyMs()                          else 408
//   text of a form at most kFormTextBytes, without the file        else 413
//
// `Client` is the connection class of the core. `Rules` answers for the web
// page (static functions):
//   now()               the time in milliseconds
//   headersFit(h)       judges the headers; false when it refused them. A
//                       refusal has answered and closed the connection.
//   bodyMs()            the longest time for the body of this request
//   takingFile()        true while the file of a form is being read
//   refuse(verdict)     answers and closes the connection
// No Arduino types, so that tests/test_request_guard.cpp runs it on a
// computer.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "PortalBodyLimit.h"
#include "RequestRules.h"

namespace reqguard {

// The most bytes of a form around its file: field names, values and
// boundaries. The firmware form of the page needs about 300.
constexpr uint32_t kFormTextBytes = 4096;

// Finds the header lines in the bytes that the core reads. A line ends as it
// does for the core: at "\r", with or without a "\n" after it.
class HeaderLines {
 public:
  // Takes the next byte. True when the headers are over with it.
  bool take(char c) {
    if (c == '\n' && afterEnd_) return afterEnd_ = false;
    afterEnd_ = false;
    if (c != '\r') {
      keep(c);
      return false;
    }
    afterEnd_ = true;
    const bool last = !requestLine_ && !colon_;
    // The core stops at a line without a colon and reads the rest of the
    // headers as the body: such a request is refused.
    if (last && length_) found_.lengthBad = true;
    if (!last && !requestLine_) reqrules::addHeader(found_, line_, length_);
    requestLine_ = colon_ = false;
    length_ = 0;
    return last;
  }
  const reqrules::Headers& found() const { return found_; }

 private:
  // Keeps the beginning of the line. Spaces before the value are left out, so
  // that they cannot push the value out of the kept part.
  void keep(char c) {
    if (colon_ && line_[length_ - 1] == ':' && uint8_t(c) <= ' ') return;
    if (length_ < sizeof(line_)) line_[length_++] = c;
    else if (!colon_) line_[length_ - 1] = c;   // only the colon matters now
    if (c == ':') colon_ = true;
  }

  reqrules::Headers found_;
  char line_[64];              // enough for the names and values that are judged
  uint8_t length_ = 0;
  bool requestLine_ = true;    // the first line is not a header
  bool colon_ = false;         // the line has a colon
  bool afterEnd_ = false;      // the last byte was "\r"
};

template <class Client, class Rules>
class GuardedClient : public Client {
 public:
  // A new connection of the web server, or an empty one after the answer.
  GuardedClient& operator=(const Client& next) {
    Client::operator=(next);
    lines_ = HeaderLines();
    state_ = State::Headers;
    formText_ = 0;
    return *this;
  }

  int read() override {
    if (state_ == State::Ended) return endedRead();
    const int c = Client::read();
    if (c < 0) checkTime();
    else if (state_ == State::Headers) takeHeader(char(c));
    else if (state_ == State::Body && lines_.found().multipart) takeForm();
    return c;
  }
  // The other reads of the core: whole pieces of a body that is no form.
  int read(uint8_t* data, size_t size) override { return Client::read(data, size); }

  int available() override {
    checkTime();
    // The core waits 5 s for a body as long as this is 0. A form asks with
    // read() and must see 0 to know that the client is gone.
    if (state_ == State::Ended && !lines_.found().multipart) return -1;
    return Client::available();
  }

  // An ended request reads as empty lines, so that the core gives it up at
  // once and does not wait for the end of a line.
  int peek() override { return state_ == State::Ended ? '\n' : Client::peek(); }

 private:
  enum class State : uint8_t { Headers, Body, Refusing, Ended };

  int endedRead() const { return Rules::takingFile() ? -1 : '\r'; }

  void takeHeader(char c) {
    if (!lines_.take(c)) return;
    bodyStart_ = Rules::now();
    state_ = State::Refusing;   // the answer reads what the client has sent
    state_ = Rules::headersFit(lines_.found()) ? State::Body : State::Ended;
  }

  void takeForm() {
    if (!Rules::takingFile() && ++formText_ > kFormTextBytes) refuse(portalbody::Verdict::TooLarge);
    // A client that sends without a pause never makes read() wait.
    else if (!(++bytes_ & 255)) checkTime();
  }

  void checkTime() {
    if (state_ == State::Body && Rules::now() - bodyStart_ >= Rules::bodyMs())
      refuse(portalbody::Verdict::SlowRequest);
  }

  void refuse(portalbody::Verdict verdict) {
    state_ = State::Refusing;
    Rules::refuse(verdict);
    state_ = State::Ended;
  }

  HeaderLines lines_;
  State state_ = State::Headers;
  uint8_t bytes_ = 0;          // of the form, to look at the clock now and then
  uint32_t bodyStart_ = 0;     // when the headers were over
  uint32_t formText_ = 0;      // bytes of the form outside its file
};

}  // namespace reqguard
