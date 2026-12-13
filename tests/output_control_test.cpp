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
        using O=u110::OutputControl;using W=O::Write;
        O output;const auto initial=output.stateBytes();
        check(!output.controlKnown && !output.knownRoutes && !output.writes,"No invented power-on routing/control state");
        check(output.write(0x1eff,1)==W::UnsupportedAddress && output.write(0x2000,1)==W::UnsupportedAddress && output.stateBytes()==initial,"CS6 decode boundaries leave neighboring devices alone");
        for (unsigned high=0;high<16;++high) for (unsigned slot=0;slot<8;++slot) {
            for (unsigned value:{0u,1u,0x15u,0x2au,0x3fu,0x40u,0x80u,0xffu}) {
                check(output.write(0x1f00+high*16+slot,value)==W::Accepted && output.routes[slot]==(value&63),"Four wired address pins select each independent route; D6/D7 grounded");
            }
        }
        check(output.knownRoutes==255 && output.routeWrites==1024,"All physical route latches written and counted");
        for (unsigned i=0;i<8;++i) check(output.write(0x1f00+i,i)==W::Accepted,"Independent slot setup");
        for (unsigned i=0;i<8;++i) check(output.routes[i]==i,"No routing-slot alias across A0..A2");
        for (unsigned high=0;high<16;++high) check(output.write(0x1f08+16*high,0xc1)==W::Accepted && output.control==1 && output.controlKnown,"Observed startup control value through its hardware aliases");
        auto before=output.stateBytes();const auto writes=output.writes;
        check(output.write(0x1f08,0)==W::UnsupportedControl && output.write(0x1f08,3)==W::UnsupportedControl,"Unestablished control commands stop explicitly");
        check(output.write(0x1f08,255)==W::UnsupportedControl,"Service all-ones control is also rejected by the default profile");
        for (unsigned index=9;index<16;++index) check(output.write(0x1ff0+index,1)==W::UnsupportedAddress,"Register holes do not become RAM");
        check(output.stateBytes()==before && output.writes==writes,"Unsupported commands cannot mutate controller state");
        const auto rom=program({0xb1,1,0x20,0xc7,1,8,0x1f,0x20,
            0xb1,0xa5,0x20,0xc7,1,0x12,0x1f,0x20,0xb3,1,2,0x1f,0x22});
        const auto original=rom;std::ostringstream trace,quietTrace,oldTrace;
        auto r=u110::probe(rom,{2000,1000,1000},trace);
        check(r.address==0x1f02 && r.operation=="read" && r.device=="memory_mapped_io","CPU readback remains unsupported even for initialized routing latches");
        check(r.outputControl.control==1 && r.outputControl.routes[2]==0x25 && r.outputControl.writes==2,"Actual CPU byte stores retain grounded-bit and address-pin behavior");
        auto q=u110::probe(rom,{2000,1000,0},quietTrace);
        check(q.outputControl.stateBytes()==r.outputControl.stateBytes() && q.cycles==r.cycles && !q.deviceTraceEvents && rom==original,"Quiet logs preserve writes and firmware");
        u110::ProbeOptions old{2000,1000,1000};old.modelOutputControl=false;
        auto prior=u110::probe(rom,old,oldTrace);
        check(prior.address==0x1f08 && prior.operation=="write" && !prior.outputControl.writes && !prior.modelOutputControl,"Historical first-CS6-write checkpoint remains strict");
        std::ostringstream badTrace;
        auto bad=u110::probe(program({0xc7,1,8,0x1f,0}),{2000,1000,0},badTrace);
        check(bad.device=="output_control_command" && !bad.outputControl.writes,"Unknown native control command stops without effect");
        O diagnostic;
        check(diagnostic.write(0x1f08,0,true)==W::Accepted && diagnostic.controlKnown && diagnostic.control==0,"Explicit service profile retains observed zero latch");
        check(diagnostic.write(0x1f08,1,true)==W::Accepted && diagnostic.control==1,"Service profile retains startup latch too");
        check(diagnostic.write(0x1f08,255,true)==W::Accepted && diagnostic.control==63,"Service all-ones bus write respects grounded high data pins");
        const auto diagnosticBefore=diagnostic.stateBytes();
        check(diagnostic.write(0x1f08,2,true)==W::UnsupportedControl && diagnostic.write(0x1f09,0,true)==W::UnsupportedAddress && diagnostic.stateBytes()==diagnosticBefore,"Service observation does not relax other commands or holes");
        u110::ProbeOptions service{2000,1000,0};service.diagnosticOutputGateWrites=true;
        std::ostringstream serviceTrace;
        auto observed=u110::probe(program({0xc7,1,8,0x1f,0,0xb3,1,8,0x1f,0x22}),service,serviceTrace);
        check(observed.outputControl.controlKnown && observed.outputControl.control==0 && observed.outputControl.writes==1 && observed.device=="memory_mapped_io" && observed.operation=="read" && observed.address==0x1f08,"Service CPU stores advance to genuine unsupported read; no invented status");
        std::cout << "PASS: " << checks << " output-controller checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
