#include "part_editing_audit.h"
#include "dry_output_routing.h"
#include "rom_catalog.h"
#include <iostream>
int main(int argc,char**argv){try{
    using namespace u110;using acceptance::require;
    const bool representative=argc==3 && std::string(argv[2])=="--representative";if(argc!=2 && !representative)throw std::runtime_error("Usage: u110_dry_output_probe ROM_FOLDER [--representative]");auto images=loadRoms(argv[1],catalog());auto roms=std::make_shared<NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));std::vector<Bytes> waves;for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(assembleWaves(waves));
    unsigned cases=0,modes=0;
    for(unsigned mode=1;mode<=50;++mode){if(mode>=21 && (mode&1))continue;if(representative && mode!=1 && mode!=8 && mode!=20 && mode!=22 && mode!=32 && mode!=50)continue;++modes;
        acceptance::PartAudit a(roms);for(auto bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,5u})a.tap(bit);a.adjust(int(mode)-22);a.play();a.enterPart(0);a.taps(2,12);a.taps(3,2);a.adjust(-6);
        for(unsigned assignment=1;assignment<=6;++assignment){
            a.row("OUTPUT ASGN");std::string field;unsigned destination=0;
            for(unsigned wait=0;wait<25;++wait){field=a.engine.panelFrame().lcd.row(1);const auto at=field.find('=');if(at!=std::string::npos){const auto number=field.find_first_of("123456",at);if(number!=std::string::npos){destination=unsigned(field[number]-'0');break;}if(field.find("OFF",at)!=std::string::npos)break;}a.render(40);}
            require(destination<=6,"Native output assignment must be readable");
            std::uint32_t used=0;std::array<float,6> peaks{};float left[256],right[256];std::array<std::array<float,256>,6> buffers{};std::array<float*,6> outputs{};for(unsigned c=0;c<6;++c)outputs[c]=buffers[c].data();
            for(unsigned note=0;note<40;++note){a.midi(0x90,36+note,100);for(unsigned block=0;block<4;++block){bool valid=false;a.engine.render(left,right,256,48000,.75f,outputs.data(),&valid);require(valid && !a.engine.fault(),"Dry routing must remain supported and native CPU healthy");for(unsigned c=0;c<6;++c)for(auto sample:buffers[c]){require(std::isfinite(sample),"Dry output must be finite");peaks[c]=std::max(peaks[c],std::abs(sample));}}used|=a.mask();}
            const auto state=a.engine.snapshot();unsigned predicted=0;for(unsigned voice=1;voice<32;++voice)if(used&(1u<<voice))predicted|=state.outputControl.routes[DryOutputRouting::slot(voice,state.pcm.configuration[2])];
            unsigned heard=0;for(unsigned c=0;c<6;++c)if(peaks[c]>.0001f)heard|=1u<<c;
            std::cout<<"{\"mode\":"<<mode<<",\"assignment_index\":"<<assignment<<",\"field\":"<<jsonString(field)<<",\"voices\":"<<used<<",\"destinations\":"<<predicted<<",\"heard\":"<<heard<<"}"<<std::endl;
            const unsigned expected=used?(mode>=21 && destination<=2?3u:destination?1u<<(destination-1):0u):0u;require(predicted==expected,"Native allocator pools must reach the output chosen on the real LCD");require(heard==predicted,"Rendered dry output isolation must match allocated native voices");a.midi(0xb0,123,0);a.release();++cases;if(assignment<6)a.tap(5);
        }
    }
    std::cout<<"{\"pass\":true,\"modes\":"<<modes<<",\"assignments\":"<<cases<<"}\n";
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
