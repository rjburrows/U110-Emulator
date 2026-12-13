#pragma once
#include "pcm_init.h"
#include "roms.h"
namespace u110 {
// Narrow idle-voice ROM table transfer profile, not a playback engine.
// Mapping corroborated by MAME CM-32P/roland_lp (Valley Bell, BSD-3-Clause).
// See docs/stage1-wave-read.md for native U-110 inference and timing limits.
struct PcmRomRead {
    std::uint64_t reads=0,dataFingerprint=14695981039346656037ull;
    std::uint32_t lastAddress=0,lastDumpAddress=0;
    std::uint8_t lastValue=0;
    static std::uint32_t dumpOffset(std::uint32_t logical) {
        // Source bit for each ascending dump-address bit.
        constexpr unsigned lines[]={0,4,5,6,2,1,3,11,7,10,8,12,13,9,15,16,14,17,18};
        std::uint32_t offset=0;
        for (unsigned bit=0;bit<19;++bit) offset|=((logical>>lines[bit])&1u)<<bit;
        return offset;
    }
    static std::uint8_t logicalData(std::uint8_t raw) {
        constexpr unsigned lines[]={6,4,0,5,3,7,2,1};
        unsigned value=0;
        for (unsigned bit=0;bit<8;++bit) value|=((raw>>lines[bit])&1u)<<bit;
        return std::uint8_t(value);
    }
    enum class Status { Accepted, Unsupported, MissingWaves, Uninitialized, ActiveVoice, CardWindow };
    Status read(std::uint16_t address,const PcmInit& pcm,const Bytes* rawWaves,bool reservedVoiceOnly=false,bool emptyCardHeaderProbe=false,std::uint8_t cardSlots=0,std::uint8_t openCardSlots=0,const std::array<const std::uint8_t*,4>* cards=nullptr) {
        if (address!=0x1402) return Status::Unsupported;
        if (!rawWaves || rawWaves->size()!=0x400000) return Status::MissingWaves;
        // Only the native voice-0 table transfer is established. Never truncate
        // special selectors 32/33 into ordinary voices or assume unknown latches.
        if (!pcm.selectorKnown || (reservedVoiceOnly?pcm.selector>=32:pcm.selector!=0) || pcm.enableKnown!=15 ||
            (pcm.parameterKnown[0]&0x0f3f)!=0x0f3f) return Status::Uninitialized;
        if(reservedVoiceOnly){if(pcm.enableBytes[0]&1)return Status::ActiveVoice;}
        else for (auto v:pcm.enableBytes) if (v) return Status::ActiveVoice;
        const auto& p=pcm.parameters[0];
        const unsigned bank=p[2]|(unsigned(p[3])<<8);
        const unsigned step=p[4]|(unsigned(p[5])<<8);
        // SOUND CHECK uses voice 0, then disables it before fetching tables.
        // The native table routine rewrites bank/address but retains its pitch
        // step. Disabled voice 0 cannot advance that address. Historical
        // non-playback probes retain the original zero-step admission rule.
        if (p[0] || p[1] || (!reservedVoiceOnly && step) || (bank&~0x3c00u)) return Status::Unsupported;
        // A native envelope interrupt can select another voice between table
        // address setup and the ROM read. The data port uses shared address/bank
        // latches, not the current selector. Restrict these latches to known
        // voice-zero writes; do not infer arbitrary active-voice sample reads.
        const auto& bus=reservedVoiceOnly?pcm.parameterBus:p;
        if(reservedVoiceOnly){
            constexpr unsigned required=0x0f0c;
            if((pcm.parameterBusKnown&required)!=required)return Status::Uninitialized;
            for(unsigned i=0;i<16;++i)if((required&(1u<<i)) && pcm.parameterBusSource[i]!=0)return Status::Unsupported;
        }
        const unsigned readBank=bus[2]|(unsigned(bus[3])<<8);
        if(readBank&~0x3c00u)return Status::Unsupported;
        const std::uint32_t start=bus[8]|(std::uint32_t(bus[9])<<8)|(std::uint32_t(bus[10])<<16)|(std::uint32_t(bus[11])<<24);
        // Firmware programs requested address minus two. The +2 is the
        // inferred ROM transfer lookahead, NOT a fabricated ready/status bit.
        const auto logical=(((start>>14)+2)&0x3ffffu)|((readBank&0x3c00u)<<8);
        if ((logical&0x80000u) && !(cardSlots&(1u<<(logical>>20)))) {
            // The firmware checks one demo header byte per empty socket.
            // 0xff is a no-header response for this check, not a card image.
            if(!(openCardSlots&(1u<<(logical>>20))) &&
               (!reservedVoiceOnly || !emptyCardHeaderProbe || (logical&0x7ffffu)!=0x37c0u))
                return Status::CardWindow;
            dataFingerprint=(dataFingerprint^0xffu)*1099511628211ull;
            ++reads;lastAddress=logical;lastDumpAddress=0;lastValue=0xff;
            return Status::Accepted;
        }
        const auto dump=(logical&0x380000u)|dumpOffset(logical&0x7ffffu);
        const auto* card=cards && (dump&0x80000u)?(*cards)[dump>>20]:nullptr;
        const auto value=logicalData(card?card[dump&0x7ffffu]:(*rawWaves)[dump]);
        dataFingerprint=(dataFingerprint^value)*1099511628211ull;
        ++reads;lastAddress=logical;lastDumpAddress=dump;lastValue=value;
        return Status::Accepted;
    }
};
}
