#include "sysex.h"
#include "rom_catalog.h"
#include <iostream>
namespace {
unsigned checks=0;
void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
void rejected(const u110::Bytes& b){bool bad=false;try{u110::parsePatchFile(b);}catch(const std::exception&){bad=true;}check(bad,"Malformed or unsupported SysEx file rejected");}
void render(u110::NativeEngine& e,unsigned n=9600){float l[256],r[256];while(n){auto k=std::min(n,256u);e.render(l,r,k,48000,.75f);n-=k;}check(!e.fault(),"Native SysEx test remains playable");}
}
int main(int argc,char**argv){try{
    u110::SysexPacket a{15,u110::sysexTemporary,u110::Bytes(128,0)},b=a;b.address+=128;
    auto file=u110::encodeSysex({a,b});check(file.size()==276 && file[136]==0x7e,"Independent zero-data address checksum and firmware-sized framing");
    check(u110::parsePatchFile(file).temporary && u110::parsePatchFile(file).patches==1,"Complete temporary patch parsed");
    auto realtime=file;realtime.insert(realtime.begin()+14,0xf8);check(u110::parsePatchFile(realtime).patches==1,"Interleaved real-time clock ignored by file parser");
    for(unsigned index:{1u,2u,3u,4u,8u,136u,137u}){auto broken=file;broken[index]=0xff;rejected(broken);}auto broken=file;broken.pop_back();rejected(broken);
    rejected({});rejected(u110::Bytes(65537,0));rejected(u110::encodeSysex({a}));rejected(u110::encodeSysex({a,a,b}));
    auto bad=b;bad.device=14;rejected(u110::encodeSysex({a,bad}));bad=b;bad.data[0]=16;rejected(u110::encodeSysex({a,bad}));bad=b;bad.address=0x4000;rejected(u110::encodeSysex({a,bad}));bad=b;bad.address++;rejected(u110::encodeSysex({a,bad}));
    std::vector<u110::SysexPacket> bank;for(unsigned i=0;i<128;++i)bank.push_back({0,u110::sysexBank+i*128,u110::Bytes(128,std::uint8_t(i&15))});auto bulk=u110::encodeSysex(bank);
    check(bulk.size()==17664 && u110::parsePatchFile(bulk).patches==64,"All 64 stored patches fit validated bank file");check(u110::parsePatchFile(u110::encodeSysex({bank[126],bank[127]})).patches==1,"Last stored patch address accepted");
    if(argc==2){auto images=u110::loadRoms(argv[1],u110::catalog());auto roms=std::make_shared<u110::NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));std::vector<u110::Bytes>w;for(unsigned i=1;i<5;++i)w.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(w));u110::NativeEngine e(roms);auto memory=e.batteryImage();
        auto current=u110::exportPatchFile(*roms,memory,false);auto patch=u110::parsePatchFile(current);check(patch.packets.size()==2 && patch.packets[0].data[8]==1 && patch.packets[0].data[9]==4,"Original firmware emits native piano name as low/high nibbles");
        patch.packets[0].data[8]=2;for(auto& p:patch.packets)p.device=3;auto edited=u110::encodeSysex(patch.packets);
        auto imported=u110::importPatchFile(*roms,memory,edited);u110::NativeEngine temporary(roms,&imported);check(temporary.panelFrame().lcd.row(0).find("TEMP:Bc.Piano")==0,"DT1 current-patch import applies through firmware and cold-restores TEMP name");
        check(u110::parsePatchFile(u110::exportPatchFile(*roms,imported,false)).packets[0].data==patch.packets[0].data,"Temporary export/import read-back round trip preserves patch bytes");
        const unsigned unlock[]={1,3,5,3,3,5,5,4};for(auto bit:unlock){e.panelInput(0,1u<<bit);render(e);}check(e.panelFrame().lcd.row(1).find("OFF")!=std::string::npos,"Fixture disables memory protection through original panel");
        for(unsigned i=0;i<8 && e.panelFrame().lcd.row(0).find("P-")!=0;++i){e.panelInput(0,2);render(e);}auto unlocked=e.batteryImage();
        auto stored=u110::parsePatchFile(u110::exportPatchFile(*roms,unlocked,true));check(stored.patches==64,"Firmware bank export contains all 64 complete patches");stored.packets[0].data[8]=2;auto bankFile=u110::encodeSysex(stored.packets);
        bool protectedBank=false;try{u110::importPatchFile(*roms,memory,bankFile);}catch(const std::exception&){protectedBank=true;}check(protectedBank,"Stored-patch import respects firmware memory protection");
        auto bankMemory=u110::importPatchFile(*roms,unlocked,bankFile);auto again=u110::parsePatchFile(u110::exportPatchFile(*roms,bankMemory,true));for(unsigned i=0;i<128;++i)check(again.packets[i].data==stored.packets[i].data,"Native stored bank round-trip preserves every payload block");
        u110::NativeEngine restored(roms,&bankMemory);const std::uint8_t pc[]={0xcf,0};restored.midi(pc,2);render(restored);check(restored.panelFrame().lcd.row(0).find("P-01:Bc.Piano")==0,"Imported stored patch recalls after cold native boot");
    }
    std::cout<<"PASS: "<<checks<<" SysEx file checks"<<(argc==2?" including original firmware round trips":"; no Roland ROMs required")<<'\n';
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
