// Release build: the schedule summary is parsed while it streams in.
#include "StreamingSummary.h"
#include "MiniClient.h"
#include "config.h"
#include "MiniTrust.h"
#include "MiniPollPolicy.h"
#include "MiniHttpBody.h"
#include "MiniRegionalFraming.h"
#include "MiniRegionalTargets.h"
#include "MiniTickerStream.h"
#include "MiniCities.h"
#include "Clock.h"
#include "Net.h"
#include "TlsGate.h"
#include "Platform.h"
#include "MiniCurrentStack.h"
#include "MiniPowerBudget.h"
#include "MiniPowerSpan.h"
#include "MiniHostPing.h"
#if defined(ARDUINO_ARCH_ESP8266) && USP_MINI_SHELLY
#include "MiniShellyCompactReader.h"
#endif
#if defined(ARDUINO_ARCH_ESP8266)
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#endif
#include <memory>
#include <new>
#include <string.h>

namespace uspmini {
namespace {
constexpr size_t kBodyMax = 2048;
constexpr uint32_t kHandshakeMs = 20000;
constexpr uint32_t kHttpMs = 6000;
constexpr uint32_t kNetworkGapMs = 2000;
constexpr uint32_t kWeatherFreshMs = 2700000;
constexpr char kAlertUrl[] = "https://kyiv.digital/open-api/air-alert/state";
constexpr char kRegionalUrl[] = "https://neptun.in.ua/api/v1/alerts";
constexpr char kPowerBase[] = "https://svitlopulse.andrewboyko.name/api/v1";
constexpr uint32_t kPowerStackGate=1800;
constexpr uint32_t kPowerHeapGate=24576;
// After a watchdog or crash restart the first schedule request waits this
// long, so a failing request cannot keep the panel in a restart loop.
constexpr uint32_t kPowerFaultHoldMs=900000;

/** Return true when the last restart came from a watchdog or a crash. */
bool restartedAfterFault() { return platformRestartedAfterFault(); }
constexpr size_t kRegionalMax=65535;
// Exchange rate sources (MiniCurrency.h), in CurrencySource order.
constexpr const char* kCurrencyUrls[]={
    "https://api.privatbank.ua/p24api/pubinfo?json&exchange&coursid=11",
    "https://api.monobank.ua/bank/currency",
    "https://bank.gov.ua/NBUStatService/v1/statdirectory/exchange?json"};
// The National Bank's answer comes through a cache (Cloudflare): it may be
// up to an hour old, which is fine for a rate set once a day.
constexpr uint32_t kCurrencyMaxAgeSec=3600;
constexpr char kMonoTooLarge[]="monobank needs more memory than the ESP8266 has";
#if USP_MINI_TARGETS
// NEPTUN target list, read during a regional alert (MiniRegionalTargets.h).
// It is a "nice to have": it never delays an alert check, never runs when
// memory is short, and is asked at most every 90 seconds.
constexpr char kTargetsUrl[]="https://neptun.in.ua/api/v1/threats";
constexpr uint16_t kTargetsRx=4096;          // fixed: never grows like alertRx_
constexpr uint32_t kTargetsPollMs=90000;     // while the regional alert lasts
constexpr uint32_t kUnplacedWaitMs=60000;    // how long a missile without a region counts
constexpr uint32_t kTargetsRetryMs=180000;   // after a failed request
constexpr uint32_t kTargetsFreshMs=300000;   // older kinds are no longer shown
constexpr uint32_t kTargetsBudgetMs=7000;    // whole request, hard limit
constexpr uint32_t kTargetsHttpMs=4000;      // waiting for one answer
constexpr uint32_t kTargetsWorstMs=7500;     // budget plus closing the link
constexpr uint32_t kTargetsMinBlock=12288;   // largest free block needed first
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
// SvitloBot (plain HTTP, MiniSvitlobot.h). The answer is not read: only its
// HTTP code counts (200: the service took the request).
constexpr uint16_t kSvitlobotTimeoutMs=2000;
// Longest a SvitloBot request can take: connect and answer each wait up to
// kSvitlobotTimeoutMs, plus spare time for the name lookup (usually kept
// from the last time). It starts only when this much time is left before
// the next alert check.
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
#else
constexpr char kSvitlobotModel[]="NM-TV-154";
#endif
#else
constexpr char kSvitlobotModel[]="SmallTV-Ultra";
#endif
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
SessionCache alertSession, weatherSession, tickerSession;
// HTTPClient clones WiFiClient. Preserve the derived type and share timing
// state with the original client. The state outlives HTTPClient and its clone.
struct DeadlineState {
  uint32_t start=millis();
  uint32_t budget=kHandshakeMs;
  uint32_t handshakeMs=0;
  uint32_t httpBudget=kHttpMs;
};
#if defined(ARDUINO_ARCH_ESP32)
/**
 * TLS client of the ESP32 with one time limit for the whole request: first
 * the connection and handshake, then the HTTP answer (DeadlineState).
 * Certificates are checked against the list given with setCACert().
 */
class DeadlineClient final : public NetworkClientSecure {
 public:
  explicit DeadlineClient(DeadlineState& state) : state_(state) {}
  bool expired() const { return uint32_t(millis()-state_.start)>=state_.budget; }
  uint32_t handshakeMs() const { return state_.handshakeMs; }
  /** The last TLS error code (0: none). */
  int lastTlsError() { return lastError(nullptr,0); }
  using NetworkClientSecure::connect;
  // HTTPClient connects with this one (host, port, time limit).
  int connect(const char* host,uint16_t port,int32_t) override {
    const uint32_t elapsed=millis()-state_.start;
    if (elapsed>=state_.budget) return 0;
    const uint32_t left=state_.budget-elapsed;
    setHandshakeTimeout((left+999)/1000);   // whole seconds
    const uint32_t started=millis();
    const int ok=NetworkClientSecure::connect(host,port,int32_t(left));
    state_.handshakeMs=millis()-started;
    if (!ok || expired()) return 0;
    state_.start=millis();
    state_.budget=state_.httpBudget;
    setTimeout(state_.httpBudget);
    return ok;
  }
  int available() override { return expired()?0:NetworkClientSecure::available(); }
  uint8_t connected() override { return expired()?0:NetworkClientSecure::connected(); }
  int read() override { return expired()?-1:NetworkClientSecure::read(); }
  int read(uint8_t* p,size_t n) override {
    return expired()?-1:NetworkClientSecure::read(p,n);
  }
  int peek() override { return expired()?-1:NetworkClientSecure::peek(); }
  size_t write(uint8_t c) override { return write(&c,1); }
  size_t write(const uint8_t* p,size_t n) override {
    return expired()?0:NetworkClientSecure::write(p,n);
  }
 private:
  DeadlineState& state_;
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
    if (expired()) return 0;
    setTimeout(state_.budget);
    const uint32_t started=millis();
    const int ok=WiFiClientSecure::connect(host,port);
    state_.handshakeMs=millis()-started;
    if (!ok || expired()) return 0;
    state_.start=millis();
    state_.budget=state_.httpBudget;
    setTimeout(state_.httpBudget);
    return ok;
  }
  int available() override { return expired()?0:WiFiClientSecure::available(); }
  uint8_t connected() override { return expired()?0:WiFiClientSecure::connected(); }
  int read() override { return expired()?-1:WiFiClientSecure::read(); }
  int read(uint8_t* p,size_t n) override {
    return expired()?-1:WiFiClientSecure::read(p,n);
  }
  int peek() override { return expired()?-1:WiFiClientSecure::peek(); }
  size_t peekAvailable() override {
    return expired()?0:WiFiClientSecure::peekAvailable();
  }
  size_t write(uint8_t c) override { return write(&c,1); }
  size_t write(const uint8_t* p,size_t n) override {
    return expired()?0:WiFiClientSecure::write(p,n);
  }
  /** The last TLS error code (0: none). */
  int lastTlsError() { return getLastSSLError(); }
 private:
  DeadlineState& state_;
};
// BearSSL's error for a TLS record larger than the receive buffer.
constexpr int kTlsTooLarge=BR_ERR_TOO_LARGE;
static_assert(kWeatherUntrustedChain==BR_ERR_X509_NOT_TRUSTED,"Weather trust error binding");
static_assert(kPowerUntrustedChain==BR_ERR_X509_NOT_TRUSTED,"BearSSL trust error binding");
#endif

// Use the original client's shared TLS context to read bounded body bytes.
// This avoids HTTPClient's sendSize/peek-buffer transfer path.
class BodyReader {
 public:
  explicit BodyReader(DeadlineClient& client) : client_(client) {}
  int next() {
    while (!client_.expired()) {
      if (client_.available()>0) return client_.read();
      if (!client_.connected()) return -1;
      delay(1);
    }
    return -1;
  }
 private:
  DeadlineClient& client_;
};

constexpr size_t kSummaryMax=StreamingSummary::kCap;

/**
 * Read the whole schedule summary from the network and check it.
 *
 * Every byte goes through a small streaming JSON checker, so the full
 * summary never has to be held in memory at once.
 *
 * @param framed  reader that removes HTTP chunk markers.
 * @param out     receives the summary revision and time when valid.
 * @return true only for a complete, well-formed and recent summary.
 */
template<class Reader> bool readSummary(Reader& framed,PowerSummary& out) {
  std::unique_ptr<StreamingSummary> parser(new(std::nothrow) StreamingSummary);
  if(!parser)return false;
  for(int c=framed.next();c>=0;c=framed.next()){
    const char byte=char(c);
    if(!parser->feed(&byte,1))return false;
  }
  // Clock was checked before the request; the parser also checks freshness.
  return parser->finish(int64_t(time(nullptr)),out)&&out.real;
}

/**
 * Read a streamed body with `Parser` (RegionalParser or TargetScanner)
 * without storing it, and note the result in `diag`.
 *
 * @return true only for a complete, valid body that came before the deadline.
 */
template<template<class> class Parser,class Out>
bool streamBody(BodyReader& reader,int expected,bool chunked,uint32_t limit,
                RegionalChoice selected,Out& out,DeadlineClient& client,
                FetchDiag& diag,bool& recordTooLarge) {
  using Framed=FramedReader<BodyReader>;
  Framed framed(reader,expected,chunked,limit);
  // The parser lives on the heap: the loop stack is small.
  std::unique_ptr<Parser<Framed>> parser(new(std::nothrow) Parser<Framed>(framed));
  if(parser)parser->setDistrict(selected.district);
  const bool complete=parser && parser->parse(selected.region,out) &&
      framed.complete() && !client.expired();
  const uint32_t bytes=framed.bytes();
  diag.bodyBytes=uint16_t(bytes>0xFFFF?0xFFFF:bytes);
  diag.bodyResult=complete?int(bytes):-1;
  diag.tls=client.lastTlsError();
  recordTooLarge=diag.tls==kTlsTooLarge;
  return complete;
}

/**
 * Read an exchange rate answer byte by byte into `scan` (MiniCurrency.h),
 * without storing it, and note the result in `diag`.
 *
 * @return true when the whole answer came before the deadline and every
 *         byte was accepted (scan.finish() then tells whether it had rates).
 */
bool scanCurrency(BodyReader& reader,int expected,bool chunked,CurrencyScan& scan,
                  DeadlineClient& client,FetchDiag& diag,bool& recordTooLarge) {
  FramedReader<BodyReader> framed(reader,expected,chunked,kCurrencyBodyMax);
  bool accepted=true;
  for(int c=framed.next();c>=0&&accepted;c=framed.next())accepted=scan.feed(char(c));
  const bool complete=accepted&&framed.complete()&&!client.expired();
  const uint32_t bytes=framed.bytes();
  diag.bodyBytes=uint16_t(bytes>0xFFFF?0xFFFF:bytes);
  diag.bodyResult=complete?int(bytes):-1;
  diag.tls=client.lastTlsError();
  recordTooLarge=diag.tls==kTlsTooLarge;
  return complete;
}

bool fetchBody(const char* url, const char* trust, uint16_t rx,
               std::unique_ptr<char[]>* body,size_t& size,const char*& error,int& status,
               bool& recordTooLarge, FetchDiag& diag, SessionCache& session,
               RegionalFrame* regional=nullptr,RegionalChoice selected=31,bool power=false,
               PowerSummary* summary=nullptr,RegionalTargets* targets=nullptr,
               uint32_t maxAgeSec=15,CurrencyScan* currency=nullptr,
               CryptoRates* ticker=nullptr,TlsGateReceipt* admission=nullptr) {
  status=0;
  recordTooLarge=false;
  if (!netConnected() || !clockSynced()) { error="wifi or NTP"; return false; }
  // Trust objects use heap too: construct after an initial conservative gate.
  const uint32_t blockNeed=max(uint32_t(TLS_LARGEST_BLOCK),uint32_t(rx+1024));
  const bool preReady=tlsHeapReady(rx+4096,blockNeed);
  if(admission){
    const auto& g=tlsGateStats();
    admission->before(g.free,g.block,rx+4096+TLS_HANDSHAKE_COST+WifiReserveFreeHeap,blockNeed);
  }
  if(!preReady){error="TLS heap before trust";return false;}
#if defined(ARDUINO_ARCH_ESP8266)
  BearSSL::X509List roots(trust);
  const auto count=roots.getCount();
  if(!count){
    if(admission)admission->after(ESP.getFreeHeap(),platformMaxFreeBlock(),
        rx+2048+TLS_HANDSHAKE_COST+WifiReserveFreeHeap,0);
    error="trust anchors unavailable";return false;
  }
  const bool postReady=tlsHeapReady(rx+2048,blockNeed);
  if(admission){
    const auto& g=tlsGateStats();
    admission->after(g.free,g.block,rx+2048+TLS_HANDSHAKE_COST+WifiReserveFreeHeap,count);
  }
  if(!postReady){error="TLS heap after trust";return false;}
#endif
  if(admission)admission->admit();
  DeadlineState deadline;
  if(power){deadline.budget=kPowerHandshakeMs;deadline.httpBudget=kPowerHttpMs;}
#if USP_MINI_TARGETS
  if(targets){deadline.budget=kTargetsBudgetMs;deadline.httpBudget=kTargetsHttpMs;}
#endif
  DeadlineClient client(deadline);
#if defined(ARDUINO_ARCH_ESP32)
  // mbedTLS reads the certificate list itself and checks the dates against
  // the system clock (synced above); the receive buffer size is fixed.
  client.setCACert(trust);
  (void)session;
#else
  client.setTrustAnchors(&roots);
  client.setSession(session.get());
  client.setX509Time(time(nullptr));
  client.setBufferSizes(rx,512);
#endif
  client.setTimeout(deadline.budget);
  HTTPClient http;
  http.setTimeout(deadline.httpBudget);
  http.useHTTP10(false);
  http.setReuse(false);
  http.setUserAgent("USP-Mini/" FW_VERSION);
  if (!http.begin(client,url)) { error="HTTP begin"; return false; }
  const char* headers[]={"Age","Transfer-Encoding","Content-Encoding"};
  http.collectHeaders(headers,3);
  http.addHeader("Accept","application/json");
  http.addHeader("Cache-Control","no-cache");
  status=http.GET();
  diag.status=status;
  diag.handshakeMs=client.handshakeMs();
  diag.tls=client.lastTlsError();
  if (status!=HTTP_CODE_OK || client.expired()) {
    recordTooLarge=status<0 && diag.tls==kTlsTooLarge;
    error=status==429?"rate limited":status==403?"access denied":
          client.expired()?"request deadline":status<0?"HTTP transport":"HTTP status";
    return false;
  }
  const String age=http.header("Age");
  size_t limit=regional?kRegionalMax:summary?kSummaryMax:kBodyMax;
  if(targets)limit=kTargetsMaxBytes;
  if(currency)limit=kCurrencyBodyMax;
  // A cached answer older than maxAgeSec seconds is refused.
  if ((http.hasHeader("Age") && !ageAcceptable(age.c_str(),maxAgeSec)) ||
      http.getSize()>int(limit)) {
    error="stale or oversized"; return false;
  }
  const int expected=http.getSize();
  const String transfer=http.header("Transfer-Encoding");
  const String encoding=http.header("Content-Encoding");
  const bool chunked=transfer.equalsIgnoreCase("chunked");
  if ((!encoding.isEmpty() && !encoding.equalsIgnoreCase("identity")) ||
      (!transfer.isEmpty() && !chunked) ||
      (chunked ? expected>=0 : expected<=0)) {
    error="unsupported body framing"; return false;
  }
  BodyReader reader(client);
  if(summary) {
    // The summary (about 2.3 KB) is larger than the normal body buffer, so
    // it is checked byte by byte and never stored as a whole.
    FramedReader<BodyReader> framed(reader,expected,chunked,kSummaryMax);
    const bool complete=readSummary(framed,*summary)&&framed.complete()&&
        !client.expired();
    diag.bodyBytes=uint16_t(framed.bytes());
    diag.bodyResult=complete?int(framed.bytes()):-1;
    diag.tls=client.lastTlsError();
    recordTooLarge=diag.tls==kTlsTooLarge;
    http.end();
    if(!complete){error="summary incomplete or invalid";return false;}
    size=framed.bytes();
    return true;
  }
  if(regional) {
    const bool complete=streamBody<RegionalParser>(reader,expected,chunked,
        kRegionalMax,selected,*regional,client,diag,recordTooLarge);
    http.end();
    if(!complete){error="regional body incomplete or invalid";return false;}
    size=size_t(diag.bodyResult);
    return true;
  }
#if USP_MINI_TARGETS
  if(targets) {
    const bool complete=streamBody<TargetScanner>(reader,expected,chunked,
        kTargetsMaxBytes,selected,*targets,client,diag,recordTooLarge);
    http.end();
    if(!complete){error="target list incomplete or invalid";return false;}
    size=size_t(diag.bodyResult);
    return true;
  }
#endif  // USP_MINI_TARGETS
  if (ticker) {
    using Stream = TickerStream<DeadlineClient>;
    static_assert(sizeof(Stream) <= 384, "ticker memory budget exceeded");
    std::unique_ptr<Stream> data(new(std::nothrow) Stream(
        client, expected, chunked, []() { delay(1); }));
    const bool ok = data && data->read(*ticker) && !client.expired();
    size = data ? data->bytes() : 0;
    diag.bodyBytes = uint16_t(size);
    diag.bodyResult = ok ? int(size) : -1;
    diag.tls = client.lastTlsError();
    recordTooLarge = diag.tls == kTlsTooLarge;
    http.end();
    error = ok ? "" : (!data ? "ticker allocation" : "ticker incomplete or invalid");
    return ok;
  }
  if(currency) {
    const bool complete=scanCurrency(reader,expected,chunked,*currency,client,diag,recordTooLarge);
    http.end();
    if(!complete){error="rates incomplete or invalid";return false;}
    size=size_t(diag.bodyResult);
    return true;
  }
  const size_t capacity=httpBodyCapacity(expected,chunked,kBodyMax);
  if(!body||!capacity){error="body framing";return false;}
  body->reset(new(std::nothrow) char[capacity+1]);
  if(!*body){error="body allocation";return false;}
  const int bytes=readHttpBody(reader,expected,chunked,body->get(),capacity);
  diag.bodyResult=bytes;
  diag.bodyBytes=bytes>0?uint16_t(bytes):0;
  diag.tls=client.lastTlsError();
  recordTooLarge=diag.tls==kTlsTooLarge;
  const bool complete=bytes>0 && !client.expired();
  http.end();
  if (!complete) { error="body incomplete"; return false; }
  size=static_cast<size_t>(bytes);
  (*body)[size]=0;
  return true;
}

#if USP_MINI_SHELLY
#if defined(ARDUINO_ARCH_ESP8266)
// HTTP/1.0 requests do not guarantee an identity-encoded response.
class ShellyHTTPClient : public HTTPClient {
 public:
  bool identityBody() const {return _transferEncoding==HTTPC_TE_IDENTITY;}
};
struct ShellyTiming {
  static uint32_t now(){return millis();}
  static void idle(){delay(1);}
};
// Experimental: one compact reader, no separate clock or polling adapter.
static inline __attribute__((always_inline)) bool parseShellyBody(
    WiFiClient& client,int length,ShellyType type,ShellyStatus& out,
    const char*& error) {
  ShellyCompactReader<WiFiClient,ShellyTiming> reader(
      client,length,kShellyTimeoutMs);
  if(!reader.valid()){error="body framing";return false;}
  JsonDocument filter,doc;
  const uint8_t phases=type==ShellyType::ThreePhase?3:1;
  for(uint8_t i=0;i<phases;++i)filter[shellyField(type,i)]=true;
  if(deserializeJson(doc,reader,DeserializationOption::Filter(filter))
      ||!reader.finish()){error="body incomplete";return false;}
  for(uint8_t i=0;i<phases;++i){
    const auto v=doc[shellyField(type,i)];
    if(!v.is<float>()||!plausibleVoltage(v.as<float>())){
      error="no voltage in the answer";return false;
    }
    out.volts[i]=v.as<float>();
  }
  out.count=phases;error="";return true;
}
#endif
/**
 * Ask the Shelly for its status over plain HTTP and read the voltages.
 *
 * Only the voltage fields are kept from the answer (a JSON filter), so the
 * parse needs a few hundred bytes. The short timeout keeps a switched-off
 * Shelly from holding the panel.
 */
bool fetchShelly(const char* url,ShellyType type,ShellyStatus& out,
                 const char*& error) {
  WiFiClient client;
  client.setTimeout(kShellyTimeoutMs);
#if defined(ARDUINO_ARCH_ESP8266)
  ShellyHTTPClient http;
#else
  HTTPClient http;
#endif
  http.setTimeout(kShellyTimeoutMs);
  http.setReuse(false);
  http.useHTTP10(true);   // a plain body, never chunked
  if(!http.begin(client,url)){error="HTTP begin";return false;}
  const int status=http.GET();
  if(status!=HTTP_CODE_OK){
    error=status==401?"Shelly asks for a password":status<0?"Shelly not reachable":"HTTP status";
    http.end();return false;
  }
  if(http.getSize()>int(kShellyBodyMax)){error="answer too large";http.end();return false;}
#if defined(ARDUINO_ARCH_ESP8266)
  if(!http.identityBody()){error="body framing";http.end();return false;}
  const bool ok=parseShellyBody(http.getStream(),http.getSize(),type,out,error);
  http.end();
  return ok;
#else
  JsonDocument filter,doc;
  const uint8_t phases=type==ShellyType::ThreePhase?3:1;
  for(uint8_t i=0;i<phases;++i)filter[shellyField(type,i)]=true;
  const auto result=deserializeJson(doc,http.getStream(),DeserializationOption::Filter(filter));
  http.end();
  if(result){error="invalid JSON";return false;}
  for(uint8_t i=0;i<phases;++i){
    const auto v=doc[shellyField(type,i)];
    if(!v.is<float>()||!plausibleVoltage(v.as<float>())){error="no voltage in the answer";return false;}
    out.volts[i]=v.as<float>();
  }
  out.count=phases;
  error="";
  return true;
#endif
}
#endif  // USP_MINI_SHELLY

/**
 * Send one SvitloBot request over plain HTTP (no encryption: it costs no TLS
 * memory, the same way the ESPHome SvitloBot firmware works on the ESP8266).
 *
 * @param url    request address (svitlobotUrl())
 * @param status gets the HTTP code, or a negative number when the service
 *               was not reached
 * @param error  gets "" on success, otherwise a short English reason
 * @return true when the service answered 200
 */
bool fetchSvitlobot(const char* url,int& status,const char*& error) {
  WiFiClient client;
  client.setTimeout(kSvitlobotTimeoutMs);
  HTTPClient http;
  http.setTimeout(kSvitlobotTimeoutMs);
  http.setReuse(false);
  http.useHTTP10(true);   // a plain answer, never chunked
  http.setUserAgent("USP-Mini/" FW_VERSION);
#if defined(ARDUINO_ARCH_ESP32)
  http.setConnectTimeout(kSvitlobotTimeoutMs);   // the ESP32 waits 5 s by default
#endif
  if(!http.begin(client,url)){status=0;error="HTTP begin";return false;}
  status=http.GET();
  http.end();   // the answer itself is not needed
  if(status==HTTP_CODE_OK){error="";return true;}
  error=status==429?"too many requests (another device pings this channel?)":
        status==400||status==403||status==404?"rejected: check the channel key":
        status<0?"SvitloBot not reachable":"HTTP status";
  return false;
}

// TLS objects are destroyed before allocating the JSON parser's storage.
// `shortDeadline` gives the request the short time limits of a power
// schedule request, so it fits in the same gap between alert checks.
bool fetch(const char* url,const char* trust,uint16_t rx,JsonDocument& result,
           const char*& error,int& status,bool& recordTooLarge, FetchDiag& diag, SessionCache& session,
           bool shortDeadline=false,uint32_t maxAgeSec=15,
           TlsGateReceipt* admission=nullptr) {
  status=0;
  recordTooLarge=false;
  diag=FetchDiag{};
  diag.rx=rx;
  const uint32_t start=millis();
  std::unique_ptr<char[]> body;
  size_t size=0;
  const bool ok=fetchBody(url,trust,rx,&body,size,error,status,recordTooLarge,diag,session,
                          nullptr,31,shortDeadline,nullptr,nullptr,maxAgeSec,nullptr,nullptr,admission);
  diag.elapsedMs=millis()-start;
  if (!ok) { session.clear(); return false; }
  if (deserializeJson(result,body.get(),size)) {
    error="invalid JSON"; return false;
  }
  error="";
  return true;
}
}  // namespace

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
  resetAlerts("region changed");
}
void MiniClient::setAlertDistrict(const char* key,const char* name) {
  if(!key)key="";
  strlcpy(alertDistrictName_,name?name:"",sizeof(alertDistrictName_));
  if(!strcmp(key,alertDistrict_))return;
  strlcpy(alertDistrict_,key,sizeof(alertDistrict_));
  regional_.clear();   // reports about the old place no longer count
  resetAlerts("district changed");
}
void MiniClient::setAlertsEnabled(bool enabled) {
  // When alerts come back on, an old alert from before must not flash on
  // the screen, so everything known about alerts is forgotten.
  if(enabled && !alertsEnabled_) {
    regional_.clear();
    resetAlerts("alerts switched on");
  }
  alertsEnabled_=enabled;
}
void MiniClient::resetAlerts(const char* reason) {
  alerts_=AlertState{};
  alertTried_=false;
  alertRx_=4096;
  alertSession.clear();
  alertDiag_=FetchDiag{};
  alertError_=reason;
#if USP_MINI_TARGETS
  forgetTargets();
#endif
}
RegionalDisplay MiniClient::regionalDisplay() const {
  return regional_.state(millis(),netConnected() && clockSynced());
}
uint8_t MiniClient::threats() const {
  if(!alertsEnabled_)return 0;
  if(!regionalMode())return alerts_.threats();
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
  if(regionalMode()) {
    const auto state=regionalDisplay();
    if(state==RegionalDisplay::Clear)return Alert::Clear;
    if(state==RegionalDisplay::ReportedWarning || state==RegionalDisplay::ReportedActive)
      return Alert::Active;
    if(state==RegionalDisplay::StaleWarning || state==RegionalDisplay::StaleActive)
      return Alert::StaleActive;
    return Alert::Unknown;
  }
  return alerts_.state(millis(),netConnected() && clockSynced());
}
bool MiniClient::weatherFresh() const {
  if (weatherSeen_ && uint32_t(millis()-weatherGood_)>=kWeatherFreshMs)
    weatherExpired_=true;
  return weatherSeen_ && !weatherExpired_;
}

void MiniClient::setWeatherLocation(float lat, float lon, uint32_t id,uint8_t days) {
  if(!validForecastDays(days))return;
  if (latitude_!=lat || longitude_!=lon || locationId_!=id || forecastDays_!=days) {
    forecastDays_=days;
    latitude_=lat;
    longitude_=lon;
    locationId_=id;
    weatherSeen_=false;
    weatherExpired_=false;
    weatherTried_=false;
    weatherError_="city changed";
    weatherDiag_=FetchDiag{};
#if defined(ARDUINO_ARCH_ESP8266)
    weatherAdmission_=WeatherAdmission{};
#endif
    ++revision_;
  }
}

void MiniClient::setPower(bool enabled,const char* op,const char* group) {
  // A build without the schedule (USP_MINI_POWER 0) keeps it switched off.
  enabled=USP_MINI_POWER&&enabled&&safeId(op,false)&&safeId(group,true);
  if(!enabled){
    if(powerRuntime_){delete powerRuntime_;powerRuntime_=nullptr;++powerRevision_;}
    powerEnabled_=false;powerAllocationTried_=false;powerError_="disabled";return;
  }
  if(powerRuntime_&&!strcmp(op,powerRuntime_->op)&&!strcmp(group,powerRuntime_->group))return;
  if(powerRuntime_){delete powerRuntime_;powerRuntime_=nullptr;powerAllocationTried_=false;++powerRevision_;}
  powerEnabled_=true;
  const uint32_t now=millis();
  if(powerAllocationTried_&&uint32_t(now-powerAllocationAt_)<60000)return;
  powerAllocationTried_=true;powerAllocationAt_=now;
  if(ESP.getFreeHeap()>=kPowerHeapGate+sizeof(PowerRuntime)&&
     platformMaxFreeBlock()>=8192)powerRuntime_=new(std::nothrow) PowerRuntime;
  if(!powerRuntime_){powerError_="Power allocation gate";return;}
  strcpy(powerRuntime_->op,op);strcpy(powerRuntime_->group,group);
  powerRuntime_->poll.reset(now);
  powerError_="not checked";++powerRevision_;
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
  if(!compareHost_)meterHistory_.clear();
#endif
  if(svitloMode_!=SvitlobotMode::Host)mains_.reset();
  shellyFails_=0;shellyDelay_=0;shellyAt_=millis();
  shellyError_=host[0]?"not checked":"disabled";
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
  bool ok=shellyUrl(shellyHost_,shellyType_,url,sizeof(url));
  if(!ok)shellyError_="Shelly address";
  else ok=fetchShelly(url,shellyType_,reading,shellyError_);
  const float volts=ok?reading.volts[shellyType_==ShellyType::ThreePhase?shellyPhase_:0]:0;
#if USP_MINI_POWER
  if(!compareHost_&&clockTrusted())meterHistory_.record(time(nullptr),measuredPower(ok,volts));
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
  // No network gap after a Shelly request: it is short and in the home
  // network, so the alert, weather and power requests are not held back.
  shellyAt_=millis();
  // One failure is retried at the normal pace, so a single lost answer does
  // not show "no answer" on the screen.
  if(ok||shellyFails_==1)shellyDelay_=kShellyPollMs;
  else shellyDelay_=shellyFails_>=3?kShellyIdleMs:kShellyRetryMs;
  if(svitloMode_!=SvitlobotMode::Shelly)return;
  // SvitloBot watches the mains through the Shelly: a reading of the chosen
  // phase below kMainsMinVolts counts as "no mains", like no answer.
  mains_.note(ok&&volts>=kMainsMinVolts,shellyAt_);
  // Keep asking at the normal pace until "no power" is decided (it must not
  // wait 5 minutes), then once a minute until the power is back.
  shellyDelay_=mains_.state(shellyAt_,svitloOffMs_)==Mains::Off?kShellyRetryMs:kShellyPollMs;
}
#endif  // USP_MINI_SHELLY
const PowerSnapshot* MiniClient::power() const {
  return powerRuntime_?&powerRuntime_->snapshot:nullptr;
}
uint16_t MiniClient::powerBodyBytes() const {
  return powerRuntime_?powerRuntime_->diag.bodyBytes:0;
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
void MiniClient::servicePower(uint32_t now) {
  if(!powerRuntime_)return;
  auto& p=*powerRuntime_;
  // The schedule has the lowest priority: it is fetched only with a trusted
  // clock and enough stack and heap left.
  if(!clockTrusted()||currentStack()<kPowerStackGate||
     ESP.getFreeHeap()<kPowerHeapGate||platformMaxFreeBlock()<8192) {
    powerError_="resource or clock gate";return;
  }
  // Alerts come first: while an alert is on, the schedule is fetched only
  // when the panel has no current one (for example after a restart during
  // the alert). The caller already makes sure the request ends before the
  // next alert check.
  const Alert current=alert();
  if((current==Alert::Active||current==Alert::StaleActive)&&
     powerState()==PowerViewState::Reported){
    powerError_="paused during alert";return;
  }
  if(restartedAfterFault()&&millis()<kPowerFaultHoldMs){
    powerError_="paused after fault restart";return;
  }
  const auto request=p.poll.next(now,true,true,false);
  if(request==PowerRequest::None)return;
  const bool summary=request==PowerRequest::Summary;
  std::unique_ptr<char[]> url(new(std::nothrow) char[160]);
  std::unique_ptr<char[]> body;
  size_t size=0;int status=0;bool recordTooLarge=false,valid=false;
  p.diag=FetchDiag{};p.diag.rx=p.rx;p.admission=TlsAdmission{};
  const uint32_t started=millis();
  if(!url)powerError_="allocation";
  else {
    if(summary)snprintf(url.get(),160,"%s/summary",kPowerBase);
    else snprintf(url.get(),160,"%s/groups/%s/%s",kPowerBase,p.op,p.group);
    PowerSummary streamed;
    const char* trust=kWeatherRoots;
#if defined(ARDUINO_ARCH_ESP8266)
    p.admission.profile=p.trustPolicy.profile();
    if(p.admission.profile==PowerTrustProfile::Compact)trust=kPowerCompactRoots;
#endif
    const bool received=fetchBody(url.get(),trust,p.rx,
        summary?nullptr:&body,size,powerError_,status,recordTooLarge,p.diag,
        p.session,nullptr,31,true,summary?&streamed:nullptr,nullptr,15,nullptr,nullptr,&p.admission);
    // TLS context has been destroyed before JSON allocation.
    if(received&&currentStack()>=kPowerStackGate&&ESP.getFreeHeap()>=12000&&
       platformMaxFreeBlock()>=6144) {
      const int64_t epoch=time(nullptr);
      // The summary was already checked while it was streamed in.
      if(summary){p.summary=streamed;valid=true;}
      else {
        const bool parsed=spanGroup(body.get(),size,p.op,p.group,epoch,
            p.summary,p.snapshot);
        valid=parsed&&p.snapshot.matchingSummary&&p.snapshot.fresh;
        ++powerRevision_;
        // Say exactly which check failed, for /api/status.
        powerError_=valid?"":!parsed?"invalid group data":
            !p.snapshot.matchingSummary?"snapshot mismatch":"stale group data";
      }
      if(summary)powerError_="";
    } else if(received)powerError_="parser resource gate";
    if(!received)p.session.clear();
#if defined(ARDUINO_ARCH_ESP8266)
    if(p.trustPolicy.finish(received,status,p.diag.tls))p.session.clear();
#endif
  }
  if(!valid){
    // A failed transaction must not keep a reported schedule looking current.
    if(p.snapshot.fresh){p.snapshot.fresh=false;++powerRevision_;}
    p.session.clear();
  }
  p.diag.elapsedMs=millis()-started;
  p.rx=nextRx(p.rx,recordTooLarge);
  p.poll.finish(request,millis(),valid,status);
  networkDone_=millis();networkTried_=true;
}

// True when it is time to look for a newer firmware: on its schedule, only
// when the alert state is known to be clear (or alerts are off), not in the
// first 15 minutes after a crash restart, and with as much free memory and
// stack as a power schedule request.
bool MiniClient::updateDue(uint32_t now) const {
  return uint32_t(now-updateAt_)>=updateDelay_&&lowPriorityReady();
}
// True when a request that is only "nice to have" (firmware check, exchange
// rates) may run: with a trusted clock, no alert (and its state known), not
// in the first 15 minutes after a crash restart, and with as much free
// memory and stack as a power schedule request.
bool MiniClient::lowPriorityReady() const {
  if(!clockTrusted())return false;
  if(alert()!=Alert::Clear)return false;   // an alert, or its state unknown
  if(restartedAfterFault()&&millis()<kPowerFaultHoldMs)return false;
  if(currentStack()<kPowerStackGate)return false;
  return ESP.getFreeHeap()>=kPowerHeapGate&&platformMaxFreeBlock()>=8192;
}
// Read the release list once (MiniUpdateCheck.h). A failed check keeps the
// version found before (for 2 days at most) and is tried again in an hour.
void MiniClient::serviceUpdate() {
  JsonDocument doc;
  SessionCache session;   // one request in 12 hours: no saved session
  FetchDiag diag;
  int status=0;
  bool tooLarge=false;
  char found[kUpdateVersionMax];
  const bool received=fetch(kUpdateUrl,kWeatherRoots,updateRx_,doc,updateError_,
      status,tooLarge,diag,session,true,kUpdateMaxAgeSec);
  if(received && !newerFirmware(doc.as<JsonVariantConst>(),FW_VARIANT,FW_VERSION,found))
    updateError_="invalid update list";
  if(received && !updateError_[0]) {
    updateGood_=millis();
    updateChecked_=true;
    showUpdate(found);
  }
  updateRx_=nextRx(updateRx_,tooLarge);
  updateAt_=networkDone_=millis();
  networkTried_=true;
  updateDelay_=updateError_[0]?kUpdateRetryMs:kUpdatePollMs;
}
// Hide the found new version when no update check has worked for 2 days:
// it may be old by now. Called on every service() pass, so the notice goes
// away even while the panel is offline or checks are held back.
void MiniClient::expireUpdateNotice(uint32_t now) {
  if(updateChecked_ && uint32_t(now-updateGood_)>=kUpdateNoticeMs) showUpdate("");
}
// Up to three selected USD prices form one atomic snapshot. The existing HTTPS path
// limits the body to 2048 bytes. Only a complete, timely snapshot is published.
void MiniClient::setCrypto(bool enabled,uint32_t mask) {
  if(!validCoinMask(mask))mask=kAllCoins;
  if(cryptoEnabled_==enabled&&cryptoMask_==mask)return;
  cryptoEnabled_=enabled;cryptoMask_=mask;
  tickerSession.clear();
  cryptoDelay_=0;
  cryptoAge_ = RatesAge::Expired;
  cryptoError_ = enabled ? "not checked" : "disabled";
  cryptoDiag_ = FetchDiag{};
  ++cryptoRevision_;
}

bool MiniClient::cryptoDue(uint32_t now) const {
  return cryptoEnabled_ && uint32_t(now-cryptoAt_) >= cryptoDelay_ && lowPriorityReady();
}

void MiniClient::serviceCrypto() {
  CryptoRates fresh;fresh.mask=cryptoMask_;
  char url[kTickerUrlCapacity];
  if(!tickerUrl(cryptoMask_,url))return;
  size_t size = 0;
  int status = 0;
  bool tooLarge = false;
  cryptoDiag_ = FetchDiag{};
  cryptoDiag_.rx = cryptoRx_;
  const uint32_t started = millis();
  const bool ok = fetchBody(url, kAlertRoots, cryptoRx_, nullptr, size,
                            cryptoError_, status, tooLarge, cryptoDiag_, tickerSession,
                            nullptr, 31, true, nullptr, nullptr, kTickerMaxAgeSec,
                            nullptr, &fresh);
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
  cryptoDelay_ = ok ? kTickerPeriodMs : currencyDelay(false, status);
}

void MiniClient::expireCrypto(uint32_t now) {
  if (cryptoAge_ == RatesAge::Expired) return;
  const RatesAge age = tickerAge(now-cryptoGoodAt_);
  if (age == cryptoAge_) return;
  cryptoAge_ = age;
  ++cryptoRevision_;
}

// ---- Exchange rates (MiniCurrency.h) ---------------------------------------
void MiniClient::setCurrency(bool enabled,uint8_t source) {
  const auto chosen=validCurrencySource(source)?CurrencySource(source):CurrencySource::Privat;
  if(chosen==currencySource_&&enabled==currencyEnabled_)return;
  if(chosen!=currencySource_) {
    // Another source: its rates must not be shown under the new name.
    currencySource_=chosen;
    currencyRx_=4096;   // a larger buffer grown for the old source is not needed
    ratesKnown_=false;
    currencyDiag_=FetchDiag{};
    ++currencyRevision_;
  }
  currencyEnabled_=enabled;
  currencyTried_=false;   // a new source or switched on again: ask soon
  currencyError_=!enabled?"disabled":monoTooLarge()?kMonoTooLarge:"not checked";
}
// True when the rates should be asked now: the screen is on, the wait after
// the last request is over and a low priority request may run.
bool MiniClient::currencyDue(uint32_t now) const {
  if(!currencyEnabled_||monoTooLarge())return false;
  if(currencyTried_&&uint32_t(now-currencyAt_)<currencyDelay_)return false;
  return lowPriorityReady();
}
// Ask the chosen source once. Good rates replace the old ones as a whole.
void MiniClient::serviceCurrency() {
  const uint8_t index=uint8_t(currencySource_);
  const char* trust=currencySource_==CurrencySource::Nbu?kAlertRoots:kBankRoots;
  std::unique_ptr<CurrencyScan> scan(new(std::nothrow) CurrencyScan(currencySource_));
  SessionCache session;   // one request an hour: no saved session
  int status=0;size_t size=0;bool tooLarge=false;
  currencyDiag_=FetchDiag{};currencyDiag_.rx=currencyRx_;
  const uint32_t started=millis();
  CurrencyRates fresh;
  if(!scan)currencyError_="allocation";
  else if(fetchBody(kCurrencyUrls[index],trust,currencyRx_,nullptr,size,currencyError_,status,
                    tooLarge,currencyDiag_,session,nullptr,31,true,nullptr,nullptr,
                    kCurrencyMaxAgeSec,scan.get())) {
    if(scan->finish(fresh)) {
      rates_=fresh;ratesKnown_=true;ratesAt_=millis();
      ratesShownAge_=RatesAge::Fresh;
      ++currencyRevision_;
      currencyError_="";
    } else currencyError_="no rates in the answer";
  }
  currencyDiag_.elapsedMs=millis()-started;
  currencyRx_=nextRx(currencyRx_,tooLarge);
  currencyTried_=true;
  currencyAt_=networkDone_=millis();
  networkTried_=true;
  currencyDelay_=currencyDelay(!currencyError_[0],status);
}
// Tell the screen when the rates become old, and forget them after a day
// (they then stay forgotten until a new answer, even when millis() wraps).
void MiniClient::expireRates(uint32_t now) {
  if(!ratesKnown_)return;
  const RatesAge age=ratesAge(now-ratesAt_);
  if(age==ratesShownAge_)return;
  ratesShownAge_=age;
  if(age==RatesAge::Expired)ratesKnown_=false;
  ++currencyRevision_;
}
// True when monobank is chosen on the ESP8266. Its server sends TLS records
// larger than 4 KB, and the 8 KB buffer they need does not fit in the free
// memory next to the other sources (seen on a SmallTV Ultra: 30.5 KB free,
// 31 KB needed). So it is not asked there at all.
bool MiniClient::monoTooLarge() const {
#if defined(ARDUINO_ARCH_ESP8266)
  return currencySource_==CurrencySource::Mono;
#else
  return false;
#endif
}

// True between the two power schedule requests (summary, then group).
bool MiniClient::powerGroupNext() const {
  return powerRuntime_&&powerRuntime_->poll.groupNext();
}

// Show `version` as the newer firmware ("" shows none).
void MiniClient::showUpdate(const char* version) {
  if(!strcmp(version,updateVersion_))return;
  strlcpy(updateVersion_,version,sizeof(updateVersion_));
  ++updateRevision_;
}

// True when a short request that takes at most `worstMs` (a Shelly or a
// SvitloBot request, even a hung one) ends before the next alert check is due.
bool MiniClient::fitsBeforeAlert(uint32_t now,uint32_t worstMs) const {
  if(!alertsEnabled_)return true;
  const uint32_t elapsed=now-alertAt_;
  return elapsed<alertDelay_ && alertDelay_-elapsed>=worstMs;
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
  if(compareHost_)meterHistory_.clear();
#endif
  hostChecked_=hostReply_=hostStartError_=false;
  ++statusRevision_;
  hostDelay_=0;hostAt_=millis();   // the first ping check goes at once
  svitloMode_=m;svitloOffMs_=offMs;
  svitlo_.reset(sameKey);
  svitloStatus_=0;
  svitloError_=m==SvitlobotMode::Off?"disabled":"not sent";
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
    if(compareHost_&&clockTrusted()){
      const auto state=mains_.state(now,svitloOffMs_);
      meterHistory_.record(time(nullptr),hostEstimate(hostReply_,state,netConnected()));
    }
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
  // SvitloBot: a ping a minute or one "no power", only when it surely ends
  // before the next alert check.
  const SvitlobotSend svitlo=svitlo_.due(svitlobotMains(),now);
  if (svitlo!=SvitlobotSend::None && (!alertGate||fitsBeforeAlert(now,kSvitlobotWorstMs))) {
    serviceSvitlobot(svitlo);
    return true;
  }
  return false;
}

// One SvitloBot request: a ping or "no power".
void MiniClient::serviceSvitlobot(SvitlobotSend what) {
  char url[160];
  const bool off=what==SvitlobotSend::PingOff;
  bool ok=svitlobotUrl(svitloKey_,off,platformChipId(),kSvitlobotModel,
                       FW_VERSION,url,sizeof(url));
  if(!ok){svitloStatus_=0;svitloError_="SvitloBot address";}
  else ok=fetchSvitlobot(url,svitloStatus_,svitloError_);
  svitlo_.sent(what,ok,millis(),svitloStatus_);
  ++statusRevision_;
  networkDone_=millis();   // a short pause before the next download
  networkTried_=true;
}

#if USP_MINI_TARGETS
void MiniClient::forgetTargets() {
  targets_=0;
  unplaced_=RegionalTargets{};
  targetsKnown_=targetsTried_=false;
  targetsError_="not checked";
}
// True when the target list should be read now: during a reported regional
// alert (red or yellow level), not more often than planned, only when the
// request surely ends before the next alert check, and only with enough
// free memory.
bool MiniClient::targetsDue(uint32_t now) {
  if(!alertsEnabled_||!regionalMode()||!regionalReported()) {
    if(targetsTried_)forgetTargets();   // the next alert starts afresh
    return false;
  }
  if(targetsTried_&&uint32_t(now-targetsAt_)<targetsDelay_)return false;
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
  size_t size=0;
  int status=0;
  bool tooLarge=false;
  const bool ok=fetchBody(kTargetsUrl,kAlertRoots,kTargetsRx,nullptr,size,
      targetsError_,status,tooLarge,diag,alertSession,nullptr,alertRegion(),
      false,nullptr,&found);
  if(ok) {
    targets_=found.bits;
    targetsKnown_=true;
    targetsGood_=millis();
    noteUnplaced(found);   // uses the time of this list (targetsGood_)
    targetsError_="";
  } else if(diag.tls!=0 && !tooLarge) {
    alertSession.clear();   // only a TLS fault spoils the shared saved session
  }
  targetsAt_=networkDone_=millis();
  networkTried_=true;
  targetsDelay_=!ok?kTargetsRetryMs:unplacedThreats()?kUnplacedWaitMs:kTargetsPollMs;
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
#endif  // USP_MINI_TARGETS

void MiniClient::service() {
  uint32_t now=millis();
  expireUpdateNotice(now);
  expireRates(now);
  expireCrypto(now);
  serviceHostWatch(now);   // in the background: needs no free network turn
  if (!netConnected()) return;
  if (networkTried_ && uint32_t(now-networkDone_)<kNetworkGapMs) return;
  // Without the right time only the requests in plain HTTP run (Shelly and
  // SvitloBot): they need no clock, and the HTTPS sources (alerts, weather,
  // schedule) are not fetched, so nothing has to be kept free for them.
  if (!clockSynced()) { serviceLan(now,false); return; }
  if (alertsEnabled_ && (!alertTried_ || uint32_t(now-alertAt_)>=alertDelay_)) {
    alertTried_=true;
    JsonDocument doc;
    bool active=false, recordTooLarge=false;
    int status=0;
    if(regionalMode()) {
      RegionalFrame frame;
      size_t size=0;
      alertDiag_=FetchDiag{};
      alertDiag_.rx=alertRx_;
      const uint32_t started=millis();
      const bool ok=fetchBody(kRegionalUrl,kAlertRoots,alertRx_,nullptr,size,
          alertError_,status,recordTooLarge,alertDiag_,alertSession,&frame,
          RegionalChoice(alertRegion(),alertDistrict_));
      alertDiag_.elapsedMs=millis()-started;
      if(ok) {
        if(regional_.observe(alertRegion(),frame,millis()))alertError_="";
        else alertError_="regional conflicting frame";
      } else alertSession.clear();
      alertRx_=nextRx(alertRx_,recordTooLarge);
      alertAt_=networkDone_=millis();
      networkTried_=true;
      alertDelay_=retryDelay(status,true,!alertError_[0]);
      return;
    }
    const bool ok=fetch(kAlertUrl,kAlertRoots,alertRx_,doc,alertError_,status,
                        recordTooLarge,alertDiag_,alertSession);
    alertRx_=nextRx(alertRx_,recordTooLarge);
    if (ok) {
      uint8_t threats=0;
      if (parseAlert(doc.as<JsonVariantConst>(),active,threats)) {
        alerts_.accept(active,millis(),threats);
      } else alertError_="invalid alert";
    }
    alertAt_=networkDone_=millis();
    networkTried_=true;
    alertDelay_=retryDelay(status,true,!alertError_[0]);
    return;  // no simultaneous TLS clients
  }
#if USP_MINI_TARGETS
  if (targetsDue(now)) { serviceTargets(); return; }
#endif
  if (weatherEnabled_ && (!weatherTried_ || uint32_t(now-weatherAt_)>=weatherDelay_)) {
    weatherTried_=true;
    const char* trust=kWeatherRoots;
    TlsGateReceipt* receipt=nullptr;
#if defined(ARDUINO_ARCH_ESP8266)
    weatherAdmission_=WeatherAdmission{};
    weatherAdmission_.profile=weatherTrust_.profile();
    receipt=&weatherAdmission_;
    if(weatherAdmission_.profile==WeatherTrustProfile::X1)trust=kWeatherX1;
#endif
    JsonDocument doc;
    bool recordTooLarge=false;
    int status=0;
    std::unique_ptr<char[]> url(new(std::nothrow) char[320]);
    if (!url || !weatherUrl(latitude_,longitude_,url.get(),320,forecastDays_)) {
      weatherDiag_=FetchDiag{};
      weatherError_="weather URL";
    } else if (fetch(url.get(),trust,weatherRx_,doc,weatherError_,status,
                     recordTooLarge,weatherDiag_,weatherSession,false,15,receipt)) {
      if (parseWeather(doc.as<JsonVariantConst>(),weather_,forecastDays_)) {
        weatherSeen_=true;
        weatherExpired_=false;
        weatherGood_=millis();
        ++revision_;
      } else weatherError_="invalid weather";
    }
#if defined(ARDUINO_ARCH_ESP8266)
    // fetch() already clears the session on every transport failure.
    weatherTrust_.finish(status,weatherDiag_.tls);
#endif
    weatherRx_=nextRx(weatherRx_,recordTooLarge);
    weatherAt_=networkDone_=millis();
    networkTried_=true;
    weatherDelay_=retryDelay(status,false,!weatherError_[0]);
    return;
  }
  if (serviceLan(now,true)) return;
  // A TLS connect can run past its deadline, so a schedule request starts
  // only when it fits before the next alert (and weather) check.
  const bool alertClear=!alertsEnabled_||powerWindow(now,alertAt_,alertDelay_);
  const bool weatherClear=!weatherEnabled_||powerWindow(now,weatherAt_,weatherDelay_);
  if(!alertClear||!weatherClear)return;
  // Give a due schedule first use of this window. An unfinished Summary
  // expires inside servicePower, even when the other feeds are also due.
  servicePower(now);
  if(powerGroupNext() || (networkTried_ && uint32_t(millis()-networkDone_)<kNetworkGapMs))return;
  if(updateDue(now)){serviceUpdate();return;}
  if(currencyDue(now)){serviceCurrency();return;}
  if(cryptoDue(now))serviceCrypto();
}
}
