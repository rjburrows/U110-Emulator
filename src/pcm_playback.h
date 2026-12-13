#pragma once
#include <cstdint>
#include <array>
namespace u110 {
// Diagnostic counters only. The LP runtime is owned by Machine, not its snapshot.
struct PcmPlayback {
    unsigned frameRate=34000;
    std::uint64_t frames=0,starts=0,interruptEdges=0,readRequests=0,readbacks=0;
    float previousOutput=0,currentOutput=0;
    bool readbackKnown=false;
    std::uint32_t enabledMask=0;
    std::array<std::int32_t,32> volumes{};
};
}
