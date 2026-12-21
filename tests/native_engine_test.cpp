#include "output_gain.h"
#include "native_engine.h"
#include "rom_catalog.h"
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <new>
namespace {thread_local bool tracking=false;thread_local unsigned allocations=0;unsigned checks=0;
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
void midi(u110::NativeEngine& e,unsigned status,unsigned key,unsigned value){const std::uint8_t b[]={std::uint8_t(status),std::uint8_t(key),std::uint8_t(value)};check(e.midi(b,3)==u110::MidiAction::none,"Normal MIDI does not request cold reset");}
float render(u110::NativeEngine& e,unsigned n) {float l[256]{},r[256]{};float peak=0;while(n){const auto count=std::min(n,256u);e.render(l,r,count,48000,0.75f);n-=count;for(unsigned i=0;i<count;++i)peak=std::max(peak,std::abs(l[i]));}check(e.fault()==0,"Bounded native renderer remains healthy");return peak;}
}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept {std::free(p);}void operator delete[](void* p) noexcept {std::free(p);}
void operator delete(void* p,std::size_t) noexcept {std::free(p);}void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
int main(int argc,char** argv){try {
    for (double rate : {8000., 44100., 48000., 96000., 384000.}) {
        float reference = .75f, actual = reference;
        const float smoothing = float(1. / (rate * .005));
        for (float target : {.75f, 0.f, 1.f, .37f, .37f}) {
            std::array<float, 4096> left{}, right{}, expected{};
            for (std::size_t i = 0; i < left.size(); ++i) {
                left[i] = i % 3 ? float(int(i % 251) - 125) * .017f : 0.f;
                reference += (target - reference) * smoothing;
                expected[i] = std::tanh(left[i] * reference);
            }
            u110::applyMixGain(left.data(), right.data(), left.size(), actual, target, smoothing);
            check(actual == reference && left == expected && right == expected, "Mix matches original gain ramp and saturation");
        }
    }
    auto roms=std::make_shared<u110::NativeRoms>();u110::Bytes firmware(65536,0xfd);roms->waves=std::make_shared<const u110::Bytes>(0x400000,0);
    const std::uint8_t program[]={0xb1,9,0x11,0xb1,5,0x0e,0xb1,0x80,0x0e,0xb0,7,0x20,0x27,0xfb};std::copy(std::begin(program),std::end(program),firmware.begin()+0x2080);
    roms->firmware=std::make_shared<const u110::Bytes>(std::move(firmware));
    {u110::NativeEngine e(roms);tracking=true;
        for(unsigned i=0;i<100;++i){midi(e,0x90,60,100);render(e,256);midi(e,0x80,60,0);midi(e,0xb0,64,i%2?127:0);e.audition(true);e.audition(false);}
        std::array<std::array<float,256>,6> dry{};std::array<float*,6> dryPointers{};for(unsigned c=0;c<6;++c)dryPointers[c]=dry[c].data();float silentLeft[256],silentRight[256];bool dryValid=true;
        e.render(silentLeft,silentRight,256,48000,.75f,dryPointers.data(),&dryValid);check(!dryValid,"Unconfigured synthetic output profile reports unavailable");
        e.render(silentLeft,silentRight,256,0,.75f,dryPointers.data(),&dryValid);check(!dryValid && std::all_of(dry.begin(),dry.end(),[](const auto& channel){return std::all_of(channel.begin(),channel.end(),[](float value){return value==0;});}),"Invalid rate clears optional dry streams and status");
        midi(e,0xb0,64,127);
        midi(e,0xb1,121,0);
        check(!e.audition(true),"Controller reset on another channel preserves sustain");
        midi(e,0xb0,121,0);
        check(e.audition(true) && e.audition(false),"Channel controller reset restores audition");
        e.panic();check(render(e,256)==0,"Panic mutes without booting on the callback");tracking=false;check(allocations==0,"Normal native MIDI/render/audition/panic uses zero C++ heap allocations");}
    bool refused=false;try {u110::NativeEngine invalid(nullptr);}catch(const std::invalid_argument&){refused=true;}check(refused,"Native backend rejects absent ROM set");
    if(argc==2){auto images=u110::loadRoms(argv[1],u110::catalog());std::vector<u110::Bytes> waves;for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));
        auto actual=std::make_shared<u110::NativeRoms>();actual->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));actual->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(waves));u110::NativeEngine e(actual);
        check(e.audition(true),"Audition starts a native note");
        render(e,4800);
        const auto bytesBeforeRepeat=e.snapshot().midiBytes;
        check(e.audition(true),"Audition accepts a repeat while its note is held");
        render(e,4800);
        check(e.snapshot().midiBytes==bytesBeforeRepeat+6,"Repeated Audition delivers note-off and note-on");
        check(e.audition(false),"Audition releases the retriggered note");
        check(render(e,48000)>0 && render(e,256)==0,"Audition releases to silence");
        midi(e,0x90,60,100);check(render(e,24000)>0.01f,"Native host backend plays original ROM piano");
        midi(e,0xb0,64,127);midi(e,0x80,60,0);render(e,48000);check(e.snapshot().playback.enabledMask!=0,"Firmware sustain holds released notes");
        midi(e,0xb0,64,0);render(e,96000);check(render(e,256)==0 && e.snapshot().playback.enabledMask==0,"Pedal-up frees native voices and reaches exact silence");
        midi(e,0x90,60,100);render(e,24000);
        midi(e,0xb0,64,127);midi(e,0x80,60,0);render(e,48000);
        check(e.snapshot().playback.enabledMask!=0,"Sustain is active before controller reset");
        midi(e,0xb0,121,0);render(e,96000);
        check(e.snapshot().playback.enabledMask==0 && e.audition(true),"Firmware and audition both release sustain on CC121");
        e.audition(false);render(e,96000);
        midi(e,0x90,60,100);render(e,4800);const auto before=e.snapshot();midi(e,0xe0,127,127);render(e,4800);const auto after=e.snapshot();bool changed=false;
        for(unsigned v=0;v<32;++v) if(after.playback.enabledMask&(1u<<v)) changed|=before.pcm.parameters[v][4]!=after.pcm.parameters[v][4] || before.pcm.parameters[v][5]!=after.pcm.parameters[v][5];
        check(changed,"Firmware pitch bend changes native voice steps");
        e.audition(true);e.audition(false);render(e,24000);check(e.snapshot().playback.enabledMask!=0,"Audition cannot stop a held host middle C");
        midi(e,0xb0,123,0);render(e,96000);check(render(e,256)==0,"Native all-notes-off completes release");
        midi(e,0xb0,7,0);render(e,4800);midi(e,0x90,64,100);check(render(e,24000)<0.0002f,"Firmware CC7 attenuates subsequent notes to the native quantization floor");midi(e,0x80,64,0);render(e,96000);
        midi(e,0xb0,7,127);midi(e,0xe0,0,64);midi(e,0x90,60,100);check(render(e,24000)>0.01f,"Native volume and bend recover");midi(e,0x80,60,0);render(e,96000);
        allocations=0;tracking=true;for(unsigned i=0;i<100;++i){midi(e,0x90,60,100);render(e,256);midi(e,0x80,60,0);render(e,256);}tracking=false;check(allocations==0,"Actual ROM native MIDI and bounded rendering allocate no C++ heap blocks");
        std::array<std::array<float,256>,6> dry{};std::array<float*,6> dryPointers{};for(unsigned c=0;c<6;++c)dryPointers[c]=dry[c].data();float silentLeft[256],silentRight[256];bool dryValid=true;
        e.render(silentLeft,silentRight,256,48000,.75f,dryPointers.data(),&dryValid);check(dryValid,"Factory profile exposes dry output streams without faults");
        e.render(silentLeft,silentRight,256,0,.75f,dryPointers.data(),&dryValid);check(!dryValid && std::all_of(dry.begin(),dry.end(),[](const auto& channel){return std::all_of(channel.begin(),channel.end(),[](float value){return value==0;});}),"Invalid rate clears optional dry streams and status");
        e.panic();check(render(e,256)==0,"Native Panic is immediately silent");e.resetStopped();midi(e,0x90,60,100);check(render(e,24000)>0.01f,"Stopped lifecycle reset restores playable native engine");
        u110::NativeEngine whole(actual),split(actual);midi(whole,0x90,64,100);midi(split,0x90,64,100);
        float al[4096],ar[4096],bl[4096],br[4096];std::array<std::array<float,4096>,6> aw{},bw{};std::array<float*,6> outputs{};for(unsigned c=0;c<6;++c)outputs[c]=aw[c].data();bool valid=false;whole.render(al,ar,4096,48000,.75f,outputs.data(),&valid);check(valid,"Factory mode 22 yields supported dry output frames");
        for(unsigned i=0;i<4096;) {const auto n=std::min(4096-i,(i%173)+1);for(unsigned c=0;c<6;++c)outputs[c]=bw[c].data()+i;split.render(bl+i,br+i,n,48000,.75f,outputs.data(),&valid);check(valid,"Partitioned factory dry frames remain valid");i+=n;}
        check(aw==bw,"All six dry streams are sample-identical across arbitrary block partitions");check(aw[0]==aw[1] && std::any_of(aw[0].begin(),aw[0].end(),[](float value){return std::abs(value)>.01f;}),"Shared mono group reaches outputs one and two");for(unsigned c=2;c<6;++c)check(std::all_of(aw[c].begin(),aw[c].end(),[](float value){return value==0;}),"Unused physical dry streams have exact silence");
        check(std::equal(al,al+4096,bl) && std::equal(ar,ar+4096,br),"Actual native host audio is sample-identical across offline/live block partitions");
        check(whole.snapshot().cpuRegistersSha256==split.snapshot().cpuRegistersSha256,"Block partitioning preserves actual native CPU state");
        u110::NativeEngine lateTaps(actual);
        midi(lateTaps,0x90,64,100);
        constexpr unsigned firstTap=2017;
        lateTaps.render(bl,br,firstTap,48000,.75f);
        for(unsigned c=0;c<6;++c)outputs[c]=bw[c].data()+firstTap;
        lateTaps.render(bl+firstTap,br+firstTap,4096-firstTap,48000,.75f,outputs.data(),&valid);
        check(valid && std::equal(al,al+4096,bl) && std::equal(ar,ar+4096,br),
              "Enabling taps mid-note preserves the entire stereo mix");
        for(unsigned c=0;c<6;++c)
            check(std::equal(aw[c].begin()+firstTap,aw[c].end(),bw[c].begin()+firstTap),
                  "First newly enabled tap sample uses the preceding firmware frame");
        whole.resetStopped();midi(whole,0x90,60,100);render(whole,128);midi(whole,0x90,60,100);render(whole,128);midi(whole,0xb0,123,0);render(whole,96000);
        check(render(whole,256)==0 && whole.snapshot().playback.enabledMask==0,"Rapid same-key retriggers followed by all-notes-off cannot leave a pending voice sounding");
        whole.resetStopped();for(unsigned key:{60,64,67})midi(whole,0x90,key,100);check(render(whole,24000)>0.01f,"Native host backend plays a simultaneous MIDI chord");
        unsigned active=0;for(unsigned v=0;v<32;++v)active+=(whole.snapshot().playback.enabledMask>>v)&1u;
        check(active>=3 && whole.snapshot().midiOverruns==0,"Simultaneous chord allocates native partials without UART overrun");
        midi(whole,0xb0,123,0);render(whole,96000);check(render(whole,256)==0,"Native chord all-notes-off reaches exact silence");
        for(unsigned bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,5u,4u}){whole.panelInput(0,std::uint8_t(1u<<bit));render(whole,9600);}
        midi(whole,0x90,60,100);render(whole,4800);for(unsigned c=0;c<6;++c){aw[c].fill(1);outputs[c]=aw[c].data();}whole.render(al,ar,4096,48000,.75f,outputs.data(),&valid);
        check(!valid && !whole.fault() && std::all_of(aw.begin(),aw.end(),[](const auto& channel){return std::all_of(channel.begin(),channel.end(),[](float value){return value==0;});}),"Native effect mode reports unavailable and clears all optional dry streams");check(std::any_of(al,al+4096,[](float value){return std::abs(value)>.01f;}),"Unresolved dry routing never mutes existing native mix playback");
    }
    std::cout<<"PASS: "<<checks<<" native backend checks"<<(argc==2?" including original ROMs":"; synthetic CPU ROM")<<"\n";
}catch(const std::exception& e){tracking=false;std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
