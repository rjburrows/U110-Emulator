#pragma once
#include "machine.h"
#include "playback_limits.h"
#include "pcm_cards.h"
#include <atomic>
#include <ostream>
namespace u110 {
struct NativeRoms {
    std::shared_ptr<const Bytes> firmware;
    std::shared_ptr<const Bytes> waves,decodedWaves;
    std::uint8_t cardWaveBanks=0;
    std::array<std::string,4> cardFingerprints;
    CardWaveBanks cardWaves;
};
using PcmCardImages=std::array<std::shared_ptr<const Bytes>,4>;
std::shared_ptr<const NativeRoms> withPcmCards(std::shared_ptr<const NativeRoms> base,
                                               PcmCardImages& images,const PcmCardSlots& slots);
enum class MidiAction { none, requestRestart };

void silenceOutputs(float* left,float* right,std::size_t samples,float* const* dryOutputs,bool* dryValid) noexcept;

// Prepared off the callback. Playback is synchronous and instruction-bounded;
// no files, locks, boot, hashing, allocation or destruction on the normal path.
class NativeEngine {
public:
    explicit NativeEngine(std::shared_ptr<const NativeRoms>,const BatteryImage* memory=nullptr);
    void changeCardRoms(std::shared_ptr<const NativeRoms>& prepared) noexcept;
    void resetStopped() noexcept;
    void panic() noexcept {muted=true;auditionHeld=false;}
    MidiAction midi(const std::uint8_t*,std::size_t) noexcept;
    bool sysex(const std::uint8_t*,std::size_t) noexcept;
    std::uint64_t midiCableEnd() const noexcept {return machine->midiCableEnd();}
    std::uint64_t cycles() const noexcept {return machine->state().cycles;}
    bool firmwareWorkPending() const noexcept {return !muted && machine->firmwareWorkPending();}
    bool takeMidiOut(std::uint8_t& value) noexcept {return machine->takeMidiOut(value);}
    bool audition(bool) noexcept;
    // Optional outputs are linear, before master trim/soft saturation; not host buses.
    void render(float*,float*,std::size_t,double,float,float* const* dryOutputs=nullptr,bool* dryValid=nullptr) noexcept;
    const ProbeResult& audioState() const noexcept {return machine->state();} // Audio owner only.
    ProbeResult snapshot() const {return machine->snapshot();} // worker/tests only
    int fault() const noexcept {return static_cast<int>(error.load(std::memory_order_relaxed));}
    std::uint64_t panelRevision() const noexcept {return machine->panelRevision();}
    PanelFrame panelFrame() const noexcept {return machine->panelFrame();}
    std::uint64_t batteryRevision() const noexcept {return machine->batteryRevision();}
    BatteryImage batteryImage() const noexcept {return machine->batteryImage();}
    void panelInput(std::uint8_t down,std::uint8_t pulse) noexcept;
private:
    struct Sink:std::streambuf {int_type overflow(int_type c) override{return traits_type::not_eof(c);}};
    std::shared_ptr<const NativeRoms> roms;
    std::shared_ptr<const Bytes> firmware;
    Sink sink;
    std::ostream trace{&sink};
    std::unique_ptr<Machine> machine;
    std::optional<BatteryImage> savedMemory;
    std::array<std::uint64_t,6> panelUntil{};
    std::uint8_t panelDown=0;
    std::array<std::array<std::uint16_t,128>,16> held{};
    std::array<bool,16> sustain{};
    bool muted=false,auditionHeld=false;
    float gainNow=0.75f;
    std::atomic<AudioFault> error{AudioFault::None};
    MidiAction releaseChannel(unsigned channel) noexcept;
    void boot();
    void send(const std::uint8_t*,std::size_t) noexcept;
};
}
