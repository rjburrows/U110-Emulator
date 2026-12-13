#pragma once

namespace u110 {
inline constexpr unsigned firmwareClockHz = 12000000;
inline constexpr unsigned midiByteClockCycles = firmwareClockHz / 3125;
inline constexpr unsigned maxInstructionsPerSample = 512;
inline constexpr unsigned maxSysExPacketBytes = 266;
inline constexpr unsigned packetQueueCapacity = 128;
inline constexpr unsigned safeSysExGapMicroseconds = 120000;

enum class AudioFault { None, MidiQueue, Render, Restart, MidiReceive };

inline const char* faultDescription(AudioFault fault) noexcept {
    switch (fault) {
        case AudioFault::None: return "None";
        case AudioFault::MidiQueue: return "MIDI queue full or firmware stopped. Pause the sender.";
        case AudioFault::Render: return "Firmware execution stopped during playback.";
        case AudioFault::Restart: return "Firmware restart failed.";
        case AudioFault::MidiReceive: return "Firmware missed MIDI data. Pause the sender.";
    }
    return "Unknown playback fault.";
}
}
