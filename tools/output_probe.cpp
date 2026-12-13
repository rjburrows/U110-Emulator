#include "part_editing_audit.h"
#include "rom_catalog.h"
#include <iostream>
// First output/effects milestone: exercise the genuine menus and expose only
// derived routing/voice diagnostics. No inferred host routing or patch-RAM writes.
int main(int argc,char**argv){try{
    using namespace u110;using acceptance::require;
    if(argc!=2)throw std::runtime_error("Usage: u110_output_probe ROM_FOLDER");
    auto images=loadRoms(argv[1],catalog());auto roms=std::make_shared<NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));std::vector<Bytes> waves;for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(assembleWaves(waves));
    acceptance::PartAudit a(roms);
    for(auto bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,5u})a.tap(bit);
    a.row("M31");a.adjust(-21); // Factory patch one starts at output mode 22.
    const auto shownMode=[&]{for(unsigned i=0;i<25;++i){auto text=a.engine.panelFrame().lcd.row(0);const auto at=text.find('#');if(at!=std::string::npos && text.find_first_of("0123456789",at)!=std::string::npos)return unsigned(std::stoul(text.substr(at+1)));a.render(40);}throw std::runtime_error("No native output-mode number");};
    std::array<std::uint8_t,8> stereoRoutes{};
    std::uint8_t stereoConfig=0;
    unsigned pairedModes=0;
    for(unsigned mode=1;mode<=50;++mode){
        require(shownMode()==mode,"Native output-mode cursor skipped a value");a.midi(0x90,60,100);const auto peak=a.render(200);const auto state=a.engine.snapshot();require(state.outputControl.knownRoutes==255 && state.outputControl.controlKnown,"All eight physical output latches must be known");require(state.playback.enabledMask && !(state.playback.enabledMask&1),"Mode must use native playable voices with voice zero reserved");
        std::cout<<"{\"mode\":"<<mode<<",\"routes\":[";for(unsigned i=0;i<8;++i)std::cout<<(i?",":"")<<unsigned(state.outputControl.routes[i]);std::cout<<"],\"voices\":"<<state.playback.enabledMask<<",\"configuration\":["<<unsigned(state.pcm.configuration[0])<<","<<unsigned(state.pcm.configuration[1])<<","<<unsigned(state.pcm.configuration[2])<<"],\"peak\":"<<peak<<",\"route_writes\":"<<state.outputControl.routeWrites<<"}\n";
        if(mode>=21 && (mode&1)) {
            stereoRoutes=state.outputControl.routes;
            stereoConfig=state.pcm.configuration[2];
            require(stereoRoutes[0]==1 && stereoRoutes[1]==2,
                    "Effect mode assigns slots 0 and 1 to separate outputs");
        } else if(mode>=22) {
            require((stereoConfig&0xe0)==(state.pcm.configuration[2]&0xe0),
                    "Paired effect and mono modes share the group size code");
            for(unsigned slot=0;slot<stereoRoutes.size();++slot)
                require((stereoRoutes[slot]&0x3c)==(state.outputControl.routes[slot]&0x3c),
                        "Paired effect and mono modes share routing bits for outputs 3-6");
            ++pairedModes;
        }
        a.midi(0x80,60,0);a.release();if(mode<50)a.tap(5);
    }
    std::cout<<"{\"paired_effect_routing_checks\":"<<pairedModes<<"}\n";
    a.play(); // Enter COMMON > EFFECT using the same real panel navigation.
    for(auto bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,3u,5u})a.tap(bit);
    const char* parameters[]={"CHORUS RATE","CHORUS DEPTH","TREMO. RATE","TREMO. DEPTH"};
    for(unsigned field=0;field<4;++field){a.row(parameters[field]);a.adjust(-15);a.adjust(15);const auto text=a.engine.panelFrame().lcd.row(1);require(text.find("15")!=std::string::npos,"Firmware effect parameter reaches 15");std::cout<<"{\"effect_field\":"<<jsonString(parameters[field])<<",\"range\":[0,15],\"firmware_menu\":true}\n";if(field<3)a.tap(3);}
    std::cout<<"{\"pass\":true,\"modes\":50,\"effect_parameters\":4,\"audio_routing_implemented\":false}\n";
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
