#include "pcm_init.h"
#include "probe.h"
#include "hash.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
unsigned checks=0;
void require(bool ok,const char* text) {++checks;if (!ok) throw std::runtime_error(text);}
u110::Bytes program(const u110::Bytes& code) {
    u110::Bytes rom(65536,0xfd);
    std::copy(code.begin(),code.end(),rom.begin()+0x2080);return rom;
}
}
int main() {
    try {
        using P=u110::PcmInit;using W=P::Write;
        P p;
        require(!p.selectorKnown && !p.configurationKnown && !p.enableKnown && !p.initializedSelectors(),"Power-up register state is unknown");
        const auto empty=p.stateBytes();
        require(p.write(0x1400,0)==W::NeedsSelector && p.writes==0 && p.stateBytes()==empty,"Unselected parameter write rejected without mutation");
        require(p.write(0x143e,34)==W::InvalidSelector && !p.selectorKnown,"Unknown selector not aliased into a playable voice");
        require(p.write(0x1432,0)==W::Accepted && p.write(0x1436,33)==W::Accepted && p.write(0x143a,100)==W::Accepted,"Startup configuration bytes retained at exact ports");
        require(p.configurationKnown==7 && p.configuration==std::array<std::uint8_t,3>{0,33,100},"Configuration values and knowledge masks");
        const auto beforeGap=p.stateBytes();
        require(p.write(0x1433,0)==W::Unsupported && p.write(0x1402,0)==W::Unsupported && p.write(0x1bff,0)==W::Unsupported && p.stateBytes()==beforeGap,"No invented mirrors or configuration high lanes");
        require(p.write(0x143e,33)==W::Accepted && p.write(0x143f,0)==W::Accepted,"Selector low/high word lanes");
        require(p.write(0x1400,0x55)==W::Accepted && p.write(0x1401,0xaa)==W::Accepted && p.parameters[33][0]==0x55 && p.parameters[33][1]==0xaa,"Parameter little-endian byte lanes");
        require(p.write(0x143e,1)==W::Accepted && p.write(0x1400,0x11)==W::Accepted && p.parameters[33][0]==0x55 && p.parameters[1][0]==0x11,"Special selector 33 is separate from selector 1");
        const auto beforeBad=p.stateBytes();
        require(p.write(0x143f,1)==W::InvalidSelector && p.stateBytes()==beforeBad,"Selector high-byte values remain strict");
        require(p.write(0x143f,0x40)==W::InvalidSelector && p.stateBytes()==beforeBad,"Observed DAC MSB flag remains unsupported rather than aliasing a playable selector");
        require(p.write(0x1422,1)==W::VoiceActivation && !p.enableKnown,"Voice activation not silently accepted without renderer");
        for (auto a:{0x1422,0x1423,0x142a,0x142b}) require(p.write(std::uint16_t(a),0)==W::Accepted,"Voice-disable mask byte");
        require(p.enableKnown==15 && p.enableWrites==4,"Both zero mask words explicitly initialized");
        P full;
        for (int selector=33;selector>=0;--selector) {
            require(full.write(0x143e,std::uint8_t(selector))==W::Accepted,"Known initialization selector");
            for (unsigned word=0;word<8;++word) {
                auto a=std::uint16_t(0x1400+word*4);
                require(full.write(a,word==6?0xff:0)==W::Accepted && full.write(a+1,word==6?0xff:0)==W::Accepted,"Eight native parameter word ports per selector");
            }
        }
        require(full.selectorsSeen()==34 && full.initializedSelectors()==34 && full.parameterWrites==544 && full.parameters[0][12]==0xff && full.parameters[33][13]==0xff,"Complete initialization set without selector truncation");
        require(full.parameters[0][0]==0 && full.parameters[33][15]==0,"Unrelated parameter words remain independent");
        require(u110::sha256(full.stateBytes())!=u110::sha256(P{}.stateBytes()),"State digest includes written/unknown distinction");
        const auto rom=program({0xb1,0,0x20,0xc7,0x01,0x32,0x14,0x20,
                                0xa1,0x21,0,0x20,0xc3,0x01,0x3e,0x14,0x20,
                                0xa1,0x5a,0xa5,0x20,0xc3,0x01,0,0x14,0x20,
                                0xa1,1,0,0x20,0xc3,0x01,0x3e,0x14,0x20,
                                0xa1,0x34,0x12,0x20,0xc3,0x01,0,0x14,0x20,
                                0xb3,0x01,0,0x14,0x22});
        const auto original=rom;
        std::ostringstream trace,quietTrace;
        auto r=u110::probe(rom,{10000,1000,1000},trace);
        auto quiet=u110::probe(rom,{10000,1000,0},quietTrace);
        require(r.reason=="unmodeled_device" && r.device=="pcm_register_read" && r.operation=="read" && r.address==0x1400,"Even initialized PCM register reads remain strict");
        require(r.pcm.parameters[33][0]==0x5a && r.pcm.parameters[33][1]==0xa5 && r.pcm.parameters[1][0]==0x34 && r.pcm.parameters[1][1]==0x12,"Actual CPU word writes preserve native word layout and selected context");
        require(rom==original && r.pcm.stateBytes()==quiet.pcm.stateBytes() && quiet.deviceTraceEvents==0 && quietTrace.str().find("\"device_trace_truncated\":true")!=std::string::npos,"Bounded logging does not alter retained writes or firmware");
        std::ostringstream legacyTrace;
        u110::ProbeOptions legacy{10000,1000,1000};legacy.modelPcmInit=false;
        auto old=u110::probe(rom,legacy,legacyTrace);
        require(old.address==0x1432 && old.device=="memory_mapped_io" && old.pcm.writes==0,"Historical bank-only profile stops at first PCM write");
        std::ostringstream activationTrace;
        auto activation=u110::probe(program({0xb1,1,0x20,0xc7,0x01,0x22,0x14,0x20}),{10000,1000,1000},activationTrace);
        require(activation.reason=="unmodeled_device" && activation.device=="pcm_voice_activation" && activation.pcm.writes==0,"CPU cannot start an unmodeled voice");
        std::ostringstream noSelectorTrace;
        auto noSelector=u110::probe(program({0xc7,0x01,0,0x14,0}),{10000,1000,1000},noSelectorTrace);
        require(noSelector.device=="pcm_missing_selector" && noSelector.pcm.writes==0,"CPU cannot use an assumed power-up selector");
        std::cout << "PASS: " << checks << " PCM initialization checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
