// Regression coverage for compact network URL buffers.
#include <cassert>
#include <cstring>
#include <initializer_list>
#include "MiniCities.h"
#include "MiniAir.h"

using namespace uspmini;

int main() {
    for (float lat : {-90.0f, 90.0f, 0.0f}) {
        for (float lon : {-180.0f, 180.0f, 0.0f}) {
            for (int days : {0, 2, 3}) {
                char full[320], compact[weatherUrlCapacity(3)];
                const unsigned size = weatherUrlCapacity(days);
                assert(weatherUrl(lat, lon, full, sizeof(full), days));
                assert(weatherUrl(lat, lon, compact, size, days));
                assert(std::strcmp(full, compact) == 0);
                assert(!weatherUrl(lat, lon, compact, std::strlen(full), days));
            }
            char full[160], compact[kAirUrlSize];
            assert(airUrl(lat, lon, full, sizeof(full)));
            assert(airUrl(lat, lon, compact, sizeof(compact)));
            assert(std::strcmp(full, compact) == 0);
            assert(!airUrl(lat, lon, compact, std::strlen(full)));
        }
    }
    char out[320];
    assert(!weatherUrl(91, 0, out, sizeof(out), 0));
    assert(!weatherUrl(0, 0, out, sizeof(out), 1));
    assert(!airUrl(0, 181, out, sizeof(out)));
}
