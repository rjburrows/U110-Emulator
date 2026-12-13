#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
namespace u110 {
// Powered board, ideal unity buffer IC4b: BA1 -> R15 -> P0.0/ACH0.
// Service notes p.13: other P0 analog inputs grounded, VREF at nominal +5 V.
struct AnalogInputs {
    static constexpr unsigned referenceMv=5000;
    unsigned batteryMv=3000;
    std::uint64_t samples=0;
    unsigned lastChannel=0;
    std::uint16_t lastSample=0;
    explicit AnalogInputs(unsigned mv=3000):batteryMv(mv) {
        if (mv>referenceMv) throw std::invalid_argument("Battery input must be 0..5000 mV");
    }
    std::uint16_t sample(unsigned channel) {
        if (channel>7) throw std::out_of_range("Analog channel");
        lastChannel=channel;
        lastSample=channel==0?std::uint16_t(std::min(1023u,batteryMv*1024/referenceMv)):0;
        ++samples;return lastSample;
    }
};
}
