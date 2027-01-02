// Host-only stand-in for the network library (lwIP): where the packet that is
// being handed over came in.
#pragma once
#include "netif.h"

netif* ip_current_input_netif();
