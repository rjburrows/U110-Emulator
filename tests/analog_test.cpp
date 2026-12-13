#include "analog_inputs.h"
#include "probe.h"
#include "mcs96_cpu.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void require(bool ok,const char* why) {++checks;if (!ok) throw std::runtime_error(why);}
u110::Bytes program(unsigned channel) {
    u110::Bytes rom(65536,0xfd);
    const u110::Bytes code={0xa1,0,0x28,0x18,0xb1,2,8,0xfb,0xb1,std::uint8_t(8|channel),2,0x27,0xfe};
    const u110::Bytes handler={0xa0,2,0x22,0xc3,1,0,0x21,0x22,0xb1,0x5a,0x20,0xc7,1,2,0x21,0x20,0xf0};
    std::copy(code.begin(),code.end(),rom.begin()+0x2080);
    std::copy(handler.begin(),handler.end(),rom.begin()+0x4000);
    rom[0x2002]=0;rom[0x2003]=0x40;return rom;
}
}
int main() {
    try {
        using A=u110::AnalogInputs;
        A a;
        require(a.samples==0 && a.sample(0)==614,"Nominal 3 V battery, 5 V reference, ten-bit ideal quantization");
        require(A(0).sample(0)==0 && A(2500).sample(0)==512 && A(5000).sample(0)==1023,"Endpoint and midpoint quantization");
        require(A(2000).sample(0)==409 && A(4999).sample(0)==1023,"No fixed battery-good status substitute");
        for (unsigned c=1;c<8;++c) require(a.sample(c)==0,"Other analog pins physically grounded");
        require(a.samples==8 && a.lastChannel==7 && a.lastSample==0,"Sample diagnostic accounting");
        bool invalid=false;try {A bad(5001);} catch (const std::invalid_argument&) {invalid=true;}
        require(invalid,"Out-of-reference battery input rejected");
        invalid=false;try {a.sample(8);} catch (const std::out_of_range&) {invalid=true;}
        require(invalid && a.samples==8,"Invalid channel cannot alias a physical pin");
        // Observe the compiled CPU's deadline, not a duplicated timing model.
        Mcs96Cpu cpu;u110::Bytes rom(65536,0xfd);rom[0x2080]=0xb1;rom[0x2081]=8;rom[0x2082]=2;
        cpu.busRead8=[&](std::uint16_t x){return rom[x];};cpu.reset();
        unsigned calls=0;std::uint64_t started=0;
        cpu.analogInputCb=[&](unsigned c){require(c==0,"CPU command channel decode");++calls;started=cpu.totalCycles();return std::uint16_t(614);};
        while (!calls) cpu.run(1);
        const auto deadline=cpu.ad_done;
        require(deadline==started+264 && (cpu.ad_result&8),"88 CPU states become 264 oscillator periods; conversion busy");
        while (cpu.totalCycles()<deadline) {
            require((cpu.ad_result&8)!=0,"Busy retained before deadline");cpu.run(1);
        }
        cpu.run(1);
        require(cpu.ad_done==0 && !(cpu.ad_result&8) && (cpu.ad_result>>6)==614 && calls==1,"Busy clears at conversion completion without resampling");
        cpu.reset();require(cpu.ad_done==0 && cpu.ad_result==0,"Reset clears unfinished/previous ADC state");
        for (unsigned channel=0;channel<8;++channel) {
            const auto image=program(channel),original=image;
            std::ostringstream trace,quietTrace;
            auto r=u110::probe(image,{2000,1000,1000},trace);
            const unsigned expected=(channel==0?614:0)*64+channel;
            require(r.reason=="cycle_budget" && r.memory.backup[0x102]==0x5a,"Native ADC completion dispatches the real level-1 vector and returns");
            require(r.memory.backup[0x100]==(expected&255) && r.memory.backup[0x101]==(expected>>8),"Native AD_RESULT word packing, channel and cleared busy bit");
            require(r.analog.samples==1 && r.analog.lastChannel==channel && image==original,"One physical input sample per command; no firmware patch");
            auto quiet=u110::probe(image,{2000,1000,0},quietTrace);
            require(quiet.memory.backup==r.memory.backup && quiet.analog.samples==1 && quiet.deviceTraceEvents==0,"Bounded logs do not change conversions/interrupts");
        }
        auto image=program(0);std::ostringstream stopped;
        u110::ProbeOptions old{2000,1000,1000};old.modelAnalog=false;
        auto legacy=u110::probe(image,old,stopped);
        require(legacy.device=="adc" && legacy.operation=="convert" && legacy.address==0 && legacy.analog.samples==0,"Historical profile stops before supplying an analog value");
        std::cout << "PASS: " << checks << " analog/ADC checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
