// WebPortal.h — HTTP config UI, REST API, and OTA endpoint
#pragma once
#include <Arduino.h>
#include "RestartWhy.h"
#include "Settings.h"
#include "WaitingClients.h"

void webPortalBegin(Settings& settings);
void webPortalLoop();
bool webPortalRebootDue();   // main polls this and calls ESP.restart()
RestartWhy webPortalRebootWhy();   // what that restart is for
// millis() when a person last used the settings page (opened it, saved,
// looked for networks, sent a firmware file), 0 when never. The requests
// that programs repeat (status, messages, widgets, screen) do not count.
uint32_t webPortalUsedAt();
// Called just before an alert check starts. On the ESP8266 a large request
// body that is still arriving is refused with 503 ("try again"), so that
// its memory is free for the check: alerts come first. While there is
// no room for `need`, every other unfinished request and the connections
// that wait behind it are closed too (issue #307). Does nothing on the other boards.
void webPortalMakeRoom(const waitingclients::Room& need);
// True while such a body is arriving (ESP8266; false on the other boards).
// Downloads other than the alert check wait for it: a download that ran in
// the middle would leave the memory in pieces too small for the page to
// read the body (seen on an Ultra: 3 of 20 settings saves got 503). The
// wait is short: a body has at most 3 s to arrive.
bool webPortalTakingLargeBody();
// True while the connection must stay: a large body is arriving, new firmware
// is being written, or a restart is on its way.
bool webPortalNeedsNetwork();
