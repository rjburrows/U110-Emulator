#include "probe.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* why) {++checks;if (!ok) throw std::runtime_error(why);}
void word(u110::PcmInit& p,unsigned address,unsigned value) {
    check(p.write(address,value&255)==u110::PcmInit::Write::Accepted,"Low word lane accepted");
    check(p.write(address+1,value>>8)==u110::PcmInit::Write::Accepted,"High word lane accepted");
}
u110::PcmInit idle(unsigned logical) {
    u110::PcmInit p;word(p,0x143e,0);
    word(p,0x1400,0);word(p,0x1404,(logical>>18)<<10);word(p,0x1408,0);
    const auto start=std::uint32_t(((logical-2)&0x3ffffu)<<14);
    word(p,0x1410,start&65535);word(p,0x1414,start>>16);
    word(p,0x1422,0);word(p,0x142a,0);return p;
}
}
int main() {
    try {
        using R=u110::PcmRomRead;using S=R::Status;
        constexpr unsigned physical[]={0,5,4,6,1,2,3,8,10,13,9,7,11,12,16,14,15,17,18};
        for (unsigned bit=0;bit<19;++bit) check(R::dumpOffset(1u<<bit)==(1u<<physical[bit]),"Address wiring basis from external/internal line table");
        constexpr unsigned dataBits[]={2,7,6,4,1,3,0,5};
        for (unsigned bit=0;bit<8;++bit) check(R::logicalData(1u<<bit)==(1u<<dataBits[bit]),"Data wiring basis");
        u110::Bytes waves(0x400000,0);
        for (unsigned addr:{0u,1u,2u,0x1050u,0x3ffffu,0x40000u,0x7ffffu,0x100000u,0x200000u,0x37ffffu}) {
            auto p=idle(addr);R r;
            const auto dump=(addr&0x300000)|R::dumpOffset(addr&0x7ffff);
            waves[dump]=0x35;const auto before=p.stateBytes();
            check(r.read(0x1402,p,&waves)==S::Accepted && r.lastAddress==addr && r.lastDumpAddress==dump && r.lastValue==0x4e,"Internal ROM boundary/bank/start transfer");
            check(r.read(0x1402,p,&waves)==S::Accepted && r.reads==2 && p.stateBytes()==before,"Reads do not advance or mutate PCM register latches");
        }
        auto p=idle(0x1050);R r;
        check(r.read(0x1403,p,&waves)==S::Unsupported && r.reads==0,"No invented high-lane or generic register readback");
        check(r.read(0x1402,p,nullptr)==S::MissingWaves,"Missing external ROM bytes rejected");
        auto shortWaves=waves;shortWaves.pop_back();
        check(r.read(0x1402,p,&shortWaves)==S::MissingWaves,"Incomplete wave map rejected");
        auto card=idle(0x80000);
        check(r.read(0x1402,card,&waves)==S::CardWindow && r.reads==0,"Reserved card placeholder cannot masquerade as a ROM");
        for(unsigned slot=0;slot<4;++slot) {
            const auto header=0x837c0u+slot*0x100000u;
            const auto probe=idle(header);
            R empty;
            check(empty.read(0x1402,probe,&waves,true)==S::CardWindow,"A card header requires an identified empty-slot probe");
            check(empty.read(0x1402,probe,&waves,false,true)==S::CardWindow,"Historical card header read stays strict");
            check(empty.read(0x1402,probe,&waves,true,true)==S::Accepted &&
                  empty.lastAddress==header && empty.lastValue==0xff && empty.reads==1,
                  "An empty-slot probe returns no header in each supported socket");
            check(empty.read(0x1402,idle(header+1),&waves,true,true)==S::CardWindow,
                  "Adjacent card data is outside the empty-header probe");
        }
        auto unknown=p;unknown.parameterKnown[0]&=~0x100;
        check(r.read(0x1402,unknown,&waves)==S::Uninitialized,"Unwritten address lane remains unknown");
        unknown=p;unknown.enableKnown=0;
        check(r.read(0x1402,unknown,&waves)==S::Uninitialized,"Unknown enable mask not assumed idle");
        auto active=p;active.enableBytes[0]=1;
        check(r.read(0x1402,active,&waves)==S::ActiveVoice,"Running voices require a real engine");
        check(r.read(0x1402,active,&waves,true)==S::ActiveVoice,"Reserved voice-zero transfer refuses an active voice zero");
        active=p;active.enableBytes[0]=2;check(r.read(0x1402,active,&waves,true)==S::Accepted,"Native reserved-voice transfer can coexist with other sounding voices");
        for (unsigned selector:{1u,31u,32u,33u}) {
            auto special=p;word(special,0x143e,selector);
            check(r.read(0x1402,special,&waves)==S::Uninitialized,"Only established voice-zero table-transfer context allowed");
            check(r.read(0x1402,special,&waves,true)==(selector<32?S::Accepted:S::Uninitialized),"Native transfer tolerates interrupt selector changes but rejects special selectors");
        }
        auto interrupted=p;word(interrupted,0x143e,3);word(interrupted,0x1408,0x3551);
        word(interrupted,0x140c,0xc3c1);word(interrupted,0x1418,0x60ef);
        check(r.read(0x1402,interrupted,&waves,true)==S::Accepted && r.lastAddress==0x1050,"Native interrupt frequency/envelope writes preserve known table address and bank latches");
        word(interrupted,0x1410,0x8000);
        check(r.read(0x1402,interrupted,&waves,true)==S::Unsupported,"Another voice overwriting table address remains unsupported");
        interrupted=p;word(interrupted,0x143e,3);word(interrupted,0x1404,0);
        check(r.read(0x1402,interrupted,&waves,true)==S::Unsupported,"Even equal bank data from another voice does not establish a table transfer");
        interrupted=p;interrupted.parameterBusKnown&=~0x100;
        check(r.read(0x1402,interrupted,&waves,true)==S::Uninitialized,"Unknown shared address lane rejected");
        auto moving=p;word(moving,0x1408,1);
        check(r.read(0x1402,moving,&waves)==S::Unsupported,"Nonzero step cannot become static ROM read");
        check(r.read(0x1402,moving,&waves,true)==S::Accepted && r.lastAddress==0x1050,"Native disabled voice-zero table transfer may retain the service sound-test pitch");
        moving.enableBytes[0]=1;
        check(r.read(0x1402,moving,&waves,true)==S::ActiveVoice,"Retained pitch never permits a table read from active voice zero");
        moving=p;word(moving,0x1404,0xc000);
        check(r.read(0x1402,moving,&waves)==S::Unsupported,"Loop/mode bits outside idle profile rejected");
        // Exercise actual CPU word stores and the bus read, rather than only the helper.
        u110::Bytes rom(65536,0xfd);std::size_t at=0x2080;
        const auto emitWord=[&](unsigned a,unsigned v) {
            for (auto b:u110::Bytes{0xa1,std::uint8_t(v),std::uint8_t(v>>8),0x20,0xc3,1,std::uint8_t(a),std::uint8_t(a>>8),0x20}) rom[at++]=b;
        };
        emitWord(0x143e,0);emitWord(0x1400,0);emitWord(0x1404,0);emitWord(0x1408,0);
        emitWord(0x1410,0x8000);emitWord(0x1414,0x413);emitWord(0x1422,0);emitWord(0x142a,0);
        for (auto b:u110::Bytes{0xb3,1,2,0x14,0x22,0xc7,1,0,0x21,0x22,0xb3,1,3,0x14,0x22}) rom[at++]=b;
        waves[R::dumpOffset(0x1050)]=0x35;const auto original=rom;
        std::ostringstream trace,quietTrace,oldTrace;
        auto result=u110::probe(rom,{10000,1000,1000},trace,&waves);
        check(result.address==0x1403 && result.device=="pcm_register_read" && result.waveRead.reads==1 && result.memory.backup[0x100]==0x4e,"Native CPU copies ROM data then stops at unsupported adjacent port");
        auto quiet=u110::probe(rom,{10000,1000,0},quietTrace,&waves);
        check(quiet.memory.backup==result.memory.backup && quiet.waveRead.dataFingerprint==result.waveRead.dataFingerprint && quiet.deviceTraceEvents==0 && rom==original,"Logging does not affect reads or firmware");
        u110::ProbeOptions old{10000,1000,1000};old.modelWaveRead=false;
        auto stopped=u110::probe(rom,old,oldTrace,&waves);
        check(stopped.address==0x1402 && stopped.waveRead.reads==0 && !stopped.modelWaveRead,"Historical profile remains strict at first ROM read");
        check(trace.str().find("\"wave_address\":4176")!=std::string::npos && trace.str().find("\"last_value\"")==std::string::npos,"Trace records locations and fingerprint without distributing ROM bytes");
        std::cout << "PASS: " << checks << " wave ROM checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
