#include "probe.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* why) {++checks;if (!ok) throw std::runtime_error(why);}
u110::Bytes program(std::initializer_list<std::uint8_t> code) {
    u110::Bytes rom(65536,0xfd);std::copy(code.begin(),code.end(),rom.begin()+0x2080);return rom;
}
}
int main() {
    try {
        for (unsigned opcode:{0x34,0x3c}) for (unsigned latch:{0xff,0xef,0x10,0x00}) {
            const auto rom=program({0xb1,std::uint8_t(latch),0x0f,std::uint8_t(opcode),0x0f,5,
                0xb1,0x11,0x20,0x20,3,0xb1,0x22,0x20,0xc7,1,0,0x21,0x20,0xb3,1,0,0x10,0x22});
            const auto original=rom;
            std::ostringstream trace,alternate,quietTrace,legacyTrace;
            u110::ProbeOptions high{2000,1000,1000},low=high;low.muteSenseLow=true;
            auto r=u110::probe(rom,high,trace),l=u110::probe(rom,low,alternate);
            const bool highPin=latch&16;
            const bool branch=(opcode==0x3c)==highPin;
            check(r.address==0x1000 && r.memory.backup[0x100]==(branch?0x22:0x11),"Native JBS/JBC consumes the released-high/driven-low board level");
            check(r.muteBitReads==1 && r.port1Reads==1 && r.port1Latch==latch,"Bit tests do not mutate the port latch");
            check(trace.str()==alternate.str() && r.cpuRegistersSha256==l.cpuRegistersSha256 && r.memory.backup==l.memory.backup,"RMW-only diagnostic cannot override the wired input model");
            high.traceLimit=0;auto q=u110::probe(rom,high,quietTrace);
            check(q.muteBitReads==1 && !q.deviceTraceEvents && q.memory.backup==r.memory.backup && rom==original,"Bounded logging preserves branch and firmware");
            high.modelMuteInput=false;auto old=u110::probe(rom,high,legacyTrace);
            check(old.address==0x0f && old.device=="port1_unresolved_input" && !old.muteBitReads && !old.modelMuteInput,"Previous patch-display profile refuses the sensed bit test");
        }
        for (auto rom:{program({0xb0,0x0f,0x20}),program({0x38,0x0f,0}),program({0x30,0x0f,0}),program({0x3c,0x0e,0})}) {
            std::ostringstream trace;u110::ProbeOptions legacy{2000,1000,100};legacy.modelCardSense=false;auto r=u110::probe(rom,legacy,trace);
            check(r.reason=="unmodeled_device" && !r.muteBitReads,"No generic port byte, other PCM bits or other port is invented");
        }
        std::cout << "PASS: " << checks << " wired ALL MUTE checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
