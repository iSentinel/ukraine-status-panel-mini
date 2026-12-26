#pragma once
// The live mode of the screen program: one panel that keeps running and
// takes commands, for the screen simulator (tools/screen_sim.py). The
// commands are listed in live_panel.cpp. Never on target include paths.
#include "MiniMode.h"
#include "Settings.h"

/** The scenes a live panel can start from: the cases of screen_cases.cpp. */
struct Scenes {
  /** The name of scene number `index`, nullptr after the last one. */
  const char* (*name)(size_t index);
  /** Start scene `name` on the panel `m`, as if it was just switched on.
   *  False when there is no such scene: then nothing is changed. */
  bool (*start)(const char* name, Settings& s, MiniMode& m);
};

/** Read commands from the standard input, one per line, and answer each on
 *  the standard output, until the input ends. Returns the exit code. */
int livePanel(const Scenes& scenes);
