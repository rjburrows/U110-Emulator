#pragma once
#include <array>
#include <cstdint>
#include <vector>
namespace u110 {
// BU3905S CPU write interface: service notes pp.6,7,14. Eight routing
// latches; actual U-110 wiring grounds D6/D7 and connects only A0..A3.
// Register 8's observed startup value is retained; its timing/selector
// effects are unresolved. This is not an analog output or audio model.
struct OutputControl {
    enum class Write { Accepted, UnsupportedAddress, UnsupportedControl };
    std::array<std::uint8_t,8> routes{};
    std::uint8_t knownRoutes=0,control=0;
    bool controlKnown=false;
    std::uint64_t writes=0,routeWrites=0,controlWrites=0;
    static bool window(std::uint16_t address) {return address>=0x1f00 && address<=0x1fff;}
    Write write(std::uint16_t address,std::uint8_t busValue,bool diagnosticGateWrites=false) {
        if (!window(address)) return Write::UnsupportedAddress;
        const auto index=address&15;
        const auto value=std::uint8_t(busValue&0x3f); // physical D6/D7 tied to ground
        if (index<8) {
            routes[index]=value;knownRoutes|=std::uint8_t(1u<<index);++routeWrites;
        } else if (index==8) {
            // Only the native startup control value is established. Do not
            // turn all remaining addresses/commands into silently writable RAM.
            // Service DAC OFFSET test writes 0/255 at PCs 0x8b45/0x8b5b
            // (physical D6/D7 grounding makes the second latch value 63).
            // Opt-in latch observation only: this does not model the gate's
            // timing or analog meaning and is not enabled by NativeEngine.
            if (value!=1 && !(diagnosticGateWrites && (value==0 || value==63))) return Write::UnsupportedControl;
            control=value;controlKnown=true;++controlWrites;
        } else return Write::UnsupportedAddress;
        ++writes;return Write::Accepted;
    }
    std::vector<std::uint8_t> stateBytes() const {
        std::vector<std::uint8_t> result(routes.begin(),routes.end());
        result.push_back(knownRoutes);result.push_back(control);result.push_back(controlKnown);
        return result;
    }
};
}
