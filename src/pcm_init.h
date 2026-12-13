#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace u110 {
// U-110 native bus view inferred from its reset writes and CS3 schematic wiring.
// This is an initialization-write model, not an MB87419/MB87420 renderer.
// Selectors 32/33 are preserved separately; their special hardware meaning is
// unresolved. They are not counted as extra playable voices or aliased to 0/1.
struct PcmInit {
    enum class Write { Unsupported, Accepted, NeedsSelector, InvalidSelector, VoiceActivation };
    std::array<std::array<std::uint8_t,16>,34> parameters{};
    std::array<std::uint16_t,34> parameterKnown{};
    // Shared bus latches, distinct from the selected voice's retained parameters.
    std::array<std::uint8_t,16> parameterBus{},parameterBusSource{};
    std::uint16_t parameterBusKnown=0;
    std::array<bool,34> selectorSeen{};
    std::array<std::uint8_t,3> configuration{};
    std::uint8_t configurationKnown=0;
    std::array<std::uint8_t,4> enableBytes{};
    std::uint8_t enableKnown=0,selector=0;
    bool selectorKnown=false;
    std::uint64_t writes=0,selectorWrites=0,parameterWrites=0,configurationWrites=0,enableWrites=0;
    static bool window(std::uint16_t a) {return a>=0x1400 && a<=0x1bff;}
    static std::string kind(std::uint16_t a) {
        if (a==0x143e || a==0x143f) return "selector";
        if (a==0x1432 || a==0x1436 || a==0x143a) return "configuration";
        if (a==0x1422 || a==0x1423 || a==0x142a || a==0x142b) return "voice_disable";
        return "parameter";
    }
    Write write(std::uint16_t a,std::uint8_t v,bool renderedActivation=false) {
        if (a==0x143e) {
            if (v>=parameters.size()) return Write::InvalidSelector;
            selector=v;selectorKnown=true;selectorSeen[v]=true;++selectorWrites;
        } else if (a==0x143f) {
            if (v) return Write::InvalidSelector;
            if (!selectorKnown) return Write::NeedsSelector;
            ++selectorWrites;
        } else if (a==0x1432 || a==0x1436 || a==0x143a) {
            const auto i=(a-0x1432)/4;
            configuration[i]=v;configurationKnown|=std::uint8_t(1u<<i);++configurationWrites;
        } else if (a==0x1422 || a==0x1423 || a==0x142a || a==0x142b) {
            // Starting a voice needs timing, decoding and completion feedback.
            // Do not accept nonzero bits merely to get farther through firmware.
            if (v && !renderedActivation) return Write::VoiceActivation;
            const auto i=(a>=0x142a?2:0)+(a&1);
            enableBytes[i]=v;enableKnown|=std::uint8_t(1u<<i);++enableWrites;
        } else if (a>=0x1400 && a<=0x141d && !(a&2)) {
            if (!selectorKnown) return Write::NeedsSelector;
            const auto i=((a-0x1400)/4)*2+(a&1);
            parameters[selector][i]=v;parameterKnown[selector]|=std::uint16_t(1u<<i);++parameterWrites;
            parameterBus[i]=v;parameterBusSource[i]=selector;parameterBusKnown|=std::uint16_t(1u<<i);
        } else return Write::Unsupported;
        ++writes;
        return Write::Accepted;
    }
    unsigned selectorsSeen() const {
        unsigned n=0;for (auto v:selectorSeen) n+=v;return n;
    }
    unsigned initializedSelectors() const {
        unsigned n=0;for (auto v:parameterKnown) n+=v==0xffff;return n;
    }
    std::vector<std::uint8_t> stateBytes() const {
        // Historical checkpoint digest of retained voice/control registers.
        // Shared bus latches are additional runtime context, not serialized RAM.
        std::vector<std::uint8_t> out;
        for (const auto& p:parameters) out.insert(out.end(),p.begin(),p.end());
        for (auto k:parameterKnown) {out.push_back(std::uint8_t(k));out.push_back(std::uint8_t(k>>8));}
        for (auto v:selectorSeen) out.push_back(v?1:0);
        out.insert(out.end(),configuration.begin(),configuration.end());out.push_back(configurationKnown);
        out.insert(out.end(),enableBytes.begin(),enableBytes.end());out.push_back(enableKnown);
        out.push_back(selector);out.push_back(selectorKnown?1:0);
        return out;
    }
};
}
