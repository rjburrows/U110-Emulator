#pragma once
#include "machine.h"
namespace u110 {
struct PianoBank {
    struct Layer {std::array<VoiceStart,2> partials{};unsigned count=0;};
    static constexpr std::array<unsigned,1> velocities{100};
    Bytes decodedWaves;
    std::array<std::array<Layer,1>,128> keys{};
};
struct PianoBuild {std::unique_ptr<PianoBank> bank;ProbeResult boot;};
// Worker-only firmware interrogation; returned bank contains no live CPU.
PianoBuild buildPiano(const Bytes& firmware,const Bytes& rawWaves);
}
