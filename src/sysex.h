#pragma once
#include "native_engine.h"
namespace u110 {
struct SysexPacket {std::uint8_t device=0;std::uint32_t address=0;Bytes data;};
struct PatchFile {bool temporary=false;unsigned patches=0;std::vector<SysexPacket> packets;};
// Offline, bounded Roland U-110 DT1 files. Addresses use three base-128 digits.
constexpr std::uint32_t sysexTemporary=0x4080,sysexBank=0x8000;
std::vector<SysexPacket> decodeSysex(const Bytes&);
Bytes encodeSysex(const std::vector<SysexPacket>&);
PatchFile parsePatchFile(const Bytes&);
Bytes exportPatchFile(const NativeRoms&,const BatteryImage&,bool bank);
BatteryImage importPatchFile(const NativeRoms&,const BatteryImage&,const Bytes&);
}
