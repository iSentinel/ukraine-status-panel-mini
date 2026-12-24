#pragma once
// Host-only stand-in: Platform.h only calls update().
struct HostMdns { void update() {} };
extern HostMdns MDNS;
