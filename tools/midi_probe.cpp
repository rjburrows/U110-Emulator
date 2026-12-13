#include "machine.h"
#include "rom_catalog.h"
#include <iostream>
#include <streambuf>
#include <cstdio>
#include <cmath>
#include <cstring>
struct NullBuffer : std::streambuf {int_type overflow(int_type c) override {return traits_type::not_eof(c);}};
int main(int argc,char** argv) {
    try {
        const bool experimental=argc>=3 && std::string(argv[2])=="--experimental-audio";
        if (argc<2 || argc>4 || (argc>=3 && !experimental)) throw std::runtime_error("Usage: u110_midi_probe EXTERNAL_ROM_FOLDER [--experimental-audio [NEW_WAV_FILE]]");
        auto roms=u110::loadRoms(argv[1],u110::catalog());
        std::vector<u110::Bytes> waves;
        for (std::size_t i=1;i<roms.size();++i) waves.push_back(std::move(roms[i].bytes));
        auto mapped=u110::assembleWaves(waves);
        NullBuffer sink;std::ostream trace(&sink);
        u110::ProbeOptions opt;opt.traceLimit=1000000;opt.modelPlayback=experimental;
        u110::Machine machine(roms[0].bytes,opt,trace,&mapped);
        if (!machine.advanceTo(72000000)) throw std::runtime_error("Unexpected startup stop: "+machine.state().device);
        auto before=machine.snapshot();u110::writeResult(std::cout,before);
        std::cout << "{\"type\":\"uart_configuration\",\"baud_register\":" << before.uartBaud << ",\"control\":" << unsigned(before.uartControl) << "}\n";
        trace.rdbuf(std::cout.rdbuf());
        const std::uint8_t on[]={0x90,60,100},off[]={0x80,60,0};
        if (!machine.enqueueMidi(machine.state().cycles,on,3)) throw std::runtime_error("MIDI queue rejected note-on");
        bool running=true;
        std::vector<float> left(experimental?48000*5:0),right(left.size());
        running=experimental?machine.render(left.data(),right.data(),48000,48000):machine.advanceTo(84000000);
        if (running) {
            if (!machine.enqueueMidi(machine.state().cycles,off,3)) throw std::runtime_error("MIDI queue rejected note-off");
            running=experimental?machine.render(left.data()+48000,right.data()+48000,left.size()-48000,48000):machine.advanceTo(96000000);
        }
        if (argc==4) {
            if (!running) throw std::runtime_error("Incomplete render: "+machine.state().device);
            std::vector<std::uint8_t> wav(44+left.size()*4);
            const auto u16=[&](unsigned offset,unsigned value){wav[offset]=value;wav[offset+1]=value>>8;};
            const auto u32=[&](unsigned offset,unsigned value){u16(offset,value);u16(offset+2,value>>16);};
            std::memcpy(wav.data(),"RIFF",4);u32(4,unsigned(wav.size()-8));std::memcpy(wav.data()+8,"WAVEfmt ",8);
            u32(16,16);u16(20,1);u16(22,2);u32(24,48000);u32(28,192000);u16(32,4);u16(34,16);
            std::memcpy(wav.data()+36,"data",4);u32(40,unsigned(wav.size()-44));
            double energy=0,tail=0;float peak=0;
            for (std::size_t i=0;i<left.size();++i) {
                peak=std::max(peak,std::abs(left[i]));energy+=left[i]*left[i];if(i>=192000) tail+=left[i]*left[i];
                for (unsigned ch=0;ch<2;++ch) u16(unsigned(44+i*4+ch*2),unsigned(std::int16_t(std::lround(std::clamp(ch?right[i]:left[i],-1.f,1.f)*32767))));
            }
            auto* file=std::fopen(argv[3],"wx");if(!file) throw std::runtime_error("Cannot create new WAV");
            const bool written=std::fwrite(wav.data(),1,wav.size(),file)==wav.size();const bool closed=std::fclose(file)==0;
            if(!written || !closed) throw std::runtime_error("WAV write failed");
            std::cout << "{\"type\":\"audio_metrics\",\"peak\":" << peak << ",\"rms\":" << std::sqrt(energy/left.size()) << ",\"last_second_rms\":" << std::sqrt(tail/48000) << "}\n";
        }
        u110::writeResult(std::cout,machine.snapshot());
        return running?0:3;
    } catch (const std::exception& e) {std::cerr << e.what() << '\n';return 1;}
}
