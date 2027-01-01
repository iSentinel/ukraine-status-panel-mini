#include "MiniAida64.h"
#include "WebPortal.h"
#include "PortalJsonReply.h"
#include "AnswerLimit.h"
#ifdef USP_POWER_CONNECT_TRACE
#include "MiniPowerConnectTrace.h"
#endif
#include "MiniFlashText.h"   // USP_KEY(): JSON keys kept in flash
#include "config.h"
#include "MiniApPolicy.h"
#include "MiniNetworkIdentity.h"
#include "MiniHostname.h"
#include "MiniSettingsIntegrity.h"
#include "Platform.h"
#include "WebGuard.h"
#include "DigestAuth.h"
#include "UploadLatch.h"
#include "UpdateBuffer.h"
#include "ImageTarget.h"
#include "ImageRollback.h"
#if defined(ARDUINO_ARCH_ESP8266)
#include "ImageCheck.h"
#include <StreamDev.h>              // StreamConstPtr, for sendBytes()
#else
#include "BoardOtaLayout.h"
#endif
#include <MD5Builder.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <lwip/sockets.h>           // select(), for AnswerLink
#endif
#include "JsonText.h"
#include <LittleFS.h>
// The settings page (src/webui.html) with the features of this build, made
// by extra_script.py in the build folder (docs/WEB_PAGE_PARTS.md).
#include "webui_cut.h"
#include "MiniDiag.h"   // USP_MINI_DIAG_REPORTS
#if USP_MINI_DIAG_REPORTS
#include "web/diag_page.h"
#endif
#include "StatusJson.h"
#include "PortalRefusal.h"
#include "Sha256Stream.h"
#include "BoardImageIdentity.h"
#include "MiniClient.h"
#include "MiniAlertMapDraw.h"  // mapShapes()
#include "MiniFuelStatus.h"   // fuel prices in the status reply
#include "MiniCurrentStack.h"
#include "MiniCities.h"
#include "MiniPowerLayout.h"
#include "MiniPowerDayStats.h"         // USP_MINI_POWER_TOTALS
#include "MiniPowerDisplayBoundary.h"
#include "MiniPowerKeep.h"            // backupPlanHolds()
#include "MiniScreenOrder.h"
#include "MiniScreenPlan.h"
#include "MiniTheme.h"
#include "MiniDiagScreen.h"   // USP_MINI_DIAG_SCREEN
#include "MiniMode.h"
#include "PortalInfo.h"
#include "MiniMqtt.h"
#include "NetworkSearch.h"
#include "MiniHistory.h"
#if USP_MINI_MQTT_WIDGETS
#include "MiniMqttCommand.h"   // reasons of refused commands in the status
#endif
#include "TlsGate.h"
#include "PortalBodyLimit.h"
#include "BodyRelease.h"
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
#include "BodyReadWatch.h"
#include "LineReadWatch.h"
#endif
#include "RequestIntake.h"
#include "RequestGuard.h"
#include "ConnectionEnds.h"
#include "SilentClient.h"
#include "Net.h"
#include "KeepAliveGuard.h"
#include "TxOrder.h"
#include "WifiLog.h"
#include "LoopDiag.h"
#include "Gfx.h"
#include "BuildInfo.h"
#include "BuildId.h"
#include "Clock.h"
#include "SettingsTransaction.h"
#include "ViewJson.h"

// Defined in main.cpp — re-init every mode + force a repaint after a config change.
extern void appInvalidate();
extern bool appApplyMiniSettings();
extern bool appMiniSafeMode();
extern const char* appResetReason();   // last reset reason (diagnostics)
extern RestartWhy appRestartWhy();     // the same for the owner (RestartWhy.h)
extern void appApplyBrightness();   // main.cpp: re-resolve effective brightness now
extern int  appBacklightSteps();    // main.cpp: backlight level now, 0..255

// The web server, with one more question answered: is the request in hand
// HTTP/1.0? Neither core has a public way to ask (the version is a protected
// member, `_currentVersion`, 0 for "1.0"). A reply of unknown length is sent
// chunked only to a client of HTTP/1.1 or above (the cores' _prepareHeader), so
// handleStatus needs to know which of the two it is writing.
#if defined(ARDUINO_ARCH_ESP32) && USP_MINI_BODY_LIMIT
// What RequestGuard.h asks the web page (see "receive limits" below).
struct GuardRules {
  static uint32_t now() { return millis(); }
  static bool headersFit(const reqrules::Headers& headers);
  static uint32_t bodyMs();
  static bool takingFile();
  static void refuse(portalbody::Verdict verdict);
};
#endif

class PortalServer : public WebServerClass {
 public:
  explicit PortalServer(int port) : WebServerClass(port) {}
  bool requestIsHttp10() const { return _currentVersion == 0; }
  // Whether a multipart upload is being parsed, so that server.upload() points
  // at one. A request without an upload object must never reach upload code.
  bool uploadInProgress() const { return _currentUpload != nullptr; }
  // Notes that the connection in hand ends without a proper answer, and the
  // status code of a refusal (ConnectionEnds.h, issue #330). Only a test
  // build with USP_MINI_PORTAL_DIAG=1 keeps such notes.
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT && USP_MINI_PORTAL_DIAG
  void noteEnd(connends::Why why, uint16_t code = 0);
#else
  void noteEnd(connends::Why, uint16_t = 0) {}
#endif
#if defined(ARDUINO_ARCH_ESP32) && USP_MINI_BODY_LIMIT
  // The Content-Length of the request in hand, as the core has read it:
  // the number of bytes it is about to read (receive limits, BodyGate).
  int requestContentLength() const { return _clientContentLength; }
  // The core reads and answers every request through this connection.
  NetworkClient& client() override { return _guarded; }
#endif
  // Frees the memory of the request body once the page has read it
  // (BodyRelease.h, issue #131). Only the ESP8266 core keeps the body until
  // the next request; on the ESP32 this does nothing.
  void releaseBody() {
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
    // Only with the receive limits: answerRequest() then clears the core's
    // "plain" flag before every request, so the flag is never left over.
    bodyrelease::releasePlain(_currentArgs, _currentArgCount, _currentArgsHavePlain);
#endif
  }
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  // The body is appended to the argument array by core 3.1.2. Reading
  // it by name would also match an earlier URL argument named "plain".
  const String* plainBody() const {
    const auto* arg = bodyrelease::plainArgument(_currentArgs, _currentArgCount,
                                                 _currentArgsHavePlain);
    return arg ? &arg->value : nullptr;
  }
  // One round of the web server, in place of the core's handleClient().
  // The core starts to read a request as soon as its first byte is there
  // and then waits for the rest, and the panel does nothing else in that
  // time. Here the request is first taken in without waiting
  // (RequestIntake.h); the core reads it only when all of it has arrived.
  // The steps follow handleClient() of the pinned core 3.1.2
  // (ESP8266WebServer-impl.h).
  void serve();
  // The request that is arriving or being answered.
  intake::Intake& request() { return _request; }
  // Ends requests that hold memory an alert check needs
  // (webPortalMakeRoom()).
  void makeRoom(const waitingclients::Room& need);
  // True while a large body is arriving (webPortalTakingLargeBody()).
  bool takingLargeBody() const;

 private:
  bool takeNextClient();
  bool readRound();
  bool closeRound();
  bool answerRequest();
  void refuseRequest(portalbody::Verdict verdict);
  void dropClient();
  void closeAside(connends::Why why);
  void swapAside();
  intake::Intake _request;
  silentclient::Aside<WiFiClient> _aside;   // sent nothing yet, served later
#endif
#if defined(ARDUINO_ARCH_ESP32) && USP_MINI_BODY_LIMIT

 protected:
  NetworkClient& acceptClient() override;
  void closeClient() override {
    _guarded = NetworkClient();
    WebServerClass::closeClient();
  }

 private:
  reqguard::GuardedClient<NetworkClient, GuardRules> _guarded;
#endif
};
static PortalServer     server(80);
static Settings*        S = nullptr;
static bool             g_reboot = false;
static uint32_t         g_rebootAt = 0;
static RestartWhy       g_rebootWhy = RestartWhy::Button;

#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT && USP_MINI_PORTAL_DIAG
// Only the latest qualifying event of each kind, never request text or headers.
enum class PortalMemReason : uint8_t {
  Intake = 1, AlertRoom, EmptyPlain, JsonNoMemory,
};
struct PortalDiag {
  intake::HeaderTiming head;
  uint32_t headSeq = 0;
  uint32_t memSeq = 0;
  uint32_t bodyBytes = 0;
  uint32_t heap = 0;
  uint32_t block = 0;
  uint32_t taken = 0;      // connections taken from the waiting list
  uint32_t answered = 0;   // requests handed to the web server
  PortalMemReason reason = PortalMemReason(0);
};
static PortalDiag g_portalDiag;
static uint32_t g_portalBodyBytes = 0;
static connends::Log g_connectionEnds;

// What is the same for every entry: the state of `client` and the memory.
static connends::End endOf(WiFiClient& client, connends::Why why) {
  connends::End end;
  end.why = why;
  // A connection that is gone has no port any more; one whose client has
  // closed its side still has it, and the core reports it as CLOSED.
  end.link = !client.remotePort()          ? connends::Link::Lost
             : client.status() == CLOSED ? connends::Link::Closed
                                         : connends::Link::Open;
  end.heap = platformFreeHeap();
  end.block = platformMaxFreeBlock();
  return end;
}

void PortalServer::noteEnd(connends::Why why, uint16_t code) {
  // The web server says only that it could not read a request. For the
  // firmware upload it is worth knowing whether the file had started.
  if (why == connends::Why::RequestBroken) {
    if (_currentUpload) why = connends::Why::FileCut;
    else if (_currentUri == F("/update")) why = connends::Why::FormStart;
  }
  connends::End end = endOf(_currentClient, why);
  end.code = code;
  if (_currentUpload) end.bytes = _currentUpload->totalSize + _currentUpload->currentSize;
  g_connectionEnds.note(millis(), end);
}

static void recordPortalMemory(PortalMemReason reason, uint32_t bytes) {
  // Capture before sending the error or releasing the body.
  ++g_portalDiag.memSeq;
  g_portalDiag.reason = reason;
  g_portalDiag.bodyBytes = bytes;
  g_portalDiag.heap = platformFreeHeap();
  g_portalDiag.block = platformMaxFreeBlock();
}

static void recordPortalHeader(const intake::Intake& request) {
  const auto t = request.headerTiming();
  // Usual status polling must not overwrite the slow-header probe.
  if (t.elapsedMs < reqrules::kHeaderMs) return;
  ++g_portalDiag.headSeq;
  g_portalDiag.head = t;
}
#endif

static void scheduleReboot(uint32_t inMs, RestartWhy why) {
  g_reboot = true;
  g_rebootWhy = why;
  g_rebootAt = millis() + inMs;
}

// ---- CSRF and DNS-rebinding guard ------------------------------------------
// Every handler goes through requireAuth(), which calls this first. The OTA
// upload callback runs before its final handler, so they only ask guardAllowed() and write nothing
// when it says no; the final handler then answers 403 through requireAuth().
// Rules in WebGuard.h.
//   - Host: checked on every request, but not in AP mode. There the phone's
//     captive-portal probe arrives with whatever name it is checking
//     (connectivitycheck.gstatic.com, captive.apple.com, ...) and must get the
//     redirect; the network is the device's own, so nothing can rebind to it.
//   - Origin / Sec-Fetch-Site: checked on anything that is not GET/HEAD/OPTIONS.
//     A request carrying neither (curl, scripts) passes.
// guardReject() returns the refusal text (kept in flash), or nullptr when the
// request may proceed. It answers nothing, so it is safe inside an upload callback.
static PGM_P guardReject() {
  if(S->integrityFailed)return PSTR("Configuration integrity unavailable");
  if(g_reboot)return PSTR("Reboot pending");
  String host = server.hostHeader();
  if (netMode() != NET_AP) {
    const char* name = netHostname();
    if (!webguard::hostAllowed(host.c_str(), name)) return PSTR("Forbidden: unexpected Host header");
  }
  HTTPMethod m = server.method();
  if (m != HTTP_GET && m != HTTP_HEAD && m != HTTP_OPTIONS) {
    String origin = server.header("Origin");
    String site   = server.header("Sec-Fetch-Site");
    if (!webguard::originAllowed(origin.c_str(), site.c_str(), host.c_str()))
      return PSTR("Forbidden: cross-site request");
  }
  return nullptr;
}

static bool guardAllowed() { return guardReject() == nullptr; }

// Every refusal but the login (401) and the firmware upload goes through
// here: `error` is the reason and `code` the word for programs, both kept in
// flash. Without `code` it is the usual one of the status (PortalRefusal.h).
__attribute__((noinline)) static void refuse(int status, PGM_P error, PGM_P code = nullptr) {
  char body[portalrefusal::kBodySize];
  const size_t size = portalrefusal::writeBody(
      body, code ? code : portalrefusal::usualCode(status), error);
  server.send_P(status, "application/json", body, size);
}

// Returns true when the request may proceed; on false it has already answered.
static bool guardRequest() {
  PGM_P why = guardReject();
  if (!why) return true;
  // Programs that send a firmware file read its answers as plain text
  if (server.uri() == F("/update")) server.send_P(403, "text/plain", why);
  else refuse(403, why);
  return false;
}

// ---- optional web UI password ---------------------------------------------
// Off by default. While a password is stored, every handler below starts with
// this line and every page and endpoint needs the credentials. Digest, not basic, so the password
// is never sent over a plain-HTTP LAN. One deliberate exception: the
// captive-portal probes, which a phone fires before anyone can type a
// password and which only ever redirect.
//
// On the ESP8266 the Digest check is ours (DigestAuth.h), not the library's: the
// library keeps ONE nonce for the whole server and replaces it on every 401, so a
// second client logs the first one out (esp8266/Arduino#9349). Ours signs the
// nonce with a key drawn from the hardware RNG at boot (and again whenever
// millis() wraps, every 49.7 days) and keeps nothing, so any number of clients
// stay logged in. A Basic login still goes to the library's check.
static uint32_t g_digestKey[digestauth::kKeyLen / 4];   // random per boot and per millis() wrap, never saved
static digestauth::WrapWatch g_wrapWatch;

// The hardware RNG is a real one while the radio is on, which it is here.
static void drawDigestKey() {
  for (size_t i = 0; i < sizeof g_digestKey / sizeof g_digestKey[0]; i++) g_digestKey[i] = platformRandom();
}

static void digestMd5Hex(const digestauth::Piece* parts, size_t count, char out[33]) {
  MD5Builder md5;
  md5.begin();
  for (size_t i = 0; i < count; i++) md5.add(reinterpret_cast<const uint8_t*>(parts[i].p), (uint16_t)parts[i].n);
  md5.calculate();
  md5.getChars(out);
}

// The crypto policy of DigestAuth.h. Direct calls only, so the stack tools can follow them.
struct DigestCrypto {
  void md5Hex(const digestauth::Piece* parts, size_t count, char out[33]) const { digestMd5Hex(parts, count, out); }
  void hmac16(const uint8_t key[digestauth::kKeyLen], const uint8_t* msg, size_t len, uint8_t out[16]) const {
    Sha256Stream sha;
    digestauth::hmac16Sha256(sha, key, msg, len, out);
  }
};

// The method names are flash text (RAM is tight, DigestAuth.h): digestLogin
// copies the one it needs into a small buffer, because the hash reads RAM.
static digestauth::PStr methodName(HTTPMethod m) {
  switch (m) {
    case HTTP_POST:    return DIGESTAUTH_P("POST");
    case HTTP_PUT:     return DIGESTAUTH_P("PUT");
    case HTTP_DELETE:  return DIGESTAUTH_P("DELETE");
    case HTTP_HEAD:    return DIGESTAUTH_P("HEAD");
    case HTTP_PATCH:   return DIGESTAUTH_P("PATCH");
    case HTTP_OPTIONS: return DIGESTAUTH_P("OPTIONS");
    default:           return DIGESTAUTH_P("GET");
  }
}

// The stack is tight, so each step below is a sibling that returns
// before the next one starts, and none holds a String or a big buffer
// while a deeper call runs. The deepest chain from requireAuth() (frames from
// -fstack-usage, added up along the direct calls of the linked image) stays
// under 1,000 B.

// -1: the request has no Digest header (the library's check decides). Else the
// digestauth::Result of checking it. The Authorization String is read here, in a
// frame that is gone before the check's hashes start.
static int __attribute__((noinline)) digestLogin() {
  const String& auth = server.header(F("Authorization"));
  if (!digestauth::isDigestScheme(auth.c_str(), auth.length())) return -1;
  // 8 bytes: the longest name, OPTIONS, and its NUL
  char method[8];
  digestauth::copyP(method, sizeof method, methodName(server.method()));
  return digestauth::check(
      DigestCrypto(), reinterpret_cast<const uint8_t*>(g_digestKey), millis(), auth.c_str(), auth.length(),
      method, server.uri().c_str(), S->auth.user.c_str(), S->auth.pass.c_str(), AUTH_REALM);
}

// The library's own check (Basic login).
static bool __attribute__((noinline)) basicLogin() {
  return server.authenticate(S->auth.user.c_str(), S->auth.pass.c_str());
}

// Is this request logged in? Sends nothing, so the two upload callbacks can ask
// it too. `stale` (may be null) is set when the password was right but the
// nonce is expired or from another boot: the 401 then says stale=true and the
// browser asks again without showing the password box.
static bool loginValid(bool* stale) {
  if (stale) *stale = false;
  int r = digestLogin();
  if (r >= 0) {
    if (stale) *stale = (r == digestauth::Stale);
    return r == digestauth::Ok;
  }
  return basicLogin();
}

// Adds the WWW-Authenticate header. Its own frame (the text buffer), which is
// gone before the 401 is sent, so the buffer never sits under the send.
static void __attribute__((noinline)) addChallengeHeader(const char* nonce, bool stale) {
  char value[104];
  // "Digest realm=\"" 14 + realm + "\", qop=\"auth\", nonce=\"" 22 + nonce 40 + "\", stale=true" 13 + NUL
  static_assert(sizeof(AUTH_REALM) + 89 <= sizeof value, "the challenge text must fit: there is no fallback");
  if (digestauth::challenge(value, sizeof value, AUTH_REALM, nonce, stale)) server.sendHeader(F("WWW-Authenticate"), value);
}

// The 401 that asks for a login. Not inlined into requireAuth: its nonce buffer
// would sit in requireAuth's frame while the login check runs.
static void __attribute__((noinline)) sendChallenge(bool stale) {
  char nonce[digestauth::kNonceLen + 1];
  digestauth::makeNonce(DigestCrypto(), reinterpret_cast<const uint8_t*>(g_digestKey), millis(), nonce);
  addChallengeHeader(nonce, stale);
  server.send_P(401, "text/html", PSTR("Authentication required"));
}

// True when no password is stored or the login is good; otherwise sends
// the login challenge and returns false.
static bool loginPassed() {
  if (!S->auth.pass.length()) return true;   // a stored password is the lock
  bool stale = false;
  if (loginValid(&stale)) return true;
  sendChallenge(stale);
  return false;
}

constexpr uint16_t kMaxNotifyBytes = 512;   // largest body of /api/notify

static uint32_t g_usedAt = 0;   // webPortalUsedAt()

// Requests that a program or an open page repeats by itself.
static bool repeatedRequest() {
  const String& uri = server.uri();
  return uri == F("/api/status") || uri == F("/api/view") || uri == F("/api/info") ||
         uri == F("/api/notify") || uri == F("/api/widgets") ||
         uri == F("/api/events") ||
         uri == F("/api/screen");
}

// Returns true when the request may proceed; on false it has already answered.
static bool requireAuth() {
  if (guardRequest() && loginPassed()) {
    if (!repeatedRequest()) g_usedAt = millis();
    return true;
  }
  // The refused request is not read any further: free its body now, not
  // at the next request (BodyRelease.h, #131).
  server.releaseBody();
  return false;
}


// ---------------------------------------------------------------------------
// The connection of the current answer, for answer::LimitedClient. The pieces
// go straight to it: sendContent() of the web server sends the same bytes but
// does not say when a write came up short.
struct AnswerLink {
  static bool hasRoom(size_t count) {
#if defined(ARDUINO_ARCH_ESP32)
    // This core tells only "there is room", and then at least 2.8 KB fit.
    // It waits here for up to 50 ms. An error counts as room: the write that
    // follows then fails at once.
    (void)count;
    const int socket = server.client().fd();
    if (socket < 0) return true;
    fd_set waiting;
    FD_ZERO(&waiting);
    FD_SET(socket, &waiting);
    timeval wait = {0, 50000};
    return select(socket + 1, nullptr, &waiting, nullptr, &wait) != 0;
#else
    WiFiClient& client = server.client();
    // To a closed connection the write below fails at once.
    if (!client.connected() || size_t(client.availableForWrite()) >= count) return true;
    delay(1);
    return false;
#endif
  }
  static size_t write(const uint8_t* data, size_t count) {
    const size_t taken = server.client().write(data, count);
    yield();   // CONTRIBUTING: a loop over input-sized data yields
    return taken;
  }
  // stop() would only queue the end of the connection and leave the unsent
  // data on the heap for minutes; abort() frees it at once (ESP8266 core
  // 3.1.2).
  static void abandon() {
#if defined(ARDUINO_ARCH_ESP32)
    server.client().stop();   // the ESP32 client has no abort(); stop() frees it
#else
    server.client().abort();
#endif
  }
};
using AnswerClient = answer::LimitedClient<AnswerLink, millis>;
// Room for the headers of any answer: an open connection can still hold data
// of the answer before. Without room the connection is given up, but the
// headers must still be "sent" after it, because the web server would keep
// them for the next answer.
constexpr size_t HeaderRoom = 512;

// How long an answer waits while the browser takes no data, before it is
// given up.
constexpr uint32_t SendStallMs = 4000;

// Sends an answer of `size` bytes at `data` (in memory or in flash).
//
// The web server of the ESP8266 core gives an answer up when the browser
// takes no data for 1 second (the wait of the core's own text reader, used
// by send() and send_P()). A lost Wi-Fi packet is sent again only after 1
// to 3 seconds, so one lost packet cut the page or the settings part way.
// Here the wait is SendStallMs; it starts again after every piece taken, and
// the whole answer has the limit of AnswerLimit.h.
static void sendBytes(int code, const char* type, const char* data, size_t size) {
  AnswerClient client(SendStallMs);
  client.readyOrAbandon(HeaderRoom);
#if defined(ARDUINO_ARCH_ESP8266)
  answer::LimitedSource<StreamConstPtr, millis> source(client.limit(), data, size);
  source.setTimeout(SendStallMs);
  server.send(code, type, &source, size);
  const bool sent = source.allSent();
#else
  constexpr size_t PacketBytes = 1436;
  server.setContentLength(size);
  server.send(code, type, "");   // the headers only
  const bool sent = client.sendAll(reinterpret_cast<const uint8_t*>(data), size, PacketBytes);
#endif
  if (!sent) client.abandon();
}

// Share the flash literals across routes, including builds without widgets.
static void sendOk() {
  server.send_P(200, "application/json", PSTR("{\"ok\":true}"));
}

static void sendJsonMemoryError() {
  refuse(503, PSTR("not enough memory to send this, try again"));
}

static void sendJson(JsonDocument& doc, int code = 200) {
  size_t size;
  auto out = smalltv::takeJsonReply(doc, size);
  if (!out) {
    sendJsonMemoryError();
    return;
  }
  sendBytes(code, "application/json; charset=utf-8", out.get(), size);
}

// The settings page. The browser may keep a copy, but must ask every time
// whether it is still current ("no-cache" + ETag). When the page has not
// changed since that copy, the answer is a short "304 Not Modified" instead
// of about 23 KB, which saves time and memory while the panel starts up.
static void handleRoot() {
  if (!requireAuth()) return;
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("ETag", WEBUI_HTML_GZ_ETAG);
  if (server.header("If-None-Match") == WEBUI_HTML_GZ_ETAG) {
    server.send(304);
    return;
  }
  server.sendHeader("Content-Encoding", "gzip");   // WEBUI_HTML_GZ is gzip'd (webui_cut.h is generated)
  sendBytes(200, "text/html", (PGM_P)WEBUI_HTML_GZ, WEBUI_HTML_GZ_LEN);
}

#if USP_MINI_DIAG_REPORTS
// GET /diag: what this firmware sends, in three languages.
static void handleDiagPage() {
  if (!requireAuth()) return;
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("Content-Encoding", "gzip");
  sendBytes(200, "text/html", (PGM_P)DIAG_HTML_GZ, DIAG_HTML_GZ_LEN);
}

// GET /api/diag: the number of the panel and the state of its reports. The
// key of the panel is never shown.
static void handleDiagGet() {
  if (!requireAuth()) return;
  const auto& diag = uspmini::miniDiag;
  char id[33], out[128];
  uspmini::diagHex(diag.state().id, id);
  USP_SNPRINTF(out, sizeof out, "{\"id\":\"%s\",\"waiting\":%s,\"forget\":%s,\"status\":%d,\"takenAgo\":%ld}", id,
               diag.state().waiting ? "true" : "false", diag.forgetting() ? "true" : "false",
               diag.lastStatus(), long(diag.takenAgoSec(millis())));
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

// GET /api/diag/report: the last report as it was or will be sent.
static void handleDiagReport() {
  if (!requireAuth()) return;
  std::unique_ptr<char[]> text(new (std::nothrow) char[uspmini::kDiagReportMax]);
  if (!text) {
    sendJsonMemoryError();
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  File file = LittleFS.open(USP_DIAG_REPORT_FILE, "r");
  const size_t size = file ? file.readBytes(text.get(), uspmini::kDiagReportMax) : 0;
  file.close();
  if (size) sendBytes(200, "application/json", text.get(), size);
  else refuse(404, PSTR("no report yet"));
}

// POST /api/diag/forget: ask the server to delete the reports of this panel.
static void handleDiagForget() {
  if (!requireAuth()) return;
  if (uspmini::miniDiag.askForget()) sendOk();
  else refuse(503, PSTR("not saved, try again"), PSTR("save"));
}
#endif  // USP_MINI_DIAG_REPORTS

static void handleGetConfig() {
  if (!requireAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  JsonDocument doc;
  JsonObject root = doc.to<JsonObject>();
  settingsToJson(*S, root, /*includeSecrets=*/false);
  // Which chip this build runs on (the UI warns about per-chip limitations).
  root[USP_KEY("board")] = FW_BOARD;
  root[USP_KEY("effectiveHostname")] = netHostname();
  root[USP_KEY("manualOta")] = true;
#if defined(USP_BOARD_C2) || defined(USP_BOARD_SDC2)
  root[USP_KEY("chip")] = "esp32c2";
#elif defined(ARDUINO_ARCH_ESP32)
  root[USP_KEY("chip")] = "esp32";
#else
  root[USP_KEY("chip")] = "esp8266";
#if USP_MINI_MONO_IRAM
  root[USP_KEY("monoIram")] = true;
#endif
#endif
  sendJson(doc);
}

// No room for 128 bytes for this long: the client is gone. The core's 5 s per
// write held up every other request that long.
constexpr uint32_t StatusSendTimeoutMs = 1500;

// GET /api/status. The reply is written in 128-byte pieces as the values are
// read, never built whole (StatusJson.h): its length is not known before the
// last value, and uptime and heap change meanwhile, so it goes out chunked.
// 3.2.1 built a document and a String of it; six requests at once then left
// the ESP8266 with a 648-byte largest block, and a diag build crashed.
// The TLS gate keys (TlsGate.h); a sibling for the same reason as statusFetch.
__attribute__((noinline)) static void statusTls(smalltv::PieceWriter<128>& out) {
  const TlsGateStats& g = tlsGateStats();
  smalltv::writeStatusTls(out, g.free, g.block, g.skipped);
}
// The heap readings (lows since boot; heap and block at the last install's
// validation); a sibling for the same reason as statusFetch. Reads only.
__attribute__((noinline)) static void statusReadings(smalltv::PieceWriter<128>& out) {
  uint32_t heap, blk;
  platformLows(heap, blk);
  smalltv::writeStatusLows(out, heap, blk);
#if defined(ARDUINO_ARCH_ESP8266)
  smalltv::statusout::member(out, PSTR(",\"wifiKeepAliveSkips\":"), keepalive::skipped());
  smalltv::statusout::member(out, PSTR(",\"wifiReordered\":"), txorder::reordered());
  smalltv::statusout::member(out, PSTR(",\"wifiLostEnds\":"), txorder::lostEnds());
#endif
}
using StatusOut = smalltv::PieceWriter<128>;
using smalltv::statusout::member;
using smalltv::statusout::memberReason;

#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT && USP_MINI_PORTAL_DIAG
// Where the main loop spends its time (LoopDiag.h): sums since boot, and the
// longest single run of each part since the last status read.
__attribute__((noinline)) static void statusLoopDiag(StatusOut& out) {
  loopdiag::Totals& t = loopdiag::totals();
  member(out, PSTR(",\"loopPasses\":"), t.passes);
  member(out, PSTR(",\"loopWebTaken\":"), g_portalDiag.taken);
  member(out, PSTR(",\"loopWebAnswered\":"), g_portalDiag.answered);
  member(out, PSTR(",\"loopNetMs\":"), t.sumMs[loopdiag::Net]);
  member(out, PSTR(",\"loopWebMs\":"), t.sumMs[loopdiag::Web]);
  member(out, PSTR(",\"loopScreensMs\":"), t.sumMs[loopdiag::Screens]);
  member(out, PSTR(",\"loopDownloadsMs\":"), t.sumMs[loopdiag::Downloads]);
  member(out, PSTR(",\"loopAida64Ms\":"), t.sumMs[loopdiag::Aida64]);
  member(out, PSTR(",\"loopMqttMs\":"), t.sumMs[loopdiag::Mqtt]);
  member(out, PSTR(",\"loopNetMaxMs\":"), t.maxMs[loopdiag::Net]);
  member(out, PSTR(",\"loopWebMaxMs\":"), t.maxMs[loopdiag::Web]);
  member(out, PSTR(",\"loopScreensMaxMs\":"), t.maxMs[loopdiag::Screens]);
  member(out, PSTR(",\"loopDownloadsMaxMs\":"), t.maxMs[loopdiag::Downloads]);
  member(out, PSTR(",\"loopAida64MaxMs\":"), t.maxMs[loopdiag::Aida64]);
  member(out, PSTR(",\"loopMqttMaxMs\":"), t.maxMs[loopdiag::Mqtt]);
  member(out, PSTR(",\"loopSlowDownload\":"), unsigned(t.slowDownload));
  for (uint32_t& longest : t.maxMs) longest = 0;
  t.slowDownload = '-';   // it belongs to the longest run just reported
}

// The connections that ended without a proper answer (ConnectionEnds.h),
// the newest first.
__attribute__((noinline)) static void statusConnectionEnds(StatusOut& out) {
  member(out, PSTR(",\"connEndCount\":"), g_connectionEnds.count());
  smalltv::jsonout::raw(out, PSTR(",\"connEnds\":["));
  const uint32_t now = millis();
  for (uint8_t back = 0; back < g_connectionEnds.size(); ++back) {
    const connends::End& end = g_connectionEnds.newest(back);
    member(out, back ? PSTR(",{\"port\":") : PSTR("{\"port\":"), unsigned(end.port));
    member(out, PSTR(",\"why\":"), unsigned(end.why));
    member(out, PSTR(",\"link\":"), unsigned(end.link));
    member(out, PSTR(",\"code\":"), unsigned(end.code));
    member(out, PSTR(",\"agoMs\":"), now - end.atMs);
    member(out, PSTR(",\"openMs\":"), end.openMs);
    member(out, PSTR(",\"awayMs\":"), end.awayMs);
    member(out, PSTR(",\"download\":"), unsigned(end.download));
    member(out, PSTR(",\"bytes\":"), end.bytes);
    member(out, PSTR(",\"heap\":"), end.heap);
    member(out, PSTR(",\"block\":"), end.block);
    smalltv::jsonout::raw(out, PSTR("}"));
  }
  smalltv::jsonout::raw(out, PSTR("]"));
}

__attribute__((noinline)) static void statusPortalDiag(StatusOut& out) {
  member(out, PSTR(",\"portalDiagHeaderSeq\":"), g_portalDiag.headSeq);
  member(out, PSTR(",\"portalDiagHeaderMs\":"), g_portalDiag.head.elapsedMs);
  member(out, PSTR(",\"portalDiagHeaderAwayMs\":"), g_portalDiag.head.discountedMs);
  member(out, PSTR(",\"portalDiagMemorySeq\":"), g_portalDiag.memSeq);
  member(out, PSTR(",\"portalDiagMemoryReason\":"), unsigned(g_portalDiag.reason));
  member(out, PSTR(",\"portalDiagMemoryBodyBytes\":"), g_portalDiag.bodyBytes);
  member(out, PSTR(",\"portalDiagMemoryHeap\":"), g_portalDiag.heap);
  member(out, PSTR(",\"portalDiagMemoryBlock\":"), g_portalDiag.block);
  statusLoopDiag(out);
  statusConnectionEnds(out);
}
#endif

// JSON keys of one request's details (uspmini::FetchDiag) in /api/status.
// Each key is a PSTR literal with its comma and quotes; nullptr leaves the
// value out. The names differ between services for older readers.
struct DiagKeys {
  const char* http;
  const char* tls;
  const char* bodyResult;
  const char* bytes;
  const char* rx;
  const char* elapsed;
  const char* handshake;
};

// The details of one request, under the keys `k`. One function for every
// service, so the services cannot drift apart.
__attribute__((noinline)) static void statusDiag(StatusOut& out, const DiagKeys& k,
                                                 const uspmini::FetchDiag& d) {
  if (k.http) member(out, k.http, d.status);
  if (k.tls) member(out, k.tls, d.tls);
  if (k.bodyResult) member(out, k.bodyResult, d.bodyResult);
  if (k.bytes) member(out, k.bytes, d.bodyBytes);
  if (k.rx) member(out, k.rx, d.rx);
  if (k.elapsed) member(out, k.elapsed, d.elapsedMs);
  if (k.handshake) member(out, k.handshake, d.handshakeMs);
}

// Fixed device facts and readings for the head of the reply. `ssid`, `ip`
// and `clock` must outlive `d`; `sun` is a buffer of `sunSize` bytes.
static void statusDevice(smalltv::StatusData& d, const String& ssid, const String& ip,
                         const String& clock, char* sun, size_t sunSize) {
  d.fw = FW_NAME;
  d.version = FW_VERSION_FULL;
  d.build = buildCommit();   // the exact source commit of this image
#if defined(ARDUINO_ARCH_ESP32)
  d.variant = uspmini::imageIdentityVariant();  // embedded app identity
#else
  d.variant = FW_VARIANT;
#endif
  d.repo = PSTR(REPO_URL);   // in flash
  d.mode = (netMode() == NET_AP) ? "ap" : "sta";
  d.connected = netConnected();
  d.ssid = ssid.c_str();
  d.ip = ip.c_str();
  d.hostname = netHostname();
  d.rssi = netRSSI();
  d.wifiFail = netFailReason();
  d.heap = ESP.getFreeHeap();
  d.maxblk = platformMaxFreeBlock();     // largest contiguous block (TLS handshake needs one)
  d.contstk = platformFreeContStack();   // primary stack headroom (ESP8266)
  d.uptime = platformUptimeSec();
  d.reset = appResetReason();
  d.synced = clockSynced();
  d.time = clock.c_str();
  d.tz = S->clock.tz.c_str();
  d.night = clockNightActive();          // dimming now
  d.nightHeld = clockNightHeld();        // in the window but waiting for a fresh NTP sync
  d.clockFresh = clockTrusted();         // last NTP sync within the trust window
  if (!clockSunText(*S, sun, sunSize)) sun[0] = 0;
  d.sun = sun;                           // today's sunrise-sunset; left out when empty
  d.bl = appBacklightSteps();            // backlight level now, 0..255
}

#if USP_WIFI_LOG
// `,"wifiLog":[...]`: the Wi-Fi event journal (WifiLog.h, issue 42), oldest
// event first, one short line each, for example "b3 +12s disc 4". It survives
// restarts, so it still shows a lost connection once the panel is back.
// Sending can wait for the network, and a Wi-Fi event written meanwhile can
// shift the lines: the list is a best-effort snapshot.
__attribute__((noinline)) static void statusWifiLog(StatusOut& out) {
  smalltv::jsonout::raw(out, PSTR(",\"wifiLog\":["));
  char line[wifilog::kTextSize];
  const unsigned n = netLogCount();
  for (unsigned i = 0; i < n; i++) {
    if (i) smalltv::jsonout::raw(out, PSTR(","));
    netLogText(i, line, sizeof(line));
    smalltv::jsonout::text(out, line);
  }
  smalltv::jsonout::raw(out, PSTR("]"));
}
#endif

// Screen settings and the firmware update notice.
__attribute__((noinline)) static void statusScreen(StatusOut& out) {
  memberReason(out, PSTR(",\"miniRestart\":"), restartName(appRestartWhy()));
  member(out, PSTR(",\"miniSafeMode\":"), appMiniSafeMode());
  member(out, PSTR(",\"miniDisplayReady\":"), gfxDev() != nullptr);
  member(out, PSTR(",\"miniScreen\":"), uspmini::pageName(g_miniMode.page()));
#if USP_MINI_TIMER
  const uspmini::TimerView timer = g_miniMode.timer();
  member(out, PSTR(",\"miniTimer\":"), uspmini::timerPhaseName(timer.phase));
  member(out, PSTR(",\"miniTimerLeft\":"), unsigned(timer.left));
#endif
#if USP_MINI_SAVING
  // Energy saving: why it is on now ("off", "night" or "battery") and the
  // charge it goes by, -1 when not known (MiniSaving.h).
  const auto& saving = g_miniMode.saving();
  memberReason(out, PSTR(",\"miniSaving\":"),
               saving.state() == uspmini::Saving::Battery ? PSTR("battery") :
               saving.on() ? PSTR("night") : PSTR("off"));
  member(out, PSTR(",\"miniSavingCharge\":"), saving.charge());
#endif
  member(out, PSTR(",\"miniAlertPriority\":"), S->clock.miniAlertPriority);
  member(out, PSTR(",\"miniAlertInRotation\":"), S->clock.miniAlertInRotation);
  member(out, PSTR(",\"miniAlertObservedSec\":"), g_miniMode.durationSeconds());
  // Alerts this panel saw today: their number and total length.
  member(out, PSTR(",\"miniAlertsToday\":"), unsigned(g_miniMode.alertsToday()));
  member(out, PSTR(",\"miniAlertsTodaySec\":"), g_miniMode.alertSecondsToday());
  member(out, PSTR(",\"miniAlertDuration\":"), S->clock.miniAlertDuration);
  member(out, PSTR(",\"miniForecastDays\":"), S->clock.miniForecastDays);
  member(out, PSTR(",\"miniPowerLayout\":"), S->clock.miniPowerLayout);
  member(out, PSTR(",\"miniStackNow\":"), uspmini::currentStack());
#if USP_MINI_HISTORY
  // Records of the history that the flash did not take, only when there are any.
  if (uspmini::miniHistory.failures())
    member(out, PSTR(",\"miniHistoryFails\":"), unsigned(uspmini::miniHistory.failures()));
#endif
#if USP_MINI_DIAG_REPORTS
  member(out, PSTR(",\"miniDiag\":"), true);   // the page links to /diag
#endif
  // The page shows the card "What is new" (MiniNews.h).
  member(out, PSTR(",\"miniNews\":"), g_miniMode.newsOpen());
  // Newer firmware of this build on GitHub ("" when none) and the last error.
  member(out, PSTR(",\"miniUpdate\":"), uspmini::miniClient.updateVersion());
  member(out, PSTR(",\"imageTarget\":"), targetid::record);
  memberReason(out, PSTR(",\"miniUpdateError\":"), uspmini::miniClient.updateError());
}

// Power schedule. A build without it (USP_MINI_POWER 0) sends none of
// these fields, and the web page then hides the Power settings.
__attribute__((noinline)) static void statusPower(StatusOut& out) {
  if (!USP_MINI_POWER) return;
  const auto& c = uspmini::miniClient;
  member(out, PSTR(",\"miniPowerEnabled\":"), c.powerEnabled());
  // Today's totals on the "Plan vs actual" screen: only a build that has
  // them sends this field, so the web page shows their hint only there.
  if (USP_MINI_POWER_TOTALS) member(out, PSTR(",\"miniPowerTotals\":"), true);
  member(out, PSTR(",\"miniPowerAllocated\":"), c.powerAllocated());
  member(out, PSTR(",\"miniPowerState\":"), unsigned(c.powerState()));
  memberReason(out, PSTR(",\"miniPowerError\":"), c.powerError());
  // Emergency outages reported for the group: the hourly plan is off.
  const auto* plan = c.power();
  member(out, PSTR(",\"miniPowerEmergency\":"),
         plan && uspmini::powerEmergency(*plan, int64_t(time(nullptr)), netConnected()));
#if USP_MINI_POWER
  // The operator has not published a plan for today yet.
  member(out, PSTR(",\"miniPowerWaiting\":"),
         plan && uspmini::powerAwaited(*plan, int64_t(time(nullptr))));
  // The backup source: is its plan in use, and how did its last request go.
  member(out, PSTR(",\"miniPowerBackup\":"),
         plan && uspmini::backupPlanHolds(*plan, int64_t(time(nullptr))));
  memberReason(out, PSTR(",\"miniPowerBackupError\":"), c.powerBackupError());
  const DiagKeys backupKeys{PSTR(",\"miniPowerBackupHttp\":"), PSTR(",\"miniPowerBackupTls\":"),
                            nullptr, PSTR(",\"miniPowerBackupBodyBytes\":"),
                            PSTR(",\"miniPowerBackupRx\":"),
                            PSTR(",\"miniPowerBackupElapsedMs\":"),
                            PSTR(",\"miniPowerBackupHandshakeMs\":")};
  statusDiag(out, backupKeys, c.powerBackupDiag());
#endif
  // Last schedule request: HTTP code, TLS error, body, handshake and total time.
  const DiagKeys keys{PSTR(",\"miniPowerHttp\":"), PSTR(",\"miniPowerTls\":"), nullptr,
                      PSTR(",\"miniPowerBodyBytes\":"), nullptr,
                      PSTR(",\"miniPowerElapsedMs\":"), PSTR(",\"miniPowerHandshakeMs\":")};
  statusDiag(out, keys, c.powerDiag());
#ifdef USP_POWER_CONNECT_TRACE
  const auto& trace = uspmini::powerConnectTrace;
  member(out, PSTR(",\"miniPowerConnectStage\":"), uint8_t(trace.stage));
  member(out, PSTR(",\"miniPowerBeforeTcpMs\":"), trace.beforeMs);
  member(out, PSTR(",\"miniPowerTcpMs\":"), trace.tcpMs);
  member(out, PSTR(",\"miniPowerAfterTcpMs\":"), trace.afterMs);
#endif
  smalltv::writePowerAdmission(out, c.powerAdmission());
}

// Name of the server of the alert checks for the status.
static const char* alertSourceName(uspmini::AlertServer server) {
  switch (server) {
    case uspmini::AlertServer::Siren: return "siren.pp.ua";
    case uspmini::AlertServer::Neptun: return "NEPTUN";
    default: return "Kyiv Digital";
  }
}

// Alert source, state and the last alert request.
__attribute__((noinline)) static void statusAlert(StatusOut& out) {
  const auto& c = uspmini::miniClient;
  member(out, PSTR(",\"miniAlertRegion\":"), c.regionalMode() ? "regional" : "Kyiv city");
  member(out, PSTR(",\"miniAlertRegionId\":"), c.alertRegion());
  member(out, PSTR(",\"miniAlertDistrict\":"), c.alertDistrict());
  member(out, PSTR(",\"miniAlertSource\":"), alertSourceName(c.alertServer()));
  member(out, PSTR(",\"miniRegionalEvidence\":"), unsigned(c.regionalDisplay()));
  member(out, PSTR(",\"miniAlert\":"), uspmini::alertName(c.alert()));
  member(out, PSTR(",\"miniAlertThreatMask\":"), c.threats());
  member(out, PSTR(",\"miniAlertType\":"), c.alert() == uspmini::Alert::Clear ? "none" : uspmini::threatName(c.threats()));
#if USP_MINI_TARGETS
  // NEPTUN target list (regional alerts): last error, "" after a good read.
  memberReason(out, PSTR(",\"miniAlertTargetsError\":"), c.targetsError());
  // The report of alerts.in.ua (alert in Kyiv): the same.
  memberReason(out, PSTR(",\"miniAlertBallisticError\":"), c.ballistic().error());
#endif
#if USP_MINI_NEAREST
  // The nearest target NEPTUN tracks at a known point (MiniNearest.h), sent
  // only while one is known: its kind (one ThreatBits value), the distance
  // in km, the side of the horizon it is on (0 north, clockwise to 7
  // north-west) and whether it flies towards the weather place.
  if (const uspmini::NearestTarget* target = c.nearestTarget()) {
    member(out, PSTR(",\"miniNearestKind\":"), unsigned(target->kind));
    member(out, PSTR(",\"miniNearestKm\":"), unsigned(target->km));
    member(out, PSTR(",\"miniNearestSide\":"), unsigned(target->side));
    member(out, PSTR(",\"miniNearestApproaching\":"), target->approaching);
  }
#endif
  memberReason(out, PSTR(",\"miniAlertError\":"), c.alertError());
  const DiagKeys keys{PSTR(",\"miniAlertStatus\":"), PSTR(",\"miniAlertTls\":"),
                      PSTR(",\"miniAlertBodyResult\":"), PSTR(",\"miniAlertBodyBytes\":"),
                      PSTR(",\"miniAlertRx\":"), PSTR(",\"miniAlertElapsedMs\":"),
                      PSTR(",\"miniAlertHandshakeMs\":")};
  statusDiag(out, keys, c.alertDiag());
  // The most an alert check started later than planned since the start.
  member(out, PSTR(",\"miniAlertLateMaxMs\":"), c.alertLateMaxMs());
  // How late the next alert check is right now (a check still waiting).
  member(out, PSTR(",\"miniAlertLateNowMs\":"), c.alertLateNowMs());
  // Alert checks started since boot: grows while alerts are checked.
  member(out, PSTR(",\"miniAlertChecks\":"), c.alertChecks());
  // Valid alert answers since boot, and seconds since the last one.
  smalltv::writeAlertSuccess(out, c.alertsEnabled(), c.alertSuccess(), millis());
  smalltv::writeAlertSkip(out, c.alertSkip(), platformUptimeSec(), millis());
  smalltv::writeLinkWatch(out, c.linkWatch(), platformUptimeSec(), millis());
  smalltv::writeSourceFails(out, c.sourceFails());
  smalltv::writeFailSteps(out, c.failSteps());
}

#if USP_MINI_ALERT_RELAY
// Why the alert relay is not used ("" while all is well), for
// "miniRelayError". The texts stay in flash.
static PGM_P relayProblemText(uspmini::RelayProblem problem) {
  static const char kWords[][8] PROGMEM = {
      "", "setup", "connect", "closed", "silent", "key", "clock", "no data", "memory"};
  static_assert(sizeof(kWords) / sizeof(kWords[0]) == size_t(uspmini::RelayProblem::Memory) + 1,
                "one word for each problem");
  return kWords[uint8_t(problem)];
}

// The owner's own alert server (MiniAlertRelay.h).
__attribute__((noinline)) static void statusRelay(StatusOut& out) {
  if (!S->alertRelay.enabled()) return;
  member(out, PSTR(",\"miniRelayOnline\":"), uspmini::relayOnline());
  member(out, PSTR(",\"miniRelayMessages\":"), uspmini::relayFrames());
  memberReason(out, PSTR(",\"miniRelayError\":"),
               relayProblemText(uspmini::relayProblem(S->alertRelay.get())));
}
#endif

// Name of the weather place: a city of the list, written into `label`, or the
// name found by the search.
static const char* weatherPlace(char (&label)[uspmini::kCityLabelSize]) {
  const auto index = S->clock.weatherCity;
  if (!uspmini::validCity(index)) return S->clock.weatherName;
  uspmini::cityLabel(uspmini::city(index), uspmini::Language::En, label);
  return label;
}

// Weather place, freshness and the last weather request.
__attribute__((noinline)) static void statusWeather(StatusOut& out) {
  const auto& c = uspmini::miniClient;
  {
    char label[uspmini::kCityLabelSize];
    member(out, PSTR(",\"miniWeatherCity\":"), weatherPlace(label));
  }
  member(out, PSTR(",\"miniWeatherFresh\":"), c.weatherFresh());
  memberReason(out, PSTR(",\"miniWeatherError\":"), c.weatherError());
  member(out, PSTR(",\"miniWeatherSeen\":"), c.weatherSeen());
  member(out, PSTR(",\"miniWeatherAgeSec\":"), c.weatherAgeSec());
#if defined(ARDUINO_ARCH_ESP8266)
  smalltv::writeWeatherAdmission(out, c.weatherAdmission());
#endif
  const DiagKeys keys{PSTR(",\"miniWeatherStatus\":"), PSTR(",\"miniWeatherTls\":"),
                      PSTR(",\"miniWeatherBodyResult\":"), PSTR(",\"miniWeatherBodyBytes\":"),
                      PSTR(",\"miniWeatherRx\":"), PSTR(",\"miniWeatherElapsedMs\":"),
                      PSTR(",\"miniWeatherHandshakeMs\":")};
  statusDiag(out, keys, c.weatherDiag());
  // The second weather place, only when one is set: its name, whether its
  // forecast is fresh, the reason of the last failure ("" after a good
  // answer, "disabled" while its screen is off, "no memory" while the
  // panel has no memory for it), the last HTTP code and request time, and
  // how many requests for it started since the panel started.
  if (S->clock.weather2Name[0]) {
    const uspmini::SecondWeather* second = c.weather2();
    member(out, PSTR(",\"miniWeather2City\":"), S->clock.weather2Name);
    member(out, PSTR(",\"miniWeather2Fresh\":"), c.weather2Fresh());
    member(out, PSTR(",\"miniWeather2Seen\":"), second && second->seen);
    member(out, PSTR(",\"miniWeather2AgeSec\":"), second && second->seen ? uint32_t(millis()-second->good)/1000 : 0);
    member(out, PSTR(",\"miniWeather2BodyBytes\":"), second ? second->diag.bodyBytes : 0);
    memberReason(out, PSTR(",\"miniWeather2Error\":"), second ? second->error : c.weather2NoMemory() ? "no memory" : "disabled");
    member(out, PSTR(",\"miniWeather2Status\":"), second ? second->diag.status : 0);
    member(out, PSTR(",\"miniWeather2ElapsedMs\":"), second ? second->diag.elapsedMs : 0);
    member(out, PSTR(",\"miniWeather2Requests\":"), c.weather2Requests());
  }
  // Air quality line (MiniAir.h): "disabled" when off, "" after a good
  // answer, the details of the last request and the hour its answer was
  // about. The values are sent only while the screen shows them.
  memberReason(out, PSTR(",\"miniAirError\":"), c.airError());
  const DiagKeys air{PSTR(",\"miniAirHttp\":"), PSTR(",\"miniAirTls\":"), nullptr,
                     PSTR(",\"miniAirBytes\":"), nullptr, PSTR(",\"miniAirMs\":"),
                     PSTR(",\"miniAirHandshakeMs\":")};
  statusDiag(out, air, c.airDiag());
  member(out, PSTR(",\"miniAirTime\":"), c.airTime());
  // Old values stay on the screen but are not sent: a reader of the status
  // gets only fresh ones, as before.
  const uspmini::Air* values = c.airOld() ? nullptr : c.air();
  if (values) {
    member(out, PSTR(",\"miniAirIndex\":"), unsigned(values->index));
    if (values->pm25 >= 0) member(out, PSTR(",\"miniAirPm25\":"), values->pm25);
    member(out, PSTR(",\"miniAirAgeSec\":"), c.airAgeSec());
  }
}

#if USP_MINI_AIDA64
__attribute__((noinline)) static void statusAida64(StatusOut& out) {
  const auto aida = uspmini::aida64Diagnostics();
  member(out, PSTR(",\"miniAida64Connected\":"), aida.connected);
  member(out, PSTR(",\"miniAida64Frames\":"), aida.frames);
  member(out, PSTR(",\"miniAida64Retries\":"), aida.retries);
  member(out, PSTR(",\"miniAida64RetryInMs\":"), aida.retryInMs);
  out.writeFlash(PSTR(",\"miniAida64Error\":"));
  out.writeFlash(uspmini::aida64ProblemJson(aida.problem));
  member(out, PSTR(",\"miniAida64AgeMs\":"), aida.ageMs);
  member(out, PSTR(",\"miniAida64ServiceMaxMs\":"), aida.serviceMaxMs);
  member(out, PSTR(",\"miniAida64HeapMin\":"), aida.heapMin);
  uspmini::Aida64Sample sample;
  const bool fresh = uspmini::aida64Snapshot(sample);
  member(out, PSTR(",\"miniAida64Fresh\":"), fresh);
  member(out, PSTR(",\"miniAida64Mask\":"), unsigned(sample.valid));
  if (sample.valid & 1) member(out, PSTR(",\"miniAida64CpuLoad100\":"), sample.values[0]);
  if (sample.valid & 2) member(out, PSTR(",\"miniAida64CpuTemp100\":"), sample.values[1]);
  if (sample.valid & 4) member(out, PSTR(",\"miniAida64CpuPower100\":"), sample.values[2]);
  if (sample.valid & 8) member(out, PSTR(",\"miniAida64RamLoad100\":"), sample.values[3]);
  if (sample.valid & 16) member(out, PSTR(",\"miniAida64SsdTemp100\":"), sample.values[4]);
  if (sample.valid & 32) member(out, PSTR(",\"miniAida64Rx100\":"), sample.values[5]);
  if (sample.valid & 64) member(out, PSTR(",\"miniAida64Tx100\":"), sample.values[6]);
  if (sample.valid & 128) member(out, PSTR(",\"miniAida64Fps100\":"), sample.values[7]);
  if (sample.valid & 256) member(out, PSTR(",\"miniAida64GpuLoad100\":"), sample.values[8]);
  if (sample.valid & 512) member(out, PSTR(",\"miniAida64GpuTemp100\":"), sample.values[9]);
}
#endif

// Home devices: the Shelly voltage and SvitloBot.
__attribute__((noinline)) static void statusHome(StatusOut& out) {
  const auto& c = uspmini::miniClient;
#if USP_MINI_SHELLY
  // Shelly voltage (voltage screen): state, phases read and the last error.
  static const char* const kShellyViews[] = {"off", "unknown", "reported", "stale"};
  const auto& shelly = c.shelly();
  member(out, PSTR(",\"miniShelly\":"), kShellyViews[unsigned(c.shellyView()) & 3]);
  member(out, PSTR(",\"miniShellyVoltage\":"), shelly.count ? shelly.volts[S->clock.miniShellyType == 0 ? S->clock.miniShellyPhase % 3 : 0] : 0.0f);
  memberReason(out, PSTR(",\"miniShellyError\":"), c.shellyError());
#if USP_MINI_HOME_DIAG
  // Diagnostics: seconds since the last good reading (only after one) and
  // the failed readings in a row.
  if (shelly.count) member(out, PSTR(",\"miniShellyAgeSec\":"), uint32_t(millis() - shelly.goodAt) / 1000);
  member(out, PSTR(",\"miniShellyFails\":"), unsigned(c.shellyFails()));
#endif
#endif
#if USP_MINI_POWER
  // SvitloBot reports: what the panel believes about the mains, the last
  // request ("ping", "ping off" or ""), its HTTP code and the last error.
  member(out, PSTR(",\"miniSvitlobot\":"), c.svitlobotEnabled() ? uspmini::mainsName(c.svitlobotMains()) : "off");
  // Minutes in that state; "exact" is false when it began before the panel saw it.
  member(out, PSTR(",\"miniMainsMinutes\":"), c.mainsSince().minutes());
  member(out, PSTR(",\"miniMainsExact\":"), c.mainsSince().exact());
  member(out, PSTR(",\"miniSvitlobotLast\":"), uspmini::svitlobotSendName(c.svitlobotLast()));
  member(out, PSTR(",\"miniSvitlobotHttp\":"), c.svitlobotStatus());
  memberReason(out, PSTR(",\"miniSvitlobotError\":"), c.svitlobotError());
#if USP_MINI_HOME_DIAG
  // Diagnostics, each age only when known: seconds since the last check of
  // the mains source (Shelly or ping), seconds since the service last took
  // a report, and the reports in a row it did not take.
  const uint32_t now = millis();
  const auto& watch = c.mainsWatch();
  if (watch.checked()) member(out, PSTR(",\"miniMainsCheckAgeSec\":"), uint32_t(now - watch.checkAt()) / 1000);
  const auto& sender = c.svitlobotSender();
  if (sender.accepted()) member(out, PSTR(",\"miniSvitlobotAcceptedAgeSec\":"), uint32_t(now - sender.acceptedAt()) / 1000);
  member(out, PSTR(",\"miniSvitlobotFails\":"), unsigned(sender.fails()));
#endif  // USP_MINI_HOME_DIAG
#endif  // USP_MINI_POWER
}

#if USP_MINI_MQTT_WIDGETS
static PGM_P widgetErrorText(uspmini::WidgetError error);

// Why a short message was not taken (MiniNotice.h). The texts stay in
// flash.
static PGM_P noticeErrorText(uspmini::NoticeError error) {
  using uspmini::NoticeError;
  switch (error) {
    case NoticeError::Text: return PSTR("notice: 1 to 96 bytes of text");
    case NoticeError::Sec: return PSTR("sec: whole seconds, 3 to 60");
    case NoticeError::Id: return PSTR("id: up to 16 bytes of text");
    case NoticeError::Priority: return PSTR("priority: low, normal or high");
    case NoticeError::Ttl: return PSTR("ttl: whole seconds, 10 to 3600");
    case NoticeError::Repeat: return PSTR("the same notice within 5 minutes, skipped");
    case NoticeError::Full: return PSTR("too many notices wait already, skipped");
    default: return PSTR("no memory, try again");
  }
}

// Why a command from Home Assistant was refused (MiniMqttCommand.h). The
// texts stay in flash.
static PGM_P commandErrorText(uspmini::MqttCommandError error) {
  using uspmini::MqttCommandError;
  switch (error) {
    case MqttCommandError::Brightness: return PSTR("brightness: whole number, 0 to 100");
    case MqttCommandError::Screen: return PSTR("screen: unknown screen name");
    default: return PSTR("one command: brightness, screen or notice");
  }
}

// Why the last message on a listened topic was not carried out, "" when
// it was (or none came yet). The texts stay in flash.
static PGM_P mqttHeardText(const uspmini::MiniMqtt& m, uspmini::MqttTopicKind kind) {
  using uspmini::MqttHeard;
  using uspmini::WidgetError;
  const uint8_t refusal = m.refusal(kind);
  switch (m.lastHeard(kind)) {
    case MqttHeard::Refused:
      if (refusal == uspmini::kMqttScreenOff) return PSTR("the Home server screen is off");
      if (refusal >= uint8_t(uspmini::MqttCommandError::Unknown))
        return commandErrorText(uspmini::MqttCommandError(refusal));
      if (refusal >= uint8_t(uspmini::NoticeError::Text))
        return noticeErrorText(uspmini::NoticeError(refusal));
      return widgetErrorText(WidgetError(refusal));
    case MqttHeard::TooLarge: return widgetErrorText(WidgetError::TooLarge);
    case MqttHeard::NoMemory: return widgetErrorText(WidgetError::NoMemory);
    case MqttHeard::Retained: return PSTR("old retained message skipped, send a new one");
    default: return PSTR("");
  }
}

// Where the subscription stands, for "mqttListen". The texts stay in flash.
static PGM_P mqttListenText(uspmini::MqttListen listen) {
  using uspmini::MqttListen;
  switch (listen) {
    case MqttListen::Asking: return PSTR("asking");
    case MqttListen::On: return PSTR("on");
    case MqttListen::Refused: return PSTR("refused");
    case MqttListen::Clash: return PSTR("same topic as the Home server screen");
    default: return PSTR("off");
  }
}

// Writes one status member whose text value is kept in flash.
static void memberFlashText(StatusOut& out, PGM_P key, PGM_P value) {
  char text[64];
  strncpy_P(text, value, sizeof(text) - 1);
  text[sizeof(text) - 1] = 0;
  const char* const shown = text;   // not the array: member() takes a const char* here
  member(out, key, shown);
}

// The status keys of one listened topic, in flash.
struct MqttTopicKeys {
  PGM_P listen;   // the subscription: "off", "asking", "on" or "refused"
  PGM_P heard;    // messages that came there since start
  PGM_P age;      // seconds since the last one (-1: none yet)
  PGM_P error;    // why the last one was not carried out ("" when it was)
};

// Writes the status of one listened topic (MiniMqtt.h).
static void statusMqttTopic(StatusOut& out, uspmini::MqttTopicKind kind,
                            const MqttTopicKeys& keys) {
  const auto& m = uspmini::miniMqtt;
  memberFlashText(out, keys.listen, mqttListenText(m.listen(kind)));
  member(out, keys.heard, m.heard(kind));
  member(out, keys.age, m.heardAgeSec(kind));
  memberFlashText(out, keys.error, mqttHeardText(m, kind));
}

// The "Home server" topic ("mqttListen", ...) and the command topic
// ("mqttCommands", ...).
static void statusMqttListen(StatusOut& out) {
  statusMqttTopic(out, uspmini::MqttTopicKind::Screen,
                  {PSTR(",\"mqttListen\":"), PSTR(",\"mqttHeard\":"),
                   PSTR(",\"mqttHeardAgeSec\":"), PSTR(",\"mqttHeardError\":")});
  statusMqttTopic(out, uspmini::MqttTopicKind::Commands,
                  {PSTR(",\"mqttCommands\":"), PSTR(",\"mqttCommandsHeard\":"),
                   PSTR(",\"mqttCommandsAgeSec\":"), PSTR(",\"mqttCommandsError\":")});
}
#endif  // USP_MINI_MQTT_WIDGETS

// MQTT / Home Assistant report (MiniMqtt.h): "off", "waiting",
// "connecting" or "online", the last problem ("" when none), accepted
// connections and messages sent since start, and the seconds since the
// last message (-1: none yet), and the longest a connection attempt took
// in milliseconds. Nothing in a build without MQTT.
__attribute__((noinline)) static void statusMqtt(StatusOut& out) {
#if USP_MINI_MQTT
  const auto& m = uspmini::miniMqtt;
  member(out, PSTR(",\"mqtt\":"), uspmini::mqttLinkName(m.link()));
  char problem[48];
  m.errorText(problem, sizeof(problem));
  const char* const problemText = problem;   // not the array: member() takes a const char* here
  member(out, PSTR(",\"mqttError\":"), problemText);
  member(out, PSTR(",\"mqttConnects\":"), unsigned(m.connects()));
  member(out, PSTR(",\"mqttSent\":"), m.sent());
  member(out, PSTR(",\"mqttAgeSec\":"), m.lastSentAgeSec());
  member(out, PSTR(",\"mqttOpenMaxMs\":"), unsigned(m.openMaxMs()));
#if USP_MINI_MQTT_WIDGETS
  statusMqttListen(out);
  // Messages waiting for their turn, and those dropped without being shown.
  const auto& notices = g_miniMode.notices();
  member(out, PSTR(",\"noticesWaiting\":"), unsigned(notices.waiting()));
  member(out, PSTR(",\"noticesLost\":"), unsigned(notices.lost()));
#endif
#else
  (void)out;
#endif
}

// Crypto prices, bank rates and fuel prices: last error ("" after a good
// answer), age and the details of the last request.
__attribute__((noinline)) static void statusRates(StatusOut& out) {
  const auto& c = uspmini::miniClient;
#if USP_MINI_CRYPTO
  memberReason(out, PSTR(",\"miniCryptoError\":"), c.cryptoError());
  member(out, PSTR(",\"miniCryptoAgeSec\":"), c.cryptoAgeSec());
  const DiagKeys crypto{PSTR(",\"miniCryptoHttp\":"), PSTR(",\"miniCryptoTls\":"), nullptr,
                        PSTR(",\"miniCryptoBytes\":"), nullptr, PSTR(",\"miniCryptoMs\":"),
                        PSTR(",\"miniCryptoHandshakeMs\":")};
  statusDiag(out, crypto, c.cryptoDiag());
#endif
#if USP_MINI_CURRENCY
  memberReason(out, PSTR(",\"miniCurrencyError\":"), c.currencyError());
  member(out, PSTR(",\"miniCurrencyAgeSec\":"), c.currencyAgeSec());
  const DiagKeys currency{PSTR(",\"miniCurrencyHttp\":"), PSTR(",\"miniCurrencyTls\":"), nullptr,
                          PSTR(",\"miniCurrencyBytes\":"), nullptr, PSTR(",\"miniCurrencyMs\":"),
                          PSTR(",\"miniCurrencyHandshakeMs\":")};
  statusDiag(out, currency, c.currencyDiag());
#endif
#if USP_MINI_MONO_IRAM
  member(out, PSTR(",\"miniCurrencyRx\":"), uint32_t(c.currencyDiag().rx));
  member(out, PSTR(",\"miniMonoIramBlock\":"), uspmini::monoiram::lastBlock);
  member(out, PSTR(",\"miniMonoIramUsed\":"), uspmini::monoiram::lastUsed);
  member(out, PSTR(",\"miniCurrencyDramMin\":"), uspmini::monoiram::lastDramMin);
#endif
#if USP_MINI_WORLD_CLOCK
  member(out, PSTR(",\"miniWorldClock\":"), true);   // the page shows its settings
#endif
#if USP_MINI_DIAG_SCREEN
  member(out, PSTR(",\"miniDiagScreen\":"), true);   // the page offers the screen
#endif
#if USP_MINI_WIDGETS
  member(out, PSTR(",\"miniWidgets\":"), true);   // the page shows the screen
#endif
#if USP_MINI_FUEL
  // Fuel prices (MiniFuel.h): "disabled" while the screen is off, "" after
  // a good answer; the time the file was made, how many chains it has and
  // their prices (MiniFuelStatus.h).
  memberReason(out, PSTR(",\"miniFuelError\":"), c.fuelError());
  member(out, PSTR(",\"miniFuelHttp\":"), c.fuelStatus());
#if USP_MINI_FUEL_AVERAGE
  member(out, PSTR(",\"miniFuelAverage\":"), true);   // the page offers the row
  uspmini::writeFuelAverageReceipt(out, c.fuelAverageReceipt(),
                                  int64_t(time(nullptr)), clockSynced());
#endif
  if (const uspmini::FuelPrices* fuel = c.fuel()) {
    member(out, PSTR(",\"miniFuelTime\":"), fuel->at);
    member(out, PSTR(",\"miniFuelChains\":"),
           unsigned(uspmini::fuelChainsKnown(*fuel, uspmini::kFuelChainMask)));
    // The prices themselves, for the generator cost on the settings page.
    uspmini::writeFuelPrices(out, *fuel, int64_t(time(nullptr)));
  }
#endif
#if USP_MINI_SPORTS
  // Sports calendar (MiniSports.h): "disabled" while the screen is off, ""
  // after a good answer; the time the file was made and its race weekends.
  memberReason(out, PSTR(",\"miniSportsError\":"), c.sportsError());
  member(out, PSTR(",\"miniSportsHttp\":"), c.sportsStatus());
#if USP_SPORTS_CUSTOM
  // A device-check build (its own calendar address or wait). The release
  // script looks for this exact text and refuses such an image.
  out.writeFlash(PSTR(",\"miniSportsCustom\":\"USP-SPORTS-CUSTOM-BUILD\""));
  // Requests ended so far and seconds since the last one ended, to see
  // the regular downloads of a device check; no time before the first.
  member(out, PSTR(",\"miniSportsTries\":"), c.sportsTries());
  if (c.sportsTries())
    member(out, PSTR(",\"miniSportsSinceSec\":"), c.sportsSinceMs() / 1000);
  member(out, PSTR(",\"miniSportsTrust\":"), c.sportsTrust());
#endif
  if (const uspmini::SportsSchedule* sports = c.sports()) {
    member(out, PSTR(",\"miniSportsTime\":"), sports->at);
    member(out, PSTR(",\"miniSportsWeekends\":"), unsigned(sports->count));
  }
  // The tables of Formula 1 and the football file (MiniSportsTables.h), in
  // the same way: why the last request failed, its HTTP code, when the
  // file was made.
  using uspmini::SportsFile;
  memberReason(out, PSTR(",\"miniF1TablesError\":"), c.sportsError(SportsFile::F1));
  member(out, PSTR(",\"miniF1TablesHttp\":"), c.sportsStatus(SportsFile::F1));
  if (c.f1Tables()) member(out, PSTR(",\"miniF1TablesTime\":"), c.f1Tables()->at);
  memberReason(out, PSTR(",\"miniFootballError\":"), c.sportsError(SportsFile::Football));
  member(out, PSTR(",\"miniFootballHttp\":"), c.sportsStatus(SportsFile::Football));
  if (c.football()) member(out, PSTR(",\"miniFootballTime\":"), c.football()->at);
#endif
#if USP_MINI_ALERT_MAP
  // Alert map (MiniAlertMap.h): "disabled" while its screen is off, "" after
  // a good list; how old the levels are and how many areas have an alert.
  memberReason(out, PSTR(",\"miniMapError\":"), c.alertMapError());
  member(out, PSTR(",\"miniMapHttp\":"), c.alertMapStatus());
  if (const uspmini::AlertMap* map = c.alertMap()) {
    member(out, PSTR(",\"miniMapAgeSec\":"), c.alertMapAgeMs() / 1000);
    member(out, PSTR(",\"miniMapAlerts\":"), unsigned(map->alerts()));
  }
  // The kinds of targets on the map: the same, "disabled" while they are off.
  memberReason(out, PSTR(",\"miniMapKindsError\":"), c.mapKindsError());
  if (c.mapKinds()) member(out, PSTR(",\"miniMapKindsAgeSec\":"), c.mapKindsAgeMs() / 1000);
#endif
}

// Flash size as the chip reports it and as the image was built for.
__attribute__((noinline)) static void statusFlash(StatusOut& out) {
#if defined(ARDUINO_ARCH_ESP32)
  // The ESP32 core reads the real size from the flash chip itself.
  member(out, PSTR(",\"flashRealBytes\":"), ESP.getFlashChipSize());
#else
  member(out, PSTR(",\"flashRealBytes\":"), ESP.getFlashChipRealSize());
#endif
  member(out, PSTR(",\"flashConfiguredBytes\":"), ESP.getFlashChipSize());
  member(out, PSTR(",\"freeSketchBytes\":"), ESP.getFreeSketchSpace());
}

// Keep one framing decision for the entire response. HTTP/1.0 sends
// bare pieces and closes the connection without a final zero chunk.
struct PortalStream {
  AnswerClient client;
  const bool framed;
  smalltv::ChunkedSink<AnswerClient> sink;
  StatusOut out;

  PortalStream()
      : client(StatusSendTimeoutMs), framed(!server.requestIsHttp10()), sink(client, framed), out(sink) {
    client.readyOrAbandon(HeaderRoom);
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "application/json; charset=utf-8", "");
    server.client().setTimeout(StatusSendTimeoutMs);
  }

  // True when the web server must still write the last chunk (a chunked reply
  // only: an HTTP/1.0 reply just ends when the connection closes).
  bool needsLastChunk() {
    constexpr size_t LastChunkBytes = 5;
    return framed && client.readyOrAbandon(LastChunkBytes);
  }
};

// Drop the piece buffer before the web server builds the terminating chunk.
__attribute__((noinline)) static bool streamStatus() {
  PortalStream stream;
  StatusOut& out = stream.out;
  {
    const String ssid = netSSID(), ip = netIP();
    const String clockText = clockTimeStr();
    char sunText[24] = "";
    smalltv::StatusData d;
    statusDevice(d, ssid, ip, clockText, sunText, sizeof(sunText));
    smalltv::writeStatusHead(out, d);
  }
  if (out.sent()) {
    PlatformCrashRecord cr;
    if (platformCrashRecordGet(cr)) smalltv::writeStatusCrash(out, cr);
  }
  // Stop collecting telemetry after a short write. endReply still closes
  // the failed connection exactly once.
  if (out.sent()) statusTls(out);
#if USP_WIFI_LOG
  if (out.sent()) statusWifiLog(out);
#endif
#if defined(ARDUINO_ARCH_ESP32)
  if (out.sent()) smalltv::writeWifiDrops(out, netDrops(), platformUptimeSec(), millis());
#endif
  if (out.sent()) statusScreen(out);
  if (out.sent()) statusPower(out);
  if (out.sent()) statusAlert(out);
#if USP_MINI_ALERT_RELAY
  if (out.sent()) statusRelay(out);
#endif
  if (out.sent()) statusWeather(out);
#if USP_MINI_AIDA64
  if (out.sent()) statusAida64(out);
#endif
  if (out.sent()) statusHome(out);
  if (out.sent()) statusMqtt(out);
  if (out.sent()) statusRates(out);
  if (out.sent()) statusFlash(out);
  if (out.sent()) statusReadings(out);
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT && USP_MINI_PORTAL_DIAG
  if (out.sent()) statusPortalDiag(out);
#endif
  if (out.sent()) smalltv::writeStatusEnd(out);
  // A piece the client did not take ended the reply and gave the connection up.
  return smalltv::endReply(out, stream.sink) && stream.needsLastChunk();
}

// The server's final chunk needs its own temporary stream. Keep it off
// both handler frames until the payload writer has returned.
__attribute__((noinline)) static void finishJsonStream() {
  server.sendContent("", 0);
}

// GET /api/status
static void handleStatus() {
  if (!requireAuth()) return;
  if (streamStatus()) finishJsonStream();
  // The lows a crash records are not reset here: they cover the time since
  // boot or since the last crash clear, however often the status is read.
}

// The parts of GET /api/view (ViewJson.h). A part the panel has no data for
// is left out.
__attribute__((noinline)) static bool streamView() {
  PortalStream stream;
  StatusOut& out = stream.out;
  const auto& c = uspmini::miniClient;
  const int64_t now = int64_t(time(nullptr));
  // The minute of the day in Kyiv, for the mark on the schedule; -1 while
  // the panel does not know the time.
  member(out, PSTR("{\"minute\":"), uspmini::kyivPowerMinute(now));
#if USP_MINI_ALERT_MAP
  if (const uspmini::AlertMap* map = c.alertMap())
    smalltv::writeViewMap(out, *map, c.alertMapFresh(), c.alertMapAgeMs() / 1000);
#endif
#if USP_MINI_POWER
  // The same days as on the panel's screen: never a schedule of another day.
  if (const uspmini::PowerSnapshot* plan = c.power()) {
    if (uspmini::powerDayKept(*plan, false, now)) {
      const char* const group = S->clock.miniPowerGroup;
      member(out, PSTR(",\"group\":"), group);
      smalltv::writeViewDay(out, PSTR(",\"today\":"), plan->today);
    }
    if (uspmini::powerDayKept(*plan, true, now))
      smalltv::writeViewDay(out, PSTR(",\"tomorrow\":"), plan->tomorrow);
  }
#endif
  if (c.weatherSeen()) {
    char label[uspmini::kCityLabelSize];
    smalltv::writeViewWeather(out, c.weather(), weatherPlace(label), c.weatherFresh());
  }
  out.write('}');
  out.flush();
  return smalltv::endReply(out, stream.sink) && stream.needsLastChunk();
}

// Its own stack frame: gone before the last chunk is written.
__attribute__((noinline)) static bool streamInfo() {
  uint8_t mac[6] = {};
  const bool haveMac = platformReadStationMac(mac);
  char id[uspmini::kHostnameCapacity];
  uspmini::resolveHostname("", FW_HOST_MODEL, haveMac ? mac : nullptr, id);
  PortalStream stream;
  smalltv::writePortalInfo(stream.out, {id, FW_BOARD, FW_VARIANT, FW_VERSION_FULL, buildCommit(),
                                        TFT_WIDTH, TFT_HEIGHT, kMaxNotifyBytes,
                                        USP_MINI_WIDGETS ? uspmini::kWidgetMaxBytes : 0,
                                        USP_MINI_EVENTS ? uspmini::kEventListBytes : 0});
  stream.out.flush();
  return smalltv::endReply(stream.out, stream.sink) && stream.needsLastChunk();
}

// GET /api/info: what this panel is and what it can do (PortalInfo.h).
static void handleInfo() {
  if (!requireAuth()) return;
  if (streamInfo()) finishJsonStream();
}

// GET /api/view: the numbers behind the pictures of the settings page.
static void handleView() {
  if (!requireAuth()) return;
  if (streamView()) finishJsonStream();
}

#if USP_MINI_ALERT_MAP
// GET /api/map: the shapes of the alert map (MiniAlertMapShapes.h) as they are
// in flash. They change only with the firmware, and the page asks with the
// version in the address, so the browser may keep them.
static void handleMapShapes() {
  if (!requireAuth()) return;
  server.sendHeader(F("Cache-Control"), F("private, max-age=604800"));
  const String type(F("application/octet-stream"));
  const uspmini::MapShapes shapes = uspmini::mapShapes();
  sendBytes(200, type.c_str(), reinterpret_cast<PGM_P>(shapes.bytes), shapes.size);
}
#endif

// Fingerprint of everything network-identity related: the WiFi list and the
// hostname. Changing any of it needs a reboot, because the connection and the
// mDNS registration are established once at boot.

// A settings body that could not be parsed. Running out of heap is reported
// as that: on the ESP8266 it is the usual cause, and "bad json" sent people
// looking for a syntax error that was not there.
static void sendParseError(DeserializationError err) {
  // Avoid allocating a temporary String while recovering from a bad request.
  PGM_P message;
  switch (err.code()) {
    case DeserializationError::NoMemory:
      refuse(503, PSTR("not enough memory"));
      return;
    case DeserializationError::EmptyInput:
      message = PSTR("bad json (EmptyInput)");
      break;
    case DeserializationError::IncompleteInput:
      message = PSTR("bad json (IncompleteInput)");
      break;
    case DeserializationError::TooDeep:
      message = PSTR("bad json (TooDeep)");
      break;
    default:
      message = PSTR("bad json (InvalidInput)");
  }
  refuse(400, message);
}

// Refuse the settings: answer 400 with the reason `error` (kept in flash)
// and repaint the screen. Always returns false.
static bool rejectSettings(PGM_P error) {
  refuse(400, error);
  appInvalidate();
  return false;
}

// True when a whole number setting is left out or passes its check.
static bool validNumber(JsonVariantConst value, bool (*allowed)(int)) {
  return value.isUnbound() || (value.is<int>() && allowed(value.as<int>()));
}

static bool validRegionNumber(int id) {
  return id >= 0 && id <= 65535 && uspmini::validRegion(uint16_t(id));
}

// The panel's name in the network and the hotspot password. `restoring` is
// true for a backup: its name is taken as it was saved, even a reserved one.
static bool validMiniNames(const JsonDocument& doc,bool restoring) {
  const auto hostname=doc[USP_KEY("hostname")];
  if(!hostname.isUnbound()){
    const char* h=hostname.as<const char*>();
    if(!h || (h[0] && !uspmini::validHostname(h))){
      refuse(400, PSTR("Invalid hostname"));
      return false;
    }
    // usp-<model>-<hex> is the automatic form: leave the field empty for it.
    if(!restoring&&!uspmini::acceptedHostname(h,S->hostname.c_str()))
      return rejectSettings(PSTR("Hostname reserved for the automatic name; leave it empty"));
  }
  const auto ap=doc[USP_KEY("apPass")];
  if((!ap.isUnbound()&&!settingsValidApPassword(ap))||
     (ap.isUnbound()&&!uspmini::apCredentialUsable(*S)))
    return rejectSettings(PSTR("AP password must be empty or 8-63 bytes"));
  return true;
}

// How the screens look: their order, the forecast, the Power screen
// (0 bands, 1 list, 2 hour grid, 3 Shelly, 4 SvitloBot host) and the place
// of the compact seconds (0 as before, 1 upper right, 2 lower right).
static bool validMiniLooks(JsonObjectConst clock) {
  uspmini::ScreenList list;
  if(!clock[USP_KEY("miniScreenList")].isUnbound()&&
     !uspmini::readScreenList(clock[USP_KEY("miniScreenList")].as<const char*>(),list))
    return rejectSettings(PSTR("Invalid screen list"));
  uspmini::ScreenOrder order=S->clock.miniScreenOrder;
  if(!clock[USP_KEY("miniScreenOrder")].isUnbound()&&
     !uspmini::readScreenOrder(clock[USP_KEY("miniScreenOrder")],order))
    return rejectSettings(PSTR("Invalid screen order"));
#if USP_MINI_SMART_ROTATION
  uspmini::ScreenPlan plan;
  if(!clock[USP_KEY("miniRotation")].isUnbound()&&
     !uspmini::readScreenPlan(clock[USP_KEY("miniRotation")],plan))
    return rejectSettings(PSTR("Invalid screen rotation"));
#endif
#if USP_MINI_OWN_SCREENS
  if(!clock[USP_KEY("miniOwn")].isUnbound()&&!uspmini::validOwnScreens(clock[USP_KEY("miniOwn")]))
    return rejectSettings(PSTR("Invalid own screens"));
#endif
  if(!validNumber(clock[USP_KEY("miniForecastDays")],uspmini::validForecastDays))
    return rejectSettings(PSTR("Invalid forecast days"));
  if(!validNumber(clock[USP_KEY("miniWeatherLines")],uspmini::validWeatherLines))
    return rejectSettings(PSTR("Invalid weather lines"));
  if(!validNumber(clock[USP_KEY("miniPowerLayout")],uspmini::acceptedPowerLayout))
    return rejectSettings(PSTR("Invalid power layout"));
#if USP_MINI_THEMES
  if(!validNumber(clock[USP_KEY("miniTheme")],uspmini::validTheme))
    return rejectSettings(PSTR("Invalid theme"));
#endif
  if(!validNumber(clock[USP_KEY("miniSecondsPosition")],uspmini::validSecondsPosition))
    return rejectSettings(PSTR("Invalid seconds position"));
  if(!validNumber(clock[USP_KEY("miniClockFace")],uspmini::validClockFace))
    return rejectSettings(PSTR("Invalid clock look"));
#if USP_MINI_SAVING
  if(!validNumber(clock[USP_KEY("miniSaveBattery")],uspmini::validSavingCharge)||
     !validNumber(clock[USP_KEY("miniSaveLevel")],uspmini::validSavingLevel))
    return rejectSettings(PSTR("Invalid energy saving"));
#endif
  return true;
}

// Checks a currency choice sent by the web page (review CUR-01, rules in
// uspmini::currencySaveAllowed). A request without one, such as a save of
// other settings, is not checked, so a panel restored with only PLN and
// PrivatBank can still save everything else. Values missing from the
// request are the saved ones. A build without the currency screen shows no
// rates, so it takes every choice: its page sends the saved one back
// together with the coins.
static bool currencyGiven(JsonObjectConst clock,bool restoring) {
  const ClockSettings& stored=S->clock;
  const auto currency=clock[USP_KEY("miniCurrency")];
  if(!USP_MINI_CURRENCY||currency.isUnbound())return true;
  uspmini::ScreenList named;
  const uspmini::ScreenMask screens=
      uspmini::readScreenList(clock[USP_KEY("miniScreenList")].as<const char*>(),named)?named.on:
      clock[USP_KEY("miniScreens")]|stored.miniScreens;
  const auto source=uspmini::CurrencySource(currency[USP_KEY("source")]|int(stored.miniCurrencySource));
  const uint8_t list=uint8_t(currency[USP_KEY("list")]|int(stored.miniCurrencyList));
  return uspmini::currencySaveAllowed(restoring,screens&uspmini::kCurrencyPageMask,source,list);
}

// Where the data comes from: outage group, currency (source 0..2 and a
// list of 1..7, MiniCurrency.h), fuel chains (one to four, MiniFuel.h),
// alert region and weather place.
static bool validMiniSources(JsonObjectConst clock,bool restoring) {
  if(!clock[USP_KEY("miniPower")].isUnbound()&&!ClockSettings::validPowerLocation(clock[USP_KEY("miniPower")].as<JsonObjectConst>()))
    return rejectSettings(PSTR("Invalid power operator/group"));
  if(!clock[USP_KEY("miniCurrency")].isUnbound()&&!ClockSettings::validCurrency(clock[USP_KEY("miniCurrency")]))
    return rejectSettings(PSTR("Invalid currency settings"));
  if(!currencyGiven(clock,restoring))
    return rejectSettings(PSTR("The source has none of the chosen currencies"));
  if(!validNumber(clock[USP_KEY("miniFuel")],[](int list){return uspmini::validFuelList(list);}))
    return rejectSettings(PSTR("Invalid fuel chains"));
  if(!validNumber(clock[USP_KEY("miniAlertRegion")],validRegionNumber))
    return rejectSettings(PSTR("Invalid alert region"));
  if(!clock[USP_KEY("weatherLocation")].isUnbound()&&
     !ClockSettings::validWeatherLocation(clock[USP_KEY("weatherLocation")].as<JsonObjectConst>()))
    return rejectSettings(PSTR("Invalid weather location"));
  if(!validNumber(clock[USP_KEY("miniWeatherLayout")],[](int mode){return mode>=0&&mode<=2;}))
    return rejectSettings(PSTR("Invalid weather layout"));
  if(!clock[USP_KEY("weather2Location")].isUnbound()&&
     !ClockSettings::validWeather2Location(clock[USP_KEY("weather2Location")]))
    return rejectSettings(PSTR("Invalid second weather location"));
  return true;
}

// Settings that come as one object each: second clock, world clocks,
// district, Shelly and SvitloBot. The reader takes such an object whole or not at all, so a wrong
// one is refused here; otherwise it would be left out without a word and the
// page would still say "saved".
static bool validMiniObjects(JsonObjectConst clock) {
  const ClockSettings& stored=S->clock;
  if(!clock[USP_KEY("clock2")].isUnbound()&&!stored.validClock2(clock[USP_KEY("clock2")].as<JsonObjectConst>()))
    return rejectSettings(PSTR("Invalid second clock"));
#if USP_MINI_WORLD_CLOCK
  if(!clock[USP_KEY("worldClocks")].isUnbound()&&!stored.validWorldClocks(clock[USP_KEY("worldClocks")]))
    return rejectSettings(PSTR("Invalid world clocks"));
#endif
  if(!clock[USP_KEY("miniDistrict")].isUnbound()&&
     !stored.validDistrict(clock[USP_KEY("miniDistrict")].as<JsonObjectConst>()))
    return rejectSettings(PSTR("Invalid district"));
  if(!clock[USP_KEY("miniMap")].isUnbound()&&
     !ClockSettings::validMap(clock[USP_KEY("miniMap")].as<JsonObjectConst>()))
    return rejectSettings(PSTR("Invalid alert map settings"));
  if(!clock[USP_KEY("miniShelly")].isUnbound()&&
     !ClockSettings::validShelly(clock[USP_KEY("miniShelly")].as<JsonObjectConst>()))
    return rejectSettings(PSTR("Invalid Shelly settings"));
#if USP_MINI_POWER
  if(!clock[USP_KEY("miniSvitlobot")].isUnbound()&&
     !ClockSettings::validSvitlobot(clock[USP_KEY("miniSvitlobot")].as<JsonObjectConst>()))
    return rejectSettings(PSTR("Invalid SvitloBot settings"));
#endif  // USP_MINI_POWER
  return true;
}

// The MQTT settings come as one object; a wrong one is refused here, so
// the page never says "saved" for settings that were left out. A build
// without MQTT has no page for these settings and does not store them: a
// save that brings them is refused. A restored backup may bring them (it
// can come from a build with MQTT); they are then left out.
static bool validMqtt(const JsonDocument& doc,bool restoring) {
  if(doc[USP_KEY("mqtt")].isUnbound())return true;
#if USP_MINI_MQTT
  (void)restoring;
  if(MqttSettings::valid(doc[USP_KEY("mqtt")].as<JsonObjectConst>()))return true;
#else
  if(restoring)return true;
#endif
  return rejectSettings(PSTR("Invalid MQTT settings"));
}

// Checks the settings sent by the web page before anything is changed.
// On the first wrong value it answers 400 with the reason and returns false.
static bool validMiniPlace(const JsonDocument& doc,bool restoring=false) {
#if USP_MINI_AIDA64
  auto endpoint = S->aida64;
  if (!endpoint.apply(doc[USP_KEY("aida64")]))
    return rejectSettings(PSTR("Invalid AIDA64 settings"));
#endif
#if USP_MINI_ALERT_RELAY
  if (!S->alertRelay.check(doc[USP_KEY("alertRelay")]))
    return rejectSettings(PSTR("Invalid alert server settings"));
#endif
  if(!validMiniNames(doc,restoring))return false;
  const auto clock = doc[USP_KEY("clock")].as<JsonObjectConst>();
  return validMiniLooks(clock)&&validMiniSources(clock,restoring)&&
         validMiniObjects(clock)&&validMqtt(doc,restoring);
}

// Largest settings text the panel takes, in bytes. The page and a full
// copy of the settings send a few kilobytes (four Wi-Fi networks and all
// texts at their longest add about 1.5 KB to that), so this leaves room.
// Reading a much longer text into a JSON document could use up the memory.
constexpr size_t kMaxSettingsBytes = 8192;

// Reads the JSON text of a settings request into `doc`. Answers 400 when
// there is no text, 503 when the text was lost for lack of memory, 413 when
// it is longer than kMaxSettingsBytes, or the reading error, and returns
// false then. Once read, the body text is freed (BodyRelease.h).
static bool readSettingsBody(JsonDocument& doc) {
  // Frees the body on every way out of here: the document holds its own
  // copy of every text, and the save and the next alert check need that
  // memory (BodyRelease.h, #131).
  bodyrelease::ReleaseOnExit<PortalServer> release(server);
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  const String* plain = server.plainBody();
  if (!plain) { refuse(400, PSTR("no body")); return false; }
  const String& body = *plain;
#else
  const String key("plain");
  if (!server.hasArg(key)) { refuse(400, PSTR("no body")); return false; }
  const String& body = server.arg(key);
#endif
  // The core adds "plain" only for a request with a body, so an empty one
  // means its copy found no free memory (seen on an Ultra with 8 KB).
  if (!body.length()) {
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT && USP_MINI_PORTAL_DIAG
    recordPortalMemory(PortalMemReason::EmptyPlain, g_portalBodyBytes);
#endif
    sendParseError(DeserializationError::NoMemory);
    return false;
  }
  if (body.length() > kMaxSettingsBytes) {
    release.now();
    refuse(413, PSTR("settings too large"));
    return false;
  }
  if (DeserializationError err = readJson(doc, body.c_str(), body.length())) {
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT && USP_MINI_PORTAL_DIAG
    if (err == DeserializationError::NoMemory)
      recordPortalMemory(PortalMemReason::JsonNoMemory, g_portalBodyBytes);
#endif
    doc.clear();
    release.now();
    sendParseError(err);
    return false;
  }
  return true;
}

// A failed rollback allocation skips the apply callback. Free the request
// before sending the error even when that callback never ran.
static inline __attribute__((always_inline)) void sendSettingsFailure(JsonDocument& doc) {
  doc.clear();
  refuse(500, PSTR("could not save settings"));
}

static inline __attribute__((always_inline)) void rebootAfterSave(RestartWhy why) {
  scheduleReboot(800, why);
  server.send_P(200,"application/json",PSTR(R"({"ok":true,"reboot":true})"));
}

static void handlePostConfig() {
  if (!requireAuth()) return;
  JsonDocument doc;
  if (!readSettingsBody(doc) || !validMiniPlace(doc)) return;

  bool wifiChanged=false;
  // Read now: the request is freed before the settings are saved.
  const bool connectAsked=doc.as<JsonObjectConst>()[USP_KEY("connect")]|false;

  // The request is freed once applied, before saveSettings() builds its own
  // document: the two together do not fit on the ESP8266.
  if (!uspmini::checkedSettingsTransaction(*S,
        [&](Settings& settings) {
          settingsApplyJson(settings,doc.as<JsonObjectConst>());
          doc.clear();
          return true;  // checkedSettingsTransaction checks settingsUsable next.
        },
        [](const Settings& settings) { return saveSettings(settings); },
        [&](const Settings& before,const Settings& after) {
          wifiChanged=before.apBlocked!=after.apBlocked||!uspmini::sameNetworkIdentity(before,after);
        })) {
    sendSettingsFailure(doc);
    return;
  }

  // Live apply only on a normal Mini boot; safe mode preserves web recovery.
  const bool liveApplied=appApplyMiniSettings();

  // Fixed response: no second JSON document or response allocation.
  if(uspmini::saveNeedsRestart(wifiChanged,connectAsked,netMode()==NET_AP,S->wifiCount)){
    rebootAfterSave(RestartWhy::Settings);
  }else if(!liveApplied){
    server.send_P(200,"application/json",PSTR(R"({"ok":true,"reboot":false,"deferred":true})"));
  }else server.send_P(200,"application/json",PSTR(R"({"ok":true,"reboot":false})"));
}

// Keep the chunk buffer off the stack during Wi-Fi scan and JSON construction.
__attribute__((noinline)) static bool sendScan(const JsonDocument& doc) {
  PortalStream stream;
  return smalltv::sendDocument(doc, stream.out, stream.sink) && stream.needsLastChunk();
}

__attribute__((noinline)) static bool collectScan(JsonDocument& doc) {
#if defined(ARDUINO_ARCH_ESP32)
  WiFi.setScanTimeout(uspmini::kNetworkSearchMs);
#endif
  return uspmini::findNetworks(WiFi, doc, platformScanIsOpen);
}

// The Wi-Fi temporaries and the chunk writer use separate stack frames.
static void handleScan() {
  if (!requireAuth()) return;
  JsonDocument doc;
  if (!collectScan(doc)) {
    refuse(503, PSTR("the search failed, try again"), PSTR("time"));
    return;
  }
  if (doc.overflowed()) {
    doc.clear();
    sendJsonMemoryError();
    return;
  }
  doc.shrinkToFit();
  const bool finish = sendScan(doc);
  doc.clear();
  if (finish) finishJsonStream();
}

static void handleReboot() {
  if (!requireAuth()) return;
  sendOk();
  scheduleReboot(400, RestartWhy::Button);
}

// Seconds from the "sec" argument, kept between 3 and 60 (10 without it).
static uint8_t requestSeconds() {
  const String key(F("sec"));
  const long sec = server.hasArg(key) ? server.arg(key).toInt() : 10;
  return uint8_t(sec < 3 ? 3 : sec > 60 ? 60 : sec);
}

#if USP_MINI_TIMER
// Start or stop the timer as the request in hand says (handleScreen()).
static void startTimer() {
  uspmini::TimerPlan plan;
  if (!uspmini::readTimerPlan(server.arg(F("timer")).c_str(), server.arg(F("rest")).c_str(),
                              server.arg(F("rounds")).c_str(), plan)) {
    refuse(400, PSTR("timer: 0 to 180, rest: 1 to 60, rounds: 1 to 8"));
    return;
  }
  g_miniMode.startTimer(plan);
  sendOk();
}
#endif

// POST /api/screen: show something on the panel now.
//   page=time|world|weather|weather2|power|voltage|currency|crypto|svitlobot|
//        fuel|sports|diag|widgets|map|own1|own2
//        that screen, when it is switched on, for one full turn;
//   test=alert   the alert screen marked "TEST" for `sec` seconds (3..60);
//   timer=<minutes>   the timer (docs/TIMER.md), 0 stops it. With
//        rounds=<1..8> and rest=<minutes> it counts rounds of work.
// A real alert always wins over all of them.
static void handleScreen() {
  if (!requireAuth()) return;
#if USP_MINI_TIMER
  if (server.hasArg(F("timer"))) {
    startTimer();
    return;
  }
#endif
  if (server.arg(F("test")) == F("alert")) {
    g_miniMode.showTestAlert(requestSeconds());
  } else {
    uspmini::Page page;
    if (!uspmini::pageByName(server.arg(F("page")).c_str(), page)) {
      refuse(400, PSTR("unknown page"));
      return;
    }
    g_miniMode.showPage(page);
  }
  sendOk();
}

// True when `text` can be shown as a message: 1..96 bytes, no control
// characters (a line break would not be drawn).
static bool validNotice(const String& text) {
  const size_t size = text.length();
  if (!size || size >= MiniMode::kNoticeSize) return false;
  const char* bytes = text.c_str();
  for (size_t i = 0; i < size; ++i)
    if (uint8_t(bytes[i]) < 32 || bytes[i] == 127) return false;
  return true;
}

#if USP_MINI_MQTT_WIDGETS
// True when the message of /api/notify has to wait for its turn.
static bool noticeForQueue() {
  return server.hasArg(F("priority")) || server.hasArg(F("ttl")) || server.hasArg(F("id"));
}

// Read the form of /api/notify (readNoticeForm()). The ESP32 server gives
// copies of the fields, so they are kept here until the form is read.
static uspmini::NoticeError readNotifyForm(uspmini::Notice& notice) {
  const String& text = server.arg(F("text"));
  const String& id = server.arg(F("id"));
  const String& priority = server.arg(F("priority"));
  const String& ttl = server.arg(F("ttl"));
  const uspmini::NoticeForm form{
      text.c_str(), server.hasArg(F("id")) ? id.c_str() : nullptr,
      server.hasArg(F("priority")) ? priority.c_str() : nullptr,
      server.hasArg(F("ttl")) ? ttl.c_str() : nullptr, requestSeconds()};
  return uspmini::readNoticeForm(form, notice);
}

// Put the message of /api/notify in the waiting line (MiniNoticeQueue.h).
// Answers 409 for a repeat or a full line, 503 without free memory.
static void queueNotify() {
  using uspmini::NoticeError;
  uspmini::Notice notice;
  NoticeError error = readNotifyForm(notice);
  if (error == NoticeError::None) error = g_miniMode.queueNotice(notice);
  if (error == NoticeError::None) {
    sendOk();
    return;
  }
  const int status = error == NoticeError::NoMemory ? 503 :
                     error == NoticeError::Repeat || error == NoticeError::Full ? 409 : 400;
  refuse(status, noticeErrorText(error),
         error == NoticeError::Repeat ? PSTR("repeat") :
         error == NoticeError::Full ? PSTR("full") : nullptr);
}
#endif

// POST /api/notify: text=<message> (up to 96 bytes, about 48 Cyrillic letters), sec=<3..60>.
// Shows the message on the whole screen, for example from Home Assistant.
// An alert, and the test alert, remove it at once. With priority=, ttl= or
// id= the message waits for its turn instead (queueNotify()).
static void handleNotify() {
  if (!requireAuth()) return;
  const String& text = server.arg(F("text"));
  if (!validNotice(text)) {
    refuse(400, PSTR("text: 1 to 96 bytes, no line breaks"));
    return;
  }
#if USP_MINI_MQTT_WIDGETS
  if (noticeForQueue()) {
    queueNotify();
    return;
  }
#endif
  g_miniMode.showNotice(text.c_str(), requestSeconds());
  sendOk();
}

#if USP_MINI_WIDGETS
// Reason of a refused /api/widgets text, kept in flash (docs/LOCAL_API.md).
static PGM_P widgetErrorText(uspmini::WidgetError error) {
  using uspmini::WidgetError;
  switch (error) {
    case WidgetError::TooLarge: return PSTR("text longer than 512 bytes");
    case WidgetError::Schema: return PSTR("schema: only 1 is known");
    case WidgetError::Title: return PSTR("title: 1 to 32 bytes of text");
    case WidgetError::Ttl: return PSTR("ttl: whole seconds, 10 to 3600");
    case WidgetError::Items: return PSTR("items: a list of 1 to 4 values");
    case WidgetError::Name: return PSTR("name: 1 to 24 bytes of text");
    case WidgetError::Value: return PSTR("v: a number, 1 to 16 bytes of text, or null");
    case WidgetError::Unit: return PSTR("u: up to 12 bytes of text");
    case WidgetError::NoMemory: return PSTR("no memory, try again");
    case WidgetError::Paused: return PSTR("paused: alert checks need the memory");
    case WidgetError::Keep: return PSTR("keep: whole seconds, 0 to 3600");
    case WidgetError::Sec: return PSTR("sec: whole seconds, 5 to 300");
    case WidgetError::Status: return PSTR("status: up to 32 bytes of text");
    case WidgetError::Digits: return PSTR("d: 0, 1 or 2");
    case WidgetError::Limits: return PSTR("lo, hi: numbers, lo not above hi");
    case WidgetError::Tone: return PSTR("st: ok, warn or bad");
    default: return PSTR("not a JSON object");
  }
}

// POST /api/widgets: a JSON text with a title and up to four values for
// the "Home server" screen (MiniWidget.h, docs/LOCAL_API.md). Answers 409
// while that screen is switched off: the panel then keeps no memory for it.
// A request longer than kWidgetMaxBytes is refused before its text is read
// (maxBody in kRoutes, receive limits below); put() checks the length again.
static void handleWidgetsPost() {
  if (!requireAuth()) return;
  bodyrelease::ReleaseOnExit<PortalServer> release(server);
  if (!S->clock.wantsHomeValues()) {
    refuse(409, PSTR("the Home server screen is off"));
    return;
  }
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  const String* plain = server.plainBody();
  if (!plain) {
    refuse(400, PSTR("no body"));
    return;
  }
  const String& body = *plain;
#else
  const String& body = server.arg("plain");
#endif
  const auto error = g_miniMode.widgets().put(body.c_str(), body.length(), millis());
  // put() owns its snapshot, not any pointer into the input. Release it
  // before sending a reply that may take time on a slow connection.
  server.releaseBody();
  if (error == uspmini::WidgetError::None) {
    sendOk();
    return;
  }
  refuse(error == uspmini::WidgetError::TooLarge ? 413 :
         error == uspmini::WidgetError::NoMemory ||
         error == uspmini::WidgetError::Paused ? 503 : 400, widgetErrorText(error));
}

// The colour of one value in the answer of GET /api/widgets ("st"), as it
// was sent or worked out from "lo" and "hi". Left out for the usual colour.
static void widgetToneJson(JsonObject item, uspmini::WidgetTone tone) {
  using uspmini::WidgetTone;
  if (tone == WidgetTone::Ok) item[USP_KEY("st")] = USP_KEY("ok");
  else if (tone == WidgetTone::Warn) item[USP_KEY("st")] = USP_KEY("warn");
  else if (tone == WidgetTone::Bad) item[USP_KEY("st")] = USP_KEY("bad");
}

// The values of GET /api/widgets, as the screen shows them.
static void widgetItemsJson(const uspmini::WidgetSnapshot& w, JsonArray items) {
  for (int i = 0; i < w.count; ++i) {
    JsonObject item = items.add<JsonObject>();
    item[USP_KEY("name")] = w.items[i].name;
    if (w.items[i].value[0]) item[USP_KEY("v")] = w.items[i].value;
    else item[USP_KEY("v")] = nullptr;   // not known
    item[USP_KEY("u")] = w.items[i].unit;
    widgetToneJson(item, w.items[i].tone);
  }
}

// GET /api/widgets: the values on the screen, as it shows them.
// {"fresh":false} while there are none: before the first values and after
// their ttl (and "keep", when sent) ran out: old values are dropped. Old
// values still shown because of "keep" come with "fresh":false, "old":true.
static void handleWidgetsGet() {
  if (!requireAuth()) return;
  const uint32_t now = millis();
  uspmini::WidgetStore& store = g_miniMode.widgets();
  // A switched off screen keeps no values, also before the display notices.
  if (!S->clock.wantsHomeValues()) store.clear();
  JsonDocument doc;
  const uspmini::WidgetSnapshot* w = store.shown(now);
  const bool old = store.stale(now);
  doc[USP_KEY("fresh")] = w != nullptr && !old;
  if (w) {
    if (old) doc[USP_KEY("old")] = true;
    doc[USP_KEY("ageSec")] = store.ageSec(now);
    doc[USP_KEY("ttl")] = w->ttl;
    doc[USP_KEY("title")] = w->title;
    widgetItemsJson(*w, doc[USP_KEY("items")].to<JsonArray>());
  }
  sendJson(doc);
}
#endif  // USP_MINI_WIDGETS

#if USP_MINI_EVENTS
// The text of a request; "" when it has none.
static String requestText() {
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  const String* plain = server.plainBody();
  return plain ? *plain : String();
#else
  return server.arg("plain");
#endif
}

// POST /api/events: the list of events of a home server (MiniEvents.h,
// docs/EVENTS.md). It replaces the last one whole; an empty line drops it.
// A list with any mistake is refused and the last one stays.
static void handleEventsPost() {
  if (!requireAuth()) return;
  bodyrelease::ReleaseOnExit<PortalServer> release(server);
  const String body = requestText();
  server.releaseBody();   // the copy above is enough
  if (!body.length()) {
    refuse(400, PSTR("no body"));
    return;
  }
  const bool drop = body == F("\n");
  if (!drop && !uspmini::validEventList(body.c_str())) {
    refuse(400, PSTR("up to 8 lines: 2027-01-05 18:30 n 30 Text"));
    return;
  }
  if (drop) g_miniMode.dropHomeEvents();
  if (drop || g_miniMode.setHomeEvents(body)) sendOk();
  else refuse(503, PSTR("no memory"));
}
#endif  // USP_MINI_EVENTS

#if USP_MINI_MEDS || USP_MINI_HISTORY
// Send one part of a list that the page reads in parts. An empty answer
// tells the page that there is no more. The type is kept in flash.
static void sendPart(const __FlashStringHelper* typeName, const char* part, size_t size) {
  server.sendHeader("Cache-Control", "no-store");
  const String type(typeName);
  if (size) sendBytes(200, type.c_str(), part, size);
  else server.send(200, type.c_str(), "");
}
#endif

#if USP_MINI_MEDS
// The largest answer of GET /api/meds. The page asks again for the next
// part, so an alert check can run between two of them.
constexpr size_t kMedsPart = 1024;

// The doses of the page's list from number `from` on, one in a line
// (doseLine() in MiniMeds.h), as many whole lines as fit. Returns their bytes.
static size_t doseLines(const uspmini::DoseNotes& notes, long from, char* out) {
  uspmini::DoseWalk walk(S->clock.miniMeds.c_str(), notes, time(nullptr));
  uspmini::Dose dose;
  size_t used = 0;
  for (long i = 0; walk.next(dose); ++i) {
    if (i < from) continue;
    const int size = uspmini::doseLine(dose, walk.medicine(), out + used, kMedsPart - used);
    if (size <= 0 || used + size_t(size) >= kMedsPart) break;
    used += size_t(size);
  }
  return used;
}

// GET /api/meds?from=N: the doses of today and of the last 24 hours with
// their states. With file=old|new: the file of the answers from byte N on.
// An empty answer: there is no more. Only for the owner: no other address,
// report or log names a medicine.
static void handleMedsGet() {
  if (!requireAuth()) return;
  const bool file = server.hasArg(F("file"));
  const uspmini::DoseNotes* notes = file ? nullptr : g_miniMode.doseNotes(S->clock);
  if (!file && !notes && S->clock.miniMeds.length()) {
    refuse(503, PSTR("The time is not known yet"), PSTR("time"));
    return;
  }
  std::unique_ptr<char[]> part(new (std::nothrow) char[kMedsPart]);
  if (!part) {
    sendJsonMemoryError();
    return;
  }
  const long from = server.arg(F("from")).toInt();
  size_t size = 0;
  if (from >= 0 && file)
    size = uspmini::readMedFile(LittleFS, server.arg(F("file")) == F("old"), size_t(from),
                                reinterpret_cast<uint8_t*>(part.get()), kMedsPart);
  else if (from >= 0 && notes) size = doseLines(*notes, from, part.get());
  sendPart(F("text/plain; charset=utf-8"), part.get(), size);
}

// POST /api/meds: do=T|S|L (taken, skipped, remind later: DoseState) with the
// time and the medicine of a dose as GET gives them ("at", "name"), or do=clear:
// delete the files of the answers.
static void handleMedsPost() {
  if (!requireAuth()) return;
  const String& wish = server.arg(F("do"));
  const char state = wish.length() == 1 ? wish[0] : 0;
  int code = 400;
  if (wish == F("clear")) code = g_miniMode.clearDoses() ? 200 : 503;
  else if (state == 'T' || state == 'S' || state == 'L')
    code = g_miniMode.answerDose(S->clock, uint32_t(strtoul(server.arg(F("at")).c_str(), nullptr, 10)),
                                 server.arg(F("name")), uspmini::DoseState(state));
  if (code == 200) sendOk();
  else refuse(code, PSTR("Not saved"), code == 503 ? PSTR("save") : PSTR("invalid"));
}
#endif  // USP_MINI_MEDS

#if USP_MINI_HISTORY
// The largest answer of /api/history. The page asks again for the next
// part, so an alert check can run between two of them.
constexpr size_t kHistoryPart = 2048;

// GET /api/history?file=old|new&from=N: records of the history of events
// from number N on, as they are in the file (EventRecord, MiniEventLog.h).
// An empty answer: there are no more.
static void handleHistoryGet() {
  if (!requireAuth()) return;
  std::unique_ptr<char[]> part(new (std::nothrow) char[kHistoryPart]);
  if (!part) {
    sendJsonMemoryError();
    return;
  }
  const bool old = server.arg(F("file")) == F("old");
  const long from = server.arg(F("from")).toInt();
  const size_t size = from < 0 ? 0 : uspmini::miniHistory.read(
      old, uint32_t(from), reinterpret_cast<uint8_t*>(part.get()), kHistoryPart);
  sendPart(F("application/octet-stream"), part.get(), size);
}

// POST /api/history/clear: delete the history. It goes on from now when it
// is switched on.
static void handleHistoryClear() {
  if (!requireAuth()) return;
  if (uspmini::miniHistory.clear()) sendOk();
  else refuse(500, PSTR("History not deleted"));
}
#endif  // USP_MINI_HISTORY

// POST /api/news/seen: the owner has read the card "What is new" (MiniNews.h).
static void handleNewsSeen() {
  if (!requireAuth()) return;
  if (g_miniMode.closeNews()) sendOk();
  else refuse(503, PSTR("Not saved"), PSTR("save"));
}

static void handleCrashClear() {
  if (!requireAuth()) return;
  platformCrashRecordClear();
  platformCrashLowsReset();   // a new record starts with new lows
  sendOk();
}

static void handleFactory() {
  if (!requireAuth()) return;
  // First, and only with success: a new owner must not see the old history.
  bool cleared = true;
#if USP_MINI_HISTORY
  cleared = uspmini::miniHistory.clear();
#endif
#if USP_MINI_MEDS
  cleared = g_miniMode.clearDoses() && cleared;
#endif
  if (!cleared) {
    refuse(503, PSTR("History not deleted; settings unchanged"), PSTR("save"));
    return;
  }
#if USP_MINI_DIAG_REPORTS
  // Also only with success: a new owner gets a new number.
  if (!uspmini::miniDiag.clear()) {
    refuse(503, PSTR("Reports not deleted; settings unchanged"), PSTR("save"));
    return;
  }
#endif
  const bool saved=factoryReset(*S);
  if(!saved){
    refuse(503, PSTR("Reset not saved; settings unchanged"), PSTR("save"));
    return;
  }
  // Block any further request before sending success with cleared auth.
  scheduleReboot(400, RestartWhy::Factory);
  sendOk();
}

// Settings backup as a file. The usual copy has no secrets: no Wi-Fi, hotspot
// or page password and no SvitloBot key (restored on the same panel, it keeps
// the stored ones). "?secrets=1" sends the stored config.json as it is, with
// all of them in plain text; the page asks the owner first. It is refused
// while no page password is set: anyone in the network could take it then
// (issue 383). Neither copy may be kept by the browser or a proxy.
static void handleExport() {
  if (!requireAuth()) return;
  const bool secrets = server.arg("secrets") == "1";
  if (secrets && !S->auth.pass.length()) {
    refuse(403, PSTR("Set a page password first (System tab)"));
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader(F("Content-Disposition"), F("attachment; filename=smalltv-config.json"));
  if (!secrets) {
    JsonDocument doc;
    settingsToJson(*S, doc.to<JsonObject>(), /*includeSecrets=*/false);
    sendJson(doc);
    return;
  }
  File f = LittleFS.open("/config.json", "r");
  if (!f) { refuse(404, PSTR("no config saved yet")); return; }
  server.streamFile(f, "application/json");
  f.close();
}

// Restore a backup: apply everything, persist, reboot (WiFi/hostname may change).
static void handleImport() {
  if (!requireAuth()) return;
  JsonDocument doc;
  if (!readSettingsBody(doc) || !validMiniPlace(doc,true)) return;
  if (!uspmini::checkedSettingsTransaction(*S,
        [&](Settings& settings) {
          settingsApplyJson(settings,doc.as<JsonObjectConst>());
          doc.clear();
          return true;  // checkedSettingsTransaction checks settingsUsable next.
        },
        [](const Settings& settings) { return saveSettings(settings); },
        [](const Settings&,const Settings&){})) {
    sendSettingsFailure(doc);
    return;
  }
  rebootAfterSave(RestartWhy::Backup);
}

// Ordinary Web OTA, protected by the web password.
// ---- OTA ------------------------------------------------------------------
// The core's updater asks for one buffer in one piece and gives up if the
// heap has none (UpdateBuffer.h). A refused start is remembered here, so the
// final handler can say why instead of "OK" or a generic failure.
static bool g_updateRefused = false;
static uint32_t g_refusedFree = 0;
static uint32_t g_refusedBlock = 0;

// The firmware upload's guard and login, decided once at UPLOAD_FILE_START
// (see UploadLatch.h) and used by every chunk and by the final handler.
static UploadLatch g_updateLatch;
// Set when the request carried a firmware file, so that a POST without one is
// answered 400 instead of "OK" and a reboot.
static bool g_updateHadFile = false;

static targetid::Reader g_target;
static Sha256Stream g_uploadSha;
static bool g_started = false, g_complete = false, g_rejected = false;
static size_t g_room = 0, g_received = 0;
#if defined(ARDUINO_ARCH_ESP8266)
static imagecheck::Checker g_image;
#else
static targetid::EspFrame g_frame;
#endif

static void cancelUpload() {
  if (g_started && Update.isRunning()) {
#if defined(ARDUINO_ARCH_ESP8266)
    // Leave at least one byte unwritten so end(false) must cancel.
    Update.end(false);
#else
    Update.abort();
#endif
  }
  g_started = g_complete = false;
  g_rejected = true;
}

static bool beginImage() {
  g_received = 0;
  g_target.reset();
#if defined(ARDUINO_ARCH_ESP8266)
  const size_t freeSpace = ESP.getFreeSketchSpace();
  if (freeSpace <= 8192 || ESP.getFlashChipRealSize() != 4194304) return false;
  size_t limit = (freeSpace - 4096) & ~size_t(4095);
  g_room = limit > 1044464 ? 1044464 : limit - 1;
  g_image.begin(g_room);
  if (!Update.begin(limit)) return false;
#else
#if defined(USP_BOARD_PRO)
  constexpr uspmini::AppBoardPolicy policy{FW_BOARD, 0, 0x800000, 0x220000};
#elif defined(USP_BOARD_NMTV)
  constexpr uspmini::AppBoardPolicy policy{FW_BOARD, 0, 0x400000, 0x180000};
#else
  constexpr uspmini::AppBoardPolicy policy{FW_BOARD, 12, 0x400000, 0x180000};
#endif
  const esp_partition_t *run = nullptr, *next = nullptr;
  if (!uspmini::selectBoardTarget(policy, run, next)) return false;
  g_room = policy.slot - 8192;
  g_frame.reset();
  if (!Update.begin(UPDATE_SIZE_UNKNOWN)) return false;
#endif
  g_uploadSha.begin();
  return true;
}

static bool writeImage(uint8_t* data, size_t len) {
  if (!g_started || g_complete || len > g_room - g_received) return false;
  if (!len) return true;
#if defined(ARDUINO_ARCH_ESP8266)
  if (g_image.feed(data, len) != imagecheck::Fault::None) return false;
  for (size_t i = 0; i < len; ++i)
    if (g_received + i >= 4096) g_target.scan(data[i]);
#else
#if defined(USP_BOARD_SDC2) || defined(USP_BOARD_C2)
  constexpr uint8_t chip = 12;
#else
  constexpr uint8_t chip = 0;
#endif
  for (size_t i = 0; i < len; ++i)
    if (!g_frame.feed(data[i], chip, g_target)) return false;
#endif
  g_uploadSha.add(data, len);
  g_received += len;
  return Update.write(data, len) == len;
}

static bool finishImage() {
  if (!g_started || !g_complete || g_rejected || !g_received) return false;
#if defined(ARDUINO_ARCH_ESP8266)
  if (g_image.finish() != imagecheck::Fault::None) return false;
#else
  if (!g_frame.complete()) return false;
#endif
  uint8_t hash[32] = {};
  g_uploadSha.finish(hash);
  if (!g_target.matches() && !targetid::knownRollback(hash)) return false;
  const bool ok = Update.end(true);
  g_started = false;
  return ok && !Update.hasError();
}

static void handleUpdateDone() {
  // Taken before the login check, so that a refused request does not leave the
  // flag set for the next one.
  bool hadFile = g_updateHadFile;
  g_updateHadFile = false;
  // An upload's own check at its start stands for the whole request: its Digest
  // nonce may have run out while the image streamed in, and that must not make
  // a finished upload fail. A request with no upload of its own logs in here.
  if (!g_updateLatch.finish() && !requireAuth()) return;
  if (!hadFile) {
    server.sendHeader("Connection", "close");
    server.send_P(400, "text/plain", PSTR("No firmware file in the request"));
    return;
  }
  if (g_updateRefused) {
    g_updateRefused = false;
    char msg[updatebuf::kRefusalCapacity];
    updatebuf::refusalText(msg, sizeof(msg), g_refusedFree, g_refusedBlock);
    server.sendHeader("Connection", "close");
    server.send(500, "text/plain", msg);
    return;
  }
  const bool ok = finishImage();
  if (!ok) cancelUpload();
  server.sendHeader("Connection", "close");
  if (!ok) {
    server.send_P(422, "text/plain",
                  PSTR("Update rejected. Check board, layout, app integrity and version."));
    return;
  }
  server.send(200, "text/plain", "OK");
  scheduleReboot(1200, RestartWhy::Update);
}

// The upload callback runs while the body streams in, ahead of
// handleUpdateDone, so the password has to be checked here too: guarding only
// the final handler would let an unauthenticated POST write a whole image to
// flash and merely lose the 200 at the end. The guard and the login are checked
// once, at UPLOAD_FILE_START, and latched for the request: the headers cannot
// change while the body streams in, and a Digest nonce that runs out during a
// long upload must not cut it off.
static void handleUpdateUpload() {
  // A body that is not a multipart form has no upload object.
  if (!server.uploadInProgress()) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (g_updateHadFile) { cancelUpload(); return; }
    g_updateHadFile = true;
    g_complete = g_rejected = g_updateRefused = false;
    g_updateLatch.start(guardAllowed() && (!S->auth.pass.length() || loginValid(nullptr)));
  }
  if (!g_updateLatch.allows()) {
    if (up.status == UPLOAD_FILE_ABORTED) g_updateHadFile = false;
    return;
  }
  if (up.status == UPLOAD_FILE_START) {
#if defined(ARDUINO_ARCH_ESP8266)
    WiFiUDP::stopAll();   // free UDP sockets so the OTA has max contiguous flash/heap
#endif
    g_updateRefused = false;
    // Read after stopAll(): these are the numbers Update.begin() will see.
    uint32_t freeNow = ESP.getFreeHeap();
    uint32_t blockNow = platformMaxFreeBlock();
    if (!updatebuf::uploadCanStart(freeNow, blockNow)) {
      g_updateRefused = true;
      g_refusedFree = freeNow;
      g_refusedBlock = blockNow;
      return;
    }
    g_started = beginImage();
    g_rejected = !g_started;
  } else if (!g_updateRefused && !g_rejected) {
    if (up.status == UPLOAD_FILE_WRITE) {
      if (!writeImage(up.buf, up.currentSize)) cancelUpload();
    } else if (up.status == UPLOAD_FILE_END) {
      if (g_complete || up.totalSize != g_received) cancelUpload();
      else g_complete = true;  // Activate only from the authenticated final handler.
    }
  }
  // An abort closes the latch (the final handler does not run): nothing stays
  // open for the next request.
  if (up.status == UPLOAD_FILE_ABORTED) {
    cancelUpload();
    g_updateLatch.abort();
    g_updateHadFile = false;
  }
  yield();
}

// Serves one round of web requests. The firmware-upload latch is closed
// first so that it never outlives its own request (see dev-025 notes).
// The name matches the diagnostic build so the main loop stays shared.
static void handleVerifiedOtaVisit(){
  g_updateLatch.abort();
  g_updateHadFile = false;
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  server.serve();
#else
  server.handleClient();
#endif
  if (g_started) cancelUpload();  // truncated multipart request without final handler
}

// ---- captive portal -------------------------------------------------------
static void handleNotFound() {
  if (netMode() == NET_AP) {
    // Redirect everything to the config page so the captive portal pops.
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString(), true);
    server.send(302, "text/plain", "");
  } else {
    refuse(404, PSTR("Not found"));
  }
}

// ---- pages and API calls --------------------------------------------------
// One page or API call: its address, its method, the function that answers
// it and its receive limit: the largest request body, in bytes, it may get.
// A longer body is refused before it is read (PortalBodyLimit.h).
struct PortalRoute {
  char path[20];
  HTTPMethod method;
  void (*handler)();
  uint16_t maxBody;
};

// Receive limits of the addresses that take a short form or nothing at all.
// /api/notify: "text=" with 96 bytes written as %XX (288 characters), plus
// "&sec=60", "&priority=normal", "&ttl=3600" and an "&id=" of 16 bytes (48
// characters), with room to spare. /api/screen: "page=svitlobot&sec=60" and
// the like. The buttons (reboot, factory reset, clear the crash record)
// take no body; a few bytes are allowed for scripts that send "{}".
constexpr uint16_t kMaxScreenBytes = 128;
constexpr uint16_t kMaxMedsBytes = 256;   // a name of 48 bytes, each as "%D0"
constexpr uint16_t kMaxButtonBytes = 64;

// Every page and API call except the firmware upload. The table stays in
// flash. The server's own list (server.on) keeps an object of about 100
// bytes in memory for every address, all the time; on the ESP8266 that
// memory is needed for the secure requests (TlsGate.h).
static const PortalRoute kRoutes[] PROGMEM = {
    {"/", HTTP_GET, handleRoot, 0},
    {"/api/config", HTTP_GET, handleGetConfig, 0},
    {"/api/config", HTTP_POST, handlePostConfig, kMaxSettingsBytes},
    {"/api/status", HTTP_GET, handleStatus, 0},
    {"/api/view", HTTP_GET, handleView, 0},
    {"/api/info", HTTP_GET, handleInfo, 0},
#if USP_MINI_ALERT_MAP
    {"/api/map", HTTP_GET, handleMapShapes, 0},
#endif
    {"/api/scan", HTTP_GET, handleScan, 0},
    {"/api/reboot", HTTP_POST, handleReboot, kMaxButtonBytes},
    {"/api/factory", HTTP_POST, handleFactory, kMaxButtonBytes},
    {"/api/crash/clear", HTTP_POST, handleCrashClear, kMaxButtonBytes},
    {"/api/news/seen", HTTP_POST, handleNewsSeen, kMaxButtonBytes},
    {"/api/screen", HTTP_POST, handleScreen, kMaxScreenBytes},
    {"/api/notify", HTTP_POST, handleNotify, kMaxNotifyBytes},
#if USP_MINI_WIDGETS
    {"/api/widgets", HTTP_POST, handleWidgetsPost, uspmini::kWidgetMaxBytes},
    {"/api/widgets", HTTP_GET, handleWidgetsGet, 0},
#endif
#if USP_MINI_EVENTS
    {"/api/events", HTTP_POST, handleEventsPost, uspmini::kEventListBytes},
#endif
#if USP_MINI_MEDS
    {"/api/meds", HTTP_GET, handleMedsGet, 0},
    {"/api/meds", HTTP_POST, handleMedsPost, kMaxMedsBytes},
#endif
#if USP_MINI_HISTORY
    {"/api/history", HTTP_GET, handleHistoryGet, 0},
    {"/api/history/clear", HTTP_POST, handleHistoryClear, kMaxButtonBytes},
#endif
#if USP_MINI_DIAG_REPORTS
    {"/diag", HTTP_GET, handleDiagPage, 0},
    {"/api/diag", HTTP_GET, handleDiagGet, 0},
    {"/api/diag/report", HTTP_GET, handleDiagReport, 0},
    {"/api/diag/forget", HTTP_POST, handleDiagForget, kMaxButtonBytes},
#endif
    {"/api/export", HTTP_GET, handleExport, 0},
    {"/api/import", HTTP_POST, handleImport, kMaxSettingsBytes},
};

// Whether the request in hand was refused for its body (receive limits
// below). Set back to false when the next request starts.
static bool g_bodyRefused = false;

// Copies the row of kRoutes that matches the request in hand into `out`.
// False when no row matches.
static bool findRoute(PortalRoute& out) {
  for (const PortalRoute& row : kRoutes) {
    memcpy_P(&out, &row, sizeof(out));   // the table is in flash
    if (server.method() == out.method && server.uri() == out.path) return true;
  }
  return false;
}

// Answers every request except the firmware upload: runs the function of
// the matching row of kRoutes. An address that is not in the table gets the
// captive portal answer; that covers the addresses phones and computers ask
// to find a sign-in page (/generate_204, /hotspot-detect.html and others).
static void handleRequest() {
  // A request refused for its body has had its answer (receive limits below).
  if (g_bodyRefused) return;
  PortalRoute route;
  if (findRoute(route)) route.handler();
  else handleNotFound();
}

#if USP_MINI_BODY_LIMIT
// ---- receive limits ---------------------------------------------------------
// A request whose body is longer than the limit of its address (maxBody in
// kRoutes, 0 for an address that is not in the table) is refused before
// the body is read: 413, or 400 / 501 when its length is below zero or it
// is sent in pieces (Transfer-Encoding). Rules in PortalBodyLimit.h.
// Where each chip runs the check: BodyGate below (ESP32) and BodyReadWatch.h
// (ESP8266). The firmware upload (/update) is a multipart form, which the
// core reads in small pieces of fixed size; it is not checked here.

// What is dropped of a refused request before its connection is closed:
// at most this many bytes, for at most this long, and the wait ends sooner
// when nothing arrives for kDrainIdleMs.
constexpr uint32_t kDrainBytes = 16384;
constexpr uint32_t kDrainMs = 500;
constexpr uint32_t kDrainIdleMs = 50;

// The verdict for the request in hand, whose body is `contentLength` bytes
// long by its headers. Runs after the headers have arrived and before the
// body is read, so the free memory is the memory the body would get.
// `inMemory` is true when the body has already arrived and waits in memory
// (ESP8266, RequestIntake.h): its memory was checked when it was taken in.
static portalbody::Verdict bodyVerdict(int64_t contentLength, bool inMemory = false) {
  PortalRoute route;
  const uint32_t limit = findRoute(route) ? route.maxBody : 0;
  const portalbody::Room room = inMemory
      ? portalbody::kAnyRoom
      : portalbody::Room{platformFreeHeap(), platformMaxFreeBlock()};
  return portalbody::check(contentLength, server.hasHeader(F("Transfer-Encoding")), limit, room);
}

// Answers a refused request with a short JSON error, as the other errors of
// the page, then reads and drops what the client has already sent and
// closes the connection. Without the drop the answer could be lost: a
// connection closed with unread data is reset, and the reset can reach the
// client first. g_bodyRefused keeps the page from answering it again.
static void refuseBody(Client& client, portalbody::Verdict verdict) {
  g_bodyRefused = true;
  server.noteEnd(connends::Why::Refused, portalbody::statusCode(verdict));
  server.setContentLength(CONTENT_LENGTH_NOT_SET);   // left over from the last answer
  refuse(portalbody::statusCode(verdict), PSTR("request body refused"));
  uint8_t scrap[64];
  uint32_t dropped = 0;
  const uint32_t start = millis();
  uint32_t lastData = start;
  while (dropped < kDrainBytes && millis() - start < kDrainMs &&
         millis() - lastData < kDrainIdleMs) {
    const int ready = client.available();
    if (ready <= 0) {
      delay(1);
      continue;
    }
    const size_t wanted = portalbody::drainReadSize(
        uint32_t(ready), sizeof(scrap), kDrainBytes - dropped);
    const int got = client.read(scrap, wanted);
    if (got > 0) {
      dropped += uint32_t(got);
      lastData = millis();
    }
  }
  client.stop();
}

// The answer to headers that broke a rule of RequestRules.h.
static portalbody::Verdict refusalOf(reqrules::HeadersVerdict verdict) {
  switch (verdict) {
    case reqrules::HeadersVerdict::BadLength:      return portalbody::Verdict::BadLength;
    case reqrules::HeadersVerdict::FormRefused:    return portalbody::Verdict::FormRefused;
    case reqrules::HeadersVerdict::BodyNotTaken:   return portalbody::Verdict::TooLarge;
    case reqrules::HeadersVerdict::PiecesNotTaken: return portalbody::Verdict::BadFraming;
    default:                                       return portalbody::Verdict::Accept;
  }
}

// The headers of a request have all arrived (LineReadWatch.h on the ESP8266,
// RequestGuard.h on the ESP32): a Content-Length must be there once and be
// plain digits, and only the firmware upload takes a multipart form. A
// request without a body (GET, HEAD, OPTIONS: the web server reads none after
// them) must not announce one either. Rules in RequestRules.h.
static bool checkHeaders(Client& client, const reqrules::Headers& headers) {
  const HTTPMethod method = server.method();
  // The same four methods as reqrules::methodTakesBody(): the core reads a
  // body after these only, and takes any unknown method for a GET.
  const bool takesBody = method == HTTP_POST || method == HTTP_PUT ||
                         method == HTTP_PATCH || method == HTTP_DELETE;
  const reqrules::HeadersVerdict verdict =
      reqrules::checkHeaders(headers, takesBody, server.uri() == F("/update"));
  if (verdict == reqrules::HeadersVerdict::Accept) return true;
  refuseBody(client, refusalOf(verdict));
  return false;
}

#if defined(ARDUINO_ARCH_ESP32)
// ESP32: the core asks a handler's canRaw() after the headers and before
// it reads a body that is not a multipart form (Parsing.cpp, core 3.3.13).
// BodyGate takes every request that the firmware upload does not take.
// For a body within its limit canRaw() says no, and the core reads the
// body as before. For a refused one it says yes: the core then calls
// raw(), which answers and closes the connection, so the body is never
// read (the next read finds a closed connection and drops the request).
// A refused request without a body (Transfer-Encoding and no
// Content-Length) still reaches handle(); handleRequest() then does nothing.
class BodyGate : public RequestHandler {
 public:
  bool canHandle(WebServer&, HTTPMethod, const String&) override {
    g_bodyRefused = false;   // a new request starts here
    return true;
  }
  bool canRaw(WebServer&, const String&) override {
    if (g_bodyRefused) return false;   // its headers were refused already
    _verdict = bodyVerdict(server.requestContentLength());
    return _verdict != portalbody::Verdict::Accept;
  }
  void raw(WebServer&, const String&, HTTPRaw& upload) override {
    if (upload.status == RAW_START) refuseBody(server.client(), _verdict);
  }
  bool handle(WebServer&, HTTPMethod, const String&) override {
    handleRequest();
    return true;
  }

 private:
  portalbody::Verdict _verdict = portalbody::Verdict::Accept;
};

// The longest time for the firmware file. 1.5 MB in this time is 5 KB a
// second, far below a weak home network.
constexpr uint32_t kUploadTotalMs = 300000;

NetworkClient& PortalServer::acceptClient() {
  g_bodyRefused = false;   // one request on each connection
  _guarded = _server.accept();
  return _guarded;
}
bool GuardRules::headersFit(const reqrules::Headers& headers) {
  return checkHeaders(server.client(), headers);
}
uint32_t GuardRules::bodyMs() {
  return server.uri() == F("/update") ? kUploadTotalMs : intake::kBodyTotalMs;
}
bool GuardRules::takingFile() {
  return server.uploadInProgress() && server.upload().status == UPLOAD_FILE_WRITE;
}
void GuardRules::refuse(portalbody::Verdict verdict) { refuseBody(server.client(), verdict); }
#else
// ESP8266: the core has no such step (BodyReadWatch.h). The hook below runs
// when a request starts; it asks BodyReadWatch to run checkBodyRead() just
// before the body of that request is read. A request without a body, or a
// multipart form, never reads one that way, and the watch is ended after
// every round of the web server (webPortalLoop). A refused request without
// a body (Transfer-Encoding and no Content-Length) still reaches
// handleRequest(), which then does nothing.

// The body of the request in hand, when it waits in memory.
static bool keptBody(const uint8_t*& data, size_t& len) {
  return server.request().body(data, len);
}

// Hands that body to the core (bodyread::Body) and frees the memory of the
// request: the core keeps its own copy, and it has read the headers by now.
static size_t handOverBody(Print& to, size_t len) {
  const uint8_t* data = nullptr;
  size_t kept = 0;
  const size_t done = keptBody(data, kept) && kept == len ? to.write(data, len) : 0;
  server.request().release();
  return done;
}

static bool checkBodyRead(Stream& client, int length) {
  if (g_bodyRefused) return false;   // its headers were refused already
  const uint8_t* data = nullptr;
  size_t kept = 0;
  const portalbody::Verdict verdict = bodyVerdict(length, keptBody(data, kept));
  if (verdict == portalbody::Verdict::Accept) return true;
  refuseBody(static_cast<Client&>(client), verdict);
  return false;
}

// The core could not take the body that was handed to it: no free memory.
// The same 503 as a body refused for memory before it was taken in.
static void bodyStopped(Stream& client) {
  refuseBody(static_cast<Client&>(client), portalbody::Verdict::NoMemory);
}

// The same for the ESP8266, which hands over the plain connection.
static bool checkStreamHeaders(Stream& client, const reqrules::Headers& headers) {
  return checkHeaders(static_cast<Client&>(client), headers);
}

// A line of a request broke a rule of RequestRules.h (too long, too many
// header lines): answer and close it.
static void refuseLine(Stream& client, portalbody::Verdict verdict) {
  refuseBody(static_cast<Client&>(client), verdict);
}

static ESP8266WebServer::ClientFuture watchBody(const String&, const String&,
                                                WiFiClient* client,
                                                ESP8266WebServer::ContentTypeFunction) {
  g_bodyRefused = false;   // a new request starts here
  bodyread::watch(client, checkBodyRead, handOverBody, bodyStopped);
  return ESP8266WebServer::CLIENT_REQUEST_CAN_CONTINUE;
}

// True when the client of the request in hand has closed its side of the
// connection: the core reports that state as CLOSED (bodyread::Gone).
static bool answerClientGone() {
  return server.client().status() == CLOSED;
}

// The next byte of the request line and the headers of the request in
// hand, which wait in memory (lineread::HeadByte).
static int keptHeadByte() {
  return server.request().readHeadByte();
}

// ---- one round of the web server (PortalServer::serve) ---------------------
// True when the method word of `target` is `method`. Only the four methods
// the web server reads a body after are told apart: no other is asked for.
static bool sameMethod(HTTPMethod method, const reqrules::Target& target) {
  const char* word = nullptr;
  switch (method) {
    case HTTP_POST:   word = PSTR("POST"); break;
    case HTTP_PUT:    word = PSTR("PUT"); break;
    case HTTP_PATCH:  word = PSTR("PATCH"); break;
    case HTTP_DELETE: word = PSTR("DELETE"); break;
    default:          return false;
  }
  return reqrules::sameWord(target.method, target.methodLen, word);
}

// The receive limit (maxBody in kRoutes) of the address in a request line
// that has just arrived, 0 for an address that is not in the table. The
// same match as findRoute(), made before the web server has read the
// request: a body is kept in memory while it arrives only when its own
// address takes it (issue #79).
static uint32_t routeLimit(const reqrules::Target& target) {
  PortalRoute row;
  for (const PortalRoute& entry : kRoutes) {
    memcpy_P(&row, &entry, sizeof(row));   // the table is in flash
    if (strlen(row.path) == target.pathLen &&
        memcmp(row.path, target.path, target.pathLen) == 0 && sameMethod(row.method, target)) {
      return row.maxBody;
    }
  }
  return 0;
}

// Takes the next waiting connection, or the one that was put aside: first
// when it has sent something by now, last when it is still silent. False
// when there is none.
bool PortalServer::takeNextClient() {
  WiFiClient client;
  uint32_t takenAt = millis();
  if (!_aside.hasData()) client = _server.accept();
  const bool back = !client && _aside.take(client, takenAt);
  if (!client) return false;
#if USP_MINI_PORTAL_DIAG
  if (back) {
    g_connectionEnds.takeBack();
  } else {
    ++g_portalDiag.taken;
    g_connectionEnds.take(takenAt, client.remotePort());
  }
#else
  (void)back;
#endif
  _currentClient = client;
  _currentStatus = HC_WAIT_READ;
  _statusChange = takenAt;
  return true;
}

// Answers a request that is refused while it is taken in (too slow, too
// many headers, no free memory) and closes it. The core has not read it,
// so the reply is set up here: HTTP/1.1, "Connection: close".
void PortalServer::refuseRequest(portalbody::Verdict verdict) {
  _currentVersion = 1;
  _keepAlive = false;
  _chunked = false;
  refuseBody(_currentClient, verdict);
}

// Lets go of the connection and of the memory of its request.
void PortalServer::dropClient() {
#if USP_MINI_PORTAL_DIAG
  g_connectionEnds.drop();
#endif
  _request.release();
  _currentClient = WiFiClient();
  _currentStatus = HC_NONE;
  _currentUpload.reset();
}

// Closes the connection that was put aside, if there is one, without an
// answer: it has not asked for anything yet.
void PortalServer::closeAside(connends::Why why) {
#if USP_MINI_PORTAL_DIAG
  if (_aside.used()) g_connectionEnds.noteAside(millis(), endOf(_aside.client(), why));
#else
  (void)why;
#endif
  _aside.close();
}

// The connection in hand is still silent, but the one aside has sent
// something: they change places. Each keeps the time it was first taken.
void PortalServer::swapAside() {
  WiFiClient ready;
  uint32_t readyTakenAt = 0;
  _aside.take(ready, readyTakenAt);
  _aside.put(_currentClient, _statusChange);
  _currentClient = ready;
  _statusChange = readyTakenAt;
#if USP_MINI_PORTAL_DIAG
  g_connectionEnds.swapAside();
#endif
}

// A body this small may stay in memory while an alert check runs.
constexpr size_t kSmallBodyBytes = 1024;

// An alert check is about to start. A larger body that is still arriving
// holds memory the check needs: with it the check would be skipped and
// tried again 3 s later (TlsGate.h, MiniPollPolicy.h). The request is
// refused instead (503, the client may send it again), so a client that
// sends a large body slowly cannot make alert checks late.
bool PortalServer::takingLargeBody() const {
  return _currentStatus == HC_WAIT_READ && _request.arrivingBody() > kSmallBodyBytes;
}

// While there is no room for `need`, any other request that is still
// arriving is closed too, and then the connections behind it
// (WaitingClients.h, issue #307). They get no answer: to send one and wait
// for the client can take half a second, and the check is due now.
void PortalServer::makeRoom(const waitingclients::Room& need) {
  const auto roomNow = [] {
    return waitingclients::Room(platformFreeHeap(), platformMaxFreeBlock());
  };
  const bool large = takingLargeBody();
  if (large || (_request.started() && !roomNow().covers(need))) {
#if USP_MINI_PORTAL_DIAG
    recordPortalMemory(PortalMemReason::AlertRoom, _request.declaredBodyBytes());
#endif
    if (large) refuseRequest(portalbody::Verdict::NoMemory);
    dropClient();
  }
  waitingclients::closeWaiting(_server, need, MAX_PENDING_CLIENTS_PER_PORT, roomNow);
  if (!roomNow().covers(need)) closeAside(connends::Why::MadeWay);
}

// Lets the core read the request, which is complete, and answer it, as
// handleClient() does. Returns true to keep the connection.
bool PortalServer::answerRequest() {
  bool keep = false;
  // The core sets this flag when a request has a "plain" body and never
  // clears it. After a multipart form (the firmware upload) it would still
  // say 1 while the argument list has no slot for "plain", and
  // releaseBody() would write past the end of that list (heap damage and a
  // crash on the Ultra, issue #131). Cleared before every request.
  _currentArgsHavePlain = 0;
#if USP_MINI_PORTAL_DIAG
  g_portalBodyBytes = _request.declaredBodyBytes();
  ++g_portalDiag.answered;
#endif
  const ClientFuture next = _parseRequest(_currentClient);
  _request.release();   // the core has its own copy: free ours before the page works
  switch (next) {
    case CLIENT_REQUEST_CAN_CONTINUE:
      _currentClient.setTimeout(HTTP_MAX_SEND_WAIT);
      _contentLength = CONTENT_LENGTH_NOT_SET;
      _handleRequest();
      /* fallthrough */
    case CLIENT_REQUEST_IS_HANDLED:
      if (intake::closeAfterAnswer(_keepAlive, _currentClient.available() > 0)) {
        // Close now instead of waiting for the client to do it: the open
        // connection holds memory an alert check needs (issue #131).
        _currentClient.stop();
      } else if (_currentClient.connected() || _currentClient.available()) {
        _currentStatus = HC_WAIT_CLOSE;
        _statusChange = millis();
        keep = true;
      }
      break;
    case CLIENT_MUST_STOP:
      noteEnd(connends::Why::RequestBroken);
      _currentClient.stop();
      break;
    case CLIENT_IS_GIVEN:
      break;
  }
  return keep;
}

// A request is arriving: takes in what is there, without waiting. Returns
// true to keep the connection.
bool PortalServer::readRound() {
  const intake::Step step = _request.feed(_currentClient, millis(), routeLimit, [] {
    return portalbody::Room{platformFreeHeap(), platformMaxFreeBlock()};
  });
#if USP_MINI_PORTAL_DIAG
  if (step != intake::Step::Wait) recordPortalHeader(_request);
  if (step == intake::Step::Refused && _request.refusal() == portalbody::Verdict::NoMemory)
    recordPortalMemory(PortalMemReason::Intake, _request.declaredBodyBytes());
#endif
  bool keep = false;
  if (step == intake::Step::Ready) {
    keep = answerRequest();
  } else if (step == intake::Step::Refused) {
    refuseRequest(_request.refusal());
  } else if (_request.started()) {
    const bool here = _currentClient.connected();   // the rest is on its way
    if (!here) noteEnd(connends::Why::ClientLeft);
    return here;
  } else {
    // Nothing has arrived yet: the first packets may be lost and on their
    // way again (SilentClient.h). Other clients do not wait for that.
    const bool here = _currentClient.connected();
    const uint32_t waited = millis() - _statusChange;
    if (!here || waited > silentclient::kFirstByteMs) {
      noteEnd(here ? connends::Why::NothingSent : connends::Why::ClientLeft);
      return false;
    }
    if (waited <= silentclient::patience(_server.hasClientData() > 0,
                                         _server.hasMaxPendingClients())) {
      return true;
    }
    closeAside(connends::Why::MadeWay);   // one place only
    _aside.put(_currentClient, _statusChange);
#if USP_MINI_PORTAL_DIAG
    g_connectionEnds.putAside();
#endif
    return false;
  }
  _request.release();
  return keep;
}

// The request was answered: waits for the client to close the connection
// or to send its next request on it. Returns true to keep the connection.
bool PortalServer::closeRound() {
  const bool mayWait = !_server.hasClient() && !_aside.hasData() &&
                       millis() - _statusChange <= HTTP_MAX_CLOSE_WAIT;
  if (_currentClient.available() && (_keepAlive || mayWait)) {
    _currentStatus = HC_WAIT_READ;   // the next request on this connection
    _statusChange = millis();
    return readRound();
  }
  return mayWait && _currentClient.connected();
}

void PortalServer::serve() {
#if USP_MINI_PORTAL_DIAG
  g_connectionEnds.look(millis(), loopdiag::totals().download);
#endif
  if (_aside.expired(millis())) {
    closeAside(_aside.client().connected() ? connends::Why::NothingSent
                                           : connends::Why::ClientLeft);
  }
  if (_currentStatus == HC_NONE && !takeNextClient()) return;
  const bool silent = _currentStatus == HC_WAIT_READ && !_request.started() &&
                      !_currentClient.available();
  if (silent && _aside.hasData()) swapAside();
  const bool keep = _currentStatus == HC_WAIT_READ ? readRound() : closeRound();
  if (!keep) dropClient();
  yield();
}
#endif
#endif  // USP_MINI_BODY_LIMIT

// ---------------------------------------------------------------------------
void webPortalBegin(Settings& settings) {
  S = &settings;
  // The Digest nonce key: fresh at every boot (and at every millis() wrap, in
  // webPortalLoop), kept in RAM only.
  drawDigestKey();

  // The firmware upload is the only address in the server's own list: it
  // needs the server's support for file uploads. Every board checks the
  // image's board, memory layout and integrity before it is installed
  // (beginImage(), writeImage()).
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  // All other requests go through kRoutes, after the check of their
  // receive limit (BodyGate or watchBody).
#if !USP_MINI_BODY_LIMIT
  server.onNotFound(handleRequest);    // a build without the limits
#elif defined(ARDUINO_ARCH_ESP32)
  server.addHandler(new BodyGate());   // after /update: it takes the rest
#else
  server.addHook(watchBody);
  server.onNotFound(handleRequest);
  // An answer to a client that has closed its connection is not waited for
  // (BodyReadWatch.h, issue #307).
  bodyread::watchAnswers(&server.client(), answerClientGone);
  // The lines of every request (request line, headers, form lines) are read
  // under the rules of RequestRules.h. The connection object stays the same
  // for every request.
  lineread::watch(&server.client(), keptHeadByte, checkStreamHeaders, refuseLine);
#endif

  // Headers the guard and the receive limits read; the server drops all
  // others.
#if defined(ARDUINO_ARCH_ESP32)
  // The ESP32 server takes a list; it keeps Authorization by itself.
  static const char* headers[] = {"Origin", "Sec-Fetch-Site", "If-None-Match",
                                  "Transfer-Encoding"};
  server.collectHeaders(headers, 4);
#else
  server.collectHeaders("Origin", "Sec-Fetch-Site", "If-None-Match",   // variadic, keeps Authorization
                        "Transfer-Encoding");
#endif

  server.begin();
}

void webPortalLoop() {
  // A new Digest key when millis() wraps (49.7 days), before the next request is
  // served: the nonce's time stamp repeats after a wrap, and with the old key a
  // header sniffed earlier would open the device again.
  if (g_wrapWatch.wrapped(millis())) drawDigestKey();
  // A latch never outlives its request. One request (the upload callbacks and the
  // final handler) runs inside one handleClient() call, but the core can drop a
  // request after a finished upload part without ABORTED and without the final
  // handler (Parsing-impl.h: a read timeout in the next form field returns false,
  // CLIENT_MUST_STOP). The latch would stay open and let the next POST /update
  // through without a login. So it is closed before every call.
  handleVerifiedOtaVisit();
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  // The watch of watchBody() never outlives its request (BodyReadWatch.h),
  // and the next line read starts a new request (LineReadWatch.h).
  bodyread::watch(nullptr, nullptr, nullptr, nullptr);
  lineread::nextRequest();
#endif
}

void webPortalMakeRoom(const waitingclients::Room& need) {
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  server.makeRoom(need);
#else
  (void)need;
#endif
}

bool webPortalTakingLargeBody() {
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_BODY_LIMIT
  return server.takingLargeBody();
#else
  return false;
#endif
}

bool webPortalNeedsNetwork() {
  return webPortalTakingLargeBody() || Update.isRunning() || g_reboot;
}

uint32_t webPortalUsedAt() { return g_usedAt; }

RestartWhy webPortalRebootWhy() { return g_rebootWhy; }

bool webPortalRebootDue() {
  return g_reboot && (int32_t)(millis() - g_rebootAt) >= 0;
}
