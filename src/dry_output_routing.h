#pragma once
#include "output_control.h"
#include "pcm_init.h"
#if defined(_MSC_VER)
#include <intrin.h>
#endif
namespace u110 {
// Both callers iterate non-empty 32-bit voice masks.
inline unsigned firstVoice(std::uint32_t mask) noexcept {
#if defined(_MSC_VER)
    unsigned long index;
    _BitScanForward(&index, mask);
    return static_cast<unsigned>(index);
#else
    return static_cast<unsigned>(__builtin_ctz(mask));
#endif
}

// Inferred from native configuration writes, all non-effect output modes and
// their allocator pools. This models frame-level dry sums, not DAC slot timing.
struct DryOutputRouting {
    using Frame=std::array<float,6>;
    static bool supported(const PcmInit& pcm,const OutputControl& output) noexcept {
        return pcm.configurationKnown==7 && pcm.configuration[0]==0 && pcm.configuration[1]==0x21
            && !(pcm.configuration[2]&0x9f) && output.knownRoutes==255
            && output.controlKnown && output.control==1;
    }
    static unsigned slot(unsigned voice,std::uint8_t configuration) noexcept {
        const unsigned group=32u>>(configuration>>5);
        const unsigned last=voice|(group-1);
        return ((last>>2)+2)&7;
    }
    using VoiceSamples=std::array<std::int32_t,32>;
    using VoiceMasks=std::array<std::uint32_t,6>;

    static VoiceMasks mapVoices(std::uint8_t configuration,const std::array<std::uint8_t,8>& routes) noexcept {
        VoiceMasks masks{};
        for(unsigned voice=0;voice<32;++voice) {
            const auto route=routes[slot(voice,configuration)];
            for(unsigned channel=0;channel<masks.size();++channel)
                if(route&(1u<<channel)) masks[channel]|=std::uint32_t{1}<<voice;
        }
        return masks;
    }

    static float sumOutput(const VoiceSamples& voices,std::uint32_t mask) noexcept {
        std::int64_t sum=0;
        while(mask) {
            sum+=voices[firstVoice(mask)];
            mask&=mask-1;
        }
        return float(sum)/65536.f;
    }

    static bool render(const std::array<std::int32_t,32>& voices,const PcmInit& pcm,const OutputControl& output,Frame& result) noexcept {
        result.fill(0);if(!supported(pcm,output))return false;
        const auto masks=mapVoices(pcm.configuration[2],output.routes);
        for(unsigned channel=0;channel<result.size();++channel)
            result[channel]=sumOutput(voices,masks[channel]);
        return true;
    }
};
}
