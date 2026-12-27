// LoaderOnline.h — install the latest release from the Internet.
//
// The page asks for it with the name and password of the home Wi-Fi. The
// loader then closes its own network (the chip has one radio), joins the
// home Wi-Fi, reads the list of the latest release on GitHub, downloads the
// full ESP8266 build and installs it (LoaderInstall.h) with the size and
// SHA-256 from that list. The connection is HTTPS with a checked
// certificate. On any failure nothing is installed and the loader's own
// network comes back, so the file can still be sent from the phone.
//
// Reason codes besides those of LoaderInstall.h: wifi (could not join),
// time (no time from the Internet, needed to check the certificate), list
// (no usable list of the release), download (the file did not arrive),
// memory (too little free memory for a secure connection).
#pragma once
#include <Arduino.h>

namespace loader {

// Find the Wi-Fi that the panel used before: in the settings file of the
// factory firmware (FactoryFile.h), else in the chip. Call it before the
// loader opens its own network. The name is "" when there is none.
void onlineReadSaved();
const char* onlineSavedName();

// Save that Wi-Fi, or the one that worked for the download, in the chip: USP
// Mini takes it from there at its first start (src/ChipWifi.h). Only right
// before the restart into the installed firmware: it closes the loader's own
// network.
void onlineHandOver();

// Remember what the page asked for. An empty password for the saved name
// means the saved password. False: the name or password cannot be right.
bool onlineAsk(const String& name, const String& password);
bool onlineAsked();

// Do it all. Returns only on failure; success restarts the panel. The
// loader's own network must be closed before and opened again after it.
void onlineRun();

}  // namespace loader
