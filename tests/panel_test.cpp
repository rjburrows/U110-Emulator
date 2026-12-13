#include "probe.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* why) {++checks;if (!ok) throw std::runtime_error(why);}
}
int main() {
    try {
        using P=u110::PanelInputs;
        P p;
        check(!p.read(0x12ff) && !p.read(0x1400) && p.reads==0,"Scan decode does not overlap LED/PCM windows");
        for (unsigned mask=0;mask<64;++mask) {
            for (unsigned b=0;b<6;++b) p.set(P::Button(b),(mask&(1u<<b))!=0);
            for (unsigned offset=0;offset<256;++offset)
                check(p.read(0x1300+offset)==std::uint8_t(255^mask),"Six independent active-low switches; high unused bits; no address-selected button rows");
        }
        check(p.reads==64*256,"All scan reads counted independently of logging");
        bool rejected=false;try {p.set(P::Button(6),true);} catch (const std::out_of_range&) {rejected=true;}
        check(rejected && p.pressed==63,"Unknown switch cannot change board state");
        u110::Bytes rom(65536,0xfd);
        // Native LDB of the scan input, STB to backup RAM, then unknown I/O read.
        const u110::Bytes code={0xb3,1,0,0x13,0x20,0xc7,1,0,0x21,0x20,0xb3,1,0,0x10,0x20};
        std::copy(code.begin(),code.end(),rom.begin()+0x2080);const auto original=rom;
        std::ostringstream trace,quietTrace,oldTrace;
        auto r=u110::probe(rom,{2000,1000,100},trace);
        check(r.device=="memory_mapped_io" && r.address==0x1000 && r.panel.reads==1,"Native CPU reaches the next strict boundary");
        check(r.memory.backup[0x100]==255 && rom==original,"Native CPU stores physical idle input; firmware unchanged");
        check(trace.str().find("switch_read")!=std::string::npos,"Bounded scan diagnostics");
        auto q=u110::probe(rom,{2000,1000,0},quietTrace);
        check(q.memory.backup==r.memory.backup && q.panel.reads==1 && q.deviceTraceEvents==0 && q.cycles==r.cycles,"Quiet logging preserves machine behavior");
        u110::ProbeOptions old{2000,1000,100};old.modelPanel=false;
        auto prior=u110::probe(rom,old,oldTrace);
        check(prior.address==0x1300 && prior.panel.reads==0 && !prior.modelPanel,"Historical profile supplies no switch value");
        rom[0x2080]=0xc7; // STB to 0x1300 must still stop.
        std::ostringstream writeTrace;auto w=u110::probe(rom,{2000,1000,0},writeTrace);
        check(w.operation=="write" && w.address==0x1300 && w.panel.reads==0,"Read-only scan window rejects writes");
        std::cout << "PASS: " << checks << " panel checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
