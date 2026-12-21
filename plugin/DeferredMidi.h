#pragma once
#include "playback_limits.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <limits>

// Host callback only. Store a bounded timestamp
// per event. Offsets span successive missed blocks, saturating at INT_MAX.
class DeferredMidi {
  public:
    enum class Result { accepted, midiOverflow, sysexOverflow };
    bool empty() const noexcept { return used == 0; }
    void clear() noexcept {
        used = 0;
        elapsed = 0;
        containsSysEx = false;
    }
    bool discardStale(std::uint64_t current) noexcept {
        if (empty() || generation == current)
            return false;
        clear();
        return true;
    }
    Result append(std::uint64_t current, std::uint64_t inputEpoch, const std::uint8_t* data,
                  int size, int offset) noexcept {
        if (size <= 0)
            return Result::accepted;
        const bool sysex = data[0] == 0xf0;
        const auto needed = header + (sysex ? sizeof(inputEpoch) : 0u) + std::size_t(size);
        if (size > int(u110::maxSysExPacketBytes) || needed > bytes.size() - used) {
            const bool interrupted = containsSysEx || sysex;
            clear();
            return interrupted ? Result::sysexOverflow : Result::midiOverflow;
        }
        generation = current;
        if (sysex)
            containsSysEx = true;
        const int position = plus(offset);
        const auto length = std::uint16_t(size | (sysex ? sysexFlag : 0));
        write(&position, sizeof(position));
        write(&length, sizeof(length));
        if (sysex)
            write(&inputEpoch, sizeof(inputEpoch));
        write(data, std::size_t(size));
        return Result::accepted;
    }
    void advance(int frames) noexcept {
        if (!empty())
            elapsed = plus(frames);
    }
    template<class Dispatch>
    void replay(std::uint64_t currentEpoch, int limit, Dispatch dispatch) {
        // Old messages must precede new ones, even a same-key note-off at zero.
        for (std::size_t i = 0; i < used;) {
            int at;
            std::uint16_t size;
            std::memcpy(&at, bytes.data() + i, sizeof(at));
            std::memcpy(&size, bytes.data() + i + sizeof(at), sizeof(size));
            i += header;
            bool valid = true;
            if (size & sysexFlag) {
                size = std::uint16_t(size & ~sysexFlag);
                std::uint64_t epoch;
                std::memcpy(&epoch, bytes.data() + i, sizeof(epoch));
                i += sizeof(epoch);
                valid = epoch == currentEpoch;
            }
            if (valid)
                dispatch(bytes.data() + i, int(size), std::min(at, limit));
            i += size;
        }
        clear();
    }
  private:
    int plus(int n) const noexcept {
        return elapsed + std::clamp(n, 0, std::numeric_limits<int>::max() - elapsed);
    }
    void write(const void* ptr, std::size_t n) noexcept {
        std::memcpy(bytes.data() + used, ptr, n);
        used += n;
    }
    static constexpr int sysexFlag = 0x8000;
    static constexpr auto header = sizeof(int) + sizeof(std::uint16_t);
    std::array<std::uint8_t, 16384> bytes;
    std::uint64_t generation = 0;
    std::size_t used = 0;
    int elapsed = 0;
    bool containsSysEx = false;
};
