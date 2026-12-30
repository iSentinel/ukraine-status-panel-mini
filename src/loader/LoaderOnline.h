// LoaderOnline.h — install the latest release from the Internet.
//
// The page asks for it with the name and password of the home Wi-Fi. The
// loader then closes its own network (the chip has one radio), joins the
// home Wi-Fi, reads the list of the latest release on GitHub, downloads the
// full ESP8266 build and installs it (LoaderInstall.h) with the size and
// SHA-256 from that list. The connection is HTTPS with a checked
// certificate. A lost connection is tried again (LoaderRetry.h). After any
// other failure, or the last try, nothing is installed and the loader's own
// network comes back, so the file can still be sent from the phone.
//
// Reason codes besides those of LoaderInstall.h: wifi (could not join),
// time (no time from the Internet, needed to check the certificate), list
// (the list of the release did not arrive), bad-list (it arrived, but names
// no file for this panel), download (the file did not arrive),
// memory (too little free memory for a secure connection).
#pragma once
#include <Arduino.h>

namespace loader {

// Find the Wi-Fi that the panel used before: in the settings file of the
// factory firmware (FactoryFile.h), else in the chip. Call it before the
// loader opens its own network. The name is "" when there is none.
void onlineReadSaved();
const char* onlineSavedName();


// Remember what the page asked for. An empty password for the saved name
// means the saved password. False: the name or password cannot be right.
bool onlineAsk(const String& name, const String& password);
bool onlineAsked();

// Do it all. Returns only on failure; success restarts the panel. The
// loader's own network must be closed before and opened again after it.
void onlineRun();

}  // namespace loader
