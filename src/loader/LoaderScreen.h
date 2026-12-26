// LoaderScreen.h — what the loader shows on the panel's screen.
//
// The screen tells where to go (network, QR code, address), shows the
// progress while a file is installed, and the result. It uses the drawing
// code of the main firmware (src/Gfx.cpp), so the panel starts the same way.
#pragma once
#include <Arduino.h>

namespace loader {

void screenBegin();
void screenHome();                     // network, QR code, address
void screenStep(const char* line1, const char* line2);  // work before a download
void screenBusy();                     // a file has started to arrive
void screenProgress(uint8_t percent);  // 0..100
void screenFailed(const char* code);   // the file was refused: why
void screenDone();                     // installed, restarting
void screenNoWifi();                   // the loader's network did not start

}  // namespace loader
