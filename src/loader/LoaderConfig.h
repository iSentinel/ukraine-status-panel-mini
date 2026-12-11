// LoaderConfig.h — fixed values of the loader, in one place.
//
// The loader is a small separate firmware (see README.md in this folder).
// Its own open Wi-Fi network and address never change, so the QR code on
// the screen (kLoaderQrRows in src/MiniSetup.h) can be made once.
#pragma once
#include <stdint.h>

namespace loader {

// Name of the loader's open Wi-Fi network. The QR code holds the same name:
// after a change, remake it with  python tools/make_wifi_qr.py <name>
constexpr char kNetwork[] = "USP-mini-Loader";
// The loader's address in its own network.
constexpr uint8_t kApIp[4] = {192, 168, 4, 1};
constexpr char kApUrl[] = "http://192.168.4.1";
// How long the loader tries the home Wi-Fi saved in the chip before it
// gives up on it and keeps only its own network (milliseconds).
constexpr uint32_t kHomeWifiWaitMs = 20000;

}  // namespace loader
