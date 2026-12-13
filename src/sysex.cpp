#include "sysex.h"
#include <algorithm>
#include <sstream>
#include <stdexcept>
namespace u110 {
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void address(Bytes& b,std::uint32_t a){require(a<0x200000,"SysEx address overflow");b.push_back((a>>14)&127);b.push_back((a>>7)&127);b.push_back(a&127);}
void finish(Bytes& b){unsigned sum=0;for(std::size_t i=5;i<b.size();++i)sum+=b[i];b.push_back(std::uint8_t((-sum)&127));b.push_back(0xf7);}
struct Sink:std::streambuf {int_type overflow(int_type c)override{return traits_type::not_eof(c);}};
class Transfer {
    Sink sink;std::ostream log{&sink};
    std::unique_ptr<Machine> machine;
    Bytes captured;
public:
    std::uint8_t device=0;
    Transfer(const NativeRoms& roms,const BatteryImage& memory){
        ProbeOptions opt;opt.modelPlayback=true;opt.playbackFrameRate=32000;opt.captureMidiOut=true;opt.traceLimit=0;
        opt.cardWaveBanks=roms.cardWaveBanks;
        require(bool(roms.firmware),"SysEx candidate requires firmware");
        machine=std::make_unique<Machine>(*roms.firmware,opt,log,roms.waves.get(),&memory,roms.decodedWaves.get(),&roms.cardWaves);
        require(machine->advanceTo(72000000,5000000),"SysEx candidate firmware boot failed");drain();captured.clear();
        bool found=false;
        for(unsigned id=0;id<16 && !found;++id){captured.clear();request(std::uint8_t(id),0x4000,32);pump(120);
            if(captured.empty())continue;
            const auto reply=decodeSysex(captured);require(reply.size()==1 && reply[0].address==0x4000 && reply[0].data.size()==32,"Unexpected firmware setup reply");device=reply[0].device;found=true;
        }
        require(found,"Enable SETUP > MIDI > EXCLUSIVE before using SysEx files");captured.clear();
    }
    void drain(){std::uint8_t b;while(machine->takeMidiOut(b)){require(captured.size()<65536,"SysEx output exceeds file limit");captured.push_back(b);}}
    void pump(unsigned ms){for(unsigned n=0;n<ms;n+=5){const auto& s=machine->state();require(machine->advanceTo(s.cycles+std::min(5u,ms-n)*12000,s.instructions+200000),"SysEx firmware transfer stopped");drain();require(!machine->state().midiOverruns && !machine->state().midiDisabledDrops,"SysEx UART receive loss");}}
    void request(std::uint8_t id,std::uint32_t at,std::uint32_t size){Bytes b{0xf0,0x41,id,0x23,0x11};address(b,at);address(b,size);finish(b);require(machine->enqueueMidi(machine->state().cycles,b.data(),b.size()),"SysEx request queue full");}
    std::vector<SysexPacket> dump(bool bank){captured.clear();request(device,bank?sysexBank:sysexTemporary,bank?0x4000:256);
        const unsigned packets=bank?128:2;
        for(unsigned ms=0;ms<30000;ms+=10){pump(10);if(std::count(captured.begin(),captured.end(),0xf7)==packets){auto result=decodeSysex(captured);const auto checked=parsePatchFile(captured);require(checked.temporary!=bank && checked.patches==(bank?64u:1u),"Incomplete firmware patch dump");return result;}}
        throw std::runtime_error("SysEx firmware dump timed out");
    }
    void apply(const PatchFile& file){
        for(auto packet:file.packets){packet.device=device;auto b=encodeSysex({packet});require(machine->enqueueMidi(machine->state().cycles,b.data(),b.size()),"SysEx import queue full");pump(unsigned((b.size()*3840+11999)/12000)+40);captured.clear();}
        const auto readback=dump(!file.temporary);
        for(const auto& packet:file.packets){const auto at=std::find_if(readback.begin(),readback.end(),[&](const auto& p){return p.address==packet.address;});require(at!=readback.end() && at->data==packet.data,"Firmware rejected SysEx data; check memory protection and file contents");}
    }
    BatteryImage memory()const{return machine->batteryImage();}
};
}
std::vector<SysexPacket> decodeSysex(const Bytes& input){
    require(!input.empty() && input.size()<=65536,"SysEx file must contain 1–65536 bytes");Bytes clean;clean.reserve(input.size());
    for(auto b:input){if(b>=0xf8 && b<=0xfe)continue;clean.push_back(b);}
    std::vector<SysexPacket> packets;
    for(std::size_t i=0;i<clean.size();){require(clean[i]==0xf0,"Expected a raw .syx message beginning with F0");const auto end=std::find(clean.begin()+i+1,clean.end(),0xf7);require(end!=clean.end(),"Truncated SysEx message");const auto stop=std::size_t(end-clean.begin());
        require(stop-i>=10 && stop-i<=265,"Unsupported SysEx message length");
        require(clean[i+1]==0x41 && clean[i+2]<16 && clean[i+3]==0x23 && clean[i+4]==0x12,"Expected Roland U-110 DT1 data (model 23)");
        unsigned sum=0;for(std::size_t n=i+5;n<stop;++n){require(clean[n]<128,"SysEx data must be seven-bit");sum+=clean[n];}require(!(sum&127),"SysEx checksum mismatch");
        SysexPacket p;p.device=clean[i+2];p.address=(unsigned(clean[i+5])<<14)|(unsigned(clean[i+6])<<7)|clean[i+7];p.data.assign(clean.begin()+i+8,clean.begin()+stop-1);require(!p.data.empty(),"Empty SysEx data block");packets.push_back(std::move(p));require(packets.size()<=128,"Too many SysEx packets");i=stop+1;
    }
    require(!packets.empty(),"Empty SysEx file");return packets;
}
Bytes encodeSysex(const std::vector<SysexPacket>& packets){Bytes out;for(const auto& p:packets){require(p.device<16 && !p.data.empty() && p.data.size()<=256,"Invalid SysEx packet");Bytes b{0xf0,0x41,p.device,0x23,0x12};address(b,p.address);for(auto v:p.data){require(v<128,"Invalid SysEx data byte");b.push_back(v);}finish(b);out.insert(out.end(),b.begin(),b.end());require(out.size()<=65536,"SysEx file exceeds limit");}require(!out.empty(),"Empty SysEx file");return out;}
PatchFile parsePatchFile(const Bytes& bytes){PatchFile file;file.packets=decodeSysex(bytes);const auto id=file.packets.front().device;file.temporary=file.packets.front().address>=sysexTemporary && file.packets.front().address<sysexTemporary+256;
    std::array<unsigned,64> seen{};
    for(const auto& p:file.packets){require(p.device==id,"Mixed device IDs in SysEx file");require(p.data.size()==128 && !(p.address&127),"Expected complete 128-byte U-110 patch blocks");require(std::all_of(p.data.begin(),p.data.end(),[](auto b){return b<16;}),"U-110 bulk patch data must be four-bit nibbles");
        unsigned block=0;if(file.temporary){require(p.address>=sysexTemporary && p.address<sysexTemporary+256,"Cannot mix temporary and stored patches");block=(p.address-sysexTemporary)/128;}
        else{require(p.address>=sysexBank && p.address<sysexBank+0x4000,"Unsupported SysEx address; only patch data is accepted");block=(p.address-sysexBank)/128;}
        const auto bit=1u<<(block&1);require(!(seen[block/2]&bit),"Duplicate SysEx patch block");seen[block/2]|=bit;
    }
    for(auto mask:seen){require(mask==0 || mask==3,"Incomplete SysEx patch; both blocks are required");file.patches+=mask==3;}
    require(file.patches && (!file.temporary || file.patches==1),"Incomplete SysEx patch file");return file;
}
Bytes exportPatchFile(const NativeRoms& roms,const BatteryImage& memory,bool bank){Transfer transfer(roms,memory);return encodeSysex(transfer.dump(bank));}
BatteryImage importPatchFile(const NativeRoms& roms,const BatteryImage& memory,const Bytes& bytes){const auto file=parsePatchFile(bytes);Transfer transfer(roms,memory);transfer.apply(file);return transfer.memory();}
}
