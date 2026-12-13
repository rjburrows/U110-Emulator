#include "sysex_live.h"
#include <algorithm>
namespace u110 {
bool LiveSysexReceive::add(const Bytes& bytes){
    auto decoded=decodeSysex(bytes);if(decoded.size()!=1)throw std::runtime_error("Expected one complete MIDI SysEx packet");auto p=std::move(decoded.front());if(p.device!=device)return false;
    const auto base=bank?sysexBank:sysexTemporary;const auto span=bank?0x4000u:256u;
    if(p.address<base || p.address>=base+span || (p.address&127) || p.data.size()!=128 || !std::all_of(p.data.begin(),p.data.end(),[](auto b){return b<16;}))throw std::runtime_error("Received dump does not match the selected patch/bank mode");
    const auto block=(p.address-base)/128;if(seen[block])throw std::runtime_error("Duplicate MIDI dump block; receive cancelled");seen[block]=true;packets.push_back(std::move(p));return true;
}
Bytes LiveSysexReceive::file()const{if(!complete())throw std::runtime_error("Incomplete MIDI dump");auto sorted=packets;std::sort(sorted.begin(),sorted.end(),[](const auto&a,const auto&b){return a.address<b.address;});auto bytes=encodeSysex(sorted);parsePatchFile(bytes);return bytes;}
}
