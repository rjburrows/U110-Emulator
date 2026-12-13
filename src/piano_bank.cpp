#include "piano_bank.h"
#include <sstream>
#include <stdexcept>
namespace u110 {
namespace {struct NullBuffer:std::streambuf {int_type overflow(int_type c) override{return traits_type::not_eof(c);}};}
PianoBuild buildPiano(const Bytes& firmware,const Bytes& raw) {
    if(firmware.size()!=65536 || raw.size()!=0x400000) throw std::invalid_argument("Piano needs validated firmware and the complete wave map");
    NullBuffer buffer;std::ostream trace(&buffer);ProbeOptions opt;opt.traceLimit=0;opt.modelPlayback=true;opt.captureVoiceStarts=true;
    std::unique_ptr<Machine> machine;
    PianoBuild build;build.bank=std::make_unique<PianoBank>();
    auto& bank=*build.bank;bank.decodedWaves.resize(0x400000,0xff);
    for(unsigned b=0;b<4;++b) for(unsigned a=0;a<0x80000;++a)
        bank.decodedWaves[b*0x100000+a]=PcmRomRead::logicalData(raw[b*0x100000+PcmRomRead::dumpOffset(a)]);
    for(unsigned key=0;key<128;++key) {
        // Research envelope leaves old voices occupied. Interrogate bounded
        // eight-key batches from genuine cold boots; never patch native status.
        if(key%8==0) {
            machine=std::make_unique<Machine>(firmware,opt,trace,&raw);
            if(!machine->advanceTo(72000000)) throw std::runtime_error("Piano startup: "+machine->state().device);
            if(!key) build.boot=machine->snapshot();
        }
        VoiceStart start;while(machine->takeVoiceStart(start)) {}
        const std::uint8_t on[]={0x90,std::uint8_t(key),100},off[]={0x80,std::uint8_t(key),0};
        if(!machine->enqueueMidi(machine->state().cycles,on,3) || !machine->advanceTo(machine->state().cycles+120000))
            throw std::runtime_error("Piano key "+std::to_string(key)+": "+machine->state().device);
        auto& plan=bank.keys[key][0];
        while(machine->takeVoiceStart(start)) {
            if(plan.count==2) throw std::runtime_error("Piano has more than two partials");
            plan.partials[plan.count++]=start;
        }

        if(!machine->enqueueMidi(machine->state().cycles,off,3) || !machine->advanceTo(machine->state().cycles+120000))
            throw std::runtime_error("Piano note-off: "+machine->state().device);
    }
    for(unsigned key=21;key<=108;++key) if(!bank.keys[key][0].count) throw std::runtime_error("Piano keyboard map incomplete");
    return build;
}
}
