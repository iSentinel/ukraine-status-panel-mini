// WebPortal.h — HTTP config UI, REST API, and OTA endpoint
#pragma once
#include <Arduino.h>
#include "Settings.h"

void webPortalBegin(Settings& settings);
void webPortalLoop();
bool webPortalRebootDue();   // main polls this and calls ESP.restart()
// Called just before an alert check starts. On the ESP8266 a large request
// body that is still arriving is refused with 503 ("try again"), so that
// its memory is free for the check: alerts come first. Does nothing on
// the other boards, and when no such body is arriving.
void webPortalMakeRoom();
