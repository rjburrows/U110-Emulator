#include "native_engine.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>
namespace u110 {
std::shared_ptr<const NativeRoms> withPcmCards(std::shared_ptr<const NativeRoms> base, PcmCardImages& images,
                                               const PcmCardSlots& slots) {
    if (std::none_of(images.begin(), images.end(), [](const auto& bytes) { return bool(bytes); }))
        return base;
    auto roms = std::make_shared<NativeRoms>(*base);
    static std::mutex cacheMutex;
    static std::map<std::string, std::weak_ptr<const CardWaveBank>> cache;
    const std::lock_guard<std::mutex> lock(cacheMutex);
    for (auto entry = cache.begin(); entry != cache.end();) {
        if (entry->second.expired())
            entry = cache.erase(entry);
        else
            ++entry;
    }
    for (unsigned slot = 0; slot < images.size(); ++slot) {
        auto& raw = images[slot];
        if (!raw)
            continue;
        const auto bank = CardSense::waveBankForSlot(slot);
        const auto& hash = slots[slot].sha256;
        auto& cached = cache[hash];
        auto shared = cached.lock();
        if (!shared) {
            Bytes decoded(raw->size());
            for (std::size_t offset = 0; offset < decoded.size(); ++offset)
                decoded[offset] =
                    PcmRomRead::logicalData((*raw)[PcmRomRead::dumpOffset(std::uint32_t(offset))]);
            shared = std::make_shared<const CardWaveBank>(CardWaveBank{raw, std::move(decoded)});
            cached = shared;
        }
        raw = shared->raw;
        roms->cardWaveBanks |= 1u << bank;
        roms->cardFingerprints[bank] = hash;
        roms->cardWaves[bank] = std::move(shared);
    }
    return roms;
}

NativeEngine::NativeEngine(std::shared_ptr<const NativeRoms> r, const BatteryImage* memory)
    : roms(std::move(r)) {
    if (!roms || !roms->firmware || roms->firmware->size() != 65536 || !roms->waves ||
        roms->waves->size() != 0x400000)
        throw std::invalid_argument("Native playback needs complete validated ROMs");
    firmware = roms->firmware;
    if (memory)
        savedMemory = *memory;
    boot();
}
void NativeEngine::boot() {
    ProbeOptions opt;
    opt.modelPlayback = true;
    opt.playbackFrameRate = 32000;
    opt.traceLimit = 0;
    opt.captureMidiOut = true;
    opt.cardWaveBanks = roms->cardWaveBanks;
    auto next = std::make_unique<Machine>(*firmware, opt, trace, roms->waves.get(),
                                          savedMemory ? &*savedMemory : nullptr, roms->decodedWaves.get(),
                                          &roms->cardWaves);
    if (!next->advanceTo(72000000, 5000000)) {
        const auto& state = next->state();
        throw std::runtime_error("Native startup failed (" +
                                 (state.device.empty() ? state.reason : state.device) + ")");
    }
    machine = std::move(next);
    held = {};
    sustain = {};
    panelUntil = {};
    panelDown = 0;
    muted = auditionHeld = false;
    gainNow = 0.75f;
    error.store(AudioFault::None);
}
void NativeEngine::changeCardRoms(std::shared_ptr<const NativeRoms>& prepared) noexcept {
    std::uint8_t changedBanks = 0;
    for (unsigned bank = 0; bank < 4; ++bank)
        if (prepared->cardFingerprints[bank] != roms->cardFingerprints[bank])
            changedBanks |= 1u << bank;
    if (!changedBanks)
        return;
    machine->changeCardWaves(*prepared->waves, *prepared->decodedWaves, prepared->cardWaveBanks, changedBanks,
                             &prepared->cardWaves);
    // Return the previous owner in the delivery packet for worker-side reclamation.
    roms.swap(prepared);
}
void NativeEngine::resetStopped() noexcept {
    try {
        savedMemory = machine->batteryImage();
        boot();
    } catch (...) {
        muted = true;
        error.store(AudioFault::Restart);
    }
}
void NativeEngine::panelInput(std::uint8_t down, std::uint8_t pulse) noexcept {
    down &= 63;
    pulse &= 63;
    const auto rising = std::uint8_t(down & ~panelDown);
    panelDown = down;
    for (unsigned b = 0; b < 6; ++b)
        if ((rising | pulse) & (1u << b))
            panelUntil[b] = machine->state().cycles + 960000;
}
void NativeEngine::send(const std::uint8_t* data, std::size_t n) noexcept {
    if (!machine->enqueueMidi(machine->state().cycles, data, n)) {
        muted = true;
        error.store(AudioFault::MidiQueue, std::memory_order_relaxed);
    }
}
MidiAction NativeEngine::releaseChannel(unsigned channel) noexcept {
    // Serialize outstanding retriggers before CC123. Bound the work per event.
    constexpr unsigned releaseBudget = 128;
    unsigned released = 0;
    auto& keys = held[channel];
    for (unsigned key = 0; key < keys.size(); ++key) {
        while (keys[key]) {
            if (released == releaseBudget) {
                panic();
                return MidiAction::requestRestart;
            }
            const std::uint8_t off[] = {std::uint8_t(0x80 | channel), std::uint8_t(key), 0};
            send(off, 3);
            --keys[key];
            ++released;
        }
    }
    if (channel == 0 && auditionHeld) {
        const std::uint8_t off[] = {0x80, 60, 0};
        send(off, 3);
        auditionHeld = false;
    }
    return MidiAction::none;
}
MidiAction NativeEngine::midi(const std::uint8_t* data, std::size_t n) noexcept {
    if (muted || !data || (n != 2 && n != 3) || data[1] > 127)
        return MidiAction::none;
    const unsigned kind = data[0] & 0xf0, channel = data[0] & 15, key = data[1];
    if (n == 2) {
        if (kind == 0xc0 || kind == 0xd0)
            send(data, n);
        return MidiAction::none;
    }
    if (data[2] > 127 || kind < 0x80 || kind > 0xe0 || kind == 0xc0 || kind == 0xd0)
        return MidiAction::none;
    const unsigned value = data[2];
    auto& keys = held[channel];
    if (kind == 0xb0) {
        if (key == 120) {
            panic();
            return MidiAction::requestRestart;
        }
        if (key == 64)
            sustain[channel] = value >= 64;
        if (key == 121)
            sustain[channel] = false;
        if (key == 123 && releaseChannel(channel) == MidiAction::requestRestart)
            return MidiAction::requestRestart;
    }
    if (kind == 0x80 || (kind == 0x90 && !value)) {
        if (keys[key])
            --keys[key];
    }
    if (kind == 0x90 && value) {
        if (channel == 0 && key == 60 && auditionHeld) {
            const std::uint8_t off[] = {0x80, 60, 0};
            send(off, 3);
            auditionHeld = false;
        }
        if (keys[key] != 65535)
            ++keys[key];
    }
    send(data, n);
    return MidiAction::none;
}
bool NativeEngine::sysex(const std::uint8_t* data, std::size_t n) noexcept {
    if (muted || !data || n < 2 || n > maxSysExPacketBytes || data[0] != 0xf0 || data[n - 1] != 0xf7)
        return false;
    send(data, n);
    return !muted;
}
bool NativeEngine::audition(bool on) noexcept {
    if (muted)
        return false;
    if (on) {
        if (held[0][60] || sustain[0])
            return false;
        const std::uint8_t retrigger[] = {0x80, 60, 0, 0x90, 60, 100};
        send(retrigger + (auditionHeld ? 0 : 3), auditionHeld ? 6 : 3);
        auditionHeld = !muted;
        return auditionHeld;
    }
    if (!auditionHeld)
        return false;
    const std::uint8_t off[] = {0x80, 60, 0};
    send(off, 3);
    auditionHeld = false;
    return !muted;
}
void silenceOutputs(float* left, float* right, std::size_t samples, float* const* dryOutputs,
                    bool* dryValid) noexcept {
    if (left)
        std::fill_n(left, samples, 0.f);
    if (right)
        std::fill_n(right, samples, 0.f);
    if (dryOutputs)
        for (unsigned c = 0; c < 6; ++c)
            if (dryOutputs[c])
                std::fill_n(dryOutputs[c], samples, 0.f);
    if (dryValid)
        *dryValid = false;
}
void NativeEngine::render(float* left, float* right, std::size_t n, double rate, float gain,
                          float* const* dryOutputs, bool* dryValid) noexcept {
    if (dryValid)
        *dryValid = true;
    if (!left || !right || !std::isfinite(rate) || rate < 8000 || rate > 384000 || muted) {
        silenceOutputs(left, right, n, dryOutputs, dryValid);
        return;
    }
    bool running = true;
    try {
        for (std::size_t offset = 0; offset < n;) {
            auto mask = panelDown;
            for (unsigned b = 0; b < panelUntil.size(); ++b)
                if (machine->state().cycles < panelUntil[b])
                    mask |= std::uint8_t(1u << b);
            machine->setPanelMask(mask);
            const auto count = std::min<std::size_t>(128, n - offset);
            std::array<float*, 6> dry{};
            if (dryOutputs)
                for (unsigned c = 0; c < dry.size(); ++c)
                    if (dryOutputs[c])
                        dry[c] = dryOutputs[c] + offset;
            bool valid = false;
            // Request one Mix stream. Gain and saturation write both host channels below.
            running =
                machine->renderBounded(left + offset, left + offset, count, rate, maxInstructionsPerSample,
                                       dryOutputs ? dry.data() : nullptr, dryValid ? &valid : nullptr);
            if (!running)
                break;
            if (dryValid && !valid)
                *dryValid = false;
            offset += count;
        }
    } catch (...) {
        running = false;
    }
    if (!running || machine->state().midiOverruns || machine->state().midiDisabledDrops) {
        muted = true;
        error.store(running ? AudioFault::MidiReceive : AudioFault::Render, std::memory_order_relaxed);
        silenceOutputs(left, right, n, dryOutputs, dryValid);
        return;
    }
    gain = std::isfinite(gain) ? std::clamp(gain, 0.f, 1.f) : 0.f;
    const auto smoothing = float(std::min(1., 1. / (rate * 0.005)));
    for (std::size_t i = 0; i < n; ++i) {
        gainNow += (gain - gainNow) * smoothing;
        left[i] = right[i] = std::tanh(left[i] * gainNow);
    }
}
} // namespace u110
