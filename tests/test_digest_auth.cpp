// Host test of the password login of the web page (src/DigestAuth.h):
// HTTP Digest with a signed nonce that needs no memory on the panel.
//
// What is checked:
//   1. the stand-in MD5 and SHA-256 of this test (tests/host_include/
//      ref_crypto.h) give the published example values, and the response
//      matches the example of RFC 2617;
//   2. a right login is let in; a wrong password, user, realm, method or
//      page is refused;
//   3. a nonce lives five minutes; an old, edited or foreign one (made
//      before a restart) gives "stale" with the right password, so the
//      browser retries by itself, and a plain refusal with a wrong one;
//   4. several browsers can be logged in at the same time;
//   5. headers that break the rules are refused: too long (768 bytes are
//      read, 769 are not), a repeated field, a backslash, a missing field,
//      another scheme;
//   6. the 401 answer text, and the watch for the wrap of the 32-bit clock.
//
// What this test is not: a proof that the web page is safe. The same
// header is taken again while its nonce lives (shown below on purpose),
// and how WebPortal.cpp calls this code (which requests ask for a login,
// the Basic fallback, the new key when the clock wraps) needs the web
// server and is checked on a device.
//
// Build and run from the project folder (tools/run_host_tests.py does the
// same; tests/host_include stands in for the chip's <pgmspace.h>):
//   g++ -std=c++17 -I src -I tests/host_include tests/test_digest_auth.cpp -o /tmp/t
//   /tmp/t
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include "ref_crypto.h"
#include "DigestAuth.h"
using namespace digestauth;

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void expect(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// Bytes as lower-case hex text.
std::string hex(const uint8_t* bytes, size_t n) {
  std::string out(2 * n, '0');
  toHex(bytes, n, &out[0]);
  return out;
}

// The crypto the login code asks for, built on ref_crypto.h.
struct Crypto {
  void md5Hex(const Piece* parts, size_t count, char out[33]) const {
    std::string text;
    for (size_t i = 0; i < count; ++i) text.append(parts[i].p, parts[i].n);
    uint8_t sum[16];
    refcrypto::md5(text, sum);
    toHex(sum, sizeof sum, out);
    out[32] = 0;
  }
  bool hmac16(const uint8_t key[kKeyLen], const uint8_t* msg, size_t len, uint8_t out[16]) const {
    refcrypto::Sha256 sha;
    return hmac16Sha256(sha, key, msg, len, out);
  }
};
const Crypto kCrypto;

// What the panel expects, and the key it drew at start-up.
const char* const kUser = "admin";
const char* const kPass = "correct horse";
const char* const kRealm = "USP Mini";
uint8_t g_key[kKeyLen];

// One request as a browser would send it. Change a field to break it.
struct Request {
  std::string user = kUser, pass = kPass, realm = kRealm;
  std::string method = "GET", uri = "/api/status", nonce;
  std::string nc = "00000001", cnonce = "0a4f113b", qop = "auth";
  std::string extra;   // more text for the end of the header
};

// The Authorization header of `r`, with the response a browser works out.
std::string headerOf(const Request& r) {
  char answer[33];
  response(kCrypto, r.user.c_str(), r.realm.c_str(), r.pass.c_str(), r.method.c_str(),
           piece(r.uri.c_str()), piece(r.nonce.c_str()), piece(r.nc.c_str()),
           piece(r.cnonce.c_str()), answer);
  return "Digest username=\"" + r.user + "\", realm=\"" + r.realm + "\", nonce=\"" + r.nonce +
         "\", uri=\"" + r.uri + "\", response=\"" + answer + "\", cnonce=\"" + r.cnonce +
         "\", nc=" + r.nc + ", qop=" + r.qop + r.extra;
}

// A nonce the panel made at `madeMs` with its current key.
std::string nonceAt(uint32_t madeMs) {
  char nonce[kNonceLen + 1];
  return makeNonce(kCrypto, g_key, madeMs, nonce) ? nonce : "";
}

// The panel's verdict on `header` at `nowMs`, for a GET of /api/status.
Result verdict(const std::string& header, uint32_t nowMs, const char* method = "GET",
               const char* path = "/api/status") {
  return digestauth::check(kCrypto, g_key, nowMs, header.data(), header.size(), method, path, kUser, kPass, kRealm);
}

// 1. The stand-in hashes and the RFC 2617 example.
void knownValues() {
  uint8_t sum[32];
  refcrypto::md5("abc", sum);
  expect("MD5 of \"abc\"", hex(sum, 16) == "900150983cd24fb0d6963f7d28e17f72");
  refcrypto::md5(std::string(100, 'a'), sum);   // more than one block
  expect("MD5 of 100 letters", hex(sum, 16) == "36a92cc94a9e0fa21f625f8bfb007adf");
  refcrypto::Sha256 sha;
  sha.begin();
  sha.add("abc", 3);
  sha.finish(sum);
  expect("SHA-256 of \"abc\"", hex(sum, 32) ==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  // HMAC-SHA256 of 00 00 00 2a with the key 00..1f, first 16 bytes
  // (worked out with Python's hmac module).
  const uint8_t stamp[4] = {0, 0, 0, 42};
  kCrypto.hmac16(g_key, stamp, sizeof stamp, sum);
  expect("HMAC-SHA256, first 16 bytes", hex(sum, 16) == "18a412811d6dd12b40facb64df318fe3");
  // More than one 64-byte block: the FIPS 180-4 example of 56 letters, and
  // an HMAC of a 200-byte message (also from Python's hmac module).
  const char* const letters = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  sha.begin();
  sha.add(letters, std::strlen(letters));
  sha.finish(sum);
  expect("SHA-256 over two blocks", hex(sum, 32) ==
         "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  const std::string longText(200, char(0xcd));
  kCrypto.hmac16(g_key, reinterpret_cast<const uint8_t*>(longText.data()), longText.size(), sum);
  expect("HMAC-SHA256 of a long message", hex(sum, 16) == "368d1cb711d9ee876288dd1cbd78ebc8");
  char answer[33];
  response(kCrypto, "Mufasa", "testrealm@host.com", "Circle Of Life", "GET",
           piece("/dir/index.html"), piece("dcd98b7102dd2f0e8b11d0f600bfb0c093"),
           piece("00000001"), piece("0a4f113b"), answer);
  expect("the response of the RFC 2617 example",
        std::strcmp(answer, "6629fae49393a05397450978507c4ef1") == 0);
}

// 2. Right and wrong logins with a fresh nonce.
void logins() {
  Request r;
  r.nonce = nonceAt(1000);
  expect("a right login is let in", verdict(headerOf(r), 2000) == Ok);
  std::string upper = headerOf(r);
  const size_t at = upper.find("response=\"") + 10;
  for (size_t i = at; i < at + 32; ++i) upper[i] = char(std::toupper(upper[i]));
  expect("a response in capital hex letters is let in", verdict(upper, 2000) == Ok);
  Request wrong = r;
  wrong.pass = "correct horsf";
  expect("a wrong password is refused", verdict(headerOf(wrong), 2000) == Bad);
  wrong = r;
  wrong.user = "root";
  expect("another user is refused", verdict(headerOf(wrong), 2000) == Bad);
  wrong = r;
  wrong.realm = "Other";
  expect("another realm is refused", verdict(headerOf(wrong), 2000) == Bad);
  expect("a login made for GET does not work for POST", verdict(headerOf(r), 2000, "POST") == Bad);
  expect("a login made for one page does not work for another",
        verdict(headerOf(r), 2000, "GET", "/api/config") == Bad);
  Request query = r;
  query.uri = "/api/status?x=1";
  expect("the page with a query is let in", verdict(headerOf(query), 2000) == Ok);
  query.uri = "/api/statusX";
  expect("a longer page name is not the same page", verdict(headerOf(query), 2000) == Bad);
}

// 3. The life of a nonce, and nonces that are not the panel's own.
void nonces() {
  Request r;
  r.nonce = nonceAt(1000);
  const std::string good = headerOf(r);
  Request wrongPass = r;
  wrongPass.pass = "guess";
  expect("just under five minutes old: let in", verdict(good, 1000 + kNonceLifeMs - 1) == Ok);
  expect("five minutes old: stale, the browser retries", verdict(good, 1000 + kNonceLifeMs) == Stale);
  expect("old nonce and a wrong password: refused, never stale",
        verdict(headerOf(wrongPass), 1000 + kNonceLifeMs) == Bad);
  expect("a nonce from the future counts as expired", verdict(good, 999) == Stale);
  Request edited = r;
  edited.nonce[39] = edited.nonce[39] == '0' ? '1' : '0';
  expect("an edited nonce is stale", verdict(headerOf(edited), 2000) == Stale);
  edited.nonce = r.nonce.substr(0, 39);
  expect("a short nonce is stale", verdict(headerOf(edited), 2000) == Stale);
  g_key[0] ^= 1;   // the panel restarted: a new key
  expect("a nonce from before a restart is stale", verdict(good, 2000) == Stale);
  g_key[0] ^= 1;
  // The clock wrapped between the nonce and the request: the age is still right.
  r.nonce = nonceAt(0xFFFFFF00u);
  expect("a nonce made just before the clock wraps is still good", verdict(headerOf(r), 0x100) == Ok);
  // The hash fails (an ESP32 without free memory): nobody is let in.
  refcrypto::hashFails = true;
  expect("no login when the hash fails", verdict(headerOf(r), 0x100) == Stale);
  expect("no nonce when the hash fails", nonceAt(1000).empty());
  refcrypto::hashFails = false;
}

// 4. Several browsers at once: a new nonce for one changes nothing for
//    the others.
void manyClients() {
  Request phone, laptop;
  phone.nonce = nonceAt(1000);
  laptop.nonce = nonceAt(5000);
  laptop.cnonce = "ffee0011";
  expect("two browsers have different nonces", phone.nonce != laptop.nonce);
  expect("the first browser is still let in", verdict(headerOf(phone), 6000) == Ok);
  expect("the second browser is let in", verdict(headerOf(laptop), 6000) == Ok);
}

// What the login does NOT do, written down so that nobody reads more into
// it: the nonce is not remembered and "nc" is not counted, so the same
// header is taken again while its nonce lives (see DigestAuth.h). Digest
// over plain HTTP keeps the password off the wire, not the session.
void replayIsNotStopped() {
  Request r;
  r.nonce = nonceAt(1000);
  const std::string header = headerOf(r);
  expect("the same header is taken a second time", verdict(header, 2000) == Ok &&
                                                       verdict(header, 3000) == Ok);
  expect("until its nonce runs out", verdict(header, 1000 + kNonceLifeMs) == Stale);
}

// The longest header that is read, and one byte more.
void headerLengthLimit() {
  Request r;
  r.nonce = nonceAt(1000);
  const size_t plain = headerOf(r).size();
  r.extra = ", opaque=\"" + std::string(kMaxHeader - plain - 11, 'x') + "\"";
  expect("a header of exactly the longest length is read",
         headerOf(r).size() == kMaxHeader && verdict(headerOf(r), 2000) == Ok);
  r.extra.insert(10, "x");
  expect("one byte more is refused",
         headerOf(r).size() == kMaxHeader + 1 && verdict(headerOf(r), 2000) == Bad);
}

// 5. Headers that break the rules.
void brokenHeaders() {
  Request r;
  r.nonce = nonceAt(1000);
  Request bad = r;
  bad.qop = "auth-int";
  expect("another qop is refused", verdict(headerOf(bad), 2000) == Bad);
  bad = r;
  bad.nc = "0000000g";
  expect("a counter that is not hex is refused", verdict(headerOf(bad), 2000) == Bad);
  bad = r;
  bad.nc = "1";
  expect("a short counter is refused", verdict(headerOf(bad), 2000) == Bad);
  bad = r;
  bad.extra = ", algorithm=MD5, opaque=\"abc\"";
  expect("fields the panel does not use are skipped", verdict(headerOf(bad), 2000) == Ok);
  bad.extra = ", username=\"admin\"";
  expect("a repeated field is refused", verdict(headerOf(bad), 2000) == Bad);
  bad.extra = ", opaque=\"a\\\"b\"";
  expect("a backslash in a quoted value is refused", verdict(headerOf(bad), 2000) == Bad);
  bad.extra = ", opaque=\"" + std::string(kMaxHeader, 'x') + "\"";
  expect("a header that is too long is refused", verdict(headerOf(bad), 2000) == Bad);
  std::string cut = headerOf(r);
  cut.erase(cut.find(", cnonce="), std::strlen(", cnonce=\"0a4f113b\""));
  expect("a header without the client nonce is refused", verdict(cut, 2000) == Bad);
  const std::string basic = "Basic YWRtaW46Y29ycmVjdCBob3JzZQ==";
  expect("another scheme is not Digest", !isDigestScheme(basic.data(), basic.size()) &&
                                            verdict(basic, 2000) == Bad);
  expect("an empty header is refused", verdict("", 2000) == Bad);
}

// 6. The 401 answer and the watch for the clock's wrap.
void answerAndWrap() {
  char text[128];
  const std::string nonce = nonceAt(1000);
  size_t n = challenge(text, sizeof text, kRealm, nonce.c_str(), false);
  expect("the 401 answer", n == std::strlen(text) &&
        text == "Digest realm=\"USP Mini\", qop=\"auth\", nonce=\"" + nonce + "\"");
  n = challenge(text, sizeof text, kRealm, nonce.c_str(), true);
  expect("the 401 answer for a stale nonce ends with stale=true",
        n > 0 && std::string(text).rfind(", stale=true") == n - 12);
  expect("an answer that does not fit is not written", challenge(text, 40, kRealm, nonce.c_str(), false) == 0);
  WrapWatch watch;
  expect("the clock going on is no wrap", !watch.wrapped(10) && !watch.wrapped(0xFFFFFFF0u));
  expect("the clock starting again from zero is a wrap", watch.wrapped(5));
  expect("and only once", !watch.wrapped(6));
}

}  // namespace

int main() {
  for (size_t i = 0; i < kKeyLen; ++i) g_key[i] = uint8_t(i);
  knownValues();
  logins();
  nonces();
  manyClients();
  replayIsNotStopped();
  headerLengthLimit();
  brokenHeaders();
  answerAndWrap();
  std::puts(failed ? "SOME CHECKS FAILED"
                   : "PASS: known values, logins, nonce life, many clients, broken headers, 401 answer");
  return failed ? 1 : 0;
}
