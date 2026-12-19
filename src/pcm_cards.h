#pragma once

#include "roms.h"
#include <array>
#include <string_view>

namespace u110 {
struct PcmCardSlot {
    std::string path, sha256;
    unsigned number=0;
    bool mounted = false;
    bool reversedPages = false; // Detected at load time, not serialized.
    const char* layout() const noexcept {
        if (!mounted) return path.empty() ? "Empty" : "Unavailable";
        return reversedPages ? "Raw reversed A8-A15" : "Raw standard";
    }
    bool operator==(const PcmCardSlot& other) const {
        return path==other.path && sha256==other.sha256 && number==other.number && mounted==other.mounted;
    }
};
using PcmCardSlots=std::array<PcmCardSlot,4>;

// Saved catalogue identity is distinct from firmware Tone Media for SPLA-01.
inline constexpr unsigned spla01 = 101;
inline constexpr unsigned toneMedia(unsigned id) { return id == spla01 ? 1 : id; }
inline bool mediaConflict(const PcmCardSlot& a, const PcmCardSlot& b) {
    return a.number && b.number && a.number != b.number && toneMedia(a.number) == toneMedia(b.number);
}
std::string_view pcmCardLibrary(unsigned number);
bool validPcmCardPath(const std::string&);
Bytes readPcmCard(PcmCardSlot&);
void mountPcmCard(Bytes& map,const Bytes& card,unsigned slot);
}
