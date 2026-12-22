#include "native_engine.h"
#include "rom_catalog.h"
#include "hash.h"
#include <cmath>
#include <iostream>

int main(int argc, char** argv) try {
    using namespace u110;
    if (argc != 2) throw std::runtime_error("Expected a private 2.03 ROM folder");
    auto images = loadRoms(argv[1], catalog());
    auto roms = std::make_shared<NativeRoms>();
    roms->firmware = std::make_shared<const Bytes>(std::move(images[0].bytes));
    std::vector<Bytes> waves;
    for (unsigned i = 1; i <= 4; ++i) waves.push_back(std::move(images[i].bytes));
    roms->waves = std::make_shared<const Bytes>(assembleWaves(waves));
    NativeEngine engine(roms);
    Bytes pcm;
    float left[128], right[128];
    float peak = 0;
    for (unsigned block = 0; block < 900; ++block) {
        if (block == 20 || block == 200 || block == 340 || block == 480) {
            const std::uint8_t msg[]{std::uint8_t(block < 340 ? 0x90 : 0x80),
                                     std::uint8_t(block == 20 || block == 340 ? 60 : 67), 100};
            engine.midi(msg, sizeof(msg));
        }
        engine.render(left, right, 128, 48000, .75f);
        for (unsigned frame = 0; frame < 128; ++frame)
            for (float sample : {left[frame], right[frame]}) {
                if (!std::isfinite(sample) || std::abs(sample) > 1) throw std::runtime_error("Invalid audio");
                peak = std::max(peak, std::abs(sample));
                auto word = std::uint16_t(std::lround(sample * 32767.f));
                pcm.push_back(std::uint8_t(word));
                pcm.push_back(std::uint8_t(word >> 8));
            }
    }
    const auto digest = sha256(pcm);
    std::cout << "Stereo PCM SHA-256 " << digest << " peak " << peak << '\n';
    return engine.fault() || peak < .001f || digest != "8ee90c4fc3a6444b95af49310de752e3387e51b26187abbc6b5060729bccb805";
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
