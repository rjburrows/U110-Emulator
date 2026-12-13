#include "native_engine.h"
#include "rom_catalog.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok,const char* reason) {if(!ok)throw std::runtime_error(reason);}
class Audit {
public:
    explicit Audit(std::shared_ptr<const u110::NativeRoms> roms):engine(std::move(roms)) {}
    u110::NativeEngine engine;
    float render(unsigned ms) {
        float left[256],right[256],peak=0;
        for(unsigned remaining=ms*48;remaining;) {
            const auto n=std::min(remaining,256u);engine.render(left,right,n,48000,.75f);remaining-=n;
            for(unsigned i=0;i<n;++i) {require(std::isfinite(left[i]) && left[i]==right[i],"Invalid dry dual-mono output");peak=std::max(peak,std::abs(left[i]));}
        }
        require(!engine.fault(),"Native part operation faulted");return peak;
    }
    void midi(unsigned status,unsigned a,unsigned b) {
        const std::uint8_t bytes[]={std::uint8_t(status),std::uint8_t(a),std::uint8_t(b)};
        require(engine.midi(bytes,3)==u110::MidiAction::none,"Unexpected worker reset request");
    }
    void select(unsigned program) {const std::uint8_t bytes[]={0xcf,std::uint8_t(program)};engine.midi(bytes,2);render(200);}
    std::uint32_t mask() {return engine.snapshot().playback.enabledMask;}
    unsigned release() {unsigned ms=0;while(mask() && ms<60000){render(100);ms+=100;}require(mask()==0,"Native voices failed to release");return ms;}
    static unsigned key(unsigned channel) {return channel==10?36:60;}
    void on(unsigned channel) {midi(0x90|(channel-1),key(channel),100);}
    void off(unsigned channel) {midi(0x80|(channel-1),key(channel),0);}
};
}
int main(int argc,char**argv) {try {
    require(argc==2,"Usage: u110_parts_probe ROM_FOLDER");
    auto images=u110::loadRoms(argv[1],u110::catalog());auto roms=std::make_shared<u110::NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));
    std::vector<u110::Bytes> waves;for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(waves));Audit a(roms);
    const unsigned channels[]={10,2,1,3,4,5};
    for(unsigned program=59;program<64;++program) {
        a.select(program);
        for(auto channel:channels) {
            a.on(channel);const auto peak=a.render(250);const auto active=a.mask();a.off(channel);const auto tail=a.release();
            require(peak>.0001f && active,"Assigned part did not sound");
            std::cout<<"{\"patch\":"<<program+1<<",\"channel\":"<<channel<<",\"key\":"<<a.key(channel)<<",\"peak\":"<<peak<<",\"active\":"<<active<<",\"release_ms\":"<<tail<<",\"after\":"<<a.mask()<<"}\n";
        }
        a.on(16);const auto unassigned=a.render(250);a.off(16);a.render(200);
        require(unassigned<.0001f && !a.mask(),"Unassigned control channel sounded");
        for(auto channel:channels)a.on(channel);const auto peak=a.render(300),unused=unassigned;const auto active=a.mask();
        for(auto channel:channels)a.off(channel);const auto tail=a.release();
        require(peak>.0001f,"Six-part combination did not sound");
        std::cout<<"{\"patch\":"<<program+1<<",\"six_parts\":true,\"peak\":"<<peak<<",\"active\":"<<active<<",\"unassigned_peak\":"<<unused<<",\"release_ms\":"<<tail<<"}\n"<<std::flush;
    }
    a.select(59); // Multi-Set1: piano on channel 1 and independent part on channel 3.
    a.midi(0xb0,64,127);a.on(1);a.render(200);const auto first=a.mask();a.on(3);a.render(200);const auto other=a.mask()&~first;
    require(first && other,"Independent test parts did not allocate");
    a.off(1);a.off(3);a.render(2000);const auto sustained=a.mask();
    require(sustained && !(sustained&other) && !(sustained&~first),"Sustain affected another part");
    a.midi(0xb0,64,0);a.release();
    std::cout<<"{\"controller\":\"sustain channel 1\",\"held_mask\":"<<sustained<<",\"other_part_mask\":"<<other<<",\"after_pedal_up\":"<<a.mask()<<"}\n";
    a.on(1);a.render(200);const auto one=a.mask();a.on(3);a.render(200);const auto three=a.mask()&~one;
    a.midi(0xb0,123,0);a.render(2000);const auto remaining=a.mask();
    require(remaining && !(remaining&one) && !(remaining&~three),"All Notes Off affected another part");
    a.midi(0xb2,123,0);a.release();
    std::cout<<"{\"controller\":\"all notes off channel 1\",\"remaining_mask\":"<<remaining<<",\"other_part_mask\":"<<three<<",\"after_all_off\":"<<a.mask()<<"}\n";
    // Bend should rewrite only the targeted part's native pitch-step registers.
    a.on(1);a.render(200);const auto bendOne=a.mask();a.on(3);a.render(200);const auto bendOther=a.mask()&~bendOne;const auto before=a.engine.snapshot();
    a.midi(0xe0,127,127);a.render(200);const auto after=a.engine.snapshot();bool changed=false;
    for(unsigned v=0;v<32;++v) {
        const bool stepChanged=before.pcm.parameters[v][4]!=after.pcm.parameters[v][4] || before.pcm.parameters[v][5]!=after.pcm.parameters[v][5];
        if(bendOne&(1u<<v))changed|=stepChanged;if(bendOther&(1u<<v))require(!stepChanged,"Bend rewrote another part's pitch");
    }
    require(changed,"Bend did not change targeted native voice steps");a.off(1);a.off(3);a.release();a.midi(0xe0,0,64);a.render(100);
    std::cout<<"{\"controller\":\"pitch bend channel 1\",\"target_changed\":true,\"other_unchanged\":true}\n";
    // CC7 must not mute the other five parts through a global host gain.
    for(unsigned channel:channels) {
        a.midi(0xb0|(channel-1),7,127);a.render(100);a.on(channel);const auto full=a.render(250);a.off(channel);a.release();
        a.midi(0xb0|(channel-1),7,0);a.render(100);a.on(channel);const auto quiet=a.render(250);a.off(channel);a.release();
        const unsigned otherChannel=channel==3?1:3;a.on(otherChannel);const auto unaffected=a.render(250);a.off(otherChannel);a.release();
        a.midi(0xb0|(channel-1),7,127);a.render(100);
        require(full>.01f && quiet<full*.01f && unaffected>.01f,"CC7 independent-part attenuation failed");
        std::cout<<"{\"controller\":\"volume\",\"channel\":"<<channel<<",\"full_peak\":"<<full<<",\"zero_peak\":"<<quiet<<",\"other_channel\":"<<otherChannel<<",\"other_peak\":"<<unaffected<<"}\n";
    }
    std::cout<<"{\"result\":\"PASS\",\"factory_multis\":5,\"individual_parts\":30,\"simultaneous_cases\":5,\"isolated_controllers\":9}\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
