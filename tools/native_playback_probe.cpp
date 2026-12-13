#include "machine.h"
#include "rom_catalog.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <streambuf>
#include <string_view>

namespace {
struct NullBuffer:std::streambuf {int_type overflow(int_type c) override{return traits_type::not_eof(c);}};
unsigned number(const char* text) {
    unsigned n=0;const std::string_view s(text);const auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    if(r.ec!=std::errc{} || r.ptr!=s.data()+s.size()) throw std::runtime_error("Invalid integer option");return n;
}
void require(bool value,const char* reason) {if(!value) throw std::runtime_error(reason);}
double pitch(const std::vector<float>& audio,unsigned rate,double expected) {
    std::vector<double> window;const unsigned begin=rate/10,end=begin+rate/2;
    for(unsigned i=begin;i<end;i+=4) window.push_back(audio[i]*(0.5-0.5*std::cos(2*3.141592653589793*(i-begin)/(end-begin))));
    double measured=0,best=0;
    for(unsigned step=0;step<=600;++step) {
        const auto hz=expected*(0.85+step*0.0005),coefficient=2*std::cos(2*3.141592653589793*hz/(rate/4.));
        double previous=0,older=0;
        for(auto sample:window) {const double next=sample+coefficient*previous-older;older=previous;previous=next;}
        const double energy=previous*previous+older*older-coefficient*previous*older;
        if(energy>best) {best=energy;measured=hz;}
    }
    require(best>1,"Piano fundamental not measurable");return measured;
}
void midi(u110::Machine& m,unsigned status,unsigned key,unsigned value) {
    const std::uint8_t bytes[]={std::uint8_t(status),std::uint8_t(key),std::uint8_t(value)};
    require(m.enqueueMidi(m.state().cycles,bytes,3),"Native MIDI enqueue failed");
}
float render(u110::Machine& m,unsigned n,unsigned rate,std::vector<float>* capture=nullptr) {
    float left[512]{},right[512]{};float peak=0;
    while(n) {
        const unsigned count=std::min(n,512u);require(m.render(left,right,count,rate),"Native render stopped");n-=count;
        for(unsigned i=0;i<count;++i) {require(std::isfinite(left[i]) && left[i]==right[i],"Native output must be finite dual mono");peak=std::max(peak,std::abs(left[i]));}
        if(capture) capture->insert(capture->end(),left,left+count);
    }
    return peak;
}
std::uint32_t starts(u110::Machine& m,unsigned& count) {
    std::uint32_t mask=0;u110::VoiceStart s;count=0;
    while(m.takeVoiceStart(s)) {require(s.voice<32,"Voice selector outside hardware range");mask|=1u<<s.voice;++count;}
    return mask;
}
}
int main(int argc,char** argv) {try {
    require(argc>=2,"Usage: u110_native_playback_probe ROM_FOLDER [--frame-hz 32000|34000] [--host-rate 44100|48000|96000] [--repeats 1..128]");
    unsigned frames=32000,rate=48000,repeats=64;
    for(int a=2;a<argc;a+=2) {
        require(a+1<argc,"Missing option value");const std::string_view option=argv[a];const auto value=number(argv[a+1]);
        if(option=="--frame-hz") frames=value;else if(option=="--host-rate") rate=value;else if(option=="--repeats") repeats=value;else throw std::runtime_error("Unknown option");
    }
    require(frames==32000 || frames==34000,"Unsupported native frame profile");
    require(rate==44100 || rate==48000 || rate==96000,"Unsupported probe host rate");require(repeats>=1 && repeats<=128,"Repetition count outside 1..128");
    auto images=u110::loadRoms(argv[1],u110::catalog());std::vector<u110::Bytes> waves;
    for(unsigned i=1;i<images.size();++i) waves.push_back(std::move(images[i].bytes));auto raw=u110::assembleWaves(waves);
    NullBuffer sink;std::ostream trace(&sink);u110::ProbeOptions opt;opt.modelPlayback=true;opt.captureVoiceStarts=true;opt.traceLimit=0;opt.playbackFrameRate=frames;
    u110::Machine machine(images[0].bytes,opt,trace,&raw);require(machine.advanceTo(72000000),"Native boot failed");
    bool tuned=true;unsigned notes=0;std::uint32_t used=0;
    std::cout << "{\"type\":\"native_playback_profile\",\"frame_rate_hz\":" << frames << ",\"host_rate_hz\":" << rate
              << ",\"repeats\":" << repeats << ",\"physical_divider_verified\":false}\n";
    for(unsigned key:{60,69,72}) {
        midi(machine,0x90,key,100);std::vector<float> audio;audio.reserve(rate);
        require(render(machine,rate,rate,&audio)>0.01f,"Native piano must sound");unsigned count=0;used|=starts(machine,count);require(count>=1 && count<=2,"Every note must allocate original piano partials");++notes;
        const auto expected=440.*std::pow(2.,(int(key)-69)/12.),measured=pitch(audio,rate,expected);const bool musical=std::abs(measured/expected-1)<0.003;tuned&=musical;
        std::cout << "{\"type\":\"native_tuning\",\"key\":" << key << ",\"expected_hz\":" << expected << ",\"measured_hz\":" << measured << ",\"within_0_3_percent\":" << (musical?"true":"false") << "}\n";
        midi(machine,0x80,key,0);render(machine,rate*2,rate);require(machine.snapshot().playback.enabledMask==0,"Native note-off must disable voices");require(render(machine,rate/4,rate)==0,"Native note-off must reach exact silence");
    }
    // More than two full hardware-voice rotations in one uninterrupted machine:
    // no reboot, controller reset, forced disable or software release between notes.
    const unsigned keys[]={60,64,67,72};float quietPeak=0;
    for(unsigned i=0;i<repeats;++i) {
        const unsigned key=keys[i%4],velocity=i%2?40:100;midi(machine,0x90,key,velocity);
        require(render(machine,rate/10,rate)>0.001f,"Repeated native note must remain audible");unsigned count=0;used|=starts(machine,count);require(count>=1 && count<=2,"Repeated native note must allocate partials");++notes;
        midi(machine,0x80,key,0);render(machine,rate*6/5,rate);require(machine.snapshot().playback.enabledMask==0,"Repeated notes must free their voices through firmware");
        const auto quiet=render(machine,rate/20,rate);quietPeak=std::max(quietPeak,quiet);require(quiet==0,"Repeated native note-off must leave no residual audio");
    }
    unsigned maxEnabled=0;
    // Retrigger while earlier releases are still running. Each key returns after
    // 400ms; do not assume a particular FIFO/retrigger policy for duplicate keys.
    for(unsigned i=0;i<repeats;++i) {
        const auto key=keys[i%4];midi(machine,0x90,key,i%2?40:100);render(machine,rate/20,rate);
        unsigned count=0;used|=starts(machine,count);require(count>=1 && count<=2,"Overlapping retrigger must allocate partials");++notes;
        unsigned enabled=0;for(unsigned v=0;v<32;++v) enabled+=machine.voiceEnvelope(v)->enabled;
        maxEnabled=std::max(maxEnabled,enabled);
        midi(machine,0x80,key,0);render(machine,rate/20,rate);
    }
    render(machine,rate*2,rate);require(machine.snapshot().playback.enabledMask==0,"Overlapping retriggers must eventually free all voices");
    require(render(machine,rate/4,rate)==0,"Overlapping retriggers must reach exact silence");
    const auto final=machine.snapshot();require(final.midiBytes==notes*6 && !final.midiOverruns && !final.midiDisabledDrops,"All native MIDI bytes must arrive without overrun or drop");
    std::cout << "{\"type\":\"native_playback_summary\",\"musical_tuning_passed\":" << (tuned?"true":"false") << ",\"notes_completed\":" << notes
              << ",\"partials_started\":" << final.playback.starts << ",\"used_voice_mask\":" << used << ",\"enabled_mask\":" << final.playback.enabledMask
              << ",\"midi_bytes\":" << final.midiBytes << ",\"midi_overruns\":" << final.midiOverruns << ",\"quiet_peak\":" << quietPeak
              << ",\"isolated_repeats\":" << repeats << ",\"overlapping_retriggers\":" << repeats << ",\"max_retrigger_voices\":" << maxEnabled << ",\"firmware_reuse_passed\":true}\n";
    return tuned?0:2;
}catch(const std::exception& e){std::cerr << e.what() << '\n';return 1;}}
