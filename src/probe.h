#pragma once
#include "roms.h"
#include "panel_leds.h"
#include "boot_memory.h"
#include "pcm_init.h"
#include "lcd.h"
#include "analog_inputs.h"
#include "panel_inputs.h"
#include "pcm_rom_read.h"
#include "port1_control.h"
#include "output_control.h"
#include "card_sense.h"
#include "pcm_playback.h"
#include <ostream>
namespace u110 {
struct ProbeOptions {
    std::uint64_t cycles=72000000, instructions=5000000, traceLimit=1000;
    bool modelBootIo=true,modelBanks=true,floatingP24High=false;
    bool modelPcmInit=true;
    bool modelLcd=true;
    bool lcdCompletionIrq=true;
    bool modelAnalog=true;
    unsigned batteryMv=3000;
    bool modelPanel=true;
    bool modelWaveRead=true;
    bool modelPort1=true;
    bool muteSenseLow=false;
    bool modelOutputControl=true;
    bool modelMuteInput=true;
    bool modelCardSense=true;
    bool modelPlayback=false;
    unsigned playbackFrameRate=34000; // Historical profile; 32000 is an explicit tuning candidate.
    bool captureVoiceStarts=false;
    bool captureMidiOut=false; // Offline file diagnostics only; no host/device output.
    // Separate opt-in semantic trace; never changes default/golden output.
    std::uint64_t playbackTraceLimit=0;
    // Read-only instruction-entry register diagnostics; bounded independently.
    std::vector<std::uint16_t> registerTracePcs;
    std::vector<std::uint8_t> registerTraceWords;
    std::uint64_t registerTraceLimit=0;
    // Service-mode investigation only; retain observed BU3905 control 0/63/1.
    // No analog gate model, fabricated readback, or change to product defaults.
    bool diagnosticOutputGateWrites=false;
    bool diagnosticSpecialEnvelope=false;
    // Bits correspond to populated PCM card wave windows.
    std::uint8_t cardWaveBanks=0;
};
struct ProbeResult {
    std::array<std::uint64_t,2> specialAcks{},specialReadRequests{};
    std::string reason, operation, device;
    std::uint64_t cycles=0, instructions=0, traceEvents=0;
    std::uint16_t pc=0x2080, address=0;
    int value=-1;
    bool modelBootIo=false;
    PanelLeds leds;
    std::uint64_t deviceTraceEvents=0;
    std::uint64_t port1Writes=0;
    std::uint8_t port1Latch=0xff;
    bool modelBanks=false;
    BootMemory memory;
    std::uint64_t port2Reads=0,port2Writes=0;
    std::string cpuRegistersSha256;
    bool modelPcmInit=false;
    PcmInit pcm;
    bool modelLcd=false;
    Lcd lcd;
    bool modelAnalog=false;
    AnalogInputs analog;
    bool modelPanel=false;
    PanelInputs panel;
    bool modelWaveRead=false;
    PcmRomRead waveRead;
    bool modelPort1=false;
    std::uint64_t port1Reads=0;
    bool modelOutputControl=false;
    OutputControl outputControl;
    bool modelMuteInput=false;
    std::uint64_t muteBitReads=0;
    bool modelCardSense=false;
    CardSense cardSense;
    bool modelPlayback=false;
    PcmPlayback playback;
    std::uint64_t midiBytes=0,midiOverruns=0,midiDisabledDrops=0,midiTransmitted=0;
    std::uint16_t uartBaud=0;
    std::uint8_t uartControl=0;
};
// Bounded diagnostic wrapper around the persistent machine. Firmware is never patched.
ProbeResult probe(const Bytes& firmware, const ProbeOptions&, std::ostream&, const Bytes* rawWaves=nullptr);
void writeResult(std::ostream&, const ProbeResult&);
std::string jsonString(const std::string&);
}
