#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace u110 {
// IC10/IC11 are separate 8 KiB, 8-bit SRAMs, selected by CS8 and CS9.
// CS8 exposes 0x2100-0x3fff; CS9 exposes 0xe000-0xffff when P2.7 is low.
// The first 256 physical CS8 bytes are hidden by the program-ROM decode.
struct BootMemory {
    using Chip = std::array<std::uint8_t,0x2000>;
    Chip backup{},external{};
    std::uint8_t port2=0xc1; // inherited CPU reset latch; BANK SELECT=1
    std::uint64_t backupWrites=0,externalWrites=0,revision=0;
    bool programBank() const {return port2&0x80;}
    void setPort2(std::uint8_t v) {port2=v&0xe1;}
    std::optional<std::uint8_t> read(std::uint16_t a) const {
        if (a>=0x2100 && a<=0x3fff) return backup[a&0x1fff];
        if (a>=0xe000 && !programBank()) return external[a&0x1fff];
        return std::nullopt;
    }
    bool write(std::uint16_t a,std::uint8_t v) {
        if (a>=0x2100 && a<=0x3fff) {auto& byte=backup[a&0x1fff];revision+=byte!=v;byte=v;++backupWrites;return true;}
        if (a>=0xe000 && !programBank()) {auto& byte=external[a&0x1fff];revision+=byte!=v;byte=v;++externalWrites;return true;}
        return false;
    }
};

// P2.4/T2RST is marked NC. Do not assign it a fabricated known hardware level.
// Permit only immediate AND/OR operations whose two possible pin levels produce
// identical writable output bits and identical Z/N flags. Other reads still stop.
inline bool port2RmwIndependent(std::uint8_t opcode,std::uint8_t immediate,
                               std::uint8_t lowRead,std::uint8_t highRead) {
    if (opcode!=0x71 && opcode!=0x91) return false;
    const auto apply=[&](std::uint8_t v) {return std::uint8_t(opcode==0x71?v&immediate:v|immediate);};
    const auto low=apply(lowRead),high=apply(highRead);
    return (low&0xe1)==(high&0xe1) && (low==0)==(high==0) && (low&0x80)==(high&0x80);
}
}
