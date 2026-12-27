#pragma once
#include <stdint.h>

namespace BenchGauge {
// Read one little-endian word. Keep the existing STOP between the register
// pointer and read. Never cast Wire's -1 (empty buffer) to an unsigned byte.
template <class Bus>
bool read(Bus &bus, uint8_t addr, uint8_t reg, uint16_t &value, uint16_t limit = 65535) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        bus.beginTransmission(addr);
        const auto written = bus.write(reg);
        if (bus.endTransmission(true) != 0 || written != 1) continue;
        if (bus.requestFrom(addr, 2) != 2 || bus.available() < 2) continue;
        const int lo = bus.read();
        const int hi = bus.read();
        if (lo < 0 || hi < 0) continue;
        const uint16_t word = (hi << 8) | lo;
        if (word > limit) continue;
        value = word;
        return true;
    }
    return false;
}
} // namespace BenchGauge
