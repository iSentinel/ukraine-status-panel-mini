// Release build: the schedule summary is parsed while it streams in.
#include "StreamingSummary.h"
#include "MiniAida64.h"
#include "MiniClient.h"
#include "config.h"
#include "BuildInfo.h"
#include "TlsRoots.h"
#include "MiniPollPolicy.h"
#include "MiniHttpBody.h"
#include "MiniBlockReader.h"
#include "MiniRegionalFraming.h"
#include "MiniRegionalTargets.h"
#include "MiniSirenAlerts.h"
#include "MiniTickerStream.h"
#include "MiniCities.h"
#include "Clock.h"
#include "Net.h"
#include "LoopDiag.h"
#include "TlsGate.h"
#include "WebPortal.h"   // webPortalMakeRoom(): memory for an alert check
#include "Platform.h"
#include "MiniCurrentStack.h"
#include "MiniPowerBudget.h"
#include "MiniPowerSpan.h"
#include "MiniPowerBackup.h"
#include "MiniPowerDayFile.h"
#include <LittleFS.h>
#include "MiniFilePart.h"
#include "MiniHub.h"
#include "MiniHostPing.h"
#include "MiniFlashText.h"   // USP_FLASH, textEmpty(): addresses and reasons in flash
#if USP_MINI_SHELLY
#include "MiniShellyCompactReader.h"
#endif
#if defined(ARDUINO_ARCH_ESP8266)
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <StackThunk.h>   // the second stack of the TLS library
#include "TlsPause.h"     // the Wi-Fi library works during a handshake
#if USP_MINI_MONO_IRAM
#include <umm_malloc/umm_malloc.h>
#include <umm_malloc/umm_heap_select.h>
#ifndef UMM_HEAP_IRAM
#error "Enable PIO_FRAMEWORK_ARDUINO_MMU_CACHE16_IRAM48_SECHEAP_SHARED"
#endif
#ifndef UMM_STATS_FULL
#error "Enable UMM_STATS_FULL: it records the lowest free DRAM"
#endif
#ifndef UMM_INFO
// UMM_STATS_FULL turns off the core's default UMM_INFO. Without it the
// core has no ESP.getMaxFreeBlockSize() and the build stops later on.
#error "Enable UMM_INFO together with UMM_STATS_FULL"
#endif
#endif
#endif
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_netif.h>   // esp_netif_tcpip_exec(): call the network library safely
#include <lwip/dns.h>
#include <lwip/sockets.h>
#include "MiniNameLookup.h"
#endif
#if USP_MINI_DIAG_REPORTS
#include <LittleFS.h>
#endif
#include <memory>
#include <utility>
#include <new>
#include <string.h>

#ifdef USP_POWER_CONNECT_TRACE
#include "MiniPowerConnectTrace.h"

namespace uspmini {
PowerConnectTrace powerConnectTrace;
static bool tracingPower = false;
struct PowerWatch {
  WiFiClient* tcp;
  const char* host;
  uint32_t start, budget;
};
static PowerWatch* watched = nullptr;

// The name lookup receives the host pointer of the synchronous connect.
// Zero means expired. Unrelated requests keep the core's default behavior.
static constexpr uint32_t kUnwatched = UINT32_MAX;
static __attribute__((noinline)) uint32_t powerTimeLeft(
    const char* name, PowerConnectTrace::Stage stage) {
  if (!watched || watched->host != name || powerConnectTrace.stage != stage)
    return kUnwatched;
  return PowerConnectTrace::connectRemaining(millis(), watched->start, watched->budget);
}
}

// ESP8266 Arduino 3.1.2 resolves the hostname before this call and
// starts TLS only after it succeeds. Forward the original IP and port.
extern "C" int __real__ZN10WiFiClient7connectE9IPAddresst(WiFiClient*, IPAddress, uint16_t);
extern "C" int __wrap__ZN10WiFiClient7connectE9IPAddresst(
    WiFiClient* self, IPAddress ip, uint16_t port) {
  using namespace uspmini;
  if (!watched || self != watched->tcp || powerConnectTrace.stage != PowerConnectTrace::BeforeTcp)
    return __real__ZN10WiFiClient7connectE9IPAddresst(self, ip, port);
  const uint32_t left = powerConnectTrace.enterTcp(millis(), self->getTimeout());
  if (!left) return 0;
  self->setTimeout(left);
  const int ok = __real__ZN10WiFiClient7connectE9IPAddresst(self, ip, port);
  powerConnectTrace.leaveTcp(millis(), ok != 0);
  return ok;
}

#endif

#if defined(ARDUINO_ARCH_ESP8266)
namespace uspmini {
namespace {
// The secure connection a download is opening now, with its time limit.
// Null at any other time, so all other connections keep the core's limit.
struct HandshakeLimit {
  WiFiClient* tcp;
  uint32_t start, budget;
  FailStep* step;   // the step it is at now (MiniFailSteps.h)
};
const HandshakeLimit* handshakeLimit = nullptr;
}  // namespace
}  // namespace uspmini

// The two-argument lookup of a server's address in core 3.1.2 waits up to
// 10 seconds, whatever the limit of the download is. A download waits only
// as long as its own limit allows, and TCP then gets what is left of it.
// The linker sends the call here (--wrap in platformio.ini).
extern "C" int __real__ZN23ESP8266WiFiGenericClass10hostByNameEPKcR9IPAddress(
    ESP8266WiFiGenericClass*, const char*, IPAddress&);
extern "C" int __wrap__ZN23ESP8266WiFiGenericClass10hostByNameEPKcR9IPAddress(
    ESP8266WiFiGenericClass* self, const char* name, IPAddress& ip) {
  using namespace uspmini;
#ifdef USP_POWER_CONNECT_TRACE
  // The schedule request measures its steps and shares out the time itself.
  const uint32_t left = powerTimeLeft(name, PowerConnectTrace::BeforeTcp);
  if (left != kUnwatched) return left ? self->hostByName(name, ip, left) : 0;
#endif
  const HandshakeLimit* limit = handshakeLimit;
  if (!limit)
    return __real__ZN23ESP8266WiFiGenericClass10hostByNameEPKcR9IPAddress(self, name, ip);
  const int found =
      lookupInTime(limit->tcp, limit->start, limit->budget, millis,
                   [&](uint32_t wait) { return self->hostByName(name, ip, wait) != 0; });
  if (found) *limit->step = FailStep::Connection;
  return found;
}

// Core 3.1.2 sets the time limit back to 15 s after the TCP connection
// opens, so a server that accepts it and then stays silent would hold the
// panel for 15 s. The core calls this function of the TLS library just
// before it waits for the handshake: the last place to set our own limit.
// The linker sends the call here (--wrap in platformio.ini).
//
// The function also builds the first TLS message, which takes about 1.7 KB
// of stack. The core runs every other step of the handshake on a second
// stack, but this one on the main stack of 4 KB, where it left only about
// 800 bytes free (#324). make_stack_thunk() of the core makes
// thunk_...(), the same call on the second stack. That stack exists as
// long as any secure connection object does, and only one call at a time
// uses it: the core calls this function from the main stack.
extern "C" int __real_br_ssl_client_reset(br_ssl_client_context*, const char*, int);
make_stack_thunk(__real_br_ssl_client_reset);
extern "C" int thunk___real_br_ssl_client_reset(br_ssl_client_context*, const char*, int);
extern "C" int __wrap_br_ssl_client_reset(br_ssl_client_context* ctx,
                                          const char* name, int resume) {
  using namespace uspmini;
  tlspause::chooseCurves(ctx->eng);
  const int ok = thunk___real_br_ssl_client_reset(ctx, name, resume);
  const HandshakeLimit* limit = handshakeLimit;
  if (!ok || !limit) return ok;
  *limit->step = FailStep::Tls;
  return prepareHttpWrite(limit->tcp, millis(), limit->start, limit->budget);
}
#endif

namespace uspmini {
namespace {
constexpr size_t kBodyMax = 2048;
// Longest wait for the connection and TLS handshake. Measured handshakes
// take 0.8 to 2.4 s on the ESP8266; while one waits, the screen and the
// alert checks wait too, so a dead server must not hold them for long.
constexpr uint32_t kHandshakeMs = 10000;
constexpr uint32_t kHttpMs = 6000;
// Server addresses stay in flash (USP_FLASH), so they take no RAM that the
// secure requests need (#115). sendGet() copies the address it needs.
constexpr char kAlertUrl[] USP_FLASH = "https://kyiv.digital/open-api/air-alert/state";
constexpr char kRegionalUrl[] USP_FLASH = "https://neptun.in.ua/api/v1/alerts";
constexpr char kPowerSummaryUrl[] USP_FLASH = "https://svitlopulse.andrewboyko.name/api/v1/summary";
#if USP_MINI_DIAG_REPORTS
// The server of the project's owner that takes the reports (MiniDiag.h).
constexpr char kDiagReportUrl[] USP_FLASH = "https://usp-collector.usp-reports.workers.dev/v1/report";
constexpr char kDiagForgetUrl[] USP_FLASH = "https://usp-collector.usp-reports.workers.dev/v1/forget";
#endif
constexpr uint32_t kPowerStackGate=1800;
constexpr uint32_t kPowerHeapGate=24576;
// After a watchdog or crash restart the first schedule request waits this
// long, so a failing request cannot keep the panel in a restart loop.
constexpr uint32_t kPowerFaultHoldMs=900000;

/** Return true when the last restart came from a watchdog or a crash. */
bool restartedAfterFault() { return platformRestartedAfterFault(); }
constexpr size_t kRegionalMax=65535;
// siren.pp.ua takes its list from the official service all the time and says
// how old its copy is. An older copy than this is refused, in seconds.
constexpr uint32_t kSirenMaxAgeSec=60;
#if USP_MINI_CURRENCY
// Exchange rate sources (MiniCurrency.h), in CurrencySource order.
constexpr char kPrivatUrl[] USP_FLASH =
    "https://api.privatbank.ua/p24api/pubinfo?json&exchange&coursid=11";
constexpr char kMonoUrl[] USP_FLASH = "https://api.monobank.ua/bank/currency";
constexpr char kNbuUrl[] USP_FLASH =
    "https://bank.gov.ua/NBUStatService/v1/statdirectory/exchange?json";
constexpr const char* kCurrencyUrls[]={kPrivatUrl,kMonoUrl,kNbuUrl};
// The project's own file with the monobank rates, for the ESP8266.
constexpr char kMonoFileUrl[] USP_FLASH = USP_MONO_RATES_URL;
// The National Bank's answer comes through a cache (Cloudflare): it may be
// up to an hour old, which is fine for a rate set once a day.
constexpr uint32_t kCurrencyMaxAgeSec=3600;
#endif  // USP_MINI_CURRENCY
#if USP_MINI_TARGETS
// NEPTUN target list, read during a regional alert (MiniRegionalTargets.h).
// It is a "nice to have": it never delays an alert check, never runs when
// memory is short, and is asked at most every 90 seconds.
constexpr char kTargetsUrl[] USP_FLASH="https://neptun.in.ua/api/v1/threats";
constexpr uint16_t kTargetsRx=4096;          // fixed: never grows like alertRx_
constexpr uint32_t kTargetsPollMs=90000;     // while the regional alert lasts
constexpr uint32_t kUnplacedWaitMs=60000;    // how long a missile without a region counts
constexpr uint32_t kTargetsRetryMs=180000;   // after a failed request
constexpr uint32_t kTargetsFreshMs=300000;   // older kinds are no longer shown
constexpr uint32_t kTargetsConnectMs=3000;   // address, connection and TLS handshake
constexpr uint32_t kTargetsHttpMs=4000;      // the whole answer
constexpr uint32_t kTargetsWorstMs=7500;     // both, plus closing the link
static_assert(kTargetsConnectMs+kTargetsHttpMs+500<=kTargetsWorstMs,
              "a request must end within the time kept free for it");
constexpr uint32_t kTargetsMinBlock=12288;   // largest free block needed first
// The report of alerts.in.ua, read during an alert in Kyiv
// (MiniBallisticReport.h). It has the same place in the free time between two
// alert checks as the target list, but more of that time is kept for the
// connection.
constexpr char kBallisticUrl[] USP_FLASH="https://api.alerts.in.ua/v3/alerts/active.md";
constexpr uint32_t kBallisticConnectMs=4500;
constexpr uint32_t kBallisticHttpMs=2500;
constexpr uint32_t kBallisticMaxAgeSec=60;   // an older copy of the report is refused
static_assert(kBallisticConnectMs+kBallisticHttpMs+500<=kTargetsWorstMs,
              "a request must end within the time kept free for it");
#endif  // USP_MINI_TARGETS
#if USP_MINI_SHELLY
// Shelly in the home network (plain HTTP, MiniShelly.h).
constexpr uint16_t kShellyTimeoutMs=1500;    // a Shelly answers in well under that
constexpr uint32_t kShellyPollMs=15000;
constexpr uint32_t kShellyRetryMs=60000;     // after two failed requests in a row
constexpr uint32_t kShellyIdleMs=300000;     // after 3 failures in a row
constexpr uint32_t kShellyFreshMs=60000;     // older than this: "old data"
constexpr size_t kShellyBodyMax=2048;
// Longest a Shelly request can take when the meter hangs (connect, headers
// and body each wait up to kShellyTimeoutMs), with some spare time.
constexpr uint32_t kShellyWorstMs=5000;
#endif  // USP_MINI_SHELLY
#if USP_MINI_POWER
// SvitloBot (plain HTTP, MiniSvitlobot.h). The answer is not read: only its
// HTTP code counts (200: the service took the request).
constexpr uint16_t kSvitlobotTimeoutMs=2000;
// Longest a SvitloBot request can take: connect and answer each wait up to
// kSvitlobotTimeoutMs, with some spare time. On the ESP32 the name lookup is
// part of the connect time (PlainDeadlineClient). It starts only when this
// much time is left before the next alert check.
constexpr uint32_t kSvitlobotWorstMs=6000;
// Ping of a home device (Host mode): every 15 seconds until "no power" is
// decided, then once a minute until the device answers again.
constexpr uint32_t kHostPollMs=15000;
constexpr uint32_t kHostOffPollMs=60000;
#if defined(ARDUINO_ARCH_ESP32)
#if defined(USP_BOARD_SDC2)
constexpr char kSvitlobotModel[]="SDC2";
#elif defined(USP_BOARD_C2)
constexpr char kSvitlobotModel[]="SmallTV-C2";
#elif defined(USP_BOARD_PRO)
constexpr char kSvitlobotModel[]="SmallTV-Pro";
#elif defined(USP_BOARD_RADAR360)
constexpr char kSvitlobotModel[]="Radar-360";
#elif defined(USP_BOARD_AMOLED216)
constexpr char kSvitlobotModel[]="AMOLED-2.16";
#elif defined(USP_BOARD_MUMA154)
constexpr char kSvitlobotModel[]="MUMA-1.54";
#elif defined(USP_BOARD_STRIP349)
constexpr char kSvitlobotModel[]="LCD-3.49";
#else
constexpr char kSvitlobotModel[]="NM-TV-154";
#endif
#else
constexpr char kSvitlobotModel[]="SmallTV-Ultra";
#endif
#endif  // USP_MINI_POWER
/**
 * Saved TLS session of one server, used to skip the full handshake next time.
 *
 * The server decides how long it accepts a saved session; when it no longer
 * does, the handshake simply runs in full and saves a new session. The saved
 * session is dropped only after a failed request, so a broken session is
 * never offered twice.
 */
#if defined(ARDUINO_ARCH_ESP32)
// The ESP32 TLS client keeps no session between requests: nothing to save.
struct SessionCache {
  void clear() {}
};
#else
struct SessionCache {
  BearSSL::Session session;
  bool initialized=false;
  /** Return the saved session, or a new empty one after clear(). */
  BearSSL::Session* get() {
    if (!initialized) {
      session=BearSSL::Session{};
      initialized=true;
    }
    return &session;
  }
  /** Forget the saved session (called after a failed request). */
  void clear() { initialized=false; }
};
#endif
// NEPTUN has one of its own for everything it is asked for: the targets and
// the alert map are read in between the checks of another alert server.
SessionCache alertSession, neptunSession, weatherSession;
#if USP_MINI_CRYPTO
SessionCache tickerSession;
#endif
// HTTPClient clones WiFiClient. Preserve the derived type and share timing
// state with the original client. The state outlives HTTPClient and its clone.
#if USP_MINI_MONO_IRAM
// Never log, allocate or yield with the alternate heap selected.
uint32_t monoIramFree() {
  HeapSelectIram select;
  return umm_get_current_heap_id() == UMM_HEAP_IRAM ? ESP.getFreeHeap() : 0;
}
bool monoHasRoom(uint16_t rx) {
  HeapSelectIram select;
  monoiram::lastBlock=umm_get_current_heap_id()==UMM_HEAP_IRAM
      ? ESP.getMaxFreeBlockSize() : 0;
  return monoiram::fits(rx,monoiram::lastBlock);
}
// Start a fresh record of the lowest free DRAM for one rates request.
void monoWatchStart() {
  HeapSelectDram select;
  monoiram::lastBlock=monoiram::lastUsed=0;
  monoiram::misplaced=false;
  umm_free_heap_size_min_reset();
}
// Save the lowest free DRAM seen since monoWatchStart() and name the
// reason when the connection was closed for a buffer outside IRAM.
void monoWatchEnd(const char*& error) {
  HeapSelectDram select;
  monoiram::lastDramMin=umm_free_heap_size_min();
  if (monoiram::misplaced) error=PSTR("monobank RX not in IRAM");
}
#endif
struct DeadlineState {
#if USP_MINI_MONO_IRAM
  uint16_t monoRx=0;
#endif
  uint32_t start=millis();
  uint32_t handshakeMs=0;
  uint32_t budget=kHandshakeMs;
  uint32_t httpBudget=kHttpMs;
  FailStep step=FailStep::Name;   // the last step that started (MiniFailSteps.h)

  // One clock sample for diagnostics, admission and the HTTP start time.
  bool beginHttp(bool connected,uint32_t started,uint32_t now) {
    handshakeMs=now-started;
    if(!connected||uint32_t(now-start)>=budget)return false;
    start=now;
    budget=httpBudget;
    step=FailStep::Answer;
    return true;
  }
};
/**
 * The reading side of a client whose request has a time limit
 * (DeadlineState). When the time is over, the client gives no more data and
 * says that it is not connected.
 *
 * @tparam Base  the core's client: with TLS or without it.
 */
template <class Base>
class TimedClient : public Base {
 public:
  explicit TimedClient(DeadlineState& state) : state_(state) {}
  bool expired() const { return left()==0; }
  int available() override { return expired()?0:Base::available(); }
  uint8_t connected() override { return expired()?0:Base::connected(); }
  int read() override { return readingOver()?-1:Base::read(); }
  int read(uint8_t* p,size_t n) override { return readingOver()?-1:Base::read(p,n); }
  int peek() override { return readingOver()?-1:Base::peek(); }
 protected:
  /** Milliseconds left of the current part of the request. */
  uint32_t left() const {
    const uint32_t elapsed=millis()-state_.start;
    return elapsed<state_.budget?state_.budget-elapsed:0;
  }
  DeadlineState& state_;
 private:
  /**
   * True when the time for the answer is over. The core reads the header
   * lines with a wait of its own for every byte; that wait then ends too.
   */
  bool readingOver() {
    if(!expired())return false;
    this->setTimeout(0);
    return true;
  }
};

#if defined(ARDUINO_ARCH_ESP32)
// The core's own lookup of a server's address has no time limit to set.
// This one asks the same network library, but waits only as long as told.
NameLookup<ip_addr_t> serverLookup;

/** The network library's answer to a question of askAddress(). */
void onAddress(const char*,const ip_addr_t* found,void* number) {
  serverLookup.finish(uint32_t(uintptr_t(number)),found);
}

/** Ask for the address of `host`; runs while the network library is locked. */
esp_err_t askAddress(void* host) {
  ip_addr_t known;
  const uint32_t number=serverLookup.start();
  const err_t result=dns_gethostbyname(static_cast<const char*>(host),&known,
      onAddress,reinterpret_cast<void*>(uintptr_t(number)));
  // Known already, or refused: onAddress() is not called then.
  if(result!=ERR_INPROGRESS)serverLookup.finish(number,result==ERR_OK?&known:nullptr);
  return ESP_OK;
}

/**
 * Look up the address of a server.
 *
 * @param host   name of the server.
 * @param ip     gets the address.
 * @param limit  longest wait in milliseconds.
 * @return true when the address came in time.
 */
bool findAddress(const char* host,IPAddress& ip,uint32_t limit) {
  if(esp_netif_tcpip_exec(askAddress,const_cast<char*>(host))!=ESP_OK)return false;
  if(!serverLookup.wait(limit,millis,[]{delay(2);}))return false;
  ip=IPAddress(&serverLookup.address());
  return true;
}

/**
 * TLS client of the ESP32 with one time limit for the whole request: first
 * the server's address, the connection and the handshake together, then the
 * HTTP answer (DeadlineState).
 * Certificates are checked against the list given with setCACert().
 */
class DeadlineClient final : public TimedClient<NetworkClientSecure> {
 public:
  using TimedClient::TimedClient;
  uint32_t handshakeMs() const { return state_.handshakeMs; }
  /** The last TLS error code (0: none). */
  int lastTlsError() { return lastError(nullptr,0); }
  using NetworkClientSecure::connect;
  // HTTPClient connects with this one (host, port, time limit).
  int connect(const char* host,uint16_t port,int32_t) override {
    const uint32_t started=millis();
    const bool ok=openTcp(host,port)&&openTls();
    if(!state_.beginHttp(ok,started,millis()))return 0;
    setTimeout(state_.httpBudget);
    return ok;
  }
  size_t write(uint8_t c) override { return write(&c,1); }
  size_t write(const uint8_t* p,size_t n) override {
    const uint32_t ms=left();
    if(!ms)return 0;
    sslclient->socket_timeout=ms;   // the core's limit for a stuck write
    return NetworkClientSecure::write(p,n);
  }
 private:
  /** Look up the server's address and connect to it, without TLS yet. */
  bool openTcp(const char* host,uint16_t port) {
    IPAddress ip;
    uint32_t ms=left();
    if(!ms||!findAddress(host,ip,ms))return false;
    state_.step=FailStep::Connection;
    ms=left();
    if(!ms)return false;   // the core takes 0 for "30 seconds"
    setConnectionTimeout(ms);
    setPlainStart();       // the handshake follows in openTls()
    const int ok=NetworkClientSecure::connect(ip,port,host,_CA_cert,_cert,_private_key);
    _stillinPlainStart=false;
    return ok;
  }
  /**
   * The TLS handshake, in the time that the address and the connection
   * left. The same steps as in the core's connect(), which can only give
   * the handshake a new limit of its own, in whole seconds.
   */
  bool openTls() {
    state_.step=FailStep::Tls;
    const uint32_t ms=left();
    sslclient->handshake_timeout=ms;
    // No time left: not even started, with the core's code for "too late".
    const int result=ms?ssl_starttls_handshake(sslclient.get()):-1;
    sslclient->last_error=result;
    if(result>=0)return true;
    stop();
    return false;
  }
};
/**
 * Client without TLS and with a time limit for the whole request: first the
 * server's address and the connection together, then the HTTP answer. The
 * core's own client looks the address up with no limit (#489).
 */
class PlainDeadlineClient final : public TimedClient<NetworkClient> {
 public:
  using TimedClient::TimedClient;
  using NetworkClient::connect;
  // HTTPClient connects with this one (host, port, time limit).
  int connect(const char* host,uint16_t port,int32_t) override {
    const uint32_t started=millis();
    const bool ok=openTcp(host,port);
    return state_.beginHttp(ok,started,millis());
  }
  size_t write(uint8_t c) override { return write(&c,1); }
  /**
   * Send the request in the time left for the answer. The core's own
   * write() waits up to 10 s, and again after every part that went out.
   *
   * @return how many bytes were sent; HTTPClient gives up when some are left.
   */
  size_t write(const uint8_t* p,size_t n) override {
    size_t done=0;
    while(done<n&&!expired()){
      const int sent=::send(fd(),p+done,n-done,MSG_DONTWAIT);
      if(sent>0)done+=size_t(sent);
      else if(sent<0&&errno!=EAGAIN)break;   // the connection is gone
      else delay(2);                         // no room yet
    }
    return done;
  }
 private:
  /** Look up the server's address and connect to it. */
  bool openTcp(const char* host,uint16_t port) {
    IPAddress ip;
    uint32_t ms=left();
    if(!ms||!findAddress(host,ip,ms))return false;
    ms=left();
    return ms&&NetworkClient::connect(ip,port,int32_t(ms));
  }
};
// The ESP32 has no "record too large" error: its buffer takes any record.
constexpr int kTlsTooLarge=0x7FFFFFFF;
#else
class DeadlineClient final : public BearSSL::WiFiClientSecure {
 public:
  explicit DeadlineClient(DeadlineState& state) : state_(state) {}
  std::unique_ptr<WiFiClient> clone() const override {
    return std::unique_ptr<WiFiClient>(new DeadlineClient(*this));
  }
  bool expired() const { return uint32_t(millis()-state_.start)>=state_.budget; }
  uint32_t handshakeMs() const { return state_.handshakeMs; }
  using WiFiClientSecure::connect;
  int connect(const char* host,uint16_t port) override {
    // HTTPClient connects on a clone. Set the actual TCP timeout here.
    const uint32_t started=millis();
    if (!prepareTcp(_owned, started, state_.start, state_.budget)) return 0;
    setTimeout(state_.budget);
#if USP_MINI_MONO_IRAM
    // HTTPClient clones this client. Check again on the clone immediately
    // before BearSSL allocates and sample while the connection is live.
    const uint16_t rx=state_.monoRx;
    if (rx && !monoHasRoom(rx)) return 0;
    const uint32_t before=rx ? monoIramFree() : 0;
#endif
#ifdef USP_POWER_CONNECT_TRACE
    PowerWatch watch{_owned, host, state_.start, state_.budget};
    if (tracingPower) {
      powerConnectTrace.begin(started);
      watched = &watch;
    }
#endif
    const HandshakeLimit limit{_owned,state_.start,state_.budget,&state_.step};
    handshakeLimit=&limit;
    const int ok=WiFiClientSecure::connect(host,port);
    handshakeLimit=nullptr;
#ifdef USP_POWER_CONNECT_TRACE
    if (tracingPower) {
      watched = nullptr;
      powerConnectTrace.finish(millis());
    }
#endif
#if USP_MINI_MONO_IRAM
    if (rx) {
      monoiram::lastUsed=monoiram::usedDuringConnect(before,monoIramFree());
      // The large buffer landed in DRAM and eats the Wi-Fi reserve.
      // Close at once so it is held only for the handshake, not the body.
      if (ok && !monoiram::placedInIram(rx,monoiram::lastUsed)) {
        monoiram::misplaced=true;
        stop();
        return 0;
      }
    }
#endif
    if(!state_.beginHttp(ok,started,millis()))return 0;
    setTimeout(state_.httpBudget);
    return ok;
  }
  int available() override { return expired()?0:WiFiClientSecure::available(); }
  uint8_t connected() override { return expired()?0:WiFiClientSecure::connected(); }
  int read() override { return readingOver()?-1:WiFiClientSecure::read(); }
  int read(uint8_t* p,size_t n) override {
    return readingOver()?-1:WiFiClientSecure::read(p,n);
  }
  int peek() override { return readingOver()?-1:WiFiClientSecure::peek(); }
  size_t peekAvailable() override {
    return expired()?0:WiFiClientSecure::peekAvailable();
  }
  size_t write(uint8_t c) override { return write(&c,1); }
  size_t write(const uint8_t* p,size_t n) override {
    return prepareWrite()?WiFiClientSecure::write(p,n):0;
  }
  int availableForWrite() override {
    return prepareWrite()?WiFiClientSecure::availableForWrite():0;
  }
  /** The last TLS error code (0: none). */
  int lastTlsError() { return getLastSSLError(); }
 private:
  /**
   * True when the time for the answer is over. The core reads the header
   * lines with a wait of its own for every byte; that wait then ends too.
   * connect() sets the wait again for the next request.
   */
  bool readingOver() {
    if(!expired())return false;
    setTimeout(0);
    return true;
  }
  bool prepareWrite() {
    return prepareHttpWrite(_owned,millis(),state_.start,state_.budget);
  }
  DeadlineState& state_;
};
/** Client without TLS and with a time limit for the whole request. */
class PlainDeadlineClient final : public TimedClient<WiFiClient> {
 public:
  using TimedClient::TimedClient;
  // HTTPClient connects on a clone.
  std::unique_ptr<WiFiClient> clone() const override {
    return std::unique_ptr<WiFiClient>(new PlainDeadlineClient(*this));
  }
  using WiFiClient::connect;
  int connect(const char* host,uint16_t port) override {
    const uint32_t started=millis();
    setTimeout(left());
    const bool ok=WiFiClient::connect(host,port);
    if(!state_.beginHttp(ok,started,millis()))return 0;
    setTimeout(state_.httpBudget);
    return ok;
  }
};
// BearSSL's error for a TLS record larger than the receive buffer.
constexpr int kTlsTooLarge=BR_ERR_TOO_LARGE;
static_assert(kWeatherUntrustedChain==BR_ERR_X509_NOT_TRUSTED,"Weather trust error binding");
static_assert(kPowerUntrustedChain==BR_ERR_X509_NOT_TRUSTED,"BearSSL trust error binding");
#endif

constexpr size_t kSummaryMax=StreamingSummary::kCap;
/**
 * The connection that a body comes from: with TLS from the source itself, or
 * without it from the Hub at home (fetchFromHub()).
 */
class BodyLink {
 public:
  BodyLink(WiFiClient& client,const DeadlineState& state,DeadlineClient* secure)
      : client_(client),state_(state),secure_(secure) {}
  bool expired() const { return uint32_t(millis()-state_.start)>=state_.budget; }
  int available() { return expired()?0:client_.available(); }
  bool connected() { return !expired()&&client_.connected(); }
  int read(uint8_t* p,size_t n) { return expired()?-1:client_.read(p,n); }
  /** The last TLS error code (0: none, or no TLS). */
  int lastTlsError() { return secure_?secure_->lastTlsError():0; }
 private:
  WiFiClient& client_;
  const DeadlineState& state_;
  DeadlineClient* secure_;
};
// The body taken from the connection in blocks: a TLS connection asked for
// every single byte is slow (MiniBlockReader.h).
using Blocks=BlockReader<BodyLink>;
using Framed=FramedReader<Blocks>;
/** A new block reader on the heap (the main stack is small), or nullptr. */
std::unique_ptr<Blocks> newBlocks(BodyLink& client) {
  return std::unique_ptr<Blocks>(new(std::nothrow) Blocks(client,[]() { delay(1); }));
}

/**
 * One way of reading the body of an HTTPS answer (fetchBody()).
 *
 * Each kind of answer has its own reader: a schedule summary, an alert or
 * target list, crypto prices, bank rates, or a small JSON body kept in a
 * buffer. fetchBody() does the connection, the checks of the headers and
 * the bookkeeping; the sink only reads the bytes.
 *
 * Every sink runs in its own function call, so only the active reader's
 * local variables are on the small main stack at a time.
 */
class BodySink {
 public:
  virtual ~BodySink()=default;
  /** Largest body this reader accepts, in bytes. */
  virtual size_t limit() const=0;
  /**
   * Read the whole body.
   *
   * @param client    the connection the body comes from
   * @param expected  Content-Length, or -1 for a chunked body
   * @param chunked   true for "Transfer-Encoding: chunked"
   * @return the number of body bytes on success, a negative number otherwise
   */
  virtual int consume(BodyLink& client,int expected,bool chunked)=0;
  /** Body bytes seen, also after a failure (for /api/status). */
  uint32_t seen() const { return seen_; }
  /** Short English reason used when consume() fails. */
  const char* failure() const { return failure_; }
  /** True when the panel had no memory to read the body. */
  bool outOfMemory() const { return outOfMemory_; }
 protected:
  explicit BodySink(const char* failure) : failure_(failure) {}
  /** The result of consume() when the panel has no memory for the body. */
  int noMemory(const char* reason) {
    failure_=reason;
    outOfMemory_=true;
    return -1;
  }
  uint32_t seen_=0;
  const char* failure_;
 private:
  bool outOfMemory_=false;
};

/**
 * Read the whole schedule summary from the network and check it.
 *
 * Every byte goes through a small streaming JSON checker, so the full
 * summary never has to be held in memory at once.
 */
class SummarySink final : public BodySink {
 public:
  explicit SummarySink(PowerSummary& out)
      : BodySink(PSTR("summary incomplete or invalid")), out_(out) {}
  size_t limit() const override { return kSummaryMax; }
  int consume(BodyLink& client,int expected,bool chunked) override {
    const std::unique_ptr<Blocks> blocks=newBlocks(client);
    // The parser lives on the heap: the main stack is small.
    const std::unique_ptr<StreamingSummary> parser(new(std::nothrow) StreamingSummary);
    if(!blocks||!parser)return noMemory(failure_);
    Framed framed(*blocks,expected,chunked,kSummaryMax);
    const bool ok=parse(framed,*parser);
    seen_=framed.bytes();
    return ok?int(seen_):-1;
  }
 private:
  bool parse(Framed& framed,StreamingSummary& parser) {
    for(int c=framed.next();c>=0;c=framed.next()){
      const char byte=char(c);
      if(!parser.feed(&byte,1))return false;
    }
    // The clock was checked before the request; the parser checks freshness.
    return framed.complete()&&parser.finish(int64_t(time(nullptr)),out_)&&out_.real;
  }
  PowerSummary& out_;
};

/**
 * Read an alert or target list with `Parser` (RegionalParser or
 * TargetScanner) while it streams in, without storing it.
 */
template<template<class> class Parser,class Out>
class ParserSink final : public BodySink {
 public:
  ParserSink(RegionalChoice selected,Out& out,size_t limit,const char* failure)
      : BodySink(failure),selected_(selected),out_(out),limit_(limit) {}
  size_t limit() const override { return limit_; }
  int consume(BodyLink& client,int expected,bool chunked) override {
    // On the heap: the main stack is small.
    std::unique_ptr<Reading> list(new(std::nothrow) Reading(client,expected,chunked,limit_));
    if(!list)return noMemory(failure_);
    list->parser.setChoice(selected_);
    const bool ok=list->parser.parse(selected_.region,out_)&&list->framed.complete();
    seen_=list->framed.bytes();
    return ok?int(seen_):-1;
  }
 private:
  // The body is taken from the connection in blocks. One byte at a time a
  // list of 40 KB (an alert in the whole country) took more than 4 seconds.
  struct Reading {
    Reading(BodyLink& client,int expected,bool chunked,size_t limit)
        : blocks(client,[]() { delay(1); }),framed(blocks,expected,chunked,limit),
          parser(framed) {}
    Blocks blocks;
    FramedReader<Blocks> framed;
    Parser<FramedReader<Blocks>> parser;
  };
  RegionalChoice selected_;
  Out& out_;
  size_t limit_;
};

#if USP_MINI_CRYPTO
/** Read crypto prices (MiniTickerStream.h) while they stream in. */
class TickerSink final : public BodySink {
 public:
  explicit TickerSink(CryptoRates& out)
      : BodySink(PSTR("ticker incomplete or invalid")),out_(out) {}
  size_t limit() const override { return kBodyMax; }
  int consume(BodyLink& client,int expected,bool chunked) override {
    using Stream=TickerStream<BodyLink>;
    static_assert(sizeof(Stream)<=384,"ticker memory budget exceeded");
    std::unique_ptr<Stream> data(new(std::nothrow) Stream(
        client,expected,chunked,[]() { delay(1); }));
    if(!data)return noMemory(PSTR("ticker allocation"));
    // serviceCrypto publishes its scratch only after fetchBody succeeds.
    const bool ok=data->readScratch(out_);
    seen_=data->bytes();
    return ok?int(seen_):-1;
  }
 private:
  CryptoRates& out_;
};
#endif  // USP_MINI_CRYPTO

#if USP_MINI_CURRENCY
/** Check a bank rates answer byte by byte (MiniCurrency.h), without storing it. */
class CurrencySink final : public BodySink {
 public:
  CurrencySink(CurrencySource source,std::unique_ptr<CurrencyScan>& scan)
      : BodySink(PSTR("rates incomplete or invalid")),source_(source),scan_(scan) {}
  size_t limit() const override { return kCurrencyBodyMax; }
  int consume(BodyLink& client,int expected,bool chunked) override {
    // Byte by byte the 8.5 KB of monobank took up to the whole time limit.
    const std::unique_ptr<Blocks> blocks=newBlocks(client);
    scan_.reset(new(std::nothrow) CurrencyScan(source_));
    if(!blocks||!scan_)return noMemory(PSTR("allocation"));
    Framed framed(*blocks,expected,chunked,kCurrencyBodyMax);
    for(int c=framed.next();c>=0;c=framed.next()){
      if(!scan_->feed(char(c))){
        // Another read could wait for a new chunk after a fatal parse error.
        seen_=framed.bytes();
        return -1;
      }
    }
    seen_=framed.bytes();
    return framed.complete()?int(seen_):-1;
  }
 private:
  CurrencySource source_;
  std::unique_ptr<CurrencyScan>& scan_;
};
#endif  // USP_MINI_CURRENCY

/**
 * Read a text with `Scan`: a part of the backup schedule (BackupNoteScan or
 * BackupPlanScan) or the report of alerts.in.ua (BallisticScan). The
 * download stops as soon as the scan has all it needs.
 */
template<class Scan> class ScanSink final : public BodySink {
 public:
  ScanSink(Scan& scan,const char* failure) : BodySink(failure),scan_(scan) {}
  size_t limit() const override { return Scan::kBytes; }
  int consume(BodyLink& client,int expected,bool chunked) override {
    Blocks blocks(client,[]() { delay(1); });
    FramedReader<Blocks> framed(blocks,expected,chunked,Scan::kBytes);
    bool valid=true;
    while(valid&&!scan_.done()){
      const int c=framed.next();
      if(c<0)break;
      valid=scan_.feed(char(c));
    }
    seen_=framed.bytes();
    return valid&&(scan_.done()||framed.complete())?int(seen_):-1;
  }
 private:
  Scan& scan_;
};

/**
 * Keep a small JSON body (at most kBodyMax bytes) in a buffer of its own
 * size, ended with a zero byte. The JSON is parsed later, after the TLS
 * connection is closed and its memory is free again.
 */
class BufferSink final : public BodySink {
 public:
  explicit BufferSink(std::unique_ptr<char[]>& body)
      : BodySink(PSTR("body incomplete")),body_(body) {}
  size_t limit() const override { return kBodyMax; }
  int consume(BodyLink& client,int expected,bool chunked) override {
    const size_t capacity=httpBodyCapacity(expected,chunked,kBodyMax);
    if(!capacity){failure_=PSTR("body framing");return -1;}
    body_.reset(new(std::nothrow) char[capacity+1]);
    const std::unique_ptr<Blocks> blocks=newBlocks(client);
    if(!body_||!blocks)return noMemory(PSTR("body allocation"));
    const int bytes=readHttpBody(*blocks,expected,chunked,body_.get(),capacity);
    seen_=bytes>0?uint32_t(bytes):0;
    if(bytes>0)body_[size_t(bytes)]=0;
    return bytes>0?bytes:-1;
  }
 private:
  std::unique_ptr<char[]>& body_;
};

/** What one HTTPS request asks for (fetchBody()). */
struct FetchRequest {
  const char* url;              // borrowed address, or nullptr for a one-shot URL
  TrustRef trust;               // list of trusted certificates
  uint16_t rx;                  // TLS receive buffer, bytes
  SessionCache* session;        // optional saved TLS session of this server
  uint16_t handshakeMs{kHandshakeMs};   // connection and handshake limit
  uint16_t httpMs{kHttpMs};             // limit for the answer itself
  uint32_t maxAgeSec=15;        // a cached answer older than this is refused
  TlsGateReceipt* admission=nullptr;   // memory check details, or nullptr
  std::unique_ptr<char[]>* ownedUrl=nullptr;  // consumed by sendGet()
  const char* range=nullptr;    // part of a file to ask for ("bytes=0-99"), or
                                // nullptr for all of it
  FileVersion* version=nullptr; // with a range: the version of the file that
                                // the part must come from
  bool alertPoll=false;         // the alert check itself: with the short list it
                                // starts with less free memory (admitTls())
  char* tag=nullptr;            // kListTagSize characters: the mark ("ETag") of the
                                // list the panel already has, "" for none. The
                                // answer may then be 304, "not changed", without
                                // a body. After 200 it is the mark of the new list.
  bool dated=false;             // the mark is the time of the last change
                                // ("Last-Modified") instead of an "ETag", in
                                // kDateMarkSize characters
  bool rsaOnly=false;           // ESP8266: ask the server for its RSA certificate
  uint32_t hubAgeSec=0;         // the Hub at home may give an answer that the
                                // source gave so long ago (MiniHub.h); 0: never
  bool ageNeeded=false;         // an answer that does not say its age is refused
};

// Free memory beyond the need of a download that lets the connection to
// AIDA64 stay open meanwhile (ESP8266): what it can fill, and 1 KB more.
constexpr uint32_t kAida64Room=3072;

/** Where one HTTPS request reports its outcome (fetchBody()). */
struct FetchReport {
  FetchDiag& diag;
  const char*& error;           // "" or a short English reason
  bool& tooLarge;               // a TLS record did not fit the receive buffer
};

/**
 * Check that there is enough memory for the TLS handshake, before and
 * after the trusted certificates are loaded into `roots` (ESP8266 only).
 *
 * @return true when the handshake may start
 */
bool admitTls(const FetchRequest& rq,TlsRoots& roots,const char*& error) {
  // Trust objects use heap too: they are built after a first, stricter check.
  uint32_t rx=rq.rx;
#if USP_MINI_MONO_IRAM
  if (rq.url == kMonoUrl) {
    // Keep the normal 4 KiB DRAM allowance, both trust checks and the
    // Wi-Fi reserve. Charge the full large record separately to IRAM.
    if (!monoHasRoom(rq.rx)) {
      error=PSTR("monobank IRAM before trust");
      return false;
    }
    rx=4096;
  }
#endif
  const uint32_t blockNeed=tlsBlockNeed(rx);
#if defined(ARDUINO_ARCH_ESP8266)
  // The short lists of the alert servers (two certificates for NEPTUN, one
  // for the others) need less room before they are loaded. The alert
  // check itself needs less after that too; the target list and the alert
  // map use the same list and wait for more memory (TlsGate.h).
  const bool shortList=rq.trust==kAlertGoogleRoots||
      (rq.alertPoll&&(rq.trust==kWeatherX1||rq.trust==kGoogleRsaRoot));
  const uint32_t margin=shortList&&rq.alertPoll?kTlsPollTrustMargin:kTlsTrustMargin;
#else
  const bool shortList=false;
#endif
  const uint32_t trustHeap=tlsTrustHeap(shortList,rq.alertPoll);
  const bool preReady=tlsHeapReady(rx+trustHeap,blockNeed);
  if(rq.admission){
    const auto& g=tlsGateStats();
    rq.admission->before(g.free,g.block,tlsFreeNeed(rx,trustHeap),blockNeed);
  }
  if(!preReady){error=PSTR("TLS heap before trust");return false;}
#if defined(ARDUINO_ARCH_ESP8266)
  const uint32_t reserve=TLS_HANDSHAKE_COST+WifiReserveFreeHeap;
  const auto count=roots.load(rq.trust);
  if(!count){
    if(rq.admission)rq.admission->after(ESP.getFreeHeap(),platformMaxFreeBlock(),
                                        rx+margin+reserve,0);
    error=PSTR("trust anchors unavailable");return false;
  }
  const bool postReady=tlsHeapReady(rx+margin,blockNeed);
  if(rq.admission){
    const auto& g=tlsGateStats();
    rq.admission->after(g.free,g.block,rx+margin+reserve,count);
  }
  if(!postReady){error=PSTR("TLS heap after trust");return false;}
#if USP_MINI_MONO_IRAM
  if (rq.url == kMonoUrl && !monoHasRoom(rq.rx)) {
    error=PSTR("monobank IRAM after trust");
    return false;
  }
#endif
#else
  (void)roots;
#endif
  if(rq.admission)rq.admission->admit();
  return true;
}

#if defined(ARDUINO_ARCH_ESP8266)
// The ciphers offered to a server, the best first: the order of the library
// without the ones the firmware leaves out (3DES, CCM) and those for a fixed
// server key (tools/leave_out_unused.py). A cipher may stand here only while
// its code is in the firmware: tests/test_leave_out_unused.py checks that.
constexpr uint16_t kCiphers[] PROGMEM={
  BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
  BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
  BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
  BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
  BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
  BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
  BR_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA256,
  BR_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256,
  BR_TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA384,
  BR_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA384,
  BR_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA,
  BR_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA,
  BR_TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA,
  BR_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA,
  BR_TLS_RSA_WITH_AES_128_GCM_SHA256,
  BR_TLS_RSA_WITH_AES_256_GCM_SHA384,
  BR_TLS_RSA_WITH_AES_128_CBC_SHA256,
  BR_TLS_RSA_WITH_AES_256_CBC_SHA256,
  BR_TLS_RSA_WITH_AES_128_CBC_SHA,
  BR_TLS_RSA_WITH_AES_256_CBC_SHA};
// The ciphers of FetchRequest::rsaOnly. A server that also has a P-384
// certificate then sends the RSA one, which the chip checks much faster.
constexpr uint16_t kRsaCiphers[] PROGMEM={BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
                                          BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256};
#endif
/**
 * Give the TLS client its certificates, ciphers, saved session and buffer
 * sizes. False: no memory for the ciphers, the request must not start.
 */
bool setupClient(DeadlineClient& client,const FetchRequest& rq,TlsRoots& roots) {
#if defined(ARDUINO_ARCH_ESP32)
  // mbedTLS reads the certificate list itself and checks the dates against
  // the system clock (synced before); the receive buffer size is fixed.
  client.setCACert(rq.trust);
  (void)roots;
#else
  client.setTrustAnchors(roots.list());
  if(!(rq.rsaOnly?client.setCiphers(kRsaCiphers,sizeof(kRsaCiphers)/sizeof(kRsaCiphers[0]))
                 :client.setCiphers(kCiphers,sizeof(kCiphers)/sizeof(kCiphers[0]))))return false;
  if(rq.session)client.setSession(rq.session->get());
  client.setX509Time(time(nullptr));
  client.setBufferSizes(rq.rx,512);
#endif
  client.setTimeout(rq.handshakeMs);
  return true;
}

class FetchHttp final : public HTTPClient {
 public:
  bool prepareHeaders(const FetchRequest& rq) {
    const char* const range=rq.range;
    const char* const tag=rq.tag;
    if(tag&&!rq.dated) { ageKey_="X-Snapshot-Age"; ageFraction_=true; }
    ageNeeded_=rq.ageNeeded;
    markKey_=rq.dated?"Last-Modified":"ETag";
    // The last two are needed for a part of a file (partError()) and for a
    // list with a mark (FetchRequest::tag).
    const char* keys[]={ageKey_,"Transfer-Encoding","Content-Encoding","Content-Range",markKey_};
    collectHeaders(keys,range||tag?5:3);
    if(tag&&tag[0])addHeader(rq.dated?F("If-Modified-Since"):F("If-None-Match"),tag);
#if defined(ARDUINO_ARCH_ESP8266)
    // One GET per client. Core 3.1.2 appends _headers verbatim and adds
    // the final blank line. Avoid temporary Strings for both fixed fields.
    return _headers.concat(F("Accept: application/json\r\nCache-Control: no-cache\r\n"))&&
           (!range||(_headers.concat(F("Range: "))&&_headers.concat(FPSTR(range))&&
                     _headers.concat(F("\r\n"))));
#else
    addHeader("Accept","application/json");
    addHeader("Cache-Control","no-cache");
    if(range)addHeader("Range",range);
    return true;
#endif
  }
#if defined(ARDUINO_ARCH_ESP8266)
  // Core 3.1.2 stores fields in registration order. References are valid
  // only until releaseFields(), called after validation and before streaming.
  bool ageOk(uint32_t limit) const {
    if (!_currentHeaders || _headerKeysCount < 3) return false;
    const String& age=_currentHeaders[0].value;
    return (!ageNeeded_&&age.isEmpty()) || ageAcceptable(age.c_str(),limit,ageFraction_);
  }
  const String& transfer() const { return _currentHeaders[1].value; }
  const String& encoding() const { return _currentHeaders[2].value; }
  // Only after a request for a part of a file or for a list with a mark.
  const String& contentRange() const { return _currentHeaders[3].value; }
  const String& etag() const { return _currentHeaders[4].value; }
  void releaseFields() {
    _headerKeysCount=0;
    _currentHeaders.reset();
    // One-shot GET, redirects complete. Core 3.1.2 clear() retains capacity.
    // Assigning a null C string frees the buffer and restores inline storage.
    constexpr const char* release = nullptr;
    _headers = release;
    _uri = release;
    _userAgent = release;
  }
#else
  bool ageOk(uint32_t limit) {
    return (!ageNeeded_&&!hasHeader(ageKey_)) || ageAcceptable(header(ageKey_).c_str(),limit,ageFraction_);
  }
  String transfer() { return header("Transfer-Encoding"); }
  String encoding() { return header("Content-Encoding"); }
  String contentRange() { return header("Content-Range"); }
  String etag() { return header(markKey_); }
  void releaseFields() {}
#endif
 private:
  const char* ageKey_="Age";   // the header with the age of the answer
  bool ageFraction_=false;     // that age may have a fraction: "12.7"
  bool ageNeeded_=false;       // an answer without that header is refused
  const char* markKey_="ETag"; // the header with the mark of the list
};

/**
 * Check that the answer is the part of the file that was asked for, and
 * from the same version of the file as the parts before it.
 *
 * @param length  Content-Length of the answer, -1 when there is none
 * @return "" when it is, else a short English reason
 */
const char* partError(FetchHttp& http,const FetchRequest& rq,int length) {
  if(!samePart(rq.range,http.contentRange().c_str(),length))return PSTR("wrong part of the file");
  if(!rq.version||rq.version->accept(http.etag().c_str()))return "";
  return rq.version->changed()?PSTR("file changed between its parts"):PSTR("file version unknown");
}

/**
 * Check the answer's headers: its age, its size and how the body is framed.
 * For a part of a file also which part it is (partError()).
 *
 * @param limit     largest body accepted
 * @param expected  gets Content-Length (-1 for a chunked body)
 * @param chunked   gets true for a chunked body
 * @return true when the body can be read
 */
bool checkHeaders(FetchHttp& http,const FetchRequest& rq,size_t limit,
                  int& expected,bool& chunked,const char*& error) {
  expected=http.getSize();
  // A cached answer older than maxAgeSec seconds is refused.
  if(!http.ageOk(rq.maxAgeSec)||expected>int(limit)){
    error=PSTR("stale or oversized");return false;
  }
  bool unsupportedTransfer;
  {
    const String& transfer=http.transfer();
    chunked=transfer.equalsIgnoreCase("chunked");
    unsupportedTransfer=!transfer.isEmpty()&&!chunked;
  }
  const String& encoding=http.encoding();
  if((!encoding.isEmpty()&&!encoding.equalsIgnoreCase("identity"))||
     unsupportedTransfer||(chunked?expected>=0:expected<=0)){
    error=PSTR("unsupported body framing");return false;
  }
  if(rq.tag) {
    const size_t room=rq.dated?kDateMarkSize:kListTagSize;
    strlcpy(rq.tag,http.etag().length()<room?http.etag().c_str():"",room);
  }
  if(!rq.range)return true;
  error=partError(http,rq,expected);
  return textEmpty(error);
}

/** Short English reason for a failed GET (HTTP code or transport). */
const char* getError(int status,bool expired) {
  if(status==429)return PSTR("rate limited");
  if(status==403)return PSTR("access denied");
  if(expired)return PSTR("request deadline");
  return status<0?PSTR("HTTP transport"):PSTR("HTTP status");
}

/** The settings that all requests share. */
void setupHttp(FetchHttp& http,uint16_t waitMs) {
  http.setTimeout(waitMs);
  http.useHTTP10(false);
  http.setReuse(false);
  http.setUserAgent("USP-Mini/" FW_VERSION);
}

/** Send the GET request; true when the answer is HTTP 200 in time (206 for
 *  a part of a file, also 304 for a list that the panel already has). */
bool sendGet(FetchHttp& http,DeadlineClient& client,const FetchRequest& rq,
             const FetchReport& out) {
  setupHttp(http,rq.httpMs);
  // The address may be in flash (USP_FLASH) or in RAM: FPSTR() lets the
  // String copy read both.
  const char* address=rq.ownedUrl?rq.ownedUrl->get():rq.url;
  const bool ready=address&&http.begin(client,String(FPSTR(address)));
  // begin() copies the host and URI. Free the source before GET starts TLS.
  if(rq.ownedUrl)rq.ownedUrl->reset();
  if(!ready){out.error=PSTR("HTTP begin");return false;}
  if(!http.prepareHeaders(rq)){out.error=PSTR("HTTP headers");return false;}
  out.diag.status=http.GET();
  out.diag.handshakeMs=client.handshakeMs();
  out.diag.tls=client.lastTlsError();
  const int good=rq.range?HTTP_CODE_PARTIAL_CONTENT:HTTP_CODE_OK;
  const bool same=out.diag.status==HTTP_CODE_NOT_MODIFIED&&rq.tag&&rq.tag[0];
  if((out.diag.status==good||same)&&!client.expired())return true;
  out.tooLarge=out.diag.status<0&&out.diag.tls==kTlsTooLarge;
  out.error=getError(out.diag.status,client.expired());
  return false;
}

/** Read the body with `sink` and note the result in the report. */
bool readBody(BodySink& sink,BodyLink& client,int expected,bool chunked,
              const FetchReport& out) {
  const int result=sink.consume(client,expected,chunked);
  const bool ok=result>=0&&!client.expired();
  const uint32_t seen=sink.seen();
  out.diag.bodyBytes=uint16_t(seen>0xFFFF?0xFFFF:seen);
  out.diag.bodyResult=ok?result:-1;
  out.diag.tls=client.lastTlsError();
  out.tooLarge=out.diag.tls==kTlsTooLarge;
  // "" after a good body: a caller that has its own checks sets its error later.
  out.error=ok?"":sink.failure();
  return ok;
}

// All requests of the panel report here (MiniLinkWatch.h).
LinkWatch g_linkWatch;
FailSteps g_failSteps;   // and the failed ones here (MiniFailSteps.h)

/** Note what a request says about the connection. The other
 *  requests to NEPTUN are left out: they are no second way. */
void noteLink(const FetchRequest& rq,const FetchDiag& diag,bool expired) {
#if USP_MINI_TARGETS
  if(!rq.alertPoll&&(rq.url==kRegionalUrl||rq.url==kTargetsUrl))return;
#endif
  g_linkWatch.note(rq.alertPoll?LinkWay::Alert:LinkWay::Internet,
                   linkAnswer(diag.status,diag.tls,expired),millis());
}

/** What follows a good GET: the body, or for 304 ("not changed") only the
 *  age of the list that the panel already has. */
bool readAnswer(FetchHttp& http,const FetchRequest& rq,BodySink& sink,
                BodyLink& client,const FetchReport& out) {
  if(out.diag.status==HTTP_CODE_NOT_MODIFIED) {
    const bool recent=http.ageOk(rq.maxAgeSec);
    out.error=recent?"":PSTR("stale or oversized");
    out.diag.bodyBytes=0;
    http.end();
    return recent;
  }
  int expected=0;
  bool chunked=false;
  if(!checkHeaders(http,rq,sink.limit(),expected,chunked,out.error))return false;
  http.releaseFields();
  const bool ok=readBody(sink,client,expected,chunked,out);
  http.end();
  return ok;
}

/** The address at the Hub for a public one; empty without memory for it. */
String hubUrl(const FetchRequest& rq) {
  const char* const source=rq.ownedUrl?rq.ownedUrl->get():rq.url;
  String address;
  if(!source)return address;
  const String wanted(FPSTR(source));   // in flash or in RAM, as in sendGet()
  const size_t size=sizeof("http:///load/")+kHubSize+wanted.length();
  if(wanted.length()<=kHttpsSize||!address.reserve(size))return address;
  address=F("http://");
  address+=hubState().address();
  address+=F("/load/");
  address+=wanted.c_str()+kHttpsSize;
  return address;
}

/**
 * Ask the Hub at home for an answer that it has loaded for all panels.
 *
 * Without TLS and with short time limits. Everything else about the answer is
 * checked as if it came from the source. A Hub that does not work is left
 * alone for some minutes; HTTP 503 only says that it has no fresh answer.
 *
 * @return true when the whole body came. After false the caller asks the
 *         source, unless `sink` has already begun to read.
 */
bool fetchFromHub(const FetchRequest& rq,BodySink& sink,const FetchReport& out) {
  const String address=hubUrl(rq);
  if(address.isEmpty())return false;
  FetchRequest limited=rq;
  limited.maxAgeSec=rq.hubAgeSec;
  limited.ageNeeded=true;   // only the Hub knows how old its answer is
  DeadlineState limits;
  limits.budget=kHubConnectMs;
  limits.httpBudget=kHubAnswerMs;
  PlainDeadlineClient client(limits);
  FetchHttp http;
  setupHttp(http,kHubAnswerMs);
  if(!http.begin(client,address)||!http.prepareHeaders(limited))return false;
  out.diag.status=http.GET();
  out.diag.tls=0;
  bool ok=false;
  if(out.diag.status==(rq.range?HTTP_CODE_PARTIAL_CONTENT:HTTP_CODE_OK)){
    // On the ESP8266 the connection belongs to the clone in `http`.
    WiFiClient* const stream=http.getStreamPtr();
    BodyLink link(stream?*stream:client,limits,nullptr);
    ok=stream&&readAnswer(http,limited,sink,link,out);
  }
  hubState().note(ok,out.diag.status,millis());
  return ok;
}

/**
 * Fetch one HTTPS answer and hand its body to `sink`.
 *
 * For an answer that the Hub at home may give, the Hub is asked first.
 * The request starts only with a synced clock and enough free memory
 * (admitTls()). Certificate and host name checks always stay on.
 *
 * @return true when the whole, valid body came before the deadline, or the
 *         answer 304: the list has not changed (FetchRequest::tag)
 */
bool fetchBody(const FetchRequest& rq,BodySink& sink,const FetchReport& out) {
  out.diag.status=0;
  out.tooLarge=false;
  if(!netConnected()||!clockSynced()){
    g_failSteps.note(netConnected()?FailStep::PutOff:FailStep::Wifi);
    out.error=PSTR("wifi or NTP");return false;
  }
  uint32_t spentMs=0;
  if(rq.hubAgeSec&&hubState().ready(millis())){
    const uint32_t started=millis();
    if(fetchFromHub(rq,sink,out))return true;
    if(sink.seen()){   // a reader cannot begin again: the next request can
      g_failSteps.note(FailStep::Answer);
      return false;
    }
    spentMs=millis()-started;
  }
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_AIDA64
  // The PC goes on sending while a download runs, and nobody reads it then:
  // up to 2 KB wait in memory. The requests with the short certificate list
  // (alerts, targets, map) come too often to close the connection each time.
  if(rq.trust!=kAlertGoogleRoots&&!rq.alertPoll)aida64MakeWay(tlsFreeNeed(rq.rx)+kAida64Room);
#endif
  TlsRoots roots;
  if(!admitTls(rq,roots,out.error)){g_failSteps.note(FailStep::PutOff);return false;}
  DeadlineState deadline;
#if USP_MINI_MONO_IRAM
  if (rq.url == kMonoUrl) deadline.monoRx=rq.rx;
#endif
  // Both requests together take no longer than one: the alert check waits.
  deadline.budget=rq.handshakeMs>spentMs?rq.handshakeMs-spentMs:0;
  deadline.httpBudget=rq.httpMs;
  DeadlineClient client(deadline);
  if(!setupClient(client,rq,roots)){
    out.error=PSTR("TLS heap for ciphers");g_failSteps.note(FailStep::PutOff);return false;
  }
  FetchHttp http;
  const bool got=sendGet(http,client,rq,out);
  // The time can run out in the middle of any answer.
  const bool good=got||client.expired();
  BodyLink link(client,deadline,&client);
  const bool ok=got&&readAnswer(http,rq,sink,link,out);
  noteLink(rq,out.diag,client.expired());
  if(!ok)g_failSteps.note(sink.outOfMemory()?FailStep::PutOff:
      failStep(netConnected(),deadline.step,out.diag.status,good,out.diag.tls));
  return ok;
}

#if USP_MINI_DIAG_REPORTS
/** The body of a request: the report from its file, or the number of the
 *  panel whose data the server deletes. */
int postDiag(HTTPClient& http,MiniDiag::Job job) {
  if(job==MiniDiag::Job::Forget){
    char id[33];
    diagHex(miniDiag.state().id,id);
    return http.sendRequest("POST",reinterpret_cast<const uint8_t*>(id),sizeof(id)-1);
  }
  File file=LittleFS.open(USP_DIAG_REPORT_FILE,"r");
  return file?http.sendRequest("POST",&file,file.size()):0;
}

/**
 * Send one request of the diagnostic firmware. It follows the same rules as
 * a download (fetchBody()): the checks of the clock and of the memory, the
 * certificate of the server and the time limits. Its result is not counted
 * among the failed downloads or in the watch of the connection, so the
 * reports do not change what they measure.
 */
__attribute__((noinline)) void sendDiag(const FetchRequest& rq,MiniDiag::Job job,const FetchReport& out) {
  if(!netConnected()||!clockSynced())return;
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_AIDA64
  aida64MakeWay(tlsFreeNeed(rq.rx)+kAida64Room);   // as in fetchBody()
#endif
  TlsRoots roots;
  if(!admitTls(rq,roots,out.error))return;
  DeadlineState deadline;
  deadline.budget=rq.handshakeMs;
  deadline.httpBudget=rq.httpMs;
  DeadlineClient client(deadline);
  if(!setupClient(client,rq,roots)){out.error=PSTR("TLS heap for ciphers");return;}
  HTTPClient http;
  http.setTimeout(rq.httpMs);
  http.setReuse(false);
  http.setUserAgent("USP-Mini/" FW_VERSION);
  if(!http.begin(client,String(FPSTR(rq.url))))return;
  char key[33];
  diagHex(miniDiag.state().key,key);
  http.addHeader(F("Authorization"),String(F("Bearer "))+key);
  out.diag.status=postDiag(http,job);
  out.diag.tls=client.lastTlsError();
  out.tooLarge=out.diag.status<0&&out.diag.tls==kTlsTooLarge;
  http.end();
}
#endif  // USP_MINI_DIAG_REPORTS

#if USP_MINI_SHELLY
// HTTP/1.0 requests do not guarantee an identity-encoded response.
class ShellyHTTPClient : public HTTPClient {
 public:
  bool identityBody() const {return _transferEncoding==HTTPC_TE_IDENTITY;}
};
struct ShellyTiming {
  static uint32_t now(){return millis();}
  static void idle(){delay(1);}
};
// Reads the answer byte by byte; the voltages go to `out` only when the
// whole answer came in time.
static inline __attribute__((always_inline)) bool parseShellyBody(
    WiFiClient& client,int length,ShellyType type,ShellyStatus& out,
    const char*& error) {
  ShellyCompactReader<WiFiClient,ShellyTiming> reader(
      client,length,kShellyTimeoutMs);
  if(!reader.valid()){error=PSTR("body framing");return false;}
  ShellyScan scan(type);
  while(!scan.closed()){
    const int c=reader.read();
    if(c<0||!scan.feed(char(c))){error=PSTR("body incomplete");return false;}
  }
  if(!reader.finish()){error=PSTR("body incomplete");return false;}
  if(!scan.result(out)){error=PSTR("no voltage in the answer");return false;}
  error="";return true;
}
/**
 * Ask the Shelly for its status over plain HTTP and read the voltages.
 *
 * Only the voltage fields are kept from the answer (ShellyScan). The short
 * timeout keeps a switched-off Shelly from holding the panel.
 */
bool fetchShelly(const char* url,ShellyType type,ShellyStatus& out,
                 const char*& error) {
  WiFiClient client;
  client.setTimeout(kShellyTimeoutMs);
  ShellyHTTPClient http;
  http.setTimeout(kShellyTimeoutMs);
  http.setReuse(false);
  http.useHTTP10(true);   // a plain body, never chunked
  if(!http.begin(client,url)){error=PSTR("HTTP begin");return false;}
  const int status=http.GET();
  if(status!=HTTP_CODE_OK){
    error=status==401?PSTR("Shelly asks for a password"):status<0?PSTR("Shelly not reachable"):PSTR("HTTP status");
    http.end();return false;
  }
  if(http.getSize()>int(kShellyBodyMax)){error=PSTR("answer too large");http.end();return false;}
  if(!http.identityBody()){error=PSTR("body framing");http.end();return false;}
  const bool ok=parseShellyBody(http.getStream(),http.getSize(),type,out,error);
  http.end();
  return ok;
}
#endif  // USP_MINI_SHELLY

#if USP_MINI_POWER
/**
 * Send one SvitloBot request over plain HTTP (no encryption: it costs no TLS
 * memory, the same way the ESPHome SvitloBot firmware works on the ESP8266).
 *
 * @param key    channel key
 * @param off    send a power loss notification instead of a ping
 * @param status gets the HTTP code, or a negative number when the service
 *               was not reached
 * @param error  gets "" on success, otherwise a short English reason
 * @return true when the service answered 200
 */
inline __attribute__((always_inline)) bool fetchSvitlobot(const char* key,bool off,int& status,const char*& error) {
  // The formatting buffer and HTTP client never need to coexist.
  String address;
  {
    char url[svitlobotUrlCapacity(kSvitlobotModel, FW_VERSION)];
    if(!svitlobotUrl(key,off,platformChipId(),kSvitlobotModel,FW_VERSION,url,sizeof(url))
       || !address.concat(url)){
      status=0;error=PSTR("SvitloBot address");return false;
    }
  }
#if defined(ARDUINO_ARCH_ESP32)
  DeadlineState limits;
  limits.budget=kSvitlobotTimeoutMs;       // the address and the connection
  limits.httpBudget=kSvitlobotTimeoutMs;   // the answer
  PlainDeadlineClient client(limits);
#else
  WiFiClient client;
#endif
  client.setTimeout(kSvitlobotTimeoutMs);
  HTTPClient http;
  http.setTimeout(kSvitlobotTimeoutMs);
  http.setReuse(false);
  http.useHTTP10(true);   // a plain answer, never chunked
  http.setUserAgent("USP-Mini/" FW_VERSION);
  // Move the URL to a temporary so it is released before GET.
  if(!http.begin(client,String(std::move(address)))){
    status=0;error=PSTR("HTTP begin");return false;
  }
  status=http.GET();
  http.end();   // the answer itself is not needed
  if(status==HTTP_CODE_OK){error="";return true;}
  error=status==429?PSTR("too many requests (another device pings this channel?)"):
        status==400||status==403||status==404?PSTR("rejected: check the channel key"):
        status<0?PSTR("SvitloBot not reachable"):PSTR("HTTP status");
  return false;
}

#endif  // USP_MINI_POWER
/** Give a request the short time limits of a power schedule request. */
void useShortDeadline(FetchRequest& rq) {
  rq.handshakeMs=uint16_t{kPowerHandshakeMs};
  rq.httpMs=uint16_t{kPowerHttpMs};
}

/**
 * Fetch a small JSON answer (at most kBodyMax bytes) into `result`.
 *
 * The TLS connection is closed and its memory freed before the JSON parser
 * takes its own memory. A failed request forgets the saved TLS session.
 */
bool fetch(const FetchRequest& rq,JsonDocument& result,const FetchReport& out) {
  out.diag=FetchDiag{};
  out.diag.rx=rq.rx;
  const uint32_t start=millis();
  std::unique_ptr<char[]> body;
  BufferSink sink(body);
  const bool ok=fetchBody(rq,sink,out);
  out.diag.elapsedMs=millis()-start;
  if(!ok){if(rq.session)rq.session->clear();return false;}
  const DeserializationError bad=readJson(result,body.get(),sink.seen());
  if(bad){
    // fetchBody() counted no failure: the whole body came.
    const bool noMemory=bad==DeserializationError::NoMemory;
    g_failSteps.note(noMemory?FailStep::PutOff:FailStep::Answer);
    out.error=noMemory?PSTR("JSON allocation"):PSTR("invalid JSON");
    return false;
  }
  out.error="";
  return true;
}

/** The certificates for the next request to raw.githubusercontent.com. */
TrustRef dataFileRoots(const DataFileTrustPolicy& choice) {
#if defined(ARDUINO_ARCH_ESP8266)
  if(choice.profile()==WeatherTrustProfile::X1)return kWeatherX1;
#else
  (void)choice;
#endif
  return kWeatherRoots;
}

/**
 * Download one small file of this project's own data branches (the fuel
 * prices, the sports calendar) from raw.githubusercontent.com, the server
 * of the list of new versions. One request in hours: no saved TLS session.
 *
 * @param url       address of the file.
 * @param maxAgeSec a copy kept by GitHub's cache up to this age is good.
 * @param rx        TLS receive buffer; grows when a record did not fit.
 * @param doc       the file, read as JSON, after a good answer.
 * @param error     "" after a good answer, else a short English reason.
 * @param status    HTTP code, negative for a transport error.
 * @param choice    which certificates to load on the ESP8266, updated
 *                  after the request: only ISRG Root X1 (the root of
 *                  raw.githubusercontent.com today, about 1.8 KB less
 *                  memory during the request than the full list), and the
 *                  full list for the one request after a chain X1
 *                  cannot check (DataFileTrustPolicy).
 * @return true when the file came and is valid JSON.
 */
__attribute__((noinline)) bool fetchDataFile(const char* url,uint32_t maxAgeSec,uint16_t& rx,
                                             JsonDocument& doc,const char*& error,int& status,
                                             DataFileTrustPolicy& choice) {
  FetchDiag diag;
  bool tooLarge=false;
  FetchRequest rq{url,dataFileRoots(choice),rx,nullptr};
  useShortDeadline(rq);
  rq.maxAgeSec=maxAgeSec;
  const bool ok=fetch(rq,doc,FetchReport{diag,error,tooLarge});
  status=diag.status;
#if defined(ARDUINO_ARCH_ESP8266)
  choice.finish(status,diag.tls);
#else
  (void)choice;
#endif
  rx=nextRx(rx,tooLarge);
  return ok;
}
}  // namespace

/** The backup source of the outage schedule (MiniPowerBackup.h). */
struct PowerBackup {
  char region[kBackupRegionSize]{};   // name of the file, "" when there is none
  FetchDiag diag;                     // the last request
  const char* error="";               // "" or a short English reason
  DataFileTrustPolicy trust;
  FileVersion version;                // all parts must be of the same one
  uint16_t rx=4096;
  bool emergency=false;               // the operator's message says so
};
struct PowerRuntime {
  PowerSnapshot snapshot;
  PowerSummary summary;
  PowerPoll poll;
  SessionCache session;
  FetchDiag diag;
  TlsAdmission admission;
#if defined(ARDUINO_ARCH_ESP8266)
  PowerTrustPolicy trustPolicy;
#endif
  char op[41]{},group[13]{};
  uint16_t rx=4096;
  bool noPlan=false;   // the last good answer had no plan for today
#if USP_MINI_POWER
  PowerBackup backup;
#endif
};
MiniClient miniClient;

const char* alertName(Alert state) {
  switch (state) {
    case Alert::Clear: return "clear";
    case Alert::Active: return "active";
    case Alert::StaleActive: return "stale-active";
    default: return "unknown";
  }
}

void MiniClient::setAlertRegion(uint16_t region) {
  if(region==alertRegion() || !regional_.select(region))return;
  resetAlerts(PSTR("region changed"));
}
void MiniClient::setAlertDistrict(const char* key,const char* name) {
  if(!key)key="";
  strlcpy(alertDistrictName_,name?name:"",sizeof(alertDistrictName_));
  if(!strcmp(key,alertDistrict_))return;
  strlcpy(alertDistrict_,key,sizeof(alertDistrict_));
  regional_.clear();   // reports about the old place no longer count
  resetAlerts(PSTR("district changed"));
}
void MiniClient::setAlertsEnabled(bool enabled) {
  // When alerts come back on, an old alert from before must not flash on
  // the screen, so everything known about alerts is forgotten.
  if(enabled && !alertsEnabled_) {
    regional_.clear();
    resetAlerts(PSTR("alerts switched on"));
  }
  alertsEnabled_=enabled;
}
void MiniClient::resetAlerts(const char* reason) {
  alerts_=AlertState{};
  alertTried_=false;
  alertRetry_=AlertRetry{};   // the new place starts with the short pauses
  alertRx_=4096;
  alertSession.clear();
  if(!regionalMode())source_.reset(AlertServer::Kyiv,AlertServer::Siren);
  else source_.reset(alertDistrict_[0]&&!sirenDistrict(alertRegion(),alertDistrict_)
                         ?AlertServer::Neptun:AlertServer::Siren,AlertServer::Neptun);
  sirenTag_[0]=0;
  alertDiag_=FetchDiag{};
  alertError_=reason;
  alertSuccess_.forget();   // an answer about the old place no longer counts
#if USP_MINI_ALERT_RELAY
  if(relay_)*relay_=RelayVoice{};
#endif
  alertSkip_.placeChanged();
  g_linkWatch.forget();
#if USP_MINI_TARGETS
  forgetTargets();
  ballistic_.forget();
#endif
}
const LinkWatch& MiniClient::linkWatch() { return g_linkWatch; }
const FailSteps& MiniClient::failSteps() { return g_failSteps; }
RegionalDisplay MiniClient::ownDisplay() const {
  const uint32_t now=millis();
  const bool online=netConnected() && clockSynced();
  return regionalMode()?regional_.state(now,online):displayOf(alerts_.state(now,online));
}
// The state of the place watched: of its own source and, when there is one,
// of the alert relay (RelayVoice in MiniAlertRelay.h).
RegionalDisplay MiniClient::regionalDisplay() const {
  const RegionalDisplay own=ownDisplay();
#if USP_MINI_ALERT_RELAY
  if(relay_)return relay_->join(own,millis(),netConnected() && clockSynced());
#endif
  return own;
}
uint8_t MiniClient::threats() const {
  if(!alertsEnabled_)return 0;
  if(!regionalMode()) {
#if USP_MINI_TARGETS
    if(ballistic_.found())return alerts_.threats()|Ballistic;
#endif
    return alerts_.threats();
  }
#if USP_MINI_TARGETS
  // Kinds of targets inside the region, while its alert is reported and
  // the target list is recent. 0: the cause is not known.
  if(targetsRecent()&&regionalDisplay()==RegionalDisplay::ReportedActive)return targets_;
#endif
  return 0;
}
bool MiniClient::regionalReported() const {
  const auto state=regionalDisplay();
  return state==RegionalDisplay::ReportedActive ||
         state==RegionalDisplay::ReportedWarning;
}
// The last good target list is recent enough to colour or name the alert.
bool MiniClient::targetsRecent() const {
#if USP_MINI_TARGETS
  return targetsKnown_&&uint32_t(millis()-targetsGood_)<kTargetsFreshMs;
#else
  return false;
#endif
}
// The target list may colour the screen: a recent list during a reported
// NEPTUN alert (either level).
bool MiniClient::targetsUsable() const {
  return alertsEnabled_&&regionalMode()&&targetsRecent()&&regionalReported();
}
#if USP_MINI_NEAREST
const NearestTarget* MiniClient::nearestTarget() const {
  return nearest_.kind&&targetsUsable()?&nearest_:nullptr;
}
#endif
uint8_t MiniClient::colourTargets() const {
#if USP_MINI_TARGETS
  if(targetsUsable())return targets_;
#endif
  return 0;
}
// Missiles without a region count until a list read after their minute
// shows them still without a region. A late or failed read keeps them
// counted (the screen does not turn yellow on old data).
uint8_t MiniClient::unplacedThreats() const {
#if USP_MINI_TARGETS
  if(!unplaced_.unplaced || !targetsUsable())return 0;   // only with a recent list
  const bool checked=uint32_t(targetsGood_-unplacedSince_)>=kUnplacedWaitMs;
  return checked?0:unplaced_.unplaced;
#else
  return 0;
#endif
}
Alert MiniClient::alert() const {
  // Alerts switched off (for example abroad): nothing alert-based may reach
  // the screen, the brightness or the power schedule.
  if(!alertsEnabled_)return Alert::Clear;
  return alertOf(regionalDisplay());
}
Alert MiniClient::ownAlert() const {
  return alertsEnabled_?alertOf(ownDisplay()):Alert::Clear;
}
bool MiniClient::weatherFresh() const {
  return weatherSampleFresh(weatherSeen_, weatherExpired_, millis(), weatherGood_);
}

void MiniClient::setWeatherLocation(float lat, float lon, uint32_t id,uint8_t days) {
  if(!validForecastDays(days))return;
  if (latitude_!=lat || longitude_!=lon || locationId_!=id || forecastDays_!=days) {
    // Another number of forecast days: the second place is asked again.
    if(forecastDays_!=days&&weather2_){
      weather2_->tried=false;
      weather2_->errors=0;
      sourceFails_.forgetPause(Source::Weather2);
      weatherRevisions_.secondaryChanged();
    }
    forecastDays_=days;
    latitude_=lat;
    longitude_=lon;
    locationId_=id;
    weatherSeen_=false;
    weatherExpired_=false;
    weatherTried_=false;
    weatherErrors_=0;
    sourceFails_.forgetPause(Source::Weather);
    weatherError_=PSTR("city changed");
    weatherDiag_=FetchDiag{};
    if(airEnabled_)forgetAir(PSTR("city changed"));
#if defined(ARDUINO_ARCH_ESP8266)
    weatherAdmission_=WeatherAdmission{};
#endif
    weatherRevisions_.primaryChanged();
  }
}

void MiniClient::setPower(bool enabled,const char* op,const char* group) {
  // A build without the schedule (USP_MINI_POWER 0) keeps it switched off.
  enabled=USP_MINI_POWER&&enabled&&validPowerChoice(op,group);
  if(!enabled){
    sourceFails_.forgetPause(Source::Power);
    if(powerRuntime_){delete powerRuntime_;powerRuntime_=nullptr;++powerRevision_;}
    powerEnabled_=false;powerAllocationTried_=false;powerError_=PSTR("disabled");return;
  }
  if(powerRuntime_&&!strcmp(op,powerRuntime_->op)&&!strcmp(group,powerRuntime_->group))return;
  if(powerRuntime_){delete powerRuntime_;powerRuntime_=nullptr;powerAllocationTried_=false;++powerRevision_;}
  powerEnabled_=true;
  const uint32_t now=millis();
  if(powerAllocationTried_&&uint32_t(now-powerAllocationAt_)<60000)return;
  powerAllocationTried_=true;powerAllocationAt_=now;
  if(ESP.getFreeHeap()>=kPowerHeapGate+sizeof(PowerRuntime)&&
     platformMaxFreeBlock()>=8192)powerRuntime_=new(std::nothrow) PowerRuntime;
  if(!powerRuntime_){powerError_=PSTR("Power allocation gate");return;}
  strcpy(powerRuntime_->op,op);strcpy(powerRuntime_->group,group);
  powerRuntime_->poll.reset(now);
#if USP_MINI_POWER
  powerRuntime_->poll.setBackup(backupRegion(op,powerRuntime_->backup.region));
#endif
  sourceFails_.forgetPause(Source::Power);
  powerError_=PSTR("not checked");++powerRevision_;
}
#if USP_MINI_SHELLY
void MiniClient::setShelly(bool enabled,const char* host,uint8_t type,uint8_t phase) {
  if(!enabled||!validShellyHost(host)||type>=kShellyTypeCount||phase>2)host="";
  const ShellyType t=ShellyType(type<kShellyTypeCount?type:0);
  if(!strcmp(host,shellyHost_)&&t==shellyType_&&phase==shellyPhase_)return;
  // Another meter: what the old one said no longer applies.
  strlcpy(shellyHost_,host,sizeof(shellyHost_));
  shellyType_=t;shellyPhase_=phase;
  shelly_=ShellyStatus{};
#if USP_MINI_POWER
  if(!compareHost_)forgetPowerDay();
#endif
#if USP_MINI_POWER
  if(svitloMode_!=SvitlobotMode::Host)mains_.reset();
#endif
  shellyFails_=0;shellyDelay_=0;shellyAt_=millis();
  shellyError_=host[0]?PSTR("not checked"):PSTR("disabled");
  ++shellyRevision_;
}
ShellyView MiniClient::shellyView() const {
  if(!shellyHost_[0])return ShellyView::Off;
  if(!shelly_.count)return ShellyView::Unknown;
  const bool fresh=uint32_t(millis()-shelly_.goodAt)<kShellyFreshMs;
  return fresh&&netConnected()?ShellyView::Reported:ShellyView::Stale;
}
// One reading. Repeated failures slow the requests down (1 minute after the
// second, 5 minutes after three in a row), so an unplugged Shelly costs
// almost nothing.
void MiniClient::serviceShelly() {
  char url[kShellyUrlCapacity];
  ShellyStatus reading;
  const bool asked=shellyUrl(shellyHost_,shellyType_,url,sizeof(url));
  bool ok=asked;
  if(!asked)shellyError_=PSTR("Shelly address");
  else ok=fetchShelly(url,shellyType_,reading,shellyError_);
  const float volts=ok?reading.volts[shellyType_==ShellyType::ThreePhase?shellyPhase_:0]:0;
#if USP_MINI_POWER
  if(!compareHost_)recordPower(measuredPower(ok,volts));
#endif
  if(ok){
    reading.goodAt=millis();
    shelly_=reading;
    shellyFails_=0;
    ++shellyRevision_;
  } else {
    if(shellyFails_<255)++shellyFails_;
    ++shellyRevision_;  // Refresh comparison even when the last good reading is cached.
  }
  sourceFails_.note(Source::Shelly,ok,asked);
  g_linkWatch.note(LinkWay::Home,ok?LinkAnswer::Good:
      textStartsWith(shellyError_,"Shelly not reachable")?LinkAnswer::Failed:LinkAnswer::None,
      millis());
  // No network gap after a Shelly request: it is short and in the home
  // network, so the alert, weather and power requests are not held back.
  shellyAt_=millis();
  // One failure is retried at the normal pace, so a single lost answer does
  // not show "no answer" on the screen.
  if(ok||shellyFails_==1)shellyDelay_=kShellyPollMs;
  else shellyDelay_=shellyFails_>=3?kShellyIdleMs:kShellyRetryMs;
#if USP_MINI_POWER
  if(svitloMode_!=SvitlobotMode::Shelly)return;
  // SvitloBot watches the mains through the Shelly: a reading of the chosen
  // phase below kMainsMinVolts counts as "no mains", like no answer.
  mains_.note(ok&&volts>=kMainsMinVolts,shellyAt_);
  // Keep asking at the normal pace until "no power" is decided (it must not
  // wait 5 minutes), then once a minute until the power is back.
  shellyDelay_=mains_.state(shellyAt_,svitloOffMs_)==Mains::Off?kShellyRetryMs:kShellyPollMs;
#endif
}
#endif  // USP_MINI_SHELLY
const PowerSnapshot* MiniClient::power() const {
  return powerRuntime_?&powerRuntime_->snapshot:nullptr;
}
FetchDiag MiniClient::powerDiag() const {
  return powerRuntime_?powerRuntime_->diag:FetchDiag{};
}
TlsAdmission MiniClient::powerAdmission() const {
  return powerRuntime_?powerRuntime_->admission:TlsAdmission{};
}
PowerViewState MiniClient::powerState() const {
  if(!powerRuntime_||!clockTrusted())return PowerViewState::Unknown;
  return powerView(powerRuntime_->snapshot,int64_t(time(nullptr)),netConnected());
}
// Every service step below runs in its own call (noinline): only the
// active step's local variables are on the small main stack, not those of
// all steps at once.
#define USP_STEP __attribute__((noinline))

/** Why the schedule must not be fetched now, or nullptr when it may. */
const char* MiniClient::powerBlockReason() {
  // The schedule has the lowest priority: it is fetched only with a trusted
  // clock and enough stack and heap left.
  if(!clockTrusted()||currentStack()<kPowerStackGate||
     ESP.getFreeHeap()<kPowerHeapGate||platformMaxFreeBlock()<8192)
    return PSTR("resource or clock gate");
  // Alerts come first: in the first minutes after the alert answer got old
  // (backgroundAllowed()) the schedule is fetched only when the panel has
  // no current one (for example after a restart during the alert). During
  // an alert that is checked on time, and when the alert server stays
  // silent for longer, the schedule is fetched as usual, so it does not get
  // hours old (#290). A panel that has no alert answer yet (Alert::Unknown)
  // is not held back here, as before: this rule is only for the schedule.
  // The caller already makes sure the request ends before the next alert
  // check.
  const Alert state=ownAlert();
  if(state==Alert::StaleActive&&!backgroundAllowed(state,alertSilentMs())&&
     powerState()==PowerViewState::Reported)
    return PSTR("paused: alert answer is old");
  if(restartedAfterFault()&&millis()<kPowerFaultHoldMs)
    return PSTR("paused after fault restart");
  return nullptr;
}

/**
 * Check a received schedule answer and keep it.
 *
 * @param streamed  the summary, already checked while it streamed in
 * @param body      the group answer (JSON text), when it is not a summary
 * @return true when the answer is valid and now in use
 */
bool MiniClient::acceptPower(PowerRuntime& p,bool summary,const PowerSummary& streamed,
                             const char* body,size_t size) {
  // The TLS connection is closed by now; parsing needs its own memory.
  if(currentStack()<kPowerStackGate||ESP.getFreeHeap()<12000||
     platformMaxFreeBlock()<6144){
    powerError_=PSTR("parser resource gate");return false;
  }
  if(summary){p.summary=streamed;powerError_="";return true;}
  const bool parsed=spanGroup(body,size,p.op,p.group,int64_t(time(nullptr)),
                              p.summary,p.snapshot,&p.noPlan);
  // The plan of the backup source stays while the answer is not a good one
  // or has no plan for today.
  const bool kept=p.snapshot.backup;
  const bool valid=parsed&&(p.noPlan||
      (!kept&&p.snapshot.matchingSummary&&p.snapshot.fresh));
  ++powerRevision_;
  // Say exactly which check failed, for /api/status.
  powerError_=valid?"":!parsed?PSTR("invalid group data"):
      kept?PSTR("no good group data"):!p.snapshot.matchingSummary?PSTR("snapshot mismatch"):PSTR("stale group data");
  return valid;
}

/**
 * Fetch the schedule summary or the chosen group's schedule once.
 *
 * @return true when a valid answer was received and is now in use
 */
USP_STEP bool MiniClient::fetchPower(PowerRuntime& p,bool summary,bool& tooLarge) {
  // Summary requests can use flash directly. Only the group path varies.
  std::unique_ptr<char[]> url;
  if(!summary){
    constexpr size_t base=sizeof(kPowerSummaryUrl)-sizeof("/summary");
    constexpr size_t capacity=base+sizeof("/groups/")+sizeof(p.op)+sizeof(p.group)-1;
    url.reset(new(std::nothrow) char[capacity]);
    if(!url){powerError_=PSTR("allocation");return false;}
    memcpy_P(url.get(),kPowerSummaryUrl,base);
    USP_SNPRINTF(url.get()+base,capacity-base,"/groups/%s/%s",p.op,p.group);
  }
  TrustRef trust=kWeatherRoots;
#if defined(ARDUINO_ARCH_ESP8266)
  p.admission.profile=p.trustPolicy.profile();
  if(p.admission.profile==PowerTrustProfile::Compact)trust=kPowerCompactRoots;
#endif
  FetchRequest rq{summary?kPowerSummaryUrl:nullptr,trust,p.rx,&p.session};
  if(!summary)rq.ownedUrl=&url;
  useShortDeadline(rq);
  rq.admission=&p.admission;
  rq.hubAgeSec=kHubPowerAgeSec;
  PowerSummary streamed;
  std::unique_ptr<char[]> body;
  SummarySink summarySink(streamed);
  BufferSink bufferSink(body);
  BodySink& sink=summary?static_cast<BodySink&>(summarySink):bufferSink;
  const bool received=fetchBody(rq,sink,FetchReport{p.diag,powerError_,tooLarge});
  const bool valid=received&&acceptPower(p,summary,streamed,body.get(),sink.seen());
  if(!received)p.session.clear();
#if defined(ARDUINO_ARCH_ESP8266)
  if(p.trustPolicy.finish(received,p.diag.status,p.diag.tls))p.session.clear();
#endif
  return valid;
}

#if USP_MINI_POWER
/**
 * Ask the backup source for one part of the region's file.
 *
 * @param range  which part, in flash: "bytes=...".
 * @return true when the part came and `sink` could read it
 */
USP_STEP static bool fetchBackupPart(PowerBackup& b,BodySink& sink,const char* range) {
  constexpr size_t capacity=sizeof(kBackupUrlBase)+sizeof(b.region)+sizeof(".json");
  std::unique_ptr<char[]> url(new(std::nothrow) char[capacity]);
  if(!url){b.error=PSTR("allocation");return false;}
  memcpy_P(url.get(),kBackupUrlBase,sizeof(kBackupUrlBase));
  USP_SNPRINTF(url.get()+sizeof(kBackupUrlBase)-1,capacity-sizeof(kBackupUrlBase),
               "%s.json",b.region);
  FetchRequest rq{nullptr,dataFileRoots(b.trust),b.rx,nullptr};
  rq.ownedUrl=&url;
  rq.range=range;
  rq.version=&b.version;
  rq.maxAgeSec=kBackupMaxAgeSec;
  rq.hubAgeSec=rq.maxAgeSec;
  // Together as long as a request to the main source, but with more time
  // for the larger answer.
  rq.handshakeMs=uint16_t{kBackupHandshakeMs};
  rq.httpMs=uint16_t{kBackupHttpMs};
  bool tooLarge=false;
  b.diag=FetchDiag{};b.diag.rx=b.rx;
  const uint32_t started=millis();
  const bool ok=fetchBody(rq,sink,FetchReport{b.diag,b.error,tooLarge});
  b.diag.elapsedMs=millis()-started;
  b.trust.finish(b.diag.status,b.diag.tls);
  b.rx=nextRx(b.rx,tooLarge);
  return ok;
}

/** First part: is the file up to date, and are there emergency outages? */
USP_STEP static bool fetchBackupNote(PowerBackup& b) {
  BackupNoteScan scan;
  ScanSink<BackupNoteScan> sink(scan,PSTR("backup incomplete or invalid"));
  b.version.forget();   // the parts after this one must be of its version
  if(!fetchBackupPart(b,sink,kBackupNoteRange))return false;
  if(!scan.good()){b.error=PSTR("backup file is not updated");return false;}
  b.emergency=scan.emergency();
  return true;
}

/**
 * The schedule: the second part of the file, or the third one with
 * tomorrow's schedule (`tomorrow`). A good one is put into use.
 *
 * @param more  gets true when tomorrow may be in the third part.
 */
USP_STEP static bool fetchBackupPlan(PowerRuntime& p,bool tomorrow,bool& more) {
  auto& b=p.backup;
  const int64_t now=int64_t(time(nullptr));
  // On the heap: the main stack is small.
  std::unique_ptr<BackupPlanScan> scan(new(std::nothrow) BackupPlanScan(p.group,now));
  if(!scan){b.error=PSTR("allocation");return false;}
  ScanSink<BackupPlanScan> sink(*scan,PSTR("backup incomplete or invalid"));
  if(!fetchBackupPart(b,sink,tomorrow?kBackupTomorrowRange:kBackupPlanRange))return false;
  if(tomorrow){
    if(p.snapshot.backup&&scan->tomorrow().count)p.snapshot.tomorrow=scan->tomorrow();
    return true;
  }
  if(scan->awaited()){   // a good answer: there is nothing to show yet
    noteBackupAwaited(*scan,now,p.snapshot);
    return true;
  }
  if(!scan->today().count){b.error=PSTR("no backup plan for today");return false;}
  useBackupPlan(*scan,b.emergency,now,p.snapshot);
  more=!scan->done();
  return true;
}

/** One request to the backup source, a part of the file. */
void MiniClient::serviceBackup(PowerRuntime& p,PowerRequest part) {
  bool more=false;
  p.backup.diag.status=0;   // stays 0 when the request is not sent
  const bool good=part==PowerRequest::BackupNote?fetchBackupNote(p.backup):
      fetchBackupPlan(p,part==PowerRequest::BackupTomorrow,more);
  if(good&&part!=PowerRequest::BackupNote)++powerRevision_;
  sourceFails_.note(Source::Backup,good,p.backup.diag.status!=0);
  networkDone_=millis();
  networkTried_=true;
  p.poll.finishBackup(part,networkDone_,good,more,p.backup.version.changed());
}
const char* MiniClient::powerBackupError() const {
  return powerRuntime_?powerRuntime_->backup.error:"";
}
FetchDiag MiniClient::powerBackupDiag() const {
  return powerRuntime_?powerRuntime_->backup.diag:FetchDiag{};
}
#endif  // USP_MINI_POWER

// A request consumes this turn even on failure. A pending group keeps
// its place until the summary expires or the group has been requested.
bool MiniClient::servicePower(uint32_t now) {
  if(!powerRuntime_)return false;
  auto& p=*powerRuntime_;
  const auto request=p.poll.nextIf(now,[this,&p](){
    const char* blocked=powerBlockReason();
    if(blocked&&!p.poll.backupNext())powerError_=blocked;
    return !blocked;
  });
  if(request==PowerRequest::None)return p.poll.groupNext();
#if USP_MINI_POWER
  if(p.poll.backupNext()){
    serviceBackup(p,request);
    return true;
  }
#endif
  bool tooLarge=false;
  p.diag=FetchDiag{};p.diag.rx=p.rx;p.admission=TlsAdmission{};
  const uint32_t started=millis();
#ifdef USP_POWER_CONNECT_TRACE
  powerConnectTrace = PowerConnectTrace{};
  tracingPower = true;
#endif
  const bool valid=fetchPower(p,request==PowerRequest::Summary,tooLarge);
#ifdef USP_POWER_CONNECT_TRACE
  tracingPower = false;
#endif
  if(!valid){
    // A failed transaction must not keep a reported schedule looking current.
    // The plan of the backup source grows old by its own age (powerView()).
    if(p.snapshot.fresh&&!p.snapshot.backup){p.snapshot.fresh=false;++powerRevision_;}
    p.session.clear();
  }
  networkDone_=millis();
  networkTried_=true;
  p.diag.elapsedMs=networkDone_-started;
  p.rx=nextRx(p.rx,tooLarge);
  p.poll.finish(request,networkDone_,valid,p.diag.status,
      powerFailPause(sourceFails_,request,valid,p.diag.status),p.noPlan);
  return true;
}

// Due checks cover only the individual source. The scheduler checks
// shared clock, alert and memory requirements once before dispatch.
bool MiniClient::updateDue(uint32_t now) const {
  return uint32_t(now-updateAt_)>=updateDelay_;
}
#if USP_MINI_DIAG_REPORTS
// Send the report that waits, or ask the server to delete what it has.
// The last thing in a free window: every other request goes first. Unlike
// them it does not wait 15 minutes after a crash restart, because such a
// panel may not run that long and its report matters most. When the panel
// crashes in here, it waits an hour before the next try (DiagTimer).
bool MiniClient::serviceDiag(uint32_t now) {
  const MiniDiag::Job job=miniDiag.job(now);
  if(job==MiniDiag::Job::None||!spareResources(8192))return false;
  FetchDiag diag;
  const char* error="";
  bool tooLarge=false;
  // Cloudflare can take the certificate of the server from Let's Encrypt or
  // from Google: after a chain that one list cannot check, the other is next.
  FetchRequest rq{job==MiniDiag::Job::Forget?kDiagForgetUrl:kDiagReportUrl,
                  diagOtherRoots_?kAlertGoogleRoots:kWeatherRoots,diagRx_,nullptr};
  useShortDeadline(rq);
  sendDiag(rq,job,FetchReport{diag,error,tooLarge});
  if(diag.status<0&&diag.tls&&!tooLarge)diagOtherRoots_=!diagOtherRoots_;
  diagRx_=nextRx(diagRx_,tooLarge);
  networkDone_=millis();
  networkTried_=true;
  miniDiag.finished(job,diag.status,networkDone_);
  return true;
}
#endif
// The time without a valid alert answer, in milliseconds: since the last
// one, or since the start of the panel when none came yet.
uint32_t MiniClient::alertSilentMs() const {
  return alertSuccess_.silentMs(millis());
}
// True when a request that is only "nice to have" (firmware check, exchange
// rates) may run: with a trusted clock, an alert state that lets optional
// sources run (backgroundAllowed()), not in the first 15 minutes after a
// crash restart, and with as much free memory and stack as a power
// schedule request.
bool MiniClient::lowPriorityReady(uint32_t minBlock) const {
  if(restartedAfterFault()&&millis()<kPowerFaultHoldMs)return false;
  return spareResources(minBlock);
}
// The same without the wait after a crash restart.
bool MiniClient::spareResources(uint32_t minBlock) const {
  if(!clockTrusted())return false;
  if(!backgroundAllowed(ownAlert(),alertSilentMs()))return false;
  if(currentStack()<kPowerStackGate)return false;
  return ESP.getFreeHeap()>=kPowerHeapGate&&platformMaxFreeBlock()>=minBlock;   // checked last: slow
}
// Switch between the release list and the test list of this board. The
// version found in the other list is no longer shown, and the new list is
// read 10 minutes later, like the first check after a start.
void MiniClient::setBetaUpdates(bool enabled) {
  if(enabled==betaUpdates_)return;
  betaUpdates_=enabled;
  showUpdate("");
  updateChecked_=false;
  updateError_=PSTR("not checked");
  updateAt_=millis();
  updateDelay_=kUpdateFirstMs;
}
// Read the release list once, or the test list of this board when test
// versions are wanted (MiniUpdateCheck.h). A failed check keeps the version
// found before (for 2 days at most) and is tried again in an hour.
void MiniClient::serviceUpdate() {
  JsonDocument doc;
  FetchDiag diag;
  bool tooLarge=false,received=false;
  char found[kUpdateVersionMax];
  // The address of the test list is made for this request only. It lives
  // on the heap: the main stack is small.
  std::unique_ptr<char[]> testList;
  if(betaUpdates_)testList.reset(new(std::nothrow) char[kUpdateUrlSize]);
  FetchRequest rq{betaUpdates_?nullptr:kUpdateUrl,kWeatherRoots,updateRx_,nullptr};
  if(betaUpdates_)rq.ownedUrl=&testList;
  useShortDeadline(rq);
  rq.maxAgeSec=kUpdateMaxAgeSec;
  if(betaUpdates_&&(!testList||!betaListUrl(FW_VARIANT,testList.get(),kUpdateUrlSize)))
    updateError_=PSTR("update URL");
  else received=fetch(rq,doc,FetchReport{diag,updateError_,tooLarge});
  if(received && !newerFirmware(doc.as<JsonVariantConst>(),FW_VARIANT,FW_VERSION_FULL,found,betaUpdates_))
    updateError_=PSTR("invalid update list");
  if(received && textEmpty(updateError_)) {
    updateGood_=millis();
    updateChecked_=true;
    showUpdate(found);
  }
  updateRx_=nextRx(updateRx_,tooLarge);
  updateAt_=networkDone_=millis();
  networkTried_=true;
  updateDelay_=textEmpty(updateError_)?kUpdatePollMs:kUpdateRetryMs;
  sourceFails_.note(Source::Update,textEmpty(updateError_),diag.status!=0);
}
// Hide the found new version when no update check has worked for 2 days:
// it may be old by now. Called on every service() pass, so the notice goes
// away even while the panel is offline or checks are held back.
void MiniClient::expireUpdateNotice(uint32_t now) {
  if(updateChecked_ && uint32_t(now-updateGood_)>=kUpdateNoticeMs) showUpdate("");
}
#if USP_MINI_CRYPTO
// Up to three selected USD prices form one atomic snapshot. The existing HTTPS path
// limits the body to 2048 bytes. Only a complete, timely snapshot is published.
void MiniClient::setCrypto(bool enabled,uint32_t mask) {
  if(!validCoinMask(mask))mask=kAllCoins;
  if(cryptoEnabled_==enabled&&cryptoMask_==mask)return;
  cryptoEnabled_=enabled;cryptoMask_=mask;
  tickerSession.clear();
  cryptoDelay_=0;
  sourceFails_.forgetPause(Source::Crypto);
  cryptoAge_ = RatesAge::Expired;
  cryptoError_ = enabled ? PSTR("not checked") : PSTR("disabled");
  cryptoDiag_ = FetchDiag{};
  ++cryptoRevision_;
}

bool MiniClient::cryptoDue(uint32_t now) const {
  return cryptoEnabled_ && uint32_t(now-cryptoAt_) >= cryptoDelay_;
}

void MiniClient::serviceCrypto() {
  CryptoRates fresh;fresh.mask=cryptoMask_;
  std::unique_ptr<char[]> url(new(std::nothrow) char[kTickerUrlCapacity]);
  if(!tickerUrl(cryptoMask_,url.get(),kTickerUrlCapacity))return;
  bool tooLarge = false;
  cryptoDiag_ = FetchDiag{};
  cryptoDiag_.rx = cryptoRx_;
  const uint32_t started = millis();
  FetchRequest rq{nullptr, kAlertRoots, cryptoRx_, &tickerSession};
  rq.ownedUrl=&url;
  useShortDeadline(rq);
  rq.maxAgeSec = kTickerMaxAgeSec;
  TickerSink sink(fresh);
  const bool ok = fetchBody(rq, sink,
                            FetchReport{cryptoDiag_, cryptoError_, tooLarge});
  cryptoDiag_.elapsedMs = millis() - started;
  if (ok) {
    crypto_ = fresh;
    cryptoGoodAt_ = millis();
    cryptoAge_ = RatesAge::Fresh;
    ++cryptoRevision_;
  } else {
    tickerSession.clear();
  }
  cryptoRx_ = nextRx(cryptoRx_, tooLarge);
  cryptoAt_ = networkDone_ = millis();
  networkTried_ = true;
  cryptoDelay_ = sourceFails_.pauseAfter(Source::Crypto, ok, cryptoDiag_.status,
      ok ? savingDelay(kTickerPeriodMs, true, saving_) : currencyDelay(false, cryptoDiag_.status));
}

void MiniClient::expireCrypto(uint32_t now) {
  // Only fresh prices can become old. Old ones stay old until a new answer,
  // also when millis() wraps around; Expired means that none came yet.
  cryptoGoodAt_ = heldDataTime(now, cryptoGoodAt_);
  if (cryptoAge_ != RatesAge::Fresh) return;
  const RatesAge age = tickerAge(now-cryptoGoodAt_);
  if (age == cryptoAge_) return;
  cryptoAge_ = age;
  ++cryptoRevision_;
}
#endif  // USP_MINI_CRYPTO

// ---- Air quality (MiniAir.h) -----------------------------------------------
void MiniClient::setAir(bool enabled) {
  if(enabled==airEnabled_)return;
  airEnabled_=enabled;
  forgetAir(enabled?PSTR("not checked"):PSTR("disabled"));
}
// Forget the air values (another place, or switched off or on) and note
// why; the next request then starts as soon as a low priority one may run.
void MiniClient::forgetAir(const char* reason) {
  if(airKnown_)weatherRevisions_.primaryChanged();   // the weather screen drops its air line
  airKnown_=false;
  airOld_=false;
  airTried_=false;
  airDiag_=FetchDiag{};
  airTime_[0]=0;
  airError_=reason;
  sourceFails_.forgetPause(Source::Air);
}
// True when the air quality should be asked now: it is switched on, the
// weather is downloaded too, the wait after the last request is over.
bool MiniClient::airDue(uint32_t now) const {
  if(!airEnabled_||!weatherEnabled_)return false;
  return !airTried_||uint32_t(now-airAt_)>=airDelay_;
}
// Ask Open-Meteo Air Quality once. Good values replace the old ones; after
// a failure the old values stay until they are 3 hours old (expireAir()).
USP_STEP void MiniClient::serviceAir() {
  TrustRef trust=kWeatherRoots;
#if defined(ARDUINO_ARCH_ESP8266)
  if(airTrust_.profile()==WeatherTrustProfile::X1)trust=kWeatherX1;
#endif
  JsonDocument doc;
  bool tooLarge=false;
  // The address lives on the heap: the main stack is small.
  std::unique_ptr<char[]> url(new(std::nothrow) char[kAirUrlSize]);
  FetchRequest rq{nullptr,trust,airRx_,nullptr};
  rq.ownedUrl=&url;
  useShortDeadline(rq);
  rq.maxAgeSec=kAirMaxAgeSec;
  rq.hubAgeSec=rq.maxAgeSec;
  if(!url||!airUrl(latitude_,longitude_,url.get(),kAirUrlSize)) {
    airDiag_=FetchDiag{};
    airError_=PSTR("air URL");
  } else if(fetch(rq,doc,FetchReport{airDiag_,airError_,tooLarge})) {
    const JsonVariantConst root=doc.as<JsonVariantConst>();
    readAirTime(root,airTime_);   // kept for the web page
    airError_=parseAir(root,air_);
    if(textEmpty(airError_)) {
      airKnown_=true;
      airOld_=false;
      airGood_=millis();
      weatherRevisions_.primaryChanged();   // the weather screen draws the new values
    }
  }
#if defined(ARDUINO_ARCH_ESP8266)
  airTrust_.finish(airDiag_.status,airDiag_.tls);
#endif
  airRx_=nextRx(airRx_,tooLarge);
  airTried_=true;
  airAt_=networkDone_=millis();
  networkTried_=true;
  const bool good=textEmpty(airError_);
  airDelay_=sourceFails_.pauseAfter(Source::Air,good,airDiag_.status,
      currencyDelay(good,airDiag_.status));
}
// Mark the air values as old when no request has worked for 3 hours. They
// stay on the screen (owner's choice of 2026-12-23), and stay old until a
// new answer, also when millis() wraps around. Called on every service()
// pass, so it also happens while the panel is offline.
void MiniClient::expireAir(uint32_t now) {
  if(!airKnown_||airOld_||uint32_t(now-airGood_)<kAirFreshMs)return;
  airOld_=true;
  weatherRevisions_.primaryChanged();
}

#if USP_MINI_FUEL
// ---- Fuel prices (MiniFuel.h) ----------------------------------------------
// The rows of the screen come from two files: the chains (fuel.json) and
// the average of Ukraine (fuel-average.json). A file is asked only while
// one of its rows is chosen.

// The time of the prices is that of the newest file read (0: none), and
// the screen draws them again.
void MiniClient::fuelNewest() {
  fuel_.at=0;
  for(const FuelFeed& feed:fuelFeeds_)if(feed.made>fuel_.at)fuel_.at=feed.made;
  ++fuelRevision_;
}
// A file whose rows were switched on or off starts again: its prices are
// forgotten, and when chosen its first request comes as soon as a low
// priority one may run.
void MiniClient::setFuel(uint8_t list) {
  if(list==fuelList_)return;
  for(int file=0;file<kFuelFileCount;file++) {
    const uint8_t mask=kFuelFiles[file].mask;
    const bool chosen=list&mask;
    if(chosen==bool(fuelList_&mask))continue;
    fuelFeeds_[file]=FuelFeed{};
    fuelFeeds_[file].error=chosen?PSTR("not checked"):PSTR("disabled");
    // With one file nothing is shown once it is forgotten (fuel() needs
    // a time), and the next good file fills every row anew: no rows to
    // clear.
    if(kFuelFileCount>1)forgetFuelRows(fuel_,mask);
    fuelNewest();
  }
  fuelList_=list;
  sourceFails_.forgetPause(Source::Fuel);
}
// The file whose error and HTTP code the status page shows: the first
// chosen file that failed, else the first chosen file.
int MiniClient::fuelShownFile() const {
  int shown=-1;
  for(int file=0;file<kFuelFileCount;file++) {
    if(!(fuelList_&kFuelFiles[file].mask))continue;
    if(!textEmpty(fuelFeeds_[file].error))return file;
    if(shown<0)shown=file;
  }
  return shown<0?0:shown;
}
// The file that should be asked now, or -1: its rows are chosen, the wait
// after its last request is over.
int MiniClient::fuelDue(uint32_t now) const {
  for(int file=0;file<kFuelFileCount;file++) {
    const FuelFeed& feed=fuelFeeds_[file];
    if(!(fuelList_&kFuelFiles[file].mask))continue;
    if(feed.tried&&uint32_t(now-feed.at)<feed.delay)continue;
    return file;
  }
  return -1;
}
// Download one file once. Good prices replace the old ones of its rows;
// after a failure the old ones stay, and the screen marks them as old by
// their age.
USP_STEP void MiniClient::serviceFuel(int file) {
  if(kFuelFileCount==1)file=0;   // lets a build with one file drop the table look-ups
  FuelFeed& feed=fuelFeeds_[file];
  JsonDocument doc;
  int status=0;
  if(fetchDataFile(kFuelFiles[file].url,kFuelMaxAgeSec,feed.rx,doc,feed.error,status,
                   feed.trust)) {
    if(parseFuel(doc.as<JsonVariantConst>(),int64_t(time(nullptr)),fuel_,
                 kFuelFiles[file].mask)) {
      feed.made=fuel_.at;   // parseFuel() set the time of this file
      fuelNewest();
    } else feed.error=PSTR("invalid fuel data");
  }
  feed.status=int16_t(status);
  feed.tried=true;
  feed.at=networkDone_=millis();
  networkTried_=true;
  // Both files come from one server, so they share one growing pause. It
  // ends when no chosen file is left without a good answer.
  if(!textEmpty(feed.error))
    feed.delay=sourceFails_.pauseAfter(Source::Fuel,false,status,currencyDelay(false,status));
  else {
    feed.delay=kFuelPollMs;
    sourceFails_.note(Source::Fuel,true);
    if(textEmpty(fuelError()))sourceFails_.forgetPause(Source::Fuel);
  }
}
#endif  // USP_MINI_FUEL

#if USP_MINI_SPORTS
// ---- Sports screen (MiniSports.h, MiniSportsTables.h) -----------------------
// Its three files (calendar, Formula 1 tables, football) are asked apart
// from each other, and only while a chosen view needs them.

// Free the memory of what was read from a file.
void MiniClient::dropSports(SportsFile file) {
  if(file==SportsFile::Calendar)sports_.reset();
  else if(file==SportsFile::F1)f1Tables_.reset();
  else football_.reset();
  ++sportsRevision_;
}
// Alerts come first: two alert checks in a row were not sent for lack of
// memory, so the panel gives up the files it has and asks for them again
// later. The check itself is tried again in 3 s. A file that is not there keeps its pause.
void MiniClient::yieldSports() {
  const bool here[kSportsFileCount]={bool(sports_),bool(f1Tables_),bool(football_)};
  for(int file=0;file<kSportsFileCount;file++) {
    if(!here[file])continue;
    dropSports(SportsFile(file));
    SportsFeed& feed=sportsFeeds_[file];
    feed.error=PSTR("paused: alert checks need the memory");
    feed.at=millis();
    feed.delay=kSportsYieldMs;
  }
}
// What was read from a file is forgotten and its requests start again. When
// the file is `wanted`, the first request comes as soon as a low priority
// one may run.
void MiniClient::forgetSports(SportsFile file,bool wanted) {
  dropSports(file);
  SportsFeed& feed=sportsFeeds_[int(file)];
  feed=SportsFeed{};
  feed.error=wanted?PSTR("not checked"):PSTR("disabled");
}
void MiniClient::setSports(uint8_t views,uint8_t football) {
  const uint8_t files=sportsFiles(views);
  const uint8_t footballBit=1u<<int(SportsFile::Football);
  uint8_t changed=files^sportsFiles_;
  if(football!=footballChoice_)changed|=files&footballBit;   // another competition
  sportsFiles_=files;
  footballChoice_=football;
  for(int file=0;file<kSportsFileCount;file++)
    if(changed&(1u<<file))forgetSports(SportsFile(file),files&(1u<<file));
  if(changed)sourceFails_.forgetPause(Source::Sports);
}
// Every wanted file had a good answer to its last request.
bool MiniClient::sportsAllGood() const {
  for(int file=0;file<kSportsFileCount;file++)
    if((sportsFiles_&(1u<<file))&&!textEmpty(sportsFeeds_[file].error))return false;
  return true;
}
// The file that should be asked now, or -1: a view needs it, the wait
// after its last request is over. Of several files the one that waits
// longest comes first, so a file that always fails cannot take the turns
// of the others.
int MiniClient::sportsDue(uint32_t now) const {
  int due=-1;
  uint32_t longest=0;
  for(int file=0;file<kSportsFileCount;file++) {
    const SportsFeed& feed=sportsFeeds_[file];
    if(!(sportsFiles_&(1u<<file)))continue;
    if(!feed.tried)return file;
    const uint32_t waited=now-feed.at;
    if(waited<feed.delay||waited<longest)continue;
    due=file;
    longest=waited;
  }
  return due;
}
// Take over what a downloaded file holds. A good file replaces the old
// data whole; false, and the old data kept, for a file that is not good or
// when there is no memory for it.
bool MiniClient::readSportsFile(SportsFile file,JsonVariantConst root) {
  const int64_t now=int64_t(time(nullptr));
  const bool good=file==SportsFile::Calendar?takeSportsFile(root,now,parseSports,sports_):
      file==SportsFile::F1?takeSportsFile(root,now,parseF1Tables,f1Tables_):
      takeSportsFile(root,now,parseFootball,football_);
  if(good)++sportsRevision_;
  return good;
}
// Download one file once. After a failure the old data stays and the
// screen marks it as old by its age (uspmini::sportsAge()).
USP_STEP void MiniClient::serviceSports(int file) {
  const SportsFile which=SportsFile(file);
  SportsFeed& feed=sportsFeeds_[file];
  JsonDocument doc;
  char address[kSportsUrlBytes];
  const char* url=kSportsUrl;
  if(which!=SportsFile::Calendar) {
    sportsTablesUrl(which,footballChoice_,address);
    url=address;
  }
  int status=0;
  if(fetchDataFile(url,kSportsMaxAgeSec,feed.rx,doc,feed.error,status,feed.trust)&&
     !readSportsFile(which,doc.as<JsonVariantConst>()))
    feed.error=PSTR("invalid sports data");
  feed.status=int16_t(status);
#if USP_SPORTS_CUSTOM
  if(which==SportsFile::Calendar)++sportsTries_;
#endif
  feed.tried=true;
  feed.at=networkDone_=millis();
  networkTried_=true;
  // The files come from one server, so they share one growing pause. It
  // ends when no wanted file is left without a good answer.
  if(!textEmpty(feed.error)) {
    feed.delay=sourceFails_.pauseAfter(Source::Sports,false,status,currencyDelay(false,status));
    return;
  }
  feed.delay=which==SportsFile::Football?kFootballPollMs:kSportsPollMs;
  sourceFails_.note(Source::Sports,true);
  if(sportsAllGood())sourceFails_.forgetPause(Source::Sports);
}
#endif  // USP_MINI_SPORTS

#if USP_MINI_CURRENCY
// ---- Exchange rates (MiniCurrency.h) ---------------------------------------
void MiniClient::setCurrency(bool enabled,uint8_t source) {
  const auto chosen=validCurrencySource(source)?CurrencySource(source):CurrencySource::Privat;
  if(chosen==currencySource_&&enabled==currencyEnabled_)return;
  if(chosen!=currencySource_) {
    // Another source: its rates must not be shown under the new name.
    currencySource_=chosen;
    currencyRx_=monoiram::enabled && chosen==CurrencySource::Mono
        ? monoiram::initialRx : 4096;
    ratesKnown_=false;
    currencyDiag_=FetchDiag{};
    ++currencyRevision_;
  }
  currencyEnabled_=enabled;
  currencyTried_=false;   // a new source or switched on again: ask soon
  sourceFails_.forgetPause(Source::Currency);
  currencyError_=enabled?PSTR("not checked"):PSTR("disabled");
}
// True when the rates should be asked now: the screen is on, the wait after
// the last request is over.
bool MiniClient::currencyDue(uint32_t now) const {
  if(!currencyEnabled_)return false;
  return !currencyTried_||uint32_t(now-currencyAt_)>=currencyDelay_;
}
// True when the chosen source is read from the project's file: monobank on
// an ESP8266 panel. Such rates have their own age limit (kRatesFileFreshMs).
bool MiniClient::ratesFromFile() const {
  return currencySource_==CurrencySource::Mono&&monoFromFile(kCurrencyOnEsp8266);
}
// Take the rates of an answer that was read to its end. Rates of the
// project's file (`fromFile`) are as old as the file says, not as new as
// the download: a file that is no longer renewed shows as old rates.
void MiniClient::takeRates(const CurrencyScan& scan,bool fromFile) {
  uint32_t ageSec=0;
  if(fromFile&&!ratesFileAge(int64_t(time(nullptr)),scan.fileTime(),ageSec)) {
    currencyError_=PSTR("rates file has no valid time");
    return;
  }
  // finish() writes only after the complete response has been validated.
  if(!scan.finish(rates_)){currencyError_=PSTR("no rates in the answer");return;}
  const uint32_t ageMs=ageSec*1000UL;
  ratesKnown_=true;ratesAt_=millis()-ageMs;
  ratesShownAge_=ratesAge(ageMs,fromFile);
  ++currencyRevision_;
  currencyError_="";
}
// Ask the chosen source once. Good rates replace the old ones as a whole.
void MiniClient::serviceCurrency() {
  const uint8_t index=uint8_t(currencySource_);
  // The ESP8266 reads the monobank rates from the project's small file.
  const bool fromFile=ratesFromFile();
  TrustRef trust=fromFile?dataFileRoots(currencyTrust_):
      currencySource_==CurrencySource::Nbu?kAlertRoots:kBankRoots;
  std::unique_ptr<CurrencyScan> scan;
  // Currency requests do not reuse TLS sessions.
  bool tooLarge=false;
  currencyDiag_=FetchDiag{};currencyDiag_.rx=currencyRx_;
#if USP_MINI_MONO_IRAM
  monoWatchStart();
#endif
  const uint32_t started=millis();
  FetchRequest rq{fromFile?kMonoFileUrl:kCurrencyUrls[index],trust,currencyRx_,nullptr};
  useShortDeadline(rq);
  rq.maxAgeSec=fromFile?kMonoFileMaxAgeSec:kCurrencyMaxAgeSec;
  rq.hubAgeSec=rq.maxAgeSec;
  if(CurrencySink sink(currencySource_,scan);
          fetchBody(rq,sink,FetchReport{currencyDiag_,currencyError_,tooLarge}))
    takeRates(*scan,fromFile);
  if(fromFile)currencyTrust_.finish(currencyDiag_.status,currencyDiag_.tls);
#if USP_MINI_MONO_IRAM
  monoWatchEnd(currencyError_);
#endif
  currencyDiag_.elapsedMs=millis()-started;
  currencyRx_=monoiram::enabled && currencySource_==CurrencySource::Mono
      ? monoiram::next(currencyRx_,tooLarge) : nextRx(currencyRx_,tooLarge);
  currencyTried_=true;
  currencyAt_=networkDone_=millis();
  networkTried_=true;
  const bool good=textEmpty(currencyError_);
  currencyDelay_=sourceFails_.pauseAfter(Source::Currency,good,currencyDiag_.status,
      fromFile&&good?kMonoFilePollMs:currencyDelay(good,currencyDiag_.status));
}
// Tell the screen when the rates become old. They stay on the screen, and
// stay old until a new answer, also when millis() wraps around.
void MiniClient::expireRates(uint32_t now) {
  ratesAt_=heldDataTime(now,ratesAt_);   // the shown age never starts again
  if(!ratesKnown_||ratesShownAge_!=RatesAge::Fresh)return;
  const RatesAge age=ratesAge(now-ratesAt_,ratesFromFile());
  if(age==ratesShownAge_)return;
  ratesShownAge_=age;
  ++currencyRevision_;
}
#endif  // USP_MINI_CURRENCY

// Show `version` as the newer firmware ("" shows none).
void MiniClient::showUpdate(const char* version) {
  if(!strcmp(version,updateVersion_))return;
  strlcpy(updateVersion_,version,sizeof(updateVersion_));
  ++updateRevision_;
}

uint32_t MiniClient::alertLateNowMs() const {
  if(!alertsEnabled_||!alertTried_)return 0;
  return alertLateMs(millis(),alertAt_,alertDelay_);
}

// True when a short request that takes at most `worstMs` (a Shelly or a
// SvitloBot request, even a hung one) ends before the next alert check is due.
bool MiniClient::fitsBeforeAlert(uint32_t now,uint32_t worstMs) const {
  return !alertsEnabled_||fitsBeforeCheck(now,alertAt_,alertDelay_,worstMs);
}

// Without the right time no alert check runs (service()), so nothing has
// to be kept free for one.
bool MiniClient::lanStepFits(uint32_t worstMs) const {
  return !clockSynced()||fitsBeforeAlert(millis(),worstMs);
}

#if USP_MINI_POWER
/** The number of the device whose measurements the Power screen shows. */
uint32_t MiniClient::dayNumber() const {
#if USP_MINI_SHELLY
  if(!compareHost_)return powerDaySource(shellyHost_,shellyPhase_);
#endif
  return powerDaySource(svitloHost_,255);
}

/** Add one measurement; the first one takes up the day where the file ends. */
void MiniClient::recordPower(MeterSample sample) {
  if(!clockTrusted())return;
  if(!dayLoaded_){
    if(!fileMemoryFits())return;   // the next measurement tries again
    loadPowerDay(LittleFS,dayNumber(),meterHistory_);
    dayLoaded_=true;daySavedAt_=millis();
  }
  meterHistory_.record(time(nullptr),sample);
}

void MiniClient::savePowerDayNow() {
  if(!dayLoaded_||!fileMemoryFits())return;
  const bool saved=savePowerDay(LittleFS,dayNumber(),meterHistory_);
  daySavedAt_=millis()-(saved?0:kPowerDaySaveMs-kPowerDayRetryMs);
}

void MiniClient::servicePowerDay(bool shown) {
  if(shown&&millis()-daySavedAt_>=kPowerDaySaveMs&&lanStepFits(kPowerDayWorstMs))savePowerDayNow();
}

void MiniClient::setSvitlobot(uint8_t mode,const char* key,uint16_t offSec,const char* host) {
  SvitlobotMode m=validSvitlobotMode(mode)?SvitlobotMode(mode):SvitlobotMode::Off;
  if(!USP_MINI_SHELLY&&m==SvitlobotMode::Shelly)m=SvitlobotMode::Off;
  if(!validSvitlobotKey(key))m=SvitlobotMode::Off;
  if(m!=SvitlobotMode::Host||!validShellyHost(host))host="";   // any IPv4 address
  if(m==SvitlobotMode::Host&&!host[0])m=SvitlobotMode::Off;
  if(m==SvitlobotMode::Off)key="";
  const uint32_t offMs=uint32_t(validSvitlobotOffSec(offSec)?offSec:kSvitlobotOffDefaultSec)*1000;
  if(m==svitloMode_&&!strcmp(key,svitloKey_)&&offMs==svitloOffMs_&&
     !strcmp(host,svitloHost_))return;
  // Another channel, device or way of reporting: start afresh. The same
  // channel keeps the times of its last requests (the service's limit).
  const bool sameKey=!strcmp(key,svitloKey_);
  strlcpy(svitloKey_,key,sizeof(svitloKey_));
  if(m!=svitloMode_||strcmp(host,svitloHost_)) {
    mains_.reset();
    ++hostGen_;   // a ping still running is for the old device
  }
  strlcpy(svitloHost_,host,sizeof(svitloHost_));
#if USP_MINI_POWER
  if(compareHost_)forgetPowerDay();
#endif
  hostChecked_=hostReply_=hostStartError_=false;
  ++statusRevision_;
  hostDelay_=0;hostAt_=millis();   // the first ping check goes at once
  svitloMode_=m;svitloOffMs_=offMs;
  svitlo_.reset(sameKey);
  svitloStatus_=0;
  svitloError_=m==SvitlobotMode::Off?PSTR("disabled"):PSTR("not sent");
}

Mains MiniClient::svitlobotMains() const {
  switch(svitloMode_) {
    case SvitlobotMode::Panel: return Mains::On;   // the panel works: power is on
#if USP_MINI_SHELLY
    case SvitlobotMode::Shelly:
      // Without a Shelly address nothing is known.
      return shellyHost_[0]?mains_.state(millis(),svitloOffMs_):Mains::Unknown;
#endif
    case SvitlobotMode::Host: return mains_.state(millis(),svitloOffMs_);
    default: return Mains::Unknown;
  }
}

// Host mode: one ping check of the home device every kHostPollMs. The ping
// runs in the background, so this never waits for the device. A finished
// check is always taken (also without Wi-Fi), but its answer counts only
// for the device it was started for.
void MiniClient::serviceHostWatch(uint32_t now) {
  const PingResult result=hostPingTake();   // also ends a check of an older setting
  if(svitloMode_!=SvitlobotMode::Host||result==PingResult::Running)return;
  if(result!=PingResult::Idle&&hostPingGen_!=hostGen_)return;   // for an older device
  if(result!=PingResult::Idle) {
    hostChecked_=true;
    hostReply_=result==PingResult::Reply;
    hostStartError_=false;
    ++statusRevision_;
    mains_.note(hostReply_,now);
#if USP_MINI_POWER
    if(compareHost_)
      recordPower(hostEstimate(hostReply_,mains_.state(now,svitloOffMs_),netConnected()));
#endif
    hostAt_=now;
    hostDelay_=mains_.state(now,svitloOffMs_)==Mains::Off?kHostOffPollMs:kHostPollMs;
    return;
  }
  if(!netConnected()||uint32_t(now-hostAt_)<hostDelay_)return;
  hostAt_=now;
  hostDelay_=kHostPollMs;   // if the ping cannot start, try again later
  hostPingGen_=hostGen_;
  hostStartError_=!hostPingStart(svitloHost_);
  if(hostStartError_)++statusRevision_;
}

#endif  // USP_MINI_POWER
/**
 * The plain HTTP requests: a Shelly reading, then a SvitloBot request.
 * At most one of them runs per call.
 *
 * @param now        millis() now
 * @param alertGate  true: a request starts only when it surely ends before
 *                   the next alert check (alerts are being fetched)
 * @return true when a request ran
 */
bool MiniClient::serviceLan(uint32_t now,bool alertGate) {
#if USP_MINI_SHELLY
  // The Shelly is in the home network and answers fast (plain HTTP). It is
  // asked only when the next alert check is more than kShellyWorstMs away,
  // so even a hung meter never makes an alert check late.
  if (shellyHost_[0] && uint32_t(now-shellyAt_)>=shellyDelay_ &&
      (!alertGate||fitsBeforeAlert(now,kShellyWorstMs))) {
    serviceShelly();
    return true;
  }
#endif  // USP_MINI_SHELLY
#if USP_MINI_POWER
  // SvitloBot: a ping a minute or one "no power", only when it surely ends
  // before the next alert check.
  const SvitlobotSend svitlo=svitlo_.due(svitlobotMains(),now);
  if (svitlo!=SvitlobotSend::None && (!alertGate||fitsBeforeAlert(now,kSvitlobotWorstMs))) {
    serviceSvitlobot(svitlo);
    return true;
  }
#endif
  return false;
}

#if USP_MINI_POWER
// One SvitloBot request: a ping or "no power".
void MiniClient::serviceSvitlobot(SvitlobotSend what) {
  const bool off=what==SvitlobotSend::PingOff;
  const bool ok=fetchSvitlobot(svitloKey_,off,svitloStatus_,svitloError_);
  svitlo_.sent(what,ok,millis(),svitloStatus_);
  sourceFails_.note(Source::SvitloBot,ok,svitloStatus_!=0);
  ++statusRevision_;
  networkDone_=millis();   // a short pause before the next download
  networkTried_=true;
}

#endif  // USP_MINI_POWER
/** The certificates for the next request to an alert server. siren.pp.ua has
 *  one from Let's Encrypt, like the weather server; the others from Google.
 *  Kyiv Digital has two, and the ESP8266 asks for the RSA one
 *  (serviceKyivAlert()). */
TrustRef MiniClient::alertRoots(AlertServer server) const {
  const bool siren=server==AlertServer::Siren;
#if defined(ARDUINO_ARCH_ESP8266)
  if(!alertTrust_[uint8_t(server)].full()) {
    if(server==AlertServer::Kyiv)return kGoogleRsaRoot;
    return siren?kWeatherX1:kAlertGoogleRoots;
  }
#endif
  return siren?kWeatherRoots:kAlertRoots;
}
#if USP_MINI_TARGETS
void MiniClient::forgetTargets() {
  targets_=0;
  unplaced_=RegionalTargets{};
#if USP_MINI_NEAREST
  nearest_=NearestTarget{};
#endif
  targetsKnown_=targetsTried_=false;
  targetsError_=PSTR("not checked");
}
// The panel's own alert needs the target list now.
bool MiniClient::ownTargets() const {
  return alertsEnabled_&&regionalMode()&&regionalReported();
}
// True when the target list should be read now: during a reported regional
// alert (red or yellow level), not more often than planned, only when the
// request surely ends before the next alert check, and only with enough
// free memory.
bool MiniClient::targetsDue(uint32_t now) {
  if(!ownTargets()) {
    if(targetsTried_)forgetTargets();   // the next alert starts afresh
    return false;
  }
  if(targetsTried_&&uint32_t(now-targetsAt_)<targetsDelay_)return false;
  if(source_.neptunRests(now))return false;
  const uint32_t elapsed=now-alertAt_;
  if(elapsed>=alertDelay_||alertDelay_-elapsed<kTargetsWorstMs)return false;
  return platformMaxFreeBlock()>=kTargetsMinBlock;   // checked last: slow
}
// Read the target list once and keep the kinds found in the region.
void MiniClient::serviceTargets() {
  targetsTried_=true;
  RegionalTargets found;
  FetchDiag diag;
  diag.rx=kTargetsRx;
  bool tooLarge=false;
  FetchRequest rq{kTargetsUrl,alertRoots(AlertServer::Neptun),kTargetsRx,&neptunSession};
  rq.handshakeMs=uint16_t{kTargetsConnectMs};
  rq.httpMs=uint16_t{kTargetsHttpMs};
  // The weather place is the owner's place for the nearest target.
  RegionalChoice place(alertRegion());
  place.lat=latitude_;
  place.lon=longitude_;
#if USP_MINI_ALERT_MAP
  AreaKinds kinds(kindsEnlarged_);   // the same answer has the kinds of all regions
  if(kindsEnabled_)place.kinds=&kinds;
#endif
  ParserSink<TargetScanner,RegionalTargets> sink(place,found,
      kTargetsMaxBytes,PSTR("target list incomplete or invalid"));
  const bool ok=fetchBody(rq,sink,FetchReport{diag,targetsError_,tooLarge});
#if defined(ARDUINO_ARCH_ESP8266)
  alertTrust_[uint8_t(AlertServer::Neptun)].finish(diag.status,diag.tls);
#endif
  if(ok) {
    targets_=found.bits;
#if USP_MINI_NEAREST
    nearest_=found.nearest;
#endif
    targetsKnown_=true;
    targetsGood_=millis();
    noteUnplaced(found);   // uses the time of this list (targetsGood_)
    targetsError_="";
  } else if(diag.tls!=0 && !tooLarge) {
    neptunSession.clear();   // only a TLS fault spoils the shared saved session
  }
  targetsAt_=networkDone_=millis();
  networkTried_=true;
  targetsDelay_=!ok?kTargetsRetryMs:unplacedThreats()?kUnplacedWaitMs:kTargetsPollMs;
  sourceFails_.note(Source::Targets,ok,diag.status!=0);
#if USP_MINI_ALERT_MAP
  if(kindsEnabled_) {
    kindsError_=targetsError_;
    finishMapKinds(kinds,diag);
  }
#endif
}
// Missiles without a region: the minute starts when one first appears, and
// again when a new one appears (newUnplaced() tells them apart by "id").
// With none left the record is cleared. The list is then read again after
// one minute (see serviceTargets()), so a missile that NEPTUN places
// meanwhile is counted where it belongs.
void MiniClient::noteUnplaced(const RegionalTargets& found) {
  if(!found.unplaced) {
    unplaced_=RegionalTargets{};
    return;
  }
  if(newUnplaced(found,unplaced_))unplacedSince_=targetsGood_;
  unplaced_=found;
}
// True when the report of alerts.in.ua should be read now: an alert in Kyiv
// without a word of ballistic missiles so far. The request has to end before
// the next alert check, and there has to be enough free memory.
bool MiniClient::ballisticDue(uint32_t now) const {
  if(!alertsEnabled_||regionalMode()||!ballistic_.due(now))return false;
  if(alerts_.state(now)!=Alert::Active||(alerts_.threats()&Ballistic))return false;
  return fitsBeforeAlert(now,kTargetsWorstMs)&&
         platformMaxFreeBlock()>=kTargetsMinBlock;   // checked last: slow
}
/** One request for the report of alerts.in.ua. A failed one changes nothing
 *  of what the panel knows about the alert. */
USP_STEP void MiniClient::serviceBallistic() {
  BallisticScan scan(ballistic_.start());
  ScanSink<BallisticScan> sink(scan,PSTR("report incomplete"));
  FetchDiag diag;
  const char* error="";
  bool tooLarge=false;
#if defined(ARDUINO_ARCH_ESP8266)
  const TrustRef trust=kGoogleRsaRoot;
#else
  const TrustRef trust=alertRoots(AlertServer::Kyiv);
#endif
  // No saved session: this server starts a new one each time, and those of
  // other servers must not be offered to it.
  FetchRequest rq{kBallisticUrl,trust,kTargetsRx,nullptr};
  rq.rsaOnly=true;
  rq.handshakeMs=uint16_t{kBallisticConnectMs};
  rq.httpMs=uint16_t{kBallisticHttpMs};
  rq.maxAgeSec=uint32_t{kBallisticMaxAgeSec};
  rq.tag=ballistic_.mark();
  rq.dated=true;
  if(fetchBody(rq,sink,FetchReport{diag,error,tooLarge})&&
     diag.status!=HTTP_CODE_NOT_MODIFIED&&!scan.done())error=PSTR("report has another form");
  networkDone_=millis();
  networkTried_=true;
  ballistic_.finish(scan.found(),diag.status,error,networkDone_);
}
#endif  // USP_MINI_TARGETS
#if USP_MINI_ALERT_MAP
// ---- Alert map (MiniAlertMap.h) --------------------------------------------
// The map's own request keeps the limits of the target list (kTargets...):
// it never delays an alert check.
#if !USP_MINI_TARGETS
#error "USP_MINI_ALERT_MAP needs USP_MINI_TARGETS=1"
#endif
// Switched off: the levels are forgotten. Switched on: they come with the
// next check of the region, or with the map's own first request.
void MiniClient::setAlertMap(bool enabled) {
  if(enabled==mapEnabled_)return;
  mapEnabled_=enabled;
  mapStore_.clear();
  mapTried_=false;
  mapStatus_=0;
  mapError_=enabled?PSTR("not checked"):PSTR("disabled");
}
// Keep the levels of a list that was read to its end without an error.
void MiniClient::noteAlertMap(const AlertMap& seen,uint32_t version) {
  mapError_=mapStore_.accept(seen,version,millis())?"":PSTR("conflicting list");
}
// True when the map should ask for the list itself now: nothing else reads
// it, the wait after the last request is over, NEPTUN did not ask the alert
// checks for a pause, the request surely ends
// before the next alert check, and there is enough free memory.
bool MiniClient::alertMapDue(uint32_t now) const {
  if(!mapEnabled_||!mapAsksItself(alertServer(),alertsEnabled_))return false;
  if(mapTried_&&uint32_t(now-mapAt_)<mapDelay_)return false;
  if(source_.neptunRests(now))return false;
  return fitsBeforeAlert(now,kTargetsWorstMs)&&lowPriorityReady(kTargetsMinBlock);
}
/** One request of the map to the regional alert list (NEPTUN). */
USP_STEP void MiniClient::serviceAlertMap() {
  RegionalFrame frame;   // only the version of the list is used here
  AlertMap seen;
  FetchDiag diag;
  bool tooLarge=false;
  RegionalChoice all;
  all.map=&seen;
  ParserSink<RegionalParser,RegionalFrame> sink(all,frame,kRegionalMax,
      PSTR("regional body incomplete or invalid"));
  FetchRequest rq{kRegionalUrl,alertRoots(AlertServer::Neptun),mapRx_,&neptunSession};
  rq.handshakeMs=uint16_t{kTargetsConnectMs};
  rq.httpMs=uint16_t{kTargetsHttpMs};
  if(fetchBody(rq,sink,FetchReport{diag,mapError_,tooLarge}))noteAlertMap(seen,frame.version);
  else neptunSession.clear();
  sourceFails_.note(Source::Map,textEmpty(mapError_),diag.status!=0);
#if defined(ARDUINO_ARCH_ESP8266)
  alertTrust_[uint8_t(AlertServer::Neptun)].finish(diag.status,diag.tls);
#endif
  mapRx_=nextRx(mapRx_,tooLarge);
  mapStatus_=int16_t(diag.status);
  mapTried_=networkTried_=true;
  mapAt_=networkDone_=millis();
  mapDelay_=mapDelay(diag.status);
}
// Switched on or off, or another region enlarged: the kinds are forgotten.
void MiniClient::setMapKinds(bool enabled,uint8_t enlarged) {
  if(enabled==kindsEnabled_&&enlarged==kindsEnlarged_)return;
  kindsEnabled_=enabled;
  kindsEnlarged_=enlarged;
  kindsStore_.clear();
  kindsTried_=false;
  kindsError_=enabled?PSTR("not checked"):PSTR("disabled");
}
// True when the map should ask for the target list itself now. During the
// alert of the panel's own region serviceTargets() reads it, and the map
// takes the kinds from there. Otherwise the rules are those of the map's
// list of levels (alertMapDue()).
bool MiniClient::mapKindsDue(uint32_t now) const {
  if(!kindsEnabled_||ownTargets())return false;
  if(kindsTried_&&uint32_t(now-kindsAt_)<mapKindsDelay(kindsRefused_))return false;
  if(source_.neptunRests(now))return false;
  return fitsBeforeAlert(now,kTargetsWorstMs)&&lowPriorityReady(kTargetsMinBlock);
}
/** One request of the map to the target list (NEPTUN). It changes nothing
 *  of what the panel knows about its own alert. */
USP_STEP void MiniClient::serviceMapKinds() {
  RegionalTargets unused;   // the summary for the own region: not needed here
  AreaKinds seen(kindsEnlarged_);
  FetchDiag diag;
  bool tooLarge=false;
  RegionalChoice all;
  all.kinds=&seen;
  ParserSink<TargetScanner,RegionalTargets> sink(all,unused,
      kTargetsMaxBytes,PSTR("target list incomplete or invalid"));
  FetchRequest rq{kTargetsUrl,alertRoots(AlertServer::Neptun),kTargetsRx,&neptunSession};
  rq.handshakeMs=uint16_t{kTargetsConnectMs};
  rq.httpMs=uint16_t{kTargetsHttpMs};
  if(fetchBody(rq,sink,FetchReport{diag,kindsError_,tooLarge}))kindsError_="";
  else neptunSession.clear();
  sourceFails_.note(Source::Targets,textEmpty(kindsError_),diag.status!=0);
#if defined(ARDUINO_ARCH_ESP8266)
  alertTrust_[uint8_t(AlertServer::Neptun)].finish(diag.status,diag.tls);
#endif
  networkTried_=true;
  networkDone_=millis();
  finishMapKinds(seen,diag);
}
// After any request for the target list: keep the kinds of a list that was
// read to its end (kindsError_ is ""), and plan the map's next request.
void MiniClient::finishMapKinds(const AreaKinds& seen,const FetchDiag& diag) {
  const bool ok=textEmpty(kindsError_);
  kindsAt_=millis();
  if(ok)kindsStore_.accept(seen,kindsAt_);
  kindsTried_=true;
  kindsRefused_=diag.status==403||diag.status==429;
}
#endif  // USP_MINI_ALERT_MAP

/** Book-keeping after any alert request: buffer size, timing, next check,
 *  and the time of the last valid answer (no error left: the answer was
 *  read and understood). */
void MiniClient::finishAlert(int status,bool tooLarge) {
  alertRx_=nextRx(alertRx_,tooLarge);
#if defined(ARDUINO_ARCH_ESP8266)
  alertTrust_[uint8_t(alertServer())].finish(status,alertDiag_.tls);
#endif
  alertAt_=networkDone_=millis();
  alertSuccess_.finish(alertAt_,alertError_);
  if(textEmpty(alertError_))sourceFails_.internetWorks();
  const TlsGateStats& seen=tlsGateStats();   // of this check: nothing ran in between
  alertSkip_.finish(alertAt_,alertError_,seen.free,seen.block);
#if USP_MINI_DIAG_REPORTS
  if(skippedForMemory(alertError_))++alertMemorySkips_;
#endif
  networkTried_=true;
  alertDelay_=alertRetryDelay(status,alertError_,alertRetry_);
#if USP_MINI_SPORTS
  if(alertStarvedAgain())yieldSports();
#endif
  noteAlertServer(status,tooLarge);
}

/** After an alert check: which server is next, and when. */
void MiniClient::noteAlertServer(int status,bool tooLarge) {
  AlertCheckEnd end;
  end.ok=textEmpty(alertError_);
  end.status=status;
  end.noMemory=skippedForMemory(alertError_);
  end.tooLarge=tooLarge;
  const AlertServer before=source_.server();
  alertDelay_=source_.finish(end,alertAt_,alertDelay_);
  if(source_.server()!=before)alertServerChanged();
}
/** The next alert check goes to another server. */
void MiniClient::alertServerChanged() {
  alertRx_=4096;   // its records have their own size
  // Kyiv Digital and siren.pp.ua keep their session in the same place.
  if(!regionalMode())alertSession.clear();
}

/**
 * Take over a regional list that was read without an error.
 *
 * @param frame what the list says about the chosen region; not used after
 *              the answer 304: then the list before it still holds
 * @param seen  the levels of all regions, or nullptr without the alert map
 */
void MiniClient::acceptRegional(RegionalFrame& frame,const AlertMap* seen) {
  const uint32_t now=millis();
  if(alertDiag_.status==HTTP_CODE_NOT_MODIFIED) {
    if(!regional_.repeat(now))alertError_=PSTR("regional list unknown");
    return;
  }
  // siren.pp.ua gives its lists no version: they are counted here.
  if(alertServer()==AlertServer::Siren) {
    frame.version=++sirenLists_;
    memcpy(sirenOldest_,frame.oldest,sizeof(sirenOldest_));
  }
  if(!regional_.observe(alertRegion(),frame,now))alertError_=PSTR("regional conflicting frame");
#if USP_MINI_ALERT_MAP
  else if(seen)noteAlertMap(*seen,frame.version);
#else
  (void)seen;
#endif
}

namespace {
/** Read the answer of siren.pp.ua or of NEPTUN into `frame`. */
bool fetchRegional(bool siren,const FetchRequest& rq,const RegionalChoice& choice,
                   RegionalFrame& frame,const FetchReport& out) {
  const char* const failure=PSTR("regional body incomplete or invalid");
  if(siren) {
    ParserSink<SirenParser,RegionalFrame> sink(choice,frame,kRegionalMax,failure);
    return fetchBody(rq,sink,out);
  }
  ParserSink<RegionalParser,RegionalFrame> sink(choice,frame,kRegionalMax,failure);
  return fetchBody(rq,sink,out);
}

/** The time a day ago, as siren.pp.ua writes it: "2026-12-26T20:54:00". */
void writeDayAgo(char (&out)[20]) {
  const time_t dayAgo=time(nullptr)-86400;
  struct tm parts;
  gmtime_r(&dayAgo,&parts);
  USP_SNPRINTF(out,sizeof(out),"%04d-%02d-%02dT%02d:%02d:%02d",parts.tm_year+1900,
               parts.tm_mon+1,parts.tm_mday,parts.tm_hour,parts.tm_min,parts.tm_sec);
}
}  // namespace

/**
 * Kyiv while Kyiv Digital does not answer: take over what siren.pp.ua says
 * (in regional_). An alert counts at once, and the causes that Kyiv Digital
 * named before stay. "No alert" goes on with an all-clear that is still
 * fresh; an alert, or a state that is not known, needs the whole minute
 * without an alert (MiniRegionalState.h).
 */
void MiniClient::acceptKyivBackup() {
  const uint32_t now=millis();
  const RegionalDisplay said=regional_.state(now);
  if(alertOf(said)==Alert::Active)alerts_.accept(true,now,alerts_.threats());
  else if(said==RegionalDisplay::Clear||alerts_.state(now)==Alert::Clear) {
    alerts_.accept(false,now);
#if USP_MINI_TARGETS
    ballistic_.forget();
#endif
  }
}

/** One check at siren.pp.ua or NEPTUN, for a region or, while Kyiv Digital
 *  does not answer, for Kyiv (MiniAlertSource.h). */
USP_STEP void MiniClient::serviceRegionalAlert() {
  const AlertServer server=source_.server();
  const bool siren=server==AlertServer::Siren;
  RegionalFrame frame;
  bool tooLarge=false;
  alertDiag_=FetchDiag{};
  alertDiag_.rx=alertRx_;
  const uint32_t started=millis();
  const char* const district=regionalMode()?alertDistrict_:"";   // Kyiv has none
  RegionalChoice choice(alertRegion(),district);
  char dayAgo[20];
  writeDayAgo(dayAgo);
  choice.dayAgo=dayAgo;
  // A community stops counting after a day also when the list stays the
  // same: read all of it again then.
  if(sirenOldest_[0]&&strcmp(sirenOldest_,dayAgo)<0)sirenTag_[0]=0;
  char placeUrl[64];
  if(siren)sirenPlaceUrl(placeUrl,alertRegion(),district);
#if USP_MINI_ALERT_MAP
  AlertMap levels;   // the list of NEPTUN has the levels of all regions
  if(mapEnabled_&&!siren)choice.map=&levels;
  const AlertMap* const seen=choice.map;
#else
  const AlertMap* const seen=nullptr;
#endif
  SessionCache& session=siren?alertSession:neptunSession;
  FetchRequest rq{siren?placeUrl:kRegionalUrl,alertRoots(server),alertRx_,&session};
  rq.alertPoll=true;
  if(siren) { rq.tag=sirenTag_; rq.maxAgeSec=uint32_t{kSirenMaxAgeSec}; }
  const bool ok=fetchRegional(siren,rq,choice,frame,FetchReport{alertDiag_,alertError_,tooLarge});
  alertDiag_.elapsedMs=millis()-started;
  if(!regionalMode())regional_.forgetOldMisses(millis());
  if(ok)acceptRegional(frame,seen);
  else session.clear();
  if(!regionalMode()&&textEmpty(alertError_))acceptKyivBackup();
  // The mark belongs to the last list that was accepted.
  if(!siren||!textEmpty(alertError_))sirenTag_[0]=0;
  finishAlert(alertDiag_.status,tooLarge);
}

/** One request to the Kyiv alert state (Kyiv Digital). */
USP_STEP void MiniClient::serviceKyivAlert() {
  JsonDocument doc;
  bool tooLarge=false;
  FetchRequest rq{kAlertUrl,alertRoots(AlertServer::Kyiv),alertRx_,&alertSession};
  rq.alertPoll=true;
#if defined(ARDUINO_ARCH_ESP8266)
  // The short list is for the RSA certificate. With the full list the server
  // chooses, as it did before.
  rq.rsaOnly=!alertTrust_[uint8_t(AlertServer::Kyiv)].full();
#endif
  const bool ok=fetch(rq,doc,FetchReport{alertDiag_,alertError_,tooLarge});
  if (ok) {
    bool active=false;
    uint8_t threats=0;
    if (parseAlert(doc.as<JsonVariantConst>(),active,threats)) {
      alerts_.accept(active,millis(),threats);
      regional_.clear();   // the lists of the backup from before are over
      sirenTag_[0]=0;
#if USP_MINI_TARGETS
      ballistic_.follow(active,doc[USP_KEY("current")][USP_KEY("created_at")].as<const char*>(),
                        doc[USP_KEY("stats")][USP_KEY("total_alerts")]|int32_t(-1));
#endif
    } else alertError_=PSTR("invalid alert");
  }
  finishAlert(alertDiag_.status,tooLarge);
}

/** What one forecast request asks for and where its result goes. */
struct MiniClient::ForecastJob {
  float lat, lon;
  Weather& out;               // filled only by a good answer
  FetchDiag& diag;
  const char*& error;         // "" after a good answer
  uint16_t& rx;
  TlsGateReceipt* receipt;    // memory check details, or nullptr
};

/**
 * One forecast request (Open-Meteo) for one place. Both weather places
 * use it, one after the other: never two connections at once.
 *
 * @param status gets the HTTP code (negative for a transport error).
 * @return true when `job.out` got a good forecast.
 */
USP_STEP bool MiniClient::fetchForecast(const ForecastJob& job,int& status) {
  TrustRef trust=kWeatherRoots;
#if defined(ARDUINO_ARCH_ESP8266)
  if(weatherTrust_.profile()==WeatherTrustProfile::X1)trust=kWeatherX1;
#endif
  JsonDocument doc;
  bool tooLarge=false,ok=false;
  const unsigned capacity=weatherUrlCapacity(forecastDays_);
  std::unique_ptr<char[]> url(new(std::nothrow) char[capacity]);
  FetchRequest rq{nullptr,trust,job.rx,&weatherSession};
  rq.ownedUrl=&url;
  rq.admission=job.receipt;
  rq.hubAgeSec=kHubWeatherAgeSec;
  useShortDeadline(rq);
  if (!url || !weatherUrl(job.lat,job.lon,url.get(),capacity,forecastDays_)) {
    job.diag=FetchDiag{};
    job.error=PSTR("weather URL");
  } else if (fetch(rq,doc,FetchReport{job.diag,job.error,tooLarge})) {
    ok=parseWeather(doc.as<JsonVariantConst>(),job.out,forecastDays_);
    if(!ok)job.error=PSTR("invalid weather");
  }
  status=job.diag.status;
#if defined(ARDUINO_ARCH_ESP8266)
  // fetch() already clears the session on every transport failure.
  weatherTrust_.finish(status,job.diag.tls);
#endif
  job.rx=nextRx(job.rx,tooLarge);
  networkDone_=millis();
  networkTried_=true;
  return ok;
}

/** One weather request for the main place. */
USP_STEP void MiniClient::serviceWeather() {
  TlsGateReceipt* receipt=nullptr;
#if defined(ARDUINO_ARCH_ESP8266)
  weatherAdmission_=WeatherAdmission{};
  weatherAdmission_.profile=weatherTrust_.profile();
  receipt=&weatherAdmission_;
#endif
  int status=0;
  const ForecastJob job{latitude_,longitude_,weather_,weatherDiag_,weatherError_,weatherRx_,receipt};
  const bool ok=fetchForecast(job,status);
  if (ok) {
    weatherSeen_=true;
    weatherExpired_=false;
    weatherGood_=millis();
    weatherRevisions_.primaryChanged();
  }
  weatherAt_=networkDone_;
  weatherDelay_=sourceFails_.pauseAfter(Source::Weather,ok,status,
      savingDelay(weatherRetryDelay(status,weatherError_,weatherErrors_),ok,saving_),
      kLongestWeatherPauseMs);
}

// ---- Second weather place ---------------------------------------------------
void MiniClient::setWeather2(bool enabled,float lat,float lon,uint32_t id) {
  SecondWeather* old=weather2_.get();
  if(!enabled) {
    weather2NoMemory_=false;
    if(!old)return;          // off already
    sourceFails_.forgetPause(Source::Weather2);
    weather2_.reset();
    weatherRevisions_.secondaryChanged();
    return;
  }
  if(old&&old->lat==lat&&old->lon==lon&&old->id==id)return;
  if(old) {
    *old=SecondWeather{};    // another place: the same memory, an empty state
    sourceFails_.forgetPause(Source::Weather2);
  } else {
    // After a failed try memory is asked for again only a minute later.
    const uint32_t now=millis();
    if(!allocRetryDue(weather2NoMemory_,now,weather2NoMemoryAt_))return;
    weather2_.reset(new(std::nothrow) SecondWeather);
    weather2NoMemory_=!weather2_;
    weather2NoMemoryAt_=now;
    if(!weather2_)return;    // no memory now: nothing changed
  }
  weather2_->lat=lat;
  weather2_->lon=lon;
  weather2_->id=id;
  weatherRevisions_.secondaryChanged();   // the screen of the second place is drawn again
}
bool MiniClient::weather2Fresh() const {
  const SecondWeather* w=weather2_.get();
  if(!w)return false;
  return weatherSampleFresh(w->seen, w->expired, millis(), w->good);
}
// True when the second place should be asked now: it is set, the wait
// after its last request is over.
bool MiniClient::weather2Due(uint32_t now) const {
  const SecondWeather* w=weather2_.get();
  if(!w||(w->tried&&uint32_t(now-w->at)<w->delay))return false;
  // The state of the place is new after its screen was switched on again,
  // so the time of the last request is also kept outside of it.
  return pauseOver(weather2Asked_,now,weather2AskedAt_,kWeather2GapMs);
}
/** One weather request for the second place. */
USP_STEP void MiniClient::serviceWeather2() {
  SecondWeather& w=*weather2_;
  int status=0;
  w.tried=true;
  ++weather2Requests_;
  const ForecastJob job{w.lat,w.lon,w.data,w.diag,w.error,w.rx,nullptr};
  const bool ok=fetchForecast(job,status);
  if (ok) {
    w.seen=true;
    w.expired=false;
    w.good=millis();
    weatherRevisions_.secondaryChanged();
  }
  w.at=networkDone_;
  weather2Asked_=true;
  weather2AskedAt_=networkDone_;
  w.delay=sourceFails_.pauseAfter(Source::Weather2,ok,status,
      savingDelay(weatherRetryDelay(status,w.error,w.errors),ok,saving_),kLongestWeatherPauseMs);
}

// Select one optional feed. Keep selection scratch off the network stack.
USP_STEP uint8_t MiniClient::backgroundTurn(uint32_t now) {
  uint8_t due=0;
  if(weather2Due(now))due|=RunCity2;
#if !USP_MINI_DIAG_REPORTS   // the diagnostic firmware is updated only by hand
  if(updateDue(now))due|=RunUpdate;
#endif
#if USP_MINI_CURRENCY
  if(currencyDue(now))due|=RunCurrency;
#endif
#if USP_MINI_CRYPTO
  if(cryptoDue(now))due|=RunCrypto;
#endif
  if(airDue(now))due|=RunAir;
#if USP_MINI_FUEL
  const int fuelFile=fuelDue(now);
  if(fuelFile>=0)due|=RunFuel;
#endif
#if USP_MINI_SPORTS
  if(sportsDue(now)>=0)due|=RunSports;
#endif
  if(!due||!lowPriorityReady())return 0;
  return nextBackground(due,firstBackground_);
}

/**
 * Power first, then one optional feed in a free alert and weather window.
 *
 * @return true when this free time is used or kept for the schedule
 */
USP_STEP bool MiniClient::serviceLowPriority(uint32_t now) {
  // A TLS connect can run past its deadline, so a schedule request starts
  // only when it fits before the next alert (and weather) check.
  const bool alertClear=!alertsEnabled_||powerWindow(now,alertAt_,alertDelay_);
  const bool weatherClear=!weatherEnabled_||powerWindow(now,weatherAt_,weatherDelay_);
  if(!alertClear||!weatherClear)return false;
  // Give a due schedule first use of this window. An unfinished Summary
  // expires inside servicePower, even when the other feeds are also due.
  if(servicePower(now))return true;
  const uint8_t turn=backgroundTurn(now);
#if USP_MINI_DIAG_REPORTS
  if(!turn)return serviceDiag(now);
#endif
  switch(turn){
    case RunCity2: serviceWeather2();break;
#if !USP_MINI_DIAG_REPORTS
    case RunUpdate: serviceUpdate();break;
#endif
#if USP_MINI_CURRENCY
    case RunCurrency: serviceCurrency();break;
#endif
#if USP_MINI_CRYPTO
    case RunCrypto: serviceCrypto();break;
#endif
    case RunAir: serviceAir();break;
#if USP_MINI_FUEL
    case RunFuel: {
      const int file=fuelDue(now);
      if(file>=0)serviceFuel(file);
      break;
    }
#endif
#if USP_MINI_SPORTS
    case RunSports: {
      const int file=sportsDue(now);
      if(file>=0)serviceSports(file);
      break;
    }
#endif
  }
  return turn!=0;
}

/** The free memory that the next alert check asks for before it starts
 *  (admitTls()). */
waitingclients::Room MiniClient::alertRoom() const {
#if defined(ARDUINO_ARCH_ESP8266)
  const bool shortList=!alertTrust_[uint8_t(alertServer())].full();
#else
  const bool shortList=false;
#endif
  return {tlsFreeNeed(alertRx_,tlsTrustHeap(shortList,true)),tlsBlockNeed(alertRx_)};
}

/** One alert check (Kyiv or the region) that is due now. */
void MiniClient::serviceAlertCheck(uint32_t now) {
  // Remember the longest delay of an alert check (for /api/status).
  if (alertTried_) {
    const uint32_t late=alertLateMs(now,alertAt_,alertDelay_);
    if (late>alertLateMaxMs_) alertLateMaxMs_=late;
  }
  ++alertChecks_;
  alertTried_=true;
  // The server first: the memory to ask for depends on it.
  const AlertServer before=source_.server();
  if(source_.choose(now)!=before)alertServerChanged();
  // Alerts first: a large web request gives way, and every other one when
  // the check would not start for lack of memory (issue #307).
  webPortalMakeRoom(alertRoom());
  g_linkWatch.asks(serverBit(alertServer()));
  if(alertServer()==AlertServer::Kyiv)serviceKyivAlert();
  else serviceRegionalAlert();
#if defined(ARDUINO_ARCH_ESP8266)
  if(!g_linkWatch.wantsJoin(millis(),source_.servers())||webPortalNeedsNetwork())return;
  const Rejoin result=netRejoin();
  if(result!=Rejoin::NotNow)g_linkWatch.joined(result==Rejoin::Accepted);
#endif
}

/** One step of the network work: at most one request per call. */
void MiniClient::service() {
  uint32_t now=millis();
  expireUpdateNotice(now);
#if USP_MINI_CURRENCY
  expireRates(now);
#endif
#if USP_MINI_CRYPTO
  expireCrypto(now);
#endif
  expireAir(now);
  alertSuccess_.tick(now);   // a very old answer stays very old
#if USP_MINI_ALERT_MAP
  mapStore_.tick(now);
  kindsStore_.tick(now);
#endif
#if USP_MINI_POWER
  serviceHostWatch(now);   // in the background: needs no free network turn
  mainsSince_.update(svitlobotMains(),now);
#endif
  // Also without a network: the new day starts with the plan known for it.
  if(powerRuntime_&&clockSynced()&&startPowerDay(powerRuntime_->snapshot,int64_t(time(nullptr))))
    ++powerRevision_;
  if (!netConnected()) return;
  // Without the right time only the requests in plain HTTP run (Shelly and
  // SvitloBot): they need no clock, and the HTTPS sources (alerts, weather,
  // schedule) are not fetched, so nothing has to be kept free for them.
  const bool synced=clockSynced();
  // While both servers of the place asked for a pause no check starts. The
  // alert then becomes "old" and "unknown" by itself, never clear.
  const bool serverReady=source_.ready(now);
  const bool alertDue=synced&&serverReady&&
      alertCheckDue(alertsEnabled_,alertTried_,now,alertAt_,alertDelay_);
  // Every other download waits while the web page takes in a large body
  // (at most 3 s): the page needs the memory in one piece to read it.
  if (!alertDue && webPortalTakingLargeBody()) return;
  // A due alert check does not wait for the pause after the last download.
  if (networkGapHolds(alertDue,networkTried_,now,networkDone_)) return;
  if (!synced) { loopdiag::mark('L'); serviceLan(now,false); return; }
  if (alertDue) { loopdiag::mark('A'); serviceAlertCheck(now); return; }  // no simultaneous TLS clients
  // The second request of a schedule update has to follow the first within
  // 15 s, so it does not wait for the target list or the Shelly: the free
  // time between two alert checks has room for one of them only (#290,
  // #326). The list then comes after the next alert check. A group that
  // cannot start gives up after these 15 s and holds nothing back.
  const bool groupWaits=powerRuntime_&&powerRuntime_->poll.groupNext();
  if (groupWaits) {
    loopdiag::mark('P');
    if (serviceLowPriority(now)) return;
  }
#if USP_MINI_TARGETS
  if (targetsDue(now)) { loopdiag::mark('T'); serviceTargets(); return; }
  if (ballisticDue(now)) { loopdiag::mark('B'); serviceBallistic(); return; }
#endif
  // The weather waits when its download could make the alert check late.
  if (weatherEnabled_ && (!weatherTried_ || uint32_t(now-weatherAt_)>=weatherDelay_) &&
      fitsBeforeAlert(now,kWeatherFitMs)) {
    weatherTried_=true;
    loopdiag::mark('W');
    serviceWeather();
    return;
  }
#if USP_MINI_ALERT_MAP
  if (alertMapDue(now)) { loopdiag::mark('M'); serviceAlertMap(); return; }
  if (mapKindsDue(now)) { loopdiag::mark('K'); serviceMapKinds(); return; }
#endif
  loopdiag::mark('L');
  if (serviceLan(now,true)) return;
  loopdiag::mark('P');
  serviceLowPriority(now);
}
}
