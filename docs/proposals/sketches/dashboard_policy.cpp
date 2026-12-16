// Standalone C++17 reference; not linked into the panel firmware.
// Status: idea, not planned. Sketch only: CI does not build or test this file.
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>

namespace reference {
enum class Source : uint8_t { Privat = 0, Mono = 1, Nbu = 2 };
constexpr uint8_t supported(Source source, bool esp8266) {
    switch (source) {
    case Source::Privat: return 3;
    case Source::Mono: return esp8266 ? 0 : 7;
    case Source::Nbu: return 7;
    }
    return 0;
}
constexpr uint8_t effective(Source source, bool esp8266, uint8_t selected) {
    return selected & supported(source, esp8266);
}
// Historical: strict rule from the original review. PR #38 keeps the stored
// choice and only hides unsupported currencies, so this rule is superseded.
constexpr bool validSelection(Source source, bool esp8266, uint8_t selected) {
    return selected != 0 && selected == effective(source, esp8266, selected);
}
constexpr uint8_t visibleRates(Source source, bool esp8266, uint8_t selected,
                               uint8_t available) {
    return effective(source, esp8266, selected) & available;
}

constexpr std::array<uint8_t, 11> preset{0,1,10,11,5,3,6,7,4,8,9};
constexpr std::array<uint8_t, 9> legacy{0,1,3,5,6,7,4,8,9};
constexpr uint16_t bit(uint8_t id) { return uint16_t(1u << id); }
constexpr uint16_t personalMask = bit(0)|bit(1)|bit(10)|bit(11)|bit(5);
constexpr uint16_t oldOrderMask = bit(0)|bit(1)|bit(3)|bit(4)|bit(5)|
                                  bit(6)|bit(7)|bit(8)|bit(9);
constexpr uint16_t knownOrderMask = oldOrderMask|bit(10)|bit(11);
using Order = std::array<uint8_t, 11>;
// Accept only the exact old/new permutation. Append missing IDs, not enabled bits.
bool migrateOrder(const uint8_t* ids, size_t count, Order& out) {
    if (!ids || (count != 9 && count != 11)) return false;
    uint16_t seen = 0;
    Order candidate{};
    for (size_t i = 0; i < count; ++i) {
        const auto id = ids[i];
        if (id >= 16 || !(knownOrderMask & bit(id)) || (seen & bit(id)))
            return false;
        candidate[i] = id;
        seen |= bit(id);
    }
    if (seen != (count == 9 ? oldOrderMask : knownOrderMask)) return false;
    if (count == 9) { candidate[9] = 10; candidate[10] = 11; }
    out = candidate;
    return true;
}
constexpr uint64_t packOrder(const Order& order) {
    uint64_t value = 0;
    for (size_t i = 0; i < order.size(); ++i)
        value |= uint64_t(order[i]) << (4 * i);
    return value;
}

struct WeatherDemand { bool home; bool kyiv; };
constexpr WeatherDemand weatherDemand(uint16_t mask, bool homeTempLayout,
                                     bool homeConfigured, bool sameLocation) {
    const bool kyiv = (mask & bit(10)) != 0;
    const bool home = homeConfigured && ((mask & bit(1)) ||
                      ((mask & bit(0)) && homeTempLayout) ||
                      (kyiv && sameLocation));
    return {home, kyiv && !(home && sameLocation)};
}

// UTC timestamp validation after payload/schema/range checks.
// The caller owns wall-clock trust and invalidation on a time adjustment.
struct Lease {
    uint32_t observed = 0, startMs = 0, remainingMs = 0;
    bool valid = false;
    bool fresh(uint32_t now) const {
        return valid && uint32_t(now - startMs) < remainingMs;
    }
    void expire(uint32_t now) { if (!fresh(now)) valid = false; }
    bool accept(uint32_t ts, uint32_t ttl, uint32_t wallNow, uint32_t monoNow,
                bool trusted) {
        if (!trusted || !ts || ttl < 10 || ttl > 3600) return false;
        // Reject all future observations here; no implicit clock-skew allowance.
        if (ts > wallNow || wallNow - ts >= ttl) return false;
        // Keep high-water timestamp even after expiry; duplicate cannot renew TTL.
        if (observed && ts <= observed) return false;
        observed = ts;
        startMs = monoNow;
        remainingMs = (ttl - (wallNow - ts)) * 1000u;
        valid = true;
        return true;
    }
};
}  // namespace reference

int main() {
    using namespace reference;
    assert(effective(Source::Privat, true, 7) == 3);
    assert(effective(Source::Privat, true, 4) == 0);
    assert(!validSelection(Source::Privat, true, 4));
    assert(!validSelection(Source::Privat, true, 7));
    assert(validSelection(Source::Nbu, true, 4));
    assert(!validSelection(Source::Mono, true, 1));
    assert(validSelection(Source::Mono, false, 4));
    assert(visibleRates(Source::Nbu, true, 5, 2) == 0);
    assert(visibleRates(Source::Nbu, true, 5, 3) == 1);
    Order order{};
    assert(migrateOrder(legacy.data(), legacy.size(), order));
    assert(order[9] == 10 && order[10] == 11);
    assert(migrateOrder(preset.data(), preset.size(), order));
    assert(order == preset);
    auto broken = preset; broken[1] = 0;
    assert(!migrateOrder(broken.data(), broken.size(), order));
    assert(order == preset);
    auto wrongOld = legacy; wrongOld[1] = 10;
    assert(!migrateOrder(wrongOld.data(), wrongOld.size(), order));
    assert(packOrder(preset) < (uint64_t(1) << 53));
    assert(!(personalMask & bit(7)));
    auto d = weatherDemand(bit(0), true, true, false);
    assert(d.home && !d.kyiv);
    d = weatherDemand(bit(0), false, true, false);
    assert(!d.home && !d.kyiv);
    d = weatherDemand(personalMask, true, true, true);
    assert(d.home && !d.kyiv);
    d = weatherDemand(personalMask, true, true, false);
    assert(d.home && d.kyiv);
    d = weatherDemand(bit(10), false, true, true);
    assert(d.home && !d.kyiv);
    d = weatherDemand(bit(10), false, false, true);
    assert(!d.home && d.kyiv);
    Lease lease;
    assert(!lease.accept(100, 120, 110, 0, false));
    assert(!lease.accept(111, 120, 110, 0, true));
    assert(!lease.accept(100, 10, 110, 0, true));
    assert(!lease.accept(100, 3601, 110, 0, true));
    assert(lease.accept(100, 120, 110, 0xfffffff0u, true));
    assert(lease.fresh(0x10));
    assert(!lease.accept(100, 120, 111, 0x10, true));
    assert(!lease.accept(99, 120, 111, 0x10, true));
    lease.expire(0xfffffff0u + 110000u);
    assert(!lease.valid);
    assert(!lease.accept(100, 120, 112, 0x20, true));
    assert(lease.accept(112, 120, 112, 0x20, true));
    std::puts("PASS: currency, order migration, weather demand, MQTT lease");
}
