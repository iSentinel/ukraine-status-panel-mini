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
// Room for the new firmware: the last 1020 KB before the storage area of
// the panel (flash 0x201000..0x300000). The new file is written there, far
// from the loader itself at the start of the flash, so the two never
// overlap: if the chip restarts while the boot loader copies the new file
// into place, the copy is repeated from an intact source. A power cut is
// different: the copy order lives in memory that is lost without power, so
// a cut during the copy leaves a half-written firmware (repair over UART).
// Every panel file fits: the largest program the flash layout allows is
// 1044464 bytes (tools/verify_usp_mini_image.py).
#ifdef USP_LOADER_ROOM   // only the test program of factory_test/ sets it
constexpr uint32_t kRoom = USP_LOADER_ROOM;
#else
constexpr uint32_t kRoom = 0xFF000;
#endif
// Most Wi-Fi networks the page offers in its list: enough for a block of
// flats, and the reply stays small.
constexpr uint8_t kMostNetworks = 20;

}  // namespace loader
