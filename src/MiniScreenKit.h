#pragma once
// What the screens of src/MiniMode.cpp lend to a screen that has a source
// file of its own (MiniFunctions.h): the colours of the theme and the few
// ways to write a text, so every screen keeps the same look.
//
// The code stays in MiniMode.cpp; only what a screen really uses is here.
#include <stdint.h>
#include "MiniCities.h"     // Language
#include "MiniCurrency.h"   // RatesAge
#include "MiniSmoothText.h"

namespace screenkit {
/** Width of the outer band of the screen; the alert frame is drawn there. */
constexpr int kScreenEdge = 4;
/** Top of the bottom line that tells how old the data are. */
constexpr int kRateAgeTop = 183;

// Colours of the chosen theme.
uint16_t ink();      // usual text
uint16_t muted();    // less important text and old data
uint16_t accent();   // names

// The fonts of the texts. Do not use kSmoothText and kSmoothSmall here:
// every source file that names them gets its own copy, 14 KB of flash.
const SmoothFont& usualFont();   // 17 points high
const SmoothFont& smallFont();   // 13 points high

/** The title of the page, in the top left corner. */
void screenTitle(const char* title, uint16_t color, uint16_t bg);
/** A text with its right edge at `right`. */
void textRightAt(const SmoothFont& font, const char* text, int right, int top,
                 uint16_t color, uint16_t bg);
/** A moment (Unix seconds) by the panel's clock: "14.12 10:05". */
void dayAndTime(uint32_t at, char (&out)[16]);
/** The bottom line under prices: "prices of 14.12 10:05", "old: ..." or
 *  "no data" when they are not `known`. */
void pricesAgeLine(uspmini::Language lang, bool known, const char* when, uspmini::RatesAge age,
                   uint16_t bg);

/** Copy the text for the language of the screen to `out`. The three texts
 *  are in flash: MINI_LABEL_LITERAL("..."). */
void label(uspmini::Language lang, const char* uk, const char* ru, const char* en,
           char (&out)[24]);
}  // namespace screenkit
