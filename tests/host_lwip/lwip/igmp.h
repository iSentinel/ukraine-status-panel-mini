// Host-only stand-in for the network library (lwIP): groups of receivers.
#pragma once
#include "netif.h"

int8_t igmp_joingroup_netif(netif* link, const ip4_addr_t* group);
int8_t igmp_leavegroup_netif(netif* link, const ip4_addr_t* group);
