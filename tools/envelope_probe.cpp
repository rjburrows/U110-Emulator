#include "machine.h"
#include "rom_catalog.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <streambuf>
#include <stdexcept>
#include <string_view>

namespace {
struct NullBuffer:std::streambuf {int_type overflow(int_type c) override{return traits_type::not_eof(c);}};
unsigned number(const char* text,unsigned low,unsigned high) {
    unsigned value=0;const std::string_view s(text);
    const auto parsed=std::from_chars(s.data(),s.data()+s.size(),value);
    if(parsed.ec!=std::errc{} || parsed.ptr!=s.data()+s.size() || value<low || value>high)
        throw std::runtime_error("Numeric argument outside documented range");
    return value;
}
void checkpoint(u110::Machine& m,const char* phase,unsigned elapsed) {
    for(unsigned v=0;v<32;++v) {
        const auto s=m.voiceEnvelope(v);
        if(!s || !s->enabled) continue;
        const auto distance=std::uint64_t(std::abs(std::int64_t(s->target)-s->volume));
        std::cout << "{\"type\":\"envelope_checkpoint\",\"phase\":" << u110::jsonString(phase)
                  << ",\"elapsed_ms\":" << elapsed << ",\"ticks\":" << m.state().cycles
                  << ",\"voice\":" << v << ",\"volume\":" << s->volume
                  << ",\"target\":" << s->target << ",\"rate\":" << unsigned(s->rate)
                  << ",\"target_code\":" << unsigned(s->targetCode)
                  << ",\"increment\":" << s->increment << ",\"model_frames_to_target\":";
        // Rates 00 and FF have special semantics; do not extrapolate them.
        if(s->rate && s->rate!=255 && s->increment>0)
            std::cout << (distance+unsigned(s->increment)-1)/unsigned(s->increment);
        else std::cout << "null";
        std::cout << "}\n";
    }
}
}
int main(int argc,char** argv) {
    try {
        if(argc<2) throw std::runtime_error("Usage: u110_envelope_probe ROM_FOLDER [--note 21..108] [--velocity 1..127] [--hold-ms 10..5000] [--release-ms 10..120000] [--trace-limit 0..5000] [--rate-trace 0|1] [--frame-hz 32000|34000]");
        unsigned note=60,velocity=100,hold=1000,release=10000,limit=500,frameRate=34000;
        bool rateTrace=false;
        for(int a=2;a<argc;a+=2) {
            if(a+1==argc) throw std::runtime_error("Missing option value");
            const std::string_view option=argv[a];
            if(option=="--note") note=number(argv[a+1],21,108);
            else if(option=="--velocity") velocity=number(argv[a+1],1,127);
            else if(option=="--hold-ms") hold=number(argv[a+1],10,5000);
            else if(option=="--release-ms") release=number(argv[a+1],10,120000);
            else if(option=="--trace-limit") limit=number(argv[a+1],0,5000);
            else if(option=="--rate-trace") rateTrace=number(argv[a+1],0,1)!=0;
            else if(option=="--frame-hz") {frameRate=number(argv[a+1],32000,34000);if(frameRate!=32000 && frameRate!=34000) throw std::runtime_error("Frame profile must be 32000 or 34000 Hz");}
            else throw std::runtime_error("Unknown option");
        }
        auto images=u110::loadRoms(argv[1],u110::catalog());std::vector<u110::Bytes> waves;
        for(unsigned i=1;i<images.size();++i) waves.push_back(std::move(images[i].bytes));
        auto raw=u110::assembleWaves(waves);NullBuffer sink;std::ostream trace(&sink);
        u110::ProbeOptions opt;opt.modelPlayback=true;opt.traceLimit=0;opt.playbackTraceLimit=limit;
        opt.playbackFrameRate=frameRate;
        if(rateTrace) {
            // These points belong to the hash-validated v2.03 firmware only.
            opt.registerTracePcs={0x649a,0x64a0,0x64a6,0x64a9,0x64ac,0x64b1,0x64b6,0x64bb,0x64be,0x64c1,0x64c4,0x64c7,0x64ca,0x64cc,0x64d1,0x64d4,0x64d9,0x64dc,0x64e0,0x64e3,0x64e6,0x64eb,0x64ed,0x64f3,0x64f7,0x64f9,0x651f};
            opt.registerTraceWords={0x40,0x42,0x44,0x46,0x48,0x4a,0x4c,0x54};opt.registerTraceLimit=500;
        }
        u110::Machine machine(images[0].bytes,opt,trace,&raw);
        if(!machine.advanceTo(72000000)) throw std::runtime_error("Startup failed: "+machine.state().device);
        trace.rdbuf(std::cout.rdbuf());
        std::cout << "{\"type\":\"envelope_probe\",\"profile\":\"unmodified_lp_reference\",\"frame_rate_hz\":" << frameRate << ",\"note\":" << note
                  << ",\"velocity\":" << velocity << ",\"hold_ms\":" << hold << ",\"release_ms\":" << release
                  << ",\"semantic_trace_limit\":" << limit << ",\"register_trace_limit\":" << opt.registerTraceLimit
                  << ",\"cpu_profile\":\"adc_and_indexed_mulub_corrections\",\"hardware_accuracy_validated\":false}\n";
        const std::uint8_t on[]={0x90,std::uint8_t(note),std::uint8_t(velocity)},off[]={0x80,std::uint8_t(note),0};
        if(!machine.enqueueMidi(machine.state().cycles,on,3)) throw std::runtime_error("Note-on queue failed");
        float left[480]{},right[480]{};double energy=0,tail=0;std::uint64_t tailSamples=0;float peak=0;int disabledAt=-1;bool sounded=false;
        for(unsigned phase=0;phase<2;++phase) {
            const auto duration=phase?release:hold;unsigned elapsed=0;
            while(elapsed<duration) {
                const auto milliseconds=std::min(10u,duration-elapsed),samples=milliseconds*48;
                if(!machine.render(left,right,samples,48000)) throw std::runtime_error("Native render stopped: "+machine.state().device);
                elapsed+=milliseconds;
                bool active=false;for(unsigned v=0;v<32;++v) active|=machine.voiceEnvelope(v)->enabled;
                sounded|=!phase && active;
                if(phase && sounded && !active && disabledAt<0) disabledAt=int(elapsed);
                for(unsigned i=0;i<samples;++i) {
                    if(!std::isfinite(left[i]) || left[i]!=right[i]) throw std::runtime_error("Nonfinite or non-mono diagnostic audio");
                    peak=std::max(peak,std::abs(left[i]));energy+=double(left[i])*left[i];
                    if(phase && (duration-elapsed)*48+samples-i<=12000) {tail+=double(left[i])*left[i];++tailSamples;}
                }
                if(elapsed==10 || elapsed%1000==0 || elapsed==duration) checkpoint(machine,phase?"release":"hold",elapsed);
            }
            if(!phase && !machine.enqueueMidi(machine.state().cycles,off,3)) throw std::runtime_error("Note-off queue failed");
        }
        const auto final=machine.snapshot();const bool completed=sounded && disabledAt>=0 && final.playback.enabledMask==0;
        std::cout << "{\"type\":\"envelope_summary\",\"note_received\":" << (sounded?"true":"false")
                  << ",\"release_completed_in_window\":" << (completed?"true":"false") << ",\"first_disabled_ms\":" << disabledAt
                  << ",\"enabled_mask\":" << final.playback.enabledMask << ",\"irq_edges\":" << final.playback.interruptEdges
                  << ",\"midi_bytes\":" << final.midiBytes << ",\"peak\":" << peak
                  << ",\"rms\":" << std::sqrt(energy/((hold+release)*48ull))
                  << ",\"last_250_ms_rms\":" << std::sqrt(tail/double(tailSamples))
                  << ",\"hardware_accuracy_validated\":false}\n";
        return completed?0:2;
    } catch(const std::exception& e) {std::cerr << e.what() << '\n';return 1;}
}
