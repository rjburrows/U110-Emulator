#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "playback_limits.h"
#include <array>
#include <atomic>

// Each swap hands storage to the DAW. Its replacement can be arbitrarily small.
// Only the idle thread resizes returned buffers, outside the renderer lock.
class HostMidiStorage {
  public:
    static constexpr unsigned drainLimit = 4096;
    static constexpr std::size_t overhead = sizeof(juce::int32) + sizeof(juce::uint16);
    static constexpr std::size_t frameBytes = u110::maxSysExPacketBytes + overhead;
    // F0 F7 is the shortest frame. One frame can straddle drain calls.
    static constexpr std::size_t reserve = drainLimit * (1 + overhead / 2)
                                         + (u110::packetQueueCapacity + 1) * frameBytes;

    HostMidiStorage() { replenish(); }
    void replenish() {
        for (auto& slot : slots) {
            if (!slot.ready.load(std::memory_order_acquire)) {
                slot.buffer.clear();
                slot.buffer.ensureSize(reserve);
                slot.ready.store(true, std::memory_order_release);
            }
        }
    }
    // A ready slot belongs to the render owner until it hands the buffer to
    // the DAW. The idle renderer can assemble a bank incrementally in place.
    juce::MidiBuffer* stage() noexcept {
        if (!staged)
            for (auto& slot : slots)
                if (slot.ready.load(std::memory_order_acquire)) {
                    staged = &slot;
                    break;
                }
        return staged ? &staged->buffer : nullptr;
    }
    void reset() noexcept {
        if (staged)
            staged->buffer.clear();
        staged = nullptr;
    }
    bool acquire(juce::MidiBuffer& destination) noexcept {
        if (!stage())
            return false;
        staged->buffer.swapWith(destination);
        staged->ready.store(false, std::memory_order_release);
        staged = nullptr;
        return true;
    }
  private:
    struct Slot {
        juce::MidiBuffer buffer;
        std::atomic<bool> ready{false};
    };
    std::array<Slot, 2> slots;
    Slot* staged = nullptr; // Render owner only, protected by nativeLock.
};
