#pragma once
// How a screen message (/api/notify, the update reminder) is cut into
// lines: whole words, as many as fit in one line of the message card.
// Kept apart from the drawing (MiniMode.cpp) so that a computer can check
// that a text fits (tests/test_update_reminder.cpp).
#include <stddef.h>
#include <string.h>

namespace uspmini {
constexpr int kNoticeLineWidth = 224;   // points in one line of the card
constexpr int kNoticeLines = 4;         // lines the card has room for

/**
 * Copy the next line of `text` into `out`: as many whole words as fit in
 * kNoticeLineWidth points. A first word wider than a line is still taken,
 * alone on its line, so the message goes on after it; the screen then
 * shows only the part of that word that fits (noticeFits() is false for
 * such a text). The line is empty only when the first word does not fit
 * in `out`. A line break in the text ends the line.
 *
 * @param text  the rest of the message (UTF-8, words split by spaces).
 * @param out   the line.
 * @param width the width in points of a piece of text, for the font used.
 * @return the rest of the text, after this line.
 */
template <size_t N, class Width>
const char* noticeLine(const char* text, char (&out)[N], Width width) {
  size_t used = 0, fit = 0;
  const char* rest = text;
  while (*text) {
    const char* word = text;
    while (*text && *text != ' ' && *text != '\n') ++text;
    const size_t length = size_t(text - word);
    if (used + length + 1 >= N) break;
    memcpy(out + used, word, length);
    out[used + length] = 0;
    if (fit && width(out) > kNoticeLineWidth) break;
    used += length;
    fit = used;
    while (*text == ' ') ++text;
    rest = text;
    if (*text == '\n') { ++rest; break; }
    out[used++] = ' ';
  }
  out[fit] = 0;
  return rest;
}

/**
 * True when the whole `text` fits in the card: at most kNoticeLines lines
 * and no word wider than a line.
 */
template <size_t N, class Width>
bool noticeFits(const char* text, char (&line)[N], Width width) {
  for (int n = 0; n < kNoticeLines && *text; ++n) {
    text = noticeLine(text, line, width);
    if (!line[0] || width(line) > kNoticeLineWidth) return false;
  }
  return !*text;
}
}  // namespace uspmini
