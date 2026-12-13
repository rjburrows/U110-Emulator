#include "PluginProcessor.h"
#include "rom_catalog.h"
#include "../tools/part_editing_audit.h"
#include <chrono>
#include <iostream>
#include <thread>
namespace {
unsigned checks=0;void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
void loaded(U110Processor& p){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(120);while(p.session.view().busy && std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(2));check(p.session.view().loaded && !p.session.view().busy,"Multi-output ROM worker completes");}
void layout(U110Processor& p,unsigned mask){auto buses=p.getBusesLayout();for(int i=1;i<7;++i)buses.outputBuses.set(i,mask&(1u<<(i-1))?juce::AudioChannelSet::mono():juce::AudioChannelSet::disabled());check(p.setBusesLayout(buses),"Host can activate the selected optional mono buses");}
}
void runMultiOutputHostTests(const char* directory){
    checks=0;U110Processor p;check(p.getBusCount(false)==7 && p.getTotalNumOutputChannels()==2,"Default remains one stereo Mix with six disabled optional outputs");
    auto bad=p.getBusesLayout();bad.outputBuses.set(6,juce::AudioChannelSet::stereo());check(!p.isBusesLayoutSupported(bad),"An independent output accepts mono only");bad=p.getBusesLayout();bad.outputBuses.removeLast();check(!p.isBusesLayoutSupported(bad),"Bus count is fixed");bad=p.getBusesLayout();bad.inputBuses.add(juce::AudioChannelSet::mono());check(!p.isBusesLayoutSupported(bad),"Synth audio input is refused");
    for(unsigned mask:{0u,63u,32u,34u}){layout(p,mask);p.prepareToPlay(48000,256);juce::AudioBuffer<float> block(p.getTotalNumOutputChannels(),256);for(int c=0;c<block.getNumChannels();++c)std::fill_n(block.getWritePointer(c),256,1.f);juce::MidiBuffer midi;p.processBlock(block,midi);check(block.getMagnitude(0,256)==0 && !p.dryOutputsAvailable.load(),"Unloaded processor clears every enabled output and reports unavailable");p.releaseResources();}
    if(!directory){std::cout<<"PASS: "<<checks<<" multi-output bus layout checks; no ROMs required\n";return;}
    auto images=u110::loadRoms(directory,u110::catalog());auto roms=std::make_shared<u110::NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));std::vector<u110::Bytes>w;for(unsigned i=1;i<5;++i)w.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(w));
    u110::acceptance::PartAudit fixture(roms);for(unsigned bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,5u})fixture.tap(bit);fixture.adjust(-2);fixture.play();fixture.enterPart(0);fixture.taps(3,2);fixture.adjust(5);fixture.row("OUTPUT ASGN =  6");fixture.play();const auto memory=std::make_shared<const u110::BatteryImage>(fixture.engine.batteryImage());
    p.session.request(directory,memory);loaded(p);
    for(double rate:{44100.,48000.,96000.})for(unsigned mask:{0u,63u,32u,34u}){
        layout(p,mask);p.prepareToPlay(rate,256);p.masterGain.store(.75f);juce::AudioBuffer<float> block(p.getTotalNumOutputChannels(),256);juce::MidiBuffer midi;std::array<float,8> peaks{};
        midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),73);p.processBlock(block,midi);for(int c=0;c<block.getNumChannels();++c)check(block.getMagnitude(c,0,73)==0,"No output anticipates the MIDI sample offset");
        for(unsigned i=0;i<80;++i){p.processBlock(block,midi);check(!p.session.audioFault(),"Optional outputs use the same healthy native engine");for(int c=0;c<block.getNumChannels();++c)peaks[std::size_t(c)]=std::max(peaks[std::size_t(c)],block.getMagnitude(c,0,256));}
        check(peaks[0]>.01f && peaks[1]>.01f && p.dryOutputsAvailable.load()==bool(mask),
              "Mix remains audible and dry readiness follows enabled buses");
        check(p.auxiliaryLayout.load()==unsigned(p.getTotalNumOutputChannels()-2),
              "Tools counts enabled mono buses including sparse layouts");
        for(int bus=1;bus<7;++bus)if(p.getChannelCountOfBus(false,bus)){const int c=p.getChannelIndexInProcessBlockBuffer(false,bus,0);check(bus==6?peaks[std::size_t(c)]>.01f:peaks[std::size_t(c)]==0,"Sparse and full host layouts retain physical output-six isolation");}
        if(mask&32){p.masterGain.store(0);for(unsigned i=0;i<40;++i)p.processBlock(block,midi);const auto c=p.getChannelIndexInProcessBlockBuffer(false,6,0);check(block.getMagnitude(0,0,256)<.000001f && block.getMagnitude(c,0,256)>.001f,"Master trim affects Mix but not the pre-master independent stream");}
        midi.addEvent(juce::MidiMessage::noteOff(1,60),37);for(unsigned i=0;i<600;++i)p.processBlock(block,midi);check(block.getMagnitude(0,256)==0,"Note-off reaches silence on every active output");p.releaseResources();
    }
    // Same native CPU and MIDI timestamps must give identical eight-channel data.
    U110Processor a,b;
    // These hosts deliberately withhold callbacks during asynchronous ROM
    // preparation. Keep the idle clock parked so all paths start on the same tick.
    constexpr int maxBlockForComparison=48000*60;
    for(auto* processor:{&a,&b}) {
        layout(*processor,63);
        processor->prepareToPlay(48000,maxBlockForComparison);
    }
    a.session.request(directory,memory);
    loaded(a);
    juce::MemoryBlock saved;
    a.getStateInformation(saved);
    b.setStateInformation(saved.getData(),int(saved.getSize()));
    loaded(b);
    juce::AudioBuffer<float> whole(8,8192),split(8,8192);juce::MidiBuffer events;events.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),73);events.addEvent(juce::MidiMessage::noteOff(1,60),4000);a.processBlock(whole,events);
    for(int offset=0;offset<8192;){const int n=std::min(8192-offset,1+offset%379);std::array<float*,8> pointers{};for(int c=0;c<8;++c)pointers[std::size_t(c)]=split.getWritePointer(c)+offset;juce::AudioBuffer<float> view(pointers.data(),8,n);juce::MidiBuffer midi;for(int at:{73,4000})if(at>=offset && at<offset+n)midi.addEvent(at==73?juce::MidiMessage::noteOn(1,60,juce::uint8(100)):juce::MidiMessage::noteOff(1,60),at-offset);b.processBlock(view,midi);offset+=n;}
    for(int c=0;c<8;++c) {
        const auto difference=std::mismatch(whole.getReadPointer(c),whole.getReadPointer(c)+8192,split.getReadPointer(c));
        if(difference.first!=whole.getReadPointer(c)+8192)
            std::cerr<<"Partition mismatch channel "<<c<<" at "<<(difference.first-whole.getReadPointer(c))
                     <<" "<<*difference.first<<" "<<*difference.second<<"\n";
        check(difference.first==whole.getReadPointer(c)+8192,"Eight-channel processor render is identical across arbitrary block partitions");
    }
    // Enable dry outputs on the existing engine. The first new tap sample must
    // interpolate using the same preceding frame as a continuously enabled tap.
    U110Processor switched;
    layout(switched,0);
    switched.prepareToPlay(48000,maxBlockForComparison);
    switched.setStateInformation(saved.getData(),int(saved.getSize()));
    loaded(switched);
    juce::AudioBuffer<float> stereo(2,4096),enabled(8,4096);
    juce::MidiBuffer switchedMidi;
    switchedMidi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),73);
    switchedMidi.addEvent(juce::MidiMessage::noteOff(1,60),4000);
    switched.processBlock(stereo,switchedMidi);
    layout(switched,63);
    switched.processBlock(enabled,switchedMidi);
    for(int c=0;c<8;++c)
        check(std::equal(enabled.getReadPointer(c),enabled.getReadPointer(c)+4096,whole.getReadPointer(c)+4096),
              "Enabling dry taps between blocks preserves the preceding PCM frame and stereo mix");
    for(unsigned mask:{0u,63u}) {
        U110Processor benchmark;
        layout(benchmark,mask);
        benchmark.prepareToPlay(48000,maxBlockForComparison);
        benchmark.setStateInformation(saved.getData(),int(saved.getSize()));
        loaded(benchmark);
        juce::AudioBuffer<float> block(benchmark.getTotalNumOutputChannels(),256);
        juce::MidiBuffer midi;
        for(unsigned key=48;key<60;++key)
            midi.addEvent(juce::MidiMessage::noteOn(1,int(key),juce::uint8(100)),0);
        for(unsigned i=0;i<60;++i) benchmark.processBlock(block,midi);
        check(block.getMagnitude(0,256)>.001f,"Polyphonic performance probe is audible");
        std::array<double,5> timings{};
        for(auto& timing:timings) {
            const auto start=std::chrono::steady_clock::now();
            for(unsigned i=0;i<128;++i) benchmark.processBlock(block,midi);
            timing=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/128.;
        }
        check(!benchmark.session.audioFault(),
              "Polyphonic performance probe keeps the firmware healthy and audible");
        std::sort(timings.begin(),timings.end());
        std::cout<<(mask?"Stereo and six taps":"Stereo only")
                 <<", median batch mean at 48 kHz / 256 samples: "<<timings[2]<<" us per block\n";
    }
    // An effect profile must never present guessed dry streams or mute Mix.
    u110::acceptance::PartAudit effect(roms);for(unsigned bit:{1u,2u,2u,3u,5u,2u,2u,5u,2u,2u,3u,5u,4u})effect.tap(bit);effect.play();p.session.request(directory,std::make_shared<const u110::BatteryImage>(effect.engine.batteryImage()));loaded(p);layout(p,63);p.prepareToPlay(48000,256);p.masterGain.store(.75f);juce::AudioBuffer<float> block(8,256);juce::MidiBuffer midi;midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);float mixPeak=0;for(unsigned i=0;i<80;++i){p.processBlock(block,midi);mixPeak=std::max(mixPeak,block.getMagnitude(0,0,256));for(int c=2;c<8;++c)check(block.getMagnitude(c,0,256)==0,"Effect profiles clear optional outputs without stale samples");}check(mixPeak>.01f && !p.dryOutputsAvailable.load() && !p.session.audioFault(),"Unsupported effect routing leaves the existing Mix playable");
    check(p.session.requestBoot(false),"Warm boot is available with eight host channels");p.processBlock(block,midi);check(block.getMagnitude(0,256)==0,"Boot mutes all host outputs");loaded(p);p.processBlock(block,midi);check(p.session.requestBoot(true),"Cold boot is available with eight host channels");loaded(p);p.processBlock(block,midi);midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);float coldPeak=0;for(unsigned i=0;i<80;++i){p.processBlock(block,midi);coldPeak=std::max(coldPeak,block.getMagnitude(2,0,256));for(int c=4;c<8;++c)check(block.getMagnitude(c,0,256)==0,"Factory cold boot cannot retain an old independent output route");}check(coldPeak>.01f && p.dryOutputsAvailable.load(),"Cold boot restores the factory shared dry outputs");p.session.request("");const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(120);while(p.session.view().busy && std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(2));p.processBlock(block,midi);check(block.getMagnitude(0,256)==0 && !p.dryOutputsAvailable.load(),"Unload clears all channels and availability");
    std::cout<<"PASS: "<<checks<<" actual processor multi-output routing checks; no hardware endpoints\n";
}
