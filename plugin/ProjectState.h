#pragma once
#include "machine.h"
#include "StateLimits.h"
#include "pcm_cards.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace u110 {

struct ProjectState {
    std::string romFolder, firmware;
    float volume = 0.75f;
    std::int64_t savedAtMs = 0;
    std::shared_ptr<const BatteryImage> memory;
    PcmCardSlots cards;
};

bool decodeProjectState(const void* data, int size, ProjectState& state, std::string& error);
void encodeProjectState(const std::string& romFolder, const std::string& firmware, float volume,
                        const BatteryImage* memory, juce::MemoryBlock& destination,
                        std::int64_t savedAtMs = 0, const PcmCardSlots& cards = {});
} // namespace u110
