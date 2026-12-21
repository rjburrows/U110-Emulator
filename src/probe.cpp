#include "dry_output_routing.h"
#include "probe.h"
#include "machine.h"
#include "playback_limits.h"
#include "lp/lp.h"
#include <cmath>
#include "mcs96_cpu.h"
#include "cpu_opcodes.h"
#include "hash.h"
#include <array>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <numeric>

namespace u110 {
std::string jsonString(const std::string& value) {
    std::ostringstream out;
    out << '"';
    for (unsigned char c:value) {
        if (c=='"' || c=='\\') out << '\\' << char(c);
        else if (c<0x20 || c>=0x7f) out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << unsigned(c);
        else out << char(c);
    }
    out << '"';
    return out.str();
}
namespace { struct Stop {}; }
Bytes decodeWaveMap(const Bytes& rawWaves,std::uint8_t cardSlots,const Bytes* decodedInternal) {
    constexpr unsigned windowSize=0x80000;
    constexpr unsigned mapSize=8*windowSize;
    if(rawWaves.size()!=mapSize || (decodedInternal && decodedInternal->size()!=mapSize))
        throw std::runtime_error("Playback needs the complete wave map");

    Bytes decoded=decodedInternal?*decodedInternal:Bytes(mapSize,0xff);
    const auto decodeWindow=[&](unsigned start) {
        for(unsigned offset=0;offset<windowSize;++offset)
            decoded[start+offset]=PcmRomRead::logicalData(rawWaves[start+PcmRomRead::dumpOffset(offset)]);
    };
    for(unsigned bank=0;bank<4;++bank) {
        const unsigned start=bank*2*windowSize;
        if(!decodedInternal)decodeWindow(start);
        if(cardSlots&(1u<<bank))decodeWindow(start+windowSize);
    }
    return decoded;
}
struct Machine::Impl {
    Mcs96Cpu cpu;
    ProbeResult result;
    const Bytes& firmware;
    const Bytes* rawWaves;
    WaveBankPointers rawCardBanks{};
    ProbeOptions opt;
    std::ostream& trace;
    std::array<std::uint8_t,0x1f00> ram{};
    std::array<std::uint64_t,8192> midiDeliveryTicks{};
    std::array<std::uint8_t,8192> midiBytes{};
    std::size_t midiRead=0,midiWrite=0;
    std::array<std::uint8_t,32768> midiOut{};
    std::size_t midiOutRead=0,midiOutWrite=0;
    std::uint64_t cableEnd=0,instructionLimit=0;
    std::array<VoiceStart,64> starts{};
    struct DryRoute {
        std::array<std::uint8_t,8> routes{};
        std::uint8_t configuration=0;
        bool valid=false;
        bool operator==(const DryRoute& other) const noexcept {
            return configuration==other.configuration && routes==other.routes;
        }
    };
    struct DryFrame {
        DryOutputRouting::VoiceSamples voices{};
        DryRoute route;
        DryOutputRouting::VoiceMasks masks{};
        DryOutputRouting::Frame sums{};
        unsigned summed=0;
        bool mapped=false;

        float output(unsigned channel,DryRoute& previousRoute,DryOutputRouting::VoiceMasks& previousMasks) noexcept {
            if(!mapped) {
                if(!previousRoute.valid || !(route==previousRoute)) {
                    previousMasks=DryOutputRouting::mapVoices(route.configuration,route.routes);
                    previousRoute=route;
                }
                masks=previousMasks;
                mapped=true;
            }
            const unsigned bit=1u<<channel;
            if(!(summed&bit)) {
                sums[channel]=DryOutputRouting::sumOutput(voices,masks[channel]);
                summed|=bit;
            }
            return sums[channel];
        }
    };
    // Retain each frame's routing so a newly enabled tap can interpolate from
    // the real preceding frame, including across a firmware route change.
    std::array<DryFrame,2> dryFrames{};
    unsigned currentDryFrame=0;
    std::uint32_t missingCardVoices=0,silentCardVoices=0,interruptedCardVoices=0;
    std::uint8_t disconnectedCardBanks=0,replacingCardBanks=0;
    std::uint64_t cardReconnectTick=0;
    void updateCardPresence() noexcept {
        result.cardSense.presentSlots=0;
        for(unsigned slot=0;slot<4;++slot)
            if((opt.cardWaveBanks&~replacingCardBanks)&(1u<<CardSense::waveBankForSlot(slot)))
                result.cardSense.presentSlots|=1u<<slot;
    }
    void updateCardVoice(unsigned voice) noexcept {
        const auto mask=std::uint32_t{1}<<voice;
        const auto bank=result.pcm.parameters[voice][3];
        const unsigned window=1u<<((bank>>4)&3);
        missingCardVoices&=~mask;
        silentCardVoices&=~mask;
        if(!(bank&8))return;
        if((disconnectedCardBanks|replacingCardBanks)&window)silentCardVoices|=mask;
        else if(!(opt.cardWaveBanks&window))missingCardVoices|=mask;
    }
    void setCardWaveBanks(const CardWaveBanks* cards) noexcept {
        WaveBankPointers decoded{};
        rawCardBanks={};
        if(cards)for(unsigned bank=0;bank<cards->size();++bank) {
            if(const auto& card=(*cards)[bank]) {
                rawCardBanks[bank]=card->raw->data();
                decoded[bank]=card->decoded.data();
            }
        }
        playback->setCardWaveBanks(decoded);
    }
    void changeCardWaves(const Bytes& raw,const Bytes& decoded,std::uint8_t banks,std::uint8_t changed,const CardWaveBanks* cards) noexcept {
        const auto prior=opt.cardWaveBanks;
        rawWaves=&raw;
        playback->setWaveMap(decoded);
        setCardWaveBanks(cards);
        disconnectedCardBanks=(disconnectedCardBanks|prior)&~banks;
        replacingCardBanks=(replacingCardBanks|changed)&prior&banks;
        if(replacingCardBanks)cardReconnectTick=cpu.totalCycles()+2400000;
        opt.cardWaveBanks=banks;
        updateCardPresence();
        for(unsigned voice=0;voice<32;++voice) {
            const auto bank=result.pcm.parameters[voice][3];
            if((bank&8) && (changed&(1u<<((bank>>4)&3))) && playback->voiceEnabled(voice))
                interruptedCardVoices|=std::uint32_t{1}<<voice;
            updateCardVoice(voice);
        }
    }
    bool dryRoutingDirty=true;
    DryRoute dryRoute,mappedRoute;
    DryOutputRouting::VoiceMasks mappedMasks{};

    DryFrame& nextDryFrame() noexcept {
        if(dryRoutingDirty) {
            dryRoute={result.outputControl.routes,result.pcm.configuration[2],
                      DryOutputRouting::supported(result.pcm,result.outputControl)};
            dryRoutingDirty=false;
        }
        currentDryFrame^=1;
        auto& frame=dryFrames[currentDryFrame];
        frame.route=dryRoute;
        frame.mapped=false;
        frame.summed=0;
        return frame;
    }
    unsigned startsRead=0,startsWrite=0;
    Bytes decodedWaves;
    std::unique_ptr<lpLib::LP> playback;
    struct SpecialSegment {
        std::int32_t level=0;
        std::uint16_t word=0;
        bool active=false;
        bool pending=false;
    };
    std::array<SpecialSegment,2> specialSegments{};
    void assertPcmInterrupt() {
        if (!cpu.extint && (playback->interruptActive() || specialSegments[0].pending || specialSegments[1].pending)) {
            ++result.playback.interruptEdges;
            cpu.setExtIntLine(true);
        }
    }
    void advanceSpecialEnvelopes() {
        constexpr std::array<unsigned,2> masks{8,2};
        for (unsigned slot=0;slot<specialSegments.size();++slot) {
            auto& segment=specialSegments[slot];
            if (!(result.pcm.configuration[2]&masks[slot]) || !segment.active) continue;
            const auto rate=std::uint8_t(segment.word);
            const auto target=lpLib::LP::envelopeLevel(std::uint8_t(segment.word>>8));
            const auto step=lpLib::LP::envelopeIncrement(rate);
            segment.level+=std::clamp(target-segment.level,-step,step);
            if (segment.level==target) {
                segment.active=false;
                segment.pending=true;
            }
        }
        assertPcmInterrupt();
    }
    bool specialReadback=false;
    std::uint16_t specialReadbackWord=0;
    bool halted=false;
    double renderTicks=0;
    unsigned frameTicks=6000,frameDenominator=17;
    std::uint64_t nextPcmTick=UINT64_MAX;
    std::uint64_t playbackTraceEvents=0;
    std::uint64_t registerTraceEvents=0;
    void envelopeTrace(const char* kind,unsigned voice) {
        if(playbackTraceEvents>=opt.playbackTraceLimit) return;
        const auto s=playback->voiceState(voice);
        trace << "{\"type\":\"pcm_envelope\",\"event\":" << jsonString(kind)
              << ",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
              << ",\"frame\":" << result.playback.frames << ",\"voice\":" << voice
              << ",\"volume\":" << s.volume << ",\"rate\":" << unsigned(s.envelopeRate)
              << ",\"target_code\":" << unsigned(s.envelopeTarget)
              << ",\"target\":" << lpLib::LP::envelopeLevel(s.envelopeTarget)
              << ",\"increment\":" << lpLib::LP::envelopeIncrement(s.envelopeRate)
              << ",\"enabled\":" << (s.enabled?"true":"false") << "}\n";
        ++playbackTraceEvents;
    }
    [[noreturn]] void stop(std::string_view reason,std::string_view op,std::string_view device,std::uint16_t address,int value=-1) {
        result.reason=reason;result.operation=op;result.device=device;result.address=address;result.value=value;
        throw Stop{};
    }
    std::uint8_t peek(std::uint16_t a) const {
        if (result.modelBanks) {if (auto v=result.memory.read(a)) return *v;}
        else if (a>=0x2100 && a<=0x3fff) return ram[a-0x2100];
        return firmware[a];
    }
    Impl(const Bytes& f,const ProbeOptions& options,std::ostream& log,const Bytes* waves,const BatteryImage* initialMemory,const Bytes* decoded,const CardWaveBanks* cards)
        :firmware(f),rawWaves(waves),opt(options),trace(log),instructionLimit(opt.instructions) {
    if (firmware.size()!=0x10000) throw std::runtime_error("Firmware must be 64 KiB");
    result.reason.reserve(64);result.operation.reserve(32);result.device.reserve(64);
    if (!opt.cycles || !opt.instructions) throw std::runtime_error("Probe budgets must be positive");
    if(opt.playbackFrameRate!=32000 && opt.playbackFrameRate!=34000)
        throw std::runtime_error("Playback frame profile must be 32000 or 34000 Hz");
    const auto divisor=std::gcd(firmwareClockHz,opt.playbackFrameRate);
    frameTicks=firmwareClockHz/divisor;frameDenominator=opt.playbackFrameRate/divisor;
    result.playback.frameRate=opt.playbackFrameRate;
    if(opt.registerTracePcs.size()>32 || opt.registerTraceWords.size()>16 || opt.registerTraceLimit>5000)
        throw std::runtime_error("Register diagnostic capacity exceeded");
    for(const auto a:opt.registerTraceWords) if(a<0x18 || (a&1) || a>0xfe ||
        std::count(opt.registerTraceWords.begin(),opt.registerTraceWords.end(),a)!=1)
        throw std::runtime_error("Register diagnostics require aligned general-purpose words");
    result.modelBootIo=opt.modelBootIo;
    result.modelBanks=opt.modelBootIo && opt.modelBanks;
    result.modelPcmInit=result.modelBanks && opt.modelPcmInit;
    result.modelLcd=result.modelPcmInit && opt.modelLcd;
    result.modelAnalog=result.modelLcd && opt.modelAnalog;
    result.modelPanel=result.modelAnalog && opt.modelPanel;
    result.modelWaveRead=result.modelPanel && opt.modelWaveRead && rawWaves;
    result.modelPort1=result.modelPanel && opt.modelWaveRead && opt.modelPort1;
    result.modelOutputControl=result.modelPort1 && opt.modelOutputControl;
    result.modelMuteInput=result.modelOutputControl && opt.modelMuteInput;
    result.modelCardSense=result.modelMuteInput && opt.modelCardSense;
    result.modelPlayback=result.modelCardSense && opt.modelPlayback;
    if (opt.cardWaveBanks && (!result.modelPlayback || (opt.cardWaveBanks&0xf0)))
        throw std::runtime_error("PCM cards require native playback and a valid wave bank mask");
    updateCardPresence();
    if(initialMemory) {result.memory.backup=initialMemory->backup;result.memory.external=initialMemory->external;}
    if (opt.diagnosticSpecialEnvelope && (!result.modelPlayback || opt.playbackFrameRate!=32000))
        throw std::runtime_error("Special-envelope diagnostic requires 32 kHz native playback");
    if (result.modelPlayback) {
        nextPcmTick = (frameTicks + frameDenominator - 1) / frameDenominator;
        if (!rawWaves || rawWaves->size()!=0x400000) throw std::runtime_error("Playback needs the complete wave map");
        if(!decoded) {
            decodedWaves=decodeWaveMap(*rawWaves,opt.cardWaveBanks);
            decoded=&decodedWaves;
        }
        if(decoded->size()!=rawWaves->size())throw std::runtime_error("Invalid decoded wave map");
        playback=std::make_unique<lpLib::LP>(*decoded);
        setCardWaveBanks(cards);
        playback->setInterruptCallback([this](bool level) {
            if (opt.diagnosticSpecialEnvelope) {
                if (level) assertPcmInterrupt();
                return;
            }
            if (level) ++result.playback.interruptEdges;
            cpu.setExtIntLine(level);
        });
    }
    if (result.modelAnalog) result.analog=AnalogInputs(opt.batteryMv);
    cpu.busRead8=[&](std::uint16_t a)->std::uint8_t {
        // All device reads are below 0x2000. Keep bank switching and SRAM
        // selection in peek() for instruction fetches and normal data reads.
        if (a >= 0x2000)
            return peek(a);
        if (result.modelLcd && a==0x1100) {
            if (!result.lcd.configured) stop("unmodeled_device","read","lcd_unconfigured",a);
            const auto v=result.lcd.gateStatus(cpu.totalCycles());
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"lcd_status_read\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc << ",\"value\":" << unsigned(v) << "}\n";
                ++result.deviceTraceEvents;
            }
            return v;
        }
        if (result.modelPanel) {
            if (auto v=result.panel.read(a)) {
                if (result.deviceTraceEvents<opt.traceLimit) {
                    trace << "{\"type\":\"switch_read\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                          << ",\"address\":" << a << ",\"value\":" << unsigned(*v) << "}\n";
                    ++result.deviceTraceEvents;
                }
                return *v;
            }
        }
        if (result.modelWaveRead && a==0x1402) {
            // Native ROM Play (including warm startup) uses this table-reader
            // instruction to look for demo headers in the four sockets.
            const bool emptyCardHeaderProbe=result.modelCardSense &&
                                            (result.pc==0x7b51 || result.pc==0x7a71); // v2.03 / v2.00
            const auto status=result.waveRead.read(a,result.pcm,rawWaves,result.modelPlayback,emptyCardHeaderProbe,
                                                   opt.cardWaveBanks&~replacingCardBanks,disconnectedCardBanks|replacingCardBanks,&rawCardBanks);
            if (status!=PcmRomRead::Status::Accepted)
                stop("unmodeled_device","read",status==PcmRomRead::Status::CardWindow?"pcm_card_read":"pcm_rom_read_context",a);
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"pcm_rom_read\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                      << ",\"address\":" << a << ",\"wave_address\":" << result.waveRead.lastAddress;
                if ((result.waveRead.lastAddress&0x80000u) && result.waveRead.lastDumpAddress==0) trace << ",\"empty_card_header\":true";
                else trace << ",\"dump_address\":" << result.waveRead.lastDumpAddress;
                trace << "}\n";
                ++result.deviceTraceEvents;
            }
            return result.waveRead.lastValue;
        }
        if (result.modelPlayback && (a==0x1404 || a==0x1405)) {
            if (!result.playback.readbackKnown) stop("unmodeled_device","read","pcm_readback_unlatched",a);
            const auto value=specialReadback?std::uint8_t(specialReadbackWord>>(8*(a&1))):playback->read(std::uint8_t(2+(a&1)));
            ++result.playback.readbacks;
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"pcm_parameter_readback\",\"ticks\":" << cpu.totalCycles()
                      << ",\"pc\":" << result.pc << ",\"address\":" << a << ",\"value\":" << unsigned(value) << "}\n";
                ++result.deviceTraceEvents;
            }
            return value;
        }
        if (result.modelPlayback && a==0x1400) {
            if (opt.diagnosticSpecialEnvelope) {
                cpu.setExtIntLine(false);
                if (playback->interruptActive()) {
                    const auto voice=playback->read(0);
                    envelopeTrace("irq_ack",voice);
                    assertPcmInterrupt();
                    return voice;
                }
                for (unsigned slot=0;slot<specialSegments.size();++slot) {
                    if (!specialSegments[slot].pending) continue;
                    specialSegments[slot].pending=false;
                    ++result.specialAcks[slot];
                    assertPcmInterrupt();
                    return std::uint8_t(32+slot);
                }
            }
            if (!playback->interruptActive()) stop("unmodeled_device","read","pcm_irq_without_event",a);
            const auto voice=playback->read(0);
            envelopeTrace("irq_ack",voice);
            return voice;
        }
        if (result.modelPcmInit && PcmInit::window(a)) stop("unmodeled_device","read","pcm_register_read",a);
        if (a>=0x1000 && a<=0x1fff) stop("unmodeled_device","read","memory_mapped_io",a);
        return peek(a);
    };
    cpu.busWrite8=[&](std::uint16_t a,std::uint8_t value) {
        if (result.modelLcd && (a==0x1100 || a==0x1102)) {
            const auto accepted=a==0x1100?result.lcd.command(value,cpu.totalCycles()):result.lcd.data(value,cpu.totalCycles());
            if (accepted!=Lcd::Write::Accepted) stop("unmodeled_device","write",accepted==Lcd::Write::Busy?"lcd_busy_write":accepted==Lcd::Write::Unconfigured?"lcd_unconfigured":"lcd_unsupported_command",a,value);
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":" << jsonString(a==0x1100?"lcd_command":"lcd_data") << ",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                      << ",\"value\":" << unsigned(value) << ",\"address_counter\":" << unsigned(result.lcd.address) << ",\"busy_until\":" << result.lcd.busyUntil << "}\n";
                ++result.deviceTraceEvents;
            }
            return;
        }
        if (result.modelBanks) {if (result.memory.write(a,value)) return;}
        else if (a>=0x2100 && a<=0x3fff) {ram[a-0x2100]=value;return;}
        if (result.modelPcmInit && PcmInit::window(a)) {
            if (result.modelPlayback && a>=0x1420 && a<=0x143d && !(a&2)) {
                if ((a&1) ? value!=0 : value>=34) stop("unmodeled_device","write","pcm_readback_selector",a,value);
                if (!(a&1)) {
                    // Native special completion handlers request word 3 only.
                    // Preserve its direction/rate bit and target without the
                    // LP reference's five-bit selector truncation. No clock or
                    // completion event is synthesized by this readback latch.
                    if(value>=32) {
                        if(a!=0x142c || (result.pcm.parameterKnown[value]&0xc0)!=0xc0)
                            stop("unmodeled_device","write","pcm_readback_selector",a,value);
                        specialReadbackWord=result.pcm.parameters[value][6]|(unsigned(result.pcm.parameters[value][7])<<8);
                        specialReadback=true;
                        if (opt.diagnosticSpecialEnvelope) ++result.specialReadRequests[value-32];
                    } else {
                        playback->write(std::uint8_t(0x10+(a-0x1420)/2),value);
                        specialReadback=false;
                    }
                    result.playback.readbackKnown=true;++result.playback.readRequests;
                }
                if (result.deviceTraceEvents<opt.traceLimit) {
                    trace << "{\"type\":\"pcm_readback_request\",\"ticks\":" << cpu.totalCycles()
                          << ",\"pc\":" << result.pc << ",\"address\":" << a << ",\"value\":" << unsigned(value) << "}\n";
                    ++result.deviceTraceEvents;
                }
                return;
            }
            const bool enable=a==0x1422 || a==0x1423 || a==0x142a || a==0x142b;
            const unsigned group=(a>=0x142a?2:0)+(a&1);
            if (result.modelPlayback && enable) {
                for (unsigned bit=0;bit<8;++bit) if (value&(1u<<bit)) {
                    const auto v=group*8+bit;
                    if (result.pcm.parameterKnown[v]!=0xffff || (missingCardVoices&(std::uint32_t{1}<<v))) stop("unmodeled_device","write","pcm_playback_context",a,value);
                }
            }
            const auto accepted=result.pcm.write(a,value,result.modelPlayback);
            if(a==0x1432 || a==0x1436 || a==0x143a) dryRoutingDirty=true;
            if (accepted==PcmInit::Write::Accepted && result.modelPlayback) {
                if (enable) {
                    std::uint8_t changed=0;
                    if(opt.playbackTraceLimit) for(unsigned bit=0;bit<8;++bit)
                        if(bool(value&(1u<<bit))!=playback->voiceEnabled(group*8+bit)) changed|=std::uint8_t(1u<<bit);
                    for (unsigned bit=0;bit<8;++bit) if ((value&(1u<<bit)) && !playback->voiceEnabled(group*8+bit)) {
                        interruptedCardVoices&=~(std::uint32_t{1}<<(group*8+bit));
                        ++result.playback.starts;
                        if (opt.captureVoiceStarts) {
                            if (startsWrite-startsRead==starts.size()) stop("diagnostic_capacity","capture","voice_start_queue",a);
                            starts[startsWrite++%starts.size()]={result.pcm.parameters[group*8+bit],group*8+bit};
                        }
                    }
                    playback->write(std::uint8_t(0x11+group*2),value);
                    const unsigned shift=group*8;
                    auto& enabled=result.playback.enabledMask;
                    enabled=(enabled&~(std::uint32_t{0xff}<<shift))|(std::uint32_t{value}<<shift);
                    for(unsigned bit=0;bit<8;++bit) if(changed&(1u<<bit)) envelopeTrace("enable",group*8+bit);
                } else if (a<=0x141d && result.pcm.selector<32) {
                    const unsigned voice=result.pcm.selector,index=((a-0x1400)/4)*2;
                    playback->write(0x1f,voice);
                    // The native caller writes every parameter twice. Commit the
                    // retained little-endian pair; special 32/33 stay separate.
                    playback->write(std::uint8_t(index+1),result.pcm.parameters[voice][index+1]);
                    playback->write(std::uint8_t(index),result.pcm.parameters[voice][index]);
                    // A bank write can also change an already playing voice.
                    if(index==2) {
                        if(!(result.pcm.parameters[voice][3]&8))interruptedCardVoices&=~(std::uint32_t{1}<<voice);
                        updateCardVoice(voice);
                    }
                    if(a==0x140d && playback->voiceEnabled(voice)) envelopeTrace("segment",voice);
                } else if (opt.diagnosticSpecialEnvelope && a==0x140d && result.pcm.selector>=32 &&
                           (result.pcm.parameterKnown[result.pcm.selector]&0xc0)==0xc0) {
                    auto& segment=specialSegments[result.pcm.selector-32];
                    const auto rate=result.pcm.parameters[result.pcm.selector][6];
                    segment.word=rate|(unsigned(value)<<8);
                    segment.active=rate!=0 && rate!=0xff;
                    if (rate==0xff) segment.level=lpLib::LP::envelopeLevel(value);
                }
            }
            if (accepted!=PcmInit::Write::Accepted) {
                const auto device=accepted==PcmInit::Write::VoiceActivation?"pcm_voice_activation":
                                  accepted==PcmInit::Write::NeedsSelector?"pcm_missing_selector":
                                  accepted==PcmInit::Write::InvalidSelector?"pcm_selector_value":"pcm_unmapped_register";
                stop("unmodeled_device","write",device,a,value);
            }
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"pcm_init_write\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                      << ",\"address\":" << a << ",\"value\":" << unsigned(value) << ",\"kind\":" << jsonString(PcmInit::kind(a))
                      << ",\"selector\":";
                if (result.pcm.selectorKnown) trace << unsigned(result.pcm.selector);else trace << "null";
                trace << "}\n";++result.deviceTraceEvents;
            }
            return;
        }
        if (opt.modelBootIo && result.leds.write(a,value)) {
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"led_write\",\"ticks\":" << cpu.totalCycles()
                      << ",\"pc\":" << result.pc << ",\"address\":" << a << ",\"value\":" << unsigned(value)
                      << ",\"latch\":" << unsigned(result.leds.latch)
                      << ",\"part_on\":" << (result.leds.partOn()?"true":"false")
                      << ",\"edit_on\":" << (result.leds.editOn()?"true":"false") << "}\n";
                ++result.deviceTraceEvents;
            }
            return;
        }
        if (result.modelOutputControl && OutputControl::window(a)) {
            const auto accepted=result.outputControl.write(a,value,opt.diagnosticOutputGateWrites);
            dryRoutingDirty=true;
            if (accepted!=OutputControl::Write::Accepted)
                stop("unmodeled_device","write",accepted==OutputControl::Write::UnsupportedControl?"output_control_command":"output_control_register",a,value);
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"output_control_write\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                      << ",\"address\":" << a << ",\"register\":" << (a&15) << ",\"bus_value\":" << unsigned(value)
                      << ",\"latched_value\":" << unsigned(value&0x3f) << "}\n";
                ++result.deviceTraceEvents;
            }
            return;
        }
        if (a>=0x1000 && a<=0x1fff) stop("unmodeled_device","write","memory_mapped_io",a,value);
        stop("write_to_rom","write","program_rom",a,value);
    };
    if(result.modelPlayback)cpu.busWrite16=[&](std::uint16_t a,std::uint16_t value){
        // IC5 LED data uses AD0/AD1 only. A single native external word write
        // cannot clock its upper data lane as a second low-byte transaction.
        cpu.busWrite8(a,std::uint8_t(value));
        // The voice selector consumes the low lane, too. Service DAC MSB
        // loads only byte 0x54 then stores word 0x54 at 0xcded; byte 0x55
        // still contains unrelated scratch data. Do not decode it as a flag.
        if((a<0x1200 || a>0x12ff) && a!=0x143e)
            cpu.busWrite8(std::uint16_t(a+1),std::uint8_t(value>>8));
    };
    cpu.reset(); // imported reset writes initial P1/P2 output latches; no board model is installed
    cpu.inP0Cb=[&]()->std::uint8_t{stop("unmodeled_device","read","port0",0x0e);return 0;};
    cpu.inP1Cb=[&]()->std::uint8_t {
        if (!result.modelPort1) stop("unmodeled_device","read","port1",0x0f);
        const auto opcode=peek(result.pc),immediate=peek(std::uint16_t(result.pc+1));
        if (result.modelMuteInput && (opcode==0x34 || opcode==0x3c) && immediate==0x0f) {
            // JBC/JBS bit 4 only: R14 pulls toward +5 V; Q5's PNP input
            // biases toward its positive emitter rail, not toward ground.
            // The imported quasi-bidirectional port applies its low-driving latch.
            ++result.port1Reads;++result.muteBitReads;
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"all_mute_bit_read\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                      << ",\"bit\":4,\"high\":" << ((cpu.port1&16)?"true":"false") << "}\n";
                ++result.deviceTraceEvents;
            }
            return 0xff; // only bit 4 is consumed; no general Port 1 readback
        }
        if (peek(std::uint16_t(result.pc+2))!=0x0f || !port1RmwIndependent(opcode,immediate,cpu.port1)) {
            if (!result.modelCardSense) stop("unmodeled_device","read","port1_unresolved_input",0x0f);
            const auto levels=result.cardSense.externalLevels();
            if ((~cpu.port1)&levels&15) stop("unmodeled_device","read","card_sense_output_contention",0x0f);
            result.cardSense.read();++result.port1Reads;
            if (result.deviceTraceEvents<opt.traceLimit) {
                trace << "{\"type\":\"card_sense_read\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                      << ",\"present_slots\":" << unsigned(result.cardSense.presentSlots) << ",\"sense_pins\":" << unsigned(levels&15) << "}\n";
                ++result.deviceTraceEvents;
            }
            return levels;
        }
        ++result.port1Reads;
        if (result.deviceTraceEvents<opt.traceLimit) {
            trace << "{\"type\":\"port1_read\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                  << ",\"uncertain_mask\":16,\"rmw_independent\":true}\n";
            ++result.deviceTraceEvents;
        }
        // Imported core applies the live output latch to these external levels.
        // No PCM-ready/status input or ALL MUTE voltage is invented.
        return opt.muteSenseLow?0xef:0xff;
    };
    cpu.inP2Cb=[&]()->std::uint8_t{
        if (!result.modelBanks) stop("unmodeled_device","read","port2",0x10);
        // P2.1 RXD is high with no incoming MIDI; P2.3/T2CLK is grounded.
        // P2.6/.7 use their weak pull-ups and output latches. The imported CPU
        // supplies EXTINT and output-only read semantics. P2.4 is unconnected.
        const auto low=std::uint8_t((0xc2|0x25)&(cpu.port2|(cpu.extint?0x1e:0x1a)));
        const auto high=std::uint8_t(low|0x10);
        const auto opcode=peek(result.pc),immediate=peek(std::uint16_t(result.pc+1));
        if (peek(std::uint16_t(result.pc+2))!=0x10 || !port2RmwIndependent(opcode,immediate,low,high))
            stop("unmodeled_device","read","port2_unresolved_input",0x10);
        ++result.port2Reads;
        if (result.deviceTraceEvents<opt.traceLimit) {
            trace << "{\"type\":\"port2_read\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                  << ",\"floating_mask\":16,\"rmw_independent\":true}\n";
            ++result.deviceTraceEvents;
        }
        return opt.floatingP24High?0xd2:0xc2;
    };
    cpu.outP1Cb=[&](std::uint8_t v){
        if (!opt.modelBootIo) stop("unmodeled_device","write","port1",0x0f,v);
        // PDF p.13: P1.0..3 sense cards through HC04 inverters (not PCM).
        // P1.4 is ALL MUTE, P1.5..7 unconnected. Preserve the whole latch.
        // Historical trace names remain for byte-identical older captures.
        result.port1Latch=v;++result.port1Writes;
        if (result.deviceTraceEvents<opt.traceLimit) {
            trace << "{\"type\":\"pcm_control_write\",\"ticks\":" << cpu.totalCycles()
                  << ",\"pc\":" << result.pc << ",\"value\":" << unsigned(v)
                  << ",\"connected_bits\":" << unsigned(v&15) << "}\n";
            ++result.deviceTraceEvents;
        }
    };
    cpu.outP2Cb=[&](std::uint8_t v){
        if (!result.modelBanks) stop("unmodeled_device","write","port2",0x10,v);
        result.memory.setPort2(v);++result.port2Writes;
        if (result.deviceTraceEvents<opt.traceLimit) {
            trace << "{\"type\":\"port2_write\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                  << ",\"value\":" << unsigned(v) << ",\"program_bank\":" << (result.memory.programBank()?"true":"false") << "}\n";
            ++result.deviceTraceEvents;
        }
    };
    cpu.analogInputCb=[&](unsigned channel)->std::uint16_t {
        if (!result.modelAnalog || channel>7) stop("unmodeled_device","convert","adc",static_cast<std::uint16_t>(channel));
        const auto sample=result.analog.sample(channel);
        if (result.deviceTraceEvents<opt.traceLimit) {
            trace << "{\"type\":\"adc_sample\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << result.pc
                  << ",\"channel\":" << channel << ",\"input_mv\":" << (channel?0:result.analog.batteryMv)
                  << ",\"reference_mv\":5000,\"sample\":" << sample << "}\n";
            ++result.deviceTraceEvents;
        }
        return sample;
    };
    cpu.serialTxCb=[&](std::uint8_t v){
        if(!result.modelPlayback)stop("unmodeled_device","transmit","uart",7,v);
        if((cpu.sp_con&3)!=1 || cpu.baud_reg!=0x8005)stop("unmodeled_device","transmit","uart_transmitter_profile",7,v);
        // MIDI OUT is physically disconnected. Observe the existing CPU timer's
        // completion without buffering or exporting bytes, or changing TI/IRQs.
        ++result.midiTransmitted;
        if(opt.captureMidiOut) {
            if(midiOutWrite-midiOutRead==midiOut.size())stop("capture_overflow","transmit","midi_out_capture",7);
            midiOut[midiOutWrite++%midiOut.size()]=v;
        }
    };
    if (opt.registerTraceLimit || opt.traceLimit)
        cpu.onFetch = [this](std::uint16_t pc) {
            checkFetch(pc);
            traceFetch(pc);
        };
    else
        cpu.onFetch = [this](std::uint16_t pc) { checkFetch(pc); };
    trace << "{\"type\":\"reset\",\"pc\":8320,\"clock_hz\":12000000,\"ram_initialization\":"
          << jsonString(initialMemory ? "supplied_battery_image" : "zero_diagnostic_only") << ",\"scope\":"
          << jsonString(result.modelCardSense       ? "stage1_card_sense_probe"
                        : result.modelMuteInput     ? "stage1_mute_input_probe"
                        : result.modelOutputControl ? "stage1_output_control_probe"
                        : result.modelPort1         ? "stage1_port1_probe"
                        : result.modelWaveRead      ? "stage1_wave_read_probe"
                        : result.modelPanel         ? "stage1_panel_probe"
                        : result.modelAnalog        ? "stage1_analog_probe"
                        : result.modelLcd           ? "stage1_lcd_probe"
                        : result.modelPcmInit       ? "stage1_pcm_init_probe"
                        : result.modelBanks         ? "stage1_banked_ram_probe"
                        : opt.modelBootIo           ? "stage1_bus_probe"
                                                    : "strict_stage0_probe")
          << "}\n";
    }
    void checkFetch(std::uint16_t pc) {
        result.pc = pc;
        const auto first = peek(pc);
        const unsigned opcode = first == 0xfe ? 0x100 + peek(std::uint16_t(pc + 1)) : first;
        // The inherited core has no default switch arm. An unsupported dispatch can
        // otherwise loop forever without advancing its cycle counter.
        if (!supportedOpcodes[opcode])
            stop("unsupported_opcode", "decode", "cpu", pc, int(opcode));
        if (result.instructions >= instructionLimit)
            stop("instruction_budget", "fetch", "cpu", pc);
        ++result.instructions;
    }
    void traceFetch(std::uint16_t pc) {
        if (registerTraceEvents < opt.registerTraceLimit &&
            std::find(opt.registerTracePcs.begin(), opt.registerTracePcs.end(), pc) !=
                opt.registerTracePcs.end()) {
            trace << "{\"type\":\"cpu_registers\",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << pc
                  << ",\"words\":{";
            bool first = true;
            for (const auto a : opt.registerTraceWords) {
                if (!first)
                    trace << ',';
                first = false;
                trace << '"' << unsigned(a)
                      << "\":" << (unsigned(cpu.regFile[a]) | (unsigned(cpu.regFile[a + 1]) << 8));
            }
            trace << "}}\n";
            ++registerTraceEvents;
        }
        if (result.traceEvents < opt.traceLimit) {
            trace << "{\"type\":\"instruction\",\"index\":" << result.instructions
                  << ",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << pc << "}\n";
            ++result.traceEvents;
        }
    }
    void advancePcm() {
        // Preserve historical 34kHz (6000/17 ticks); the explicit 32kHz
        // tuning candidate uses 375 ticks. Physical divider unverified.
        while (cpu.totalCycles() >= nextPcmTick) {
            if (cardReconnectTick && cardReconnectTick <= cpu.totalCycles()) {
                cardReconnectTick = 0;
                replacingCardBanks = 0;
                updateCardPresence();
                for (unsigned voice = 0; voice < 32; ++voice)
                    updateCardVoice(voice);
            }
            const auto enabled = result.playback.enabledMask;
            if (missingCardVoices & enabled)
                stop("unmodeled_device", "render", "pcm_card_playback", 0x1404);
            auto& voices = nextDryFrame().voices;
            playback->renderSample(voices);
            for (auto silent = (silentCardVoices | interruptedCardVoices) & enabled; silent;
                 silent &= silent - 1)
                voices[firstVoice(silent)] = 0;
            if (opt.diagnosticSpecialEnvelope)
                advanceSpecialEnvelopes();
            std::int64_t sum = 0;
            for (const auto value : voices)
                sum += value;
            auto& pcm = result.playback;
            pcm.previousOutput = pcm.currentOutput;
            pcm.currentOutput = float(sum) / 65536.f;
            ++pcm.frames;
            // Round the absolute deadline, never each interval (34 kHz is fractional).
            nextPcmTick = ((pcm.frames+1)*frameTicks + frameDenominator-1)/frameDenominator;
        }
    }
    void deliverMidi() {
        while (midiRead != midiWrite && midiDeliveryTicks[midiRead % midiBytes.size()] <= cpu.totalCycles()) {
            const auto index = midiRead++ % midiBytes.size();
            const auto byte = midiBytes[index];
            // Completed MIDI cable bytes; the imported SBUF primitive has
            // no framing/config gate of its own. Do not receive while RX is
            // disabled or invent behavior for another baud/mode profile.
            if (!(cpu.sp_con & 8)) {
                ++result.midiDisabledDrops;
                continue;
            }
            if ((cpu.sp_con & 3) != 1 || cpu.baud_reg != 0x8005)
                stop("unmodeled_device", "receive", "uart_receiver_profile", 7, byte);
            cpu.serialWrite(byte);
            ++result.midiBytes;
            if (result.deviceTraceEvents < opt.traceLimit) {
                trace << "{\"type\":\"midi_rx\",\"scheduled_ticks\":" << midiDeliveryTicks[index]
                      << ",\"ticks\":" << cpu.totalCycles() << ",\"value\":" << unsigned(byte) << "}\n";
                ++result.deviceTraceEvents;
            }
        }
    }
    void advanceLcd() {
        if (result.modelLcd) {
            if (!opt.lcdCompletionIrq)
                result.lcd.advanceTime(cpu.totalCycles());
            if (opt.lcdCompletionIrq && result.lcd.takeReadyEdge(cpu.totalCycles())) {
                cpu.keyboardInterrupt();
                if (result.deviceTraceEvents < opt.traceLimit) {
                    trace << "{\"type\":\"lcd_ready_irq\",\"scheduled_ticks\":" << result.lcd.lastCompletion
                          << ",\"ticks\":" << cpu.totalCycles() << ",\"pc\":" << cpu.pc() << "}\n";
                    ++result.deviceTraceEvents;
                }
            }
        }
    }
    // A stop records its own diagnostic fields. Successful slices retain the
    // same cycle-budget reason until the machine halts.
    bool advance(std::uint64_t deadline, std::uint64_t instructions) {
        if (halted)
            return false;
        instructionLimit = instructions;
        try {
            while (cpu.totalCycles() < deadline) {
                if (cpu.totalCycles() >= nextPcmTick)
                    advancePcm();
                if (midiRead != midiWrite)
                    deliverMidi();
                if (result.modelLcd && (result.lcd.operationPending || result.lcd.pendingEdges))
                    advanceLcd();
                const auto before = cpu.totalCycles();
                cpu.run(1);
                if (cpu.totalCycles() == before)
                    stop("cpu_no_progress", "execute", "cpu", cpu.pc());
            }
            if (result.reason.empty())
                result.reason = "cycle_budget";
        } catch (const Stop&) {
            halted = true;
        }
        result.cycles = cpu.totalCycles();
        result.midiOverruns = cpu.serialOverrunCount();
        result.uartBaud = cpu.baud_reg;
        result.uartControl = cpu.sp_con;
        if (result.modelLcd)
            result.lcd.advanceTime(result.cycles);
        return !halted;
    }
};
Machine::Machine(const Bytes& firmware,const ProbeOptions& opt,std::ostream& trace,const Bytes* waves,const BatteryImage* memory,const Bytes* decoded,const CardWaveBanks* cards)
    :impl(std::make_unique<Impl>(firmware,opt,trace,waves,memory,decoded,cards)) {}
Machine::~Machine()=default;
bool Machine::advanceTo(std::uint64_t deadline,std::uint64_t instructions) {impl->renderTicks=0;return impl->advance(deadline,instructions);}
const ProbeResult& Machine::state() const {return impl->result;}
ProbeResult Machine::snapshot() const {
    auto result=impl->result;
    if (result.modelBanks) result.cpuRegistersSha256=sha256(Bytes(impl->cpu.regFile+0x18,impl->cpu.regFile+0x100));
    if (impl->playback) for (unsigned v=0;v<32;++v) {
        const auto voice=impl->playback->voiceState(v);
        result.playback.volumes[v]=voice.volume;
    }
    return result;
}
bool Machine::takeVoiceStart(VoiceStart& start) {
    if (impl->startsRead==impl->startsWrite) return false;
    start=impl->starts[impl->startsRead++%impl->starts.size()];return true;
}
std::optional<VoiceEnvelopeState> Machine::voiceEnvelope(unsigned voice) const {
    if(!impl->playback || voice>=32) return {};
    const auto s=impl->playback->voiceState(voice);
    return VoiceEnvelopeState{s.volume,lpLib::LP::envelopeLevel(s.envelopeTarget),
        lpLib::LP::envelopeIncrement(s.envelopeRate),s.envelopeRate,s.envelopeTarget,s.enabled};
}
bool Machine::takeMidiOut(std::uint8_t& value) noexcept {
    if(impl->midiOutRead==impl->midiOutWrite)return false;
    value=impl->midiOut[impl->midiOutRead++%impl->midiOut.size()];return true;
}
void Machine::changeCardWaves(const Bytes& raw,const Bytes& decoded,std::uint8_t banks,std::uint8_t changedBanks,const CardWaveBanks* cards) noexcept {
    impl->changeCardWaves(raw,decoded,banks,changedBanks,cards);
}
bool Machine::setPanelMask(std::uint8_t mask) noexcept {
    if(mask>63 || !impl->result.modelPanel) return false;
    impl->result.panel.pressed=mask;return true;
}
PanelFrame Machine::panelFrame() const noexcept {return {impl->result.lcd,impl->result.leds};}
std::uint64_t Machine::panelRevision() const noexcept {
    const auto& result=impl->result;
    return (result.lcd.displayRevision<<9)|(std::uint64_t(result.leds.initialized)<<8)|result.leds.latch;
}
std::uint64_t Machine::midiCableEnd() const noexcept {return impl->cableEnd;}
bool Machine::firmwareWorkPending() const noexcept {
    return impl->midiRead!=impl->midiWrite || impl->result.playback.enabledMask!=0;
}
std::uint64_t Machine::batteryRevision() const noexcept {return impl->result.memory.revision;}
BatteryImage Machine::batteryImage() const noexcept {return {impl->result.memory.backup,impl->result.memory.external};}
bool Machine::render(float* left,float* right,std::size_t count,double sampleRate) {
    return renderLimited(left,right,count,sampleRate,UINT64_MAX);
}
bool Machine::renderBounded(float* left,float* right,std::size_t count,double sampleRate,unsigned limit,float* const* dryOutputs,bool* dryValid) {
    if(!limit || limit>maxInstructionsPerSample){if(dryValid)*dryValid=false;return false;}
    return renderLimited(left,right,count,sampleRate,limit,dryOutputs,dryValid);
}
bool Machine::renderLimited(float* left,float* right,std::size_t count,double sampleRate,std::uint64_t limit,float* const* dryOutputs,bool* dryValid) {
    if(dryValid)*dryValid=true;
    if (!left || !right || !std::isfinite(sampleRate) || sampleRate < 8000 || sampleRate > 384000 ||
        !impl->result.modelPlayback) {
        if (dryValid)
            *dryValid = false;
        return false;
    }
    if (!impl->renderTicks)
        impl->renderTicks = double(impl->result.cycles);
    const double ticksPerSample = double(firmwareClockHz) / sampleRate;
    bool running = !impl->halted;
    // Upsampling can reuse the same two native frames for several host samples.
    std::uint64_t cachedFrame = UINT64_MAX;
    DryOutputRouting::Frame from{}, delta{};
    for (std::size_t i = 0; i < count; ++i) {
        impl->renderTicks += ticksPerSample;
        if (running)
            running = impl->advance(std::uint64_t(std::ceil(impl->renderTicks)),
                                    limit == UINT64_MAX ? UINT64_MAX : impl->result.instructions + limit);
        const auto& pcm = impl->result.playback;
        const double nativePosition =
            impl->renderTicks * double(impl->frameDenominator) / double(impl->frameTicks);
        const float fraction = float(std::clamp(nativePosition - double(pcm.frames), 0.0, 1.0));
        const float value =
            running ? pcm.previousOutput + (pcm.currentOutput - pcm.previousOutput) * fraction : 0.f;
        left[i] = value;
        if (right != left)
            right[i] = value;
        if (!dryOutputs && !dryValid)
            continue;
        auto& current = impl->dryFrames[impl->currentDryFrame];
        auto& previous = impl->dryFrames[impl->currentDryFrame ^ 1];
        const bool valid = running && previous.route.valid && current.route.valid;
        if (dryValid && !valid)
            *dryValid = false;
        if (!dryOutputs)
            continue;
        const bool refresh = valid && cachedFrame != pcm.frames;
        for (unsigned channel = 0; channel < 6; ++channel) {
            if (!dryOutputs[channel])
                continue;
            if (refresh) {
                from[channel] = previous.output(channel, impl->mappedRoute, impl->mappedMasks);
                delta[channel] =
                    current.output(channel, impl->mappedRoute, impl->mappedMasks) - from[channel];
            }
            dryOutputs[channel][i] = valid ? from[channel] + delta[channel] * fraction : 0.f;
        }
        if (refresh)
            cachedFrame = pcm.frames;
    }
    return running;
}
bool Machine::enqueueMidi(std::uint64_t cableStart,const std::uint8_t* bytes,std::size_t count) {
    if (impl->halted || cableStart<impl->cpu.totalCycles() || count>impl->midiBytes.size()-(impl->midiWrite-impl->midiRead) || (!bytes && count)) return false;
    auto end=std::max(cableStart,impl->cableEnd);
    if (count>(UINT64_MAX-end)/midiByteClockCycles) return false;
    for (std::size_t i=0;i<count;++i) {
        end+=midiByteClockCycles;
        const auto index=impl->midiWrite++%impl->midiBytes.size();
        impl->midiDeliveryTicks[index]=end;
        impl->midiBytes[index]=bytes[i];
    }
    if (count) impl->cableEnd=end;
    return true;
}
ProbeResult probe(const Bytes& firmware,const ProbeOptions& opt,std::ostream& trace,const Bytes* rawWaves) {
    Machine machine(firmware,opt,trace,rawWaves);
    machine.advanceTo(opt.cycles,opt.instructions);
    auto result=machine.snapshot();
    writeResult(trace,result);
    if (!trace) throw std::runtime_error("Trace output failed");
    return result;
}
void writeResult(std::ostream& out,const ProbeResult& r) {
    out << "{\"type\":\"stop\",\"reason\":" << jsonString(r.reason)
        << ",\"operation\":" << jsonString(r.operation) << ",\"device\":" << jsonString(r.device)
        << ",\"pc\":" << r.pc << ",\"address\":" << r.address << ",\"value\":" << r.value
        << ",\"ticks\":" << r.cycles << ",\"instructions_started\":" << r.instructions
        << ",\"instruction_trace_events\":" << r.traceEvents
        << ",\"trace_truncated\":" << (r.instructions>r.traceEvents?"true":"false");
    if (r.modelBootIo) {
        out << ",\"panel_leds\":{\"initialized\":" << (r.leds.initialized?"true":"false")
            << ",\"writes\":" << r.leds.writes << ",\"latch\":" << unsigned(r.leds.latch)
            << ",\"part_on\":";
        out << (r.leds.initialized?(r.leds.partOn()?"true":"false"):"null")
            << ",\"edit_on\":" << (r.leds.initialized?(r.leds.editOn()?"true":"false"):"null") << '}'
            << ",\"device_trace_events\":" << r.deviceTraceEvents
            << ",\"device_trace_truncated\":" << (r.leds.writes+r.port1Writes+r.port2Reads+r.port2Writes+r.pcm.writes+r.lcd.commands+r.lcd.dataWrites+r.lcd.statusReads+r.lcd.interrupts+r.analog.samples+r.panel.reads+r.waveRead.reads+r.port1Reads+r.outputControl.writes+r.playback.readRequests+r.playback.readbacks+r.midiBytes>r.deviceTraceEvents?"true":"false")
            << ",\"pcm_control\":{\"writes\":" << r.port1Writes << ",\"port1_latch\":" << unsigned(r.port1Latch)
            << ",\"connected_bits\":" << unsigned(r.port1Latch&15) << '}';
    }
    if (r.modelBanks) {
        out << ",\"banked_ram\":{\"program_bank\":" << (r.memory.programBank()?"true":"false")
            << ",\"port2_reads\":" << r.port2Reads << ",\"port2_writes\":" << r.port2Writes
            << ",\"port2_latch\":" << unsigned(r.memory.port2)
            << ",\"backup_writes\":" << r.memory.backupWrites << ",\"external_writes\":" << r.memory.externalWrites
            << ",\"backup_sha256\":" << jsonString(sha256(Bytes(r.memory.backup.begin(),r.memory.backup.end())))
            << ",\"external_sha256\":" << jsonString(sha256(Bytes(r.memory.external.begin(),r.memory.external.end()))) << '}'
            << ",\"cpu_registers_sha256\":" << jsonString(r.cpuRegistersSha256);
    }
    if (r.modelPcmInit) {
        out << ",\"pcm_initialization\":{\"writes\":" << r.pcm.writes
            << ",\"selector_writes\":" << r.pcm.selectorWrites << ",\"parameter_writes\":" << r.pcm.parameterWrites
            << ",\"configuration_writes\":" << r.pcm.configurationWrites << ",\"enable_writes\":" << r.pcm.enableWrites
            << ",\"selectors_seen\":" << r.pcm.selectorsSeen() << ",\"initialized_selectors\":" << r.pcm.initializedSelectors()
            << ",\"selector\":";
        if (r.pcm.selectorKnown) out << unsigned(r.pcm.selector);else out << "null";
        out << ",\"configuration_known_mask\":" << unsigned(r.pcm.configurationKnown)
            << ",\"configuration\":[" << unsigned(r.pcm.configuration[0]) << ',' << unsigned(r.pcm.configuration[1]) << ',' << unsigned(r.pcm.configuration[2]) << ']'
            << ",\"voice_enable_known_mask\":" << unsigned(r.pcm.enableKnown)
            << ",\"state_sha256\":" << jsonString(sha256(r.pcm.stateBytes())) << '}';
    }
    if (r.modelLcd) {
        out << ",\"lcd\":{\"configured\":" << (r.lcd.configured?"true":"false")
            << ",\"display_state_known\":" << (r.lcd.displayKnown?"true":"false") << ",\"display_enabled\":" << (r.lcd.displayEnabled?"true":"false")
            << ",\"rows\":[" << jsonString(r.lcd.row(0)) << ',' << jsonString(r.lcd.row(1)) << ']'
            << ",\"commands\":" << r.lcd.commands << ",\"data_writes\":" << r.lcd.dataWrites << ",\"status_reads\":" << r.lcd.statusReads
            << ",\"address_counter\":" << unsigned(r.lcd.address) << ",\"busy_until\":" << r.lcd.busyUntil
            << ",\"completed_operations\":" << r.lcd.completedOperations << ",\"ready_interrupts\":" << r.lcd.interrupts
            << ",\"pending_completion_edges\":" << r.lcd.pendingEdges
            << ",\"known_glyph_rows\":" << r.lcd.knownGlyphRows() << ",\"state_sha256\":" << jsonString(sha256(r.lcd.stateBytes())) << ",\"cgram_rows\":[";
        for (unsigned i=0;i<64;++i) {
            if (i) out << ',';
            if (r.lcd.cgramKnown[i]) out << unsigned(r.lcd.cgram[i]);else out << "null";
        }
        out << "]}";
    }
    if (r.modelAnalog) {
        out << ",\"analog_inputs\":{\"battery_mv\":" << r.analog.batteryMv << ",\"reference_mv\":5000,\"samples\":" << r.analog.samples << ",\"last_channel\":";
        if (r.analog.samples) out << r.analog.lastChannel;else out << "null";
        out << ",\"last_sample\":";
        if (r.analog.samples) out << r.analog.lastSample;else out << "null";
        out << '}';
    }
    if (r.modelPanel) out << ",\"panel_inputs\":{\"reads\":" << r.panel.reads << ",\"pressed_mask\":" << unsigned(r.panel.pressed) << '}';
    if (r.modelWaveRead) out << ",\"pcm_rom_transfer\":{\"reads\":" << r.waveRead.reads
        << ",\"last_wave_address\":" << r.waveRead.lastAddress << ",\"last_dump_address\":" << r.waveRead.lastDumpAddress
        << ",\"data_fnv1a64\":" << jsonString(std::to_string(r.waveRead.dataFingerprint)) << '}';
    if (r.modelPort1) out << ",\"port1_input\":{\"reads\":" << r.port1Reads
        << (r.modelCardSense?",\"rmw_diagnostic_mask\":16,\"policy\":\"empty_card_sense_and_wired_mute\"}":r.modelMuteInput?",\"rmw_diagnostic_mask\":16,\"policy\":\"independent_rmw_and_wired_mute_bit_tests\"}":",\"uncertain_mask\":16,\"policy\":\"independent_immediate_and_or\"}");
    if (r.modelOutputControl) {
        out << ",\"output_control\":{\"writes\":" << r.outputControl.writes << ",\"route_writes\":" << r.outputControl.routeWrites
            << ",\"control_writes\":" << r.outputControl.controlWrites << ",\"known_routes_mask\":" << unsigned(r.outputControl.knownRoutes)
            << ",\"control\":";
        if (r.outputControl.controlKnown) out << unsigned(r.outputControl.control);else out << "null";
        out << ",\"routes\":[";
        for (unsigned i=0;i<8;++i) {if (i) out << ',';if (r.outputControl.knownRoutes&(1u<<i)) out << unsigned(r.outputControl.routes[i]);else out << "null";}
        out << "],\"state_sha256\":" << jsonString(sha256(r.outputControl.stateBytes())) << '}';
    }
    if (r.modelMuteInput) out << ",\"all_mute_input\":{\"bit_reads\":" << r.muteBitReads
        << ",\"profile\":\"powered_board_released_high_driven_low\"}";
    if (r.modelPlayback) {
        out << ",\"pcm_playback\":{";
        if(r.playback.frameRate!=34000) out << "\"frame_rate_hz\":" << r.playback.frameRate << ',';
        out << "\"frames\":" << r.playback.frames << ",\"starts\":" << r.playback.starts
            << ",\"irq_edges\":" << r.playback.interruptEdges << ",\"read_requests\":" << r.playback.readRequests
            << ",\"readbacks\":" << r.playback.readbacks << ",\"enabled_mask\":" << r.playback.enabledMask << ",\"volumes\":[";
        for (unsigned i=0;i<32;++i) {if (i) out << ',';out << r.playback.volumes[i];}out << "]}";
    }
    if(r.midiTransmitted) out << ",\"midi_out\":{\"transmitted_bytes\":" << r.midiTransmitted << ",\"connected\":false}";
    if (r.midiBytes || r.midiDisabledDrops) out << ",\"midi_uart\":{\"received_bytes\":" << r.midiBytes << ",\"overruns\":" << r.midiOverruns << ",\"disabled_drops\":" << r.midiDisabledDrops << ",\"baud_register\":" << r.uartBaud << ",\"control\":" << unsigned(r.uartControl) << '}';
    if (r.modelCardSense) out << ",\"card_sense\":{\"reads\":" << r.cardSense.reads
        << ",\"present_slots\":" << unsigned(r.cardSense.presentSlots) << ",\"empty_levels\":15}";
    out << "}\n";
}
}
