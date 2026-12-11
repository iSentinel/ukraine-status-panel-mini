// Time sync every 2 minutes (the SDK default is once an hour). The power
// schedule is only fetched while the clock is trusted, that is the last sync
// is less than 5 minutes old. The ESP8266 core calls this weak hook to ask
// for the interval.
// (The ESP32 sets the same interval in Platform_esp32.cpp.)
#if defined(ARDUINO_ARCH_ESP8266)
#include <stdint.h>
extern "C" uint32_t sntp_update_delay_MS_rfc_not_less_than_15000() {
    return 120000UL;
}
#endif

