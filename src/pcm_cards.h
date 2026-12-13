#pragma once

#include "roms.h"
#include <array>
#include <string_view>

namespace u110 {
struct PcmCardSlot {
    std::string path, sha256;
    unsigned number=0;
    bool mounted=false;
    bool operator==(const PcmCardSlot& other) const {
        return path==other.path && sha256==other.sha256 && number==other.number && mounted==other.mounted;
    }
};
using PcmCardSlots=std::array<PcmCardSlot,4>;

std::string_view pcmCardLibrary(unsigned number);
bool validPcmCardPath(const std::string&);
Bytes readPcmCard(PcmCardSlot&);
void mountPcmCard(Bytes& map,const Bytes& card,unsigned slot);
}
