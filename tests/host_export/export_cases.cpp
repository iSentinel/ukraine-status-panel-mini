// Host test of the settings copy (GET /api/export, issue 383).
// tests/test_settings_export.py cuts the real handleExport() out of
// src/WebPortal.cpp into export_code.inc. It is built here together with
// the real settings code (src/Settings.cpp) and a stand-in for the web
// server that keeps the answer instead of sending it.
#include <cstdio>
#include <string>

#include "Settings.cpp"

// The objects the Arduino core gives to the firmware.
HostSerial Serial;
HostEsp ESP;
HostWiFi WiFi;
HostUpdate Update;
HostMdns MDNS;
HostFs LittleFS;

namespace {

// The web server: one request in, one answer out.
struct FakeServer {
  std::string secrets;   // the value of "?secrets=", empty when left out
  bool loggedIn = true;  // false: requireAuth() turns the request away
  int code = 0;
  bool noStore = false;  // "Cache-Control: no-store" was sent
  std::string body;

  String arg(const char* name) const {
    return std::string(name) == "secrets" ? String(secrets) : String();
  }
  void sendHeader(const char* name, const char* value) {
    if (std::string(name) == "Cache-Control") noStore = std::string(value) == "no-store";
  }
  void streamFile(File& file, const char*) {
    code = 200;
    for (int c = file.read(); c >= 0; c = file.read()) body += char(c);
  }
} server;

Settings* S = nullptr;

// The login itself has its own tests; here the test decides.
bool requireAuth() {
  if (!server.loggedIn) server.code = 401;
  return server.loggedIn;
}

// The form of a refusal has its own test (tests/test_portal_info.py).
void refuse(int status, const char* why) {
  server.code = status;
  server.body = why;
}

void sendJson(JsonDocument& doc) {
  server.code = 200;
  serializeJson(doc, server.body);
}

#include "export_code.inc"

int failed = 0;

// Count a failed check and say which one it was.
void expect(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// Take the JSON text `json` into `s`, as a restore does.
void takeJson(Settings& s, const std::string& json) {
  JsonDocument doc;
  expect("the text is JSON", !deserializeJson(doc, json));
  settingsApplyJson(s, doc.as<JsonObjectConst>());
}

// The answer to GET /api/export with "?secrets=<secrets>".
FakeServer request(const char* secrets, bool loggedIn = true) {
  server = FakeServer();
  server.secrets = secrets;
  server.loggedIn = loggedIn;
  handleExport();
  return server;
}

// Every password and key of the panel under test.
const char* const kSecrets[] = {"home-pass-1", "hotspot-pass", "page-pass-1",
                                "broker-secret", "channel-key-1"};
constexpr int kSecretCount = sizeof kSecrets / sizeof kSecrets[0];

// How many of them stand in `text`.
int secretsIn(const std::string& text) {
  int found = 0;
  for (const char* secret : kSecrets) found += text.find(secret) != std::string::npos;
  return found;
}

const char* const kOpenPanel = R"({"hostname":"kitchen","apPass":"hotspot-pass",
  "wifi":[{"ssid":"Home","pass":"home-pass-1"}],
  "mqtt":{"enabled":true,"host":"192.168.1.10","port":1883,"user":"panel",
          "pass":"broker-secret","topic":"home/panel"},
  "clock":{"miniSvitlobot":{"mode":1,"offSec":180,"key":"channel-key-1","host":"192.168.1.7"}}})";

// No page password: the copy with passwords is refused, the usual one is not.
void openPanel(Settings& s) {
  const FakeServer full = request("1");
  expect("open panel: the full copy is refused", full.code == 403);
  expect("open panel: the refusal has no passwords", secretsIn(full.body) == 0);
  for (const char* secrets : {"", "0", "11"}) {
    const FakeServer usual = request(secrets);
    expect("open panel: the usual copy is not kept by the browser", usual.noStore);
    expect("open panel: the usual copy is given", usual.code == 200 &&
           usual.body.find("kitchen") != std::string::npos);
    expect("open panel: the usual copy has no passwords", secretsIn(usual.body) == 0);
  }
  // A password that is taken off again closes the full copy too.
  takeJson(s, R"({"auth":{"pass":"page-pass-1"}})");
  takeJson(s, R"({"auth":{"removePass":true}})");
  expect("password removed: the full copy is refused", request("1").code == 403);
}

// With a page password both copies are given. Returns the full copy.
std::string lockedPanel(Settings& s) {
  takeJson(s, R"({"auth":{"user":"owner","pass":"page-pass-1"}})");
  expect("the settings are saved", saveSettings(s));
  expect("locked panel: the usual copy has no passwords",
         request("").code == 200 && secretsIn(server.body) == 0);
  const FakeServer full = request("1");
  expect("locked panel: the full copy is the settings file",
         full.code == 200 && full.body == LittleFS.files["/config.json"]);
  expect("locked panel: the full copy has every password and key",
         secretsIn(full.body) == kSecretCount);
  expect("locked panel: the full copy is not kept by the browser", full.noStore);
  for (const char* secrets : {"", "1"}) {
    const FakeServer refused = request(secrets, /*loggedIn=*/false);
    expect("no login: nothing is given", refused.code == 401 && refused.body.empty());
  }
  return full.body;
}

// Copies saved before this rule are restored on a panel without a page
// password: a full one, and a full one of a panel that had none itself.
void restore(const std::string& fullCopy) {
  Settings s;
  s.setDefaults();
  takeJson(s, fullCopy);
  expect("the full copy brings the passwords", !s.integrityFailed &&
         s.wifi[0].pass == "home-pass-1" && s.auth.pass == "page-pass-1");
  Settings open;
  open.setDefaults();
  takeJson(open, kOpenPanel);
  JsonDocument doc;
  settingsToJson(open, doc.to<JsonObject>(), /*includeSecrets=*/true);
  std::string oldCopy;
  serializeJson(doc, oldCopy);
  Settings again;
  again.setDefaults();
  takeJson(again, oldCopy);
  expect("an old full copy without a page password is restored",
         !again.integrityFailed && again.wifi[0].pass == "home-pass-1" &&
         again.apPass == "hotspot-pass" && again.auth.pass.length() == 0);
}

}  // namespace

int main() {
  LittleFS.files["/usp-mini"] = "USP Mini\n";
  settingsBegin();
  Settings s;
  s.setDefaults();
  S = &s;
  takeJson(s, kOpenPanel);
  expect("the settings are saved", saveSettings(s));
  openPanel(s);
  restore(lockedPanel(s));
  if (!failed) std::puts("settings copy: all checks passed");
  return failed ? 1 : 0;
}
