#pragma once
#include "probe.h"
#include <memory>
#include <limits>
#include <optional>
namespace u110 {
// Retains CPU, RAM, devices and a bounded UART cable queue across time slices.
// Caller owns immutable ROMs and log stream for the entire machine lifetime.
// Single owner only. Snapshot hashing/copying and logging are diagnostic work;
// this interface is not yet the host audio callback integration.
struct VoiceStart {std::array<std::uint8_t,16> parameters{};unsigned voice=0;};
// Diagnostic view of the imported LP model, not measured chip behaviour.
struct VoiceEnvelopeState {
    std::int32_t volume=0,target=0,increment=0;
    std::uint8_t rate=0,targetCode=0;
    bool enabled=false;
};
struct PanelFrame {Lcd lcd;PanelLeds leds;};
Bytes decodeWaveMap(const Bytes& rawWaves,std::uint8_t cardSlots=0,const Bytes* decodedInternal=nullptr);
using WaveBankPointers=std::array<const std::uint8_t*,4>;
struct CardWaveBank {
    std::shared_ptr<const Bytes> raw;
    Bytes decoded;
};
using CardWaveBanks=std::array<std::shared_ptr<const CardWaveBank>,4>;
struct BatteryImage {BootMemory::Chip backup{},external{};};
class Machine {
public:
    Machine(const Bytes&,const ProbeOptions&,std::ostream&,const Bytes* waves=nullptr,const BatteryImage* initialMemory=nullptr,const Bytes* decodedWaves=nullptr,const CardWaveBanks* cards=nullptr);
    ~Machine();
    Machine(const Machine&)=delete;
    Machine& operator=(const Machine&)=delete;
    bool advanceTo(std::uint64_t absoluteTicks,std::uint64_t absoluteInstructionLimit=std::numeric_limits<std::uint64_t>::max());
    bool takeVoiceStart(VoiceStart&);
    bool takeMidiOut(std::uint8_t&) noexcept;
    std::optional<VoiceEnvelopeState> voiceEnvelope(unsigned voice) const;
    void changeCardWaves(const Bytes& raw,const Bytes& decoded,std::uint8_t banks,std::uint8_t changedBanks,const CardWaveBanks* cards=nullptr) noexcept;
    bool setPanelMask(std::uint8_t mask) noexcept;
    PanelFrame panelFrame() const noexcept;
    std::uint64_t panelRevision() const noexcept;
    BatteryImage batteryImage() const noexcept;
    std::uint64_t batteryRevision() const noexcept;
    std::uint64_t midiCableEnd() const noexcept;
    bool firmwareWorkPending() const noexcept;
    bool render(float* left,float* right,std::size_t count,double sampleRate);
    // Optional six linear pre-master dry streams. dryValid is false for an
    // unestablished/effect profile; main L/R retain their historical behavior.
    bool renderBounded(float* left,float* right,std::size_t count,double sampleRate,unsigned instructionsPerSample,float* const* dryOutputs=nullptr,bool* dryValid=nullptr);
    bool enqueueMidi(std::uint64_t cableStart,const std::uint8_t*,std::size_t);
    const ProbeResult& state() const;
    ProbeResult snapshot() const;
private:
    bool renderLimited(float*,float*,std::size_t,double,std::uint64_t,float* const* dryOutputs=nullptr,bool* dryValid=nullptr);
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
