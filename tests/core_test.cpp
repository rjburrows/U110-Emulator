#include "roms.h"
#include "hash.h"
#include "probe.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <chrono>

namespace {
unsigned checks=0;
void require(bool ok,const char* message) {++checks;if (!ok) throw std::runtime_error(message);}
template<class F> void rejects(F f,const std::string& message) {
    ++checks;
    try {f();} catch (const std::runtime_error& e) {
        if (std::string(e.what()).find(message)!=std::string::npos) return;
        throw;
    }
    throw std::runtime_error("Expected rejection: "+message);
}
struct Temp {
    std::filesystem::path dir=std::filesystem::temp_directory_path()/std::filesystem::path("u110-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp(){if (!std::filesystem::create_directory(dir)) throw std::runtime_error("Cannot create fixture directory");}
    ~Temp(){std::error_code ec;std::filesystem::remove_all(dir,ec);}
    void put(const std::string& name,const u110::Bytes& bytes) {
        std::ofstream f(dir/name,std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        if (!f) throw std::runtime_error("Fixture write failed");
    }
};
u110::Bytes program(std::initializer_list<std::uint8_t> code) {
    u110::Bytes rom(65536,0xfd);
    std::copy(code.begin(),code.end(),rom.begin()+0x2080);
    return rom;
}
}
int main() {
    try {
        require(u110::sha256({})=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","SHA-256 empty");
        require(u110::sha256({'a','b','c'})=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA-256 abc");
        require(u110::sha256(u110::Bytes(1000000,'a'))=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0","SHA-256 multi-block");
        Temp t;
        const u110::Bytes content={1,2,3,4};
        const std::vector<u110::RomSpec> specs={{"firmware","expected.bin",4,u110::sha256(content)}};
        rejects([&]{u110::loadRoms(t.dir,specs);},"Missing required ROM");
        t.put("renamed.BIN",content);
        t.put("unrelated.rom",u110::Bytes(0x80001,0));
        auto loaded=u110::loadRoms(t.dir,specs);
        require(loaded.size()==1 && loaded[0].bytes==content,"Identify renamed ROM by content");
        t.put("duplicate.bin",content);
        rejects([&]{u110::loadRoms(t.dir,specs);},"Duplicate ROM");
        std::filesystem::remove(t.dir/"duplicate.bin");
        t.put("expected.bin",{1,2,3});
        rejects([&]{u110::loadRoms(t.dir,specs);},"Wrong size");
        t.put("expected.bin",{4,3,2,1});
        rejects([&]{u110::loadRoms(t.dir,specs);},"SHA-256 mismatch");
        rejects([&]{u110::readBounded(t.dir/"expected.bin",3);},"size limit");
        rejects([&]{u110::readBounded(t.dir/"absent.bin",10);},"Not a regular file");
        rejects([&]{u110::loadRoms(t.dir/"absent",specs);},"directory does not exist");
        rejects([&]{u110::validateRom(specs[0],{0,0,0,0});},"SHA-256 mismatch");
        std::vector<u110::Bytes> waves;
        for (unsigned i=0;i<4;++i) waves.emplace_back(0x80000,std::uint8_t(i+1));
        auto mapped=u110::assembleWaves(waves);
        require(mapped.size()==0x400000,"Wave address-space size");
        for (unsigned i=0;i<4;++i) {
            require(mapped[i*0x100000]==i+1 && mapped[i*0x100000+0x7ffff]==i+1,"Wave ROM boundary");
            require(mapped[i*0x100000+0x80000]==0xff && mapped[i*0x100000+0xfffff]==0xff,"Reserved card slot boundary");
        }
        rejects([&]{u110::assembleWaves({waves[0]});},"Four internal");
        waves[0].pop_back();
        rejects([&]{u110::assembleWaves(waves);},"512 KiB");

        std::ostringstream a,b;
        u110::ProbeOptions options{120,100,2};
        const auto loop=program({0x27,0xfe}); // SJMP -2: one instruction, 24 oscillator ticks
        const auto r1=u110::probe(loop,options,a);
        const auto r2=u110::probe(loop,options,b);
        require(a.str()==b.str(),"Fresh instances produce deterministic traces");
        require(r1.reason=="cycle_budget" && r1.cycles==120 && r1.instructions==5,"Oscillator budget and reset entry");
        require(r1.traceEvents==2 && r2.pc==0x2080,"Bounded instruction trace");
        options.cycles=121;
        std::ostringstream overshoot;
        require(u110::probe(loop,options,overshoot).cycles==144,"Finish instruction at cycle boundary");
        options={1000,2,0};
        std::ostringstream budget;
        auto limited=u110::probe(loop,options,budget);
        require(limited.reason=="instruction_budget" && limited.instructions==2 && limited.traceEvents==0,"Instruction limit independent of trace");
        const auto write=program({0xc7,0x01,0x00,0x12,0x00}); // STB R0, 0x1200[0]
        const auto unchanged=write;
        std::ostringstream io;
        auto stopped=u110::probe(write,{120,100,100,false},io);
        require(stopped.reason=="unmodeled_device" && stopped.operation=="write" && stopped.address==0x1200 && stopped.pc==0x2080 && stopped.value==0,"Strict MMIO stop with triggering PC/value");
        require(write==unchanged,"Probe never patches firmware");
        u110::PanelLeds leds;
        require(!leds.initialized && leds.writes==0,"LED state unknown before first write");
        require(!leds.write(0x11ff,0) && !leds.write(0x1300,0),"LED decode boundaries do not overlap LCD/switch scan");
        require(leds.write(0x1200,0xff) && leds.latch==3 && !leds.partOn() && !leds.editOn(),"LED FF turns both indicators off");
        require(leds.write(0x12ff,0xfe) && leds.partOn() && !leds.editOn(),"Part indicator active-low and mirrored write");
        require(leds.write(0x1280,0xfd) && !leds.partOn() && leds.editOn(),"Edit indicator active-low");
        require(leds.write(0x1201,0xfc) && leds.partOn() && leds.editOn() && leds.writes==4,"Only two connected bits drive LEDs");
        std::ostringstream ledTrace,ledTraceAgain;
        auto ledProgram=program({0xb1,0xfe,0x20,0xc7,0x01,0x7f,0x12,0x20,0xb3,0x01,0x00,0x11,0x22});
        auto ledResult=u110::probe(ledProgram,{1000,100,100},ledTrace);
        u110::probe(ledProgram,{1000,100,100},ledTraceAgain);
        require(ledResult.reason=="unmodeled_device" && ledResult.address==0x1100 && ledResult.leds.writes==1 && ledResult.leds.partOn(),"LED write advances original execution to strict next device");
        require(ledTrace.str()==ledTraceAgain.str(),"LED traces and per-instance state are deterministic");
        std::ostringstream ledRead;
        auto ledReadResult=u110::probe(program({0xb3,0x01,0x00,0x12,0x22}),{1000,100,100},ledRead);
        require(ledReadResult.reason=="unmodeled_device" && ledReadResult.operation=="read" && ledReadResult.address==0x1200,"LED write latch does not invent readback");
        std::ostringstream noTrace;
        auto silent=u110::probe(ledProgram,{1000,100,0},noTrace);
        require(silent.leds.writes==1 && silent.deviceTraceEvents==0 && silent.traceEvents==0 && noTrace.str().find("\"type\":\"led_write\"")==std::string::npos,"Trace limit bounds device events without changing latch operation");
        std::ostringstream read;
        auto rs=u110::probe(program({0xb3,0x01,0x00,0x11,0x20}),{120,100,100},read);
        require(rs.reason=="unmodeled_device" && rs.operation=="read" && rs.address==0x1100,"Strict MMIO read");
        std::ostringstream romWrite;
        auto rw=u110::probe(program({0xc7,0x01,0x00,0x40,0x00}),{120,100,100},romWrite);
        require(rw.reason=="write_to_rom" && rw.address==0x4000,"Reject ROM writes");
        std::ostringstream port;
        auto ps=u110::probe(program({0xb1,0x55,0x0f}),{120,100,100,false},port); // LDB #0x55,P1
        require(ps.reason=="unmodeled_device" && ps.device=="port1" && ps.value==0x55,"Historical Stage 0 stops on Port 1");
        std::ostringstream pcmPins;
        auto pins=u110::probe(program({0xb1,0x55,0x0f,0xb3,0x01,0x00,0x14,0x22}),{1000,100,100},pcmPins);
        require(pins.port1Writes==1 && pins.port1Latch==0x55 && pins.reason=="unmodeled_device" && pins.address==0x1400,"PCM control pins retained; mapped sound-chip access still strict");
        std::ostringstream port2;
        auto bankRead=u110::probe(program({0x71,0x7f,0x10}),{1000,100,100,true,false},port2);
        require(bankRead.reason=="unmodeled_device" && bankRead.device=="port2" && bankRead.operation=="read","Bank-select read-modify-write stops before unknown input levels");
        u110::BootMemory bank;
        require(bank.programBank() && !bank.read(0xe000) && !bank.write(0xe000,3),"Reset selects upper program ROM; writes refused");
        require(!bank.read(0x20ff) && !bank.write(0x20ff,3) && !bank.read(0x4000),"Backup RAM decode excludes program boundaries");
        require(bank.write(0x2100,0x12) && bank.write(0x3fff,0x34),"Backup SRAM window boundaries");
        bank.setPort2(0x41);
        require(!bank.programBank() && bank.read(0xe000)==0 && bank.read(0xffff)==0,"External SRAM enabled by low P2.7");
        require(bank.write(0xe000,0x56) && bank.write(0xffff,0x78),"External SRAM window boundaries");
        require(bank.read(0x2100)==0x12 && bank.read(0x3fff)==0x34 && bank.backup[0x100]==0x12 && bank.external[0]==0x56,"CS8 and CS9 are independent chips with correct address offsets");
        bank.setPort2(0xff);
        require(bank.port2==0xe1 && !bank.read(0xe000) && !bank.write(0xffff,0),"Port output mask and ROM bank protection");
        bank.setPort2(0x41);
        require(bank.read(0xe000)==0x56 && bank.read(0xffff)==0x78 && bank.backup[0]==0,"Bank switching retains both chips; hidden backup bytes not aliased");
        require(u110::port2RmwIndependent(0x71,0x7f,0xc3,0xd3),"Bank-clear RMW independent of floating input");
        require(u110::port2RmwIndependent(0x91,0x80,0x43,0x53),"Bank-set RMW independent of floating input");
        require(!u110::port2RmwIndependent(0x71,0x10,0xc3,0xd3),"Reject RMW whose zero flag observes the floating input");
        require(!u110::port2RmwIndependent(0xb0,0,0xc3,0xd3),"Reject non-RMW reads with unknown input");
        std::ostringstream unsafeTrace;
        auto unsafe=u110::probe(program({0x71,0x10,0x10}),{1000,100,100},unsafeTrace);
        require(unsafe.reason=="unmodeled_device" && unsafe.device=="port2_unresolved_input" && unsafe.port2Writes==0,"CPU refuses uncertainty-sensitive RMW before side effects");
        std::ostringstream plainTrace;
        auto plain=u110::probe(program({0xb0,0x10,0x20}),{1000,100,100},plainTrace);
        require(plain.reason=="unmodeled_device" && plain.device=="port2_unresolved_input","Raw Port 2 reads remain strict");
        auto banking=program({0xb1,0x41,0x10,0xb1,0x5a,0x20,0xc7,0x01,0x00,0xe0,0x20,
                              0x91,0x80,0x10,0xb3,0x01,0x00,0xe0,0x22,0xc7,0x01,0x00,0x21,0x22,
                              0x71,0x7f,0x10,0xb3,0x01,0x00,0xe0,0x22,0xc7,0x01,0x01,0x21,0x22,
                              0xb3,0x01,0x00,0x11,0x22});
        banking[0xe000]=0xa7;
        const auto originalBanking=banking;
        std::ostringstream bankLowTrace,bankHighTrace;
        auto lowResult=u110::probe(banking,{10000,1000,1000,true,true,false},bankLowTrace);
        auto highResult=u110::probe(banking,{10000,1000,1000,true,true,true},bankHighTrace);
        require(lowResult.reason=="unmodeled_device" && lowResult.address==0x1100 && lowResult.memory.backup[0x100]==0xa7 && lowResult.memory.backup[0x101]==0x5a,"CPU reads ROM/RAM from live bank and copies results into separate backup SRAM");
        require(lowResult.memory.externalWrites==1 && lowResult.memory.external[0]==0x5a && lowResult.port2Writes==3 && !lowResult.memory.programBank(),"CPU bank output events update the actual bus mapping");
        require(bankLowTrace.str()==bankHighTrace.str() && lowResult.memory.backup==highResult.memory.backup && banking==originalBanking,"Both floating input levels converge; firmware remains unpatched");
        std::ostringstream ramExecution;
        auto ramCode=program({0xb1,0x41,0x10,0xb1,0xfd,0x20,0xc7,0x01,0x00,0xe0,0x20,0xe7,0x72,0xbf});
        // LJMP at 0x208b jumps to E000. First RAM byte is NOP, next is opcode 00.
        auto executing=u110::probe(ramCode,{500,100,100},ramExecution);
        require(executing.instructions>4 && ramExecution.str().find("\"pc\":57344")!=std::string::npos,"Instruction fetch uses selected RAM bank, not hidden ROM bytes");
        std::ostringstream unknown;
        auto initial=u110::probe(loop,{24,100,100},unknown);
        require(!initial.leds.initialized && initial.port1Writes==0 && unknown.str().find("\"part_on\":null")!=std::string::npos,"Unknown LED power-up state preserved in summaries");
        std::ostringstream invalid;
        auto bad=u110::probe(program({0x0b}),{120,100,100},invalid);
        require(bad.reason=="unsupported_opcode","Unsupported decoder dispatch cannot hang");
        rejects([&]{std::ostringstream o;u110::probe({},options,o);},"64 KiB");
        require(u110::jsonString("a\n\"\\")=="\"a\\u000a\\\"\\\\\"","JSON escaping");
        std::cout << "PASS: " << checks << " checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
