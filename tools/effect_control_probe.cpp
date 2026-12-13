#include "lp/lp.h"
#include "part_editing_audit.h"
#include "rom_catalog.h"
#include <iostream>
namespace {
void sweepDepth(u110::acceptance::PartAudit& audit, unsigned mode, unsigned selector) {
    using u110::acceptance::require;
    const auto label=selector==32 ? "CHORUS DEPTH" : "TREMO. DEPTH";
    const unsigned base=selector==32 ? 0x178c : 0x1788;
    const unsigned enable=selector==32 ? 8 : 2;
    audit.row(label);
    audit.adjust(-15);
    std::array<std::uint8_t,16> initialParameters{};
    for (unsigned depth=0;depth<=15;++depth) {
        const auto row=audit.engine.panelFrame().lcd.row(1);
        const auto equal=row.find('=');
        require(equal!=std::string::npos && std::stoul(row.substr(equal+1))==depth,
                "Firmware displays the requested depth");
        const auto state=audit.engine.snapshot();
        const auto& parameters=state.pcm.parameters[selector];
        require(bool(state.pcm.configuration[2]&enable)==bool(depth),
                "Firmware toggles the effect enable bit only at depth zero");
        require(state.pcm.parameterKnown[selector]==0xffff,"Special parameter words are initialized");
        if (!depth) initialParameters=parameters;

        const auto memory=audit.engine.batteryImage();
        const auto word=[&](unsigned offset) {
            return unsigned(memory.backup[offset])|(unsigned(memory.backup[offset+1])<<8);
        };
        unsigned changedWords=0;
        for (unsigned i=0;i<parameters.size();++i)
            if (parameters[i]!=initialParameters[i]) changedWords|=1u<<(i/2);

        const auto rise=word(base),fall=word(base+2);
        const auto high=lpLib::LP::envelopeLevel(std::uint8_t(rise>>8));
        const auto low=lpLib::LP::envelopeLevel(std::uint8_t(fall>>8));
        unsigned candidateFrames=0;
        if (depth) {
            const auto riseStep=lpLib::LP::envelopeIncrement(std::uint8_t(rise));
            const auto fallStep=lpLib::LP::envelopeIncrement(std::uint8_t(fall));
            require(high>low && riseStep>0 && fallStep>0,"Active depth has two timed envelope segments");
            const auto span=high-low;
            candidateFrames=(span+riseStep-1)/riseStep+(span+fallStep-1)/fallStep;
        }

        std::cout<<"{\"mode\":"<<mode<<",\"selector\":"<<selector
                 <<",\"depth\":"<<depth<<",\"enabled\":"<<(depth ? "true" : "false")
                 <<",\"rise_word\":"<<rise<<",\"fall_word\":"<<fall
                 <<",\"lp_high_units\":"<<(high>>13)<<",\"lp_low_units\":"<<(low>>13)
                 <<",\"candidate_cycle_frames\":"<<candidateFrames
                 <<",\"latched_word3\":"<<(unsigned(parameters[6])|(unsigned(parameters[7])<<8))
                 <<",\"changed_word_mask\":"<<changedWords<<"}\n";
        if (depth<15) audit.tap(5);
    }
}
}
int main(int argc,char**argv){try{
    using namespace u110;using acceptance::require;const bool representative=argc==3 && std::string(argv[2])=="--representative";const bool depthSweep=argc==3 && std::string(argv[2])=="--depth-sweep";if(argc!=2 && !representative && !depthSweep)throw std::runtime_error("Usage: u110_effect_control_probe ROM_FOLDER [--representative|--depth-sweep]");
    auto images=loadRoms(argv[1],catalog());auto roms=std::make_shared<NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));std::vector<Bytes>waves;for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(assembleWaves(waves));unsigned modes=0,cases=0;
    for(unsigned mode=21;mode<50;mode+=2){if(representative && mode!=21 && mode!=23 && mode!=33)continue;++modes;acceptance::PartAudit a(roms);for(unsigned bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,5u})a.tap(bit);a.adjust(int(mode)-22);a.play();
        for(unsigned bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,3u,5u})a.tap(bit);a.taps(2,12);
        if(depthSweep) {
            a.row("CHORUS RATE");a.tap(3);
            sweepDepth(a,mode,32);
            a.tap(3);a.tap(3);
            sweepDepth(a,mode,33);
            continue;
        }
        const char* labels[]={"CHORUS RATE","CHORUS DEPTH","TREMO. RATE","TREMO. DEPTH"};
        for(unsigned field=0;field<4;++field){a.row(labels[field]);for(unsigned maximum=0;maximum<2;++maximum){a.adjust(maximum?15:-15);std::string row;bool shown=false;for(unsigned wait=0;wait<25;++wait){row=a.engine.panelFrame().lcd.row(1);const auto at=row.find('=');if(at!=std::string::npos && row.find_first_of("0123456789",at)!=std::string::npos && std::stoul(row.substr(at+1))==(maximum?15u:0u)){shown=true;break;}a.render(40);}require(shown,"Native effect endpoint must be displayed");const auto s=a.engine.snapshot();require(s.pcm.parameterKnown[32]==65535 && s.pcm.parameterKnown[33]==65535,"Special modulation selectors stay distinct and initialized");if(field==1)require(bool(s.pcm.configuration[2]&8)==bool(maximum),"Chorus depth zero clears the observed enable bit");if(field==3)require(bool(s.pcm.configuration[2]&2)==bool(maximum),"Tremolo depth zero clears the observed enable bit");
            std::cout<<"{\"mode\":"<<mode<<",\"field\":"<<jsonString(labels[field])<<",\"value\":"<<(maximum?15:0)<<",\"output_configuration\":"<<unsigned(s.pcm.configuration[2])<<",\"special32_rate\":"<<unsigned(s.pcm.parameters[32][6])<<",\"special32_target\":"<<unsigned(s.pcm.parameters[32][7])<<",\"special33_rate\":"<<unsigned(s.pcm.parameters[33][6])<<",\"special33_target\":"<<unsigned(s.pcm.parameters[33][7])<<"}"<<std::endl;++cases;
        }if(field<3)a.tap(3);}
    }
    if(depthSweep) {
        std::cout<<"{\"pass\":true,\"modes\":"<<modes<<",\"depth_cases\":"<<modes*32<<"}\n";
        return 0;
    }
    std::cout<<"{\"pass\":true,\"modes\":"<<modes<<",\"endpoints\":"<<cases<<",\"modulation_audio_implemented\":false}\n";
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
