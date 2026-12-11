// LoaderScreen.h — what the loader shows on the panel's screen.
//
// The screen tells where to go (network, QR code, address), shows the
// progress while a file is installed, and the result. It uses the drawing
// code of the main firmware (src/Gfx.cpp), so the panel starts the same way.
#pragma once
#include <Arduino.h>

namespace loader {

void screenBegin();
// The start screen. `homeIp` is the address in the home Wi-Fi ("" = none).
void screenHome(const String& homeIp);
void screenBusy();                     // an upload has started
void screenProgress(uint8_t percent);  // 0..100
void screenFailed(const char* code);   // the file was refused: why
void screenDone();                     // installed, restarting

}  // namespace loader
