// BodyRelease.h - gives the memory of a request body back as soon as the
// page has read it (ESP8266 web page, issue #131).
//
// Why: the ESP8266 core 3.1.2 keeps the body of a request as the "plain"
// argument of the server (Parsing-impl.h). That text stays in memory after
// the answer has gone out, until the next request arrives and the core
// parses its arguments. After 8 KB of settings, those 8 KB stayed taken
// while the next alert check came, and the check was skipped for lack of
// memory ("TLS heap before trust"). The page now empties that text as soon
// as it has read it.
//
// A template without Arduino types, so that tests/test_body_release.cpp
// builds it on a computer.
#pragma once

namespace bodyrelease {

// The pinned ESP8266 core appends the request body after all URL/form
// arguments. Use that slot, not a lookup by name: a query argument named
// "plain" can occur before the actual body. The caller resets havePlain
// before each request (PortalServer::answerRequest).
template <class Arg>
Arg* plainArgument(Arg* args, int count, int havePlain) {
  return args && havePlain == 1 && count >= 0 ? &args[count] : nullptr;
}

// Empties the text of the "plain" argument and frees its memory.
//   args       the arguments of the request in hand (may be nullptr)
//   count      how many arguments came from the address line and the form;
//              the core keeps "plain" just after them, at args[count]
//   havePlain  1 when the request has a "plain" argument. It must
//              belong to the request in hand: the core never clears its
//              own flag, so the caller clears it before each request
//              (PortalServer::answerRequest() in WebPortal.cpp).
// The argument itself stays, with an empty text, so the core finds it as
// before and frees it with the others at the next request.
template <class Arg>
void releasePlain(Arg* args, int count, int havePlain) {
  auto* plain = plainArgument(args, count, havePlain);
  if (!plain) return;
  // Assigning a new empty text frees the old buffer at once. Emptying the
  // text in place (clear()) would keep the buffer.
  plain->value = decltype(plain->value)();
}

// Frees the body when a page handler ends, whichever way it ends: also when
// it answers early (no login, a refused request) before it reads the body.
//   server  has releaseBody() (PortalServer in WebPortal.cpp)
// Put it on the first line of a handler that takes a body:
//   bodyrelease::ReleaseOnExit<PortalServer> release(server);
template <class Server>
class ReleaseOnExit {
 public:
  explicit ReleaseOnExit(Server& server) : server_(&server) {}
  ~ReleaseOnExit() { now(); }

  // Error responses need heap for HTTP headers before the handler exits.
  void now() {
    if (!server_) return;
    server_->releaseBody();
    server_ = nullptr;
  }
  ReleaseOnExit(const ReleaseOnExit&) = delete;
  ReleaseOnExit& operator=(const ReleaseOnExit&) = delete;

 private:
  Server* server_;
};

}  // namespace bodyrelease
