#include "PatchMedia.h"
#include "rom_catalog.h"
#include "sysex.h"
#include <fstream>
#include <iostream>

namespace {
template <typename F> void reject(F fn) {
    try { fn(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Malformed input accepted");
}
}
int main(int argc, char** argv) try {
    using namespace u110;
    if (argc != 2) return 2;
    const auto spec = catalog().front();
    for (const size_t size : {size_t(0), spec.size - 1, spec.size, spec.size + 1})
        reject([&] { validateRom(spec, Bytes(size, 0xff)); });
    const std::filesystem::path file(argv[1]);
    if (std::filesystem::exists(file)) return 2;
    for (unsigned size : {0u, 131072u, 524287u, 524288u, 524289u}) {
        std::ofstream output(file, std::ios::binary);
        if (size) output.seekp(size-1).put('x');
        output.close();
        if (!output) return 2;
        PcmCardSlot card;
        card.path = file.u8string();
        reject([&] { readPcmCard(card); });
        std::filesystem::remove(file);
    }
    const auto frame = encodeSysex({{15, sysexTemporary, Bytes(128)}, {15, sysexTemporary+128, Bytes(128)}});
    for (size_t i = 0; i < frame.size(); ++i)
        reject([&] { parsePatchFile(Bytes(frame.begin(), frame.begin()+i)); });
    BatteryImage memory{};
    memory.external[0x14] = 1;
    memory.external[63*128+0x64] = 8;
    PcmCardSlots slots{};
    slots[2].number = spla01;
    slots[2].mounted = true;
    const auto result = missingMedia(memory, slots);
    if (result[1].any() || !result[8][63] || result[8].count()!=1) return 1;
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
