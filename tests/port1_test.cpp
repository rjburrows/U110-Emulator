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
        for (unsigned latch=0;latch<256;++latch) for (unsigned mask=0;mask<256;++mask) {
            // Specification: a driven-low mute bit is already fixed. Otherwise
            // AND must clear it or OR must force it; all eight output bits matter.
            check(u110::port1RmwIndependent(0x71,mask,latch)==(!(latch&16) || !(mask&16)),"AND admission obeys mute-pin independence");
            check(u110::port1RmwIndependent(0x91,mask,latch)==(!(latch&16) || bool(mask&16)),"OR admission obeys mute-pin independence");
        }
        for (unsigned opcode:{0x00,0x90,0x92,0xb0,0xb1,0xc4,0xa1})
            check(!u110::port1RmwIndependent(opcode,0xff,0),"Only immediate byte AND/OR supported");
        for (unsigned latch:{0xff,0xef,0x1f,0x00,0x80,0x10}) {
            for (unsigned op:{0x71,0x91}) for (unsigned mask:{0u,0x10u,0xefu,0xffu}) {
                if (!u110::port1RmwIndependent(op,mask,latch)) continue;
                auto rom=program({0xa1,0,0x28,0x18,0xb1,std::uint8_t(latch),0x0f,
                    std::uint8_t(op),std::uint8_t(mask),0x0f,0xf2,0xb3,1,0,0x10,0x22});
                const auto original=rom;
                u110::ProbeOptions high{2000,1000,1000},low=high;low.muteSenseLow=true;
                std::ostringstream ht,lt,qt;
                auto h=u110::probe(rom,high,ht),l=u110::probe(rom,low,lt);
                const unsigned value=op==0x71?(latch&mask):(latch|mask);
                const unsigned psw=value==0?0x8000:(value&0x80?0x4000:0);
                check(h.address==0x1000 && h.port1Reads==1 && h.port1Writes==2 && h.port1Latch==value,"Actual CPU performs guarded RMW and reaches next strict device");
                check(h.memory.backup[0x7fe]==(psw&255) && h.memory.backup[0x7ff]==(psw>>8),"Native PUSHF saves expected N/Z and cleared C/V");
                check(h.cpuRegistersSha256==l.cpuRegistersSha256 && h.memory.backup==l.memory.backup && h.port1Latch==l.port1Latch && ht.str()==lt.str(),"Either sensed voltage produces identical full result, flags and trace");
                high.traceLimit=0;auto q=u110::probe(rom,high,qt);
                check(q.port1Reads==1 && q.deviceTraceEvents==0 && q.memory.backup==h.memory.backup && rom==original,"Quiet logs preserve state and firmware");
            }
        }
        for (auto rom:{program({0xb0,0x0f,0x22}),program({0x91,1,0x0f}),program({0x71,0xff,0x0f}),program({0xa1,1,0,0x20,0x90,0x20,0x0f})}) {
            std::ostringstream trace;u110::ProbeOptions legacy{2000,1000,1000};legacy.modelCardSense=false;auto r=u110::probe(rom,legacy,trace);
            check(r.device=="port1_unresolved_input" && r.address==0x0f && !r.port1Reads && !r.port1Writes,"Raw/uncertain/non-immediate reads supply no fabricated port value");
        }
        auto rom=program({0x91,0x10,0x0f});std::ostringstream trace;
        u110::ProbeOptions old{2000,1000,100};old.modelPort1=false;
        auto stopped=u110::probe(rom,old,trace);
        check(stopped.device=="port1" && !stopped.modelPort1 && !stopped.port1Reads,"Historical profile stops before the read");
        std::cout << "PASS: " << checks << " Port 1 checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
