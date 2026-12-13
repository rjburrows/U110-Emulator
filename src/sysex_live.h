#pragma once
#include "sysex.h"
#include <stdexcept>
namespace u110 {
// Worker-side assembly; MIDI callbacks use a separate fixed packet queue.
class LiveSysexReceive {
public:
    LiveSysexReceive(bool storedBank,std::uint8_t deviceId):bank(storedBank),device(deviceId){if(device>15)throw std::invalid_argument("Invalid U-110 device channel");}
    bool add(const Bytes&); // false = valid message for another device ID
    bool complete()const noexcept{return packets.size()==(bank?128u:2u);}
    float progress()const noexcept{return float(packets.size())/float(bank?128u:2u);}
    Bytes file()const;
private:
    bool bank;
    std::uint8_t device;
    std::array<bool,128> seen{};
    std::vector<SysexPacket> packets;
};
constexpr unsigned midiPacketIntervalUs(std::size_t bytes){return unsigned(bytes*320+120000);}
}
