#include "mcs96_cpu.h"
#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
unsigned checks=0;
void check(bool value,const char* reason) {++checks;if(!value) throw std::runtime_error(reason);}
void run(unsigned memory,unsigned source,unsigned mode,bool alias=false) {
    Mcs96Cpu cpu;std::vector<std::uint8_t> rom(65536,0xfd);
    const unsigned destination=alias?0x44:0x4a;
    std::vector<std::uint8_t> code{0x5f};unsigned base=0,address=0;
    if(mode==0) {code.insert(code.end(),{0x49,0xc6,0xaf});base=200;address=0xb08e;}
    if(mode==1) {code.insert(code.end(),{0x48,0xfe});base=0x4002;address=0x4000;}
    if(mode==2) {code.insert(code.end(),{0x49,0x20,0x00});base=0xffff;address=0x001f;}
    if(mode==3) {code.insert(code.end(),{0x01,0x00,0x40});address=0x4000;}
    code.push_back(0x44);code.push_back(std::uint8_t(destination));
    const auto end=std::uint16_t(0x2080+code.size());code.insert(code.end(),{0x27,0xfe});
    std::copy(code.begin(),code.end(),rom.begin()+0x2080);
    unsigned reads=0;cpu.busRead8=[&](std::uint16_t a){if(a==address){++reads;return std::uint8_t(memory);}return rom[a];};
    cpu.busWrite8=[](std::uint16_t,std::uint8_t){throw std::runtime_error("Unexpected CPU bus write");};
    cpu.reset();cpu.regFile[0x44]=std::uint8_t(source);cpu.regFile[0x45]=0x55;
    cpu.regFile[0x48]=std::uint8_t(base);cpu.regFile[0x49]=std::uint8_t(base>>8);
    if(mode==2) cpu.regFile[address]=std::uint8_t(memory);
    bool done=false;cpu.onFetch=[&](std::uint16_t pc){if(pc==end)done=true;};
    while(!done && cpu.totalCycles()<2000) cpu.run(1);
    check(done,"MULUB advances to the following instruction");
    const auto product=unsigned(cpu.regFile[destination])|(unsigned(cpu.regFile[destination+1])<<8);
    check(product==memory*source,"Indexed MULUB retains and multiplies both unsigned byte operands");
    check(reads==(mode==2?0u:1u),"Indexed MULUB performs one source read, including register-space wrap");
    check((unsigned(cpu.regFile[0x48])|(unsigned(cpu.regFile[0x49])<<8))==base,"Indexed addressing does not auto-increment the base register");
    if(!alias) check(cpu.regFile[0x44]==source && cpu.regFile[0x45]==0x55,"Separate source word is preserved");
}
}
int main(){try {
    for(unsigned mode=0;mode<4;++mode) for(unsigned a:{0u,1u,2u,90u,127u,128u,200u,255u})
        for(unsigned b:{0u,1u,2u,101u,127u,128u,255u}) {run(a,b,mode);run(a,b,mode,true);}
    std::cout << "PASS: " << checks << " indexed multiply checks, including the firmware 101 x 90 case\n";
}catch(const std::exception& e){std::cerr << "FAIL: " << e.what() << '\n';return 1;}}
