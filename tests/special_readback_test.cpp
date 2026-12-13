#include "machine.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void word(u110::Bytes& code,unsigned address,unsigned value) {
    code.insert(code.end(),{0xa1,std::uint8_t(value),std::uint8_t(value>>8),0x20,
        0xc3,1,std::uint8_t(address),std::uint8_t(address>>8),0x20});
}
void read(u110::Bytes& code,unsigned destination) {
    code.insert(code.end(),{0xa3,1,4,0x14,0x22,0xc3,1,std::uint8_t(destination),std::uint8_t(destination>>8),0x22});
}
u110::Bytes firmware(u110::Bytes code) {
    code.insert(code.end(),{0x27,0xfe});
    u110::Bytes rom(65536,0xfd);rom[0x2080]=0xe7;rom[0x2081]=0x7d;rom[0x2082]=0x1f;
    std::copy(code.begin(),code.end(),rom.begin()+0x4000);return rom;
}
}
int main(){try {
    u110::Bytes waves(0x400000,0),code;
    word(code,0x143e,0);word(code,0x140c,0xe123);
    word(code,0x143e,32);word(code,0x140c,0xd52b);
    word(code,0x143e,33);word(code,0x140c,0xff5f);
    word(code,0x142c,32);read(code,0x2100);
    word(code,0x143e,32);word(code,0x140c,0xc5d5);read(code,0x2102);
    word(code,0x142c,33);read(code,0x2104);
    word(code,0x142c,0);read(code,0x2106);
    word(code,0x142c,32);read(code,0x2108);
    auto rom=firmware(code);const auto original=rom;u110::ProbeOptions options;
    options.modelPlayback=true;options.playbackFrameRate=32000;options.traceLimit=0;
    std::ostringstream log;u110::Machine machine(rom,options,log,&waves);
    check(machine.advanceTo(120000),"Native special/regular readback sequence runs");
    const auto& state=machine.state();
    const auto retained=[&](unsigned offset){return state.memory.backup[offset]|(unsigned(state.memory.backup[offset+1])<<8);};
    check(retained(0x100)==0xd52b,"Selector 32 returns its own rate and target, without aliasing voice zero");
    check(retained(0x102)==0xd52b,"Readback latches the requested word across subsequent parameter writes");
    check(retained(0x104)==0xff5f,"Selector 33 remains distinct from selector 32 and voice one");
    check(retained(0x106)==0xe123,"A regular request replaces the special latch and reads the original LP");
    check(retained(0x108)==0xc5d5 && (retained(0x108)&0x80),"New special request preserves the falling direction bit");
    check(state.playback.readRequests==4 && state.playback.readbacks==10,"Both readback byte lanes use existing counters");
    check(state.playback.interruptEdges==0 && machine.snapshot().playback.enabledMask==0 && rom==original,"Readback creates no completion events, audio voices or firmware modifications");
    for(unsigned selector:{32u,33u,34u})for(unsigned parameter=0;parameter<8;++parameter) {
        u110::Bytes bad;word(bad,0x1420+parameter*4,selector);auto badRom=firmware(bad);
        std::ostringstream rejectedLog;u110::Machine rejected(badRom,options,rejectedLog,&waves);
        check(!rejected.advanceTo(120000) && rejected.state().device=="pcm_readback_selector" && !rejected.state().playback.readRequests,"Unknown special words, missing writes and out-of-range selectors remain strict");
    }
    u110::Bytes partial;word(partial,0x143e,32);
    partial.insert(partial.end(),{0xb1,0x2b,0x20,0xc7,1,0x0c,0x14,0x20});
    word(partial,0x142c,32);auto partialRom=firmware(partial);std::ostringstream partialLog;
    u110::Machine incomplete(partialRom,options,partialLog,&waves);
    check(!incomplete.advanceTo(120000) && incomplete.state().device=="pcm_readback_selector","One written byte cannot invent a complete special segment");
    // Hold CPU interrupt dispatch off and let both special completions and a
    // regular completion accumulate before acknowledging the common register.
    u110::Bytes concurrent;
    word(concurrent,0x143e,0);
    for(unsigned parameter=0;parameter<8;++parameter)
        word(concurrent,0x1400+parameter*4,parameter==3 ? 1 : 0);
    word(concurrent,0x1422,1);
    concurrent.insert(concurrent.end(),{0xb1,0x0a,0x20,0xc7,1,0x3a,0x14,0x20});
    word(concurrent,0x143e,32);word(concurrent,0x140c,1);
    word(concurrent,0x143e,33);word(concurrent,0x140c,1);
    concurrent.resize(concurrent.size()+256,0xfd); // NOPs span several PCM frames.
    for(unsigned reply=0;reply<3;++reply)
        concurrent.insert(concurrent.end(),{0xb3,1,0,0x14,0x22,
            0xc7,1,std::uint8_t(reply),0x21,0x22});
    auto concurrentRom=firmware(concurrent);
    options.diagnosticSpecialEnvelope=true;
    std::ostringstream concurrentLog;
    u110::Machine arbiter(concurrentRom,options,concurrentLog,&waves);
    if(!arbiter.advanceTo(120000)) {
        u110::writeResult(std::cerr,arbiter.snapshot());
        throw std::runtime_error("Co-pending PCM completions cannot be acknowledged");
    }
    const auto& replies=arbiter.state().memory.backup;
    check(replies[0x100]==0 && replies[0x101]==32 && replies[0x102]==33,
          "Diagnostic gives regular completion priority and drains both special selectors");
    check(arbiter.state().specialAcks[0]==1 && arbiter.state().specialAcks[1]==1 &&
          arbiter.state().playback.interruptEdges==3,"Each pending completion produces exactly one delivered interrupt edge");
    std::cout<<"PASS: "<<checks<<" special readback and diagnostic completion checks; synthetic data only\n";
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
