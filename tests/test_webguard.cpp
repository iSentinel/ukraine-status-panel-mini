// Host test of the request checks of the web page (src/WebGuard.h): the
// Host header on every request (against DNS rebinding) and the Origin and
// Sec-Fetch-Site headers on requests that change something (against a
// page of another site sending them for the owner).
//
// Two things are taken on purpose and checked here as the existing rule,
// not as a promise of safety: a request without a Host header (old
// clients and scripts send none; a browser always does) and a request
// with neither Origin nor Sec-Fetch-Site (not a browser).
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I src tests/test_webguard.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include "WebGuard.h"
using namespace webguard;

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void expect(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// The panel's own name in these checks.
const char* const kName = "usp-mini-a1b2";

// Every host in `hosts` is taken (`allowed`) or refused.
template <size_t N>
void hostsAre(bool allowed, const char* const (&hosts)[N]) {
  for (const char* host : hosts) {
    char what[96];
    std::snprintf(what, sizeof what, "host \"%s\" must be %s", host, allowed ? "taken" : "refused");
    expect(what, hostAllowed(host, kName) == allowed);
  }
}

// Names and addresses a browser on the home network uses for the panel.
void ownHosts() {
  const char* const good[] = {
      "192.168.1.57", "192.168.1.57.", "192.168.1.57:80", "10.0.0.1:8080", "usp-mini-a1b2", "USP-MINI-A1B2",
      "usp-mini-a1b2.local", "usp-mini-a1b2.local.", "usp-mini-a1b2.local:80", "usp-mini-a1b2.lan",
      "usp-mini-a1b2.home", "usp-mini-a1b2.home.arpa", "usp-mini-a1b2.internal",
      "usp-mini-a1b2.localdomain", "usp-mini-a1b2.fritz.box", "usp-mini-a1b2.LOCAL"};
  hostsAre(true, good);
  expect("a request without a Host header is taken (old clients, scripts)",
         hostAllowed(nullptr, kName) && hostAllowed("", kName));
}

// Names of other sites, also ones made to look like the panel's.
void foreignHosts() {
  const char* const bad[] = {
      "attacker.com", "usp-mini-a1b2.attacker.com", "usp-mini-a1b2.local.attacker.com",
      "usp-mini-a1b2x", "usp-mini-a1b", "usp-mini-a1b2.com", "xusp-mini-a1b2.local",
      "192.168.1.57.attacker.com", "192.168.1", "192.168.1.256", "1.2.3.4.5",
      "192.168.1.57:", "192.168.1.57:123456", "192.168.1.57:80a", "usp-mini-a1b2.local:x",
      ":80", ".", "[::1]", "usp-mini-a1b2 .local"};
  hostsAre(false, bad);
  expect("without a name of its own the panel takes only addresses",
         !hostAllowed("usp-mini-a1b2.local", "") && !hostAllowed("anything", nullptr) &&
             hostAllowed("192.168.1.57", ""));
}

// Requests that change something: from the page itself, from a script
// without browser headers, and from pages of other sites.
void origins() {
  const char* const host = "192.168.1.57";
  expect("a script or curl sends neither header: taken", originAllowed(nullptr, nullptr, host) &&
                                                             originAllowed("", "", host));
  expect("the page itself", originAllowed("http://192.168.1.57", "same-origin", host));
  expect("the page itself in an older browser (no Sec-Fetch-Site)",
         originAllowed("http://192.168.1.57", nullptr, host));
  expect("typed into the address bar (Sec-Fetch-Site: none)", originAllowed(nullptr, "none", host));
  expect("letter case does not matter",
         originAllowed("HTTP://USP-MINI-A1B2.local", "Same-Origin", "usp-mini-a1b2.LOCAL"));
  expect("the port is part of the origin", originAllowed("http://192.168.1.57:8080", nullptr,
                                                         "192.168.1.57:8080") &&
                                               !originAllowed("http://192.168.1.57:8080", nullptr, host));
  expect("a page of another site is refused", !originAllowed("http://attacker.com", "cross-site", host));
  expect("another site in an older browser is refused", !originAllowed("http://attacker.com", nullptr, host));
  expect("cross-site without Origin is refused", !originAllowed(nullptr, "cross-site", host));
  expect("same-site (another name of the home network) is refused",
         !originAllowed("http://192.168.1.57", "same-site", host));
  expect("an https origin is refused", !originAllowed("https://192.168.1.57", nullptr, host));
  expect("the origin \"null\" (a local file, a sandboxed frame) is refused",
         !originAllowed("null", nullptr, host));
  expect("a longer name that starts like the panel's is refused",
         !originAllowed("http://192.168.1.57.attacker.com", nullptr, host));
  expect("only the scheme is refused", !originAllowed("http://", nullptr, host));
  expect("an origin without a Host to compare with is refused",
         !originAllowed("http://192.168.1.57", nullptr, nullptr));
}

}  // namespace

int main() {
  ownHosts();
  foreignHosts();
  origins();
  std::puts(failed ? "SOME CHECKS FAILED" : "PASS: own hosts, foreign hosts, origins");
  return failed ? 1 : 0;
}
